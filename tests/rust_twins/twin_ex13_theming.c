/*
 * twin_ex13_theming.c — C-двойник примера 13 (тематизация).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex13_theming.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> FormaColor-математика
 * (hex/lighten/darken/mix/hue_rotate/distance/contrast/invert/to_hex) ->
 * forma_ui_build (root/label/button/input с палитрой) ->
 * forma_input_get(border) -> forma_button_set / forma_button_get ->
 * forma_box_get/set -> forma_widget_clear_background -> rounding/font_size ->
 * 3 кадра -> request_close -> destroy.
 *
 * Дополнительно (то, чего безопасный слой Rust не выражает):
 *    FormaEffects: gauss backdrop через forma_box_set, точный round-trip
 *      через forma_box_get, отказ радиуса > FORMA_GAUSS_BACKDROP_MAX_RADIUS,
 *      снятие forma_effects_clear();
 *    forma_button_clear_text_color/hover_background/active_background:
 *      после clear соответствующие поля get отдают unset (set=false),
 *      а НЕ чёрный цвет.
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex13_theming.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex13_theming.exe
 * Окно не показывается, мышь не перехватывается.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "forma/forma.h"

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static const char *hex(FormaColor c) {
	static char buf[4][10];
	static int slot;
	slot = (slot + 1) & 3;
	if (!forma_color_format_hex(c, buf[slot], sizeof buf[slot])) return "<unset>";
	return buf[slot];
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — theme pass"),
		.width = 420,
		.height = 300,
		.root_color = forma_color_hex("#05070d")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);
	}

	/* --- палитра: те же вызовы ядра, что делает безопасный слой ------------ */
	FormaColor base = forma_color_hex("#2878ff");
	if (!base.set) return fail("forma_color_hex");
	char back[10];
	if (!forma_color_format_hex(base, back, sizeof back) || strcmp(back, "#2878ff") != 0)
		return fail("hex round-trip сломался");
	FormaColor light = forma_color_lighten(base, 0.12f);
	FormaColor dark = forma_color_darken(base, 0.10f);
	if (forma_color_to_oklab(light).l <= forma_color_to_oklab(base).l)
		return fail("lighten не осветлил (OKLab L)");
	if (forma_color_to_oklab(dark).l >= forma_color_to_oklab(base).l)
		return fail("darken не затемнил (OKLab L)");
	FormaColor hover = forma_color_mix(base, dark, 0.5f, FORMA_COLOR_MIX_OKLAB);
	FormaColor active = forma_color_darken(base, 0.25f);
	if (forma_color_distance(base, forma_color_hue_rotate(base, 0.0f)) >= 1e-6f)
		return fail("hue_rotate(0) не тождественен");
	if (forma_color_distance(base, forma_color_hue_rotate(base, 120.0f)) <= 0.05f)
		return fail("hue_rotate(120) не изменил цвет");
	FormaColor white = forma_color_hex("#ffffff");
	if (forma_color_contrast(white, base) <= 1.5f) return fail("контраст бел/синий нечитаем");
	FormaColor inv = forma_color_invert(base);
	if (fabsf(inv.a - base.a) > 1e-6f) return fail("invert задел альфу");
	/* Unset-грамматика: операции над unset дают unset, in_srgb(unset) — true. */
	FormaColor unset = forma_color_unset();
	if (forma_color_lighten(unset, 0.5f).set) return fail("lighten(unset) стал set");
	if (!forma_color_in_srgb(unset)) return fail("in_srgb(unset) != true");
	if (forma_color_luminance(unset) != 0.0f) return fail("luminance(unset) != 0");
	printf("[ok] palette: base=%s light=%s dark=%s hover=%s\n",
		hex(base), hex(light), hex(dark), hex(hover));

	FormaColor panel = forma_color_hex("#101828");
	FormaWidget *root_slot = NULL, *caption_slot = NULL, *cta_slot = NULL, *search_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(20.0f),
		.spacing = forma_spacing(10.0f),
		.background = panel,
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("caption"), .text = forma_string("engine status"),
				.font_size = forma_metric(16.0f), .text_color = light, .out = &caption_slot),
			FuiButton(.name = forma_string("cta"), .text = forma_string("Ignite"),
				.size.width = forma_size_fill(), .background = base,
				.rounding = forma_rounding(8.0f), .out = &cta_slot),
			FuiInput(.name = forma_string("search"), .placeholder = forma_string("filter systems"),
				.border = forma_border(base, forma_metric(1.5f)),
				.rounding = forma_rounding(6.0f), .out = &search_slot))));
	if (built.error != FORMA_UI_OK) return fail(forma_ui_error_name(built.error));
	if (!root_slot || !cta_slot || !search_slot) return fail("слоты .out не заполнены");

	/* 1. Декларативный цвет читается обратно без потерь. */
	FormaInputConfig sc = {0};
	if (!forma_input_get(search_slot, &sc)) return fail("forma_input_get");
	if (!sc.border.color.set || !forma_color_eq(sc.border.color, base))
		return fail("border_color input не вернулся");
	if (!sc.border.width.set || sc.border.width.value != 1.5f) return fail("border_width не вернулся");

	/* 2. Императивный проход темы (forma_button_set) — частичный set. */
	if (!forma_button_set(cta_slot, forma_button_config(
			.hover_background = hover,
			.active_background = active,
			.text_color = white,
			.hover_text_color = light,
			.active_text_color = dark,
			.border = forma_border(dark, forma_metric(1.0f)))))
		return fail("forma_button_set отказал");
	FormaButtonConfig bc = {0};
	if (!forma_button_get(cta_slot, &bc)) return fail("forma_button_get");
	if (!forma_color_eq(bc.background, base)) return fail("declarative background потерен после set");
	if (!forma_color_eq(bc.hover_background, hover)) return fail("hover_background не вернулся");
	if (!forma_color_eq(bc.active_background, active)) return fail("active_background не вернулся");
	if (!forma_color_eq(bc.text_color, white)) return fail("text_color не вернулся");
	if (!forma_color_eq(bc.border.color, dark) || bc.border.width.value != 1.0f)
		return fail("border после button_set не вернулся");
	if (!bc.rounding.set || bc.rounding.value != 8.0f) return fail("rounding декларации не вернулся");
	printf("[ok] button_set/get: hover=%s active=%s border=%s rounding=%g\n",
		hex(bc.hover_background), hex(bc.active_background), hex(bc.border.color),
		(double)bc.rounding.value);

	/* 3. Контейнер: box_get -> box_set (частично) -> clear_background. */
	FormaBoxConfig xc = {0};
	if (!forma_box_get(root_slot, &xc) || !forma_color_eq(xc.background, panel))
		return fail("box background декларации не вернулся");
	if (!forma_box_set(root_slot, &(FormaBoxConfig){ .background = active }))
		return fail("forma_box_set отказал");
	xc = (FormaBoxConfig){0};
	if (!forma_box_get(root_slot, &xc) || !forma_color_eq(xc.background, active))
		return fail("forma_box_set не применился");
	if (!forma_widget_clear_background(root_slot)) return fail("forma_widget_clear_background");
	xc = (FormaBoxConfig){0};
	if (!forma_box_get(root_slot, &xc) || xc.background.set)
		return fail("clear_background оставил set-цвет (unset != 0 нарушен)");
	printf("[ok] box: set active -> clear -> background.set == false (None, не чёрный)\n");

	/* 4. Общие свойства: rounding и font_size. */
	if (!forma_widget_set_rounding(cta_slot, 10.0f)) return fail("forma_widget_set_rounding");
	if (forma_widget_get_rounding(cta_slot) != 10.0f) return fail("rounding не вернулся");
	if (font) {
		if (!forma_widget_set_font_size(caption_slot, 20.0f)) return fail("forma_widget_set_font_size");
		float fs = forma_widget_get_font_size(caption_slot);
		if (fabsf(fs - 20.0f) > 0.01f) return fail("font_size не вернулся");
		printf("[ok] rounding(cta)=10, font_size(caption)=%g\n", (double)fs);
	} else {
		fprintf(stderr, "[skip] font_size без loaded font\n");
	}

	/* 5. Точное сравнение и форматирование — палитра детерминирована. */
	if (!forma_color_eq(base, forma_color_hex("#2878ff"))) return fail("hex конструктор не детерминирован");
	if (!forma_color_close(light, forma_color_lighten(base, 0.12f), 0.0f))
		return fail("lighten необратим (close tol 0)");
	if (forma_color_in_srgb(base) != true) return fail("in_srgb(set) сломался");
	/* OKLCh вне гамута -> clip_srgb возвращает в sRGB и меняет цвет. */
	FormaColor out_gamut = forma_color_oklch(0.7f, 0.4f, 250.0f, 1.0f);
	if (out_gamut.set && !forma_color_in_srgb(out_gamut)) {
		FormaColor clipped = forma_color_clip_srgb(out_gamut);
		if (!clipped.set || !forma_color_in_srgb(clipped)) return fail("clip_srgb не вернул в гамут");
		if (forma_color_distance(out_gamut, clipped) <= 0.0f) return fail("clip не изменил цвет");
		printf("[ok] clip_srgb: %s -> %s (in gamut)\n", hex(out_gamut), hex(clipped));
	}

	/* 6. Только C: FormaEffects (gauss backdrop) на box — Rust-слой поля не
	 *    имеет (лакуна), поэтому эффект показан здесь полным циклом. */
	FormaEffects on = forma_effects(forma_effect_gauss_backdrop(forma_metric(14.0f)));
	if (!forma_box_set(root_slot, &(FormaBoxConfig){ .effects = on }))
		return fail("forma_box_set(effects) отказал");
	xc = (FormaBoxConfig){0};
	if (!forma_box_get(root_slot, &xc) || !xc.effects.set || xc.effects.count != 1
		|| xc.effects.items[0].type != FORMA_EFFECT_GAUSS_BACKDROP
		|| xc.effects.items[0].value.gauss_backdrop.radius.value != 14.0f)
		return fail("effects round-trip рассогласован");
	/* Радиус за пределами гарантии ядра отклоняется, состояние не мутирует. */
	FormaEffects over = forma_effects(
		forma_effect_gauss_backdrop(forma_metric(FORMA_GAUSS_BACKDROP_MAX_RADIUS + 1.0f)));
	if (forma_box_set(root_slot, &(FormaBoxConfig){ .effects = over }))
		return fail("радиус > 64 принят");
	xc = (FormaBoxConfig){0};
	if (!forma_box_get(root_slot, &xc) || xc.effects.count != 1
		|| xc.effects.items[0].value.gauss_backdrop.radius.value != 14.0f)
		return fail("отказ записался в состояние");
	/* Явное снятие. */
	if (!forma_box_set(root_slot, &(FormaBoxConfig){ .effects = forma_effects_clear() }))
		return fail("forma_effects_clear отказал");
	xc = (FormaBoxConfig){0};
	if (!forma_box_get(root_slot, &xc) || !xc.effects.set || xc.effects.count != 0)
		return fail("effects не сняты");
	printf("[ok] effects: gauss(14) round-trip, radius>64 отклонён, clear -> count 0\n");

	/* 7. Только C: button clear_* возвращают поля в unset. */
	if (!forma_button_clear_hover_background(cta_slot) || !forma_button_clear_text_color(cta_slot))
		return fail("forma_button_clear_* отказал");
	bc = (FormaButtonConfig){0};
	if (!forma_button_get(cta_slot, &bc)) return fail("forma_button_get после clear");
	if (bc.hover_background.set) return fail("clear_hover_background оставил set (ожидан unset)");
	if (bc.text_color.set) return fail("clear_text_color оставил set");
	if (!bc.active_background.set || !forma_color_eq(bc.active_background, active))
		return fail("clear соседнего поля задел active_background");
	printf("[ok] clear_*: hover/text -> unset, active устоял\n");
	/* Возврат темы для финальной сверки после кадров. */
	if (!forma_button_set(cta_slot, forma_button_config(.hover_background = hover, .text_color = white)))
		return fail("forma_button_set (возврат темы)");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	/* Рендер не мутирует тему. */
	bc = (FormaButtonConfig){0};
	if (!forma_button_get(cta_slot, &bc) || !forma_color_eq(bc.hover_background, hover))
		return fail("рендер изменил hover_background");

	FormaRect rb;
	if (!forma_widget_get_bounds(cta_slot, &rb) || rb.width <= 100.0f)
		return fail("cta Fill не разложился");
	printf("[ok] cta bounds = %gx%g\n", (double)rb.width, (double)rb.height);

	forma_window_request_close(win);
	forma_window_render(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex13_theming\n");
	return 0;
}
