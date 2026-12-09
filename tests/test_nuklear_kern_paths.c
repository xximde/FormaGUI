/* P3 §4: консистентность GPOS pair-кернинга (stb PairPos + Extension-walker)
 * во внутренних путях Nuklear на реальном шрифте.
 *
 * Шрифты: fonts/atom.ttf — GPOS PairPos fmt2, 340 непулевых пар по
 * A-Za-z+punct, сильнейшая LT = -2.324 px @13 (юниты -200); control без
 * кернинга: fonts/sharetech.otf (GPOS есть, PairPos пуст).
 *
 * Инварианты:
 *  1. bake населяет font->stb/kern_scale; юниты пары ('A','V') == -150
 *     (независимы от размера); query-композиция = adv*scale + kern_px.
 *  2. measure == draw побитово: nk_font_text_width строки == сумма
 *     query(cp, next).xadvance (draw-композиция бэкенда) на корпусе
 *     Latin/кириллица/многобайтные руны.
 *  3. clamp (B01): text_width-выход == nk_font_text_width префикса
 *     побитово; граница space == width("AV") помещает обе руны.
 *  4. nk_text_calculate_text_bounds (курсор/selection) == nk_font_text_width
 *     побитово; '\n' терминирует пару; STOP-режим = первая строка.
 *  5. nk_textedit_locate_coord (B09): каретка по ширинам пар;
 *     multi-line не кернится против '\n'.
 *  6. control: width("AV") == width("A")+width("V") побитово на шрифте
 *     без PairPos; Extension-путь (fonts/text.ttf, 5 type-9 lookup'ов)
 *     возвращает 0 без мусора.
 *
 * '\r' намеренно исключён: pre-existing расхождение measure/draw на '\r'
 * вне скоупа P3 (draw включает '\r' в подстроку, width-пути — нет).
 *
 * usage: test_nuklear_kern_paths
 * exit: 0 = pass, >0 = число упавших проверок
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nuklear_config.h"
#define NK_IMPLEMENTATION
#include <nuklear/nuklear.h>

#define KERN_FONT "fonts/atom.ttf"
#define NOKERN_FONT "fonts/sharetech.otf"
#define EXT_FONT "fonts/text.ttf"

/* Проприетарные фикстуры atom.ttf/text.ttf не поставляются с репозиторием.
 * SKIP (exit 77 = ctest SKIP_RETURN_CODE) только при реальном отсутствии
 * файла (ENOENT); прочие ошибки открытия и отказ bake существующего файла
 * остаются FAIL. fopen + errno portable (glibc/MSVC CRT/mingw). */
static int fixture_absent(const char *path) {
	FILE *f = fopen(path, "rb");
	if (f) { fclose(f); return 0; }
	return errno == ENOENT;
}

static int g_checks, g_fails;

#define CHECK(cond) do { \
	g_checks++; \
	if (!(cond)) { \
		g_fails++; \
		if (g_fails <= 10) \
			printf("kern_paths: FAIL %s (line %d)\n", #cond, __LINE__); \
	} \
} while (0)

/* draw-композиция бэкенда: руна за руной query(cp, next) — так же, как
 * рендерер раскладывает текст по вершинам. */
static float draw_compose(const struct nk_user_font *u, const char *s, int len)
{
	float total = 0.0f;
	int pos = 0;
	while (pos < len) {
		nk_rune cp = 0;
		int gl = nk_utf_decode(s + pos, &cp, len - pos);
		int np;
		nk_rune next = NK_UTF_INVALID;
		struct nk_user_font_glyph g;
		if (gl <= 0 || cp == NK_UTF_INVALID) break;
		np = pos + gl;
		if (np < len) {
			int nl = nk_utf_decode(s + np, &next, len - np);
			if (nl <= 0 || next == NK_UTF_INVALID) next = NK_UTF_INVALID;
		}
		u->query(u->userdata, u->height, &g, cp, next);
		total += g.xadvance;
		pos = np;
	}
	return total;
}

static const struct nk_user_font *bake_font(const char *path, float size,
	struct nk_font_atlas *atlas, struct nk_font **out_font)
{
	int w, h;
	void *img;
	memset(atlas, 0, sizeof(*atlas));
	nk_font_atlas_init_default(atlas);
	nk_font_atlas_begin(atlas);
	*out_font = nk_font_atlas_add_from_file(atlas, path, size, NULL);
	if (!*out_font) return NULL;
	img = nk_font_atlas_bake(atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
	if (!img) return NULL;
	return &(*out_font)->handle;
}

/* 1+2: bake-состояние, юниты пары, measure == draw побитово */
static void kern_core(const struct nk_user_font *u, const struct nk_font *f)
{
	struct nk_user_font_glyph ga, gav;
	float kern_px, w_av, w_a, w_v;

	CHECK(f->stb != NULL);
	CHECK(f->kern_scale > 0.0f);

	CHECK(stbtt_GetCodepointKernAdvance(f->stb, 'A', 'V') == -150);
	CHECK(stbtt_GetCodepointKernAdvance(f->stb, 'L', 'T') == -200);

	u->query(u->userdata, u->height, &ga, 'A', 0);
	u->query(u->userdata, u->height, &gav, 'A', 'V');
	kern_px = (float)(-150) * f->kern_scale * (u->height / f->info.height);
	/* query-композиция: adv*scale затем += kern_px — воспроизводим в точности */
	CHECK(gav.xadvance == (ga.xadvance + kern_px));
	CHECK(gav.xadvance < ga.xadvance);

	w_av = u->width(u->userdata, u->height, "AV", 2);
	w_a = u->width(u->userdata, u->height, "A", 1);
	w_v = u->width(u->userdata, u->height, "V", 1);
	CHECK(w_av < w_a + w_v);
	CHECK(w_av == draw_compose(u, "AV", 2));
	CHECK(w_av == ((ga.xadvance + kern_px) + w_v));
}

static void measure_draw_corpus(const struct nk_user_font *u)
{
	static const char *corpus[] = {
		"AV", "AVLT", "AVLT WAY TODAY", "T.",
		"\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82",
		"T\xD0\xB5\xD0\xBC\xD0\xB0 AV-\xD1\x82\xD0\xB5\xD0\xBA\xD1\x81\xD1\x82",
		"aaaAVLTaaa"
	};
	for (size_t i = 0; i < sizeof(corpus)/sizeof(corpus[0]); i++) {
		int len = (int)strlen(corpus[i]);
		float w = u->width(u->userdata, u->height, corpus[i], len);
		CHECK(isfinite(w) && w > 0.0f);
		CHECK(w == draw_compose(u, corpus[i], len));
	}
}

/* 3: clamp (B01 fast path) */
static void kern_clamp(const struct nk_user_font *u)
{
	const char *text = "AVLT";
	int len = 4;
	float w_full = u->width(u->userdata, u->height, text, len);
	int glyphs = 0;
	float w_out = 0.0f;
	int fitted;

	fitted = nk_text_clamp(u, text, len, w_full, &glyphs, &w_out, NULL, 0);
	CHECK(fitted == len);
	CHECK(glyphs == 4);
	CHECK(w_out == w_full);

	/* граница пары: space == width("AV") помещает ровно обе руны (LT-кернинг
	 * -2.32px делает "AV" существенно уже "AVLT") */
	{
		float w_av = u->width(u->userdata, u->height, "AV", 2);
		CHECK(w_av < w_full);
		fitted = nk_text_clamp(u, text, len, w_av, &glyphs, &w_out, NULL, 0);
		CHECK(fitted == 2);
		CHECK(glyphs == 2);
		CHECK(w_out == w_av);
		/* семантика приёма clamp — upstream: глиф принимается, если ширина
		 * ДО него < space (последний принятый глиф может переполнить);
		 * w_av - 0.25 принимает ровно "AV" с побитовой шириной w_av */
		fitted = nk_text_clamp(u, text, len, w_av - 0.25f, &glyphs, &w_out, NULL, 0);
		CHECK(fitted == 2);
		CHECK(glyphs == 2);
		CHECK(w_out == w_av);
		/* ширина префикса при кернинге контекстозависима: clamp("AVL" внутри
		 * "AVLT") включает kern(L,T) — standalone measure("AVL") его не имеет.
		 * Эталон = draw-композиция префикса с фактической парой на границе. */
		{
			struct nk_user_font_glyph g;
			float ctx = 0.0f;
			u->query(u->userdata, u->height, &g, 'A', 'V'); ctx += g.xadvance;
			u->query(u->userdata, u->height, &g, 'V', 'L'); ctx += g.xadvance;
			u->query(u->userdata, u->height, &g, 'L', 'T'); ctx += g.xadvance;
			fitted = nk_text_clamp(u, text, len, ctx, &glyphs, &w_out, NULL, 0);
			CHECK(fitted == 3);
			CHECK(glyphs == 3);
			CHECK(w_out == ctx);
		}
	}
}

/* 4: calculate_text_bounds == width побитово; '\n' терминирует пару */
static void kern_bounds(const struct nk_user_font *u)
{
	const char *line = "AVLT WAY TODAY";
	int len = (int)strlen(line);
	struct nk_vec2 size;
	int glyphs = 0;

	size = nk_text_calculate_text_bounds(u, line, len, u->height, NULL, NULL, &glyphs, NK_STOP_ON_NEW_LINE);
	CHECK(glyphs == 14);
	CHECK(size.x == u->width(u->userdata, u->height, line, len));

	/* multi-line, CONTINUE: '\n' не кернится, ширина строки-максимума побитово */
	{
		const char *multi = "AV\nLT";
		float w_av = u->width(u->userdata, u->height, "AV", 2);
		float w_lt = u->width(u->userdata, u->height, "LT", 2);
		float w_max = w_av > w_lt ? w_av : w_lt;
		size = nk_text_calculate_text_bounds(u, multi, 5, u->height, NULL, NULL, &glyphs, NK_DO_NOT_STOP_ON_NEW_LINE);
		CHECK(glyphs == 5);
		CHECK(size.x == w_max);
		CHECK(size.y == 2.0f * u->height);
	}
	/* multi-line, STOP: первая строка == measure("AV") побитово, remaining
	 * указывает на 'L' (ряд начинается после '\n') */
	{
		const char *multi = "AV\nLT";
		const char *remaining = NULL;
		struct nk_vec2 off;
		float w_av = u->width(u->userdata, u->height, "AV", 2);
		size = nk_text_calculate_text_bounds(u, multi, 5, u->height, &remaining, &off, &glyphs, NK_STOP_ON_NEW_LINE);
		CHECK(glyphs == 3);
		CHECK(size.x == w_av);
		/* STOP: remaining останавливается НА '\n' (text_len не продвинут) —
		 * семантика прежнего кода, ряды текстэдита её не потребляют */
		CHECK(remaining != NULL && *remaining == '\n');
	}
}

/* 5: locate_coord — каретка по ширинам пар */
static void kern_locate(void)
{
	struct nk_font_atlas atlas;
	struct nk_font *font = NULL;
	const struct nk_user_font *u = bake_font(KERN_FONT, 13.0f, &atlas, &font);
	struct nk_text_edit edit;
	char buf[64];
	static const float row_h = 18.0f;

	CHECK(u != NULL);
	if (!u) return;

	memset(&edit, 0, sizeof(edit));
	memset(buf, 0, sizeof(buf));
	nk_textedit_init_fixed(&edit, buf, sizeof(buf));
	nk_str_append_str_char(&edit.string, "AVLT");
	{
		struct nk_user_font_glyph gav;
		float x_av, x_avl, x_full;
		u->query(u->userdata, u->height, &gav, 'A', 'V');
		x_av = u->width(u->userdata, u->height, "AV", 2);
		x_avl = u->width(u->userdata, u->height, "AVL", 3);
		x_full = u->width(u->userdata, u->height, "AVLT", 4);

		/* ровно на границе пары (A,V): x == prev_x + w для V — каретка после V */
		CHECK(nk_textedit_locate_coord(&edit, x_av, 8.0f, u, row_h) == 2);
		/* чуть левее края A (advance пары A,V = граница A|V) — каретка после A */
		CHECK(nk_textedit_locate_coord(&edit, gav.xadvance - 0.01f, 8.0f, u, row_h) == 1);
		CHECK(nk_textedit_locate_coord(&edit, x_avl, 8.0f, u, row_h) == 3);
		CHECK(nk_textedit_locate_coord(&edit, x_full, 8.0f, u, row_h) == 4);
		CHECK(nk_textedit_locate_coord(&edit, x_full + 100.0f, 8.0f, u, row_h) == 4);
		CHECK(nk_textedit_locate_coord(&edit, -1.0f, 8.0f, u, row_h) == 0);
	}
	nk_textedit_free(&edit);

	/* multi-line: '\n' не кернится, каретка строки 2 по ширинам "LT" */
	{
		struct nk_text_edit e2;
		char buf2[64];
		struct nk_user_font_glyph glt;
		float x_lt, x_l_end;
		memset(&e2, 0, sizeof(e2));
		memset(buf2, 0, sizeof(buf2));
		nk_textedit_init_fixed(&e2, buf2, sizeof(buf2));
		nk_str_append_str_char(&e2.string, "AV\nLT");
		u->query(u->userdata, u->height, &glt, 'L', 'T');
		x_lt = u->width(u->userdata, u->height, "LT", 2);
		x_l_end = glt.xadvance; /* правый край L в ряду 2 */
		/* x на правом краю ряда 2 (== конец строки) — каретка после T */
		CHECK(nk_textedit_locate_coord(&e2, x_lt, 25.0f, u, row_h) == 5);
		CHECK(nk_textedit_locate_coord(&e2, x_l_end - 0.01f, 25.0f, u, row_h) == 4);
		CHECK(nk_textedit_locate_coord(&e2, 0.0f, 8.0f, u, row_h) == 0);
		/* за правым краем ряда 0 — каретка перед '\n' (индекс 2) */
		CHECK(nk_textedit_locate_coord(&e2, 1000.0f, 8.0f, u, row_h) == 2);
		nk_textedit_free(&e2);
	}

	nk_font_atlas_clear(&atlas);
}

/* 6: control — шрифт без PairPos; Extension-путь без мусора */
static void kern_controls(void)
{
	{
		struct nk_font_atlas atlas;
		struct nk_font *font = NULL;
		const struct nk_user_font *u = bake_font(NOKERN_FONT, 13.0f, &atlas, &font);
		CHECK(u != NULL);
		if (u && font) {
			float w_av = u->width(u->userdata, u->height, "AV", 2);
			float w_a = u->width(u->userdata, u->height, "A", 1);
			float w_v = u->width(u->userdata, u->height, "V", 1);
			struct nk_user_font_glyph g1, g2;
			CHECK(font->stb != NULL);
			CHECK(stbtt_GetCodepointKernAdvance(font->stb, 'A', 'V') == 0);
			CHECK(w_av == w_a + w_v);
			u->query(u->userdata, u->height, &g1, 'A', 'V');
			u->query(u->userdata, u->height, &g2, 'A', 0);
			CHECK(g1.xadvance == g2.xadvance);
		}
		nk_font_atlas_clear(&atlas);
	}
	{
		struct nk_font_atlas atlas;
		struct nk_font *font = NULL;
		const struct nk_user_font *u = bake_font(EXT_FONT, 13.0f, &atlas, &font);
		CHECK(u != NULL);
		if (u && font) {
			float w_av = u->width(u->userdata, u->height, "AV", 2);
			float w_a = u->width(u->userdata, u->height, "A", 1);
			float w_v = u->width(u->userdata, u->height, "V", 1);
			struct nk_user_font_glyph g1, g2;
			CHECK(font->stb != NULL);
			CHECK(stbtt_GetCodepointKernAdvance(font->stb, 'A', 'V') == 0);
			CHECK(w_av == w_a + w_v);
			u->query(u->userdata, u->height, &g1, 'A', 'V');
			u->query(u->userdata, u->height, &g2, 'A', 0);
			CHECK(g1.xadvance == g2.xadvance);
			CHECK(u->width(u->userdata, u->height, "AVLT WAY", 8) ==
				draw_compose(u, "AVLT WAY", 8));
		}
		nk_font_atlas_clear(&atlas);
	}
}

int main(void)
{
	if (fixture_absent(KERN_FONT) || fixture_absent(EXT_FONT)) {
		printf("kern_paths: SKIP (missing fixtures: " KERN_FONT ", " EXT_FONT ")\n");
		return 77;
	}
	{
		struct nk_font_atlas atlas;
		struct nk_font *font = NULL;
		const struct nk_user_font *u = bake_font(KERN_FONT, 13.0f, &atlas, &font);
		CHECK(u != NULL);
		if (u && font) {
			kern_core(u, font);
			measure_draw_corpus(u);
			kern_clamp(u);
			kern_bounds(u);
		}
		nk_font_atlas_clear(&atlas);
	}
	kern_locate();
	kern_controls();

	printf("kern_paths: %d checks, %d fails\n", g_checks, g_fails);
	return g_fails ? 1 : 0;
}
