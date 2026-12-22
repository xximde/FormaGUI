#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Popup ownership при уничтожении Window: forma_window_cleanup освобождает
 * все popup-компоненты реестра popups_head (структуру popup, content-хост
 * с поддеревом, overlay, mouse-observer, window-подписку).
 *
 * Протокол: живой счётчик аллокаций библиотеки через shim-хуки
 * forma_test_instrumented_oom (см. forma_alloc_shim.h). Сценарий чист, если
 * счётчик вернулся к значению до цикла create/destroy. Аллокации SDL в счёт
 * не попадают (SDL собирается без шима), поэтому шум от device events SDL
 * исчезает; одноразовые ленивые кэши библиотеки прогреваются до измерений
 * отдельным циклом с пачкой push. Повтор с ненулевой дельтой переносится
 * (watch + до 4 попыток), чистый повтор обязан совпасть точно.
 *
 * Сценарии: окно без popup (базовая балансировка); popup без bounds и
 * открытый popup без явного destroy; несколько popup (plain/modal/anchor);
 * explicit forma_popup_destroy до destroy окна; popup с детьми; destroy
 * popup из колбэка dispatch; destroy popup из on_click внутри
 * overlay-render (defer_free path); deferred-oom: отказ роста очереди
 * defer_free не теряет popup (D12, spill-буфер); anchor удалён
 * (auto-close); повторные окна после полного destroy.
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

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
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
	event.key.mod = SDL_KMOD_NONE;
	event.key.down = down;
	event.key.repeat = false;
	SDL_PushEvent(&event);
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

static int scenario_plain(void) {
	FormaWindow *window = forma_test_window("popup plain");
	if (!window) return 1;
	forma_window_render(window);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* popup без bounds (overlay ещё не создавался) + открытый popup; окно
 * уничтожается без явного forma_popup_destroy. */
static int scenario_implicit_destroy(void) {
	FormaWindow *window = forma_test_window("popup implicit");
	if (!window) return 1;
	FormaPopup *never = forma_popup_create(window, NULL);
	if (!never) return 2;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 3;
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) return 4;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("panel item")));
	if (!label || !forma_widget_add(host, label)) return 5;
	if (!forma_popup_set_bounds(popup, 40.0f, 30.0f, 200.0f, 120.0f)) return 6;
	if (!forma_popup_open(popup)) return 7;
	forma_window_render(window);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* три popup: открытый plain, открытый modal, открытый anchored. */
static int scenario_multiple_modal_anchor(void) {
	FormaWindow *window = forma_test_window("popup multi");
	if (!window) return 1;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *anchor = forma_button_create(window, forma_button_config(
		.text = forma_string("anchor"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)));
	if (!anchor || !forma_widget_add(root, anchor)) return 2;
	forma_window_render(window);

	FormaPopup *plain = forma_popup_create(window, NULL);
	if (!plain) return 3;
	if (!forma_popup_set_bounds(plain, 10.0f, 10.0f, 150.0f, 80.0f)) return 4;
	if (!forma_popup_open(plain)) return 5;

	FormaPopup *modal = forma_popup_create(window, forma_popup_config(.modal = forma_bool(true)));
	if (!modal) return 6;
	if (!forma_popup_set_bounds(modal, 120.0f, 100.0f, 160.0f, 90.0f)) return 7;
	if (!forma_popup_open(modal)) return 8;

	FormaPopup *anchored = forma_popup_create(window, NULL);
	if (!anchored) return 9;
	if (!forma_popup_set_anchor(anchored, anchor)) return 10;
	if (!forma_popup_set_bounds(anchored, 110.0f, 50.0f, 140.0f, 70.0f)) return 11;
	if (!forma_popup_open(anchored)) return 12;
	forma_window_render(window);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* explicit forma_popup_destroy обоих popup до destroy окна. */
static int scenario_explicit_destroy(void) {
	FormaWindow *window = forma_test_window("popup explicit");
	if (!window) return 1;
	FormaPopup *first = forma_popup_create(window, NULL);
	FormaPopup *second = forma_popup_create(window, NULL);
	if (!first || !second) return 2;
	if (!forma_popup_set_bounds(first, 10.0f, 10.0f, 150.0f, 80.0f)) return 3;
	if (!forma_popup_open(first)) return 4;
	if (!forma_popup_set_bounds(second, 20.0f, 20.0f, 150.0f, 80.0f)) return 5;
	if (!forma_popup_open(second)) return 6;
	forma_window_render(window);
	if (!forma_popup_destroy(first)) return 7;
	if (!forma_popup_destroy(second)) return 8;
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* popup с детьми (label + кнопка), панель открыта; окно уничтожается. */
static int scenario_popup_children(void) {
	FormaWindow *window = forma_test_window("popup children");
	if (!window) return 1;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 2;
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) return 3;
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("title")));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("close"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(30.0f)));
	if (!label || !button || !forma_widget_add(host, label) || !forma_widget_add(host, button)) return 4;
	if (!forma_popup_set_bounds(popup, 30.0f, 30.0f, 220.0f, 120.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* destroy popup из колбэка dispatch (window KEY_DOWN): структура
 * освобождается сразу (overlays.rendering false), content-поддерево
 * уходит в deferred removal mutation scope кадра. */
static void forma_test_dispatch_destroy_popup(FormaEvent *event, void *userdata) {
	(void)event;
	(void)forma_popup_destroy((FormaPopup *)userdata);
}

static int scenario_destroy_from_dispatch(void) {
	FormaWindow *window = forma_test_window("popup dispatch destroy");
	if (!window) return 1;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 2;
	if (!forma_popup_set_bounds(popup, 40.0f, 30.0f, 200.0f, 120.0f)) return 3;
	if (!forma_popup_open(popup)) return 4;
	forma_window_render(window);
	FormaOverlayId overlay_id = ((FormaPopup *)popup)->overlay_id;
	if (!overlay_id) return 5;
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_dispatch_destroy_popup, popup)) return 6;

	forma_test_push_key(SDLK_D, true);
	forma_window_render(window);
	/* overlay снят; popup-структура освобождена - обращаемся только по id. */
	if (forma_overlay_is_open(&window->overlays, overlay_id)) return 7;
	forma_test_push_key(SDLK_D, false);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* destroy popup из on_click кнопки внутри панели: forma_overlay_render
 * активна, финализация откладывается до конца overlay-render (defer_free). */
static FormaPopup *g_overlay_popup;
static void forma_test_click_destroy_popup(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	(void)forma_popup_destroy(g_overlay_popup);
}

static int scenario_destroy_from_overlay_render(void) {
	FormaWindow *window = forma_test_window("popup overlay destroy");
	if (!window) return 1;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 2;
	g_overlay_popup = popup;
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) return 3;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("destroy"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f),
		.on_click = forma_test_click_destroy_popup));
	if (!button || !forma_widget_add(host, button)) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 10.0f, 200.0f, 120.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);
	FormaOverlayId overlay_id = ((FormaPopup *)popup)->overlay_id;
	if (!overlay_id) return 7;

	/* Клик по кнопке панели: позиция курсора + DOWN в одном кадре;
	 * on_click срабатывает в кадре нажатия (инъекция по кадрам).
	 * Инъекция идёт в физических пикселях SDL, платформа делит их на
	 * ui_scale при захвате (sdl3.c), поэтому точку клика считаем от
	 * логических границ кнопки и ui_scale снапшота последнего кадра. */
	FormaRect bounds;
	if (!forma_widget_get_bounds(button, &bounds)) return 8;
	FormaRawEventBatch batch = forma_platform_raw_events(window->platform);
	if (!(batch.ui_scale > 0.0f) || !isfinite(batch.ui_scale)) return 9;
	float cx = (bounds.x + bounds.width * 0.5f) * batch.ui_scale;
	float cy = (bounds.y + bounds.height * 0.5f) * batch.ui_scale;
	forma_test_push_motion(cx, cy);
	forma_test_push_button(SDL_BUTTON_LEFT, true, cx, cy);
	forma_window_render(window);
	if (forma_overlay_is_open(&window->overlays, overlay_id)) return 10;
	forma_test_push_button(SDL_BUTTON_LEFT, false, cx, cy);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* D12: destroy popup из on_click в overlay-render при отказе роста очереди
 * deferred-free. До фикса отказ realloc терял запись - popup-структура и
 * content-поддерево не освобождались никогда (утечка в 2+ блока, ловится
 * протоколом счётчика). Фикс: владение переносится в spill-буфер без
 * аллокации и доживает до flush в конце overlay-render. Проверяется и сам
 * факт инъекции: рост очереди обязан был attempted и отказан, иначе
 * сценарий пуст. */
static long g_defer_growth_attempts;
static int g_defer_fail;

static void *forma_test_defer_alloc(void *ptr, size_t size) {
	g_defer_growth_attempts++;
	if (g_defer_fail) return NULL;
	return forma_test_realloc(ptr, size);
}

static int scenario_deferred_oom(void) {
	g_defer_growth_attempts = 0;
	g_defer_fail = 0;
	FormaWindow *window = forma_test_window("popup defer oom");
	if (!window) return 1;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 2;
	g_overlay_popup = popup;
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) return 3;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("destroy"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f),
		.on_click = forma_test_click_destroy_popup));
	if (!button || !forma_widget_add(host, button)) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 10.0f, 200.0f, 120.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);
	FormaOverlayId overlay_id = ((FormaPopup *)popup)->overlay_id;
	if (!overlay_id) return 7;
	FormaRawEventBatch batch = forma_platform_raw_events(window->platform);
	if (!(batch.ui_scale > 0.0f) || !isfinite(batch.ui_scale)) return 8;
	FormaRect bounds;
	if (!forma_widget_get_bounds(button, &bounds)) return 8;
	float cx = (bounds.x + bounds.width * 0.5f) * batch.ui_scale;
	float cy = (bounds.y + bounds.height * 0.5f) * batch.ui_scale;

	forma_overlay_alloc_hook = forma_test_defer_alloc;
	g_defer_fail = 1;
	forma_test_push_motion(cx, cy);
	forma_test_push_button(SDL_BUTTON_LEFT, true, cx, cy);
	forma_window_render(window);
	forma_overlay_alloc_hook = NULL;
	g_defer_fail = 0;
	if (forma_overlay_is_open(&window->overlays, overlay_id)) return 9;
	forma_test_push_button(SDL_BUTTON_LEFT, false, cx, cy);
	forma_window_render(window);
	if (g_defer_growth_attempts < 1) return 10;

	forma_window_destroy(window);
	return 0;
}

/* WIN-18/MEM-07: переполнение очереди deferred-free при OOM роста —
 * spill(8), затем overflow-цепочка: запись не теряется, деструктор
 * исполняется ровно один раз на flush. Потеря возможна только при отказе
 * узла цепочки и больше не тихая: одна journal-запись
 * OVERLAY_DEFERRED_DROPPED на непрерывную полосу отказов и накопительный
 * deferred_drop_count (value = счётчик на момент потери). */
static int g_ovfl_fail_growth;
static int g_ovfl_fail_node;
static long g_ovfl_dtor_calls;
static long g_ovfl_obj_live;

static void *forma_test_ovfl_alloc(void *ptr, size_t size) {
	if (ptr && g_ovfl_fail_growth) return NULL;
	if (!ptr && size == sizeof(FormaOverlayDeferredOverflow) && g_ovfl_fail_node) return NULL;
	return forma_test_realloc(ptr, size);
}

static void forma_test_ovfl_free_obj(void *obj) {
	g_ovfl_dtor_calls++;
	forma_test_free(obj);
	g_ovfl_obj_live--;
}

static void forma_test_ovfl_noop(void *obj) {
	(void)obj;
	g_ovfl_dtor_calls++;
}

static size_t count_drop_records(void) {
	FormaDiagRecord recs[512];
	size_t n = forma_diag_journal_snapshot(recs, 512);
	size_t hits = 0;
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED) hits++;
	return hits;
}

static unsigned long long last_drop_value(void) {
	FormaDiagRecord recs[512];
	size_t n = forma_diag_journal_snapshot(recs, 512);
	for (size_t i = n; i > 0; i--)
		if (recs[i - 1].reason == FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED)
			return (unsigned long long)recs[i - 1].value;
	return 0;
}

static int scenario_overflow_chain(void) {
	FormaWindow *window = forma_test_window("popup overflow chain");
	if (!window) return 1;
	FormaOverlayManager *m = &window->overlays;
	g_ovfl_fail_growth = 0;
	g_ovfl_fail_node = 0;
	g_ovfl_dtor_calls = 0;
	g_ovfl_obj_live = 0;
	int rc = 0;

	/* Фаза A: рост очереди отказывает с полного кольца (ёмкость 4 на
	 * первом defer), узлы цепочки живы — 4 очередь + 8 spill +
	 * 3 overflow, все 15 доходят до деструктора. */
	for (int i = 0; i < 4; i++) {
		void *obj = forma_test_malloc(16);
		if (!obj) { rc = 2; break; }
		g_ovfl_obj_live++;
		forma_overlay_defer_free(m, obj, forma_test_ovfl_free_obj);
	}
	if (rc) goto out;
	forma_overlay_alloc_hook = forma_test_ovfl_alloc;
	g_ovfl_fail_growth = 1;
	for (int i = 0; i < 11; i++) {
		void *obj = forma_test_malloc(16);
		if (!obj) { rc = 3; break; }
		g_ovfl_obj_live++;
		forma_overlay_defer_free(m, obj, forma_test_ovfl_free_obj);
	}
	if (rc) goto out;
	if (m->deferred_overflow_count != 3) { rc = 4; goto out; }
	forma_window_render(window);
	if (g_ovfl_dtor_calls != 15) { rc = 5; goto out; }
	if (g_ovfl_obj_live != 0) { rc = 6; goto out; }
	if (m->deferred_count || m->deferred_spill_count || m->deferred_overflow_count) { rc = 7; goto out; }
	if (m->deferred_drop_count != 0) { rc = 8; goto out; }
	if (count_drop_records() != 0) { rc = 9; goto out; }

	/* Фаза B: узлы цепочки тоже отказывают — потери считаются, сигнал на
	 * полосу; успех между полосами сбрасывает флаг полосы. Стек-маркеры с
	 * noop-деструктором: потерянные by design объекты не лежат в куче. */
	{
		static int markers[24];
		for (int i = 0; i < 4; i++)
			forma_overlay_defer_free(m, &markers[i], forma_test_ovfl_noop);
		g_ovfl_fail_growth = 1;
		g_ovfl_fail_node = 1;
		for (int i = 0; i < 10; i++)
			forma_overlay_defer_free(m, &markers[4 + i], forma_test_ovfl_noop);
		/* 8 в spill, 2 потери (узлы отказали). */
		if (m->deferred_drop_count != 2) { rc = 10; goto out; }
		if (count_drop_records() != 1) { rc = 11; goto out; }
		if (last_drop_value() != 1) { rc = 12; goto out; }
		g_ovfl_fail_node = 0;
		forma_overlay_defer_free(m, &markers[14], forma_test_ovfl_noop); /* успех: reported=false */
		if (m->deferred_overflow_count != 1) { rc = 13; goto out; }
		g_ovfl_fail_node = 1;
		for (int i = 0; i < 2; i++)
			forma_overlay_defer_free(m, &markers[15 + i], forma_test_ovfl_noop);
		if (m->deferred_drop_count != 4) { rc = 14; goto out; }
		if (count_drop_records() != 2) { rc = 15; goto out; }
		if (last_drop_value() != 3) { rc = 16; goto out; }
		long dtor_before = g_ovfl_dtor_calls;
		forma_window_render(window);
		/* Flush добирает всё: 4 очередь + 8 spill + 1 узел. */
		if (g_ovfl_dtor_calls != dtor_before + 13) { rc = 17; goto out; }
		if (m->deferred_count || m->deferred_spill_count || m->deferred_overflow_count) { rc = 18; goto out; }
	}
out:
	g_ovfl_fail_growth = 0;
	g_ovfl_fail_node = 0;
	forma_overlay_alloc_hook = NULL;
	forma_window_destroy(window); /* destroy_all flush-ит остаточные очереди */
	return rc;
}

/* anchor удалён: overlay закрывается автоматически (on_widget_destroy);
 * popup остаётся жив до destroy окна и освобождается cleanup-ом. */
static int scenario_anchor_deleted(void) {
	FormaWindow *window = forma_test_window("popup anchor deleted");
	if (!window) return 1;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *anchor = forma_button_create(window, forma_button_config(
		.text = forma_string("anchor"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)));
	if (!anchor || !forma_widget_add(root, anchor)) return 2;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 3;
	if (!forma_popup_set_anchor(popup, anchor)) return 4;
	if (!forma_popup_set_bounds(popup, 110.0f, 50.0f, 140.0f, 70.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 7;

	/* Удаление anchor между кадрами: немедленное, overlay закрывается. */
	if (!forma_widget_delete(anchor)) return 8;
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 9;

	forma_window_destroy(window);
	return 0;
}

/* повторные окна после полного destroy: popup в каждом цикле. */
static int scenario_recreate_cycles(void) {
	for (int cycle = 0; cycle < 4; cycle++) {
		FormaWindow *window = forma_test_window("popup recreate");
		if (!window) return 1;
		FormaPopup *popup = forma_popup_create(window, NULL);
		if (!popup) return 2;
		if (!forma_popup_set_bounds(popup, 10.0f, 10.0f, 150.0f, 80.0f)) return 3;
		if (!forma_popup_open(popup)) return 4;
		forma_window_render(window);
		if (!forma_popup_is_open(popup)) return 5;
		forma_window_destroy(window);
	}
	return 0;
}

/* закрытый (не открытый) popup в момент destroy окна. */
static int scenario_closed_at_destroy(void) {
	FormaWindow *window = forma_test_window("popup closed");
	if (!window) return 1;
	FormaPopup *popup = forma_popup_create(window, NULL);
	if (!popup) return 2;
	if (!forma_popup_set_bounds(popup, 10.0f, 10.0f, 150.0f, 80.0f)) return 3;
	if (!forma_popup_open(popup)) return 4;
	forma_window_render(window);
	if (!forma_popup_close(popup)) return 5;
	if (forma_popup_is_open(popup)) return 6;
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_popup_cleanup(int argc, char **argv) {
	(void)argc;
	(void)argv;
	forma_test_fixture_install(&s_fixture_vtable);
	/* Прогрев ленивых кэшей SDL и библиотеки ДО измерений: первый
	 * SDL_Init и первый курсор/клавиатура остаются жить после destroy
	 * окна (+сотни блоков), поэтому сами прогревочные циклы не
	 * проверяются на баланс. Пачка push (ключ + мышь) растит очередь
	 * событий SDL один раз; рендер прокачивает её. */
	if (scenario_plain()) return 1;
	for (int i = 0; i < 8; i++) forma_test_push_key(SDLK_W, true);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 10.0f, 10.0f);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 10.0f, 10.0f);
	{
		FormaWindow *window = forma_test_window("warmup events");
		if (!window) return 2;
		forma_window_render(window);
		forma_window_destroy(window);
	}
	/* Журнал diag прогревается вне измерений: сценарий overflow_chain
	 * читает journal-записи, а аллокация кольца не должна попасть в
	 * дельту счётчика тестируемого сценария. */
	forma_diag_runtime_init();
	forma_diag_set_level(FORMA_DIAG_FULL);

	int failures = 0;
	failures += forma_test_scenario(scenario_plain, "scenario_plain");
	failures += forma_test_scenario(scenario_implicit_destroy, "scenario_implicit_destroy");
	failures += forma_test_scenario(scenario_multiple_modal_anchor, "scenario_multiple_modal_anchor");
	failures += forma_test_scenario(scenario_explicit_destroy, "scenario_explicit_destroy");
	failures += forma_test_scenario(scenario_popup_children, "scenario_popup_children");
	failures += forma_test_scenario(scenario_destroy_from_dispatch, "scenario_destroy_from_dispatch");
	failures += forma_test_scenario(scenario_destroy_from_overlay_render, "scenario_destroy_from_overlay_render");
	failures += forma_test_scenario(scenario_deferred_oom, "scenario_deferred_oom");
	failures += forma_test_scenario(scenario_overflow_chain, "scenario_overflow_chain");
	failures += forma_test_scenario(scenario_anchor_deleted, "scenario_anchor_deleted");
	failures += forma_test_scenario(scenario_closed_at_destroy, "scenario_closed_at_destroy");
	failures += forma_test_scenario(scenario_recreate_cycles, "scenario_recreate_cycles");
	if (failures) {
		fprintf(stderr, "test_popup_cleanup: FAIL (%d scenarios)\n", failures);
		return 1;
	}
	printf("test_popup_cleanup: OK\n");
	return 0;
}
