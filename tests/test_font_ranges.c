/* FONT-03: покрытие Unicode-диапазонов и API span'ов/mask.
 *
 * Проба глифов — nk_font_find_glyph поверх forma_platform_font_nuklear:
 * кодовая точка вне настроенных диапазонов возвращает font->fallback
 * (глиф '?' либо первый глиф font'а); точка внутри диапазона возвращает
 * собственный элемент glyph-таблицы. Отсутствующий глиф ВНУТРИ диапазона
 * (font не имеет формы) запекается как .notdef — это допустимо и тестом
 * не отвергается.
 *
 * Проверки:
 *   1. TEXT-пресет (дефолт): латиница и кириллица запечены, греческая
 *      точка вне диапазона -> fallback.
 *   2. load_ranges(GREEK): греческий запечён, латиница -> fallback.
 *   3. load_spans: пользовательский диапазон, сортировка и объединение
 *      перекрывающихся/sоприкасающихся span'ов.
 *   4. Невалидные span'ы и маски отклоняются (load и set_*).
 *   5. set_ranges переключает покрытие (синхронно вне render) и откат
 *      валидного возврата.
 *   6. load_many с span'ами в дескрипторах: один bake, покрытие по каждому.
 *   7. Некорректный non-BMP span и emoji-диапазон на font'е без таких
 *      глифов: загрузка не падает, atlas согласован, кадр рендерится.
 *   8. FormaFontDesc: приоритет spans > ranges > glyphs.
 *   9. Доступор размера атласа (forma_platform_font_atlas_size).
 *
 * usage: test_font_ranges
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "platform/platform.h"
#include "core/window/forma_window_internal.h"
#include "core/resources/forma_font_internal.h"

extern void (*forma_platform_fonts_build_hook)(void);

static int g_builds;
static void hook_count(void) { g_builds++; }

#define CHECK(cond) do { if (!(cond)) { \
	printf("font_ranges: FAIL %s (line %d)\n", #cond, __LINE__); \
	return 1; \
} } while (0)

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static bool test_root_and_render(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return false;
	forma_window_render(window);
	return true;
}

/* Точка вне диапазонов -> fallback; внутри -> собственный глиф. */
static bool baked(const FormaFont *font, uint32_t rune) {
	const struct nk_font *nk = forma_platform_font_nuklear(font->platform);
	if (!nk || !nk->fallback) return false;
	return nk_font_find_glyph(nk, (nk_rune)rune) != nk->fallback;
}

/* ---------- 1. TEXT-пресет по умолчанию ---------- */

static int test_text_preset(void) {
	FormaWindow *window = test_window("font ranges text");
	CHECK(window);
	FormaFont *font = forma_window_get_font(window);
	CHECK(test_root_and_render(window));

	CHECK(baked(font, 0x0020));      /* пробел */
	CHECK(baked(font, 0x0041));      /* 'A' */
	CHECK(baked(font, 0x00FF));      /* ÿ Latin-1 */
	CHECK(baked(font, 0x0416));      /* Ж кириллица */
	CHECK(baked(font, 0x052F));      /* верх кириллического диапазона */
	CHECK(baked(font, 0x2013));      /* en-dash, General Punctuation */
	/* Вне TEXT: греческий, латиница расширенная, арабский. */
	CHECK(!baked(font, 0x03A9));     /* Ω */
	CHECK(!baked(font, 0x0152));     /* Œ */
	CHECK(!baked(font, 0x0623));     /* أ */

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. load_ranges(GREEK) ---------- */

static int test_load_ranges_greek(void) {
	FormaWindow *window = test_window("font ranges greek");
	CHECK(window);
	g_builds = 0;
	FormaFont *font = forma_font_load_ranges(window, "fonts/sharetech.otf", 18.0f, FORMA_FONT_RANGE_GREEK);
	CHECK(font);
	CHECK(g_builds == 1);
	CHECK(test_root_and_render(window));

	CHECK(baked(font, 0x0391));      /* Α */
	CHECK(baked(font, 0x03A9));      /* Ω */
	CHECK(baked(font, 0x1F00));      /* политонический */
	CHECK(!baked(font, 0x0416));     /* кириллица вне GREEK */
	CHECK(!baked(font, 0x0041));     /* латиница вне GREEK */

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. load_spans: сортировка и объединение ---------- */

static int test_load_spans_merge(void) {
	FormaWindow *window = test_window("font ranges spans");
	CHECK(window);
	/* Несортированный ввод с перекрытием и соприкосновением:
	 * {20-FF} + {2000-206F} + {100-150} + {140-180} -> {20-180, 2000-206F}
	 * (0x100 примыкает к 0xFF, слияние объединяет всю цепочку). */
	FormaFontRangeSpan spans[] = {
		{0x2000u, 0x206Fu},
		{0x0020u, 0x00FFu},
		{0x0100u, 0x0150u},
		{0x0140u, 0x0180u}
	};
	FormaFont *font = forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, spans, 4);
	CHECK(font);
	CHECK(test_root_and_render(window));
	CHECK(font->span_count == 2);
	CHECK(font->spans[0].first == 0x20 && font->spans[0].last == 0x180);
	CHECK(font->spans[1].first == 0x2000 && font->spans[1].last == 0x206F);

	CHECK(baked(font, 0x0041));
	CHECK(baked(font, 0x014F));      /* внутри объединённого 100-180 */
	CHECK(baked(font, 0x2014));
	CHECK(!baked(font, 0x03A9));

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Невалидные span'ы и маски ---------- */

static int test_invalid_inputs(void) {
	FormaWindow *window = test_window("font ranges invalid");
	CHECK(window);
	CHECK(test_root_and_render(window));
	FormaFont *font = forma_window_get_font(window);

	g_builds = 0;
	FormaFontRangeSpan bad_low = {0x0001u, 0x0005u};   /* control-зона */
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, &bad_low, 1));
	FormaFontRangeSpan bad_order = {0x0030u, 0x0010u}; /* first > last */
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, &bad_order, 1));
	FormaFontRangeSpan bad_max = {0x0040u, 0x110000u}; /* за пределами Unicode */
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, &bad_max, 1));
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, NULL, 3));
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, NULL, 0));
	CHECK(!forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, &bad_low, 0));
	CHECK(!forma_font_load_ranges(window, "fonts/sharetech.otf", 18.0f, 0)); /* пустая маска */
	CHECK(!forma_font_load_ranges(window, "fonts/sharetech.otf", 18.0f, 1u << 20)); /* неизвестный бит */
	CHECK(g_builds == 0); /* отказы валидации не перестраивают atlas */

	/* set_* с невалидными аргументами не меняют покрытие. */
	CHECK(!forma_font_set_ranges(font, 1u << 24));
	CHECK(baked(font, 0x0416));
	CHECK(!forma_font_set_spans(font, &bad_order, 1));
	CHECK(baked(font, 0x0416));
	CHECK(!forma_font_set_spans(font, NULL, 0));

	/* Валидная маска с неизвестными битами в комбинации отклоняется. */
	CHECK(!forma_font_set_ranges(font, FORMA_FONT_RANGE_GREEK | (1u << 30)));
	CHECK(baked(font, 0x0416));

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. set_ranges: переключение покрытия ---------- */

static int test_set_ranges_switch(void) {
	FormaWindow *window = test_window("font ranges set");
	CHECK(window);
	CHECK(test_root_and_render(window));
	FormaFont *font = forma_window_get_font(window);

	g_builds = 0;
	CHECK(forma_font_set_ranges(font, FORMA_FONT_RANGE_GREEK));
	CHECK(g_builds == 1);
	CHECK(baked(font, 0x03A9));
	CHECK(!baked(font, 0x0416));

	/* Возврат к TEXT: no-op-повтор той же маски не даёт bake. */
	CHECK(forma_font_set_ranges(font, FORMA_FONT_RANGE_TEXT));
	CHECK(g_builds == 2);
	CHECK(baked(font, 0x0416));
	CHECK(!baked(font, 0x03A9));
	CHECK(forma_font_set_ranges(font, FORMA_FONT_RANGE_TEXT));
	CHECK(g_builds == 2);

	/* set_spans: покрытие валидным набором span'ов. */
	FormaFontRangeSpan spans[] = {{0x0400u, 0x0420u}};
	CHECK(forma_font_set_spans(font, spans, 1));
	CHECK(g_builds == 3);
	CHECK(baked(font, 0x0410));
	CHECK(!baked(font, 0x0430));     /* за верхом 0x420 */
	CHECK(!baked(font, 0x0041));

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. load_many со span'ами в дескрипторах ---------- */

static int test_load_many_spans(void) {
	FormaWindow *window = test_window("font ranges many");
	CHECK(window);
	CHECK(test_root_and_render(window));

	FormaFontDesc descs[3] = {
		{.path = "fonts/sharetech.otf", .size = 14.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/sharetech.otf", .size = 16.0f, .ranges = FORMA_FONT_RANGE_GREEK},
		{.path = "fonts/sharetech.otf", .size = 18.0f,
		 .spans = (const FormaFontRangeSpan[]){{0x0410u, 0x044Fu}}, .span_count = 1}
	};
	FormaFont *fonts[3] = {0};
	g_builds = 0;
	CHECK(forma_font_load_many(window, descs, 3, fonts));
	CHECK(g_builds == 1);
	CHECK(baked(fonts[0], 0x0416));
	CHECK(!baked(fonts[0], 0x03A9));
	CHECK(baked(fonts[1], 0x03A9));
	CHECK(!baked(fonts[1], 0x0416));
	/* Пробы "запечён" не берут первый глиф диапазона: у font'а без '?' в
	 * диапазонах fallback = glyphs[0], и указатель совпадает с первым
	 * глифом — 0x0415 ('Е') однозначен. */
	CHECK(baked(fonts[2], 0x0415));
	CHECK(!baked(fonts[2], 0x0450)); /* за верхом 0x44F */

	/* Приоритет: spans перекрывают ranges и glyphs. */
	FormaFontDesc precedence = {
		.path = "fonts/sharetech.otf", .size = 20.0f,
		.glyphs = FORMA_FONT_GLYPHS_ICONS, .ranges = FORMA_FONT_RANGE_GREEK,
		.spans = (const FormaFontRangeSpan[]){{0x0400u, 0x0450u}}, .span_count = 1
	};
	FormaFont *pfont = NULL;
	CHECK(forma_font_load_many(window, &precedence, 1, &pfont));
	CHECK(pfont && pfont->span_count == 1 && pfont->spans[0].first == 0x400);
	CHECK(baked(pfont, 0x0415));
	CHECK(!baked(pfont, 0x03A9));

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. non-BMP диапазон и font без глифов ---------- */

static int test_non_bmp_tolerance(void) {
	FormaWindow *window = test_window("font ranges non-bmp");
	CHECK(window);
	CHECK(test_root_and_render(window));

	/* sharetech не содержит emoji: валидный диапазон без глифов разрешён. */
	FormaFontRangeSpan spans[] = {{0x1F600u, 0x1F64Fu}, {0x0410u, 0x044Fu}};
	FormaFont *font = forma_font_load_spans(window, "fonts/sharetech.otf", 18.0f, spans, 2);
	CHECK(font);
	CHECK(baked(font, 0x0415));      /* кириллица запечена */
	forma_window_render(window);

	/* Кирпичный span (first > last) сверх диапазона Unicode отсекается
	 * валидацией: 0x10FFFF допустим, 0x110000 - нет. */
	FormaFontRangeSpan edge = {0x10FF00u, 0x10FFFFu};
	FormaFont *edge_font = forma_font_load_spans(window, "fonts/sharetech.otf", 16.0f, &edge, 1);
	CHECK(edge_font);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. Размер атласа ---------- */

static int test_atlas_size(void) {
	FormaWindow *window = test_window("font ranges atlas size");
	CHECK(window);
	CHECK(test_root_and_render(window));

	int width = 0, height = 0;
	CHECK(forma_platform_font_atlas_size(window->platform, &width, &height));
	CHECK(width > 0 && height > 0);

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_font_ranges(int argc, char **argv) {
    (void)argc; (void)argv;
	forma_platform_fonts_build_hook = hook_count;

	int rc = test_text_preset();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (text_preset)\n", rc); return rc; }
	rc = test_load_ranges_greek();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (load_ranges_greek)\n", rc); return 10 + rc; }
	rc = test_load_spans_merge();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (load_spans_merge)\n", rc); return 20 + rc; }
	rc = test_invalid_inputs();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (invalid_inputs)\n", rc); return 30 + rc; }
	rc = test_set_ranges_switch();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (set_ranges_switch)\n", rc); return 40 + rc; }
	rc = test_load_many_spans();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (load_many_spans)\n", rc); return 50 + rc; }
	rc = test_non_bmp_tolerance();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (non_bmp_tolerance)\n", rc); return 60 + rc; }
	rc = test_atlas_size();
	if (rc) { fprintf(stderr, "font_ranges FAIL %d (atlas_size)\n", rc); return 70 + rc; }

	printf("OK font ranges: preset coverage, custom spans with sort/merge, mask switch, validation, load_many precedence, non-BMP tolerance\n");
	return 0;
}
