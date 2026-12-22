#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Этап 5: drag-события (DRAG_START / DRAG_MOVE / DRAG_END).
 *
 * Машина состояний per-button: MOUSE_DOWN на enabled-виджете удерживает
 * потенциальное начало drag; движение, превышающее FORMA_EVENT_DRAG_THRESHOLD
 * от точки нажатия (евклидово, logical space, строгое), порождает DRAG_START
 * один раз; дальнейшие MOVE - DRAG_MOVE; отпускание кнопки - DRAG_END раньше
 * MOUSE_UP тому же владельцу. Курсор вне виджета и над overlay drag не
 * прерывают; отключение/удаление владельца отменяет drag без callback;
 * потеря фокуса сбрасывает состояние; кнопки независимы.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render). Приёмники - стековые массивы копий; heap на событие
 * отсутствует.
 */

/* ---------- recorder подписок ---------- */

#define FORMA_TEST_CALLS_MAX 256

typedef struct {
	FormaEvent event;
	void *userdata;
} CallRecord;

static CallRecord g_calls[FORMA_TEST_CALLS_MAX];
static size_t g_call_count;

static void forma_test_record_cb(FormaEvent *event, void *userdata) {
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static void forma_test_calls_reset(void) { g_call_count = 0; }

static size_t forma_test_calls_for(const FormaWidget *widget, FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == type && g_calls[i].event.target == widget) count++;
	return count;
}

/* Удаление виджета из callback (deferred): spec хранит жертву и флаг. */
typedef struct {
	FormaWidget *victim;
	bool done;
} DeleteSpec;

static void forma_test_delete_spec_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	DeleteSpec *spec = userdata;
	if (!spec->done && spec->victim) {
		spec->done = true;
		forma_widget_delete(spec->victim);
	}
}

/* Отписка другой подписки из callback. */
static FormaSubscription g_sub_to_off;
static void forma_test_off_other_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	if (g_sub_to_off) {
		forma_widget_off((FormaWidget *)event->target, g_sub_to_off);
		g_sub_to_off = 0;
	}
}

static bool forma_test_subscribe_drag(FormaWidget *widget) {
	return forma_widget_on(widget, FORMA_EVENT_DRAG_START, forma_test_record_cb, (void *)1) &&
		forma_widget_on(widget, FORMA_EVENT_DRAG_MOVE, forma_test_record_cb, (void *)2) &&
		forma_widget_on(widget, FORMA_EVENT_DRAG_END, forma_test_record_cb, (void *)3);
}

/* ---------- sink: все события кадра в порядке обработки ---------- */

#define FORMA_TEST_CAPTURE_MAX 512

static FormaEvent g_capture[FORMA_TEST_CAPTURE_MAX];
static size_t g_capture_count;

static void forma_test_sink(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (g_capture_count < FORMA_TEST_CAPTURE_MAX) g_capture[g_capture_count++] = *event;
}

static void forma_test_sink_reset(void) { g_capture_count = 0; }

static size_t forma_test_count_type(FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == type) count++;
	return count;
}

/* Следующее событие type с target (NULL соответствует NONE/BLOCKED). */
static int forma_test_expect(const char *context, FormaEventType type, const FormaWidget *target,
	size_t *cursor, int *code) {
	for (size_t i = *cursor; i < g_capture_count; i++) {
		if (g_capture[i].type != type || g_capture[i].target != target) continue;
		*cursor = i + 1;
		*code = 0;
		return (int)i;
	}
	fprintf(stderr, "%s: не найдено type=%d target=%p после позиции %zu из %zu\n",
		context, (int)type, (const void *)target, *cursor, g_capture_count);
	*code = 1;
	return -1;
}

/* ---------- инъекция SDL-событий ---------- */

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

static void forma_test_push_wheel(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

/* ---------- фикстуры ---------- */

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	/* Окно за пределами экрана: живой курсор пользователя не может его
	 * пересечь, поэтому ambient-события реального ввода (motion/click)
	 * не попадают в sink и не ломают строгие проверки количества кадра.
	 * Синтетический ввод теста идёт через SDL_PushEvent и не зависит от
	 * экранных координат окна. Runtime допускает единственное окно, поэтому
	 * первый дескриптор SDL принадлежит этому окну. */
	{
		int count = 0;
		SDL_Window **windows = SDL_GetWindows(&count);
		if (!windows || count < 1) {
			SDL_free(windows);
			forma_window_destroy(window);
			return NULL;
		}
		SDL_SetWindowPosition(windows[0], -32000, -32000);
		SDL_free(windows);
	}
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Стакан кнопок: row0 y 0..60, row1 y 60..120. */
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

/* ---------- 1. DOWN -> UP без движения: drag отсутствует ---------- */

static int test_press_release_no_drag(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag no-motion");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 3; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. движение меньше порога: drag отсутствует ---------- */

static int test_below_threshold(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag subthreshold");
	if (!window) return 10;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 11; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 12; }

	/* dist 2.24 (<4) и 3.16 (<4): порог не превышен ни разу. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(402, 31);
	forma_window_render(window);
	forma_test_push_motion(403, 32);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 403, 32);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 13; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. пересечение порога: ровно один DRAG_START ---------- */

static int test_threshold_single_start(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag start");
	if (!window) return 20;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 22; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 23; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 1) { forma_window_destroy(window); return 24; }

	/* Поля START: точка нажатия, текущий курсор, нулевое last. */
	const FormaEvent *start = NULL;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == FORMA_EVENT_DRAG_START) start = &g_calls[i].event;
	if (!start ||
		start->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT ||
		start->as.drag.x != 410.0f || start->as.drag.y != 30.0f ||
		start->as.drag.start_x != 400.0f || start->as.drag.start_y != 30.0f ||
		start->as.drag.dx != 10.0f || start->as.drag.dy != 0.0f ||
		start->as.drag.last_dx != 0.0f || start->as.drag.last_dy != 0.0f ||
		start->target != rows[0] || !start->target_enabled) { forma_window_destroy(window); return 25; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. движение после начала: DRAG_MOVE с дельтами ---------- */

static int test_move_after_start(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag move");
	if (!window) return 30;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 32; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	forma_test_push_motion(421, 32);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 2) { forma_window_destroy(window); return 33; }

	/* Второй MOVE: dx=20, last=(10,0); третий: dx=21,dy=2, last=(1,2). */
	const FormaEvent *move1 = NULL;
	const FormaEvent *move2 = NULL;
	for (size_t i = 0; i < g_call_count; i++) {
		if (g_calls[i].event.type != FORMA_EVENT_DRAG_MOVE) continue;
		if (!move1) move1 = &g_calls[i].event;
		else move2 = &g_calls[i].event;
	}
	if (!move1 || !move2 ||
		move1->as.drag.x != 420.0f || move1->as.drag.dx != 20.0f || move1->as.drag.dy != 0.0f ||
		move1->as.drag.last_dx != 10.0f || move1->as.drag.last_dy != 0.0f ||
		move2->as.drag.x != 421.0f || move2->as.drag.y != 32.0f ||
		move2->as.drag.dx != 21.0f || move2->as.drag.dy != 2.0f ||
		move2->as.drag.last_dx != 1.0f || move2->as.drag.last_dy != 2.0f) { forma_window_destroy(window); return 34; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. отпускание: один DRAG_END раньше MOUSE_UP ---------- */

static int test_drag_end_on_release(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag end");
	if (!window) return 40;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 41; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 42; }

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_sink_reset();
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 412, 31);
	forma_window_render(window);

	/* Порядок: DRAG_END, затем MOUSE_UP; оба владельцу захвата. */
	size_t cursor = 0;
	int code;
	if (forma_test_expect("end", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 43; }
	if (forma_test_expect("end", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 44; }
	if (g_capture_count != 2 || forma_test_count_type(FORMA_EVENT_DRAG_END) != 1) { forma_window_destroy(window); return 45; }

	/* Поля END: курсор в точке UP, last - от последнего MOVE (410,30). */
	const FormaEvent *end = NULL;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == FORMA_EVENT_DRAG_END) end = &g_calls[i].event;
	if (!end ||
		end->as.drag.x != 412.0f || end->as.drag.y != 31.0f ||
		end->as.drag.dx != 12.0f || end->as.drag.dy != 1.0f ||
		end->as.drag.last_dx != 2.0f || end->as.drag.last_dy != 1.0f ||
		end->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 46; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. отпускание вне виджета: END и UP владельцу ---------- */

static int test_release_outside(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag outside");
	if (!window) return 50;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(400, 300);
	forma_window_render(window);
	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 300);
	forma_window_render(window);

	size_t cursor = 0;
	int code;
	if (forma_test_expect("outside", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 52; }
	if (forma_test_expect("outside", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 53; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 54; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. перетаскивание через другой виджет: hover заморожен ---------- */

static int test_drag_across_widget(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag across");
	if (!window) return 60;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 61; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_sink_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);

	/* Курсор над row1, но drag принадлежит row0: MOVE и START - row0,
	 * ENTER row1 не порождается (hover заморожен). */
	size_t cursor = 0;
	int code;
	if (forma_test_expect("across", FORMA_EVENT_MOUSE_MOVE, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 62; }
	if (forma_test_expect("across", FORMA_EVENT_DRAG_START, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 63; }
	if (g_capture_count != 2 || forma_test_count_type(FORMA_EVENT_MOUSE_ENTER) != 0) { forma_window_destroy(window); return 64; }

	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("across", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 65; }
	if (forma_test_expect("across", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 66; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 67; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. перетаскивание через overlay: drag не прерывается ---------- */

static int test_drag_through_overlay(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag overlay");
	if (!window) return 70;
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
	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *row = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!root || !scroller || !spinner || !row || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, spinner) ||
		!forma_widget_add(scroller, row)) { forma_window_destroy(window); return 71; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	/* Клик по спиннеру открывает popup (полоса y 64..68 - BLOCKED). */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	/* Захват спиннера и drag сквозь зону popup: MOVE/DRAG_* идут спиннеру,
	 * а не BLOCKED; завершение - там же. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_sink_reset();

	forma_test_push_motion(400, 66);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_MOVE, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 72; }
	if (forma_test_expect("overlay", FORMA_EVENT_DRAG_START, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 73; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 74; }

	forma_test_sink_reset();
	forma_test_push_motion(400, 70);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_MOVE, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 75; }
	if (forma_test_expect("overlay", FORMA_EVENT_DRAG_MOVE, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 76; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 77; }

	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 70);
	forma_window_render(window);
	cursor = 0;
	if (forma_test_expect("overlay", FORMA_EVENT_DRAG_END, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 78; }
	if (forma_test_expect("overlay", FORMA_EVENT_MOUSE_UP, spinner, &cursor, &code) < 0) { forma_window_destroy(window); return 79; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 80; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. удаление виджета во время DRAG_START ---------- */

static int test_delete_during_drag_start(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag del-start");
	if (!window) return 90;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 91; }

	forma_window_render(window);
	DeleteSpec spec = {.victim = rows[0], .done = false};
	if (!forma_widget_on(rows[0], FORMA_EVENT_DRAG_START, forma_test_delete_spec_cb, &spec)) { forma_window_destroy(window); return 92; }
	FormaObjectId victim = forma_object_id(&rows[0]->object);

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 93; }
	if (forma_window_widget_valid(window, victim)) { forma_window_destroy(window); return 94; }

	/* UP после смерти владельца: геометрический UP, никакого DRAG_END. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 300);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 95; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. удаление другого виджета во время DRAG_MOVE ---------- */

static int test_delete_other_during_drag_move(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag del-move");
	if (!window) return 100;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 101; }

	forma_window_render(window);
	DeleteSpec spec = {.victim = rows[1], .done = false};
	if (!forma_widget_on(rows[0], FORMA_EVENT_DRAG_MOVE, forma_test_delete_spec_cb, &spec) ||
		!forma_widget_on(rows[0], FORMA_EVENT_DRAG_END, forma_test_record_cb, (void *)3)) { forma_window_destroy(window); return 102; }
	FormaObjectId victim = forma_object_id(&rows[1]->object);

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);

	/* MOVE удалил row1: row1 мёртв, row0 жив и drag продолжается. */
	if (forma_window_widget_valid(window, victim)) { forma_window_destroy(window); return 103; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 1) { forma_window_destroy(window); return 104; }

	forma_test_push_motion(430, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 430, 30);
	forma_window_render(window);

	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 2 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 1) { forma_window_destroy(window); return 105; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. потеря фокуса во время drag ---------- */

static int test_focus_loss_cancels_drag(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag focus");
	if (!window) return 110;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 111; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 112; }

	/* Потеря фокуса: WINDOW_FOCUS, производный LEAVE, drag сброшен. */
	forma_test_sink_reset();
	forma_test_push_focus(false);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_WINDOW_FOCUS) != 1 ||
		forma_test_count_type(FORMA_EVENT_MOUSE_LEAVE) != 1 ||
		forma_test_count_type(FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 113; }

	/* UP без захвата: геометрический UP, без DRAG_END. */
	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 410, 30);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_MOUSE_UP) != 1 ||
		forma_test_count_type(FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 114; }

	/* MOVE после потери фокуса: hover геометрический, захвата нет. */
	forma_test_sink_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	if (forma_test_expect("focus", FORMA_EVENT_MOUSE_ENTER, rows[1], &cursor, &code) < 0) { forma_window_destroy(window); return 115; }
	if (forma_test_expect("focus", FORMA_EVENT_MOUSE_MOVE, rows[1], &cursor, &code) < 0) { forma_window_destroy(window); return 116; }
	if (forma_test_count_type(FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 117; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. независимые drags трёх кнопок ---------- */

static int test_multi_button_independent_drags(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag multibutton");
	if (!window) return 120;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 121; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	/* Захват LEFT, MIDDLE, RIGHT на row0. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_MIDDLE, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	forma_test_sink_reset();

	/* Порог превышен для всех: DRAG_START в порядке слотов L, M, R. */
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	int index = forma_test_expect("multi", FORMA_EVENT_DRAG_START, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 122; }
	index = forma_test_expect("multi", FORMA_EVENT_DRAG_START, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_MIDDLE) { forma_window_destroy(window); return 123; }
	index = forma_test_expect("multi", FORMA_EVENT_DRAG_START, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) { forma_window_destroy(window); return 124; }
	if (g_capture_count != 4) { forma_window_destroy(window); return 125; } /* MOVE + 3 START */

	/* Отпускание MIDDLE: свой DRAG_END и UP; L/R продолжаются. */
	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_MIDDLE, false, 412, 30);
	forma_window_render(window);
	cursor = 0;
	index = forma_test_expect("multi", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_MIDDLE) { forma_window_destroy(window); return 126; }
	index = forma_test_expect("multi", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_MIDDLE) { forma_window_destroy(window); return 127; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 128; }

	/* Движение: DRAG_MOVE только для L и R. */
	forma_test_sink_reset();
	forma_test_push_motion(414, 30);
	forma_window_render(window);
	int moves_left = 0;
	int moves_right = 0;
	int moves_middle = 0;
	for (size_t i = 0; i < g_capture_count; i++) {
		if (g_capture[i].type != FORMA_EVENT_DRAG_MOVE) continue;
		if (g_capture[i].as.drag.button == FORMA_EVENT_MOUSE_BUTTON_LEFT) moves_left++;
		if (g_capture[i].as.drag.button == FORMA_EVENT_MOUSE_BUTTON_MIDDLE) moves_middle++;
		if (g_capture[i].as.drag.button == FORMA_EVENT_MOUSE_BUTTON_RIGHT) moves_right++;
	}
	if (moves_left != 1 || moves_middle != 0 || moves_right != 1 || g_capture_count != 3) { forma_window_destroy(window); return 129; }

	/* Отпускание LEFT, затем RIGHT: каждый завершает только свой drag. */
	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 414, 30);
	forma_window_render(window);
	cursor = 0;
	index = forma_test_expect("multi", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) { forma_window_destroy(window); return 130; }
	if (forma_test_expect("multi", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 131; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 132; }

	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, false, 414, 30);
	forma_window_render(window);
	cursor = 0;
	index = forma_test_expect("multi", FORMA_EVENT_DRAG_END, rows[0], &cursor, &code);
	if (index < 0 || g_capture[index].as.drag.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) { forma_window_destroy(window); return 133; }
	if (forma_test_expect("multi", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code) < 0) { forma_window_destroy(window); return 134; }
	if (g_capture_count != 2) { forma_window_destroy(window); return 135; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. disabled-виджет: drag не начинается и отменяется ---------- */

static int test_disabled_widget(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag disabled");
	if (!window) return 140;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 141; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();
	/* Сброс рекордера подписок: без него в счётчики этого раздела попадают
	 * события прошлых разделов, адрес виджетов которых совпал с rows[0]
	 * после переиспользования памяти (ASLR делает совпадение нестабильным). */
	forma_test_calls_reset();
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 142; }

	/* Disabled до нажатия: DOWN не захватывает, drag нет. */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 143; }
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 410, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 144; }

	/* Отключение в середине drag: активный drag отменяется без DRAG_END,
	 * UP доставляется владельцу (enabled=false). */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(false)))) { forma_window_destroy(window); return 145; }
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 146; }

	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 147; }
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 420, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 148; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. detached-виджет: захват снимается, drag отменяется ---------- */

static int test_detached_widget(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag detached");
	if (!window) return 150;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 151; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 152; }

	/* Detach в середине drag: захват снят, drag отменён, событий drag нет. */
	if (!forma_widget_detach(rows[0])) { forma_window_destroy(window); return 153; }
	forma_test_push_motion(430, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 430, 30);
	forma_window_render(window);
	if (forma_test_count_type(FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_count_type(FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 154; }
	if (forma_test_count_type(FORMA_EVENT_MOUSE_UP) != 1) { forma_window_destroy(window); return 155; }

	/* Detached до нажатия: DOWN проваливается сквозь row1 к нижележащему
	 * (drag возможен у подлежащего виджета), но сама row1 событий не
	 * получает вовсе. (В part 1 UP законно ушёл row1: detach row0
	 * рефлоуит стакан.) */
	forma_test_sink_reset();
	if (!forma_widget_attach(rows[0]) || !forma_widget_detach(rows[1])) { forma_window_destroy(window); return 156; }
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 90);
	forma_window_render(window);
	forma_test_push_motion(460, 90);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 460, 90);
	forma_window_render(window);
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].target == rows[1]) { forma_window_destroy(window); return 157; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. отписка во время DRAG_MOVE ---------- */

static int test_unsubscribe_during_drag_move(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag unsub");
	if (!window) return 160;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 161; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_DRAG_MOVE, forma_test_off_other_cb, (void *)1)) { forma_window_destroy(window); return 162; }
	FormaSubscription sub_b = forma_widget_on(rows[0], FORMA_EVENT_DRAG_MOVE, forma_test_record_cb, (void *)2);
	if (!sub_b) { forma_window_destroy(window); return 163; }
	g_sub_to_off = sub_b;
	/* Абсолютные счётчики ниже требуют чистого рекордера: события прошлых
	 * разделов с переиспользованным адресом rows[0] иначе завышают их. */
	forma_test_calls_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);

	/* Первый MOVE (кадр 420): A вызван и отписал B; B пропущен уже в этом
	 * событии. */
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 1) { forma_window_destroy(window); return 164; }
	size_t calls_before = g_call_count;

	forma_test_push_motion(430, 30);
	forma_window_render(window);

	/* Второй MOVE: только A. */
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 2) { forma_window_destroy(window); return 165; }
	bool b_called = false;
	for (size_t i = calls_before; i < g_call_count; i++)
		if (g_calls[i].userdata == (void *)2) b_called = true;
	if (b_called) { forma_window_destroy(window); return 166; }

	/* Повторная отписка B после кадра: false (удалена sweep'ом). */
	if (forma_widget_off(rows[0], sub_b)) { forma_window_destroy(window); return 167; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 16. координаты и дельты полного жеста ---------- */

static int test_coordinates_and_deltas(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag fields");
	if (!window) return 170;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 171; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 172; }

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(415, 33);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 418, 31);
	forma_window_render(window);

	const FormaEvent *start = NULL;
	const FormaEvent *move = NULL;
	const FormaEvent *end = NULL;
	for (size_t i = 0; i < g_call_count; i++) {
		switch (g_calls[i].event.type) {
			case FORMA_EVENT_DRAG_START: start = &g_calls[i].event; break;
			case FORMA_EVENT_DRAG_MOVE: move = &g_calls[i].event; break;
			case FORMA_EVENT_DRAG_END: end = &g_calls[i].event; break;
			default: break;
		}
	}
	if (!start || !move || !end) { forma_window_destroy(window); return 173; }

	/* START: (410,30), start (400,30), d=(10,0), last=(0,0). */
	if (start->as.drag.x != 410.0f || start->as.drag.y != 30.0f ||
		start->as.drag.start_x != 400.0f || start->as.drag.start_y != 30.0f ||
		start->as.drag.dx != 10.0f || start->as.drag.dy != 0.0f ||
		start->as.drag.last_dx != 0.0f || start->as.drag.last_dy != 0.0f) { forma_window_destroy(window); return 174; }
	/* MOVE: (415,33), d=(15,3), last=(5,3). */
	if (move->as.drag.x != 415.0f || move->as.drag.y != 33.0f ||
		move->as.drag.dx != 15.0f || move->as.drag.dy != 3.0f ||
		move->as.drag.last_dx != 5.0f || move->as.drag.last_dy != 3.0f) { forma_window_destroy(window); return 175; }
	/* END: (418,31), d=(18,1), last=(3,-2). */
	if (end->as.drag.x != 418.0f || end->as.drag.y != 31.0f ||
		end->as.drag.dx != 18.0f || end->as.drag.dy != 1.0f ||
		end->as.drag.last_dx != 3.0f || end->as.drag.last_dy != -2.0f) { forma_window_destroy(window); return 176; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 17. порог в logical space: граница и дробные шаги ---------- */

static int test_threshold_logical_boundary(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag threshold");
	if (!window) return 180;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 181; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 182; }
	forma_test_calls_reset();

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);

	/* dist 2 (<4), dist 4 (равен порогу - строгое превышение не выполнено). */
	forma_test_push_motion(402, 30);
	forma_window_render(window);
	forma_test_push_motion(404, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 0) { forma_window_destroy(window); return 183; }

	/* dist 4.5 (>4): START ровно здесь, dx=4.5. */
	forma_test_push_motion(404.5f, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 184; }
	for (size_t i = 0; i < g_call_count; i++) {
		if (g_calls[i].event.type != FORMA_EVENT_DRAG_START) continue;
		if (g_calls[i].event.as.drag.dx != 4.5f || g_calls[i].event.as.drag.dy != 0.0f) { forma_window_destroy(window); return 185; }
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 18. обычный on_click без drag ---------- */

static void forma_test_click_counter(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static int test_click_without_drag(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag click");
	if (!window) return 190;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 191; }
	int clicks = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_counter, &clicks)) { forma_window_destroy(window); return 192; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 193; }

	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	if (clicks != 1) { forma_window_destroy(window); return 194; }
	if (forma_test_count_type(FORMA_EVENT_DRAG_START) != 0 ||
		forma_test_count_type(FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_count_type(FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 195; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 19. отсутствие двойной прокрутки ---------- */

static int test_no_double_scroll(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag scroll");
	if (!window) return 200;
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
	if (!root || !scroller || !forma_window_set_root(window, root) || !forma_widget_add(root, scroller)) { forma_window_destroy(window); return 201; }
	FormaWidget *rows[6] = {0};
	for (int i = 0; i < 6; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) { forma_window_destroy(window); return 202; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state || !(state->step.y > 0.0f) || state->offset.y != 0.0f) { forma_window_destroy(window); return 203; }
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	forma_test_sink_reset();
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_WHEEL, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_WHEEL, forma_test_record_cb, (void *)2) ||
		!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 204; }

	/* Захват row0 без drag. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_calls_reset();

	/* Wheel: routing сдвигает ровно на один шаг, уведомление - одно. */
	forma_test_push_wheel(0, -1);
	forma_window_render(window);
	if (fabsf(state->offset.y - state->step.y) > 0.001f) { forma_window_destroy(window); return 205; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_WHEEL) != 1 ||
		forma_test_calls_for(rows[1], FORMA_EVENT_MOUSE_WHEEL) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 0) { forma_window_destroy(window); return 206; }

	/* Drag начинается (60 px), затем wheel: второй шаг routing, уведомление
	 * по фактической позиции курсора (row1), без дублей. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	forma_test_push_wheel(0, -1);
	forma_window_render(window);
	if (fabsf(state->offset.y - 2.0f * state->step.y) > 0.001f) { forma_window_destroy(window); return 207; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_WHEEL) != 0 ||
		forma_test_calls_for(rows[1], FORMA_EVENT_MOUSE_WHEEL) != 1) { forma_window_destroy(window); return 208; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 209; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 20. отсутствие UAF при удалении во время drag ---------- */

static int test_no_uaf_after_delete(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag uaf");
	if (!window) return 220;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 221; }

	forma_window_render(window);
	DeleteSpec spec = {.victim = rows[0], .done = false};
	if (!forma_widget_on(rows[0], FORMA_EVENT_DRAG_MOVE, forma_test_delete_spec_cb, &spec)) { forma_window_destroy(window); return 222; }
	FormaObjectId victim = forma_object_id(&rows[0]->object);

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);

	/* MOVE удалил владельца: дальнейших drag-callbackов нет, UP геометрический. */
	if (forma_window_widget_valid(window, victim)) { forma_window_destroy(window); return 223; }
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 420, 30);
	forma_window_render(window);
	forma_window_destroy(window);

	/* Перезапуск runtime после UAF-сценария. */
	window = forma_test_window("FormaGUI drag uaf 2");
	if (!window) return 224;
	FormaWidget *rows2[1] = {0};
	if (!forma_test_rows(window, rows2, 1)) { forma_window_destroy(window); return 225; }
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_drag(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_press_release_no_drag())) { fprintf(stderr, "test_press_release_no_drag: FAIL %d\n", code); return code; }
	printf("OK press/release without motion: no drag events\n");
	if ((code = test_below_threshold())) { fprintf(stderr, "test_below_threshold: FAIL %d\n", code); return code; }
	printf("OK movement below threshold: no drag events\n");
	if ((code = test_threshold_single_start())) { fprintf(stderr, "test_threshold_single_start: FAIL %d\n", code); return code; }
	printf("OK threshold crossing: exactly one DRAG_START with exact fields\n");
	if ((code = test_move_after_start())) { fprintf(stderr, "test_move_after_start: FAIL %d\n", code); return code; }
	printf("OK movement after start: DRAG_MOVE with start/last deltas\n");
	if ((code = test_drag_end_on_release())) { fprintf(stderr, "test_drag_end_on_release: FAIL %d\n", code); return code; }
	printf("OK release: one DRAG_END before MOUSE_UP, exact fields\n");
	if ((code = test_release_outside())) { fprintf(stderr, "test_release_outside: FAIL %d\n", code); return code; }
	printf("OK release outside widget: DRAG_END and UP to capture owner\n");
	if ((code = test_drag_across_widget())) { fprintf(stderr, "test_drag_across_widget: FAIL %d\n", code); return code; }
	printf("OK drag across widget: hover frozen, events to owner\n");
	if ((code = test_drag_through_overlay())) { fprintf(stderr, "test_drag_through_overlay: FAIL %d\n", code); return code; }
	printf("OK drag through overlay: drag continues over BLOCKED zone\n");
	if ((code = test_delete_during_drag_start())) { fprintf(stderr, "test_delete_during_drag_start: FAIL %d\n", code); return code; }
	printf("OK delete during DRAG_START: deferred, no callbacks after death\n");
	if ((code = test_delete_other_during_drag_move())) { fprintf(stderr, "test_delete_other_during_drag_move: FAIL %d\n", code); return code; }
	printf("OK delete other during DRAG_MOVE: victim freed, drag continues\n");
	if ((code = test_focus_loss_cancels_drag())) { fprintf(stderr, "test_focus_loss_cancels_drag: FAIL %d\n", code); return code; }
	printf("OK focus loss: drag state reset, no DRAG_END, geometric recovery\n");
	if ((code = test_multi_button_independent_drags())) { fprintf(stderr, "test_multi_button_independent_drags: FAIL %d\n", code); return code; }
	printf("OK multi-button: independent L/M/R drags, slot order, per-button END\n");
	if ((code = test_disabled_widget())) { fprintf(stderr, "test_disabled_widget: FAIL %d\n", code); return code; }
	printf("OK disabled: no drag start, mid-drag disable cancels without callback\n");
	if ((code = test_detached_widget())) { fprintf(stderr, "test_detached_widget: FAIL %d\n", code); return code; }
	printf("OK detached: capture released, drag cancelled, fall-through press\n");
	if ((code = test_unsubscribe_during_drag_move())) { fprintf(stderr, "test_unsubscribe_during_drag_move: FAIL %d\n", code); return code; }
	printf("OK unsubscribe during DRAG_MOVE: immediate skip, sweep after frame\n");
	if ((code = test_coordinates_and_deltas())) { fprintf(stderr, "test_coordinates_and_deltas: FAIL %d\n", code); return code; }
	printf("OK coordinates: cursor/start/dx/dy/last exact through gesture\n");
	if ((code = test_threshold_logical_boundary())) { fprintf(stderr, "test_threshold_logical_boundary: FAIL %d\n", code); return code; }
	printf("OK threshold: logical units, strict boundary at 4.0\n");
	if ((code = test_click_without_drag())) { fprintf(stderr, "test_click_without_drag: FAIL %d\n", code); return code; }
	printf("OK on_click: single click without drag events\n");
	if ((code = test_no_double_scroll())) { fprintf(stderr, "test_no_double_scroll: FAIL %d\n", code); return code; }
	printf("OK scroll: routing applies steps exactly, wheel follows cursor\n");
	if ((code = test_no_uaf_after_delete())) { fprintf(stderr, "test_no_uaf_after_delete: FAIL %d\n", code); return code; }
	printf("OK UAF: delete during DRAG_MOVE safe, runtime restart clean\n");

	printf("test_drag: OK\n");
	return 0;
}
