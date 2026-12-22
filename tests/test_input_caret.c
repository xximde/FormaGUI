#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Caret Input: LINE по умолчанию, BLOCK - опциональный стиль (регрессия
 * BLOCK-по-умолчанию). Стиль не влияет на логику редактирования: одинаковые
 * сценарии ввода (вставка, стрелки, Home/End, Backspace/Delete, UTF-8,
 * многострочный Enter) дают идентичный текст в обоих режимах.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent); каждый
 * event обрабатывается ровно одним кадром forma_window_render.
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

/* ---------- 1. Стиль по умолчанию - LINE, ширина 2 px ---------- */

static int test_default_line(void) {
	FormaWindow *window = forma_test_window("FormaGUI caret default");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg)) { forma_window_destroy(window); return 3; }
	if (cfg.caret != FORMA_INPUT_CARET_LINE) { forma_window_destroy(window); return 4; }
	if (!cfg.cursor_width.set || cfg.cursor_width.value != 2.0f) { forma_window_destroy(window); return 5; }

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Явный BLOCK, set/get roundtrip ---------- */

static int test_block_roundtrip(void) {
	FormaWindow *window = forma_test_window("FormaGUI caret block");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f),
		.caret = FORMA_INPUT_CARET_BLOCK
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg) || cfg.caret != FORMA_INPUT_CARET_BLOCK) {
		forma_window_destroy(window);
		return 3;
	}

	/* set переключает в LINE и обратно. */
	if (!forma_input_set(input, forma_input_config(.caret = FORMA_INPUT_CARET_LINE))) {
		forma_window_destroy(window);
		return 4;
	}
	if (!forma_input_get(input, &cfg) || cfg.caret != FORMA_INPUT_CARET_LINE) {
		forma_window_destroy(window);
		return 5;
	}
	if (!forma_input_set(input, forma_input_config(.caret = FORMA_INPUT_CARET_BLOCK))) {
		forma_window_destroy(window);
		return 6;
	}
	if (!forma_input_get(input, &cfg) || cfg.caret != FORMA_INPUT_CARET_BLOCK) {
		forma_window_destroy(window);
		return 7;
	}

	/* UNSET не меняет стиль. */
	if (!forma_input_set(input, forma_input_config(.caret = FORMA_INPUT_CARET_UNSET))) {
		forma_window_destroy(window);
		return 8;
	}
	if (!forma_input_get(input, &cfg) || cfg.caret != FORMA_INPUT_CARET_BLOCK) {
		forma_window_destroy(window);
		return 9;
	}

	/* Невалидное значение отвергается, стиль не меняется. */
	if (forma_input_set(input, forma_input_config(.caret = (FormaInputCaret)99))) {
		forma_window_destroy(window);
		return 10;
	}
	if (!forma_input_get(input, &cfg) || cfg.caret != FORMA_INPUT_CARET_BLOCK) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Невалидный caret при create ---------- */

static int test_create_invalid(void) {
	FormaWindow *window = forma_test_window("FormaGUI caret invalid");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f),
		.caret = (FormaInputCaret)99
	));
	if (input) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Сценарий редактирования, одинаковый в LINE и BLOCK ---------- */

static int run_edit_script(FormaInputCaret caret, const char *title, char *out, size_t out_size) {
	FormaWindow *window = forma_test_window(title);
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f),
		.caret = caret
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	static const char abc[] = "abc";
	static const char x[] = "X";
	static const char z[] = "Z";
	forma_test_push_text(abc);
	forma_window_render(window);
	forma_test_push_tap(SDLK_LEFT, SDL_KMOD_NONE);
	forma_window_render(window);
	forma_test_push_text(x);
	forma_window_render(window);
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	forma_test_push_tap(SDLK_DELETE, SDL_KMOD_NONE);
	forma_window_render(window);
	forma_test_push_tap(SDLK_HOME, SDL_KMOD_NONE);
	forma_window_render(window);
	forma_test_push_text(z);
	forma_window_render(window);
	forma_test_push_tap(SDLK_END, SDL_KMOD_NONE);
	forma_window_render(window);
	static const char cyrillic[] = "Привет";
	forma_test_push_text(cyrillic);
	forma_window_render(window);

	/* Ожидание: "ZabПривет".
	 * "abc" -> LEFT -> "X" => "abXc" -> BACKSPACE (X удалён) => "abc"
	 * -> DELETE => "ab" -> HOME -> "Z" => "Zab" -> END -> "Привет". */
	static const char expected[] = "ZabПривет";

	const char *text = NULL;
	if (!forma_test_text_of(input, &text)) { forma_window_destroy(window); return 4; }
	snprintf(out, out_size, "%s", text);

	int code = strcmp(text, expected) == 0 ? 0 : 5;
	forma_window_destroy(window);
	return code;
}

static int test_edit_semantics(void) {
	char line_text[128];
	char block_text[128];
	int code = run_edit_script(FORMA_INPUT_CARET_LINE, "FormaGUI caret line", line_text, sizeof(line_text));
	if (code) { fprintf(stderr, "line script: FAIL %d text='%s'\n", code, line_text); return 1; }
	code = run_edit_script(FORMA_INPUT_CARET_BLOCK, "FormaGUI caret block2", block_text, sizeof(block_text));
	if (code) { fprintf(stderr, "block script: FAIL %d text='%s'\n", code, block_text); return 2; }
	if (strcmp(line_text, block_text) != 0) { fprintf(stderr, "texts diverge: '%s' vs '%s'\n", line_text, block_text); return 3; }
	return 0;
}

/* ---------- 5. Многострочный Enter в обоих режимах ---------- */

static int run_multiline_script(FormaInputCaret caret, const char *title, char *out, size_t out_size) {
	FormaWindow *window = forma_test_window(title);
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(120.0f),
		.multiline = forma_bool(true), .caret = caret
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	static const char ab[] = "ab";
	static const char cd[] = "cd";
	forma_test_push_text(ab);
	forma_window_render(window);
	forma_test_push_tap(SDLK_RETURN, SDL_KMOD_NONE);
	forma_window_render(window);
	forma_test_push_text(cd);
	forma_window_render(window);

	const char *text = NULL;
	if (!forma_test_text_of(input, &text)) { forma_window_destroy(window); return 4; }
	snprintf(out, out_size, "%s", text);

	int code = strcmp(text, "ab\ncd") == 0 ? 0 : 5;
	forma_window_destroy(window);
	return code;
}

static int test_multiline_semantics(void) {
	char line_text[128];
	char block_text[128];
	int code = run_multiline_script(FORMA_INPUT_CARET_LINE, "FormaGUI caret ml line", line_text, sizeof(line_text));
	if (code) { fprintf(stderr, "line multiline: FAIL %d text='%s'\n", code, line_text); return 1; }
	code = run_multiline_script(FORMA_INPUT_CARET_BLOCK, "FormaGUI caret ml block", block_text, sizeof(block_text));
	if (code) { fprintf(stderr, "block multiline: FAIL %d text='%s'\n", code, block_text); return 2; }
	if (strcmp(line_text, block_text) != 0) { fprintf(stderr, "texts diverge: '%s' vs '%s'\n", line_text, block_text); return 3; }
	return 0;
}

/* ---------- 6. Переключение стиля у живого Input ---------- */

static int test_switch_live(void) {
	FormaWindow *window = forma_test_window("FormaGUI caret switch");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	static const char t1[] = "abc";
	static const char t2[] = "def";
	forma_test_push_text(t1);
	forma_window_render(window);

	if (!forma_input_set(input, forma_input_config(.caret = FORMA_INPUT_CARET_BLOCK))) {
		forma_window_destroy(window);
		return 4;
	}
	forma_test_push_text(t2);
	forma_window_render(window);

	const char *text = NULL;
	if (!forma_test_text_of(input, &text) || strcmp(text, "abcdef") != 0) {
		forma_window_destroy(window);
		return 5;
	}

	/* LINE-кадры после BLOCK не ломают редактирование. */
	if (!forma_input_set(input, forma_input_config(.caret = FORMA_INPUT_CARET_LINE))) {
		forma_window_destroy(window);
		return 6;
	}
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(input, &text) || strcmp(text, "abcde") != 0) {
		forma_window_destroy(window);
		return 7;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_input_caret(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_default_line())) { fprintf(stderr, "test_default_line: FAIL %d\n", code); return code; }
	if ((code = test_block_roundtrip())) { fprintf(stderr, "test_block_roundtrip: FAIL %d\n", code); return code; }
	if ((code = test_create_invalid())) { fprintf(stderr, "test_create_invalid: FAIL %d\n", code); return code; }
	if ((code = test_edit_semantics())) { fprintf(stderr, "test_edit_semantics: FAIL %d\n", code); return code; }
	if ((code = test_multiline_semantics())) { fprintf(stderr, "test_multiline_semantics: FAIL %d\n", code); return code; }
	if ((code = test_switch_live())) { fprintf(stderr, "test_switch_live: FAIL %d\n", code); return code; }
	printf("test_input_caret: OK\n");
	return 0;
}
