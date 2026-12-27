/*
 * twin_color.c — побитовое доказательство «Rust = C» для зеркала forma_color_*
 * .
 *
 * Вызывает те же функции ядра через публичные заголовки, что и безопасный
 * слой rust/forma/src/color.rs, и печатает таблицу `key|field|value`, где
 * float — шестнадцатеричное побитовое представление (IEEE-754), bool — 0/1,
 * строки — как есть. Rust-тест forma/tests/color.rs воспроизводит ровно
 * те же вызовы через безопасные обёртки и требует совпадения всех строк.
 *
 * Сборка (из корня репозитория):
 *   gcc twin_color.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_color.exe
 * Запуск: PATH должен содержать каталог с forma_test_shared.dll.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "forma/forma.h"

static void pf(const char *k, const char *f, float v) {
	unsigned u;
	memcpy(&u, &v, sizeof u);
	printf("%s|%s|%08x\n", k, f, u);
}

static void pc(const char *k, FormaColor c) {
	pf(k, "r", c.r);
	pf(k, "g", c.g);
	pf(k, "b", c.b);
	pf(k, "a", c.a);
	printf("%s|set|%d\n", k, c.set ? 1 : 0);
}

static void p3(const char *k, float x, float y, float z) {
	pf(k, "0", x);
	pf(k, "1", y);
	pf(k, "2", z);
}

static void pb(const char *k, const char *f, int v) {
	printf("%s|%s|%d\n", k, f, v);
}

static void ps(const char *k, const char *f, const char *s) {
	printf("%s|%s|%s\n", k, f, s);
}

static const float F_NAN = (float)NAN;
static const float F_INF = (float)INFINITY;

int main(void) {
	/* --- конструкторы --- */
	pc("linear_rgb", forma_color_linear_rgb(0.2f, 0.4f, 0.6f));
	pc("linear_rgba", forma_color_linear_rgba(0.2f, 0.4f, 0.6f, 0.5f));
	pc("rgb", forma_color_rgb((uint8_t)255, (uint8_t)128, (uint8_t)0));
	pc("rgbf", forma_color_rgbf(1.0f, 0.5f, 0.0f));
	pc("rgbaf", forma_color_rgbaf(0.0f, 1.0f, 0.5f, 0.25f));
	pc("hsl", forma_color_hsl(120.0f, 1.0f, 0.5f));
	pc("hsla", forma_color_hsla(210.0f, 0.6f, 0.4f, 0.75f));
	pc("hsv", forma_color_hsv(300.0f, 0.8f, 0.9f));
	pc("hsva", forma_color_hsva(45.0f, 0.5f, 0.5f, 0.3f));
	pc("hwb", forma_color_hwb(90.0f, 0.2f, 0.3f));
	pc("hwba", forma_color_hwba(270.0f, 0.1f, 0.1f, 0.6f));
	pc("xyz", forma_color_xyz(0.4f, 0.5f, 0.6f, 1.0f));
	pc("lab", forma_color_lab(53.0f, 80.0f, 67.0f, 1.0f));
	pc("lch", forma_color_lch(53.0f, 94.0f, 40.0f, 1.0f));
	pc("oklab", forma_color_oklab(0.7f, -0.1f, 0.15f, 1.0f));
	pc("oklch", forma_color_oklch(0.7f, 0.18f, 145.0f, 0.9f));
	pc("display_p3", forma_color_display_p3(1.0f, 0.0f, 0.0f));
	pc("display_p3a", forma_color_display_p3a(0.0f, 1.0f, 0.0f, 0.5f));

	/* --- единый контракт входов (RD-04): NaN/±Inf и клампы домена --- */
	pc("hsla_nan_a", forma_color_hsla(0.0f, 0.0f, 0.0f, F_NAN));
	pc("linear_rgb_nan", forma_color_linear_rgb(F_NAN, 0.0f, 0.0f));
	pc("linear_rgb_inf", forma_color_linear_rgba(0.0f, F_INF, 0.0f, 1.0f));
	pc("rgbaf_clamp", forma_color_rgbaf(-1.0f, 2.0f, 0.5f, 3.0f));
	pc("xyz_clamp", forma_color_xyz(2.0f, -1.0f, 0.5f, 1.0f));
	pc("hsl_angle", forma_color_hsl(400.0f, 0.5f, 0.5f));

	/* --- декомпозиции: эталонные цвета + unset --- */
	FormaColor red8 = forma_color_rgb((uint8_t)255, (uint8_t)0, (uint8_t)0);
	FormaColor mid = forma_color_oklch(0.7f, 0.18f, 145.0f, 0.9f);
	FormaColor un = forma_color_unset();
	FormaLinearRGB lr = forma_color_to_linear(mid);
	p3("to_linear_mid", lr.r, lr.g, lr.b);
	FormaXYZ xx = forma_color_to_xyz(mid);
	p3("to_xyz_mid", xx.x, xx.y, xx.z);
	FormaLab lb = forma_color_to_lab(red8);
	p3("to_lab_red", lb.l, lb.a, lb.b);
	FormaLab lbu = forma_color_to_lab(un);
	p3("to_lab_unset", lbu.l, lbu.a, lbu.b);
	FormaLCh lc = forma_color_to_lch(red8);
	p3("to_lch_red", lc.l, lc.c, lc.h_deg);
	FormaOKLab ol = forma_color_to_oklab(red8);
	p3("to_oklab_red", ol.l, ol.a, ol.b);
	FormaOKLCh oc = forma_color_to_oklch(mid);
	p3("to_oklch_mid", oc.l, oc.c, oc.h_deg);
	FormaHSL hs = forma_color_to_hsl(red8);
	p3("to_hsl_red", hs.h_deg, hs.s, hs.l);
	FormaHSL hsu = forma_color_to_hsl(un);
	p3("to_hsl_unset", hsu.h_deg, hsu.s, hsu.l);
	FormaHSV hv = forma_color_to_hsv(mid);
	p3("to_hsv_mid", hv.h_deg, hv.s, hv.v);
	FormaHWB hw = forma_color_to_hwb(mid);
	p3("to_hwb_mid", hw.h_deg, hw.w, hw.b);
	FormaDisplayP3 dp = forma_color_to_display_p3(mid);
	p3("to_p3_mid", dp.r, dp.g, dp.b);

	/* --- операции --- */
	FormaColor green8 = forma_color_rgb((uint8_t)0, (uint8_t)255, (uint8_t)0);
	FormaColor mixa = forma_color_oklch(0.7f, 0.16f, 30.0f, 1.0f);
	FormaColor mixb = forma_color_oklch(0.5f, 0.19f, 260.0f, 0.5f);
	pc("mix_srgb", forma_color_mix(red8, green8, 0.35f, FORMA_COLOR_MIX_SRGB));
	pc("mix_linear", forma_color_mix(red8, green8, 0.35f, FORMA_COLOR_MIX_LINEAR));
	pc("mix_oklab", forma_color_mix(mixa, mixb, 0.5f, FORMA_COLOR_MIX_OKLAB));
	pc("mix_oklch", forma_color_mix(mixa, mixb, 0.5f, FORMA_COLOR_MIX_OKLCH));
	pc("mix_unset_space", forma_color_mix(mixa, mixb, 0.5f, FORMA_COLOR_MIX_UNSET));
	pc("mix_t0", forma_color_mix(mixa, mixb, -5.0f, FORMA_COLOR_MIX_SRGB));
	pc("mix_t1", forma_color_mix(mixa, mixb, 9.0f, FORMA_COLOR_MIX_SRGB));
	pc("mix_unset_arg", forma_color_mix(red8, un, 0.5f, FORMA_COLOR_MIX_SRGB));
	pc("lighten", forma_color_lighten(red8, 0.2f));
	pc("lighten_nan", forma_color_lighten(red8, F_NAN));
	pc("darken", forma_color_darken(mid, 0.3f));
	pc("saturate", forma_color_saturate(mid, 1.5f));
	pc("saturate0", forma_color_saturate(mid, 0.0f));
	pc("hue_rotate", forma_color_hue_rotate(mid, 90.0f));
	pc("hue_rotate_neg", forma_color_hue_rotate(mid, -400.0f));
	pc("invert", forma_color_invert(mid));
	pc("grayscale", forma_color_grayscale(mid));
	pc("complementary", forma_color_complementary(mid));
	pc("over", forma_color_over(forma_color_rgba((uint8_t)255, (uint8_t)0, (uint8_t)0, (uint8_t)128), green8));
	pc("over_unset", forma_color_over(red8, un));
	pc("lighten_unset", forma_color_lighten(un, 0.2f));

	/* --- метрики --- */
	pf("luminance_red", "v", forma_color_luminance(red8));
	pf("luminance_unset", "v", forma_color_luminance(un));
	pf("contrast_rg", "v", forma_color_contrast(red8, green8));
	pf("contrast_unset", "v", forma_color_contrast(un, red8));
	pf("distance_rg", "v", forma_color_distance(red8, green8));
	pf("distance_unset", "v", forma_color_distance(un, red8));
	pf("de2000_rg", "v", forma_color_delta_e2000(red8, green8));
	pf("de2000_self", "v", forma_color_delta_e2000(mid, mid));
	pf("de2000_unset", "v", forma_color_delta_e2000(un, red8));

	/* --- предикаты --- */
	pb("close_same", "v", forma_color_close(red8, red8, 0.0f));
	pb("close_far", "v", forma_color_close(red8, green8, 0.05f));
	pb("close_unset_pair", "v", forma_color_close(un, un, 0.0f));
	pb("in_srgb_red", "v", forma_color_in_srgb(red8));
	pb("in_srgb_out", "v", forma_color_in_srgb(mixa));
	pb("in_srgb_unset", "v", forma_color_in_srgb(un));
	pc("clip_out", forma_color_clip_srgb(mixa));
	pc("clip_in", forma_color_clip_srgb(red8));
	pc("clip_unset", forma_color_clip_srgb(un));

	/* --- hex-форматирование (буфер 16; случай нехватки — ёмкость 9) --- */
	{
		char buf[16];
		memset(buf, '?', sizeof buf);
		buf[15] = '\0';
		pb("fmt_red", "ok", forma_color_format_hex(red8, buf, sizeof buf) ? 1 : 0);
		ps("fmt_red", "s", buf);
		memset(buf, '?', sizeof buf);
		buf[15] = '\0';
		pb("fmt_mid", "ok", forma_color_format_hex(mid, buf, sizeof buf) ? 1 : 0);
		ps("fmt_mid", "s", buf);
		memset(buf, '?', sizeof buf);
		buf[15] = '\0';
		pb("fmt_unset", "ok", forma_color_format_hex(un, buf, sizeof buf) ? 1 : 0);
		ps("fmt_unset", "s", buf);
		memset(buf, '?', sizeof buf);
		buf[15] = '\0';
		pb("fmt_small_cap", "ok", forma_color_format_hex(red8, buf, 9) ? 1 : 0);
		ps("fmt_small_cap", "s", buf);
	}
	return 0;
}
