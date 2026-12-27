/*
 * twin_ex06_rebuild_tabs.c — C-двойник примера 06 (пересборка вкладок).
 *
 * Та же последовательность, что в rust/examples/ex06_rebuild_tabs.rs:
 * forma_window_create -> forma_font_load/forma_window_set_font -> forma_ui_build
 * (tab1) -> кадры -> forma_ui_build с занятым именем -> forma_ui_build (tab2,
 * уникальные имена) -> возврат на tab1 -> дубликаты имён -> request_close ->
 * forma_window_destroy.
 *
 * Двойник показывает, где заканчивается помощь безопасного слоя. Ядро проверяет
 * уникальность имени при создании виджета (forma_widget_name_stage,
 * core/widgets/forma_widget.c:167-187), а порядок forma_ui_build таков: корень
 * создаётся и ставится (forma_window_set_root уничтожает прежнее дерево) ДО
 * построения детей. Поэтому:
 *   A) занятое имя КОРНЯ -> FORMA_UI_ERR_CREATE, прежнее дерево цело (отказ до
 *      установки корня);
 *   B) занятое имя РЕБЁНКА -> FORMA_UI_OK: корень заменён, имя перешло новому
 *      ребёнку, а прежнее дерево уничтожено заменой корня (замер probe_b6.c).
 *      То есть C-API не даёт ни атомарности, ни отказа на конфликт имён у
 *      детей — он лишь освобождает имя вместе со старым объектом.
 * Rust-слой случай B предотвращает до вызова ядра (FormaError::NameOccupied), и
 * именно поэтому пример 06 на Rust переживает отказ атомарно.
 *
 * префикс __fui_ ядро резервировать не знает как: forma_widget_name_valid
 * допускает его, отказ слоя — только у SDK (FormaError::ReservedName).
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex06_rebuild_tabs.c -I libs/include \
 *       -L libs -lforma_test_shared -o ../c/twin_ex06_rebuild_tabs.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static void frame(FormaWindow *win) {
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
}

/* Дерево вкладки 1: корень + 3 потомка. */
static FormaUIResult build_tab1(FormaWindow *win, const char *root_name, FormaWidget **root_out,
                                FormaWidget **title_out, FormaWidget **name_out, FormaWidget **ok_out) {
	return forma_ui_build(win, FuiBox(
		.name = forma_string(root_name),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(14.0f),
		.spacing = forma_spacing(8.0f),
		.out = root_out,
		FuiChildren(
			FuiLabel(.name = forma_string("tab1_title"), .text = forma_string("Сетка"),
				.font_size = forma_metric(18.0f), .out = title_out),
			FuiInput(.name = forma_string("tab1_name"), .placeholder = forma_string("имя пресета"),
				.max_length = forma_count(24), .out = name_out),
			FuiButton(.name = forma_string("tab1_ok"), .text = forma_string("Применить"),
				.out = ok_out))));
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Tabs"),
		.width = 440,
		.height = 300,
		.root_color = forma_color_hex("#141a22")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	}

	FormaWidget *r1 = NULL, *title = NULL, *preset = NULL, *okb = NULL;
	FormaUIResult b = build_tab1(win, "tab1_root", &r1, &title, &preset, &okb);
	if (b.error != FORMA_UI_OK) return fail(forma_ui_error_name(b.error));
	frame(win);
	if (forma_window_find_widget(win, "tab1_title") != title) return fail("find != out");
	if (forma_window_get_root(win) != r1) return fail("forma_window_get_root != out корня");
	printf("[ok] tab1: узлов в дереве = 4, корень = %s\n",
		forma_widget_get_name(forma_window_get_root(win)));

	/* A) Занятое имя корня: отказ до установки — прежнее дерево цело. */
	FormaWidget *ghost = NULL;
	FormaUIResult a = forma_ui_build(win, FuiBox(
		.name = forma_string("tab1_root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.out = &ghost,
		FuiChildren(FuiLabel(.name = forma_string("tab_other")))));
	if (a.error != FORMA_UI_ERR_CREATE) return fail("A: ожидался FORMA_UI_ERR_CREATE");
	if (ghost != NULL) return fail("A: .out обязан быть очищен на отказе");
	if (forma_window_get_root(win) != r1 || !title) return fail("A: прежнее дерево повреждено");
	if (forma_window_find_widget(win, "tab1_title") != title) return fail("A: имя живого виджета потеряно");
	printf("[ok] A занятое имя корня -> ERR_CREATE, прежнее дерево цело\n");

	/* Имена в lower_snake по грамматике ядра; проверка формата — публичный вызов. */
	if (!forma_widget_name_valid("tab1_title") || forma_widget_name_valid("Tab1"))
		return fail("forma_widget_name_valid ведёт себя не по грамматике");

	/* B) Занятое имя РЕБЁНКА при живом прежнем дереве: ядро сборку НЕ
	 * отклоняет. Замер probe_b6.c: error = OK, корень заменён, а имя
	 * tab1_title перешло к новому ребёнку — прежнее дерево уничтожено при
	 * установке нового корня (forma_window.c:1293-1297: имя освобождается
	 * вместе с old-объектом). Неатомарность forma_ui_build = вопрос B2:
	 * безопасный слой catching это ДО вызова ядра preflight-проверкой
	 * (FormaError::NameOccupied в примере 06), C-API такой гарантии не даёт. */
	FormaWidget *r2 = NULL, *clash = NULL;
	FormaUIResult c = forma_ui_build(win, FuiBox(
		.name = forma_string("tab3_root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.out = &r2,
		FuiChildren(FuiLabel(.name = forma_string("tab1_title"), .text = forma_string("X"), .out = &clash))));
	if (c.error != FORMA_UI_OK) return fail("B: ядро обязано принять сборку с освобождённым именем");
	FormaWidget *installed = forma_window_get_root(win);
	if (!installed || installed != r2 || strcmp(forma_widget_get_name(installed), "tab3_root") != 0)
		return fail("B: корень не заменён");
	if (clash == NULL || forma_window_find_widget(win, "tab1_title") != clash)
		return fail("B: имя ребёнка не перешло новому узлу");
	printf("[ok] B занятое имя ребёнка -> OK: корень = %s, имя перешло новому узлу "
		"(неатомарность forma_ui_build, в Rust её закрывает preflight)\n",
		forma_widget_get_name(installed));

	/* Восстановление — повторный forma_ui_build (forma_ui.h:836-839). */
	FormaWidget *r4 = NULL;
	FormaUIResult rec = forma_ui_build(win, FuiBox(
		.name = forma_string("tab4_root"), .direction = FORMA_DIRECTION_VERTICAL, .out = &r4));
	if (rec.error != FORMA_UI_OK || forma_window_get_root(win) != r4)
		return fail("восстановление после отказа не удалось");
	frame(win);

	/* Вкладка 2 с уникальными именами. */
	FormaWidget *r_2 = NULL, *grid = NULL, *scale = NULL;
	FormaUIResult b2 = forma_ui_build(win, FuiBox(
		.name = forma_string("tab2_root"),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.spacing = forma_spacing(12.0f),
		.out = &r_2,
		FuiChildren(
			FuiCheckbox(.name = forma_string("tab2_grid"), .checked = forma_bool(true), .out = &grid),
			FuiSlider(.name = forma_string("tab2_scale"),
				.min = forma_float(1.0f), .max = forma_float(4.0f),
				.value = forma_float(2.0f), .step = forma_float(0.5f), .out = &scale))));
	if (b2.error != FORMA_UI_OK) return fail(forma_ui_error_name(b2.error));
	frame(win);
	if (forma_window_find_widget(win, "tab1_title") != NULL) return fail("имена tab1 не освобождены");
	FormaCheckboxConfig cc = {0};
	if (!forma_checkbox_get(grid, &cc) || !cc.checked.set || !cc.checked.value)
		return fail("tab2_grid: checked прочитан неверно");
	printf("[ok] tab2: 3 узла, имена tab1 освобождены, checkbox = true\n");

	/* Возврат на tab1: освобождённые имена снова свободны. */
	FormaWidget *r1b = NULL, *title_b = NULL, *preset_b = NULL, *ok_b = NULL;
	FormaUIResult back = build_tab1(win, "tab1_root", &r1b, &title_b, &preset_b, &ok_b);
	if (back.error != FORMA_UI_OK) return fail("возврат на tab1 отказал");
	frame(win);
	FormaInputConfig ic = {0};
	if (!forma_input_get(preset_b, &ic) || strcmp(ic.placeholder.value, "имя пресета") != 0)
		return fail("tab1_name: placeholder прочитан неверно");
	printf("[ok] возврат на tab1: сборка теми же именами прошла\n");

	/* Reserved-префикс: ядро его не резервирует, отказывает только слой. */
	FormaWidget *rs = NULL;
	FormaUIResult reserved = forma_ui_build(win, FuiBox(
		.name = forma_string("__fui_sneak"), .direction = FORMA_DIRECTION_VERTICAL, .out = &rs));
	if (reserved.error != FORMA_UI_OK || forma_window_find_widget(win, "__fui_sneak") != rs)
		return fail("ядро обязано принимать имя __fui_* (резерв — только слой SDK)");
	printf("[ok] имя __fui_sneak принято ядром: ReservedName — проверка слоя\n");

	/* Дубликаты в одном дереве: второй узел тем же именем отвергнут ядром. */
	FormaWidget *d1 = NULL, *d2 = NULL;
	FormaUIResult dup = forma_ui_build(win, FuiBox(
		.name = forma_string("dup_root"), .direction = FORMA_DIRECTION_VERTICAL,
		.out = NULL,
		FuiChildren(
			FuiLabel(.name = forma_string("same"), .out = &d1),
			FuiLabel(.name = forma_string("same"), .out = &d2))));
	if (dup.error != FORMA_UI_ERR_CREATE) return fail("дубликат имени не отвергнут ядром");
	if (d1 != NULL || d2 != NULL) return fail("на отказе оба .out обязаны быть очищены");
	printf("[ok] дубликат имени в одном дереве -> ERR_CREATE (DuplicateName у слоя)\n");

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex06_rebuild_tabs\n");
	return 0;
}
