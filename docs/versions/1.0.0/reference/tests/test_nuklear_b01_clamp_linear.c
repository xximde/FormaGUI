/* B01: линейный путь nk_text_clamp для baked-шрифтов. nk_font_text_width
 * аддитивен (суммирует xadvance*scale по декодированным глифам), поэтому
 * clamp накапливает ширину за один проход O(L) вместо повторного измерения
 * префикса на каждый глиф O(L^2). Путь выбирается сравнением
 * font->width == nk_font_text_width.
 *
 * Проверка эквивалентности: шрифт, собранный вручную через nk_font_init
 * (детерминированные xadvance, охватывает ASCII/Cyrillic/CJK/4-byte),
 * идёт линейным путем; тот же шрифт с коллбеком-обёрткой над
 * nk_font_text_width идёт прежним O(L^2) путем. Для корпуса текстов
 * (ASCII/кириллица/CJK/эмодзи/invalid UTF-8) x пространств x наборов
 * разделителей x усечений text_len тройка (ret, glyphs, width) обязана
 * совпадать побитово, а тройка линейного пути - быть согласованной:
 * width(text, ret) == width и glyphs == число UTF-8 глифов в ret байтах.
 *
 * usage: test_nuklear_b01_clamp_linear
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

static const nk_rune test_ranges[] = {
	0x20, 0x7E,     /* ASCII: 95 */
	0x400, 0x4FF,   /* кириллица: 256 */
	0x4E00, 0x4E1F, /* 3-байтный срез CJK: 32 */
	0x1F600, 0x1F60F, /* 4-байтный срез эмодзи: 16 */
	0
};
#define TEST_GLYPH_COUNT (95 + 256 + 32 + 16)

static struct nk_font_glyph test_glyphs[TEST_GLYPH_COUNT];
static struct nk_baked_font test_baked;
static struct nk_font_config test_cfg;
static struct nk_font font14, font21;
static struct nk_user_font fb14, fb21;

/* Обёртка: измеряет тем же аддитивным коллбеком, но выбирает fallback-ветку
 * clamp (сравнение указателей не проходит). */
static float wrapped_width(nk_handle handle, float height, const char *text, int len) {
	return nk_font_text_width(handle, height, text, len);
}

static void build_fixture(void) {
	int i;
	test_baked.height = 14.0f;
	test_baked.ascent = 11.0f;
	test_baked.descent = 3.0f;
	test_baked.glyph_offset = 0;
	test_baked.glyph_count = TEST_GLYPH_COUNT;
	test_baked.ranges = test_ranges;

	test_cfg.range = test_ranges;
	test_cfg.n = &test_cfg; /* одиночный узел: циклический обход в find_glyph */
	test_cfg.p = &test_cfg;

	for (i = 0; i < TEST_GLYPH_COUNT; i++) {
		memset(&test_glyphs[i], 0, sizeof(test_glyphs[i]));
		test_glyphs[i].xadvance = 2.0f + (float)(i % 9) * 1.75f;
	}

	font14.config = &test_cfg;
	nk_font_init(&font14, 14.0f, '?', test_glyphs, &test_baked, nk_handle_id(0));
	font21.config = &test_cfg;
	nk_font_init(&font21, 21.0f, '?', test_glyphs, &test_baked, nk_handle_id(0));

	fb14 = font14.handle;
	fb14.width = wrapped_width;
	fb21 = font21.handle;
	fb21.width = wrapped_width;
}

/* Число глифов UTF-8 в первых `bytes` байтах (invalid-последовательность
 * декодируется как один глиф). */
static int utf_glyphs(const char *text, int bytes) {
	int count = 0;
	int pos = 0;
	nk_rune u;
	int gl = nk_utf_decode(text, &u, bytes);
	while (gl && pos < bytes) {
		pos += gl;
		count++;
		if (pos >= bytes) break;
		gl = nk_utf_decode(text + pos, &u, bytes - pos);
	}
	return count;
}

static int check_pair(const char *label, const char *text, int len, float space,
	const nk_rune *seps, int sep_count,
	const struct nk_user_font *linear, const struct nk_user_font *fallback) {
	int g_lin = -1, g_fb = -1;
	float w_lin = -1.0f, w_fb = -1.0f;
	int r_lin, r_fb;

	r_lin = nk_text_clamp(linear, text, len, space, &g_lin, &w_lin,
		(nk_rune *)seps, sep_count);
	r_fb = nk_text_clamp(fallback, text, len, space, &g_fb, &w_fb,
		(nk_rune *)seps, sep_count);

	if (r_lin != r_fb || g_lin != g_fb || w_lin != w_fb) {
		printf("b01 %s: FAIL linear(ret=%d g=%d w=%f) fallback(ret=%d g=%d w=%f) "
			"space=%f len=%d\n",
			label, r_lin, g_lin, w_lin, r_fb, g_fb, w_fb, space, len);
		return 1;
	}
	/* согласованность тройки линейного пути */
	if (nk_font_text_width(linear->userdata, linear->height, text, r_lin) != w_lin) {
		printf("b01 %s: FAIL inconsistent width: width(%d bytes)=%f reported %f "
			"space=%f len=%d\n",
			label, r_lin,
			nk_font_text_width(linear->userdata, linear->height, text, r_lin),
			w_lin, space, len);
		return 1;
	}
	if (utf_glyphs(text, r_lin) != g_lin) {
		printf("b01 %s: FAIL inconsistent glyphs: utf=%d reported %d\n",
			label, utf_glyphs(text, r_lin), g_lin);
		return 1;
	}
	return 0;
}

int main(void) {
	static const char *texts[] = {
		"",
		"a",
		"Hello World, this is a longer ASCII sentence with several spaces!",
		"Привет мир, это проверка кириллицы",
		"Hello Привет 漢字 mix \xF0\x9F\x98\x80 end",
		"\xE6\xBC\xA2\xE5\xAD\x97\xE6\xBC\xA2\xE5\xAD\x97",
		"ab\xFF\xFE cd \xC3 tail",
		"abc\xD0",
		"\xE6\xBC\xA2 ok",
		"\xE6\xBC",
		"aaaa bbbb cccc dddd",
		"ababababab",
		"\x20 \x20 \x20 \x20"
	};
	static const float fixed_spaces[] = {
		0.0f, -3.0f, 0.5f, 7.0f, 23.37f, 100.0f, 5000.0f, 1234.5678f
	};
	static const nk_rune seps_space[] = { ' ' };
	static const nk_rune seps_space_ya[] = { ' ', 0x44F }; /* 'я' как разделитель */
	static const nk_rune seps_multi[] = { ' ', 0x4E00, 0x1F600 };
	static const struct { const nk_rune *seps; int count; } sep_sets[] = {
		{ NULL, 0 },
		{ seps_space, 1 },
		{ seps_space_ya, 2 },
		{ seps_multi, 3 }
	};
	int fails = 0;
	size_t ti, si, ci, li;
	int cut;

	build_fixture();

	for (ti = 0; ti < sizeof(texts) / sizeof(texts[0]); ti++) {
		const char *text = texts[ti];
		int full_len = (int)strlen(text);
		int glyph_total = utf_glyphs(text, full_len);
		struct nk_user_font *fonts[2][2] = {
			{ &font14.handle, &fb14 },
			{ &font21.handle, &fb21 }
		};

		for (li = 0; li < 2; li++) {
			for (cut = 0; cut <= 2 && cut <= full_len; cut++) {
				int len = full_len - cut;
				for (si = 0; si < sizeof(fixed_spaces) / sizeof(fixed_spaces[0]); si++) {
					for (ci = 0; ci < sizeof(sep_sets) / sizeof(sep_sets[0]); ci++) {
						fails += check_pair("fixed", text, len, fixed_spaces[si],
							sep_sets[ci].seps, sep_sets[ci].count,
							fonts[li][0], fonts[li][1]);
					}
				}
				/* границы точного совпадения: ширина каждого префикса ± epsilon */
				for (int k = 0; k <= glyph_total && k < full_len + 1; k++) {
					int bytes = 0, g = 0;
					nk_rune u;
					int gl = nk_utf_decode(text, &u, full_len);
					while (gl && g < k) { bytes += gl; g++;
						gl = nk_utf_decode(text + bytes, &u, full_len - bytes); }
					if (g == k && bytes <= full_len) {
						float w = nk_font_text_width(font14.handle.userdata,
							font14.handle.height, text, bytes);
						float probes[2] = { w, w + 0.001f };
						for (int p = 0; p < 2; p++) {
							for (ci = 0; ci < sizeof(sep_sets) / sizeof(sep_sets[0]); ci++) {
								fails += check_pair("boundary", text, len, probes[p],
									sep_sets[ci].seps, sep_sets[ci].count,
									fonts[li][0], fonts[li][1]);
							}
						}
					}
				}
			}
		}
	}

	if (fails) {
		printf("test_nuklear_b01_clamp_linear: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b01_clamp_linear: PASS\n");
	return 0;
}
