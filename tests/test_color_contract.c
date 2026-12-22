/* R03 контракт цветового API (RD-04) + мост FormaColor -> Nuklear.
 *
 * White-box: линкуется с инструментированной статической сборкой и
 * проверяет forma_nuklear_color (внутренний мост) — единственное место,
 * где канон FormaColor конвертируется в рендер-представление. Идентичность
 * uint8 -> float32 linear -> uint8 по всем каналам гарантирует, что этап 3
 * миграции (новый канон) не меняет ни один пиксель до этапа 5 (pipeline).
 *
 * usage: test_color_contract
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma_color.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_nuklear_internal.h"
#include "core/color/forma_color_internal.h"

static int fail(int code, const char *what, const char *detail) {
	fprintf(stderr, "test_color_contract: %s (%s) [%d]\n", what, detail, code);
	return code;
}

int forma_test_entry_test_color_contract(int argc, char **argv) {
    (void)argc; (void)argv;
	const float nonfinite[] = { 0.0f / 0.0f, 1.0f / 0.0f, -1.0f / 0.0f };

	/* 1. NaN/±Inf в любом слоте -> unset, для всех конструкторов с float-входами. */
	for (int v = 0; v < 3; ++v) {
		float bad = nonfinite[v];
		if (forma_color_is_set(forma_color_linear_rgb(bad, 0.5f, 0.5f))) return fail(1, "linear_rgb NaN", "");
		if (forma_color_is_set(forma_color_linear_rgba(0.5f, bad, 0.5f, 1.0f))) return fail(2, "linear_rgba Inf", "");
		if (forma_color_is_set(forma_color_rgbaf(0.5f, 0.5f, 0.5f, bad))) return fail(3, "rgbaf nonfinite alpha", "");
		if (forma_color_is_set(forma_color_hsla(20.0f, 0.5f, bad, 1.0f))) return fail(4, "hsla nonfinite", "");
		if (forma_color_is_set(forma_color_hsva(20.0f, bad, 0.5f, 1.0f))) return fail(5, "hsva nonfinite", "");
		if (forma_color_is_set(forma_color_hwba(20.0f, 0.25f, bad, 1.0f))) return fail(6, "hwba nonfinite", "");
		if (forma_color_is_set(forma_color_xyz(0.5f, bad, 0.5f, 1.0f))) return fail(7, "xyz nonfinite", "");
		if (forma_color_is_set(forma_color_lab(bad, 10.0f, 10.0f, 1.0f))) return fail(8, "lab nonfinite", "");
		if (forma_color_is_set(forma_color_lch(50.0f, 10.0f, bad, 1.0f))) return fail(9, "lch nonfinite", "");
		if (forma_color_is_set(forma_color_oklab(0.5f, bad, 0.0f, 1.0f))) return fail(10, "oklab nonfinite", "");
		if (forma_color_is_set(forma_color_oklch(0.5f, 0.1f, 30.0f, bad))) return fail(11, "oklch nonfinite", "");
		if (forma_color_is_set(forma_color_display_p3a(bad, 0.5f, 0.5f, 1.0f))) return fail(12, "p3a nonfinite", "");
	}

	/* 2. Клампы доменов моделей.
	 * HSL не инъективен при C=0: l вне [0,1] -> чёрный -> s при
	 * декомпозиции 0; поэтому s-кламп проверяется на l=0.5, где
	 * хрома восстанавливается. */
	{
		FormaHSL hsl = forma_color_to_hsl(forma_color_hsl(800.0f, 2.0f, 0.5f));
		if (!(hsl.s == 1.0f && hsl.l == 0.5f)) return fail(20, "hsl domain clamp", "s,l");
		hsl = forma_color_to_hsl(forma_color_hsl(20.0f, 0.5f, -1.0f));
		if (!(hsl.l == 0.0f)) return fail(20, "hsl l clamp low", "");
		hsl = forma_color_to_hsl(forma_color_hsl(20.0f, 0.5f, 2.0f));
		if (!(hsl.l == 1.0f)) return fail(20, "hsl l clamp high", "");
		FormaLab lab = forma_color_to_lab(forma_color_lab(-5.0f, 0.0f, 0.0f, 1.0f));
		if (!(lab.l == 0.0f)) return fail(21, "lab L clamp low", "");
		lab = forma_color_to_lab(forma_color_lab(150.0f, 0.0f, 0.0f, 1.0f));
		if (!(lab.l == 100.0f)) return fail(22, "lab L clamp high", "");
		FormaLCh lch = forma_color_to_lch(forma_color_lch(50.0f, -3.0f, 800.0f, 1.0f));
		/* C=0 -> хрома после float32-roundtrip ~1e-5, направление шума:
		 * проверяем величину допуском; нормализацию оттенка — на C!=0. */
		if (!(lch.c <= 1e-4f)) return fail(23, "lch C clamp negative", "");
		lch = forma_color_to_lch(forma_color_lch(50.0f, 10.0f, 800.0f, 1.0f));
		if (!(lch.h_deg > 79.99f && lch.h_deg < 80.01f)) return fail(24, "hue normalized mod 360", "");
		if (!(lch.c > 9.999f && lch.c < 10.001f)) return fail(24, "lch roundtrip C", "");
		if (forma_color_with_alpha(forma_color_rgb(1, 2, 3), 2.0f).a != 1.0f) return fail(25, "with_alpha clamp high", "");
		if (forma_color_with_alpha(forma_color_rgb(1, 2, 3), -1.0f).a != 0.0f) return fail(26, "with_alpha clamp low", "");
		if (forma_color_is_set(forma_color_with_alpha(forma_color_rgb(1, 2, 3), nonfinite[0]))) return fail(27, "with_alpha NaN -> unset", "");
		if (forma_color_is_set(forma_color_alpha_scale(forma_color_rgb(1, 2, 3), nonfinite[1]))) return fail(28, "alpha_scale Inf -> unset", "");
		{
			FormaColor half = forma_color_rgba(0, 0, 0, 128);
			if (forma_color_alpha_scale(half, 0.5f).a != half.a * 0.5f) return fail(29, "alpha_scale multiply", "");
		}
	}

	/* 3. Вне-sRGB сохраняется при создании; в гамуте клип идентичен байт-в-байт. */
	{
		FormaColor wide = forma_color_oklch(0.5f, 0.3f, 264.0f, 1.0f);
		if (forma_color_in_srgb(wide)) return fail(30, "oklch wide must stay unclipped", "");
		FormaColor in = forma_color_rgb(37, 200, 90);
		FormaColor clipped = forma_color_clip_srgb(in);
		if (!forma_color_eq(in, clipped)) return fail(31, "clip in-gamut must be identity", "");
		if (forma_color_is_set(forma_color_clip_srgb(forma_color_unset()))) return fail(32, "clip unset must be unset", "");
	}

	/* 4. Мост в Nuklear (после Q2): мост = бит-точное копирование линейных
	 * float-полей, без промежуточного квантования. u8-решётка декодируется
	 * в конструкторах; byte -> decode -> encode_u8 == byte проверяется на
	 * границе u8 через forma_color_encode_srgb8 (полный sweep осей и диагонали). */
	{
		unsigned lcg = 0x12345678u;
		float prev_r = -1.0f;
		for (int i = 0; i < 256; ++i) {
			FormaColor src = forma_color_rgb((uint8_t)i, 0, 0);
			struct nk_color via = forma_nuklear_color(src);
			if (via.r != src.r || via.g != src.g || via.b != src.b || via.a != src.a)
				return fail(40, "bridge red axis copy", "");
			if (src.r < prev_r) return fail(47, "decode grid not monotonic", "");
			prev_r = src.r;
			{
				uint8_t out[4];
				forma_color_encode_srgb8(src, out);
				if (out[0] != (uint8_t)i || out[1] != 0 || out[2] != 0 || out[3] != 255)
					return fail(46, "u8-identity red axis", "");
			}
			src = forma_color_rgb(0, (uint8_t)i, 0);
			via = forma_nuklear_color(src);
			if (via.r != src.r || via.g != src.g || via.b != src.b || via.a != src.a)
				return fail(41, "bridge green axis copy", "");
			{
				uint8_t out[4];
				forma_color_encode_srgb8(src, out);
				if (out[0] != 0 || out[1] != (uint8_t)i || out[2] != 0 || out[3] != 255)
					return fail(46, "u8-identity green axis", "");
			}
			src = forma_color_rgb(0, 0, (uint8_t)i);
			via = forma_nuklear_color(src);
			if (via.r != src.r || via.g != src.g || via.b != src.b || via.a != src.a)
				return fail(42, "bridge blue axis copy", "");
			{
				uint8_t out[4];
				forma_color_encode_srgb8(src, out);
				if (out[0] != 0 || out[1] != 0 || out[2] != (uint8_t)i || out[3] != 255)
					return fail(46, "u8-identity blue axis", "");
			}
			src = forma_color_rgb((uint8_t)i, (uint8_t)i, (uint8_t)i);
			via = forma_nuklear_color(src);
			if (via.r != src.r || via.g != src.g || via.b != src.b || via.a != src.a)
				return fail(43, "bridge gray diagonal copy", "");
			{
				uint8_t out[4];
				forma_color_encode_srgb8(src, out);
				if (out[0] != (uint8_t)i || out[1] != (uint8_t)i || out[2] != (uint8_t)i || out[3] != 255)
					return fail(46, "u8-identity gray diagonal", "");
			}
		}
		/* конечные точки decode-решётки: 0 -> 0.0f, 255 -> 1.0f. */
		if (forma_color_rgb(0, 0, 0).r != 0.0f) return fail(47, "decode grid endpoint 0", "");
		if (forma_color_rgb(255, 0, 0).r != 1.0f) return fail(47, "decode grid endpoint 255", "");
		for (int i = 0; i < 2000; ++i) {
			lcg = lcg * 1103515245u + 12345u;
			{
				int r = (int)((lcg >> 16) & 0xFF);
				lcg = lcg * 1103515245u + 12345u;
				{
					int g = (int)((lcg >> 16) & 0xFF);
					lcg = lcg * 1103515245u + 12345u;
					{
						int b = (int)((lcg >> 16) & 0xFF);
						FormaColor src = forma_color_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
						struct nk_color via = forma_nuklear_color(src);
						if (via.r != src.r || via.g != src.g || via.b != src.b || via.a != src.a)
							return fail(44, "bridge LCG sweep copy", "");
					}
				}
			}
		}
		{
			/* alpha: линейная решётка a = i/255 (float32), мост копирует бит-в-бит. */
			for (int i = 0; i < 256; ++i) {
				float expect_a = (float)((double)i / 255.0);
				FormaColor src = forma_color_rgba(10, 20, 30, (uint8_t)i);
				struct nk_color via = forma_nuklear_color(src);
				if (via.a != expect_a || src.a != expect_a)
					return fail(45, "bridge alpha linear lattice", "");
				if (via.r != src.r || via.g != src.g || via.b != src.b)
					return fail(45, "bridge alpha copy", "");
				{
					uint8_t out[4];
					forma_color_encode_srgb8(src, out);
					if (out[3] != (uint8_t)i)
						return fail(46, "u8-identity alpha lattice", "");
				}
			}
		}
	}

	/* 5. internal encode_srgb8: согласован с мостом, вне-sRGB клампится на выходе. */
	{
		uint8_t out[4];
		forma_color_encode_srgb8(forma_color_rgb(1, 2, 3), out);
		if (out[0] != 1 || out[1] != 2 || out[2] != 3 || out[3] != 255) return fail(50, "encode_srgb8 u8 identity", "");
		forma_color_encode_srgb8(forma_color_display_p3(1.0f, 0.0f, 0.0f), out);
		if (out[0] != 255) return fail(51, "encode_srgb8 out-of-gamut clamps", "");
		forma_color_encode_srgb8(forma_color_unset(), out);
		if (out[0] != 0 || out[1] != 0 || out[2] != 0 || out[3] != 0) return fail(52, "encode_srgb8 unset", "");
	}

	/* 6. format_hex: capacity и нетронутый буфер. */
	{
		char buf[8];
		FormaColor semi = forma_color_hex("#10203040");
		memset(buf, 0xAA, sizeof(buf));
		if (forma_color_format_hex(semi, buf, 8)) return fail(60, "capacity 8 must fail for 8-digit", "");
		if ((unsigned char)buf[0] != 0xAA) return fail(61, "failed format must not write", "");
		memset(buf, 0xAA, sizeof(buf));
		if (!forma_color_format_hex(forma_color_rgb(16, 32, 48), buf, 8)) return fail(62, "capacity 8 ok for 6-digit", "");
		if (buf[7] != '\0') return fail(63, "format must terminate", "");
	}

	printf("test_color_contract: PASSED\n");
	return 0;
}
