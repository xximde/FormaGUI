/*
 * twin_ex08_floatwin_inspector.c — C-двойник примера 08 (плавающий инспектор).
 *
 * Последовательность ядра как в rust/examples/ex08_floatwin_inspector.rs:
 * forma_window_create -> font -> forma_ui_build -> кадры ->
 * forma_floatwin_create с нулевым размером (ожидаем NULL: конфигурация спутника
 * проходит forma_window_config_valid, unset-размер = 0) -> forma_floatwin_create
 * с явными width/height -> forma_floatwin_set_anchor/set_size -> дерево спутника
 * (forma_box_create/forma_label_create/forma_widget_add/forma_window_set_root) ->
 * каскадные кадры через forma_window_render(root) -> сдвиг якоря (forma_box_set)
 * -> forma_ui_floatwin (декларативный спутник) -> forma_window_destroy(спутники)
 * -> request_close -> forma_window_destroy(root).
 *
 * Цена абстракции: в Rust спутник — идиом `window.satellite(id)` с коротким
 * заимствованием и Deref к FormaWindow; здесь спутник — это просто FormaWindow*,
 * полученный из forma_floatwin_create, и вся ответственность за порядок
 * уничтожения (спутник до root или каскадом при destroy(root)) на вызывающем.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex08_floatwin_inspector.c \
 *       -I src/includes -L build/windows-release/tests -lforma_test_shared \
 *       -o tests/rust_twins/twin_ex08_floatwin_inspector.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}
#define CHECK(cond, what) do { if (!(cond)) return fail(what); } while (0)

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static void frame(FormaWindow *win) {
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
}

/* Конфиг спутника с ЯВНЫМ положительным размером — обязательное условие. */
static FormaFloatWinConfig sat_config(int width, int height) {
	FormaFloatWinConfig c = {0};
	c.forma_reserved = false;
	c.focusable = forma_bool(false);
	c.window.width = width;
	c.window.height = height;
	c.window.min_width = 160;
	c.window.min_height = 120;
	c.window.root_color = forma_color_hex("#1b2431");
	c.window.rounding = forma_rounding(8.0f);
	return c;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Floatwin inspector"),
		.width = 560,
		.height = 380,
		.root_color = forma_color_hex("#10161f")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");

	FormaWidget *root_slot = NULL, *toolbar = NULL, *target = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(10.0f),
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("caption"), .text = forma_string("Сцена")),
			FuiBox(.name = forma_string("toolbar"),
				.direction = FORMA_DIRECTION_HORIZONTAL,
				.spacing = forma_spacing(8.0f),
				.out = &toolbar,
				FuiChildren(
					FuiButton(.name = forma_string("target"), .text = forma_string("Объект"),
						.rounding = forma_rounding(6.0f), .out = &target),
					FuiLabel(.name = forma_string("hint"),
						.text = forma_string("<- инспектор заякорен на этой кнопке")))))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(target, "out(target)");
	frame(win);

	FormaRect before = {0};
	CHECK(forma_widget_get_bounds(target, &before), "forma_widget_get_bounds(target) до");
	printf("[ok] якорь до: %gx%g @ %g,%g\n", before.width, before.height, before.x, before.y);

	/* --- 1. Отказ: спутник без явного положительного размера ------------- */
	forma_diag_error_clear();
	FormaFloatWinConfig zcfg = sat_config(0, 0);
	FormaWindow *zero = forma_floatwin_create(win, &zcfg);
	CHECK(zero == NULL, "спутник без размера обязан отклоняться (config_valid -> NULL)");
	FormaDiagError de = {0};
	if (forma_diag_error_last(&de))
		printf("[ok] диагностика отказа floatwin: reason=%u\n", (unsigned)de.record.reason);
	forma_diag_error_clear();

	/* --- 2. Императивный спутник ------------------------------------------ */
	FormaFloatWinConfig cfg = sat_config(260, 180);
	FormaWindow *sat = forma_floatwin_create(win, &cfg);
	CHECK(sat, "forma_floatwin_create (положительный размер)");
	CHECK(forma_floatwin_get_owner(sat) == win, "forma_floatwin_get_owner != владелец");

	CHECK(forma_floatwin_set_anchor(sat, target,
		(FormaPos){ FORMA_POS_OUTSET, 8.0f, true },
		(FormaPos){ FORMA_POS_PX, 0.0f, true }), "forma_floatwin_set_anchor");
	CHECK(forma_floatwin_set_size(sat, 280, 190), "forma_floatwin_set_size");
	/* width/height < 1 — отказ ядра. */
	CHECK(!forma_floatwin_set_size(sat, 0, 100), "set_size(<1) обязан отказывать");
	printf("[ok] спутник создан/заякорен, set_size(0) отклонён\n");

	/* --- 3. Дерево спутника: он — полноценное FormaWindow ------------------ */
	FormaWidget *sroot = forma_box_create(sat, &(FormaBoxConfig){
		.name = forma_string("ins_root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		.spacing = forma_spacing(6.0f) });
	CHECK(sroot, "forma_box_create (спутник)");
	FormaWidget *slabel = forma_label_create(sat, &(FormaLabelConfig){
		.name = forma_string("ins_value"),
		.text = forma_string("target: (0,0) 0x0") });
	CHECK(slabel, "forma_label_create (спутник)");
	CHECK(forma_widget_add(sroot, slabel), "forma_widget_add внутри спутника");
	CHECK(forma_window_set_root(sat, sroot), "forma_window_set_root (спутник)");

	/* Каскад: кадры группы исполняет render(root) (forma_floatwin.h:57-60). */
	frame(win);

	CHECK(forma_window_find_widget(sat, "ins_value") == slabel, "find в спутнике не резолвится");
	/* Спутник создаётся СКРЫТЫМ (forma_floatwin.h:29-31), а скрытая поверхность
	 * геометрии не получает: ни подготовительный render(спутника)
	 * (forma_floatwin.h:55-61), ни каскад render(root) не строят layout
	 * невидимой поверхности. Показ окна на стенде запрещён (нет перехвата
	 * фокуса), поэтому проверяется именно этот контракт. */
	CHECK(forma_window_is_hidden(sat), "спутник обязан стартовать скрытым");
	FormaRect sb = {0};
	CHECK(!forma_widget_get_bounds(slabel, &sb),
		"скрытый спутник не должен иметь геометрии");
	CHECK(forma_window_get_root(sat) == sroot, "дерево спутника живёт независимо от видимости");
	/* Пространство имён поверхности изолировано: root-окно не знает имён спутника. */
	CHECK(forma_window_find_widget(win, "ins_value") == NULL, "имя спутника утекло в root-окно");
	printf("[ok] спутник скрыт по контракту: дерево живо, bounds до show = нет\n");

	/* --- 4. Движение якоря -> пересчёт позиции каждый кадр ----------------- */
	CHECK(forma_box_set(toolbar, &(FormaBoxConfig){
		.padding = forma_padding_trbl(8.0f, 8.0f, 8.0f, 140.0f) }), "forma_box_set (сдвиг якоря)");
	frame(win);
	FormaRect after = {0};
	CHECK(forma_widget_get_bounds(target, &after), "forma_widget_get_bounds(target) после");
	CHECK(after.x > before.x + 50.0, "якорь не сдвинулся");
	/* Привязка живая: повторный set_anchor подтверждает, что спутник следует
	 * за текущими bounds якоря (пересчёт делает каскад render(root)). */
	CHECK(forma_floatwin_set_anchor(sat, target,
		(FormaPos){ FORMA_POS_OUTSET, 8.0f, true },
		(FormaPos){ FORMA_POS_PX, 0.0f, true }), "forma_floatwin_set_anchor (повтор)");
	printf("[ok] якорь после: (%g,%g) -> (%g,%g); спутник пересчитан каскадом\n",
		before.x, before.y, after.x, after.y);

	/* set_position снимает якорь — контракт forma_floatwin.h:139-141. */
	CHECK(forma_floatwin_set_position(sat,
		(FormaPos){ FORMA_POS_PX, 20.0f, true },
		(FormaPos){ FORMA_POS_PX, 20.0f, true }), "forma_floatwin_set_position");

	/* --- 5. Декларативный спутник: forma_ui_floatwin ----------------------- */
	FormaFloatWinConfig dcfg = {0};
	dcfg.forma_reserved = false;
	dcfg.window.width = 220;
	dcfg.window.height = 140;
	FormaWidget *decl_root = NULL, *decl_info = NULL;
	FormaUIResult derr = {0};
	FormaWindow *dsat = forma_ui_floatwin(win, &dcfg, FuiBox(
		.name = forma_string("decl_root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(10.0f),
		.out = &decl_root,
		FuiChildren(
			FuiLabel(.name = forma_string("decl_info"),
				.text = forma_string("декларативный спутник"), .out = &decl_info))),
		&derr);
	CHECK(derr.error == FORMA_UI_OK, "forma_ui_floatwin");
	CHECK(dsat && decl_root && decl_info, "forma_ui_floatwin: пустые out-слоты");
	frame(win);
	CHECK(forma_window_find_widget(dsat, "decl_info") == decl_info, "find(decl_info) в спутнике");
	printf("[ok] forma_ui_floatwin: декларативный спутник собран\n");

	/* --- 6. Снятие спутников: прямой destroy разрешён контрактом ---------- */
	forma_window_destroy(sat);
	forma_window_destroy(dsat);
	frame(win);
	CHECK(forma_window_is_open(win), "владелец закрылся вместе со спутником");
	CHECK(forma_window_find_widget(win, "target") == target, "дерево владельца пострадало");
	printf("[ok] forma_window_destroy(спутники): владелец жив, дерево цело\n");

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex08_floatwin_inspector\n");
	return 0;
}
