#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * 0.9.3: многострочный Input и перенос Label (FORMA_TEXT_OVERFLOW_WRAP).
 *
 * Multiline наблюдаем через публичный контент (forma_input_get), on_submit
 * и фактическую высоту (bounds). Wrap наблюдаем по пикселям back-буфера:
 * nk_sdl3_render опустошает command buffer (nk_clear), поэтому строки
 * считываются чтением GL-кадра и кластеризацией строк с текстом.
 */

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	SDL_PushEvent(&event);
}

static void forma_test_push_tap(SDL_Keycode code, SDL_Keymod mod) {
	forma_test_push_key(code, mod, true);
	forma_test_push_key(code, mod, false);
}

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static bool forma_test_text_of(FormaWidget *input, const char **out) {
	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg) || !cfg.text.value) return false;
	*out = cfg.text.value;
	return true;
}

/* ---------- 1. multiline: Enter вставляет '\n', on_submit не зовётся ---------- */

static int forma_test_submit_count;

static void forma_test_submit_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	forma_test_submit_count++;
}

static int test_multiline_enter_newline(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml enter");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f),
		.size.height = forma_size_fixed(120.0f),
		.multiline = forma_bool(true)
	));
	FormaWidget *single = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f),
		.size.height = forma_size_fixed(40.0f)
	));
	if (!input || !single || !forma_widget_add(root, input) || !forma_widget_add(root, single)) { forma_window_destroy(window); return 2; }

	FormaInputConfig got;
	if (!forma_input_get(input, &got) || !got.multiline.set || !got.multiline.value) { forma_window_destroy(window); return 3; }
	if (!forma_input_get(single, &got) || !got.multiline.set || got.multiline.value) { forma_window_destroy(window); return 4; }

	forma_test_submit_count = 0;
	if (!forma_input_set_on_submit(input, forma_test_submit_cb, NULL) ||
		!forma_input_set_on_submit(single, forma_test_submit_cb, NULL)) { forma_window_destroy(window); return 5; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 6; }
	forma_window_render(window);

	static const char ab[] = "ab";
	forma_test_push_text(ab);
	forma_window_render(window);
	forma_test_push_tap(SDLK_RETURN, SDL_KMOD_NONE);
	forma_window_render(window);
	static const char cd[] = "cd";
	forma_test_push_text(cd);
	forma_window_render(window);

	const char *text = NULL;
	if (!forma_test_text_of(input, &text) || strcmp(text, "ab\ncd") != 0) { forma_window_destroy(window); return 7; }
	if (forma_test_submit_count != 0) { forma_window_destroy(window); return 8; }

	/* Однострочный: Enter коммитит (on_submit), '\n' не вставляется. */
	if (!forma_widget_set_focus(single)) { forma_window_destroy(window); return 9; }
	forma_window_render(window);
	forma_test_push_text(ab);
	forma_window_render(window);
	forma_test_push_tap(SDLK_RETURN, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(single, &text) || strcmp(text, "ab") != 0) { forma_window_destroy(window); return 10; }
	if (forma_test_submit_count != 1) { forma_window_destroy(window); return 11; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. multiline: высота по числу строк ---------- */

static int test_multiline_measure(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml measure");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	/* Две '\n'-строки: auto-высота ~ 2 ряда. Сосед-однострочник — 1 ряд. */
	FormaWidget *ml = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(200.0f),
		.multiline = forma_bool(true),
		.text = forma_string("line one\nline two")
	));
	FormaWidget *sl = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(200.0f),
		.text = forma_string("line one line two")
	));
	if (!ml || !sl || !forma_widget_add(root, ml) || !forma_widget_add(root, sl)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	FormaRect bml, bsl;
	if (!forma_widget_get_bounds(ml, &bml) || !forma_widget_get_bounds(sl, &bsl)) { forma_window_destroy(window); return 4; }
	if (bml.height <= bsl.height) { forma_window_destroy(window); return 5; }
	if (bml.height < bsl.height * 1.5f) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. multiline: UTF-8 построчно ---------- */

static int test_multiline_utf8(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml utf8");
	if (!window) return 1;

	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f),
		.size.height = forma_size_fixed(120.0f),
		.multiline = forma_bool(true),
		.text = forma_string("мир\nтруд")
	));
	if (!input) { forma_window_destroy(window); return 2; }
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	static const char may[] = "май";
	forma_test_push_text(may);
	forma_window_render(window);

	const char *text = NULL;
	if (!forma_test_text_of(input, &text) || strcmp(text, "мир\nтрудмай") != 0) { fprintf(stderr, "utf8 text=[%s]\n", text ? text : "(null)"); forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. label wrap: фактический перенос по пикселям кадра ---------- */

/* Число горизонтальных кластеров строк с текстом внутри rect. После
 * nk_sdl3_render (swap) back-буфер хранит кадр предыдущего render: ещё один
 * render с тем же состоянием кладёт его на back-буфер, откуда читаем. */
static int forma_test_count_text_rows(FormaWindow *window, FormaRect bounds) {
	/* После swap back-буфер содержит предыдущий кадр: второй render с тем же
	 * состоянием кладёт его на back-буфер, откуда читаем. */
	forma_window_render(window);
	forma_window_render(window);

	GLint viewport[4] = {0};
	glGetIntegerv(GL_VIEWPORT, viewport);
	int px_w = viewport[2], px_h = viewport[3];
	int x = (int)bounds.x;
	int y = px_h - (int)(bounds.y + bounds.height); /* GL: низ вверх */
	int w = (int)bounds.width;
	int h = (int)bounds.height;
	if (w <= 0 || h <= 0) return -1;
	if (x < 0 || y < 0 || x + w > px_w || y + h > px_h) return -1;

	GLubyte *pixels = malloc((size_t)w * h * 4);
	if (!pixels) return -1;
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

	int lines = 0;
	int prev_row_text = 0;
	for (int row = h - 1; row >= 0; row--) {
		int text_pixels = 0;
		for (int col = 0; col < w; col++) {
			const GLubyte *p = &pixels[((size_t)row * w + col) * 4];
			if (p[0] > 100 && p[1] > 100 && p[2] > 100) text_pixels++;
		}
		int is_text = text_pixels > 2;
		if (is_text && !prev_row_text) lines++;
		prev_row_text = is_text;
	}
	free(pixels);
	return lines;
}

static int test_label_wrap(void) {
	FormaWindow *window = forma_test_window("FormaGUI label wrap");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	/* Узкий (120) высокий (200) label: длинный текст обязан разойтись
	 * на несколько строк. */
	FormaWidget *wrap = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fixed(120.0f),
		.size.height = forma_size_fixed(200.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP,
		.text = forma_string("the quick brown fox jumps over the lazy dog")
	));
	FormaWidget *clip = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fixed(120.0f),
		.size.height = forma_size_fixed(200.0f),
		.text = forma_string("the quick brown fox jumps over the lazy dog")
	));
	if (!wrap || !clip || !forma_widget_add(root, wrap) || !forma_widget_add(root, clip)) { forma_window_destroy(window); return 3; }

	FormaLabelConfig got;
	if (!forma_label_get(wrap, &got) || got.overflow != FORMA_TEXT_OVERFLOW_WRAP) { forma_window_destroy(window); return 4; }

	forma_window_render(window);

	FormaRect bwrap, bclip;
	if (!forma_widget_get_bounds(wrap, &bwrap) || !forma_widget_get_bounds(clip, &bclip)) { forma_window_destroy(window); return 5; }
	int wrap_lines = forma_test_count_text_rows(window, bwrap);
	int clip_lines = forma_test_count_text_rows(window, bclip);
	if (wrap_lines < 2) { fprintf(stderr, "wrap_lines=%d\n", wrap_lines); forma_window_destroy(window); return 6; }
	if (clip_lines != 1) { fprintf(stderr, "clip_lines=%d\n", clip_lines); forma_window_destroy(window); return 7; }

	/* Set переключает режимы. */
	if (!forma_label_set(wrap, forma_label_config(.overflow = FORMA_TEXT_OVERFLOW_CLIP))) { forma_window_destroy(window); return 8; }
	int after = forma_test_count_text_rows(window, bwrap);
	if (after != 1) { fprintf(stderr, "after=%d\n", after); forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. label wrap: выравнивание и нехватка высоты ---------- */

static int test_label_wrap_alignment(void) {
	FormaWindow *window = forma_test_window("FormaGUI label wrap2");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	/* Высота 24 вмещает ровно одну строку (font 18): вторая не рисуется. */
	FormaWidget *small = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fixed(120.0f),
		.size.height = forma_size_fixed(24.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
		.text = forma_string("aa bb cc dd ee ff gg hh ii jj kk ll mm nn oo pp")
	));
	if (!small || !forma_widget_add(root, small)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	FormaRect bounds;
	if (!forma_widget_get_bounds(small, &bounds)) { forma_window_destroy(window); return 4; }
	int lines = forma_test_count_text_rows(window, bounds);
	if (lines != 1) { fprintf(stderr, "small lines=%d\n", lines); forma_window_destroy(window); return 5; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_widgets_text(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_multiline_enter_newline())) { fprintf(stderr, "test_multiline_enter_newline: FAIL %d\n", code); return code; }
	if ((code = test_multiline_measure())) { fprintf(stderr, "test_multiline_measure: FAIL %d\n", code); return code; }
	if ((code = test_multiline_utf8())) { fprintf(stderr, "test_multiline_utf8: FAIL %d\n", code); return code; }
	if ((code = test_label_wrap())) { fprintf(stderr, "test_label_wrap: FAIL %d\n", code); return code; }
	if ((code = test_label_wrap_alignment())) { fprintf(stderr, "test_label_wrap_alignment: FAIL %d\n", code); return code; }
	printf("test_widgets_text: OK\n");
	return 0;
}
