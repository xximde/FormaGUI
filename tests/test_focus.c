#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/focus/forma_focus_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Focus manager (0.9.1 §4): единственный keyboard-фокус на окно.
 *
 * Программный set/clear/query (валидация кандидата: жив, видим, focusable,
 * enabled); Tab/Shift+Tab по pre-order порядку traversal кадра (disabled,
 * hidden/detached, pending-delete пропускаются; порядок - из прошлого
 * кадра); фокус теряется при delete/detach/переключении экрана; Enter/Space
 * активируют focused виджет (button -> on_click, checkbox/switch -> flip +
 * on_change), repeat игнорируется; click-to-focus Input'а - adoption по
 * смене edit-активности (клик по кнопке фокус не получает); указателей на
 * виджеты фокус-менеджер не хранит - только identity с валидацией по дереву.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render.
 */

static int g_click_count[8];
static int g_change_count;
static bool g_last_checked;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	int *counter = userdata;
	(*counter)++;
}

static void forma_test_change_cb(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget; (void)userdata;
	g_change_count++;
	g_last_checked = checked;
}

/* Подписчик KEY_DOWN, устанавливающий программный фокус (callback-контекст). */
typedef struct {
	FormaWidget *target;
	bool done;
} FocusCtx;

static void forma_test_focus_cb(FormaEvent *event, void *userdata) {
	(void)event;
	FocusCtx *ctx = userdata;
	if (!ctx->done) {
		ctx->done = forma_widget_set_focus(ctx->target);
	}
}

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

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

/* Tab: DOWN + UP в одном кадре; навигация - на down-edge. */
static void forma_test_push_tab(bool shift) {
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, false, false);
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

static FormaWidget *forma_test_rows(FormaWindow *window, FormaWidget **rows, int count) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	for (int i = 0; i < count; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!rows[i] || !forma_widget_add(root, rows[i])) return NULL;
	}
	return root;
}

/* Колонка Input'ов высотой 40: input0 y 0..40, input1 y 40..80. */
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

static bool forma_test_input_text(FormaWidget *input, const char **out) {
	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg) || !cfg.text.value) return false;
	*out = cfg.text.value;
	return true;
}

/* ---------- 1. set/clear/query: валидация кандидата ---------- */

static int test_set_clear_query(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc basic");
	if (!window) return 1;
	FormaWidget *rows[3] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 3);
	if (!root) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 3; }

	if (!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 4; }
	if (!forma_widget_is_focused(rows[0]) || forma_window_get_focused(window) != rows[0]) {
		forma_window_destroy(window);
		return 5;
	}

	/* Единственный фокус: перевод на другой снимает с прежнего. */
	if (!forma_widget_set_focus(rows[1]) || !forma_widget_is_focused(rows[1]) ||
		forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 6; }

	/* clear: true только когда был фокусом. */
	if (!forma_widget_clear_focus(rows[1]) || forma_widget_clear_focus(rows[1]) ||
		forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 7; }

	/* Отказы: не-focusable корень, disabled кнопка, detached виджет. */
	if (forma_widget_set_focus(root)) { forma_window_destroy(window); return 8; }
	if (!forma_button_set(rows[2], forma_button_config(.disabled = forma_bool(true))) ||
		forma_widget_set_focus(rows[2])) { forma_window_destroy(window); return 9; }
	if (!forma_widget_detach(rows[2]) || forma_widget_set_focus(rows[2])) {
		forma_window_destroy(window);
		return 10;
	}
	if (forma_widget_is_focused(rows[2]) || forma_widget_clear_focus(rows[2])) {
		forma_window_destroy(window);
		return 11;
	}
	forma_widget_attach(rows[2]);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Tab-навигация: порядок, wrap, Shift+Tab ---------- */

static int test_tab_traversal(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc tab");
	if (!window) return 20;
	FormaWidget *rows[3] = {0};
	if (!forma_test_rows(window, rows, 3)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);

	/* Нет фокуса: первый Tab ставит первый кандидат. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 22; }

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[1])) { forma_window_destroy(window); return 23; }

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[2])) { forma_window_destroy(window); return 24; }

	/* Wrap вперёд: с последнего на первый. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 25; }

	/* Shift+Tab назад: wrap с первого на последний. */
	forma_test_push_tab(true);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[2])) { forma_window_destroy(window); return 26; }
	forma_test_push_tab(true);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[1])) { forma_window_destroy(window); return 27; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2b. Tab отменяем: prevent_default на KEY_DOWN ---------- */

static void forma_test_tab_prevent_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->type == FORMA_EVENT_KEY_DOWN &&
		event->as.key.keycode == (uint32_t)SDLK_TAB)
		event->default_prevented = true;
}

static int test_tab_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc tabprev");
	if (!window) return 40;
	FormaWidget *rows[3] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 3);
	if (!root) { forma_window_destroy(window); return 41; }
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!input || !forma_widget_add(root, input)) { forma_window_destroy(window); return 42; }

	forma_window_render(window);
	FormaSubscription prevent =
		forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_tab_prevent_cb, NULL);
	if (!prevent) { forma_window_destroy(window); return 43; }

	/* Отменённый Tab и Shift+Tab: фокус не двигается. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 44; }
	forma_test_push_tab(true);
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 45; }

	/* Активный Input при отменённом Tab сохраняет фокус (и caret). */
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 46; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(input)) { forma_window_destroy(window); return 47; }

	/* Repeat Tab: advance и на down-edge только; с отменой тем более нет. */
	forma_test_push_key(SDLK_TAB, SDL_KMOD_NONE, true, true);
	forma_window_render(window);
	if (!forma_widget_is_focused(input)) { forma_window_destroy(window); return 48; }

	/* Снятие отмены: обход восстанавливается, Input теряет фокус (wrap на первый). */
	if (!forma_window_off(window, prevent)) { forma_window_destroy(window); return 49; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (forma_widget_is_focused(input) ||
		forma_window_get_focused(window) != rows[0]) { forma_window_destroy(window); return 50; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Tab пропускает disabled ---------- */

static int test_tab_skips_disabled(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc dis");
	if (!window) return 30;
	FormaWidget *rows[3] = {0};
	if (!forma_test_rows(window, rows, 3)) { forma_window_destroy(window); return 31; }

	if (!forma_button_set(rows[1], forma_button_config(.disabled = forma_bool(true)))) {
		forma_window_destroy(window);
		return 32;
	}
	forma_window_render(window);

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 33; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[2])) { forma_window_destroy(window); return 34; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 35; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Tab пропускает detached; возврат возвращает в порядок ---------- */

static int test_tab_skips_detached(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc det");
	if (!window) return 40;
	FormaWidget *rows[3] = {0};
	if (!forma_test_rows(window, rows, 3)) { forma_window_destroy(window); return 41; }

	forma_window_render(window);
	if (!forma_widget_detach(rows[1])) { forma_window_destroy(window); return 42; }
	forma_window_render(window);

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 43; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[2])) { forma_window_destroy(window); return 44; }

	/* Возврат: порядок следующего кадра включает снова. Tab с rows[2]
	 * wrap'ится на rows[0], следующий шаг доходит до rows[1]. */
	if (!forma_widget_attach(rows[1])) { forma_window_destroy(window); return 45; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 46; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[1])) { forma_window_destroy(window); return 47; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. delete: фокус снимается, обращений к мёртвому указателю нет ---------- */

static int test_focus_cleared_on_delete(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc del");
	if (!window) return 50;
	FormaWidget *rows[3] = {0};
	if (!forma_test_rows(window, rows, 3)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	if (!forma_widget_set_focus(rows[1])) { forma_window_destroy(window); return 52; }

	/* Deferred delete: валидация кандидата в dispatch следующего кадра
	 * видит pending-delete и снимает фокус. Указатель rows[1] после render
	 * невалиден - не трогаем. */
	if (!forma_widget_delete(rows[1])) { forma_window_destroy(window); return 53; }
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL || forma_widget_is_focused(rows[0]) ||
		forma_widget_is_focused(rows[2])) { forma_window_destroy(window); return 54; }

	/* Навигация продолжается без удалённого: Tab с нуля -> rows[0]. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 55; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. detach и переключение экрана снимают фокус ---------- */

static int test_focus_cleared_on_detach_and_screen(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc hide");
	if (!window) return 60;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *screen_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *rows[2] = {0};
	FormaWidget *other = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!root || !screen_a || !screen_b || !other ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, screen_a) || !forma_widget_add(root, screen_b)) {
		forma_window_destroy(window);
		return 61;
	}
	for (int i = 0; i < 2; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!rows[i] || !forma_widget_add(screen_a, rows[i])) { forma_window_destroy(window); return 62; }
	}
	FormaScreenManager *screens = forma_screen_manager_create(window);
	if (!screens || !forma_screen_manager_register(screens, "a", screen_a) ||
		!forma_screen_manager_register(screens, "b", screen_b) ||
		!forma_widget_add(screen_b, other)) { forma_window_destroy(window); return 63; }

	/* Экран a активен: фокус на rows[1] живёт. */
	if (!forma_screen_manager_switch(screens, "a")) { forma_window_destroy(window); return 64; }
	forma_window_render(window);
	if (!forma_widget_set_focus(rows[1]) || !forma_widget_is_focused(rows[1])) {
		forma_window_destroy(window);
		return 65;
	}

	/* Переключение на b: screen_a скрыт, фокус валидацией снят. */
	if (!forma_screen_manager_switch(screens, "b")) { forma_window_destroy(window); return 66; }
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL || forma_widget_is_focused(rows[1])) {
		forma_window_destroy(window);
		return 67;
	}

	/* Обратное включение: фокус не восстанавливается сам, set работает. */
	if (!forma_screen_manager_switch(screens, "a")) { forma_window_destroy(window); return 68; }
	forma_window_render(window);
	if (forma_widget_is_focused(rows[0]) || forma_widget_is_focused(rows[1])) {
		forma_window_destroy(window);
		return 69;
	}
	if (!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 70; }

	/* Detach focused виджета: фокус снят, указатель жив (widget не удалён). */
	if (!forma_widget_detach(rows[0])) { forma_window_destroy(window); return 71; }
	forma_window_render(window);
	if (forma_widget_is_focused(rows[0]) || forma_window_get_focused(window) != NULL) {
		forma_window_destroy(window);
		return 72;
	}
	forma_widget_attach(rows[0]);

	forma_screen_manager_destroy(screens);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. Enter/Space активируют кнопку; repeat и отсутствие фокуса - нет ---------- */

static int test_keyboard_activation_button(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc act");
	if (!window) return 80;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 81; }

	forma_window_render(window);
	g_click_count[0] = 0;
	g_click_count[1] = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_cb, &g_click_count[0]) ||
		!forma_button_set_on_click(rows[1], forma_test_click_cb, &g_click_count[1])) {
		forma_window_destroy(window);
		return 82;
	}

	/* Без фокуса: Enter ничего не активирует. */
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 0 || g_click_count[1] != 0) { forma_window_destroy(window); return 83; }

	if (!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 84; }

	/* Enter: активация focused кнопки. */
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 1) { forma_window_destroy(window); return 85; }

	/* Автоповтор: активация не дублируется. */
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, true);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 1) { forma_window_destroy(window); return 86; }

	/* Space активирует ту же кнопку. */
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 2) { forma_window_destroy(window); return 87; }

	/* KP_ENTER - тоже Enter-класс. */
	forma_test_push_key(SDLK_KP_ENTER, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_KP_ENTER, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 3) { forma_window_destroy(window); return 88; }

	/* Активация целит именно focused: перевод фокуса на rows[1]. */
	if (!forma_widget_set_focus(rows[1])) { forma_window_destroy(window); return 89; }
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count[0] != 3 || g_click_count[1] != 1) { forma_window_destroy(window); return 90; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. Enter/Space активируют checkbox и switch ---------- */

static int test_keyboard_activation_checkbox_switch(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc toggles");
	if (!window) return 100;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 101; }

	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *sw = forma_switch_create(window, forma_switch_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!checkbox || !sw || !root || !forma_widget_add(root, checkbox) ||
		!forma_widget_add(root, sw)) { forma_window_destroy(window); return 102; }

	forma_window_render(window);
	g_change_count = 0;
	if (!forma_checkbox_set_on_change(checkbox, forma_test_change_cb, NULL) ||
		!forma_switch_set_on_change(sw, forma_test_change_cb, NULL)) {
		forma_window_destroy(window);
		return 103;
	}

	/* Checkbox: Enter -> flip, Space -> flip обратно. */
	if (!forma_widget_set_focus(checkbox)) { forma_window_destroy(window); return 104; }
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_change_count != 1 || !g_last_checked) { forma_window_destroy(window); return 105; }
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_change_count != 2 || g_last_checked) { forma_window_destroy(window); return 106; }

	/* Switch: Space -> flip. */
	if (!forma_widget_set_focus(sw)) { forma_window_destroy(window); return 107; }
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_SPACE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_change_count != 3 || !g_last_checked) { forma_window_destroy(window); return 108; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. click-to-focus: клик по Input'у переносит фокус ---------- */

static int test_click_to_focus_input(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc click");
	if (!window) return 110;
	FormaWidget *inputs[1] = {0};
	if (!forma_test_inputs(window, inputs, 1)) { forma_window_destroy(window); return 111; }

	forma_window_render(window);

	/* Клик по input0: DOWN активирует edit, UP-кадр переносит фокус. */
	forma_test_push_motion(400, 20);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 20);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 20);
	forma_window_render(window);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 112; }

	/* Текст идёт в focused input. */
	static const char text[] = "ab";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *value = NULL;
	if (!forma_test_input_text(inputs[0], &value) || strcmp(value, "ab") != 0) {
		forma_window_destroy(window);
		return 113;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. клик по кнопке снимает фокус Input'а, но не получает его ---------- */

static int test_button_click_clears_input_focus(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc steal");
	if (!window) return 120;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 121; }
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!input || !button || !forma_widget_add(root, input) ||
		!forma_widget_add(root, button)) { forma_window_destroy(window); return 122; }
	/* input y 0..40, button y 40..100. */

	forma_window_render(window);
	int clicks = 0;
	if (!forma_button_set_on_click(button, forma_test_click_cb, &clicks)) {
		forma_window_destroy(window);
		return 123;
	}

	/* Клик по input: фокус у него. */
	forma_test_push_motion(400, 20);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 20);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 20);
	forma_window_render(window);
	if (!forma_widget_is_focused(input)) { forma_window_destroy(window); return 124; }

	/* Клик по кнопке: on_click срабатывает, фокус снят и кнопке не отдан. */
	forma_test_push_motion(400, 70);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 70);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 70);
	forma_window_render(window);
	if (clicks != 1 || forma_widget_is_focused(input) || forma_widget_is_focused(button)) {
		forma_window_destroy(window);
		return 125;
	}

	/* Программный фокус кнопки: текст не попадает в input (edit released). */
	if (!forma_widget_set_focus(button)) { forma_window_destroy(window); return 126; }
	forma_window_render(window);
	static const char text[] = "x";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *value = NULL;
	if (!forma_test_input_text(input, &value) || value[0] != '\0') { forma_window_destroy(window); return 127; }

	/* Повторный клик по input: adoption возвращает фокус, текст идёт. */
	forma_test_push_motion(400, 20);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 20);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 20);
	forma_window_render(window);
	if (!forma_widget_is_focused(input)) { forma_window_destroy(window); return 128; }
	static const char text2[] = "y";
	forma_test_push_text(text2);
	forma_window_render(window);
	if (!forma_test_input_text(input, &value) || strcmp(value, "y") != 0) {
		forma_window_destroy(window);
		return 129;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. programmatic set_focus не спорит с edit-активностью ---------- */

static int test_no_focus_fight(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc fight");
	if (!window) return 130;
	FormaWidget *inputs[2] = {0};
	if (!forma_test_inputs(window, inputs, 2)) { forma_window_destroy(window); return 131; }
	/* input0 y 0..40, input1 y 40..80. */

	forma_window_render(window);

	/* Клик по input0: фокус и edit-активность у него. */
	forma_test_push_motion(400, 20);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 20);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 20);
	forma_window_render(window);
	if (!forma_widget_is_focused(inputs[0])) { forma_window_destroy(window); return 132; }

	/* Программный перевод на input1: adoption не отбирает фокус обратно
	 * (edit_focus_id не изменился), input0 releasing edit сам, input1
	 * активирует свой edit через reconcile. */
	if (!forma_widget_set_focus(inputs[1])) { forma_window_destroy(window); return 133; }
	forma_window_render(window);
	if (!forma_widget_is_focused(inputs[1]) || forma_widget_is_focused(inputs[0])) {
		forma_window_destroy(window);
		return 134;
	}

	/* Текст идёт в программно сфокусированный input1, а не в прежний
	 * владелец edit'а. */
	static const char text[] = "z";
	forma_test_push_text(text);
	forma_window_render(window);
	const char *a = NULL, *b = NULL;
	if (!forma_test_input_text(inputs[0], &a) || a[0] != '\0' ||
		!forma_test_input_text(inputs[1], &b) || strcmp(b, "z") != 0) { forma_window_destroy(window); return 135; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. потеря фокуса окна виджет-фокус сохраняет ---------- */

static int test_window_blur_keeps_focus(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc blur");
	if (!window) return 140;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 141; }

	forma_window_render(window);
	if (!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 142; }

	forma_test_push_focus(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(rows[0])) { forma_window_destroy(window); return 143; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. OOM порядка: Tab отключается, следующий кадр восстанавливает ---------- */

static void *forma_test_oom_alloc(void *ptr, size_t size) {
	if (size > 16 * sizeof(FormaObjectId)) return NULL;
	return realloc(ptr, size);
}

static int test_focus_order_oom(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc oom");
	if (!window) return 150;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 151; }
	FormaWidget *buttons[17] = {0};
	for (int i = 0; i < 17; i++) {
		buttons[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f)
		));
		if (!buttons[i] || !forma_widget_add(root, buttons[i])) { forma_window_destroy(window); return 152; }
	}

	/* Начальная ёмкость 16: 17-й append требует роста - хук отклоняет,
	 * порядок кадра неполный (order_oom). */
	forma_focus_order_alloc_hook = forma_test_oom_alloc;
	forma_window_render(window);
	forma_focus_order_alloc_hook = NULL;

	forma_test_push_tab(false);
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 153; }

	/* Ручной фокус от порядка не зависит. */
	if (!forma_widget_set_focus(buttons[3])) { forma_window_destroy(window); return 154; }

	/* Следующий кадр без хука: порядок собран, Tab работает. */
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(buttons[4])) { forma_window_destroy(window); return 155; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. set_focus из callback доставки ---------- */

static int test_set_focus_from_callback(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc cb");
	if (!window) return 160;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 161; }

	forma_window_render(window);
	FocusCtx ctx = {.target = rows[1], .done = false};
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_focus_cb, &ctx)) {
		forma_window_destroy(window);
		return 162;
	}

	forma_test_push_key(SDLK_A, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_A, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (!ctx.done || !forma_widget_is_focused(rows[1])) { forma_window_destroy(window); return 163; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. масштаб: 1000+ виджетов, порядок фокуса корректен ---------- */

static int test_focus_scale(void) {
	FormaWindow *window = forma_test_window("FormaGUI foc scale");
	if (!window) return 170;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 171; }
	enum { N = 1000 };
	FormaWidget *buttons[N] = {0};
	for (int i = 0; i < N; i++) {
		buttons[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f)
		));
		if (!buttons[i] || !forma_widget_add(root, buttons[i])) { forma_window_destroy(window); return 172; }
	}

	forma_window_render(window);
	if (forma_widget_is_focused(buttons[0])) { forma_window_destroy(window); return 173; }

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(buttons[0])) { forma_window_destroy(window); return 174; }

	if (!forma_widget_set_focus(buttons[500])) { forma_window_destroy(window); return 175; }
	forma_window_render(window);
	if (!forma_widget_is_focused(buttons[500])) { forma_window_destroy(window); return 176; }

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(buttons[501])) { forma_window_destroy(window); return 177; }

	forma_test_push_tab(true);
	forma_window_render(window);
	if (!forma_widget_is_focused(buttons[500])) { forma_window_destroy(window); return 178; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_focus(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_set_clear_query())) { fprintf(stderr, "test_set_clear_query: FAIL %d\n", code); return code; }
	if ((code = test_tab_traversal())) { fprintf(stderr, "test_tab_traversal: FAIL %d\n", code); return code; }
	if ((code = test_tab_prevent())) { fprintf(stderr, "test_tab_prevent: FAIL %d\n", code); return code; }
	if ((code = test_tab_skips_disabled())) { fprintf(stderr, "test_tab_skips_disabled: FAIL %d\n", code); return code; }
	if ((code = test_tab_skips_detached())) { fprintf(stderr, "test_tab_skips_detached: FAIL %d\n", code); return code; }
	if ((code = test_focus_cleared_on_delete())) { fprintf(stderr, "test_focus_cleared_on_delete: FAIL %d\n", code); return code; }
	if ((code = test_focus_cleared_on_detach_and_screen())) { fprintf(stderr, "test_focus_cleared_on_detach_and_screen: FAIL %d\n", code); return code; }
	if ((code = test_keyboard_activation_button())) { fprintf(stderr, "test_keyboard_activation_button: FAIL %d\n", code); return code; }
	if ((code = test_keyboard_activation_checkbox_switch())) { fprintf(stderr, "test_keyboard_activation_checkbox_switch: FAIL %d\n", code); return code; }
	if ((code = test_click_to_focus_input())) { fprintf(stderr, "test_click_to_focus_input: FAIL %d\n", code); return code; }
	if ((code = test_button_click_clears_input_focus())) { fprintf(stderr, "test_button_click_clears_input_focus: FAIL %d\n", code); return code; }
	if ((code = test_no_focus_fight())) { fprintf(stderr, "test_no_focus_fight: FAIL %d\n", code); return code; }
	if ((code = test_window_blur_keeps_focus())) { fprintf(stderr, "test_window_blur_keeps_focus: FAIL %d\n", code); return code; }
	if ((code = test_focus_order_oom())) { fprintf(stderr, "test_focus_order_oom: FAIL %d\n", code); return code; }
	if ((code = test_set_focus_from_callback())) { fprintf(stderr, "test_set_focus_from_callback: FAIL %d\n", code); return code; }
	if ((code = test_focus_scale())) { fprintf(stderr, "test_focus_scale: FAIL %d\n", code); return code; }
	printf("test_focus: OK\n");
	return 0;
}
