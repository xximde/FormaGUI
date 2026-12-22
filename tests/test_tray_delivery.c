#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_tray_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * D07: доставка кликов tray как владеющая задача очереди forma_window_post.
 * FormaTrayDelivery выделяется в platform callback и освобождается только
 * телом задачи; до фикса отмена доставки (drop очереди при destroy окна,
 * остаток flush с destroy_pending) текла структурой доставки и task-ref
 * tray. Протокол: живой счётчик аллокаций библиотеки через shim-хуки
 * forma_test_instrumented_oom (см. forma_alloc_shim.h), сценарий чист,
 * если повтор вернул счётчик к значению первого прогона. Аллокации SDL в
 * счёт не попадают (SDL собирается без шима), поэтому шум от device events
 * SDL исчезает. Повтор с ненулевой дельтой переносится (watch + до 4
 * попыток), чистый повтор обязан совпасть точно.
 *
 * Сценарии: доставка выполнена flush до destroy; pending-доставка при
 * destroy без flush; два pending; forma_tray_destroy с pending без flush
 * (drop снимает последний ref - tray освобождается в drop, tray уже
 * unlink); forma_tray_destroy с pending и flush (callback по task-ref).
 */

/* ---------- обёртки аллокатора ---------- */

#include "forma_alloc_hooks.h"
#include "forma_test_fixture.h"

static long g_live;

static void *fixture_malloc(size_t size, void *site) {
	(void)site;
	void *ptr = malloc(size);
	if (ptr) g_live++;
	return ptr;
}

static void *fixture_calloc(size_t nmemb, size_t size, void *site) {
	(void)site;
	void *ptr = calloc(nmemb, size);
	if (ptr) g_live++;
	return ptr;
}

static void *fixture_realloc(void *ptr, size_t size, void *site) {
	(void)site;
	if (ptr) g_live--;
	void *out = realloc(ptr, size);
	if (out) g_live++;
	return out;
}

static void fixture_free(void *ptr) {
	if (ptr) g_live--;
	free(ptr);
}

static const forma_test_alloc_vtable s_fixture_vtable = {
	fixture_malloc, fixture_calloc, fixture_realloc, fixture_free,
};

/* ---------- каркас ---------- */

static int g_calls;

static void forma_test_entry_cb(FormaTray *tray, uint32_t entry_id, bool checked, void *userdata) {
	(void)tray; (void)checked; (void)userdata;
	if (entry_id == 0) g_calls++;
}

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 320, .height = 240
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaTray *forma_test_tray(FormaWindow *window) {
	FormaTrayEntryConfig entries[] = {
		{.type = FORMA_TRAY_BUTTON, .label = forma_string("one"), .callback = forma_test_entry_cb},
		{.type = FORMA_TRAY_BUTTON, .label = forma_string("two"), .callback = forma_test_entry_cb},
	};
	return forma_window_tray_create(window, forma_tray_config(
		.tooltip = forma_string("d07"), .entries = entries, .entry_count = 2
	));
}

static void forma_test_post_click(FormaTray *tray, uint32_t entry_id) {
	/* Прямой вызов platform callback: идентичен пути SDL tray-клика
	 * (callback -> malloc delivery -> refs++ -> post). */
	forma_tray_platform_callback(tray, entry_id, false);
}

static volatile long g_device_events;

static bool SDLCALL forma_test_device_watch(void *userdata, SDL_Event *event) {
	(void)userdata;
	switch (event->type) {
	case SDL_EVENT_MOUSE_ADDED:
	case SDL_EVENT_MOUSE_REMOVED:
	case SDL_EVENT_KEYBOARD_ADDED:
	case SDL_EVENT_KEYBOARD_REMOVED:
		g_device_events++;
		break;
	default:
		break;
	}
	return true;
}

static int forma_test_scenario(int (*scenario)(void), const char *name) {
	/* Протокол стабильности: первый прогон оседает одноразовыми ленивыми
	 * кэшами SDL/библиотеки, повторный обязан вернуть счётчик к значению
	 * первого - постоянный прирост в повторе означает утечку сценария. */
	int code = scenario();
	if (code) {
		fprintf(stderr, "%s: FAIL %d (live %ld)\n", name, code, g_live);
		return 1;
	}
	/* Диагноз флакуляции: SDL3 на Windows ведёт учёт raw-input устройств
	 * (SDL_windowsevents.c: GetDeviceName + SDL_AddMouse strdup имени +
	 * SDL_EVENT_MOUSE/KEYBOARD_ADDED в pooled-очередь событий): старт/
	 * пересоздание окна сопровождается событиями перечисления HID и
	 * одноразовыми ростами ленивых буферов SDL, чей поллинг внутри
	 * прогона даёт двунаправленный шум счётчика - трассировка блоков
	 * показала строки имён устройств вида "SEMICO USB Gaming ...".
	 * Такой шум - не утечка сценария: повтор с событиями устройств или
	 * ненулевой дельтой переносится на следующий (до 4 попыток);
	 * чистый повтор обязан совпасть точно. Реальная утечка не совпадает
	 * ни в одном повторе и ловится, в том числе в 1 блок. */
	if (SDL_AddEventWatch(forma_test_device_watch, NULL)) {
		for (int attempt = 0; attempt < 4; attempt++) {
			long settled = g_live;
			long delta;
			g_device_events = 0;
			code = scenario();
			if (code) {
				SDL_RemoveEventWatch(forma_test_device_watch, NULL);
				fprintf(stderr, "%s: FAIL %d on repeat %d (live %ld)\n", name, code, attempt + 1, g_live);
				return 2;
			}
			delta = g_live - settled;
			if (delta == 0 && !g_device_events) {
				SDL_RemoveEventWatch(forma_test_device_watch, NULL);
				return 0;
			}
			fprintf(stderr, "%s: repeat %d unstable (delta %ld, device events %ld), re-baseline\n", name, attempt + 1, delta, g_device_events);
		}
		SDL_RemoveEventWatch(forma_test_device_watch, NULL);
		fprintf(stderr, "%s: LEAK unstable across 4 repeats (live %ld)\n", name, g_live);
		return 3;
	}
	long settled = g_live;
	code = scenario();
	if (code) {
		fprintf(stderr, "%s: FAIL %d on repeat (live %ld)\n", name, code, g_live);
		return 2;
	}
	if (g_live != settled) {
		fprintf(stderr, "%s: LEAK repeat live %ld -> %ld (delta %ld)\n", name, settled, g_live, g_live - settled);
		return 3;
	}
	return 0;
}

/* ---------- сценарии ---------- */

/* Обычная доставка: pending-задача выполняется flush-ом следующего render. */
static int scenario_delivered(void) {
	FormaWindow *window = forma_test_window("tray delivered");
	if (!window) return 1;
	FormaTray *tray = forma_test_tray(window);
	if (!tray) { forma_window_destroy(window); return 2; }
	forma_window_render(window);
	forma_window_render(window);

	g_calls = 0;
	forma_test_post_click(tray, 0);
	forma_window_render(window);
	if (g_calls != 1) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

/* D07: pending-доставка и destroy окна без flush - задача отменяется,
 * delivery и task-ref освобождаются dtor-ом drop-а. */
static int scenario_destroy_with_pending(void) {
	FormaWindow *window = forma_test_window("tray pending destroy");
	if (!window) return 1;
	FormaTray *tray = forma_test_tray(window);
	if (!tray) { forma_window_destroy(window); return 2; }
	forma_window_render(window);
	forma_window_render(window);

	g_calls = 0;
	forma_test_post_click(tray, 0);
	forma_test_post_click(tray, 1);
	if (!forma_window_wait_event(window, 0)) { forma_window_destroy(window); return 3; }
	forma_window_destroy(window);
	if (g_calls != 0) return 4;
	return 0;
}

/* forma_tray_destroy с pending без flush: owner-ref снят, drop снимает
 * последний (task) ref - tray освобождается внутри drop-а. */
static int scenario_tray_destroyed_pending_no_flush(void) {
	FormaWindow *window = forma_test_window("tray destroyed pending");
	if (!window) return 1;
	FormaTray *tray = forma_test_tray(window);
	if (!tray) { forma_window_destroy(window); return 2; }
	forma_window_render(window);

	g_calls = 0;
	forma_test_post_click(tray, 0);
	forma_tray_destroy(tray);
	forma_window_destroy(window);
	if (g_calls != 0) return 3;
	return 0;
}

/* forma_tray_destroy с pending и flush: callback выполняется по task-ref
 * (живой FormaTray, platform-операции отклонены), затем tray освобождается. */
static int scenario_tray_destroyed_pending_flush(void) {
	FormaWindow *window = forma_test_window("tray destroyed flush");
	if (!window) return 1;
	FormaTray *tray = forma_test_tray(window);
	if (!tray) { forma_window_destroy(window); return 2; }
	forma_window_render(window);

	g_calls = 0;
	forma_test_post_click(tray, 0);
	forma_tray_destroy(tray);
	forma_window_render(window);
	if (g_calls != 1) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

/* Окно без tray: базовая балансировка очереди задач. */
static int scenario_plain(void) {
	FormaWindow *window = forma_test_window("tray plain");
	if (!window) return 1;
	forma_window_render(window);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_tray_delivery(int argc, char **argv) {
	(void)argc;
	(void)argv;
	forma_test_fixture_install(&s_fixture_vtable);
	/* Прогрев ленивых кэшей SDL и tray-платформы до измерений (первый
	 * SDL_CreateTray/уничтожение оставляют живые блоки). */
	if (scenario_delivered()) return 1;

	int failures = 0;
	failures += forma_test_scenario(scenario_plain, "scenario_plain");
	failures += forma_test_scenario(scenario_delivered, "scenario_delivered");
	failures += forma_test_scenario(scenario_destroy_with_pending, "scenario_destroy_with_pending");
	failures += forma_test_scenario(scenario_tray_destroyed_pending_no_flush, "scenario_tray_destroyed_pending_no_flush");
	failures += forma_test_scenario(scenario_tray_destroyed_pending_flush, "scenario_tray_destroyed_pending_flush");
	if (failures) {
		fprintf(stderr, "test_tray_delivery: FAIL (%d scenarios)\n", failures);
		return 1;
	}
	printf("test_tray_delivery: OK\n");
	return 0;
}
