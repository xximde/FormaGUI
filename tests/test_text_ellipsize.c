#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/widgets/forma_text_internal.h"

/*
 * P06: forma_text_ellipsize не должен перемерять растущий префикс целиком.
 * Аддитивная модель шрифта (nk_font_text_width суммирует xadvance по рунам)
 * позволяет накопить ширину по одному glyph-у: O(L) байт декодирования вместо
 * O(L^2). Дифференциал — побайтовое совпадение со старым алгоритмом на
 * корпусе строк и ширин, счётчик декодированных байт фиксирует линейность.
 */

typedef struct {
	float base;
	float step;
	size_t decoded_bytes;
	size_t calls;
} FontModel;

static float model_advance(nk_rune rune, const FontModel *m) {
	return m->base + (float)(rune % 7u) * m->step;
}

/* Аддитивная ширина строки: декодирует руны, суммирует advances, считает
 * декодированные байты — та же сумма и порядок, что у nk_font_text_width. */
static float model_width(nk_handle userdata, float height, const char *text, int len) {
	(void)height;
	FontModel *m = (FontModel *)userdata.ptr;
	if (!m || !text || !len) return 0.0f;
	m->calls++;
	int position = 0;
	float width = 0.0f;
	while (position < len) {
		nk_rune rune = 0;
		int bytes = nk_utf_decode(text + position, &rune, len - position);
		if (bytes <= 0) break;
		m->decoded_bytes += (size_t)bytes;
		if (rune == NK_UTF_INVALID) break;
		width += model_advance(rune, m);
		position += bytes;
	}
	return width;
}

/* Старый (квадратичный) алгоритм — эталон для дифференциала. */
static int reference_ellipsize(const struct nk_user_font *font, const char *text, float available_width, char *buffer, size_t capacity) {
	static const char ellipsis[] = "\xE2\x80\xA6";
	if (!font || !font->width || !text || !buffer || !capacity || !isfinite(available_width) || available_width <= 0.0f) return 0;

	size_t size = strlen(text);
	if (!size || size > INT_MAX - 1 || size > SIZE_MAX - sizeof(ellipsis) || capacity < size + sizeof(ellipsis)) return 0;
	int length = (int)size;
	float width = font->width(font->userdata, font->height, text, length);
	if (!isfinite(width) || width <= available_width) return 0;

	float ellipsis_width = font->width(font->userdata, font->height, ellipsis, (int)(sizeof(ellipsis) - 1));
	if (!isfinite(ellipsis_width) || ellipsis_width > available_width) return 0;

	float limit = available_width - ellipsis_width;
	int position = 0, fitted = 0;
	while (position < length) {
		nk_rune rune = 0;
		int bytes = nk_utf_decode(text + position, &rune, length - position);
		if (bytes <= 0 || bytes > length - position || rune == NK_UTF_INVALID) break;
		int next = position + bytes;
		float prefix_width = font->width(font->userdata, font->height, text, next);
		if (!isfinite(prefix_width) || prefix_width > limit) break;
		fitted = next;
		position = next;
	}

	memcpy(buffer, text, (size_t)fitted);
	memcpy(buffer + fitted, ellipsis, sizeof(ellipsis));
	return 1;
}

static FontModel g_model;

static void model_reset(float base, float step) {
	g_model.base = base;
	g_model.step = step;
	g_model.decoded_bytes = 0;
	g_model.calls = 0;
}

static const struct nk_user_font *model_font(void) {
	static struct nk_user_font font;
	font.userdata.ptr = &g_model;
	font.height = 18.0f;
	font.width = model_width;
	return &font;
}

static int fit_case(const char *text, float available) {
	const struct nk_user_font *font = model_font();
	size_t capacity = forma_text_ellipsis_capacity(text);
	if (!capacity) return 1;
	char got[4096];
	char want[4096];
	memset(got, 0x7A, sizeof(got));
	memset(want, 0x7A, sizeof(want));
	int ref = reference_ellipsize(font, text, available, want, capacity);
	int rc = forma_text_ellipsize(font, text, available, got, capacity);
	if (rc != ref) {
		fprintf(stderr, "rc mismatch '%.24s' w=%.2f: got %d want %d\n", text, available, rc, ref);
		return 2;
	}
	if (rc && (memcmp(got, want, capacity) != 0)) {
		fprintf(stderr, "bytes mismatch '%.24s' w=%.2f\n", text, available);
		return 3;
	}
	return 0;
}

static int test_differential(void) {
	static const char *corpus[] = {
		"a",
		"plain ascii text that keeps going far beyond narrow widths",
		"\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xD0\xBC\xD0\xB8\xD1\x80, \xD0\xB4\xD0\xBB\xD0\xB8\xD0\xBD\xD0\xBD\xD1\x8B\xD0\xB9 \xD1\x82\xD0\xB5\xD0\xBA\xD1\x81\xD1\x82",
		"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x81\xAE\xE3\x83\x86\xE3\x82\xAD\xE3\x82\xB9\xE3\x83\x88",
		"\xF0\x9F\x98\x80\xF0\x9F\x98\x81\xF0\x9F\x98\x82 emoji \xF0\x9F\x98\x83 mix",
		"mixed ascii \xD0\xB8 \xD1\x8E\xD0\xBD\xD0\xB8\xD0\xBA\xD0\xBE\xD0\xB4 \xE6\x97\xA5 \xF0\x9F\x98\x80 together",
		"\xE2\x80" "broken utf8 " "\xC3\x28" " sequence",
		"trailing \xE2\x80",
		"\x80\x80\x80 lead continuation",
		"wi\nnewlines\tand\ttabs",
	};
	for (size_t i = 0; i < sizeof(corpus) / sizeof(corpus[0]); i++) {
		size_t len = strlen(corpus[i]);
		for (float w = 0.5f; w <= (float)len * 3.0f + 8.0f; w *= 1.618034f) {
			model_reset(1.0f, 0.375f);
			int rc = fit_case(corpus[i], w);
			if (rc) return rc;
		}
		/* Точки ровно на границах: полная ширина, ширина минус один глиф. */
		model_reset(1.0f, 0.375f);
		const struct nk_user_font *font = model_font();
		float full = font->width(font->userdata, font->height, corpus[i], (int)len);
		model_reset(1.0f, 0.375f);
		if (fit_case(corpus[i], full)) return 4;
		model_reset(1.0f, 0.375f);
		if (full > 5.0f && fit_case(corpus[i], full - 1.0f)) return 5;
	}
	return 0;
}

/* Дегенеративные случаи контракта. */
static int test_contract(void) {
	const struct nk_user_font *font = model_font();
	char buffer[64];
	memset(buffer, 0x7A, sizeof(buffer));

	model_reset(1.0f, 0.375f);
	if (forma_text_ellipsize(NULL, "abc", 10.0f, buffer, sizeof(buffer))) return 1;
	if (forma_text_ellipsize(font, NULL, 10.0f, buffer, sizeof(buffer))) return 2;
	if (forma_text_ellipsize(font, "abc", 10.0f, NULL, sizeof(buffer))) return 3;
	if (forma_text_ellipsize(font, "abc", 0.0f, buffer, sizeof(buffer))) return 4;
	if (forma_text_ellipsize(font, "abc", -4.0f, buffer, sizeof(buffer))) return 5;
	if (forma_text_ellipsize(font, "abc", NAN, buffer, sizeof(buffer))) return 6;
	if (forma_text_ellipsize(font, "", 10.0f, buffer, sizeof(buffer))) return 7;
	/* Ёмкость меньше size + 4. */
	if (forma_text_ellipsize(font, "abcdef", 3.0f, buffer, 6)) return 8;

	/* Текст помещается целиком: false, буфер не трогается. */
	model_reset(1.0f, 0.375f);
	memset(buffer, 0x7A, sizeof(buffer));
	if (forma_text_ellipsize(font, "fits", 1000.0f, buffer, sizeof(buffer))) return 9;
	for (size_t i = 0; i < sizeof(buffer); i++)
		if (buffer[i] != (char)0x7A) return 10;

	/* Многобайтовые руны участвуют в накоплении: limit = 6.625 - 2.875 = 3.75,
	 * w('a') = 3.25 влезает, w('a')+w('б') = 5.0 уже нет -> "a…". */
	model_reset(1.0f, 0.375f);
	if (!forma_text_ellipsize(font, "a\xD0\xB1\xD0\xB2", 6.625f, buffer, sizeof(buffer))) return 11;
	if (memcmp(buffer, "a\xE2\x80\xA6", 4) != 0 || buffer[4] != '\0') return 12;

	/* Первая руна уже не влезает: fitted == 0, ровно многоточие
	 * (ellipsis 51.875 <= 60, limit 8.125 < 'a' = 50). */
	model_reset(50.0f, 0.375f);
	if (!forma_text_ellipsize(font, "abcdef", 60.0f, buffer, sizeof(buffer))) return 13;
	if (memcmp(buffer, "\xE2\x80\xA6", 4) != 0) return 14;

	/* Многоточие шире доступной ширины: false. */
	model_reset(1.0f, 0.375f);
	if (forma_text_ellipsize(font, "abcdef", 2.0f, buffer, sizeof(buffer))) return 15;

	return 0;
}

/* Линейность: суммарно декодированные байты O(L), у старого алгоритма
 * квдратично. Модель шага глифов выбрана так, чтобы точка отсечения
 * находилась глубоко в строке. */
static int test_linear_work(void) {
	size_t length = 4000;
	char *text = malloc(length + 1);
	if (!text) return 1;
	for (size_t i = 0; i < length; i++) text[i] = (char)('a' + (i % 26));
	text[length] = '\0';

	const struct nk_user_font *font = model_font();
	char buffer[8192];

	model_reset(1.0f, 0.375f);
	if (!forma_text_ellipsize(font, text, 1500.0f, buffer, sizeof(buffer))) { free(text); return 2; }
	size_t linear_bytes = g_model.decoded_bytes;

	model_reset(1.0f, 0.375f);
	(void)reference_ellipsize(font, text, 1500.0f, buffer, sizeof(buffer));
	size_t quadratic_bytes = g_model.decoded_bytes;

	free(text);

	/* Новый путь: пре-проверка L + многоточие 3 + руны до отсечения <= L.
	 * Строгая линейная граница с запасом. */
	if (linear_bytes > 3 * length + 8) {
		fprintf(stderr, "linear work %zu > bound %zu\n", linear_bytes, 3 * length + 8);
		return 3;
	}
	/* Старый путь на глубоком отсечении суммарно декодирует ~L^2/2 байт. */
	if (quadratic_bytes < linear_bytes * 2) {
		fprintf(stderr, "reference not quadratic enough: %zu vs %zu\n", quadratic_bytes, linear_bytes);
		return 4;
	}
	return 0;
}

int forma_test_entry_test_text_ellipsize(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc = test_differential();
	if (rc) { fprintf(stderr, "test_differential FAIL %d\n", rc); return rc; }
	rc = test_contract();
	if (rc) { fprintf(stderr, "test_contract FAIL %d\n", rc); return 10 + rc; }
	rc = test_linear_work();
	if (rc) { fprintf(stderr, "test_linear_work FAIL %d\n", rc); return 20 + rc; }
	puts("OK text ellipsize: byte-identical to quadratic reference, O(L) decoded bytes, contract guards");
	return 0;
}
