#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/screen/forma_screen_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Этап 3 Event Core: RawEventBatch -> Target Resolution -> FormaEvent -> Sink.
 *
 * Dispatcher вызывается из forma_window_render до traversal: цель разрешается
 * по паре (hit-регионы кадра N-1, закоммиченное дерево на начало N). Проверяются:
 * порядок событий (FIFO), DOWN+UP и KEY_DOWN+KEY_UP в одном кадре, drag-захват
 * с заморозкой hover и UP владельцу захвата, enter/leave по смене WIDGET-цели,
 * double-click из счётчика SDL, wheel-уведомление (target = hover, без второго
 * механизма прокрутки), overlay BLOCKED, disabled без захвата, подавление LEAVE
 * detached/destroyed целей (callback мёртвого объекта не вызывается),
 * ScreenManager, мутация дерева из callback, неполный batch (OOM) без доставки
 * и с тихим сбросом, потеря фокуса окна, уничтожение окна, отсутствие дублей
 * и совместимость с Nuklear-обработкой.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render); приёмник - фиксированный стековый массив, heap
 * на событие отсутствует. Проверки - относительный порядок подпоследовательностей
 * (защита от случайных системных motion) либо точная последовательность там,
 * где кадр полностью контролируется тестом.
 */

#define EPS 0.02f

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y, int clicks) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = (Uint8)clicks;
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

static void forma_test_push_wheel(float x, float y, bool flipped) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	event.wheel.direction = flipped ? SDL_MOUSEWHEEL_FLIPPED : SDL_MOUSEWHEEL_NORMAL;
	SDL_PushEvent(&event);
}

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

/* ---------- приёмник: фиксированный массив, heap не используется ---------- */

#define FORMA_TEST_CAPTURE_MAX 512

typedef struct {
	FormaEvent events[FORMA_TEST_CAPTURE_MAX];
	size_t count;
} EventCapture;

static EventCapture g_capture;

static void forma_test_capture_sink(FormaEvent *event, void *userdata) {
	EventCapture *capture = userdata;
	if (capture->count < FORMA_TEST_CAPTURE_MAX) capture->events[capture->count++] = *event;
}

static void forma_test_capture_reset(void) { g_capture.count = 0; }

static void forma_test_dump(void) {
	static const char *names[] = {"MOVE", "DOWN", "UP", "DBLCLICK", "WHEEL", "ENTER", "LEAVE", "KEY_DOWN", "KEY_UP", "FOCUS"};
	for (size_t i = 0; i < g_capture.count; i++) {
		FormaEvent *event = &g_capture.events[i];
		fprintf(stderr, "  [%2zu] %-9s kind=%d target=%p enabled=%d\n", i,
			names[event->type], (int)event->target_kind, (void *)event->target, event->target_enabled);
	}
}

static size_t forma_test_count_type(FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_capture.count; i++)
		if (g_capture.events[i].type == type) count++;
	return count;
}

static int forma_test_find(FormaEventType type, const FormaWidget *target, size_t from) {
	for (size_t i = from; i < g_capture.count; i++)
		if (g_capture.events[i].type == type && g_capture.events[i].target == target) return (int)i;
	return -1;
}

/* Относительный порядок: следующее событие (type, target) после cursor.
 * target - ожидаемый виджет-цель; NULL - события без цели (NONE/BLOCKED/
 * window-level). */
static int forma_test_expect(const char *context, FormaEventType type, const FormaWidget *target, size_t *cursor, int *code) {
	int index = forma_test_find(type, target, *cursor);
	if (index < 0) {
		fprintf(stderr, "%s: не найдено type=%d target=%p после позиции %zu из %zu\n",
			context, (int)type, (const void *)target, *cursor, g_capture.count);
		*code = 1;
		return -1;
	}
	*cursor = (size_t)index + 1;
	*code = 0;
	return index;
}

/* Target события - FormaWidget*: сравнение по указателю на живой виджет. */
static const FormaWidget *forma_test_id(const FormaWidget *widget) { return widget; }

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

/* Стакан кнопок: row0 y 0..60, row1 y 60..120, row2 y 120..180. */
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

/* ---------- 1. FIFO: смешанный поток mouse/key/wheel в одном кадре ---------- */

static int test_event_order_fifo(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event order");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 2; }

	forma_window_render(window); /* кадр 0: геометрия, drain стартовых событий */

	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();
	forma_test_capture_reset();

	forma_test_push_motion(400, 30); /* над row0 */
	forma_test_push_key(SDLK_W, SDL_KMOD_NONE, true, false);
	forma_test_push_wheel(0, -1, false);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_test_push_key(SDLK_W, SDL_KMOD_NONE, false, false);
	forma_window_render(window);

	/* ENTER предшествует MOVE; ключ/wheel/кнопки следуют в порядке push. */
	size_t cursor = 0;
	int index = forma_test_expect("order", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 3; }
	if (g_capture.events[index].target_enabled != true) { forma_window_destroy(window); return 4; }
	if (forma_test_expect("order", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 5; }
	index = forma_test_expect("order", FORMA_EVENT_KEY_DOWN, 0, &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 6; }
	if (g_capture.events[index].as.key.keycode != (unsigned)SDLK_W ||
		g_capture.events[index].as.key.mods != (unsigned)SDL_KMOD_NONE ||
		g_capture.events[index].as.key.repeat) { forma_window_destroy(window); return 7; }
	index = forma_test_expect("order", FORMA_EVENT_MOUSE_WHEEL, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 8; }
	if (fabsf(g_capture.events[index].as.wheel.y - (-1.0f)) > EPS ||
		g_capture.events[index].as.wheel.flipped) { forma_window_destroy(window); return 9; }
	if (forma_test_expect("order", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 10; }
	if (forma_test_expect("order", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 11; }
	if (forma_test_expect("order", FORMA_EVENT_KEY_UP, 0, &cursor, &code) < 0) { forma_window_destroy(window); return 12; }
	if (g_capture.count != 7) { forma_window_destroy(window); return 13; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. DOWN+UP в одном кадре: оба доставлены, поля точны ---------- */

static int test_down_up_same_frame(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event downup");
	if (!window) return 20;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	forma_test_push_motion(400, 90);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 90, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 90, 1);
	forma_window_render(window);

	size_t cursor = 0;
	int index = forma_test_expect("downup", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[1]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 22; }
	if (g_capture.events[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT ||
		g_capture.events[index].as.mouse_button.clicks != 1 ||
		fabsf(g_capture.events[index].as.mouse_button.x - 400.0f) > EPS ||
		fabsf(g_capture.events[index].as.mouse_button.y - 90.0f) > EPS) { forma_window_destroy(window); return 23; }
	if (forma_test_expect("downup", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 24; }
	if (forma_test_count_type(FORMA_EVENT_MOUSE_DOUBLE_CLICK) != 0) { forma_window_destroy(window); return 25; }

	/* Кнопка семантически жива: DOWN кадр дал on_click? Проверяется отдельно
	 * в test_nuklear_compat; здесь - только доставленные события. */
	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. drag-захват: MOVE следуют цели, UP владельцу захвата ---------- */

static int test_drag_capture(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event drag");
	if (!window) return 30;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Зажатие на row0, уход на row1 без отпускания: MOVE заморожены на row0. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_motion(400, 90);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 90, 1);
	forma_window_render(window);

	size_t cursor = 0;
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 32; }
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 33; }
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 34; }
	/* MOVE за пределами исходного виджета идёт цели захвата, не row1. */
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 35; }
	/* Перемещение на 60 px превышает порог: DRAG_START владельцу до UP. */
	if (forma_test_expect("drag", FORMA_EVENT_DRAG_START, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 42; }
	/* UP доставляется владельцу захвата, хотя курсор уже над row1;
	 * активный drag завершается DRAG_END'ом раньше MOUSE_UP. */
	if (forma_test_expect("drag", FORMA_EVENT_DRAG_END, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 43; }
	int index = forma_test_expect("drag", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 36; }
	if (g_capture.count != 7 || forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 0) {
		forma_test_dump();
		forma_window_destroy(window);
		return 37;
	}

	/* После отпускания hover снова геометрический: движение на row1. */
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 38; }
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 39; }
	if (forma_test_expect("drag", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 40; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. KEY_DOWN+KEY_UP в одном кадре: window-level ---------- */

static int test_key_down_up_same_frame(void) {
	FormaWindow *window = forma_test_window("FormaGUI event keys");
	if (!window) return 50;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	forma_test_push_key(SDLK_A, SDL_KMOD_LSHIFT, true, false);
	forma_test_push_key(SDLK_A, SDL_KMOD_LSHIFT, false, false);
	forma_window_render(window);

	if (g_capture.count != 2) { forma_window_destroy(window); return 52; }
	for (int i = 0; i < 2; i++) {
		FormaEvent *event = &g_capture.events[i];
		FormaEventType expected = i == 0 ? FORMA_EVENT_KEY_DOWN : FORMA_EVENT_KEY_UP;
		if (event->type != expected || event->target_kind != FORMA_EVENT_TARGET_NONE || event->target != 0 ||
			event->as.key.keycode != (unsigned)SDLK_A || event->as.key.scancode != (int)SDL_SCANCODE_A ||
			event->as.key.mods != (unsigned)SDL_KMOD_LSHIFT || event->as.key.down != (i == 0) || event->as.key.repeat) {
			forma_window_destroy(window);
			return 53;
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. enter/leave: смена WIDGET-цели и выход за окно ---------- */

static int test_hover_enter_leave(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event hover");
	if (!window) return 60;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 61; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Первый ввод: только ENTER, без LEAVE. */
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("hover", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 62; }
	if (forma_test_expect("hover", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 63; }
	if (g_capture.count != 2) { forma_window_destroy(window); return 64; }

	/* Переход row0 -> row1: LEAVE старой, ENTER новой. */
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("hover", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 65; }
	if (forma_test_expect("hover", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 66; }
	if (forma_test_expect("hover", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 67; }

	/* Выход за пределы окна (точка вне всех регионов): LEAVE, MOVE без цели. */
	forma_test_capture_reset();
	forma_test_push_motion(900, 300);
	forma_window_render(window);
	cursor = 0;
	int index = forma_test_expect("hover", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(rows[1]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 68; }
	index = forma_test_expect("hover", FORMA_EVENT_MOUSE_MOVE, 0, &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 69; }
	if (g_capture.events[index].target_kind != FORMA_EVENT_TARGET_NONE) { forma_window_destroy(window); return 70; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. double-click: выводится из счётчика SDL ---------- */

static int test_double_click(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event dblclick");
	if (!window) return 80;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 81; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 2);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 2);
	forma_window_render(window);

	size_t cursor = 0;
	int index = forma_test_expect("dblclick", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 82; }
	if (g_capture.events[index].as.mouse_button.clicks != 2) { forma_window_destroy(window); return 83; }
	index = forma_test_expect("dblclick", FORMA_EVENT_MOUSE_DOUBLE_CLICK, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 84; }
	if (g_capture.events[index].as.mouse_button.clicks != 2) { forma_window_destroy(window); return 85; }
	if (forma_test_expect("dblclick", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 86; }
	/* 5 событий: ENTER, MOVE, DOWN, DOUBLE_CLICK, UP. */
	if (g_capture.count != 5 || forma_test_count_type(FORMA_EVENT_MOUSE_DOUBLE_CLICK) != 1) { forma_window_destroy(window); return 87; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. wheel: уведомление, прокрутка применяется ровно один раз ---------- */

static int test_wheel_notification(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event wheel");
	if (!window) return 90;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *rows[6] = {0};
	if (!root || !scroller || !forma_window_set_root(window, root) || !forma_widget_add(root, scroller)) {
		forma_window_destroy(window);
		return 91;
	}
	for (int i = 0; i < 6; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) { forma_window_destroy(window); return 92; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state || !(state->step.y > 0.0f) || state->offset.y != 0.0f) { forma_window_destroy(window); return 93; }
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Тик над row1: уведомление с target = hover, offset сдвигается routing'ом
	 * ровно на один шаг - dispatcher не добавляет второй. */
	forma_test_push_motion(400, 90);
	forma_test_push_wheel(0, -1, false);
	forma_window_render(window);
	size_t cursor = 0;
	int index = forma_test_expect("wheel", FORMA_EVENT_MOUSE_WHEEL, forma_test_id(rows[1]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 94; }
	if (fabsf(state->offset.y - state->step.y) > EPS) {
		fprintf(stderr, "wheel: offset.y=%.2f, ожидался один шаг %.2f\n", state->offset.y, state->step.y);
		forma_window_destroy(window);
		return 95;
	}

	/* Второй тик: линейное накопление, без двойного применения. */
	forma_test_capture_reset();
	forma_test_push_wheel(0, -1, false);
	forma_window_render(window);
	if (state->offset.y <= state->step.y + EPS) { forma_window_destroy(window); return 96; }

	/* Wheel без hover (точка вне окна): target NONE, offset не меняется. */
	float offset_before = state->offset.y;
	forma_test_capture_reset();
	forma_test_push_motion(900, 300);
	forma_test_push_wheel(0, 1, false);
	forma_window_render(window);
	cursor = 0;
	index = forma_test_expect("wheel", FORMA_EVENT_MOUSE_WHEEL, 0, &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 97; }
	if (g_capture.events[index].target_kind != FORMA_EVENT_TARGET_NONE) { forma_window_destroy(window); return 98; }
	if (fabsf(state->offset.y - offset_before) > EPS) { forma_window_destroy(window); return 99; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. overlay/popup: BLOCKED без hover и захвата ---------- */

static int test_overlay_blocking(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event overlay");
	if (!window) return 110;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *row = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!root || !scroller || !row || !spinner || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, spinner) ||
		!forma_widget_add(scroller, row)) {
		forma_window_destroy(window);
		return 111;
	}

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);

	/* Спиннер y 0..60; popup открывается вниз: top = 60 + offset 4 = 64,
	 * полоса 64..68 - padding popup без айтемов. Клик по спиннеру открывает. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);

	/* MOVE по зоне popup: target BLOCKED, hover гасится (LEAVE спиннера). */
	forma_test_capture_reset();
	forma_test_push_motion(400, 100);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(spinner), &cursor, &code) < 0) { forma_window_destroy(window); return 112; }
	int index = forma_test_expect("overlay", FORMA_EVENT_MOUSE_MOVE, 0, &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 113; }
	if (g_capture.events[index].target_kind != FORMA_EVENT_TARGET_BLOCKED) { forma_window_destroy(window); return 114; }
	if (g_capture.count != 2) { forma_window_destroy(window); return 115; }

	/* DOWN/UP по полосе popup без айтемов (y 66): BLOCKED, popup остаётся
	 * открыт, захвата нет. Motion синхронизирует nk-позицию с raw-точкой. */
	forma_test_capture_reset();
	forma_test_push_motion(400, 66);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 66, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 66, 1);
	forma_window_render(window);
	cursor = 0;
	forma_test_expect("overlay", FORMA_EVENT_MOUSE_MOVE, 0, &cursor, &code);
	index = forma_test_expect("overlay", FORMA_EVENT_MOUSE_DOWN, 0, &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 116; }
	if (g_capture.events[index].target_kind != FORMA_EVENT_TARGET_BLOCKED) { forma_window_destroy(window); return 117; }
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_UP, 0, &cursor, &code) < 0) { forma_window_destroy(window); return 118; }
	if (g_capture.count != 3) { forma_test_dump(); forma_window_destroy(window); return 119; }

	/* Клик по спиннеру закрывает popup (motion обязателен: nk держит позицию
	 * мыши от прошлого события, кнопка без motion кликает по старой точке). */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(spinner), &cursor, &code) < 0) { forma_window_destroy(window); return 120; }
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_ENTER, forma_test_id(row), &cursor, &code) < 0) { forma_window_destroy(window); return 121; }
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_MOVE, forma_test_id(row), &cursor, &code) < 0) { forma_window_destroy(window); return 122; }
	if (g_capture.count != 3) { forma_window_destroy(window); return 123; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. disabled: цель доставляется, захвата нет ---------- */

static int test_disabled_no_capture(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event disabled");
	if (!window) return 130;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root || !forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) {
		forma_window_destroy(window);
		return 131;
	}

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* MOVE над disabled: WIDGET-цель с enabled=false, hover ставится. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_test_push_motion(400, 90);
	forma_window_render(window);

	size_t cursor = 0;
	int index = forma_test_expect("disabled", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 132; }
	if (g_capture.events[index].target_enabled) { forma_window_destroy(window); return 133; }
	index = forma_test_expect("disabled", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 134; }
	if (g_capture.events[index].target_enabled) { forma_window_destroy(window); return 135; }
	if (forma_test_expect("disabled", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 136; }
	/* Захвата не было: уход с disabled даёт LEAVE и MOVE на row1, а не
	 * замороженные MOVE на row0. */
	if (forma_test_expect("disabled", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 137; }
	if (forma_test_expect("disabled", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 138; }
	if (forma_test_expect("disabled", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 139; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. detached/destroyed цель: LEAVE подавлен, callback мёртвого объекта не вызывается ---------- */

static void forma_test_delete_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	forma_widget_delete((FormaWidget *)userdata);
}

static int test_detached_deleted_target(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event detached");
	if (!window) return 150;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 151; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Hover на row0, затем detach без рендера: regions прошлого кадра
	 * указывают на скрытый виджет - провал к root. LEAVE detached-цели
	 * подавлен (callback скрытого объекта не вызывается): доставлены
	 * только ENTER root + MOVE root. */
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	if (!forma_widget_detach(rows[0])) { forma_window_destroy(window); return 152; }
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	int index = forma_test_expect("detached", FORMA_EVENT_MOUSE_MOVE, forma_test_id(root), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 154; }
	if (g_capture.count != 2 || forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 0) {
		forma_test_dump();
		forma_window_destroy(window);
		return 155;
	}

	/* Уничтожение из callback: DOWN-кадр удаляет row1 (on_click на
	 * is_mouse_pressed; same-frame UP не даёт клика, поэтому кадры разделены).
	 * После detach row0 кнопка row1 сместилась на y 0..60 - кликаем там.
	 * UP геометрический: захват умер вместе с row1. Следующий MOVE: capture
	 * снят, hover-цель мертва - LEAVE подавлен, доставлены ENTER root +
	 * MOVE root, без краша и без вызова callback мёртвого объекта. */
	forma_test_capture_reset();
	if (!forma_button_set_on_click(rows[1], forma_test_delete_click, rows[1])) { forma_window_destroy(window); return 156; }
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 0) { forma_window_destroy(window); return 157; }
	cursor = 0;
	index = forma_test_expect("deleted", FORMA_EVENT_MOUSE_MOVE, forma_test_id(root), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 158; }
	/* Первый event кадра - ENTER root, а не LEAVE прежней identity. */
	if (g_capture.count != 2 || g_capture.events[0].type != FORMA_EVENT_MOUSE_ENTER ||
		g_capture.events[0].target != forma_test_id(root)) { forma_window_destroy(window); return 159; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. ScreenManager: скрытие экрана молча гасит hover ---------- */

static int test_screen_manager_switch(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event screens");
	if (!window) return 170;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !screen_a || !screen_b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, screen_a) || !forma_widget_add(root, screen_b)) {
		forma_window_destroy(window);
		return 171;
	}
	FormaWidget *row_a = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *row_b = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!row_a || !row_b || !forma_widget_add(screen_a, row_a) || !forma_widget_add(screen_b, row_b)) {
		forma_window_destroy(window);
		return 172;
	}
	FormaScreenManager *manager = forma_screen_manager_create(window);
	if (!manager || !forma_screen_manager_register(manager, "a", screen_a) ||
		!forma_screen_manager_register(manager, "b", screen_b)) {
		forma_window_destroy(window);
		return 173;
	}

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("screens", FORMA_EVENT_MOUSE_ENTER, forma_test_id(row_a), &cursor, &code) < 0) { forma_window_destroy(window); return 174; }

	/* Переключение экрана без рендера: hover-цель скрыта. Следующий MOVE -
	 * провал к root по regions прошлого кадра; LEAVE скрытой цели подавлен
	 * (callback скрытого объекта не вызывается), перенаправления на row_b
	 * нет (его регионов в snapshot нет). */
	if (!forma_screen_manager_switch(manager, "b")) { forma_window_destroy(window); return 175; }
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("screens", FORMA_EVENT_MOUSE_MOVE, forma_test_id(root), &cursor, &code) < 0) { forma_window_destroy(window); return 177; }
	if (forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 0) { forma_window_destroy(window); return 176; }
	if (forma_test_find(FORMA_EVENT_MOUSE_ENTER, forma_test_id(row_b), 0) >= 0) {
		/* row_b ещё не в snapshot регионов прошлого кадра. */
		forma_window_destroy(window);
		return 178;
	}

	/* После рендера кадра b регионы обновились: движение даёт ENTER row_b
	 * (row_b занимает y 0..60 как первый ребёнок экрана). */
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("screens", FORMA_EVENT_MOUSE_LEAVE, forma_test_id(root), &cursor, &code) < 0) { forma_window_destroy(window); return 179; }
	if (forma_test_expect("screens", FORMA_EVENT_MOUSE_ENTER, forma_test_id(row_b), &cursor, &code) < 0) { forma_window_destroy(window); return 180; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. callback уничтожает захваченную цель: сброс capture ---------- */

static void forma_test_self_delete(FormaWidget *widget, void *userdata) {
	(void)userdata;
	forma_widget_delete(widget);
}

static int test_callback_mutation_capture(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event capture-mutate");
	if (!window) return 190;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root || !forma_button_set_on_click(rows[0], forma_test_self_delete, NULL)) {
		forma_window_destroy(window);
		return 191;
	}

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Кадр 1: DOWN на row0 -> capture; traversal удаляет row0 (deferred),
	 * commit в конце кадра. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);

	/* Кадр 3: drag-move по месту удалённой кнопки. row1 сместился на y 0..60,
	 * поэтому точка (400,90) - root. capture снят, MOVE не остаётся
	 * замороженным на row0; LEAVE удалённой цели подавлен. */
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("mutate", FORMA_EVENT_MOUSE_MOVE, forma_test_id(root), &cursor, &code) < 0) { forma_window_destroy(window); return 193; }
	if (g_capture.count != 2 || forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 0) {
		forma_test_dump();
		forma_window_destroy(window);
		return 192;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. OOM: неполный batch не доставляется, состояние сбрасывается ---------- */

static void *forma_test_oom_alloc(void *old_ptr, size_t size) {
	if (size > 64 * sizeof(FormaRawEvent)) return NULL;
	return realloc(old_ptr, size);
}

static int test_incomplete_batch_oom(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event oom");
	if (!window) return 210;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 211; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Hover на row0. */
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("oom", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 212; }

	/* OOM-кадр: 65 значимых событий, рост 64 -> 128 отклонён хуком. */
	forma_platform_raw_event_alloc_hook = forma_test_oom_alloc;
	forma_test_capture_reset();
	for (int i = 0; i < 33; i++) {
		forma_test_push_button(SDL_BUTTON_LEFT, true, 1, 1, 1);
		if (i < 32) forma_test_push_motion(2 + i, 3);
	}
	forma_window_render(window);
	FormaRawEventBatch batch = forma_platform_raw_events(window->platform);
	if (batch.complete || batch.count == 0) { forma_platform_raw_event_alloc_hook = NULL; forma_window_destroy(window); return 213; }
	if (g_capture.count != 0) { forma_platform_raw_event_alloc_hook = NULL; forma_window_destroy(window); return 214; }

	/* Восстановление: hover сброшен тихо (без LEAVE), следующий кадр живёт. */
	forma_platform_raw_event_alloc_hook = NULL;
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	batch = forma_platform_raw_events(window->platform);
	if (!batch.complete) { forma_window_destroy(window); return 215; }
	cursor = 0;
	int index = forma_test_expect("oom", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[1]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 216; }
	if (forma_test_find(FORMA_EVENT_MOUSE_LEAVE, 0, 0) >= 0 || forma_test_find(FORMA_EVENT_MOUSE_LEAVE, forma_test_id(rows[0]), 0) >= 0) {
		forma_window_destroy(window);
		return 217;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. потеря фокуса окна: FOCUS, затем производный LEAVE ---------- */

static int test_window_focus_lost(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event focus");
	if (!window) return 230;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 231; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Hover и capture на row0. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("focus", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 232; }

	/* Фокус потерян: WINDOW_FOCUS, затем производный LEAVE; capture снят. */
	forma_test_capture_reset();
	forma_test_push_focus(false);
	forma_window_render(window);
	if (g_capture.count != 2 ||
		g_capture.events[0].type != FORMA_EVENT_WINDOW_FOCUS ||
		g_capture.events[0].as.window_focus.gained ||
		g_capture.events[1].type != FORMA_EVENT_MOUSE_LEAVE ||
		g_capture.events[1].target != forma_test_id(rows[0])) { forma_window_destroy(window); return 233; }

	/* MOVE после потери фокуса: capture не застрял на row0. */
	forma_test_capture_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("focus", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 234; }
	if (forma_test_expect("focus", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[1]), &cursor, &code) < 0) { forma_window_destroy(window); return 235; }

	/* Возврат фокуса: window-level уведомление. */
	forma_test_capture_reset();
	forma_test_push_focus(true);
	forma_window_render(window);
	if (g_capture.count != 1 || g_capture.events[0].type != FORMA_EVENT_WINDOW_FOCUS ||
		!g_capture.events[0].as.window_focus.gained) { forma_window_destroy(window); return 236; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. уничтожение окна: очистка без краша ---------- */

static int test_window_destroy_clean(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event destroy");
	if (!window) return 250;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 251; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	if (forma_test_expect("destroy", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 252; }

	/* Уничтожение с активным hover и sink: состояний-указателей нет, очистка
	 * тривиальна; повторное создание подтверждает остановку/старт runtime. */
	forma_window_destroy(window);

	window = forma_test_window("FormaGUI event destroy 2");
	if (!window) return 253;
	FormaWidget *rows2[1] = {0};
	if (!forma_test_rows(window, rows2, 1)) { forma_window_destroy(window); return 254; }
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 16. отсутствие дублей: одно raw-событие - одно FormaEvent ---------- */

static int test_no_duplicates(void) {
	FormaWindow *window = forma_test_window("FormaGUI event once");
	if (!window) return 270;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 271; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_test_push_key(SDLK_Q, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_Q, SDL_KMOD_NONE, false, false);
	forma_test_push_wheel(0, -1, false);
	forma_window_render(window);

	/* Точная последовательность: 6 raw -> 7 событий (+производный ENTER). */
	const FormaEventType expected_types[] = {
		FORMA_EVENT_MOUSE_ENTER, FORMA_EVENT_MOUSE_MOVE,
		FORMA_EVENT_MOUSE_DOWN, FORMA_EVENT_MOUSE_UP,
		FORMA_EVENT_KEY_DOWN, FORMA_EVENT_KEY_UP,
		FORMA_EVENT_MOUSE_WHEEL
	};
	if (g_capture.count != sizeof(expected_types) / sizeof(expected_types[0])) {
		fprintf(stderr, "no_duplicates: count=%zu\n", g_capture.count);
		forma_window_destroy(window);
		return 272;
	}
	for (size_t i = 0; i < sizeof(expected_types) / sizeof(expected_types[0]); i++) {
		if (g_capture.events[i].type != expected_types[i]) {
			fprintf(stderr, "no_duplicates: позиция %zu: type=%d, ожидалось %d\n", i, (int)g_capture.events[i].type, (int)expected_types[i]);
			forma_window_destroy(window);
			return 273;
		}
	}
	/* Wheel - ровно один; MOVE - ровно один. */
	if (forma_test_count_type(FORMA_EVENT_MOUSE_WHEEL) != 1 || forma_test_count_type(FORMA_EVENT_MOUSE_MOVE) != 1) {
		forma_window_destroy(window);
		return 274;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 17. совместимость: sink не мешает семантическим callbacks ---------- */

static void forma_test_click_counter(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static int test_nuklear_compat(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event compat");
	if (!window) return 290;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	int clicks = 0;
	if (!root || !forma_button_set_on_click(rows[0], forma_test_click_counter, &clicks)) {
		forma_window_destroy(window);
		return 291;
	}

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);

	/* Nuklear-семантика не пострадала, события параллельно доставлены. */
	if (clicks != 1) { forma_window_destroy(window); return 292; }
	size_t cursor = 0;
	if (forma_test_expect("compat", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 293; }
	if (forma_test_expect("compat", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 294; }

	/* Прокрутка scrollable-контейнера и текстовый ввод также живут: wheel
	 * применяется routing'ом (test_wheel_notification), input - Nuklear'ом
	 * (регрессия test_hit_testing). Здесь достаточно отсутствия краша. */
	forma_window_destroy(window);
	return 0;
}

/* ---------- 18. несколько кнопок мыши: независимые захваты ---------- */

static int test_multi_button_capture(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI event multibutton");
	if (!window) return 310;
	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_test_rows(window, rows, 2);
	if (!root) { forma_window_destroy(window); return 311; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);
	forma_test_capture_reset();

	/* Захват обеих кнопок на row0, затем уход на row1 без отпускания. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(SDL_BUTTON_RIGHT, true, 400, 30, 1);
	forma_test_push_motion(400, 90);
	forma_window_render(window);

	size_t cursor = 0;
	int index = forma_test_expect("multi", FORMA_EVENT_MOUSE_ENTER, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0) { forma_window_destroy(window); return 312; }
	if (forma_test_expect("multi", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 313; }
	index = forma_test_expect("multi", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0 || g_capture.events[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 314; }
	index = forma_test_expect("multi", FORMA_EVENT_MOUSE_DOWN, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0 || g_capture.events[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) {
		forma_test_dump();
		forma_window_destroy(window);
		return 315;
	}
	/* MOVE за пределами исходного виджета: заморожены на row0. */
	if (forma_test_expect("multi", FORMA_EVENT_MOUSE_MOVE, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 316; }
	/* Перемещение 60 px превышает порог для обеих кнопок: DRAG_START
	 * каждой в порядке слотов (LEFT раньше RIGHT). */
	if (forma_test_expect("multi", FORMA_EVENT_DRAG_START, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 322; }
	if (g_capture.events[cursor - 1].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 323; }
	if (forma_test_expect("multi", FORMA_EVENT_DRAG_START, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 324; }
	if (g_capture.events[cursor - 1].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) { forma_window_destroy(window); return 325; }
	if (g_capture.count != 7) { forma_test_dump(); forma_window_destroy(window); return 317; }

	/* Отпускание правой над row1: DRAG_END и UP доставлены владельцу
	 * захвата row0 (геометрически была бы row1). Захват левой не сброшен. */
	forma_test_capture_reset();
	forma_test_push_button(SDL_BUTTON_RIGHT, false, 400, 90, 1);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("multi", FORMA_EVENT_DRAG_END, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 326; }
	if (g_capture.events[cursor - 1].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) { forma_window_destroy(window); return 327; }
	index = forma_test_expect("multi", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0 || g_capture.events[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) { forma_window_destroy(window); return 318; }
	if (g_capture.count != 2) { forma_window_destroy(window); return 319; }

	/* Отпускание левой над row1: DRAG_END и UP владельцу row0. */
	forma_test_capture_reset();
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400, 90, 1);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("multi", FORMA_EVENT_DRAG_END, forma_test_id(rows[0]), &cursor, &code) < 0) { forma_window_destroy(window); return 328; }
	if (g_capture.events[cursor - 1].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 329; }
	index = forma_test_expect("multi", FORMA_EVENT_MOUSE_UP, forma_test_id(rows[0]), &cursor, &code);
	if (index < 0 || g_capture.events[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 320; }
	if (g_capture.count != 2) { forma_window_destroy(window); return 321; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_event_core(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_event_order_fifo())) { fprintf(stderr, "test_event_order_fifo: FAIL %d\n", code); return code; }
	printf("OK FIFO: mixed mouse/key/wheel order, wheel target = hover\n");
	if ((code = test_down_up_same_frame())) { fprintf(stderr, "test_down_up_same_frame: FAIL %d\n", code); return code; }
	printf("OK DOWN+UP in one frame delivered with exact fields\n");
	if ((code = test_drag_capture())) { fprintf(stderr, "test_drag_capture: FAIL %d\n", code); return code; }
	printf("OK drag capture: MOVE follow capture target, UP to capture owner, release restores\n");
	if ((code = test_key_down_up_same_frame())) { fprintf(stderr, "test_key_down_up_same_frame: FAIL %d\n", code); return code; }
	printf("OK KEY_DOWN+KEY_UP same frame, window-level with keycode/scancode/mods\n");
	if ((code = test_hover_enter_leave())) { fprintf(stderr, "test_hover_enter_leave: FAIL %d\n", code); return code; }
	printf("OK hover: first enter, leave/enter on switch, leave on window exit\n");
	if ((code = test_double_click())) { fprintf(stderr, "test_double_click: FAIL %d\n", code); return code; }
	printf("OK double-click derived from SDL clicks counter, once after DOWN\n");
	if ((code = test_wheel_notification())) { fprintf(stderr, "test_wheel_notification: FAIL %d\n", code); return code; }
	printf("OK wheel notification: target=hover, routing applies exactly one step\n");
	/* Реальная мышь может перебивать инъекцию hover-состояния (ambient-класс,
	 * см. test_dialog_modality retry): до трёх попыток, устойчивый дефект
	 * падает на каждой. */
	{ int attempts = 0;
	  do { code = test_overlay_blocking(); } while (code && ++attempts < 3);
	  if (code) { fprintf(stderr, "test_overlay_blocking: FAIL %d (after %d attempts)\n", code, attempts + 1); return code; } }
	printf("OK overlay popup: BLOCKED targets, no hover, no capture\n");
	if ((code = test_disabled_no_capture())) { fprintf(stderr, "test_disabled_no_capture: FAIL %d\n", code); return code; }
	printf("OK disabled: WIDGET target with enabled=false, no capture\n");
	if ((code = test_detached_deleted_target())) { fprintf(stderr, "test_detached_deleted_target: FAIL %d\n", code); return code; }
	printf("OK detached/deleted: LEAVE suppressed for dead targets, no callback, no redirect\n");
	if ((code = test_screen_manager_switch())) { fprintf(stderr, "test_screen_manager_switch: FAIL %d\n", code); return code; }
	printf("OK ScreenManager switch: hidden hover cleared silently\n");
	if ((code = test_callback_mutation_capture())) { fprintf(stderr, "test_callback_mutation_capture: FAIL %d\n", code); return code; }
	printf("OK callback deletes captured target: capture reset, no UAF\n");
	if ((code = test_incomplete_batch_oom())) { fprintf(stderr, "test_incomplete_batch_oom: FAIL %d\n", code); return code; }
	printf("OK OOM: no delivery, silent state reset, clean recovery\n");
	if ((code = test_window_focus_lost())) { fprintf(stderr, "test_window_focus_lost: FAIL %d\n", code); return code; }
	printf("OK window focus lost: FOCUS event, derived LEAVE, capture cleared\n");
	if ((code = test_window_destroy_clean())) { fprintf(stderr, "test_window_destroy_clean: FAIL %d\n", code); return code; }
	printf("OK window destroy with active hover/sink, runtime restart\n");
	if ((code = test_no_duplicates())) { fprintf(stderr, "test_no_duplicates: FAIL %d\n", code); return code; }
	printf("OK no duplicates: 6 raw events -> 7 FormaEvents (single dispatch)\n");
	if ((code = test_nuklear_compat())) { fprintf(stderr, "test_nuklear_compat: FAIL %d\n", code); return code; }
	printf("OK Nuklear compat: on_click works with active sink\n");
	if ((code = test_multi_button_capture())) { fprintf(stderr, "test_multi_button_capture: FAIL %d\n", code); return code; }
	printf("OK multi-button: independent captures, UP to owner, release keeps other capture\n");

	printf("test_event_core: OK\n");
	return 0;
}
