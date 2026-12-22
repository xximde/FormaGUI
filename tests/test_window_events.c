#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/events/forma_event_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Window-level подписки (0.9.1 §2): forma_window_on/off.
 *
 * Доставка: window-level события (KEY_DOWN/KEY_UP, TEXT_INPUT,
 * WINDOW_FOCUS, WINDOW_RESIZED, WINDOW_CLOSE_REQUESTED) адресуют окно:
 * target NONE, доставляются window-подпискам в порядке регистрации после
 * sink'а. Widget-level типы forma_window_on отклоняет, window-level
 * forma_widget_on отклоняет. handled останавливает доставку оставшимся
 * window-подписчикам, sink не затрагивает. Отписка во время доставки
 * отложена, подписка во время доставки не получает текущее событие.
 * События с чужим windowID (не 0) фильтруются платформенным слоем.
 *
 * Инъекция: SDL_PushEvent с windowID 0 (проходит фильтр чужих окон).
 */

#define FORMA_TEST_CALLS_MAX 256
#define EPS 0.02f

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

/* Подписчик, устанавливающий flags события по битовому режиму userdata:
 * бит 1 - handled, бит 2 - default_prevented. Регистрирует вызов. */
static void forma_test_flag_cb(FormaEvent *event, void *userdata) {
	size_t mode = (size_t)userdata;
	if (mode & 1) event->handled = true;
	if (mode & 2) event->default_prevented = true;
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static size_t forma_test_calls_for(FormaEventType type, void *userdata) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == type && g_calls[i].userdata == userdata) count++;
	return count;
}

/* Относительный порядок: следующая запись (type, userdata-маркер). */
static int forma_test_expect_call(const char *context, FormaEventType type,
	void *userdata, size_t *cursor, int *code) {
	for (size_t i = *cursor; i < g_call_count; i++) {
		if (g_calls[i].event.type != type) continue;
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

static void forma_test_push_key_id(SDL_Keycode code, Uint32 window_id, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.down = down;
	event.key.windowID = window_id;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, bool down) {
	forma_test_push_key_id(code, 0, down);
}

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void forma_test_push_resized(int width, int height) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_WINDOW_RESIZED;
	event.window.data1 = width;
	event.window.data2 = height;
	SDL_PushEvent(&event);
}

static void forma_test_push_close(void) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
	SDL_PushEvent(&event);
}

static void forma_test_push_window_state(SDL_EventType type) {
	SDL_Event event;
	SDL_zero(event);
	event.type = type;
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

/* ---------- 1. клавиатура: KEY_DOWN/KEY_UP, поля события ---------- */

static int test_key_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win key");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_KEY_UP, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 3;
	}

	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_test_push_key(SDLK_A, false);
	forma_window_render(window);

	if (g_call_count != 2) { forma_window_destroy(window); return 4; }
	FormaEvent *down = &g_calls[0].event;
	if (down->type != FORMA_EVENT_KEY_DOWN || down->target != NULL ||
		down->target_kind != FORMA_EVENT_TARGET_NONE || !down->target_enabled ||
		down->as.key.keycode != (uint32_t)SDLK_A || !down->as.key.down || down->as.key.repeat ||
		down->as.key.scancode != (int32_t)SDL_GetScancodeFromKey(SDLK_A, NULL) ||
		g_calls[0].userdata != (void *)1) { forma_window_destroy(window); return 5; }
	FormaEvent *up = &g_calls[1].event;
	if (up->type != FORMA_EVENT_KEY_UP || up->as.key.keycode != (uint32_t)SDLK_A ||
		up->as.key.down || g_calls[1].userdata != (void *)2) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. TEXT_INPUT: payload и лимит длины ---------- */

static int test_text_input_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win text");
	if (!window) return 10;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 11; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_TEXT_INPUT, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 12;
	}

	static const char text[] = "hi";
	forma_test_calls_reset();
	forma_test_push_text(text);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 13; }
	FormaEvent *event = &g_calls[0].event;
	if (event->type != FORMA_EVENT_TEXT_INPUT || event->target != NULL ||
		event->target_kind != FORMA_EVENT_TARGET_NONE ||
		event->as.text_input.length != 2 ||
		memcmp(event->as.text_input.text, "hi", 2) != 0) { forma_window_destroy(window); return 14; }

	/* EVT-07: строка длиннее FORMA_RAW_EVENT_TEXT_MAX-1 (кап со NUL) не
	 * выпадает молча — доставляется UTF-8-префикс 255 байт, усечение
	 * журналируется EVENT_TEXT_TRUNCATED. */
	forma_test_calls_reset();
	static char oversized[300];
	memset(oversized, 'x', sizeof(oversized) - 1);
	oversized[sizeof(oversized) - 1] = '\0';
	forma_test_push_text(oversized);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 15; }
	if (g_calls[0].event.as.text_input.length != 255 ||
		memcmp(g_calls[0].event.as.text_input.text, oversized, 255) != 0) {
		forma_window_destroy(window); return 16;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. WINDOW_FOCUS: gained/lost FIFO ---------- */

static int test_window_focus_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win focus");
	if (!window) return 20;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_FOCUS, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 22;
	}

	forma_test_calls_reset();
	forma_test_push_focus(true);
	forma_test_push_focus(false);
	forma_window_render(window);
	if (g_call_count != 2) { forma_window_destroy(window); return 23; }
	if (g_calls[0].event.as.window_focus.gained != true ||
		g_calls[1].event.as.window_focus.gained != false) { forma_window_destroy(window); return 24; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. WINDOW_RESIZED: логический размер в payload ---------- */

static int test_window_resized_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win resize");
	if (!window) return 30;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_RESIZED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 32;
	}

	forma_test_calls_reset();
	forma_test_push_resized(1200, 900);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 33; }
	FormaEvent *event = &g_calls[0].event;
	if (event->type != FORMA_EVENT_WINDOW_RESIZED || event->target != NULL ||
		event->target_kind != FORMA_EVENT_TARGET_NONE) { forma_window_destroy(window); return 34; }

	/* Payload - логический размер: физический, делённый на ui_scale
	 * снимка raw-события этого же кадра. */
	FormaRawEventBatch batch = forma_platform_raw_events(window->platform);
	if (!batch.count) { forma_window_destroy(window); return 35; }
	const FormaRawEvent *raw = NULL;
	for (size_t i = 0; i < batch.count; i++)
		if (batch.items[i].type == FORMA_RAW_EVENT_WINDOW_RESIZED) { raw = &batch.items[i]; break; }
	if (!raw || fabsf(event->as.window_resized.width - raw->as.window_resized.width) > EPS ||
		fabsf(event->as.window_resized.height - raw->as.window_resized.height) > EPS ||
		fabsf(raw->as.window_resized.width * batch.ui_scale - 1200.0f) > 0.5f ||
		fabsf(raw->as.window_resized.height * batch.ui_scale - 900.0f) > 0.5f) {
		forma_window_destroy(window);
		return 36;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. WINDOW_CLOSE_REQUESTED: уведомление, окно закрывается ---------- */

static int test_close_requested_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win close");
	if (!window) return 40;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 41; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 42;
	}

	forma_test_calls_reset();
	forma_test_push_close();
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 43; }
	if (g_calls[0].event.type != FORMA_EVENT_WINDOW_CLOSE_REQUESTED) {
		forma_window_destroy(window);
		return 44;
	}
	/* Запрос уже принят: после кадра окно закрыто, подписчик не отменяет. */
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 45; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5b. WINDOW_CLOSE_REQUESTED: prevent_default отменяет закрытие ---------- */

static int test_close_requested_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI win closeprev");
	if (!window) return 90;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 91; }

	forma_window_render(window);
	FormaSubscription prevent_sub =
		forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_flag_cb, (void *)2);
	if (!prevent_sub ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 92;
	}

	/* Отменённый запрос: событие доставлено, окно открыто. */
	forma_test_calls_reset();
	forma_test_push_close();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		!forma_window_is_open(window)) { forma_window_destroy(window); return 93; }

	/* Повторный запрос (QUIT) после снятия отмены: доставлен заново, окно
	 * закрывается. */
	if (!forma_window_off(window, prevent_sub)) { forma_window_destroy(window); return 94; }
	forma_test_calls_reset();
	SDL_Event quit;
	SDL_zero(quit);
	quit.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&quit);
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		forma_window_is_open(window)) { forma_window_destroy(window); return 95; }

	forma_window_destroy(window);
	return 0;
}

static int test_close_multiple_requests_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI win closemulti");
	if (!window) return 96;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 97; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_flag_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 98;
	}

	/* Два запроса за кадр: доставлены оба, отмены одного достаточно -
	 * окно открыто. forma_window_destroy при активной отмене безусловен
	 * (финальный destroy этого теста проходит вне событий). */
	forma_test_calls_reset();
	forma_test_push_close();
	forma_test_push_close();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 2 ||
		!forma_window_is_open(window)) { forma_window_destroy(window); return 99; }

	forma_window_destroy(window);
	return 0;
}

static void *forma_test_close_oom_alloc(void *old_ptr, size_t size) {
	/* Отказ роста raw-буфера дальше 64 событий, как в test_raw_events. */
	if (size > 64 * sizeof(FormaRawEvent)) return NULL;
	return realloc(old_ptr, size);
}

static int test_close_oom_no_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win closeoom");
	if (!window) return 100;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 101; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_flag_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 102;
	}

	/* 64 события записываются, 65-й (close) вызывает OOM роста: пачка
	 * incomplete, доставки и отмены нет, но pump-флаг выживает - окно
	 * закрывается штатно. */
	forma_test_calls_reset();
	forma_platform_raw_event_alloc_hook = forma_test_close_oom_alloc;
	for (int i = 0; i < 64; i++) forma_test_push_key(SDLK_A, true);
	forma_test_push_close();
	forma_window_render(window);
	forma_platform_raw_event_alloc_hook = NULL;

	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 0 ||
		forma_window_is_open(window)) {
		fprintf(stderr, "close oom: calls=%zu open=%d\n",
			forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1),
			forma_window_is_open(window));
		forma_window_destroy(window);
		return 103;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5c. 2.0: состояние окна MINIMIZED/MAXIMIZED/RESTORED ---------- */

static int test_window_state_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win state");
	if (!window) return 200;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 201; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_MINIMIZED, forma_test_record_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_MAXIMIZED, forma_test_record_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_RESTORED, forma_test_record_cb, (void *)3)) {
		forma_window_destroy(window);
		return 202;
	}

	/* Инъекция синтетических SDL-событий: диспетчеризация без участия WM
	 * (детерминированная часть; реальные переходы - manual-верификация). */
	forma_test_calls_reset();
	forma_test_push_window_state(SDL_EVENT_WINDOW_MINIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MAXIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_RESTORED);
	forma_window_render(window);
	if (g_call_count != 3) { forma_window_destroy(window); return 203; }
	if (g_calls[0].event.type != FORMA_EVENT_WINDOW_MINIMIZED || g_calls[0].userdata != (void *)1 ||
		g_calls[1].event.type != FORMA_EVENT_WINDOW_MAXIMIZED || g_calls[1].userdata != (void *)2 ||
		g_calls[2].event.type != FORMA_EVENT_WINDOW_RESTORED || g_calls[2].userdata != (void *)3) {
		forma_window_destroy(window);
		return 204;
	}
	/* Payload не несут: target NONE, флаги не выставлены. */
	for (size_t i = 0; i < 3; i++) {
		FormaEvent *event = &g_calls[i].event;
		if (event->target != NULL || event->target_kind != FORMA_EVENT_TARGET_NONE ||
			!event->target_enabled || event->handled || event->default_prevented) {
			forma_window_destroy(window);
			return 205;
		}
	}

	forma_window_destroy(window);
	return 0;
}

static int test_window_state_handled_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI win stateflags");
	if (!window) return 210;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 211; }

	forma_window_render(window);
	/* handled (mode 1) останавливает уровень, prevent (mode 2) - нет. */
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_MINIMIZED, forma_test_flag_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_MINIMIZED, forma_test_record_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_MAXIMIZED, forma_test_flag_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_MAXIMIZED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 212;
	}

	forma_test_calls_reset();
	forma_test_push_window_state(SDL_EVENT_WINDOW_MINIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MAXIMIZED);
	forma_window_render(window);
	/* MINIMIZED: handled - второй подписчик не вызван. MAXIMIZED: prevent
	 * доставку не останавливает и действия не имеет (built-in нет). */
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_MINIMIZED, (void *)2) != 0 ||
		forma_test_calls_for(FORMA_EVENT_WINDOW_MAXIMIZED, (void *)1) != 1) {
		forma_window_destroy(window);
		return 213;
	}

	forma_window_destroy(window);
	return 0;
}

static FormaWindowState g_state_seen_in_cb;
static void forma_test_state_get_cb(FormaEvent *event, void *userdata) {
	(void)event;
	g_state_seen_in_cb = forma_window_get_state((FormaWindow *)userdata);
}

static int test_window_state_get_state_actual(void) {
	FormaWindow *window = forma_test_window("FormaGUI win stateget");
	if (!window) return 260;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 261; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_MINIMIZED, forma_test_state_get_cb, window) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_MAXIMIZED, forma_test_record_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_RESTORED, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 262;
	}

	/* Синтетические события состояния не меняют SDL-флагов окна:
	 * get_state в подписчике возвращает актуальное состояние на момент
	 * вызова (NORMAL), а не состояние, о котором уведомляет событие.
	 * Документирует batch-семантику: несколько событий состояния за кадр
	 * доставляются при одном итоговом состоянии кадра. */
	g_state_seen_in_cb = FORMA_WINDOW_STATE_MINIMIZED;
	forma_test_calls_reset();
	forma_test_push_window_state(SDL_EVENT_WINDOW_MINIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MAXIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_RESTORED);
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_MAXIMIZED, (void *)1) != 1 ||
		forma_test_calls_for(FORMA_EVENT_WINDOW_RESTORED, (void *)2) != 1 ||
		g_state_seen_in_cb != FORMA_WINDOW_STATE_NORMAL) {
		forma_window_destroy(window);
		return 263;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5d. 2.0: forma_window_request_close ---------- */

static void forma_test_task_request_close_once(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_request_close(window);
}

static void forma_test_task_request_close_twice(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_request_close(window);
	forma_window_request_close(window); /* идемпотентность: одна доставка */
}

static bool g_state_reqclose_seen;
static void forma_test_key_request_close_cb(FormaEvent *event, void *userdata) {
	(void)event;
	forma_window_request_close((FormaWindow *)userdata);
	g_state_reqclose_seen = true;
}

static int test_request_close_no_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI win reqclose");
	if (!window) return 220;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 221; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 222;
	}

	/* Задача исполняется до открытия кадра: pending потребляется в
	 * frame_begin того же render. Двойной вызов - одна доставка; без
	 * отмены окно закрывается штатно. */
	if (!forma_window_post(window, forma_test_task_request_close_twice, NULL)) {
		forma_window_destroy(window);
		return 223;
	}
	forma_test_calls_reset();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		forma_window_is_open(window)) { forma_window_destroy(window); return 224; }

	forma_window_destroy(window);
	return 0;
}

static int test_request_close_prevent(void) {
	FormaWindow *window = forma_test_window("FormaGUI win reqcloseprev");
	if (!window) return 230;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 231; }

	forma_window_render(window);
	FormaSubscription prevent_sub =
		forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_flag_cb, (void *)2);
	if (!prevent_sub ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 232;
	}

	/* Отменённый программный запрос: доставлен, окно открыто. */
	if (!forma_window_post(window, forma_test_task_request_close_once, NULL)) {
		forma_window_destroy(window);
		return 233;
	}
	forma_test_calls_reset();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		!forma_window_is_open(window)) { forma_window_destroy(window); return 234; }

	/* После снятия отмены повторный запрос доставляется заново и закрывает. */
	if (!forma_window_off(window, prevent_sub)) { forma_window_destroy(window); return 235; }
	if (!forma_window_post(window, forma_test_task_request_close_once, NULL)) {
		forma_window_destroy(window);
		return 236;
	}
	forma_test_calls_reset();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		forma_window_is_open(window)) { forma_window_destroy(window); return 237; }

	forma_window_destroy(window);
	return 0;
}

static int test_request_close_coalescing(void) {
	FormaWindow *window = forma_test_window("FormaGUI win reqclosecoal");
	if (!window) return 240;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 241; }

	forma_window_render(window);
	FormaSubscription prevent_sub =
		forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_flag_cb, (void *)2);
	if (!prevent_sub ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 242;
	}

	/* Программный (задача) + нативный (push) в одном кадре: дедуп по
	 * pump-флагу - одна доставка; отмена предотвращает оба намерения. */
	if (!forma_window_post(window, forma_test_task_request_close_once, NULL)) {
		forma_window_destroy(window);
		return 243;
	}
	forma_test_calls_reset();
	forma_test_push_close();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		!forma_window_is_open(window)) { forma_window_destroy(window); return 244; }

	/* Снятие отмены, повторный программный запрос: доставлен, окно закрыто. */
	if (!forma_window_off(window, prevent_sub)) { forma_window_destroy(window); return 245; }
	if (!forma_window_post(window, forma_test_task_request_close_once, NULL)) {
		forma_window_destroy(window);
		return 246;
	}
	forma_test_calls_reset();
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		forma_window_is_open(window)) { forma_window_destroy(window); return 247; }

	forma_window_destroy(window);
	return 0;
}

static int test_request_close_from_callback(void) {
	FormaWindow *window = forma_test_window("FormaGUI win reqclosecb");
	if (!window) return 250;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 251; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_key_request_close_cb, window) ||
		!forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 252;
	}

	/* Callback во время dispatch: pending потребляется frame_begin
	 * следующего кадра - в текущем доставке нет, окно открыто. */
	forma_test_calls_reset();
	g_state_reqclose_seen = false;
	forma_test_push_key(SDLK_A, true);
	forma_window_render(window);
	if (!g_state_reqclose_seen ||
		forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 0 ||
		!forma_window_is_open(window)) { forma_window_destroy(window); return 253; }

	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_WINDOW_CLOSE_REQUESTED, (void *)1) != 1 ||
		forma_window_is_open(window)) { forma_window_destroy(window); return 254; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. несколько подписчиков: порядок регистрации ---------- */

static int test_multiple_subscribers_order(void) {
	FormaWindow *window = forma_test_window("FormaGUI win order");
	if (!window) return 50;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)2) ||
		!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)3)) {
		forma_window_destroy(window);
		return 52;
	}

	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_window_render(window);
	size_t cursor = 0;
	int code;
	if (forma_test_expect_call("order", FORMA_EVENT_KEY_DOWN, (void *)1, &cursor, &code) < 0 ||
		forma_test_expect_call("order", FORMA_EVENT_KEY_DOWN, (void *)2, &cursor, &code) < 0 ||
		forma_test_expect_call("order", FORMA_EVENT_KEY_DOWN, (void *)3, &cursor, &code) < 0 ||
		g_call_count != 3 || code) { forma_window_destroy(window); return 53; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. handled: остановка доставки, sink не затронут ---------- */

static size_t g_sink_count;

static void forma_test_sink(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	g_sink_count++;
}

static int test_handled_stops_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win handled");
	if (!window) return 60;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 61; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	FormaSubscription flag_sub = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_flag_cb, (void *)1);
	if (!flag_sub ||
		!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 62;
	}

	forma_test_calls_reset();
	g_sink_count = 0;
	forma_test_push_key(SDLK_A, true);
	forma_window_render(window);
	/* Первый подписчик установил handled: второй не вызван, sink получил. */
	if (forma_test_calls_for(FORMA_EVENT_KEY_DOWN, (void *)1) != 1 ||
		forma_test_calls_for(FORMA_EVENT_KEY_DOWN, (void *)2) != 0 ||
		g_sink_count != 1) { forma_window_destroy(window); return 63; }

	/* Отписка flag-подписчика: доставка второму восстанавливается. */
	if (!forma_window_off(window, flag_sub)) { forma_window_destroy(window); return 65; }
	forma_test_calls_reset();
	g_sink_count = 0;
	forma_test_push_key(SDLK_B, true);
	forma_window_render(window);
	if (forma_test_calls_for(FORMA_EVENT_KEY_DOWN, (void *)2) != 1 ||
		g_sink_count != 1) { forma_window_destroy(window); return 67; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. отписка во время доставки: отложена ---------- */

typedef struct {
	FormaWindow *window;
	FormaSubscription sub_b;
	FormaSubscription sub_self;
} OffContext;

static void forma_test_off_during_cb(FormaEvent *event, void *userdata) {
	OffContext *ctx = userdata;
	/* Отписка B и собственной подписки: обе отложены - B не получает ни
	 * текущее событие, ни последующие кадра, собственная подписка тоже. */
	forma_window_off(ctx->window, ctx->sub_b);
	forma_window_off(ctx->window, ctx->sub_self);
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static int test_off_during_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win off");
	if (!window) return 70;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 71; }

	forma_window_render(window);
	OffContext ctx = {0};
	ctx.window = window;
	FormaSubscription sub_a = 0, sub_b = 0;
	sub_a = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_off_during_cb, &ctx);
	sub_b = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)2);
	if (!sub_a || !sub_b) { forma_window_destroy(window); return 72; }
	ctx.sub_b = sub_b;
	ctx.sub_self = sub_a;

	/* Два KEY_DOWN в одном кадре: первое событие доставлено подписчику A
	 * (который отписал B и себя), второе никому. */
	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_test_push_key(SDLK_B, true);
	forma_window_render(window);
	if (g_call_count != 1 || g_calls[0].userdata != &ctx) { forma_window_destroy(window); return 73; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. подписка во время доставки: со следующего события ---------- */

typedef struct {
	FormaWindow *window;
	FormaSubscription created;
} SubContext;

static void forma_test_subscribe_during_cb(FormaEvent *event, void *userdata) {
	SubContext *ctx = userdata;
	if (!ctx->created)
		ctx->created = forma_window_on(ctx->window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)2);
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static int test_subscribe_during_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI win sub-during");
	if (!window) return 80;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 81; }

	forma_window_render(window);
	SubContext ctx = {0};
	ctx.window = window;
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_subscribe_during_cb, &ctx)) {
		forma_window_destroy(window);
		return 82;
	}

	/* Два KEY_DOWN в одном кадре: новая подписка не получает текущее
	 * событие, но получает второе событие того же кадра. */
	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_test_push_key(SDLK_B, true);
	forma_window_render(window);
	if (!ctx.created) { forma_window_destroy(window); return 83; }
	if (g_call_count != 3 ||
		g_calls[0].userdata != &ctx || g_calls[1].userdata != &ctx ||
		g_calls[2].userdata != (void *)2) { forma_window_destroy(window); return 84; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. rejection матрица уровней ---------- */

static int test_level_rejections(void) {
	FormaWindow *window = forma_test_window("FormaGUI win levels");
	if (!window) return 90;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 91; }

	forma_window_render(window);
	/* widget-level типы forma_window_on отклоняет. */
	if (forma_window_on(window, FORMA_EVENT_MOUSE_MOVE, forma_test_record_cb, (void *)1) != 0 ||
		forma_window_on(window, FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)1) != 0 ||
		forma_window_on(window, FORMA_EVENT_DRAG_START, forma_test_record_cb, (void *)1) != 0 ||
		forma_window_on(window, FORMA_EVENT_TEXT_INPUT, NULL, (void *)1) != 0) {
		forma_window_destroy(window);
		return 92;
	}
	/* EVT-30: KEY_DOWN/KEY_UP/TEXT_INPUT допускаются на виджете (доставка —
	 * фокус-виджету после window-подписок); остальные window-level типы
	 * forma_widget_on по-прежнему отклоняет. */
	if (forma_widget_on(rows[0], FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1) == 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_KEY_UP, forma_test_record_cb, (void *)1) == 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_TEXT_INPUT, forma_test_record_cb, (void *)1) == 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_WINDOW_RESIZED, forma_test_record_cb, (void *)1) != 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_WINDOW_MINIMIZED, forma_test_record_cb, (void *)1) != 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_WINDOW_MAXIMIZED, forma_test_record_cb, (void *)1) != 0 ||
		forma_widget_on(rows[0], FORMA_EVENT_WINDOW_RESTORED, forma_test_record_cb, (void *)1) != 0) {
		forma_window_destroy(window);
		return 93;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. off: повторная и неверная отписка ---------- */

static int test_off_invalid(void) {
	FormaWindow *window = forma_test_window("FormaGUI win off-invalid");
	if (!window) return 100;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 101; }

	forma_window_render(window);
	if (forma_window_off(window, 0) ||
		forma_window_off(window, 987654321) ||
		forma_window_off(NULL, 1)) { forma_window_destroy(window); return 102; }

	FormaSubscription sub = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1);
	if (!sub) { forma_window_destroy(window); return 103; }
	if (!forma_window_off(window, sub)) { forma_window_destroy(window); return 104; }
	if (forma_window_off(window, sub)) { forma_window_destroy(window); return 105; }

	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 106; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. чужой windowID: событие не доходит ---------- */

static int test_foreign_window_id_filtered(void) {
	FormaWindow *window = forma_test_window("FormaGUI win foreign");
	if (!window) return 110;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 111; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 112;
	}

	/* windowID, не принадлежащий ни одному окну FormaGUI: событие
	 * отфильтровано платформенным слоем. */
	forma_test_calls_reset();
	forma_test_push_key_id(SDLK_A, 12345, true);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 113; }

	/* Контроль: то же событие с windowID 0 доходит. */
	forma_test_push_key_id(SDLK_A, 0, true);
	forma_window_render(window);
	if (g_call_count != 1) { forma_window_destroy(window); return 114; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. OOM роста массива window-подписок ---------- */

static void *forma_test_oom_alloc(void *ptr, size_t size) {
	if (size > 8 * sizeof(FormaEventSubscriptionEntry)) return NULL;
	return realloc(ptr, size);
}

static int test_window_subs_oom(void) {
	FormaWindow *window = forma_test_window("FormaGUI win oom");
	if (!window) return 120;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 121; }

	forma_window_render(window);

	/* Начальная ёмкость 8: восемь подписок проходят, девятая требует роста -
	 * хук отклоняет, forma_window_on возвращает 0. */
	for (int i = 0; i < 8; i++) {
		if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)(size_t)(i + 1))) {
			forma_window_destroy(window);
			return 122;
		}
	}
	forma_widget_subscription_alloc_hook = forma_test_oom_alloc;
	if (forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)9) != 0) {
		forma_widget_subscription_alloc_hook = NULL;
		forma_window_destroy(window);
		return 123;
	}
	forma_widget_subscription_alloc_hook = NULL;

	/* Существующие подписки целы: клавиша доставлена восьми. */
	forma_test_calls_reset();
	forma_test_push_key(SDLK_A, true);
	forma_window_render(window);
	if (g_call_count != 8) { forma_window_destroy(window); return 124; }

	/* После снятия хука рост проходит: девятая подписка живёт. */
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_record_cb, (void *)9)) {
		forma_window_destroy(window);
		return 125;
	}
	forma_test_calls_reset();
	forma_test_push_key(SDLK_B, true);
	forma_window_render(window);
	if (g_call_count != 9) { forma_window_destroy(window); return 126; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_window_events(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_key_delivery())) { fprintf(stderr, "test_key_delivery: FAIL %d\n", code); return code; }
	if ((code = test_text_input_delivery())) { fprintf(stderr, "test_text_input_delivery: FAIL %d\n", code); return code; }
	if ((code = test_window_focus_delivery())) { fprintf(stderr, "test_window_focus_delivery: FAIL %d\n", code); return code; }
	if ((code = test_window_resized_delivery())) { fprintf(stderr, "test_window_resized_delivery: FAIL %d\n", code); return code; }
	if ((code = test_close_requested_delivery())) { fprintf(stderr, "test_close_requested_delivery: FAIL %d\n", code); return code; }
	if ((code = test_close_requested_prevent())) { fprintf(stderr, "test_close_requested_prevent: FAIL %d\n", code); return code; }
	if ((code = test_close_multiple_requests_prevent())) { fprintf(stderr, "test_close_multiple_requests_prevent: FAIL %d\n", code); return code; }
	if ((code = test_close_oom_no_delivery())) { fprintf(stderr, "test_close_oom_no_delivery: FAIL %d\n", code); return code; }
	if ((code = test_window_state_delivery())) { fprintf(stderr, "test_window_state_delivery: FAIL %d\n", code); return code; }
	if ((code = test_window_state_handled_prevent())) { fprintf(stderr, "test_window_state_handled_prevent: FAIL %d\n", code); return code; }
	if ((code = test_window_state_get_state_actual())) { fprintf(stderr, "test_window_state_get_state_actual: FAIL %d\n", code); return code; }
	if ((code = test_request_close_no_prevent())) { fprintf(stderr, "test_request_close_no_prevent: FAIL %d\n", code); return code; }
	if ((code = test_request_close_prevent())) { fprintf(stderr, "test_request_close_prevent: FAIL %d\n", code); return code; }
	if ((code = test_request_close_coalescing())) { fprintf(stderr, "test_request_close_coalescing: FAIL %d\n", code); return code; }
	if ((code = test_request_close_from_callback())) { fprintf(stderr, "test_request_close_from_callback: FAIL %d\n", code); return code; }
	if ((code = test_multiple_subscribers_order())) { fprintf(stderr, "test_multiple_subscribers_order: FAIL %d\n", code); return code; }
	if ((code = test_handled_stops_delivery())) { fprintf(stderr, "test_handled_stops_delivery: FAIL %d\n", code); return code; }
	if ((code = test_off_during_delivery())) { fprintf(stderr, "test_off_during_delivery: FAIL %d\n", code); return code; }
	if ((code = test_subscribe_during_delivery())) { fprintf(stderr, "test_subscribe_during_delivery: FAIL %d\n", code); return code; }
	if ((code = test_level_rejections())) { fprintf(stderr, "test_level_rejections: FAIL %d\n", code); return code; }
	if ((code = test_off_invalid())) { fprintf(stderr, "test_off_invalid: FAIL %d\n", code); return code; }
	if ((code = test_foreign_window_id_filtered())) { fprintf(stderr, "test_foreign_window_id_filtered: FAIL %d\n", code); return code; }
	if ((code = test_window_subs_oom())) { fprintf(stderr, "test_window_subs_oom: FAIL %d\n", code); return code; }
	printf("test_window_events: OK\n");
	return 0;
}
