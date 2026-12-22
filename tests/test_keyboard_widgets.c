#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * F2 (этап II): клавиатурное управление виджетами.
 *
 * - Slider под фокусом: Left/Up -step, Right/Down +step (со снапом),
 *   Home/End — min/max; on_change только при фактическом изменении;
 *   disabled клавиши не получает; клавиши потребляются (дефолты подавлены).
 * - Tab доходит до slider/spinner; Enter/Space активируют кнопку (базовый
 *   контракт focus-фазы), spinner — открывают список.
 * - Многострочный Input: Tab вставляет таб вместо навигации; однострочный —
 *   навигация.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render.
 */

static int g_changes;
static float g_last_value;

static void forma_test_slider_change(FormaWidget *widget, float value, void *userdata) {
	(void)widget; (void)userdata;
	g_changes++;
	g_last_value = value;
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

static void forma_test_push_tab(bool shift) {
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, false, false);
}

static void forma_test_tap(SDL_Keycode code) {
	forma_test_push_key(code, SDL_KMOD_NONE, true, false);
	forma_test_push_key(code, SDL_KMOD_NONE, false, false);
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

static bool forma_test_slider_value(FormaWidget *slider, float *out) {
	FormaSliderConfig cfg;
	if (!forma_slider_get(slider, &cfg)) return false;
	*out = cfg.value.value;
	return true;
}

/* ---------- 1. slider: стрелки/Home/End ---------- */

static int test_slider_keyboard(void) {
	FormaWindow *window = forma_test_window("slider keys");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.min = forma_float(0.0f), .max = forma_float(100.0f),
		.value = forma_float(50.0f), .step = forma_float(10.0f)
	));
	if (!root || !slider || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, slider)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	g_changes = 0;
	if (!forma_slider_set_on_change(slider, forma_test_slider_change, NULL)) {
		forma_window_destroy(window);
		return 3;
	}

	/* Tab ставит фокус на slider (единственный focusable в дереве). */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(slider)) { forma_window_destroy(window); return 4; }

	/* Right: +step -> 60. */
	forma_test_tap(SDLK_RIGHT);
	forma_window_render(window);
	float value = 0.0f;
	if (!forma_test_slider_value(slider, &value) || value != 60.0f || g_changes != 1 ||
		g_last_value != 60.0f) { forma_window_destroy(window); return 5; }

	/* Left: -step -> 50. */
	forma_test_tap(SDLK_LEFT);
	forma_window_render(window);
	if (!forma_test_slider_value(slider, &value) || value != 50.0f || g_changes != 2) {
		forma_window_destroy(window);
		return 6;
	}

	/* Up/Down — те же классы навигации. */
	forma_test_tap(SDLK_UP);
	forma_window_render(window);
	forma_test_tap(SDLK_DOWN);
	forma_window_render(window);
	if (!forma_test_slider_value(slider, &value) || value != 50.0f || g_changes != 4) {
		forma_window_destroy(window);
		return 7;
	}

	/* Home -> min, End -> max; снап по step. */
	forma_test_tap(SDLK_HOME);
	forma_window_render(window);
	forma_test_tap(SDLK_END);
	forma_window_render(window);
	if (!forma_test_slider_value(slider, &value) || value != 100.0f) {
		forma_window_destroy(window);
		return 8;
	}

	/* Значение без изменения: клавиша потреблена, on_change нет. */
	forma_test_tap(SDLK_END);
	forma_window_render(window);
	if (!forma_test_slider_value(slider, &value) || value != 100.0f || g_changes != 6) {
		forma_window_destroy(window);
		return 9;
	}

	/* Потребление стрелок: Tab-навигация подавлена в пользу slider'а. */
	forma_test_tap(SDLK_RIGHT);
	forma_window_render(window);
	if (!forma_widget_is_focused(slider)) { forma_window_destroy(window); return 10; }

	/* Disabled: клавиши не потребляются и значение не меняется. */
	if (!forma_slider_set(slider, forma_slider_config(.disabled = forma_bool(true)))) {
		forma_window_destroy(window);
		return 11;
	}
	forma_test_tap(SDLK_HOME);
	forma_window_render(window);
	if (!forma_test_slider_value(slider, &value) || value != 100.0f) {
		forma_window_destroy(window);
		return 12;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Tab доходит до spinner; Enter открывает список ---------- */

static const char *const g_spinner_values[] = {"alpha", "beta", "gamma"};

static int test_tab_reaches_spinner(void) {
	FormaWindow *window = forma_test_window("spinner tab");
	if (!window) return 20;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.values = forma_spinner_values(g_spinner_values, 3)
	));
	if (!root || !spinner || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, spinner)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(spinner)) { forma_window_destroy(window); return 22; }

	/* Focus indication рисуется без падений; Enter открывает список
	 * (overlay), Escape закрывает. */
	forma_test_tap(SDLK_RETURN);
	forma_window_render(window);
	forma_test_tap(SDLK_ESCAPE);
	forma_window_render(window);

	/* Wrap: Tab с последнего (единственного) возвращает на spinner. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(spinner)) { forma_window_destroy(window); return 23; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Enter/Space активируют кнопку из focus-фазы ---------- */

static int g_clicks;

static void forma_test_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static int test_button_activation_after_widgets(void) {
	FormaWindow *window = forma_test_window("button keys");
	if (!window) return 30;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("go"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !button || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, button)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	g_clicks = 0;
	if (!forma_button_set_on_click(button, forma_test_click, &g_clicks)) {
		forma_window_destroy(window);
		return 32;
	}

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(button)) { forma_window_destroy(window); return 33; }

	forma_test_tap(SDLK_RETURN);
	forma_window_render(window);
	forma_test_tap(SDLK_SPACE);
	forma_window_render(window);
	if (g_clicks != 2) { forma_window_destroy(window); return 34; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. multiline Input: Tab вставляет таб, однострочный — навигация ---------- */

static int test_multiline_tab_policy(void) {
	FormaWindow *window = forma_test_window("multiline tab");
	if (!window) return 40;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *multiline = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f),
		.multiline = forma_bool(true)
	));
	FormaWidget *single = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("next"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !multiline || !single || !button || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, multiline) || !forma_widget_add(root, single) ||
		!forma_widget_add(root, button)) { forma_window_destroy(window); return 41; }

	forma_window_render(window);

	/* Многострочный Input: Tab НЕ навигирует — остаётся в нём. */
	if (!forma_widget_set_focus(multiline)) { forma_window_destroy(window); return 42; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(multiline)) { forma_window_destroy(window); return 43; }

	/* Однострочный Input: Tab уводит фокус (следующий кандидат). */
	if (!forma_widget_set_focus(single)) { forma_window_destroy(window); return 44; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (forma_widget_is_focused(single) || !forma_widget_is_focused(button)) {
		forma_window_destroy(window);
		return 45;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_keyboard_widgets(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_slider_keyboard())) { fprintf(stderr, "test_slider_keyboard: FAIL %d\n", code); return code; }
	if ((code = test_tab_reaches_spinner())) { fprintf(stderr, "test_tab_reaches_spinner: FAIL %d\n", code); return code; }
	if ((code = test_button_activation_after_widgets())) { fprintf(stderr, "test_button_activation_after_widgets: FAIL %d\n", code); return code; }
	if ((code = test_multiline_tab_policy())) { fprintf(stderr, "test_multiline_tab_policy: FAIL %d\n", code); return code; }
	printf("test_keyboard_widgets: OK\n");
	return 0;
}
