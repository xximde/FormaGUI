/*
 * twin_ex07_popup_panel.c — C-двойник примера 07 (всплывающая панель).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex07_popup_panel.rs: forma_window_create ->
 * forma_font_load/forma_window_set_font -> forma_ui_build (main) -> кадры ->
 * forma_ui_popup (декларативная) -> open-до-bounds (ожидаем false) ->
 * forma_popup_set_bounds/set_anchor/open -> find_widget по контенту -> close ->
 * forma_popup_create + forma_popup_get_content + forma_box_create/
 * forma_label_create + forma_widget_add x2 + open_at (требует bounds) ->
 * forma_popup_destroy x2 -> request_close -> forma_window_destroy.
 *
 * Цена абстракции против Rust-слоя:
 *  - в C нет реестра дескрипторов: вместо assert_eq!(handle_count(), ...)
 *    живость проверяется forma_window_find_widget (имя резолвится/обнулено),
 *    а «утечка» наблюдалась бы только поведением мёртвого указателя;
 *  - у панели нет id-обёртки со сроками жизни: forma_ui_popup сразу отдаёт
 *    FormaPopup*, разрушение — явный forma_popup_destroy;
 *  - контент-хост создаётся ядром безымянным: в Rust слой даёт ему имя из
 *    резерва для резолва живости, здесь указатель используется напрямую.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex07_popup_panel.c \
 *       -I src/includes -L build/windows-release/tests -lforma_test_shared \
 *       -o tests/rust_twins/twin_ex07_popup_panel.exe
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

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Popup panel"),
		.width = 520,
		.height = 360,
		.root_color = forma_color_hex("#141a22")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");

	FormaWidget *root_slot = NULL, *anchor = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(14.0f),
		.spacing = forma_spacing(8.0f),
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("caption"), .text = forma_string("Основное дерево")),
			FuiButton(.name = forma_string("anchor_btn"), .text = forma_string("Открыть панель"),
				.rounding = forma_rounding(6.0f), .out = &anchor))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(root_slot && anchor, "out-слоты main-дерева не заполнены");
	frame(win);

	/* --- 1. Декларативная панель: forma_ui_popup (не открывает панель) ---- */
	FormaWidget *pop_root = NULL, *pop_title = NULL, *pop_ok = NULL;
	FormaUIResult perr = {0};
	FormaPopup *menu = forma_ui_popup(win, forma_popup_config(
		.close_on_escape = forma_bool(true),
		.background = forma_color_hex("#1c2838"),
		.rounding = forma_rounding(8.0f)),
		FuiBox(.name = forma_string("pop1_root"),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(10.0f),
			.spacing = forma_spacing(6.0f),
			.out = &pop_root,
			FuiChildren(
				FuiLabel(.name = forma_string("pop1_title"), .text = forma_string("Меню"),
					.out = &pop_title),
				FuiButton(.name = forma_string("pop1_ok"), .text = forma_string("ОК"),
					.out = &pop_ok))),
		&perr);
	CHECK(perr.error == FORMA_UI_OK, "forma_ui_popup");
	CHECK(menu && pop_root && pop_title && pop_ok, "forma_ui_popup: пустые out-слоты");

	/* Контракт: панель открывается только после первого успешного set_bounds
	 * (forma_popup.h:93-94, forma_popup.c:350-353). */
	CHECK(!forma_popup_open(menu), "open без bounds обязан отказывать");
	CHECK(!forma_popup_is_open(menu), "отказанный open открыл панель");
	FormaDiagError de = {0};
	if (forma_diag_error_last(&de))
		printf("[ok] отказ open в диагностике: reason=%u cat=%u\n",
			(unsigned)de.record.reason, (unsigned)de.record.category);
	forma_diag_error_clear();

	CHECK(forma_popup_set_bounds(menu, 0.0f, 4.0f, 220.0f, 120.0f), "forma_popup_set_bounds");
	CHECK(forma_popup_set_anchor(menu, anchor), "forma_popup_set_anchor");
	CHECK(forma_popup_open(menu), "forma_popup_open после bounds");
	CHECK(forma_popup_is_open(menu), "is_open после open = false");
	frame(win);

	/* Имена контента разделяют пространство имён окна. */
	CHECK(forma_window_find_widget(win, "pop1_ok") == pop_ok, "find(pop1_ok) != out");
	FormaWidget *host1 = forma_popup_get_content(menu);
	CHECK(host1, "forma_popup_get_content (декларативная)");
	FormaRect ob = {0};
	CHECK(forma_widget_get_bounds(pop_ok, &ob), "forma_widget_get_bounds(pop1_ok)");
	CHECK(ob.width > 1.0f && ob.height > 1.0f, "контент панели не разложен");
	printf("[ok] pop1_ok: bounds %gx%g @ %g,%g\n", ob.width, ob.height, ob.x, ob.y);

	CHECK(forma_popup_close(menu), "forma_popup_close");
	CHECK(!forma_popup_is_open(menu), "панель не закрылась");
	CHECK(forma_popup_open(menu), "повторный open с последними bounds");
	CHECK(forma_popup_close(menu), "forma_popup_close (второй)");

	/* --- 2. Императивная панель: popup_create + add к контент-хосту ------- */
	FormaPopup *panel = forma_popup_create(win, forma_popup_config(
		.close_on_outside_click = forma_bool(true),
		.rounding = forma_rounding(6.0f)));
	CHECK(panel, "forma_popup_create");
	FormaWidget *host2 = forma_popup_get_content(panel);
	CHECK(host2, "forma_popup_get_content (императивная)");
	/* Хост — отдельный корень: безымянный, главным traversal не обходится. */
	CHECK(forma_widget_get_name(host2) == NULL || forma_widget_get_name(host2)[0] == '\0',
		"контент-хост обязан быть безымянным (имя даёт только Rust-слой)");

	/* open_at тоже требует предварительный set_bounds (forma_popup.h:121-123). */
	CHECK(!forma_popup_open_at(panel, 140.0f, 170.0f), "open_at без bounds обязан отказывать");
	forma_diag_error_clear();

	FormaWidget *row = forma_box_create(win, &(FormaBoxConfig){
		.name = forma_string("pop2_row"),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.spacing = forma_spacing(6.0f) });
	CHECK(row, "forma_box_create");
	FormaWidget *msg = forma_label_create(win, &(FormaLabelConfig){
		.name = forma_string("pop2_msg"),
		.text = forma_string("императивное содержимое") });
	CHECK(msg, "forma_label_create");
	CHECK(forma_widget_add(host2, row), "forma_widget_add(хост, row)");
	CHECK(forma_widget_add(row, msg), "forma_widget_add(row, msg)");
	CHECK(forma_popup_set_bounds(panel, 120.0f, 150.0f, 280.0f, 80.0f),
		"forma_popup_set_bounds (императивная)");
	CHECK(forma_popup_open_at(panel, 140.0f, 170.0f), "forma_popup_open_at после bounds");
	CHECK(forma_popup_is_open(panel), "is_open после open_at = false");
	frame(win);
	CHECK(forma_window_find_widget(win, "pop2_msg") == msg, "find(pop2_msg) != императивный виджет");
	FormaRect mb = {0};
	CHECK(forma_widget_get_bounds(msg, &mb), "forma_widget_get_bounds(pop2_msg)");
	CHECK(mb.width > 1.0f, "императивный контент не разложен");
	printf("[ok] pop2_msg: bounds %gx%g\n", mb.width, mb.height);

	/* --- 3. Уничтожение панелей ------------------------------------------- */
	/* В Rust это close_popup(id) -> Drop -> forma_popup_destroy + снятие
	 * дескрипторов реестра; здесь — один явный вызов и проверка имён. */
	CHECK(forma_popup_destroy(menu), "forma_popup_destroy (декларативная)");
	CHECK(forma_popup_destroy(panel), "forma_popup_destroy (императивная)");
	CHECK(forma_window_find_widget(win, "pop1_ok") == NULL, "контент уничтоженной панели резолвится");
	CHECK(forma_window_find_widget(win, "pop2_msg") == NULL, "имя императивного контента не освобождено");
	CHECK(forma_window_find_widget(win, "anchor_btn") == anchor, "дерево окна пострадало от destroy");
	frame(win);
	CHECK(forma_window_is_open(win), "окно закрылось вместе с панелями");
	printf("[ok] destroy: имена панелей освобождены, дерево окна цело\n");

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex07_popup_panel\n");
	return 0;
}
