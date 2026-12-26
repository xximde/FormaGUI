/* B09: hit-тестирование редактора (клик/drag) на UTF-8. Прежний
 * nk_textedit_locate_coord разрешает каждую руну строки через
 * nk_str_at_const (проход от начала строки до позиции) - O(L^2) на вызов,
 * а drag срабатывает на каждый mouse-motion. Новый вариант идет строку
 * одним проходом указателя.
 *
 * Reference в тесте - дословная копия прежней реализации (str_at_const +
 * get_width + nk_str_rune_at). Для корпуса (пустая строка/ASCII/кириллица/
 * CJK/эмодзи/invalid UTF-8/многострочные с пустыми и завершающими строками)
 * тройка координат x,y обязана давать идентичный индекс каретки бит-в-бит.
 * Пустой edit дополнительно прогоняет click/drag/клавиши: до исправления
 * layout_row и locate_coord выполняли `NULL + 0` (UBSan pointer-overflow).
 * Тайминг long single-line (4000 рун) и multi-line (80 строк) печатается
 * для обоих путей.
 *
 * usage: test_nuklear_b09_locate_coord
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static float b09_width(nk_handle handle, float height, const char *text, int len) {
	nk_rune u = 0;
	int gl;
	(void)handle; (void)height;
	if (!text || !len) return 0.0f;
	gl = nk_utf_decode(text, &u, len);
	if (!gl) return 0.0f;
	if (u == NK_UTF_INVALID) u = 0xFFFD;
	return 5.0f + (float)(u % 11u) * 0.5f;
}

/* Дословная копия прежней nk_textedit_locate_coord (до B09). */
NK_INTERN int b09_reference_locate_coord(struct nk_text_edit *edit, float x, float y, const struct nk_user_font *font, float row_height)
{
	struct nk_text_edit_row r;
	int n = edit->string.len;
	float base_y = 0, prev_x;
	int i=0, k;

	r.x0 = r.x1 = 0;
	r.ymin = r.ymax = 0;
	r.num_chars = 0;

	while (i < n) {
		nk_textedit_layout_row(&r, edit, i, row_height, font);
		if (r.num_chars <= 0)
			return n;

		if (i==0 && y < base_y + r.ymin)
			return 0;

		if (y < base_y + r.ymax)
			break;

		i += r.num_chars;
		base_y += r.baseline_y_delta;
	}

	if (i >= n)
		return n;

	if (x < r.x0)
		return i;

	if (x < r.x1) {
		k = i;
		prev_x = r.x0;
		for (i=0; i < r.num_chars; ++i) {
			float w = nk_textedit_get_width(edit, k, i, font);
			if (x < prev_x+w) {
				if (x < prev_x+w/2)
					return k+i;
				else return k+i+1;
			}
			prev_x += w;
		}
	}

	if (nk_str_rune_at(&edit->string, i+r.num_chars-1) == '\n')
		return i+r.num_chars-1;
	else return i+r.num_chars;
}

struct b09_case {
	const char *name;
	const char *text;
};

static struct b09_case b09_cases[] = {
	{"empty", ""},
	{"ascii", "Hello, World! 123"},
	{"cyrillic", "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBC\xD0\xB8\xD1\x80"},
	{"cjk", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xE6\xBC\xA2\xE5\xAD\x97"},
	{"emoji", "\xF0\x9F\x98\x80\xF0\x9F\x98\x81\xF0\x9F\x99\x82"},
	{"invalid", "a\xFF\xFE" "bc\xC3\x28"},
	{"multiline", "line one\nline two\n\nfourth line"},
	{"trailing-nl", "trailing\n"},
	{"only-nl", "\n"},
	{"cr", "ab\r\ncd"}
};

static struct nk_text_edit b09_edit;
static char b09_buf[16384];
static struct nk_user_font b09_font;
static const float b09_row_height = 18.0f;

static void b09_setup(const char *text) {
	memset(b09_buf, 0, sizeof(b09_buf));
	memset(&b09_edit, 0, sizeof(b09_edit));
	nk_textedit_init_fixed(&b09_edit, b09_buf, sizeof(b09_buf));
	nk_str_append_str_char(&b09_edit.string, text);
}

static void b09_teardown(void) {
	nk_textedit_free(&b09_edit);
}

static double b09_now_ms(void) {
	/* clock() = CPU-время процесса (монотонно), не wall-clock: замеры
	 * информационные, циклы — чистое однопоточное вычисление без блокирующих
	 * вызовов, для A/B ref-vs-new CPU-метрика стабильнее wall (не ловит шум
	 * планировщика). timespec_get не использован: заголовки MinGW-w64 не
	 * объявляют его при -std=c17 (strict ANSI). SDL_GetPerformanceCounter —
	 * проектная конвенция там, где тест линкует SDL; b09 намеренно автономен
	 * (только заголовок форка, см. TEST_FORK_OWN_IMPL в tests/CMakeLists). */
	return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

int main(void) {
	int fails = 0;
	int checks = 0;

	memset(&b09_font, 0, sizeof(b09_font));
	b09_font.height = 15.0f;
	b09_font.width = b09_width;

	/* Корректность: сетка (x,y) против reference. */
	for (size_t c = 0; c < sizeof(b09_cases)/sizeof(b09_cases[0]); c++) {
		static const float xs[] = {-2.0f, 0.0f, 0.4f, 1.0f, 3.0f, 7.7f, 13.5f, 20.0f,
			33.0f, 64.0f, 100.0f, 128.0f, 256.0f, 512.0f, 100000.0f};
		static const float ys[] = {-5.0f, 0.0f, 0.5f, 8.0f, 17.0f, 17.9f, 18.0f,
			18.1f, 25.0f, 40.0f, 1000.0f};
		b09_setup(b09_cases[c].text);
		for (size_t yi = 0; yi < sizeof(ys)/sizeof(ys[0]); yi++) {
			for (size_t xi = 0; xi < sizeof(xs)/sizeof(xs[0]); xi++) {
				int r_new = nk_textedit_locate_coord(&b09_edit, xs[xi], ys[yi],
					&b09_font, b09_row_height);
				int r_ref = b09_reference_locate_coord(&b09_edit, xs[xi], ys[yi],
					&b09_font, b09_row_height);
				checks++;
				if (r_new != r_ref) {
					if (fails < 10)
						printf("b09 %s: FAIL x=%f y=%f new=%d ref=%d\n",
							b09_cases[c].name, xs[xi], ys[yi], r_new, r_ref);
					fails++;
				}
			}
		}
		b09_teardown();
	}

	/* Длинный single-line: 4000 рун. */
	{
		char long_text[4096];
		size_t off = 0;
		const char *chunk = "ab\xD1\x84";
		for (int rep = 0; rep < 1000; rep++) {
			for (const char *p = chunk; *p && off < sizeof(long_text) - 1; p++)
				long_text[off++] = *p;
		}
		long_text[off] = 0;

		b09_setup(long_text);
		static const float xs[] = {0.0f, 100.0f, 1000.0f, 3333.0f, 100000.0f};
		for (size_t xi = 0; xi < sizeof(xs)/sizeof(xs[0]); xi++) {
			int r_new = nk_textedit_locate_coord(&b09_edit, xs[xi], 5.0f, &b09_font, b09_row_height);
			int r_ref = b09_reference_locate_coord(&b09_edit, xs[xi], 5.0f, &b09_font, b09_row_height);
			checks++;
			if (r_new != r_ref) {
				printf("b09 long: FAIL x=%f new=%d ref=%d\n", xs[xi], r_new, r_ref);
				fails++;
			}
		}

		/* Тайминг: 200 кликов по каждому x. */
		const int iters = 200;
		double t0 = b09_now_ms();
		for (int it = 0; it < iters; it++)
			for (size_t xi = 0; xi < sizeof(xs)/sizeof(xs[0]); xi++)
				(void)b09_reference_locate_coord(&b09_edit, xs[xi], 5.0f, &b09_font, b09_row_height);
		double t_ref = b09_now_ms() - t0;
		t0 = b09_now_ms();
		for (int it = 0; it < iters; it++)
			for (size_t xi = 0; xi < sizeof(xs)/sizeof(xs[0]); xi++)
				(void)nk_textedit_locate_coord(&b09_edit, xs[xi], 5.0f, &b09_font, b09_row_height);
		double t_new = b09_now_ms() - t0;
		printf("b09 long(%d runes) 1-line: ref=%.3f cpu-ms new=%.3f cpu-ms (%d calls each)\n",
			1000*3, t_ref, t_new, iters * (int)(sizeof(xs)/sizeof(xs[0])));
		b09_teardown();
	}

	/* Длинный multi-line: 80 строк по 50 рун. */
	{
		char long_text[8192];
		size_t off = 0;
		const char *chunk = "xy\xD1\x8D";
		for (int rep = 0; rep < 80 * 25; rep++) {
			for (const char *p = chunk; *p && off < sizeof(long_text) - 2; p++)
				long_text[off++] = *p;
			if ((rep + 1) % 25 == 0 && off < sizeof(long_text) - 2)
				long_text[off++] = '\n';
		}
		long_text[off] = 0;

		b09_setup(long_text);
		static const float ys[] = {0.0f, 18.0f, 200.0f, 1000.0f, 2000.0f};
		for (size_t yi = 0; yi < sizeof(ys)/sizeof(ys[0]); yi++) {
			int r_new = nk_textedit_locate_coord(&b09_edit, 300.0f, ys[yi], &b09_font, b09_row_height);
			int r_ref = b09_reference_locate_coord(&b09_edit, 300.0f, ys[yi], &b09_font, b09_row_height);
			checks++;
			if (r_new != r_ref) {
				printf("b09 multi: FAIL y=%f new=%d ref=%d\n", ys[yi], r_new, r_ref);
				fails++;
			}
		}

		const int iters = 200;
		double t0 = b09_now_ms();
		for (int it = 0; it < iters; it++)
			for (size_t yi = 0; yi < sizeof(ys)/sizeof(ys[0]); yi++)
				(void)b09_reference_locate_coord(&b09_edit, 300.0f, ys[yi], &b09_font, b09_row_height);
		double t_ref = b09_now_ms() - t0;
		t0 = b09_now_ms();
		for (int it = 0; it < iters; it++)
			for (size_t yi = 0; yi < sizeof(ys)/sizeof(ys[0]); yi++)
				(void)nk_textedit_locate_coord(&b09_edit, 300.0f, ys[yi], &b09_font, b09_row_height);
		double t_new = b09_now_ms() - t0;
		printf("b09 multi(80x50): ref=%.3f cpu-ms new=%.3f cpu-ms (%d calls each)\n",
			t_ref, t_new, iters * (int)(sizeof(ys)/sizeof(ys[0])));
		b09_teardown();
	}

	/* Пустой edit: locate_coord/click/drag обязаны возвращать 0, клавиши
	 * (включая пути find_charpos -> layout_row) не должны двигать курсор.
	 * До исправления layout_row/locate_coord вычисляли `NULL + 0` -
	 * UBSan pointer-overflow на nk_str_get_const(...)==NULL пустой строки. */
	{
		static const float xs_empty[] = {-2.0f, 0.0f, 8.0f, 1000.0f};
		static const enum nk_keys keys[] = {
			NK_KEY_UP, NK_KEY_DOWN,
			NK_KEY_TEXT_LINE_START, NK_KEY_TEXT_LINE_END
		};
		b09_setup("");
		/* at_const на пустой строке обязан вернуть NULL и записать *len=0
		 * (консистентно с nk_str_get_const): не-NULL с незаписанным *len
		 * давал layout_row мусорную (int)(end - text) и декодирование за
		 * буфером (SegFault, Linux gcc PIE). */
		{
			nk_rune u = 12345;
			int l = -1;
			const char *p = nk_str_at_const(&b09_edit.string, 0, &u, &l);
			checks++;
			if (p != NULL || u != 0 || l != 0) {
				printf("b09 empty: FAIL at_const p=%p u=%u l=%d\n", (void*)p, (unsigned)u, l);
				fails++;
			}
		}
		for (size_t xi = 0; xi < sizeof(xs_empty)/sizeof(xs_empty[0]); xi++) {
			int r_new = nk_textedit_locate_coord(&b09_edit, xs_empty[xi], 8.0f, &b09_font, b09_row_height);
			checks++;
			if (r_new != 0) {
				printf("b09 empty: FAIL locate_coord x=%f new=%d\n", xs_empty[xi], r_new);
				fails++;
			}
		}
		nk_textedit_click(&b09_edit, 40.0f, 8.0f, &b09_font, b09_row_height);
		checks++;
		if (b09_edit.cursor != 0) { printf("b09 empty: FAIL click cursor=%d\n", b09_edit.cursor); fails++; }
		nk_textedit_drag(&b09_edit, 40.0f, 8.0f, &b09_font, b09_row_height);
		checks++;
		if (b09_edit.cursor != 0 || b09_edit.select_start != 0 || b09_edit.select_end != 0) {
			printf("b09 empty: FAIL drag cursor=%d sel=%d..%d\n",
				b09_edit.cursor, b09_edit.select_start, b09_edit.select_end);
			fails++;
		}
		for (size_t ki = 0; ki < sizeof(keys)/sizeof(keys[0]); ki++) {
			nk_textedit_key(&b09_edit, keys[ki], nk_false, &b09_font, b09_row_height);
			checks++;
			if (b09_edit.cursor != 0) {
				printf("b09 empty: FAIL key=%d cursor=%d\n", (int)keys[ki], b09_edit.cursor);
				fails++;
			}
		}
		/* single_line: UP/DOWN уходят в LEFT/RIGHT без find_charpos. */
		b09_edit.single_line = nk_true;
		nk_textedit_key(&b09_edit, NK_KEY_UP, nk_false, &b09_font, b09_row_height);
		checks++;
		if (b09_edit.cursor != 0) {
			printf("b09 empty: FAIL single_line UP cursor=%d\n", b09_edit.cursor);
			fails++;
		}
		b09_teardown();
	}

	if (fails) {
		printf("test_nuklear_b09_locate_coord: FAILED (%d fails, %d checks)\n", fails, checks);
		return 10 + fails;
	}
	printf("test_nuklear_b09_locate_coord: PASS (%d checks)\n", checks);
	return 0;
}
