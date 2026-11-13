#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * P12: дежурный цикл. forma_window_wait_event возвращает true только
 * когда есть событие SDL или форма помечена изменённой (invalidate,
 * ввод прошлого кадра, колбэки прошлого кадра), и не потребляет события.
 * Очередной кадр с вводом требует контрольного кадра; без ввода окно
 * может простаивать без рендера.
 */

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = title, .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static void drain_sdl(void) {
	SDL_Event event;
	SDL_PumpEvents();
	while (SDL_PollEvent(&event)) {}
}

/* Событие в очереди SDL: wait обязана вернуть true и не потребить его. */
static bool sdl_has_events(void) {
	SDL_PumpEvents();
	return SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

static void push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button(float x, float y, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.x = x;
	event.button.y = y;
	event.button.down = down;
	event.button.clicks = 1;
	SDL_PushEvent(&event);
}

/* ---------- 1. Покой: без событий и без изменений кадр не нужен ---------- */

static int test_idle(void) {
	FormaWindow *window = test_window("P12 idle");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }

	/* Стартовые события окна и два установочных кадра. */
	forma_window_render(window);
	forma_window_render(window);
	drain_sdl();
	forma_window_render(window);

	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 3; }
	if (forma_window_wait_event(window, 30)) { forma_window_destroy(window); return 4; }

	/* invalidate будит без событий; кадр снимает отметку. */
	forma_window_invalidate(window);
	if (!forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 5; }
	forma_window_render(window);
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Событие будит, не потребляется, кадр требует контрольный ---------- */

static int test_event_wake(void) {
	FormaWindow *window = test_window("P12 event wake");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	forma_window_render(window);
	drain_sdl();
	forma_window_render(window);

	push_motion(200.0f, 150.0f);
	if (!sdl_has_events()) { forma_window_destroy(window); return 3; }
	if (!forma_window_wait_event(window, 200)) { forma_window_destroy(window); return 4; }
	/* wait не потребляет: событие остаётся для render. */
	if (!sdl_has_events()) { forma_window_destroy(window); return 5; }

	forma_window_render(window);
	/* Кадр с вводом помечает контрольный кадр даже без колбэков. */
	if (!forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 6; }
	forma_window_render(window);
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 7; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Полный дежурный цикл клика: колбэк и контрольный кадр ---------- */

static int g_clicks;

static void click_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_clicks++;
}

static int test_click_cycle(void) {
	FormaWindow *window = test_window("P12 click cycle");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = "p12",
		.width = forma_size_fixed(120.0f), .height = forma_size_fixed(32.0f),
		.on_click = click_cb
	));
	if (!button || !forma_widget_add(root, button)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	forma_window_render(window);
	drain_sdl();
	forma_window_render(window);
	g_clicks = 0;
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 4; }

	/* Клик по кнопке: on_click на is_mouse_pressed - DOWN и UP в разных
	 * кадрах (synthetic input memory). */
	float bx = button->bounds_x + button->bounds_w / 2.0f;
	float by = button->bounds_y + button->bounds_h / 2.0f;
	/* Курсор должен быть доставлен motion до нажатия: без motion nk-позиция
	 * мыши не попадает в bounds кнопки (P08). */
	push_motion(bx, by);
	push_button(bx, by, true);

	/* Дежурный цикл: wait -> render до возврата в покой; UP после кадра,
	 * обработавшего DOWN. */
	int frames = 0;
	while (forma_window_wait_event(window, 200) && frames < 16) {
		forma_window_render(window);
		frames++;
		if (frames == 1) push_button(bx, by, false);
	}
	if (g_clicks != 1) {
		fprintf(stderr, "clicks=%d frames=%d\n", g_clicks, frames);
		forma_window_destroy(window);
		return 5;
	}
	if (frames < 2) { forma_window_destroy(window); return 6; }
	drain_sdl();
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 7; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Ожидание без окна ---------- */

static int test_guards(void) {
	if (forma_window_wait_event(NULL, 0)) return 1;
	if (forma_window_wait_event(NULL, FORMA_WINDOW_WAIT_FOREVER)) return 1;
	return 0;
}

int main(void) {
	int rc = test_idle();
	if (rc) { fprintf(stderr, "window wait FAIL %d (idle)\n", rc); return rc; }
	rc = test_event_wake();
	if (rc) { fprintf(stderr, "window wait FAIL %d (event_wake)\n", rc); return 100 + rc; }
	rc = test_click_cycle();
	if (rc) { fprintf(stderr, "window wait FAIL %d (click_cycle)\n", rc); return 200 + rc; }
	rc = test_guards();
	if (rc) { fprintf(stderr, "window wait FAIL %d (guards)\n", rc); return 300 + rc; }

	puts("OK window wait: idle blocks, events wake without consumption, input frames demand a follow-up frame, click duty cycle ends idle, invalidate contract holds");
	return 0;
}
