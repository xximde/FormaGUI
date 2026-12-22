#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Стабильная identity редактора (0.9.1 §5): keyed editor API в Nuklear-форке.
 *
 * Редакторная идентичность Input'а привязана к FormaObjectId (ключ
 * nk_edit_string_keyed), а не к порядковому номеру вызова: вставка,
 * удаление и перестановка соседей не смещают текстовый ввод в другой
 * Input. Reconcile с focus manager: programmatic set_focus активирует
 * edit в traversal; клик вне активного edit деактивирует его и снимает
 * widget-фокус; клик по Input'у переносит фокус (adoption).
 *
 * Наблюдаемые - публичные: содержимое Input'ов (forma_input_get) и
 * forma_widget_is_focused.
 */

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
}

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down, bool repeat) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = repeat;
	SDL_PushEvent(&event);
}

/* Клавиша DOWN+UP в одном кадре (нажатие для edit'а). */
static void forma_test_push_tap(SDL_Keycode code, SDL_Keymod mod) {
	forma_test_push_key(code, mod, true, false);
	forma_test_push_key(code, mod, false, false);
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

/* Колонка Input'ов высотой 40: input[i] y i*40..(i+1)*40. */
static FormaWidget *forma_test_inputs(FormaWindow *window, FormaWidget **inputs, int count) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	for (int i = 0; i < count; i++) {
		inputs[i] = forma_input_create(window, forma_input_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
		));
		if (!inputs[i] || !forma_widget_add(root, inputs[i])) return NULL;
	}
	return root;
}

static bool forma_test_text_of(FormaWidget *input, const char **out) {
	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg) || !cfg.text.value) return false;
	*out = cfg.text.value;
	return true;
}

/* Клик по Input'у: кадр DOWN, кадр UP. */
static FormaWindow *forma_test_current_window;

static void forma_test_click(float x, float y) {
	forma_test_push_motion(x, y);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, x, y);
	forma_window_render(forma_test_current_window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, x, y);
	forma_window_render(forma_test_current_window);
}

/* ---------- 1. текст идёт в кликнутый Input ---------- */

static int test_typing_goes_to_clicked(void) {
	FormaWindow *window = forma_test_window("FormaGUI id click");
	if (!window) return 1;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	forma_test_click(400, 20);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 3; }

	static const char text[] = "ab";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *a = NULL, *b = NULL;
	if (!forma_test_text_of(inputs[0], &a) || strcmp(a, "ab") != 0 ||
		!forma_test_text_of(inputs[1], &b) || b[0] != '\0') { forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. удаление соседа ПЕРЕД focus-Input'ом не смещает ввод ---------- */

static int test_delete_before_sibling(void) {
	FormaWindow *window = forma_test_window("FormaGUI id del");
	if (!window) return 10;
	forma_test_current_window = window;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 11; }

	/* [button C, input A, input B]: A y 40..80, B y 80..120. */
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *a = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *b = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!c || !a || !b || !forma_widget_add(root, c) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b)) { forma_window_destroy(window); return 12; }

	forma_window_render(window);
	forma_test_click(400, 60);
	if (!forma_widget_is_focused(a)) { forma_window_destroy(window); return 13; }

	/* Удаление C: порядковый слот A сместился бы с 1 на 0. Ключed identity
	 * сохраняет привязку edit'а к A. */
	if (!forma_widget_delete(c)) { forma_window_destroy(window); return 14; }
	forma_window_render(window);
	if (!forma_widget_is_focused(a)) { forma_window_destroy(window); return 15; }

	static const char text[] = "z";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *ta = NULL, *tb = NULL;
	if (!forma_test_text_of(a, &ta) || strcmp(ta, "z") != 0 ||
		!forma_test_text_of(b, &tb) || tb[0] != '\0') { forma_window_destroy(window); return 16; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. вставка соседа и перестановка не смещают ввод ---------- */

static int test_insert_before_sibling(void) {
	FormaWindow *window = forma_test_window("FormaGUI id ins");
	if (!window) return 20;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 21; }
	FormaWidget *root = forma_window_get_root(window);
	if (!root) { forma_window_destroy(window); return 22; }

	forma_window_render(window);
	forma_test_click(400, 20);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 23; }

	/* A detached, новый виджет добавлен, A прикреплена последним: слот A
	 * смещается с 0 на 2, edit остаётся у A. */
	if (!forma_widget_detach(inputs[0])) { forma_window_destroy(window); return 24; }
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!c || !forma_widget_add(root, c) || !forma_widget_attach(inputs[0])) {
		forma_window_destroy(window);
		return 25;
	}
	forma_window_render(window);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 26; }

	static const char text[] = "w";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *ta = NULL, *tb = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "w") != 0 ||
		!forma_test_text_of(inputs[1], &tb) || tb[0] != '\0') { forma_window_destroy(window); return 27; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. programmatic set_focus активирует edit без клика ---------- */

static int test_programmatic_focus_types(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prog");
	if (!window) return 30;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[1])) { forma_window_destroy(window); return 32; }
	forma_window_render(window);
	if (!forma_widget_is_focused(inputs[1])) { forma_window_destroy(window); return 33; }

	static const char text[] = "p";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *a = NULL, *b = NULL;
	if (!forma_test_text_of(inputs[0], &a) || a[0] != '\0' ||
		!forma_test_text_of(inputs[1], &b) || strcmp(b, "p") != 0) { forma_window_destroy(window); return 34; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. переключение между Input'ами: edit следует за кликом ---------- */

static int test_reactivate_after_deactivate(void) {
	FormaWindow *window = forma_test_window("FormaGUI id switch");
	if (!window) return 40;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 41; }
	/* input0 y 0..40, input1 y 40..80. */

	forma_window_render(window);
	forma_test_click(400, 20);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 42; }

	static const char one[] = "1";
	forma_test_push_text(one);
	forma_window_render(window);

	/* Клик по input1: edit input0 деактивируется (фокус снят), edit input1
	 * активируется, adoption переносит фокус. */
	forma_test_click(400, 60);
	if (!forma_widget_is_focused(inputs[1])) { forma_window_destroy(window); return 43; }

	static const char two[] = "2";
	forma_test_push_text(two);
	forma_window_render(window);
	const char *a = NULL, *b = NULL;
	if (!forma_test_text_of(inputs[0], &a) || strcmp(a, "1") != 0 ||
		!forma_test_text_of(inputs[1], &b) || strcmp(b, "2") != 0) { forma_window_destroy(window); return 44; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. prevent_default: нативное потребление Input'а (0.9.1 §1) ---------- */

typedef struct {
	bool prevent_all_text;      /* предотвращать все TEXT_INPUT */
	char prevent_text_starting; /* или только тексты с этим первым байтом (0 = все) */
	bool prevent_key;           /* предотвращать KEY_DOWN keycode/mods */
	uint32_t key_code;
	uint32_t key_mods;
	int text_events;            /* счётчик доставленных TEXT_INPUT */
} PreventCtx;

static void forma_test_prevent_text_cb(FormaEvent *event, void *userdata) {
	PreventCtx *ctx = userdata;
	if (event->type != FORMA_EVENT_TEXT_INPUT) return;
	ctx->text_events++;
	if (!ctx->prevent_all_text && !ctx->prevent_text_starting) return;
	if (ctx->prevent_text_starting &&
		event->as.text_input.text[0] != ctx->prevent_text_starting) return;
	event->default_prevented = true;
}

static void forma_test_prevent_key_cb(FormaEvent *event, void *userdata) {
	PreventCtx *ctx = userdata;
	if (!ctx->prevent_key) return;
	if (event->type != FORMA_EVENT_KEY_DOWN || !event->as.key.down) return;
	if (event->as.key.keycode != ctx->key_code) return;
	if (ctx->key_mods && (uint32_t)event->as.key.mods != ctx->key_mods) return;
	event->default_prevented = true;
}

static int forma_test_prevent_subscribe(FormaWindow *window, PreventCtx *ctx) {
	if (!forma_window_on(window, FORMA_EVENT_TEXT_INPUT, forma_test_prevent_text_cb, ctx)) return 0;
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_prevent_key_cb, ctx)) return 0;
	return 1;
}

/* 6a. Отменённый TEXT_INPUT не вставляется; остальные вставляются. */
static int test_text_prevent_single(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev1");
	if (!window) return 60;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 61; }
	PreventCtx ctx = {0};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 62; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 63; }
	forma_window_render(window);

	ctx.prevent_all_text = true;
	static const char ab[] = "ab";
	forma_test_push_text(ab);
	forma_window_render(window);
	const char *a = NULL;
	if (!forma_test_text_of(inputs[0], &a) || a[0] != '\0') { forma_window_destroy(window); return 64; }
	if (ctx.text_events != 1) { forma_window_destroy(window); return 65; }

	/* Снятие отмены: вставка работает. */
	ctx.prevent_all_text = false;
	static const char c[] = "c";
	forma_test_push_text(c);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &a) || strcmp(a, "c") != 0) { forma_window_destroy(window); return 66; }

	forma_window_destroy(window);
	return 0;
}

/* 6b. Смешанный кадр: prevent per-event, порядок разрешённых сохраняется. */
static int test_text_prevent_mixed(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev2");
	if (!window) return 68;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 69; }
	PreventCtx ctx = {.prevent_text_starting = 'a'};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 70; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 71; }
	forma_window_render(window);

	/* "a" отменяется, "b" вставляется: per-event гранулярность в одном кадре. */
	static const char a[] = "a", b[] = "b";
	forma_test_push_text(a);
	forma_test_push_text(b);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "b") != 0) { forma_window_destroy(window); return 72; }

	/* Порядок сохраняется: разрешённые идут в порядке событий, отменённые
	 * пропускаются ("c" разрешён, "a" отменён -> "bc"). */
	ctx.prevent_all_text = true;
	static const char c[] = "c";
	forma_test_push_text(c);
	forma_test_push_text(a);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "bc") != 0) { forma_window_destroy(window); return 73; }

	forma_window_destroy(window);
	return 0;
}

/* 6c. Unicode: отменённая многобайтовая запись не вставляется целиком. */
static int test_text_prevent_utf8(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev3");
	if (!window) return 75;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 76; }
	PreventCtx ctx = {.prevent_text_starting = (char)0xD0}; /* первый байт кириллицы */
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 77; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 78; }
	forma_window_render(window);

	/* "пр" (кириллица) отменяется, "ive" (ASCII) вставляется. */
	static const char pr[] = "пр", ive[] = "ive";
	forma_test_push_text(pr);
	forma_test_push_text(ive);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ive") != 0) { forma_window_destroy(window); return 79; }

	/* Разрешённая кириллица вставляется целиком. */
	ctx.prevent_all_text = false;
	ctx.prevent_text_starting = 0;
	static const char mir[] = "мир";
	forma_test_push_text(mir);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "iveмир") != 0) { forma_window_destroy(window); return 80; }

	forma_window_destroy(window);
	return 0;
}

/* 6d. Отменённый Backspace не удаляет. */
static int test_key_backspace_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev4");
	if (!window) return 82;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 83; }
	PreventCtx ctx = {.key_code = SDLK_BACKSPACE};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 84; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 85; }
	static const char ab[] = "ab";
	forma_test_push_text(ab);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 86; }

	ctx.prevent_key = true;
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 87; }

	ctx.prevent_key = false;
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "a") != 0) { forma_window_destroy(window); return 88; }

	forma_window_destroy(window);
	return 0;
}

/* 6e. Отменённый Left не двигает caret (наблюдаемо по точке вставки). */
static int test_key_caret_left_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev5");
	if (!window) return 90;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 91; }
	PreventCtx ctx = {.key_code = SDLK_LEFT};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 92; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 93; }
	static const char ab[] = "ab", c[] = "c", d[] = "d";
	forma_test_push_text(ab);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 94; }

	/* Отменённый Left: caret остался в конце, "c" дописывается в конец. */
	ctx.prevent_key = true;
	forma_test_push_tap(SDLK_LEFT, SDL_KMOD_NONE);
	forma_test_push_text(c);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "abc") != 0) { forma_window_destroy(window); return 95; }

	/* Разрешённый Left: caret сдвинулся, "d" вставляется перед "c". */
	ctx.prevent_key = false;
	forma_test_push_tap(SDLK_LEFT, SDL_KMOD_NONE);
	forma_test_push_text(d);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "abdc") != 0) { forma_window_destroy(window); return 96; }

	forma_window_destroy(window);
	return 0;
}

/* 6f. Отменённый Ctrl+A: выделения нет, Backspace удаляет один символ. */
static int test_key_select_all_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev6");
	if (!window) return 98;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 99; }
	PreventCtx ctx = {.key_code = SDLK_A, .key_mods = (uint32_t)SDL_KMOD_LCTRL};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 100; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 101; }
	static const char abc[] = "abc";
	forma_test_push_text(abc);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "abc") != 0) { forma_window_destroy(window); return 102; }

	/* Отменённый Ctrl+A: выделения нет; Backspace удаляет один символ. */
	ctx.prevent_key = true;
	forma_test_push_tap(SDLK_A, SDL_KMOD_LCTRL);
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 103; }

	/* Разрешённый Ctrl+A: выделяется всё; Backspace очищает. Кадры раздельные:
	 * в одном кадре nk_do_edit обходит ключи по порядку enum - BACKSPACE (6)
	 * срабатывает раньше TEXT_SELECT_ALL (23). */
	ctx.prevent_key = false;
	forma_test_push_tap(SDLK_A, SDL_KMOD_LCTRL);
	forma_window_render(window);
	forma_test_push_tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || ta[0] != '\0') { forma_window_destroy(window); return 104; }

	forma_window_destroy(window);
	return 0;
}

/* 6g. Отменённый repeat Left caret не двигает. */
static int test_key_repeat_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev7");
	if (!window) return 106;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 107; }
	PreventCtx ctx = {.key_code = SDLK_LEFT};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 108; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 109; }
	static const char a[] = "a", b[] = "b", c[] = "c";
	forma_test_push_text(a);
	forma_window_render(window);
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "a") != 0) { forma_window_destroy(window); return 110; }

	ctx.prevent_key = true;
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, true, true);
	forma_test_push_text(b);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 111; }

	/* Разрешённый repeat: caret сдвинулся, "c" вставляется перед "b". */
	ctx.prevent_key = false;
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, true, true);
	forma_test_push_text(c);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "acb") != 0) { forma_window_destroy(window); return 112; }

	forma_window_destroy(window);
	return 0;
}

/* 6h. Enter исключён из маски: on_submit срабатывает и при prevent. */

static int forma_test_submit_count;

static void forma_test_submit_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	forma_test_submit_count++;
}

static int test_key_enter_submit_excluded(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev8");
	if (!window) return 114;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 115; }
	PreventCtx ctx = {.key_code = SDLK_RETURN};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 116; }
	forma_test_submit_count = 0;
	if (!forma_input_set_on_submit(inputs[0], forma_test_submit_cb, NULL)) {
		forma_window_destroy(window);
		return 117;
	}

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 118; }
	static const char ab[] = "ab";
	forma_test_push_text(ab);
	forma_window_render(window);

	ctx.prevent_key = true;
	forma_test_push_tap(SDLK_RETURN, SDL_KMOD_NONE);
	forma_window_render(window);
	const char *ta = NULL;
	if (forma_test_submit_count != 1) { forma_window_destroy(window); return 119; }
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "ab") != 0) { forma_window_destroy(window); return 120; }

	forma_window_destroy(window);
	return 0;
}

/* 6j (R04). Коммит длиннее staging-буфера усекается строго по границе
 * UTF-8: 150 двухбайтных "А" (300 байт) -> staged 127 полных символов
 * (254 байта), без разорванного хвостового codepoint; усечение учитано в
 * forma_platform_input_text_overflow. Потребление ограничено кадровым
 * бюджетом очереди Nuklear (NK_INPUT_MAX байт на кадр) - в Input попадает
 * целое число полных символов, без torn-хвоста. */
static int test_text_stage_utf8_boundary(void) {
	FormaWindow *window = forma_test_window("FormaGUI id stage utf8");
	if (!window) return 122;
	forma_test_current_window = window;
	FormaWidget *inputs[1] = {0};
	if (!forma_test_inputs(window, inputs, 1)) { forma_window_destroy(window); return 123; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 124; }

	static char commit[301];
	for (int i = 0; i < 150; i++) { commit[2 * i] = (char)0xD0; commit[2 * i + 1] = (char)0x90; }
	commit[300] = '\0';
	forma_test_push_text(commit);
	forma_window_render(window);

	if (forma_platform_input_text_stage_count(window->platform) != 1 ||
		forma_platform_input_text_overflow(window->platform) != 1) {
		forma_window_destroy(window); return 125;
	}
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || !ta) {
		forma_window_destroy(window); return 126;
	}
	/* A08-контракт: 300-байтовый коммит обрезается staged-буфером на границе
	 * UTF-8 (255 -> 127 полных пар = 254 байта), и весь срез доставляется
	 * редактору тем же кадром через text+spill. Инвариант прежней проверки
	 * сохраняется: ни одной оборванной последовательности. */
	size_t len = strlen(ta);
	if (len != 254) {
		forma_window_destroy(window); return 126;
	}
	for (size_t i = 0; i < len; i += 2)
		if ((unsigned char)ta[i] != 0xD0 || (unsigned char)ta[i + 1] != 0x90) {
			forma_window_destroy(window); return 127;
		}

	/* Следующий кадр без текста: счётчик переполнения кадра сброшен. */
	forma_window_render(window);
	if (forma_platform_input_text_overflow(window->platform) != 0) {
		forma_window_destroy(window); return 128;
	}

	forma_window_destroy(window);
	return 0;
}

/* 6k (R04). События сверх FORMA_TEXT_STAGE_MAX вытесняются явно: 70
 * коммитов за кадр -> 64 staged, 6 в overflow, порядок сохранён. A08-контракт:
 * руны сверх text[NK_INPUT_MAX] доставляются редактору тем же кадром через
 * spill, поэтому Input (default max_length=1024) получает все 64 staged
 * руны, а не прежние NK_INPUT_MAX-1. */
static int test_text_stage_overflow_counted(void) {
	FormaWindow *window = forma_test_window("FormaGUI id stage full");
	if (!window) return 129;
	forma_test_current_window = window;
	FormaWidget *inputs[1] = {0};
	if (!forma_test_inputs(window, inputs, 1)) { forma_window_destroy(window); return 130; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 131; }

	static char one[2] = {'x', '\0'};
	for (int i = 0; i < 70; i++) forma_test_push_text(one);
	forma_window_render(window);

	if (forma_platform_input_text_stage_count(window->platform) != FORMA_TEXT_STAGE_MAX ||
		forma_platform_input_text_overflow(window->platform) != 6) {
		forma_window_destroy(window); return 132;
	}
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || !ta || strlen(ta) != FORMA_TEXT_STAGE_MAX) {
		forma_window_destroy(window); return 133;
	}
	for (size_t i = 0; i < FORMA_TEXT_STAGE_MAX; i++)
		if (ta[i] != 'x') { forma_window_destroy(window); return 134; }

	forma_window_destroy(window);
	return 0;
}

/* 6l (R04). Пакет разнобайтовых коммитов за кадр: порядок и полнота
 * сохранены (1+2+3+4 байта). */
static int test_text_stage_multibyte_batch(void) {
	FormaWindow *window = forma_test_window("FormaGUI id stage batch");
	if (!window) return 135;
	forma_test_current_window = window;
	FormaWidget *inputs[1] = {0};
	if (!forma_test_inputs(window, inputs, 1)) { forma_window_destroy(window); return 136; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 137; }

	static const char a[] = "a", b[] = "\xD0\xB1", c[] = "\xE5\xAD\x97", d[] = "\xF0\x9F\x98\x80";
	forma_test_push_text(a);
	forma_test_push_text(b);
	forma_test_push_text(c);
	forma_test_push_text(d);
	forma_window_render(window);

	if (forma_platform_input_text_stage_count(window->platform) != 4 ||
		forma_platform_input_text_overflow(window->platform) != 0) {
		forma_window_destroy(window); return 138;
	}
	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || strlen(ta) != 10 ||
		memcmp(ta, "a\xD0\xB1\xE5\xAD\x97\xF0\x9F\x98\x80", 10) != 0) {
		forma_window_destroy(window); return 139;
	}

	forma_window_destroy(window);
	return 0;
}

/* 6m. OOM-кадр: доставки нет, нативное потребление штатное. */
static void *forma_test_oom_alloc(void *old_ptr, size_t size) {
	if (size > 64 * sizeof(FormaRawEvent)) return NULL;
	return realloc(old_ptr, size);
}

static int test_text_oom_frame(void) {
	FormaWindow *window = forma_test_window("FormaGUI id prev9");
	if (!window) return 121;
	forma_test_current_window = window;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 122; }
	PreventCtx ctx = {0};
	if (!forma_test_prevent_subscribe(window, &ctx)) { forma_window_destroy(window); return 123; }

	forma_window_render(window);
	if (!forma_widget_set_focus(inputs[0])) { forma_window_destroy(window); return 124; }
	forma_window_render(window);

	/* 65+ событий: raw-батч неполный (OOM), доставки нет; staged-текст того
	 * же кадра НЕ feeding-ся (WIN-25: пакет отклонён целиком) и теряется с
	 * journal-записью EVENT_TEXT_DROPPED. */
	forma_platform_raw_event_alloc_hook = forma_test_oom_alloc;
	static const char xy[] = "xy";
	for (int i = 0; i < 70; i++)
		forma_test_push_key(SDLK_A, SDL_KMOD_NONE, i % 2 == 0, false);
	forma_test_push_text(xy);
	forma_window_render(window);
	forma_platform_raw_event_alloc_hook = NULL;

	const char *ta = NULL;
	if (!forma_test_text_of(inputs[0], &ta) || ta[0] != '\0') { forma_window_destroy(window); return 125; }
	if (ctx.text_events != 0) { forma_window_destroy(window); return 126; }

	/* Восстановление: следующий кадр доставляет текст штатно (потерянный
	 * "xy" не воскресает — staging живёт один кадр). */
	static const char z[] = "z";
	forma_test_push_text(z);
	forma_window_render(window);
	if (!forma_test_text_of(inputs[0], &ta) || strcmp(ta, "z") != 0) { forma_window_destroy(window); return 127; }
	if (ctx.text_events != 1) { forma_window_destroy(window); return 128; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_input_identity(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_typing_goes_to_clicked())) { fprintf(stderr, "test_typing_goes_to_clicked: FAIL %d\n", code); return code; }
	if ((code = test_delete_before_sibling())) { fprintf(stderr, "test_delete_before_sibling: FAIL %d\n", code); return code; }
	if ((code = test_insert_before_sibling())) { fprintf(stderr, "test_insert_before_sibling: FAIL %d\n", code); return code; }
	if ((code = test_programmatic_focus_types())) { fprintf(stderr, "test_programmatic_focus_types: FAIL %d\n", code); return code; }
	if ((code = test_reactivate_after_deactivate())) { fprintf(stderr, "test_reactivate_after_deactivate: FAIL %d\n", code); return code; }
	if ((code = test_text_prevent_single())) { fprintf(stderr, "test_text_prevent_single: FAIL %d\n", code); return code; }
	if ((code = test_text_prevent_mixed())) { fprintf(stderr, "test_text_prevent_mixed: FAIL %d\n", code); return code; }
	if ((code = test_text_prevent_utf8())) { fprintf(stderr, "test_text_prevent_utf8: FAIL %d\n", code); return code; }
	if ((code = test_key_backspace_prevent())) { fprintf(stderr, "test_key_backspace_prevent: FAIL %d\n", code); return code; }
	if ((code = test_key_caret_left_prevent())) { fprintf(stderr, "test_key_caret_left_prevent: FAIL %d\n", code); return code; }
	if ((code = test_key_select_all_prevent())) { fprintf(stderr, "test_key_select_all_prevent: FAIL %d\n", code); return code; }
	if ((code = test_key_repeat_prevent())) { fprintf(stderr, "test_key_repeat_prevent: FAIL %d\n", code); return code; }
	if ((code = test_key_enter_submit_excluded())) { fprintf(stderr, "test_key_enter_submit_excluded: FAIL %d\n", code); return code; }
	if ((code = test_text_stage_utf8_boundary())) { fprintf(stderr, "test_text_stage_utf8_boundary: FAIL %d\n", code); return code; }
	if ((code = test_text_stage_overflow_counted())) { fprintf(stderr, "test_text_stage_overflow_counted: FAIL %d\n", code); return code; }
	if ((code = test_text_stage_multibyte_batch())) { fprintf(stderr, "test_text_stage_multibyte_batch: FAIL %d\n", code); return code; }
	if ((code = test_text_oom_frame())) { fprintf(stderr, "test_text_oom_frame: FAIL %d\n", code); return code; }
	printf("test_input_identity: OK\n");
	return 0;
}


