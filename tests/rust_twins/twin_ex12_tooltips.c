/*
 * twin_ex12_tooltips.c — C-двойник примера 12 (тултипы).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex12_tooltips.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (head/act с
 * декларативными .tooltip, note без него) -> forma_window_get_tooltip_style
 * (пустой стиль = все unset) -> forma_window_set_tooltip_style(style) +
 * обратное чтение -> forma_widget_set_tooltip/get (перезапись, пустая строка,
 * UTF-8) -> 3 кадра -> forma_window_set_tooltip_style(NULL) + чтение unset ->
 * request_close -> destroy.
 *
 * Дополнительно (то, чего безопасный слой Rust не умеет):
 *   a forma_widget_set_tooltip(w, NULL) — настоящее УДАЛЕНИЕ tooltip:
 *       get возвращает NULL, а не пустую строку (unset != "" != 0);
 *     стиль с .font = forma_font_ref(font): ядро возвращает font.value ==
 *       загруженному шрифту, тогда как Rust-readback всегда даёт font=None.
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex12_tooltips.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex12_tooltips.exe
 * Окно не показывается, мышь не перехватывается.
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

/* Все поля стиля — unset. */
static int style_all_unset(const FormaTooltipStyle *s) {
	return !s->background.set && !s->text_color.set && !s->font.set && !s->font_size.set
		&& !s->padding.set && !s->rounding.set && !s->max_width.set && !s->delay.set;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — tooltips"),
		.width = 420,
		.height = 280,
		.root_color = forma_color_hex("#0e1526")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);
	}

	FormaWidget *root_slot = NULL, *head_slot = NULL, *act_slot = NULL, *note_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(8.0f),
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("head"), .text = forma_string("telemetry bus"),
				.font_size = forma_metric(18.0f),
				.tooltip = forma_string("primary telemetry bus"), .out = &head_slot),
			FuiButton(.name = forma_string("act"), .text = forma_string("Engage"),
				.tooltip = forma_string("declared tooltip"),
				.rounding = forma_rounding(6.0f), .out = &act_slot),
			FuiInput(.name = forma_string("note"), .placeholder = forma_string("remarks"),
				.out = &note_slot))));
	if (built.error != FORMA_UI_OK) return fail(forma_ui_error_name(built.error));
	if (!head_slot || !act_slot || !note_slot) return fail("слоты .out не заполнены");

	/* Резолв по имени = дескриптор сборки (тот же контракт, что в примере 04). */
	if (act_slot != forma_window_find_widget(win, "act")) return fail("find_widget(act) != out");

	/* 1. Стиль по умолчанию: ни одно поле не помечено set. */
	FormaTooltipStyle fresh = {0};
	if (!forma_window_get_tooltip_style(win, &fresh)) return fail("forma_window_get_tooltip_style");
	if (!style_all_unset(&fresh)) return fail("нетронутый стиль вернул set-флаги");
	printf("[ok] default style: все поля unset (background/text/font/size/padding/rounding/max_width/delay)\n");

	/* 2. Кастомный стиль (без font — он проверяется на шаге 5) -> точное эхо. */
	FormaTooltipStyle want = {0};
	want.background = forma_color_hex("#101828");
	want.text_color = forma_color_hex("#e6edf7");
	want.font_size = forma_metric(14.0f);
	want.padding = forma_padding_xy(8.0f, 4.0f);
	want.rounding = forma_rounding(4.0f);
	want.max_width = forma_metric(240.0f);
	want.delay = forma_duration_ms(200.0);
	if (!forma_window_set_tooltip_style(win, &want)) return fail("forma_window_set_tooltip_style");
	FormaTooltipStyle got = {0};
	if (!forma_window_get_tooltip_style(win, &got)) return fail("forma_window_get_tooltip_style после set");
	if (!got.background.set || !forma_color_eq(got.background, want.background))
		return fail("background стиля не вернулся");
	if (!got.text_color.set || !forma_color_eq(got.text_color, want.text_color))
		return fail("text_color стиля не вернулся");
	if (!got.font_size.set || got.font_size.value != 14.0f) return fail("font_size не вернулся");
	if (!got.padding.set || got.padding.left != 8.0f || got.padding.top != 4.0f)
		return fail("padding не вернулся");
	if (!got.rounding.set || got.rounding.value != 4.0f) return fail("rounding не вернулся");
	if (!got.max_width.set || got.max_width.value != 240.0f) return fail("max_width не вернулся");
	if (!got.delay.set || got.delay.seconds != 0.2) return fail("delay не вернулся секундами");
	printf("[ok] стиль эхом: rounding=%g max_width=%g delay=%gs padding=(%g,%g)\n",
		(double)got.rounding.value, (double)got.max_width.value, got.delay.seconds,
		(double)got.padding.left, (double)got.padding.top);

	/* 3. Декларативный tooltip читается императивным get; перезапись — not append. */
	const char *t = forma_widget_get_tooltip(act_slot);
	if (!t || strcmp(t, "declared tooltip") != 0) return fail("декларативный tooltip не прочитан");
	if (!forma_widget_set_tooltip(head_slot, "secondary bus")) return fail("forma_widget_set_tooltip");
	t = forma_widget_get_tooltip(head_slot);
	if (!t || strcmp(t, "secondary bus") != 0) return fail("перезапись tooltip не прочитана");
	printf("[ok] per-widget tooltip: act=\"%s\", head -> \"%s\"\n", "declared tooltip", t);

	/* 4. Пустая строка — хранимое значение, а не удаление. */
	if (!forma_widget_set_tooltip(note_slot, "")) return fail("forma_widget_set_tooltip(\"\")");
	t = forma_widget_get_tooltip(note_slot);
	if (!t || t[0] != '\0') return fail("пустой tooltip не сохранён (NULL вместо \"\")");
	printf("[ok] Some(\"\") != None: note хранит пустую строку (get != NULL)\n");

	/* 4a. Только C: явное удаление NULL'ом — unset возвращается. */
	if (!forma_widget_set_tooltip(note_slot, NULL)) return fail("forma_widget_set_tooltip(NULL)");
	if (forma_widget_get_tooltip(note_slot) != NULL)
		return fail("удаление не вернуло unset (get != NULL)");
	printf("[ok] удаление: forma_widget_set_tooltip(NULL) -> get NULL (unset != \"\")\n");

	/* 4b. UTF-8 хранится побайтово. */
	if (!forma_widget_set_tooltip(head_slot, "телеметрия · главный модуль"))
		return fail("forma_widget_set_tooltip(UTF-8)");
	t = forma_widget_get_tooltip(head_slot);
	if (!t || strcmp(t, "телеметрия · главный модуль") != 0) return fail("UTF-8 tooltip исказился");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	t = forma_widget_get_tooltip(act_slot);
	if (!t || strcmp(t, "declared tooltip") != 0) return fail("рендер съел декларативный tooltip");
	t = forma_widget_get_tooltip(head_slot);
	if (!t || strcmp(t, "телеметрия · главный модуль") != 0) return fail("рендер съел UTF-8 tooltip");
	printf("[ok] тултипы пережили 3 кадра\n");

	/* 5. Только C: стиль с font — ядро возвращает тот же handle (Rust-readback
	 *    font теряет, см. read_cfg_forma_tooltip_style). */
	if (font) {
		FormaTooltipStyle wfont = {0};
		wfont.font = forma_font_ref(font);
		wfont.font_size = forma_metric(13.0f);
		if (!forma_window_set_tooltip_style(win, &wfont)) return fail("set_tooltip_style(font)");
		FormaTooltipStyle r = {0};
		if (!forma_window_get_tooltip_style(win, &r)) return fail("get после font-style");
		if (!r.font.set || r.font.value != font)
			return fail("ядро не вернуло font стиля тем же handle");
		printf("[ok] style.font round-trip: value == загруженному шрифту (Rust так не умеет)\n");
	}

	/* 6. Сброс NULL'ом -> снова все unset (не нули и не theme-дефолты). */
	if (!forma_window_set_tooltip_style(win, NULL)) return fail("forma_window_set_tooltip_style(NULL)");
	FormaTooltipStyle reset = {0};
	if (!forma_window_get_tooltip_style(win, &reset)) return fail("get после сброса");
	if (!style_all_unset(&reset)) return fail("после сброса остались set-поля");
	printf("[ok] сброс стиля: все поля unset (None-эквивалент), поведение — по умолчанию\n");

	FormaRect rb;
	if (!forma_widget_get_bounds(act_slot, &rb) || rb.width <= 0.0f || rb.height <= 0.0f)
		return fail("layout btn_act не задался");
	printf("[ok] act bounds = %gx%g\n", (double)rb.width, (double)rb.height);

	forma_window_request_close(win);
	forma_window_render(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex12_tooltips\n");
	return 0;
}
