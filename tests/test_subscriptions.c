#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Этап 4: подписки Event Core (forma_widget_on/off).
 *
 * Доставка: подписки виджета-цели вызываются в порядке регистрации после
 * диагностического sink; disabled/BLOCKED/window-level цели подписок не
 * получают. Мутации во время доставки: отписка отложена до конца кадра
 * (pending_remove), добавленная подписка не получает уже обрабатываемое
 * событие. Жизненный цикл: удаление виджета (deferred) освобождает подписки,
 * detached-виджет не получает новых событий, уничтожение окна чистит всё.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render). Приёмник - стековый массив копий FormaEvent; heap
 * на событие отсутствует.
 */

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

/* Относительный порядок: следующая запись (widget, type) с userdata-маркером. */
static int forma_test_expect_call(const char *context, const FormaWidget *widget, FormaEventType type,
	void *userdata, size_t *cursor, int *code) {
	for (size_t i = *cursor; i < g_call_count; i++) {
		if (g_calls[i].event.target != widget || g_calls[i].event.type != type) continue;
		if (g_calls[i].userdata != userdata) {
			fprintf(stderr, "%s: userdata=%p, ожидался %p\n", context, g_calls[i].userdata, userdata);
			*code = 1;
			return -1;
		}
		*cursor = i + 1;
		*code = 0;
		return (int)i;
	}
	fprintf(stderr, "%s: не найдено type=%d после позиции %zu из %zu\n", context, (int)type, *cursor, g_call_count);
	*code = 1;
	return -1;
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

static void forma_test_push_key(SDL_Keycode code, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.down = down;
	SDL_PushEvent(&event);
}

static void forma_test_push_wheel(float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.y = y;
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

/* ---------- 1. одна подписка: доставка, поля события, userdata ---------- */

static int test_single_subscription(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub single");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	FormaSubscription sub = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1);
	if (!sub) { forma_window_destroy(window); return 3; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);

	if (g_call_count != 1) { forma_window_destroy(window); return 4; }
	FormaEvent *event = &g_calls[0].event;
	if (event->type != FORMA_EVENT_MOUSE_DOWN || event->target != rows[0] ||
		!event->target_enabled || event->target_kind != FORMA_EVENT_TARGET_WIDGET ||
		event->as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT ||
		event->as.mouse_button.clicks != 1 ||
		event->as.mouse_button.x != 400.0f || event->as.mouse_button.y != 30.0f ||
		g_calls[0].userdata != (void *)1) { forma_window_destroy(window); return 5; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. несколько подписчиков: порядок регистрации, target-изоляция ---------- */

static int test_multiple_subscribers_order(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub order");
	if (!window) return 10;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 11; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)3)) {
		forma_window_destroy(window);
		return 12;
	}

	/* DOWN по row0: три вызова в порядке регистрации. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	if (forma_test_expect_call("order", rows[0], FORMA_EVENT_MOUSE_DOWN, (void *)1, &cursor, &code) < 0 ||
		forma_test_expect_call("order", rows[0], FORMA_EVENT_MOUSE_DOWN, (void *)2, &cursor, &code) < 0 ||
		forma_test_expect_call("order", rows[0], FORMA_EVENT_MOUSE_DOWN, (void *)3, &cursor, &code) < 0 ||
		g_call_count != 3) { forma_window_destroy(window); return 13; }

	/* DOWN по row1: подписки row0 молчат (изоляция цели). */
	forma_test_calls_reset();
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 90);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 14; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. несколько типов событий на одном виджете ---------- */

static int test_multiple_types(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub types");
	if (!window) return 20;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_ENTER, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_LEAVE, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_MOVE, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 22;
	}

	/* Кадр 1: вход - ENTER+MOVE, без DOWN. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_ENTER) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_MOVE) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 0) { forma_window_destroy(window); return 23; }

	/* Кадр 2: DOWN. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 1) { forma_window_destroy(window); return 24; }

	/* Кадр 3: drag-MOVE за пределы (заморожен на row0), кадр 4: UP владельцу. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_UP) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_MOVE) != 1) { forma_window_destroy(window); return 25; }

	/* Кадр 5: hover уходит с row0 - LEAVE. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 90);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_LEAVE) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_MOVE) != 0) { forma_window_destroy(window); return 26; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. отписка: немедленная, повторная - false ---------- */

static int test_unsubscribe(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub off");
	if (!window) return 30;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	FormaSubscription sub = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1);
	if (!sub) { forma_window_destroy(window); return 32; }
	if (!forma_widget_off(rows[0], sub)) { forma_window_destroy(window); return 33; }
	/* Повторная отписка того же id - false. */
	if (forma_widget_off(rows[0], sub)) { forma_window_destroy(window); return 34; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 35; }

	/* Новая подписка после отписки работает и получает новый id. */
	FormaSubscription sub2 = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2);
	if (!sub2 || sub2 == sub) { forma_window_destroy(window); return 36; }
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1 || g_calls[0].event.as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) {
		forma_window_destroy(window);
		return 37;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. отписка другого подписчика во время доставки ---------- */

static FormaSubscription g_sub_b;
static FormaWidget *g_off_target;

static void forma_test_off_other_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	forma_widget_off(g_off_target, g_sub_b);
}

static int test_off_other_during_dispatch(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub off-other");
	if (!window) return 40;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 41; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_off_other_cb, (void *)1)) { forma_window_destroy(window); return 42; }
	g_off_target = rows[0];
	g_sub_b = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2);
	if (!g_sub_b) { forma_window_destroy(window); return 43; }

	/* Два DOWN в кадре: A отписывает B на первом - B не вызывается ни для
	 * первого, ни для второго события кадра. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	if (forma_test_expect_call("off-other", rows[0], FORMA_EVENT_MOUSE_DOWN, (void *)1, &cursor, &code) < 0 ||
		forma_test_expect_call("off-other", rows[0], FORMA_EVENT_MOUSE_DOWN, (void *)1, &cursor, &code) < 0 ||
		g_call_count != 2) { forma_window_destroy(window); return 44; }

	/* Повторная отписка B после кадра - false (уже деактивирована). */
	if (forma_widget_off(rows[0], g_sub_b)) { forma_window_destroy(window); return 45; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. самоотписка во время доставки ---------- */

static FormaSubscription g_self_sub;

static void forma_test_off_self_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	forma_widget_off((FormaWidget *)userdata, g_self_sub);
}

static int test_off_self_during_dispatch(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub off-self");
	if (!window) return 50;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	g_self_sub = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_off_self_cb, rows[0]);
	if (!g_self_sub) { forma_window_destroy(window); return 52; }

	/* Первый DOWN: callback вызван и отписал себя; второй DOWN того же кадра
	 * уже не доставляется. UAF нет: удаление отложено, память жива. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 53; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. подписка во время доставки: без задним числом ---------- */

static FormaWidget *g_late_widget;
static FormaSubscription g_late_sub;

static void forma_test_add_during_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	g_late_sub = forma_widget_on(g_late_widget, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)3);
}

static int test_subscribe_during_dispatch(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub late");
	if (!window) return 60;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 61; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_add_during_cb, (void *)1)) { forma_window_destroy(window); return 62; }
	g_late_widget = rows[0];

	/* Первый DOWN: A вызван, C (добавлен в callback) - нет. Второй DOWN того
	 * же кадра: доставлен обоим. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 3) { forma_window_destroy(window); return 63; }
	if (g_calls[0].userdata != (void *)1 || g_calls[1].userdata != (void *)1 || g_calls[2].userdata != (void *)3) {
		forma_window_destroy(window);
		return 64;
	}
	if (!g_late_sub) { forma_window_destroy(window); return 65; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7b. clear подписок во время доставки (S04) ----------
 *
 * Регрессия: forma_widget_events_clear освобождал массив немедленно,
 * и доставка после возврата колбэка читала освобождённую память
 * (snapshot count в forma_event_emit). Ожидание: записи помечаются
 * pending_remove и пропускаются доставкой; подписка, добавленная тем же
 * колбэком (rebind), в текущую доставку не попадает, но доставляется со
 * следующим событием; после dispatch массив уплотнён без освобождения. */

static FormaWidget *g_clear_target;

static void forma_test_clear_during_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	forma_widget_events_clear(g_clear_target);
	(void)forma_widget_on(g_clear_target, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)9);
}

static int test_clear_during_dispatch(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub clear");
	if (!window) return 70;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 71; }

	forma_window_render(window);
	g_clear_target = rows[0];
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_clear_during_cb, (void *)1)) { forma_window_destroy(window); return 72; }
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2)) { forma_window_destroy(window); return 73; }

	/* Кадр с двумя DOWN: первый доставлен только handler1 (середина доставки
	 * он очистил все подписки и добавил новую); второй DOWN того же кадра —
	 * только rebind-подписке (tombstone'ы пропущены, новая жива для
	 * следующих emit-циклов). */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 2) { forma_window_destroy(window); return 74; }
	if (g_calls[0].userdata != (void *)1 || g_calls[1].userdata != (void *)9) {
		forma_window_destroy(window);
		return 75;
	}

	/* Новый кадр: tombstone'ы мертвы, доставляется только rebind-подписка. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1 || g_calls[0].userdata != (void *)9) { forma_window_destroy(window); return 76; }

	/* Уплотнение конца dispatch: физически жива одна запись. */
	if (rows[0]->subscription_count != 1) { forma_window_destroy(window); return 77; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. удаление своего виджета из подписки (deferred, без UAF) ---------- */

static void forma_test_delete_self_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	forma_widget_delete((FormaWidget *)userdata);
}

static int test_delete_own_widget(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub del-self");
	if (!window) return 70;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 71; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_delete_self_cb, rows[0])) { forma_window_destroy(window); return 72; }

	/* Identity до удаления: после commit память виджета освобождена. */
	FormaObjectId victim = forma_object_id(&rows[0]->object);
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 73; }

	/* Commit удаления в конце кадра; подписки освобождены вместе с виджетом. */
	if (forma_window_widget_valid(window, victim)) { forma_window_destroy(window); return 74; }

	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 75; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. удаление другого виджета из подписки ---------- */

static FormaWidget *g_delete_other;

static void forma_test_delete_other_cb(FormaEvent *event, void *userdata) {
	forma_test_record_cb(event, userdata);
	forma_widget_delete(g_delete_other);
}

static int test_delete_other_widget(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub del-other");
	if (!window) return 80;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 81; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_delete_other_cb, (void *)1) ||
		!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 82;
	}
	g_delete_other = rows[1];
	FormaObjectId victim = forma_object_id(&rows[1]->object);

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 83; }

	/* row1 удалён: его подписка освобождена, доставок больше нет. */
	if (forma_window_widget_valid(window, victim)) { forma_window_destroy(window); return 84; }
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 85; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. detached: подписки молчат до attach ---------- */

static int test_detached_no_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub detached");
	if (!window) return 90;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 91; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1)) { forma_window_destroy(window); return 92; }

	/* Detach без рендера: регионы прошлого кадра проваливаются к root,
	 * подписка row0 не получает событий. */
	if (!forma_widget_detach(rows[0])) { forma_window_destroy(window); return 93; }
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 94; }

	/* Attach возвращает доставку. */
	if (!forma_widget_attach(rows[0])) { forma_window_destroy(window); return 95; }
	forma_window_render(window);
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 96; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. disabled: подписки не вызываются ---------- */

static int test_disabled_no_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub disabled");
	if (!window) return 100;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1) ||
		!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) {
		forma_window_destroy(window);
		return 101;
	}

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1)) { forma_window_destroy(window); return 102; }

	/* Disabled - геометрическое препятствие: DOWN доставлен sink-слою
	 * (event core), но подписки не вызываются. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 103; }

	/* Включение: подписка оживает без перерегистрации. */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(false)))) { forma_window_destroy(window); return 104; }
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1 || g_calls[0].event.type != FORMA_EVENT_MOUSE_DOWN) { forma_window_destroy(window); return 105; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. overlay/popup: BLOCKED не доставляет подпискам ---------- */

static int test_overlay_blocking(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub overlay");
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
	if (!forma_widget_on(spinner, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(row, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 112;
	}

	/* Открытие popup: клик по спиннеру доставлен. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(spinner, FORMA_EVENT_MOUSE_DOWN) != 1) { forma_window_destroy(window); return 113; }

	/* Клик по полосе popup без айтемов (y 66): BLOCKED - ни spinner, ни row. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 66);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 66);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 66);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 114; }

	/* Клик по спиннеру закрывает popup и снова доставляется. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(spinner, FORMA_EVENT_MOUSE_DOWN) != 1) { forma_window_destroy(window); return 115; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. capture: UP за пределами доставлен подписке владельца ---------- */

static int test_capture_up_outside(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub capture");
	if (!window) return 120;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 121; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 122;
	}

	/* Зажатие на row0, отпускание над row1: UP - владельцу захвата. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_UP) != 1 ||
		forma_test_calls_for(rows[1], FORMA_EVENT_MOUSE_UP) != 0) { forma_window_destroy(window); return 123; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. несколько кнопок мыши: независимые подписки-захваты ---------- */

static int test_multi_button_subscription(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub multi");
	if (!window) return 130;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 131; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)1)) { forma_window_destroy(window); return 132; }

	/* Захват обеих кнопок на row0, отпускание над row1: оба UP - владельцу,
	 * коды кнопок переданы как есть. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, false, 400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_UP) != 2 ||
		g_calls[0].event.as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT ||
		g_calls[1].event.as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) {
		forma_window_destroy(window);
		return 133;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. wheel: подписка hover-цели, поля события ---------- */

static int test_wheel_subscription(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub wheel");
	if (!window) return 140;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 141; }

	forma_window_render(window);
	if (!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_WHEEL, forma_test_record_cb, (void *)1)) { forma_window_destroy(window); return 142; }

	forma_test_calls_reset();
	forma_test_push_motion(400, 90);
	forma_test_push_wheel(-1.0f);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 143; }
	if (g_calls[0].event.type != FORMA_EVENT_MOUSE_WHEEL || g_calls[0].event.target != rows[1] ||
		g_calls[0].event.as.wheel.y != -1.0f || g_calls[0].event.as.wheel.x != 0.0f || g_calls[0].event.as.wheel.flipped) {
		forma_window_destroy(window);
		return 144;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 16. клавиатура: window-level, подпискам виджетов не доставляется ---------- */

static int test_keyboard_not_delivered(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub key");
	if (!window) return 150;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 151; }

	forma_window_render(window);
	/* EVT-30: подписка KEY_* на виджете допустима (доставка — только
	 * виджету с keyboard-фокусом после window-подписок); без фокуса
	 * доставок нет. */
	if (!forma_widget_on(rows[0], FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_KEY_UP, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 152;
	}

	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_key(SDLK_A, true);
	forma_test_push_key(SDLK_A, false);
	forma_window_render(window);
	/* Фокус не установлен: fan-out фокус-виджету не идёт. */
	if (g_call_count != 0) { forma_window_destroy(window); return 153; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 17. совместимость: подписка и on_click не дублируют друг друга ---------- */

static void forma_test_click_counter(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static int test_on_click_compat(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub compat");
	if (!window) return 160;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 161; }
	int clicks = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_counter, &clicks) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 162;
	}

	forma_window_render(window);
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	/* Один клик - один on_click; подписка DOWN - ровно один вызов. */
	if (clicks != 1) { forma_window_destroy(window); return 163; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_UP) != 0) { forma_window_destroy(window); return 164; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 18. отсутствие дублей: одно raw-событие - один вызов ---------- */

static int test_no_duplicates(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub once");
	if (!window) return 170;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 171; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_MOVE, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)3)) {
		forma_window_destroy(window);
		return 172;
	}

	/* DOWN+UP в одном кадре: по одному вызову каждого; смежные motion
	 * коалесцируют - ровно один MOVE. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_MOVE) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_UP) != 1) { forma_window_destroy(window); return 173; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 19. OOM роста массива подписок: отказ без полурегистрации ---------- */

static void *forma_test_oom_alloc(void *ptr, size_t size) {
	if (size > 4 * sizeof(FormaEventSubscriptionEntry)) return NULL;
	return realloc(ptr, size);
}

static int test_subscription_oom(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub oom");
	if (!window) return 180;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 181; }

	forma_window_render(window);

	/* Четыре подписки заполняют начальную ёмкость 4; пятая требует роста -
	 * хук отклоняет, forma_widget_on возвращает 0. */
	FormaSubscription subs[4] = {0};
	for (int i = 0; i < 4; i++) {
		subs[i] = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)(size_t)(i + 1));
		if (!subs[i]) { forma_window_destroy(window); return 182; }
	}
	forma_widget_subscription_alloc_hook = forma_test_oom_alloc;
	if (forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)5) != 0) {
		forma_widget_subscription_alloc_hook = NULL;
		forma_window_destroy(window);
		return 183;
	}
	forma_widget_subscription_alloc_hook = NULL;

	/* Существующие подписки целы: DOWN кадра доставлен четырём. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 4) { forma_window_destroy(window); return 184; }

	/* После снятия хука рост проходит: пятая подписка живёт. */
	FormaSubscription fifth = forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)5);
	if (!fifth) { forma_window_destroy(window); return 185; }
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 5) { forma_window_destroy(window); return 186; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 20. уничтожение окна с активными подписками ---------- */

static int test_window_destroy_with_subs(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub destroy");
	if (!window) return 190;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 191; }

	forma_window_render(window);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_MOVE, forma_test_record_cb, (void *)2) ||
		!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_UP, forma_test_record_cb, (void *)3)) {
		forma_window_destroy(window);
		return 192;
	}
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_window_render(window);
	/* Только MOVE подписан на кадр входа: один вызов. */
	if (g_call_count != 1 || g_calls[0].event.type != FORMA_EVENT_MOUSE_MOVE) { forma_window_destroy(window); return 193; }

	/* Уничтожение освобождает подписки и dirty-состояние; повторное окно
	 * работает. */
	forma_window_destroy(window);

	window = forma_test_window("FormaGUI sub destroy 2");
	if (!window) return 194;
	FormaWidget *rows2[1] = {0};
	if (!forma_test_rows(window, rows2, 1)) { forma_window_destroy(window); return 195; }
	if (!forma_widget_on(rows2[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1)) { forma_window_destroy(window); return 196; }
	forma_window_render(window); /* кадр 0: геометрия и hit-регионы */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 197; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 21. невалидные аргументы: отказ без побочных эффектов ---------- */

static int test_invalid_arguments(void) {
	FormaWindow *window = forma_test_window("FormaGUI sub invalid");
	if (!window) return 200;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 201; }

	forma_window_render(window);

	/* NULL-аргументы и вне диапазона тип: 0/false, без выделений. */
	if (forma_widget_on(NULL, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) != 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, NULL, (void *)1) != 0 ||
		forma_widget_on(rows[0], (FormaEventType)99, forma_test_record_cb, (void *)1) != 0 ||
		forma_widget_off(NULL, 1) ||
		forma_widget_off(rows[0], 0)) { forma_window_destroy(window); return 202; }

	/* Отписка несуществующего id - false. */
	if (forma_widget_off(rows[0], 0xDEAD)) { forma_window_destroy(window); return 203; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_subscriptions(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_single_subscription())) { fprintf(stderr, "test_single_subscription: FAIL %d\n", code); return code; }
	printf("OK single subscription: delivery, exact fields, userdata\n");
	if ((code = test_multiple_subscribers_order())) { fprintf(stderr, "test_multiple_subscribers_order: FAIL %d\n", code); return code; }
	printf("OK multiple subscribers: registration order, target isolation\n");
	if ((code = test_multiple_types())) { fprintf(stderr, "test_multiple_types: FAIL %d\n", code); return code; }
	printf("OK multiple event types: DOWN/UP/ENTER/LEAVE/MOVE on one widget\n");
	if ((code = test_unsubscribe())) { fprintf(stderr, "test_unsubscribe: FAIL %d\n", code); return code; }
	printf("OK unsubscribe: immediate outside dispatch, repeat returns false, new id\n");
	if ((code = test_off_other_during_dispatch())) { fprintf(stderr, "test_off_other_during_dispatch: FAIL %d\n", code); return code; }
	printf("OK off other during dispatch: skipped for current and rest of frame\n");
	if ((code = test_off_self_during_dispatch())) { fprintf(stderr, "test_off_self_during_dispatch: FAIL %d\n", code); return code; }
	printf("OK self-off during dispatch: current event completes, later skipped\n");
	if ((code = test_subscribe_during_dispatch())) { fprintf(stderr, "test_subscribe_during_dispatch: FAIL %d\n", code); return code; }
	printf("OK subscribe during dispatch: no retroactive delivery, next event gets it\n");
	if ((code = test_clear_during_dispatch())) { fprintf(stderr, "test_clear_during_dispatch: FAIL %d\n", code); return code; }
	printf("OK clear during dispatch: tombstones skipped, rebind sub live next event, compacted\n");
	if ((code = test_delete_own_widget())) { fprintf(stderr, "test_delete_own_widget: FAIL %d\n", code); return code; }
	printf("OK delete own widget from callback: deferred, subscriptions freed, no UAF\n");
	if ((code = test_delete_other_widget())) { fprintf(stderr, "test_delete_other_widget: FAIL %d\n", code); return code; }
	printf("OK delete other widget from callback: safe, victim subscriptions freed\n");
	if ((code = test_detached_no_delivery())) { fprintf(stderr, "test_detached_no_delivery: FAIL %d\n", code); return code; }
	printf("OK detached: no delivery until attach\n");
	if ((code = test_disabled_no_delivery())) { fprintf(stderr, "test_disabled_no_delivery: FAIL %d\n", code); return code; }
	printf("OK disabled: geometric obstacle, no subscription callbacks\n");
	if ((code = test_overlay_blocking())) { fprintf(stderr, "test_overlay_blocking: FAIL %d\n", code); return code; }
	printf("OK overlay: BLOCKED points deliver to no subscriptions\n");
	if ((code = test_capture_up_outside())) { fprintf(stderr, "test_capture_up_outside: FAIL %d\n", code); return code; }
	printf("OK capture: UP outside delivered to owner's subscription\n");
	if ((code = test_multi_button_subscription())) { fprintf(stderr, "test_multi_button_subscription: FAIL %d\n", code); return code; }
	printf("OK multi-button: independent captures, button codes passed through\n");
	if ((code = test_wheel_subscription())) { fprintf(stderr, "test_wheel_subscription: FAIL %d\n", code); return code; }
	printf("OK wheel: delivered to hover target with exact fields\n");
	if ((code = test_keyboard_not_delivered())) { fprintf(stderr, "test_keyboard_not_delivered: FAIL %d\n", code); return code; }
	printf("OK keyboard: widget subs accepted, delivery only via focus fan-out, no broadcast\n");
	if ((code = test_on_click_compat())) { fprintf(stderr, "test_on_click_compat: FAIL %d\n", code); return code; }
	printf("OK on_click compat: single click, no duplication with subscriptions\n");
	if ((code = test_no_duplicates())) { fprintf(stderr, "test_no_duplicates: FAIL %d\n", code); return code; }
	printf("OK no duplicates: one raw event - one callback invocation\n");
	if ((code = test_subscription_oom())) { fprintf(stderr, "test_subscription_oom: FAIL %d\n", code); return code; }
	printf("OK subscription OOM: refused with 0, no half-registered state\n");
	if ((code = test_window_destroy_with_subs())) { fprintf(stderr, "test_window_destroy_with_subs: FAIL %d\n", code); return code; }
	printf("OK window destroy: subscriptions freed, new window works\n");
	if ((code = test_invalid_arguments())) { fprintf(stderr, "test_invalid_arguments: FAIL %d\n", code); return code; }
	printf("OK invalid arguments: refused without side effects\n");

	printf("test_subscriptions: OK\n");
	return 0;
}
