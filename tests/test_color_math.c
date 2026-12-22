/* R03 golden-тесты цветовой математики (публичный API, black-box).
 *
 * Эталоны — проверенный референс R03 (color_ref_results.txt, снапшот
 * 2026-12-16; независимая верификация verify_golden.py: 77/77 PASS,
 * REPORT.md §11.2). Хранение float32 даёт запас против 9-значных
 * golden: допуска 1e-6 для значений [0..1], 1e-4 для Lab-масштаба.
 *
 * Тест не создаёт окно: цветовой API не требует runtime.
 *
 * usage: test_color_math
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma_color.h>

static int fail(int code, const char *what, const char *detail) {
	fprintf(stderr, "test_color_math: %s (%s) [%d]\n", what, detail, code);
	return code;
}

static int close_f(float a, float b, float tol) {
	return fabs((double)a - (double)b) <= (double)tol;
}

static int check3f(float ar, float ag, float ab, float br, float bg, float bb, float tol) {
	return close_f(ar, br, tol) && close_f(ag, bg, tol) && close_f(ab, bb, tol);
}

static int format_color(FormaColor color, char out[16]) {
	memset(out, 0xAA, 16);
	return forma_color_format_hex(color, out, 16);
}

int forma_test_entry_test_color_math(int argc, char **argv) {
    (void)argc; (void)argv;
	char hex[16];
	FormaColor c;
	FormaXYZ xyz;
	FormaLab lab;
	FormaLCh lch;
	FormaOKLab ok;
	FormaOKLCh oklch;
	FormaHSL hsl;
	FormaHSV hsv;
	FormaHWB hwb;
	FormaDisplayP3 p3;

	/* 1. u8 decode якоря + set/alpha. */
	c = forma_color_rgb(255, 128, 0);
	if (!forma_color_is_set(c)) return fail(1, "rgb set", "255,128,0");
	if (!close_f(c.r, 1.0f, 1e-6f) || !close_f(c.g, 0.215860500f, 1e-6f) || !close_f(c.b, 0.0f, 1e-8f) || !close_f(c.a, 1.0f, 1e-8f))
		return fail(2, "rgb decode anchor", "srgb_dec(128) drifting");
	if (c.a != 1.0f) return fail(3, "alpha-less ctor must be opaque", "rgb");
	c = forma_color_rgba(1, 2, 3, 205);
	if (!close_f(c.a, 205.0f / 255.0f, 1e-6f)) return fail(4, "rgba alpha", "205/255");

	/* 2. Полный golden-вектор srgb(1.0, 0.5, 0.25) — color_ref_results §7. */
	c = forma_color_rgbf(1.0f, 0.5f, 0.25f);
	if (!check3f(c.r, c.g, c.b, 1.000000000f, 0.214041140f, 0.050876088f, 1e-6f))
		return fail(10, "golden lin", "srgb(1,0.5,0.25)");
	xyz = forma_color_to_xyz(c);
	if (!check3f(xyz.x, xyz.y, xyz.z, 0.498172350f, 0.369416874f, 0.093193647f, 1e-6f))
		return fail(11, "golden XYZ", "");
	lab = forma_color_to_lab(c);
	if (!check3f(lab.l, lab.a, lab.b, 67.233258844f, 44.370861635f, 55.365816448f, 1e-4f))
		return fail(12, "golden Lab", "");
	lch = forma_color_to_lch(c);
	if (!check3f(lch.l, lch.c, lch.h_deg, 67.233258844f, 70.951722976f, 51.290875315f, 1e-4f))
		return fail(13, "golden LCh", "");
	ok = forma_color_to_oklab(c);
	if (!check3f(ok.l, ok.a, ok.b, 0.734133314f, 0.122546956f, 0.122234469f, 1e-6f))
		return fail(14, "golden OKLab", "");
	oklch = forma_color_to_oklch(c);
	if (!check3f(oklch.l, oklch.c, oklch.h_deg, 0.734133314f, 0.173086746f, 44.926856413f, 1e-6f))
		return fail(15, "golden OKLCh", "");
	p3 = forma_color_to_display_p3(c);
	if (!check3f(p3.r, p3.g, p3.b, 0.936025283f, 0.527245211f, 0.311173169f, 1e-6f))
		return fail(16, "golden P3enc", "");
	hsl = forma_color_to_hsl(c);
	if (!check3f(hsl.h_deg, hsl.s, hsl.l, 20.0f, 1.0f, 0.625f, 1e-5f))
		return fail(17, "golden HSL", "");
	hsv = forma_color_to_hsv(c);
	if (!check3f(hsv.h_deg, hsv.s, hsv.v, 20.0f, 0.75f, 1.0f, 1e-5f))
		return fail(18, "golden HSV", "");
	hwb = forma_color_to_hwb(c);
	if (!check3f(hwb.h_deg, hwb.w, hwb.b, 20.0f, 0.25f, 0.0f, 1e-5f))
		return fail(19, "golden HWB", "");

	/* 3. Round-trip канон→носитель→канон (float32-хранение). */
	{
		FormaColor back = forma_color_oklab(ok.l, ok.a, ok.b, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-6f))
			return fail(20, "OKLab roundtrip", "float32 storage");
		back = forma_color_lab(lab.l, lab.a, lab.b, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-4f))
			return fail(21, "Lab roundtrip", "");
		back = forma_color_lch(lch.l, lch.c, lch.h_deg, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-4f))
			return fail(22, "LCh roundtrip", "");
		back = forma_color_hsla(hsl.h_deg, hsl.s, hsl.l, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-5f))
			return fail(23, "HSL roundtrip", "");
		back = forma_color_display_p3a(p3.r, p3.g, p3.b, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-6f))
			return fail(24, "P3 roundtrip", "");
		back = forma_color_xyz(xyz.x, xyz.y, xyz.z, c.a);
		if (!check3f(back.r, back.g, back.b, c.r, c.g, c.b, 1e-6f))
			return fail(25, "XYZ roundtrip", "");
	}

	/* 4. Опубликованные якоря Ottosson (5e-4 на float32-хранении). */
	{
		FormaOKLab w = forma_color_to_oklab(forma_color_rgbf(1, 1, 1));
		FormaOKLab r = forma_color_to_oklab(forma_color_rgbf(1, 0, 0));
		FormaOKLab bl = forma_color_to_oklab(forma_color_rgbf(0, 0, 1));
		if (!check3f(w.l, w.a, w.b, 1.0f, 0.0f, 0.0f, 1e-5f))
			return fail(30, "OKLab white anchor", "Ottosson");
		if (!check3f(r.l, r.a, r.b, 0.6279554f, 0.2248631f, 0.1258463f, 5e-4f))
			return fail(31, "OKLab red anchor", "Ottosson");
		if (!check3f(bl.l, bl.a, bl.b, 0.4520137f, -0.0324569f, -0.3115281f, 5e-4f))
			return fail(32, "OKLab blue anchor", "Ottosson");
	}

	/* 5. Композиция в линейном свете: 50% синего поверх непрозрачного
	 * красного = (188,0,188) — исправленный по замечанию владельца
	 * эталон (color_ref_results §2); alpha ровно 0.5 => linear-входы. */
	if (!format_color(forma_color_over(forma_color_linear_rgba(0.0f, 0.0f, 1.0f, 0.5f), forma_color_linear_rgb(1.0f, 0.0f, 0.0f)), hex))
		return fail(40, "format_hex failed", "over blue/red");
	if (strcmp(hex, "#bc00bc") != 0)
		return fail(41, "linear blue-over-red", hex);

	/* 6. Медианы градиента red->green, t=0.5, все пространства
	 * (color_ref_results §3). */
	{
		FormaColor red = forma_color_rgb(255, 0, 0);
		FormaColor green = forma_color_rgb(0, 255, 0);
		struct { FormaColorMix space; const char *hex_expected; int code; } cases[] = {
			{ FORMA_COLOR_MIX_SRGB, "#808000", 50 },
			{ FORMA_COLOR_MIX_LINEAR, "#bcbc00", 51 },
			{ FORMA_COLOR_MIX_OKLAB, "#d0a800", 52 },
			{ FORMA_COLOR_MIX_OKLCH, "#f99500", 53 },
			{ FORMA_COLOR_MIX_UNSET, "#808000", 54 }
		};
		for (int i = 0; i < 5; ++i) {
			if (!format_color(forma_color_mix(red, green, 0.5f, cases[i].space), hex))
				return fail(cases[i].code, "format_hex failed", "mix mid");
			if (strcmp(hex, cases[i].hex_expected) != 0)
				return fail(cases[i].code + 100, "gradient midpoint golden", hex);
		}
	}

	/* 7. de2000(sRGB-mid, OKLab-mid) = 19.50 (color_ref_results §3).
	 * Эталон вычислен на НЕокруглённых медианах (lerp 1->0 = ровно 0.5
	 * encoded; hex-строки в отчёте — округление до u8: de2000 пары
	 * #808000/#d0a800 = 19.30). Воспроизводим вход эталона через mix. */
	{
		FormaColor red = forma_color_rgb(255, 0, 0);
		FormaColor green = forma_color_rgb(0, 255, 0);
		FormaColor a = forma_color_mix(red, green, 0.5f, FORMA_COLOR_MIX_SRGB);
		FormaColor b = forma_color_mix(red, green, 0.5f, FORMA_COLOR_MIX_OKLAB);
		float de = forma_color_delta_e2000(a, b);
		if (!close_f(de, 19.50f, 0.02f))
			return fail(60, "de2000 gradient mids golden", "19.50");
	}

	/* 8. Yellow->blue OKLCh mid = #00cfbd (color_ref_results §11). */
	if (!format_color(forma_color_mix(forma_color_hex("#ffff00"), forma_color_hex("#0000ff"), 0.5f, FORMA_COLOR_MIX_OKLCH), hex))
		return fail(61, "format_hex failed", "yellow->blue");
	if (strcmp(hex, "#00cfbd") != 0)
		return fail(62, "yellow->blue OKLCh golden", hex);

	/* 9. WCAG (color_ref_results §8). */
	if (!close_f(forma_color_contrast(forma_color_rgb(0, 0, 0), forma_color_rgb(255, 255, 255)), 21.0f, 1e-3f))
		return fail(70, "contrast 000/FFF", "21");
	if (!close_f(forma_color_contrast(forma_color_rgb(255, 0, 0), forma_color_rgb(0, 255, 0)), 2.91f, 5e-3f))
		return fail(71, "contrast FF0000/00FF00", "2.91");
	if (!close_f(forma_color_luminance(forma_color_rgbf(1, 1, 1)), 1.0f, 1e-6f))
		return fail(72, "luminance white", "1");

	/* 10. Гамут: OKLCh(0.5, 0.3, 264) вне sRGB; клип -> rgb(3,63,255)
	 * (color_ref_results §9; допуск ±1 на u8 из-за float32). */
	{
		FormaColor wide = forma_color_oklch(0.5f, 0.3f, 264.0f, 1.0f);
		FormaColor clipped;
		if (forma_color_in_srgb(wide))
			return fail(80, "OKLCh(0.5,0.3,264) must be out of sRGB", "");
		clipped = forma_color_clip_srgb(wide);
		if (!forma_color_in_srgb(clipped))
			return fail(81, "clip_srgb result out of gamut", "");
		if (!format_color(clipped, hex))
			return fail(82, "format_hex failed", "clip");
		{
			unsigned r = 0, g = 0, b = 0;
			if (sscanf(hex, "#%02x%02x%02x", &r, &g, &b) != 3)
				return fail(83, "format shape", hex);
			{
				int dr = (int)r - 3, dg = (int)g - 63, db = (int)b - 255;
				if (dr < -1 || dr > 1 || dg < -1 || dg > 1 || db < -1 || db > 1)
					return fail(84, "gamut clip golden rgb(3,63,255)", hex);
			}
		}
	}

	/* 11. u8 decode/encode identity по всем 256 каналам (нет дрейфа
	 * uint8 -> float32 -> uint8; проверяется через format_hex). */
	for (int i = 0; i < 256; ++i) {
		char expected[16];
		if (!format_color(forma_color_rgb(i, 0, 0), hex))
			return fail(90, "format_hex failed", "identity r");
		snprintf(expected, sizeof(expected), "#%02x0000", i);
		if (strcmp(hex, expected) != 0)
			return fail(91, "u8 roundtrip red channel", hex);
		if (!format_color(forma_color_rgb(0, i, 0), hex))
			return fail(92, "format_hex failed", "identity g");
		snprintf(expected, sizeof(expected), "#00%02x00", i);
		if (strcmp(hex, expected) != 0)
			return fail(93, "u8 roundtrip green channel", hex);
		if (!format_color(forma_color_rgb(0, 0, i), hex))
			return fail(94, "format_hex failed", "identity b");
		snprintf(expected, sizeof(expected), "#0000%02x", i);
		if (strcmp(hex, expected) != 0)
			return fail(95, "u8 roundtrip blue channel", hex);
	}

	/* 12. hex: парсинг и отрицательные случаи (RD-07). */
	if (!forma_color_eq(forma_color_hex("#ff0000"), forma_color_rgb(255, 0, 0)))
		return fail(100, "hex 6-digit", "#ff0000");
	if (!forma_color_eq(forma_color_hex("#ff000080"), forma_color_rgba(255, 0, 0, 128)))
		return fail(101, "hex 8-digit", "#ff000080");
	if (!format_color(forma_color_hex("#1234ab"), hex) || strcmp(hex, "#1234ab") != 0)
		return fail(102, "hex roundtrip 6", hex);
	if (!format_color(forma_color_hex("#1234ab80"), hex) || strcmp(hex, "#1234ab80") != 0)
		return fail(103, "hex roundtrip 8", hex);
	if (forma_color_is_set(forma_color_hex(NULL))) return fail(104, "hex NULL must be unset", "");
	if (forma_color_is_set(forma_color_hex(""))) return fail(105, "hex empty", "");
	if (forma_color_is_set(forma_color_hex("ff0000"))) return fail(106, "hex missing #", "");
	if (forma_color_is_set(forma_color_hex("#fff"))) return fail(107, "hex short", "");
	if (forma_color_is_set(forma_color_hex("#FFFFFF"))) return fail(108, "hex uppercase forbidden", "");
	if (forma_color_is_set(forma_color_hex("#ff0000f"))) return fail(109, "hex 7 digits", "");
	if (forma_color_is_set(forma_color_hex("#ff0000000"))) return fail(110, "hex 9 digits", "");
	if (forma_color_is_set(forma_color_hex("#gg0000"))) return fail(111, "hex non-digit", "");

	/* 13. mix концевые точки — вход байт-в-байт. */
	{
		FormaColor a = forma_color_rgb(10, 20, 30);
		FormaColor b = forma_color_rgb(200, 100, 50);
		if (!forma_color_eq(forma_color_mix(a, b, 0.0f, FORMA_COLOR_MIX_OKLCH), a))
			return fail(120, "mix t=0 identity", "");
		if (!forma_color_eq(forma_color_mix(a, b, 1.0f, FORMA_COLOR_MIX_OKLCH), b))
			return fail(121, "mix t=1 identity", "");
	}

	/* 14. unset-семантика: предикаты и нулевые носители. */
	{
		FormaColor u = forma_color_unset();
		FormaXYZ zu = forma_color_to_xyz(u);
		if (forma_color_is_set(forma_color_mix(u, forma_color_rgb(1, 2, 3), 0.5f, FORMA_COLOR_MIX_LINEAR)))
			return fail(130, "mix with unset must be unset", "");
		if (!forma_color_close(u, u, 0.0f)) return fail(131, "close(unset,unset)", "");
		if (forma_color_close(u, forma_color_rgb(0, 0, 0), 1.0f)) return fail(132, "close(unset,color)", "");
		if (!forma_color_in_srgb(u)) return fail(133, "in_srgb(unset)", "");
		if (forma_color_luminance(u) != 0.0f) return fail(134, "luminance(unset)", "");
		if (!close_f(forma_color_contrast(u, forma_color_rgb(255, 255, 255)), 21.0f, 1e-3f))
			return fail(135, "contrast(unset,white)", "21");
		if (zu.x != 0.0f || zu.y != 0.0f || zu.z != 0.0f) return fail(136, "to_xyz(unset)", "");
	}

	/* 15. вне-sRGB сохраняется при создании (RD-01/RD-04): P3 red. */
	{
		FormaColor p3red = forma_color_display_p3(1.0f, 0.0f, 0.0f);
		if (!p3red.set || forma_color_in_srgb(p3red))
			return fail(140, "P3 red must be out-of-sRGB and preserved", "");
		if (p3red.r <= 1.0f)
			return fail(141, "P3 red linear r must exceed 1", "");
	}

	printf("test_color_math: PASSED\n");
	return 0;
}
