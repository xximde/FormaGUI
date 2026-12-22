#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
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
		.title = forma_string(title), .width = 400, .height = 300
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
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

/*
 * Очередь сливается до тишины: на некоторых машинах SDL фоном выдаёт
 * всплеск device-churn событий (SDL_EVENT_KEYBOARD_ADDED и т.п.) после
 * первой инициализации ввода. Однократный полл оставил бы их в очереди,
 * и платформенное wait (SDL_HasEvents по всему диапазону) возвращало бы
 * true в «покоеевых» assertion'ах. Ограничение — 400 мс.
 */
static void drain_sdl(void) {
	int quiet = 0;
	for (int guard = 0; quiet < 4 && guard < 80; guard++) {
		SDL_Event event;
		int got = 0;
		SDL_PumpEvents();
		while (SDL_PollEvent(&event)) got = 1;
		if (got) quiet = 0; else { quiet++; SDL_Delay(5); }
	}
}

/*
 * Мышиное событие в очереди SDL: wait обязана вернуть true и не потребить
 * его. Диапазон намеренно ограничен мышью — pushed-события этого теста
 * только мышиные, а фоновые device-churn не должны давать ложный PASS.
 */
static bool sdl_has_events(void) {
	SDL_PumpEvents();
	return SDL_HasEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_BUTTON_UP);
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
		.text = forma_string("p12"),
		.size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(32.0f),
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

/* ---------- 5. D06: clamp offset при сжатии контента требует кадр ---------- */

static bool near_f(float a, float b) {
	return fabsf(a - b) < 0.5f;
}

/*
 * Прокрутка в низ, затем сжатие контента с сохранением overflow (bar_v
 * не меняется): leave() клампит offset под новую геометрию уже после
 * layout, и event-driven окно обязано получить корректирующий кадр
 * (L2b), иначе спит с layout по устаревшему смещению. Исправление
 * идемпотентно: один контрольный кадр возвращает окно в покой.
 */
static int test_scroll_clamp_frame(void) {
	FormaWindow *window = test_window("P12 scroll clamp");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }

	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(100.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!scroller || !forma_widget_add(root, scroller)) { forma_window_destroy(window); return 3; }
	FormaWidget *items[6];
	for (int i = 0; i < 6; i++) {
		items[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("item"),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
		));
		if (!items[i] || !forma_widget_add(scroller, items[i])) { forma_window_destroy(window); return 4; }
	}

	forma_window_render(window);
	forma_window_render(window);
	drain_sdl();
	forma_window_render(window);
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 5; }

	/* Прокрутка в низ: offset 140 = scroll_max (контент 240, viewport 100). */
	forma_box_scroll(scroller)->offset.y = 140.0f;
	forma_window_render(window);
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 6; }

	/* Сжатие контента вдвое с сохранением overflow (120 > 100): bar_v не
	 * меняется, старый offset 140 выходит за новый scroll_max 20. */
	for (int i = 3; i < 6; i++) {
		if (!forma_widget_delete(items[i])) { forma_window_destroy(window); return 7; }
	}
	forma_window_render(window);

	/* D06: кадр сжатия ушел в layout со старым offset - нужен контрольный. */
	if (!forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 8; }
	FormaScrollState *scroll = forma_box_scroll(scroller);
	if (!scroll || !near_f(scroll->offset.y, 20.0f)) { forma_window_destroy(window); return 9; }

	/* Корректирующий кадр: layout по клампнутому offset, повторный кламп
	 * идемпотентен - окно снова в покое, серия не растёт. */
	forma_window_render(window);
	if (forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 10; }
	if (!near_f(scroll->offset.y, 20.0f)) { forma_window_destroy(window); return 11; }

	/* Геометрия корректирующего кадра: низ последней строки на нижней
	 * границе viewport (контент 120, offset 20). */
	if (!near_f(items[2]->bounds_y + items[2]->bounds_h, 100.0f)) { forma_window_destroy(window); return 12; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_window_wait(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc = test_idle();
	if (rc) { fprintf(stderr, "window wait FAIL %d (idle)\n", rc); return rc; }
	rc = test_event_wake();
	if (rc) { fprintf(stderr, "window wait FAIL %d (event_wake)\n", rc); return 100 + rc; }
	rc = test_click_cycle();
	if (rc) { fprintf(stderr, "window wait FAIL %d (click_cycle)\n", rc); return 200 + rc; }
	rc = test_guards();
	if (rc) { fprintf(stderr, "window wait FAIL %d (guards)\n", rc); return 300 + rc; }
	rc = test_scroll_clamp_frame();
	if (rc) { fprintf(stderr, "window wait FAIL %d (scroll_clamp)\n", rc); return 400 + rc; }

	puts("OK window wait: idle blocks, events wake without consumption, input frames demand a follow-up frame, click duty cycle ends idle, invalidate contract holds, offset clamp demands a corrective frame");
	return 0;
}
