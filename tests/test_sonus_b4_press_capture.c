#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * SONUS B4: потеря scrollbar-press при батче DOWN+MOVE за пределы полосы.
 * scroll_routing.scrollbar_scope выбирается в leave() по ТЕКУЩЕЙ позиции
 * курсора и обнуляется каждый кадр (forma_window.c: scroll_routing = {0}).
 * Батч DOWN (на thumb) + MOVE (за пределы) оставляет курсор вне полосы к
 * моменту leave: scope кадра = 0, fresh-press в overlay-фазе требует
 * ненулевой scope — захват не происходит, при этом press_intercept уже
 * подавил виджеты по hover_scope прошлого кадра: нажатие потеряно целиком.
 * Регрессия: DOWN на thumb + MOVE прочь в одном батче — захват обязан
 * произойти (по hover_scope + clicked_pos), drag продолжается и
 * завершается по UP.
 */

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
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

/* Прокручиваемый Box 200×200 с контентом 200×400: вертикальная полоса. */
static FormaWidget *forma_test_scroll(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *content = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(400.0f)
	));
	if (!root || !scroll || !content || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroll) || !forma_widget_add(scroll, content))
		return NULL;
	return scroll;
}

int forma_test_entry_test_sonus_b4_press_capture(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = forma_test_window("B4 press capture");
	if (!window) return 1;
	FormaWidget *scroll = forma_test_scroll(window);
	if (!scroll) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroll);
	if (!state || !state->bar_v || !state->thumb_v.visible || state->track_v.w <= 0.0f) {
		forma_window_destroy(window);
		return 3;
	}

	/* Центр thumb в координатах окна: track у правого края content area. */
	float thumb_x = state->track_v.x + state->track_v.w * 0.5f;
	float thumb_y = state->track_v.y + state->thumb_v.offset + state->thumb_v.size * 0.5f;

	/* Парковка на thumb: hover регистрируется в leave прошлого кадра. */
	forma_test_push_motion(thumb_x, thumb_y);
	forma_window_render(window);
	if (!state->scrollbar_hovered) {
		fprintf(stderr, "thumb not hovered at (%.1f, %.1f)\n", thumb_x, thumb_y);
		forma_window_destroy(window);
		return 4;
	}
	float offset_before = state->offset.y;

	/* Батч: DOWN на thumb + MOVE далеко за пределы полосы. */
	forma_test_push_button(true, thumb_x, thumb_y);
	forma_test_push_motion(650.0f, 520.0f);
	forma_window_render(window);
	if (!state->scrollbar_dragging || !window->scrollbar_drag_scope) {
		fprintf(stderr, "capture lost after DOWN+MOVE-away batch\n");
		forma_window_destroy(window);
		return 5;
	}

	/* Drag продолжается: курсор далеко от полосы, кнопка удерживается. */
	forma_test_push_motion(700.0f, 540.0f);
	forma_window_render(window);
	if (!state->scrollbar_dragging || !window->scrollbar_drag_scope) {
		fprintf(stderr, "drag broken after capture\n");
		forma_window_destroy(window);
		return 6;
	}

	/* Отпускание вне полосы завершает захват штатно. */
	forma_test_push_button(false, 700.0f, 540.0f);
	forma_window_render(window);
	if (state->scrollbar_dragging || window->scrollbar_drag_scope) {
		fprintf(stderr, "drag not released on UP\n");
		forma_window_destroy(window);
		return 7;
	}
	(void)offset_before;

	forma_window_destroy(window);
	printf("test_sonus_b4_press_capture: PASS\n");
	return 0;
}
