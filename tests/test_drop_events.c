#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * Drag & Drop -> Event Core (Phase 3): DROP_FILE/DROP_TEXT как window-level
 * события (target NONE). Инъекция SDL_PushEvent (windowID 0 проходит фильтр
 * чужих окон, как в test_window_events).
 *
 * Строка payload'а копируется платформой в кадровое хранилище: событие
 * валидно до следующего frame_begin (тот же контракт, что TEXT_INPUT).
 * Координаты - логические (физические / UI scale); на тестовой машине без
 * масштабирования совпадают с физическими, проверяются >= 0.
 */

#define FORMA_TEST_CALLS_MAX 64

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

static void forma_test_push_drop(SDL_EventType type, const char *data,
	float x, float y, Uint32 window_id) {
	SDL_Event event;
	SDL_zero(event);
	event.type = type;
	event.drop.windowID = window_id;
	event.drop.x = x;
	event.drop.y = y;
	event.drop.data = data;
	SDL_PushEvent(&event);
}

static int test_drop_delivery(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI drop"), .width = 320, .height = 240
	));
	if (!window) return 1;

	if (!forma_window_on(window, FORMA_EVENT_DROP_FILE, forma_test_record_cb, (void *)1) ||
		!forma_window_on(window, FORMA_EVENT_DROP_TEXT, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 2;
	}

	static const char file_a[] = "H:/tmp/forma-a.png";
	static const char file_b[] = "H:/tmp/forma-b.txt";
	static const char text_payload[] = "forma drop payload";

	forma_test_calls_reset();
	forma_test_push_drop(SDL_EVENT_DROP_BEGIN, NULL, 0, 0, 0);
	forma_test_push_drop(SDL_EVENT_DROP_FILE, file_a, 100.0f, 50.0f, 0);
	forma_test_push_drop(SDL_EVENT_DROP_FILE, file_b, 110.0f, 60.0f, 0);
	forma_test_push_drop(SDL_EVENT_DROP_TEXT, text_payload, 120.0f, 70.0f, 0);
	forma_test_push_drop(SDL_EVENT_DROP_COMPLETE, NULL, 0, 0, 0);
	forma_window_render(window);

	/* BEGIN/COMPLETE не превращаются в события Forma; доставляются ровно
	 * три payload-события в порядке SDL-очереди. */
	if (g_call_count != 3) { forma_window_destroy(window); return 3; }

	FormaEvent *first = &g_calls[0].event;
	if (first->type != FORMA_EVENT_DROP_FILE || first->target != NULL ||
		first->target_kind != FORMA_EVENT_TARGET_NONE || !first->target_enabled ||
		first->handled || first->default_prevented ||
		strcmp(first->as.drop.data, file_a) != 0 ||
		first->as.drop.x < 0.0f || first->as.drop.y < 0.0f ||
		g_calls[0].userdata != (void *)1) { forma_window_destroy(window); return 4; }

	FormaEvent *second = &g_calls[1].event;
	if (second->type != FORMA_EVENT_DROP_FILE ||
		strcmp(second->as.drop.data, file_b) != 0) { forma_window_destroy(window); return 5; }

	FormaEvent *third = &g_calls[2].event;
	if (third->type != FORMA_EVENT_DROP_TEXT ||
		strcmp(third->as.drop.data, text_payload) != 0 ||
		g_calls[2].userdata != (void *)2) { forma_window_destroy(window); return 6; }

	/* Строки не переиспользуются между кадрами: следующий кадр с новым
	 * файлом не повреждает доставку. */
	forma_test_calls_reset();
	forma_test_push_drop(SDL_EVENT_DROP_FILE, file_a, 0.0f, 0.0f, 0);
	forma_window_render(window);
	if (g_call_count != 1 || strcmp(g_calls[0].event.as.drop.data, file_a) != 0) {
		forma_window_destroy(window);
		return 7;
	}

	forma_window_destroy(window);
	return 0;
}

static int test_drop_foreign_window_filtered(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI drop foreign"), .width = 320, .height = 240
	));
	if (!window) return 1;

	if (!forma_window_on(window, FORMA_EVENT_DROP_FILE, forma_test_record_cb, (void *)1)) {
		forma_window_destroy(window);
		return 2;
	}

	forma_test_calls_reset();
	forma_test_push_drop(SDL_EVENT_DROP_FILE, "H:/tmp/foreign.png", 10.0f, 10.0f, 5);
	forma_window_render(window);
	if (g_call_count != 0) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

static int test_drop_unsubscribed_no_crash(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI drop silent"), .width = 320, .height = 240
	));
	if (!window) return 1;

	forma_test_push_drop(SDL_EVENT_DROP_FILE, "H:/tmp/unsub.png", 1.0f, 1.0f, 0);
	forma_test_push_drop(SDL_EVENT_DROP_TEXT, "unsub", 1.0f, 1.0f, 0);
	forma_window_render(window);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

static int test_drop_widget_level_rejected(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI drop levels"), .width = 320, .height = 240
	));
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	forma_window_render(window);

	/* Window-level типы widget-подписке не разрешены (симметрия правил 0.9.1). */
	if (forma_widget_on(root, FORMA_EVENT_DROP_FILE, forma_test_record_cb, NULL)) { forma_window_destroy(window); return 3; }
	if (forma_widget_on(root, FORMA_EVENT_DROP_TEXT, forma_test_record_cb, NULL)) { forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_drop_events(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_drop_delivery())) { fprintf(stderr, "test_drop_delivery: FAIL %d\n", code); return code; }
	if ((code = test_drop_foreign_window_filtered())) { fprintf(stderr, "test_drop_foreign_window_filtered: FAIL %d\n", code); return code; }
	if ((code = test_drop_unsubscribed_no_crash())) { fprintf(stderr, "test_drop_unsubscribed_no_crash: FAIL %d\n", code); return code; }
	if ((code = test_drop_widget_level_rejected())) { fprintf(stderr, "test_drop_widget_level_rejected: FAIL %d\n", code); return code; }
	printf("test_drop_events: OK\n");
	return 0;
}
