/*
 * twin_ex15_fonts_unicode.c — C-двойник примера 15 (шрифты, ranges/spans, кириллица).
 *
 * Ровно та же последовательность ядра, что в ex15_fonts_unicode.rs:
 * forma_window_create -> forma_font_load/_load_ranges/_load_spans/_load_glyphs/
 * _load_many (с отсутствующим файлом) -> forma_font_set_size/_set_ranges/
 * _set_spans -> forma_window_set_font -> forma_ui_build (font_size на узле,
 * кириллические строки) -> 3 кадра -> forma_label_get/forma_input_set/get ->
 * forma_widget_set_font/_get_font/_set_font_size -> request_close -> destroy.
 *
 * Ловушка C-слоя (замер c/probe_font15.c): поле узла `font` имеет тип
 * `FormaFontRef{FormaFont *value; bool set}` (forma_font.h:19-22). Запись
 * `.font = f` компилируется благодаря brace elision как {value=f, set=false},
 * ядро читает её как UNSET и узел наследует default font окна
 * (forma_widget_get_font == NULL). Обязан `forma_font_ref(f)` — безопасный слой
 * так и делает (gen_nodes.rs: `f::FormaFontRef { value, set: true }`).
 *
 * Окно не показывается. Сборка (из корня репозитория):
 *   gcc ../c/twin_ex15_fonts_unicode.c \
 *       -I src/includes -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex15_fonts_unicode.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — fonts & unicode"),
		.width = 460, .height = 360, .resizable = forma_bool(true),
		.root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	char p_default[4096], p_ranges[4096], p_spans[4096], p_icon[4096], p_missing[4096];
	const char *fd = env_or("FORMA_FONTS_DIR", "fonts");
	/* Только поставляемые репозиторием файлы: проприетарные фикстуры atom.ttf/
	 * text.ttf в tree нет, CI обязан проходить тем же прогоном, что и локально. */
	snprintf(p_default, sizeof p_default, "%s/sharetech.otf", fd);
	snprintf(p_ranges, sizeof p_ranges, "%s/sharetech.otf", fd);
	snprintf(p_spans, sizeof p_spans, "%s/cascadia.ttf", fd);
	snprintf(p_icon, sizeof p_icon, "%s/cascadia.ttf", fd);
	snprintf(p_missing, sizeof p_missing, "%s/definitely-missing-font.ttf", fd);

	/* 1) default окна (полный TEXT). */
	FormaFont *font_default = forma_font_load(win, p_default, 16.0f);
	CHECK(font_default, "forma_font_load(sharetech)");
	CHECK(forma_window_set_font(win, font_default), "forma_window_set_font");
	CHECK(forma_window_get_font(win) == font_default, "forma_window_get_font эхо");

	/* 2) ranges-маска. */
	FormaFont *cyr = forma_font_load_ranges(win, p_ranges, 14.0f,
		FORMA_FONT_RANGE_LATIN | FORMA_FONT_RANGE_CYRILLIC | FORMA_FONT_RANGE_PUNCTUATION);
	CHECK(cyr, "forma_font_load_ranges");
	CHECK(forma_font_set_ranges(cyr, FORMA_FONT_RANGE_CYRILLIC | FORMA_FONT_RANGE_PUNCTUATION),
		"forma_font_set_ranges");
	CHECK(forma_font_set_size(cyr, 15.5f), "forma_font_set_size");

	/* 3) spans 0x400..0x52F, затем пересборка на 0x460..0x52F. */
	FormaFontRangeSpan spans[1] = { { .first = 0x400u, .last = 0x52Fu } };
	FormaFont *spans_font = forma_font_load_spans(win, p_spans, 16.0f, spans, 1);
	CHECK(spans_font, "forma_font_load_spans");
	spans[0].first = 0x460u;
	CHECK(forma_font_set_spans(spans_font, spans, 1), "forma_font_set_spans");

	/* 4) иконки. */
	FormaFont *icons = forma_font_load_glyphs(win, p_icon, 16.0f, FORMA_FONT_GLYPHS_ICONS);
	CHECK(icons && icons != font_default, "forma_font_load_glyphs(ICONS)");

	/* 5) load_many — ТРАНЗАКЦИЯ (src/core/resources/forma_font.c:419-443): любой нестагнутый
	 * шрифт или отказ перестроения откатывает весь пакет
	 * (`while (done) forma_font_unstage(staged[--done])`, :434-438), функция
	 * возвращает false и НЕ трогает out_fonts; `count == 0` — истинный no-op
	 * до проверки аргументов (:425). */
	FormaFontDesc good[2] = {
		{ .path = p_default, .size = 13.0f },
		{ .path = p_ranges, .size = 13.0f, .ranges = FORMA_FONT_RANGE_CYRILLIC },
	};
	FormaFont *many[2] = { NULL, NULL };
	CHECK(forma_font_load_many(win, good, 2, many), "forma_font_load_many (валидная пара)");
	CHECK(many[0] && many[1], "валидная пара обязана загрузиться целиком");

	FormaFontDesc bad[2] = {
		{ .path = p_default, .size = 13.0f },
		{ .path = p_missing, .size = 13.0f },
	};
	FormaFont *none[2] = { NULL, NULL };
	CHECK(!forma_font_load_many(win, bad, 2, none),
		"пакет с отсутствующим файлом обязан отвергаться целиком");
	CHECK(none[0] == NULL && none[1] == NULL, "отказ не имеет заполнять out_fonts");

	CHECK(forma_font_load_many(win, NULL, 0, NULL), "count == 0 — истинный no-op");
	printf("[ok] load_many: транзакция — 2/2 ок, mixed-отказ = 0/2, count=0 = true\n");

	FormaWidget *root_slot = NULL, *headline = NULL, *subhead = NULL, *callsign = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"), .direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f), .spacing = forma_spacing(6.0f),
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("headline"), .text = forma_string("ЭКИПАЖ «АНДРОМЕДА»"),
				.font_size = forma_metric(22.0f), .font = forma_font_ref(font_default),
				.text_color = forma_color_rgb((uint8_t)120, (uint8_t)190, (uint8_t)255)),
			FuiLabel(.name = forma_string("subhead"), .text = forma_string("Ёж йу ьъ — буквы №42"),
				.font_size = forma_metric(14.0f), .font = forma_font_ref(cyr)),
			FuiInput(.name = forma_string("callsign"), .placeholder = forma_string("позывной"),
				.max_length = forma_count(24)))));
	CHECK(built.error == FORMA_UI_OK, "forma_ui_build");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	headline = forma_window_find_widget(win, "headline");
	subhead = forma_window_find_widget(win, "subhead");
	callsign = forma_window_find_widget(win, "callsign");
	CHECK(headline && subhead && callsign && root_slot, "find_widget");

	/* Round-trip кириллицы. */
	FormaLabelConfig lc = {0};
	CHECK(forma_label_get(headline, &lc) && lc.text.set
		&& strcmp(lc.text.value, "ЭКИПАЖ «АНДРОМЕДА»") == 0, "forma_label_get кириллица");
	printf("[ok] headline round-trip = %u байт UTF-8\n", (unsigned)strlen(lc.text.value));

	/* Узловой font: subhead привязан к cyr, headline — к default узлом. */
	CHECK(forma_widget_get_font(subhead) == cyr, "узловой font не тот");
	/* Корень font не имеет — наследует default окна (NULL ≠ «ноль»). */
	CHECK(forma_widget_get_font(root_slot) == NULL, "unset font читается ненулевым");

	/* Императивная подмена шрифта и кегля. */
	CHECK(forma_widget_set_font(headline, spans_font), "forma_widget_set_font");
	CHECK(forma_widget_get_font(headline) == spans_font, "forma_widget_get_font эхо");
	CHECK(forma_widget_set_font_size(headline, 20.0f), "forma_widget_set_font_size");
	float fs = forma_widget_get_font_size(headline);
	printf("[ok] headline font_size echo = %g\n", fs);
	CHECK(fs > 19.99f && fs < 20.01f, "kegel рассогласован");

	FormaInputConfig ic = {0};
	CHECK(forma_input_set(callsign, &(FormaInputConfig){ .text = forma_string("Щукапей-42") }),
		"forma_input_set");
	CHECK(forma_input_get(callsign, &ic) && strcmp(ic.text.value, "Щукапей-42") == 0,
		"forma_input_get кириллица");

	FormaRect rb;
	CHECK(forma_widget_get_bounds(root_slot, &rb), "bounds(root)");
	FormaRect hb;
	CHECK(forma_widget_get_bounds(headline, &hb) && hb.width > 50.0f && hb.height > 5.0f,
		"кириллическая строка не разложена");
	printf("[ok] headline bounds = %gx%g @ %g,%g\n", hb.width, hb.height, hb.x, hb.y);

	/* Шрифты принадлежат окну: forma_window_destroy зовёт
	 * forma_font_destroy_all (forma_font.c:493-513), который освобождает сами
	 * структуры. Явные destroy поэтому идут ДО destroy окна — после них
	 * forma_font_destroy читал бы freed-память (font->window). */
	forma_font_destroy(font_default);
	forma_font_destroy(cyr);
	forma_font_destroy(spans_font);
	forma_font_destroy(icons);
	if (many[0]) forma_font_destroy(many[0]);
	if (many[1]) forma_font_destroy(many[1]);
	forma_window_request_close(win);
	forma_window_destroy(win);
	printf("PASS twin_ex15_fonts_unicode\n");
	return 0;
}
