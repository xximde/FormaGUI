#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/components/popup/forma_popup_internal.h"
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/events/forma_event_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Универсальный Tooltip: императивный API, стиль Window, жизненный цикл
 * (Idle/Pending/Visible), event-driven пробуждение, прозрачность ввода,
 * гейтинг модальных popup, позиционирование и декларативный .tooltip.
 *
 * Машина состояний живёт в forma_tooltip_tick (вызов из render после
 * dispatch): hover-кандидат из Event Core, pending с deadline, показ
 * переиспользуемого неинтерактивного overlay. События инъецируются реальным
 * input pipeline (SDL_PushEvent до forma_window_render); приёмник —
 * фиксированный стековый массив.
 *
 * Протокол утечек — тот же, что у test_popup_cleanup: живой счётчик
 * аллокаций процесса через -Wl,--wrap, повтор сценария обязан вернуть
 * счётчик к значению до цикла (watch + до 4 повторов при шуме SDL).
 * Сценарий window_destroy_active уничтожает окно с открытой/ожидающей
 * панелью: форма, overlay, content-Box/Label и observers освобождаются
 * forma_window_cleanup, счётчик обязан обнулиться.
 */

#define EPS 0.02f
#define GEO_EPS 0.6f

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

/* ---------- обёртки аллокатора ---------- */

/*
 * Счётчик аллокаций библиотеки ведётся shim-хуками forma_test_instrumented_
 * oom (см. forma_alloc_shim.h): механика совместима с ASan-интерцептором
 * (хуки вызывают реальный malloc, который штатно перехватывается), поэтому
 * баланс проверяется и под санитайзером, в отличие от прежней линкерной
 * --wrap-интерпозиции.
 */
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

/* ---------- инъекция событий ---------- */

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

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

/* ---------- приёмник ---------- */

#define FORMA_TEST_CAPTURE_MAX 256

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

static int forma_test_find(FormaEventType type, const FormaWidget *target) {
	for (size_t i = 0; i < g_capture.count; i++)
		if (g_capture.events[i].type == type && g_capture.events[i].target == target) return (int)i;
	return -1;
}

/* ---------- каркас ---------- */

static FormaWindow *forma_test_window_sized(const char *title, int width, int height) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = width, .height = height
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWindow *forma_test_window(const char *title) {
	return forma_test_window_sized(title, 800, 600);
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

static bool forma_test_set_delay(FormaWindow *window, float delay_ms) {
	FormaTooltipStyle style = {0};
	style.delay = forma_duration_ms(delay_ms);
	return forma_window_set_tooltip_style(window, &style);
}

static char g_long_text[256];

static void forma_test_init_long_text(void) {
	size_t len = 0;
	while (len + 5 < sizeof(g_long_text) - 1) {
		memcpy(g_long_text + len, "word ", 5);
		len += 5;
	}
	g_long_text[len] = '\0';
}

/* Появление панели при задержке 0: кадр с входом ставит pending, следующий
 * кадр показывает (tick того же кадра после смены владельца не показывает). */
static int forma_test_show(FormaWindow *window, FormaTooltip *tooltip) {
	forma_window_render(window);
	if (tooltip->visible) return 0;
	for (int i = 0; i < 8; i++) {
		forma_window_render(window);
		if (tooltip->visible) return 0;
	}
	return 1;
}

/* ---------- 1. API set/get/replace/NULL/empty + стиль Window ---------- */

static int scenario_api_and_style(void) {
	FormaWindow *window = forma_test_window("tooltip api");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	forma_window_render(window);

	const char *tip = forma_widget_get_tooltip(rows[0]);
	CHECK(tip == NULL, 10, "no tooltip initially");
	CHECK(forma_widget_set_tooltip(rows[0], "First hint"), 11, "set");
	tip = forma_widget_get_tooltip(rows[0]);
	CHECK(tip && strcmp(tip, "First hint") == 0, 12, "get roundtrip");
	CHECK(forma_widget_set_tooltip(rows[0], "Second hint"), 13, "replace");
	tip = forma_widget_get_tooltip(rows[0]);
	CHECK(tip && strcmp(tip, "Second hint") == 0, 14, "replaced text");
	CHECK(forma_widget_set_tooltip(rows[0], ""), 15, "set empty");
	tip = forma_widget_get_tooltip(rows[0]);
	CHECK(tip && tip[0] == '\0', 16, "empty stored, not removed");
	CHECK(forma_widget_set_tooltip(rows[0], NULL), 17, "remove");
	CHECK(forma_widget_get_tooltip(rows[0]) == NULL, 18, "removed");
	CHECK(forma_widget_set_tooltip(rows[1], "Kept"), 19, "set on second widget");

	/* Стиль: до первой установки всё не задано (дефолты на стороне чтения). */
	FormaTooltipStyle style = {0};
	CHECK(forma_window_get_tooltip_style(window, &style), 20, "get style");
	CHECK(!style.font.set && style.font.value == NULL &&
		!forma_color_is_set(style.background) && !forma_color_is_set(style.text_color) &&
		!forma_metric_is_set(style.font_size) && !style.padding.set &&
		!style.rounding.set && !forma_metric_is_set(style.max_width) &&
		!forma_duration_is_set(style.delay), 21, "initial style unset");

	FormaTooltipStyle custom = {0};
	custom.background = forma_color_rgb(20, 20, 20);
	custom.text_color = forma_color_rgb(255, 255, 255);
	custom.padding = forma_padding(4.0f);
	custom.rounding = forma_rounding(2.0f);
	custom.max_width = forma_metric(240.0f);
	custom.delay = forma_duration_ms(80.0f);
	CHECK(forma_window_set_tooltip_style(window, &custom), 22, "set custom style");
	FormaTooltipStyle read = {0};
	CHECK(forma_window_get_tooltip_style(window, &read), 23, "get custom style");
	CHECK(read.font.value == NULL &&
		read.padding.set && fabsf(read.padding.top - 4.0f) < EPS &&
			fabsf(read.padding.right - 4.0f) < EPS && fabsf(read.padding.bottom - 4.0f) < EPS &&
			fabsf(read.padding.left - 4.0f) < EPS &&
		read.rounding.set && fabsf(read.rounding.value - 2.0f) < EPS &&
		forma_metric_is_set(read.max_width) && fabsf(read.max_width.value - 240.0f) < EPS &&
		forma_duration_is_set(read.delay) && fabsf((read.delay.seconds * 1000.0) - 80.0f) < EPS, 24, "metrics roundtrip");
	CHECK(memcmp(&read.background, &custom.background, sizeof(FormaColor)) == 0 &&
		memcmp(&read.text_color, &custom.text_color, sizeof(FormaColor)) == 0, 25, "colors roundtrip");

	/* Отказ валидации: ни одно поле не применено. */
	FormaTooltipStyle bad = custom;
	bad.padding = forma_padding(-1.0f);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 30, "negative padding");
	bad = custom;
	bad.padding = forma_padding(NAN);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 31, "NaN padding");
	bad = custom;
	bad.font_size = forma_metric(0.0f);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 32, "font_size <= 0");
	bad = custom;
	bad.font_size = forma_metric(INFINITY);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 33, "inf font_size");
	bad = custom;
	bad.max_width = forma_metric(0.0f);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 34, "max_width <= 0");
	bad = custom;
	bad.max_width = forma_metric(NAN);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 35, "NaN max_width");
	bad = custom;
	bad.delay = forma_duration_ms(-5.0f);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 36, "negative delay");
	bad = custom;
	bad.rounding = forma_rounding(-1.0f);
	CHECK(!forma_window_set_tooltip_style(window, &bad), 37, "negative radius");

	/* Runtime однооконный (forma_runtime_start CAS): чужой шрифт из другого
	 * живого окна недостижим; проверка font->window покрыта кодом компонента. */

	/* NULL-стиль — сброс к дефолтам. */
	CHECK(forma_window_set_tooltip_style(window, NULL), 41, "reset to defaults");
	CHECK(forma_window_get_tooltip_style(window, &read), 42, "get reset");
	CHECK(!forma_duration_is_set(read.delay) && !read.padding.set &&
		read.font.value == NULL && !forma_color_is_set(read.background), 43, "defaults restored");

	/* Стилевые операции не трогали хранилище tooltip виджета. */
	tip = forma_widget_get_tooltip(rows[1]);
	CHECK(tip && strcmp(tip, "Kept") == 0, 44, "widget tooltip untouched");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Hover-delay: pending, deadline wake, stationary mouse ---------- */

static int scenario_hover_delay_wake(void) {
	FormaWindow *window = forma_test_window("tooltip delay");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 80.0f), 50, "set delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Hover hint"), 51, "set tooltip");
	forma_window_render(window); /* кадр 0: геометрия */

	FormaTooltip *t = window->tooltip;
	CHECK(t && t->owner_id == 0 && !t->pending && !t->visible, 52, "lazy state idle");

	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	CHECK(t->pending && !t->visible && t->owner_id == rows[0]->object.id, 53, "pending after enter");
	CHECK(forma_tooltip_next_wake_ms(window) == t->deadline_ms && t->deadline_ms != 0, 54, "wake scheduled");

	/* Мышь неподвижна: событий нет — WAIT_FOREVER пробуждается на deadline,
	 * следующий кадр показывает панель. */
	uint64_t started = forma_platform_now_ms();
	bool shown = false;
	for (int i = 0; i < 50 && !shown; i++) {
		(void)forma_window_wait_event(window, FORMA_WINDOW_WAIT_FOREVER);
		forma_window_render(window);
		shown = t->visible;
	}
	CHECK(shown, 55, "visible after deadline wake");
	uint64_t elapsed = forma_platform_now_ms() - started;
	CHECK(elapsed >= 60, 56, "delay honored before show");

	/* Уход курсора отменяет pending без показа. */
	forma_test_push_motion(400.0f, 300.0f);
	forma_window_render(window);
	CHECK(!t->pending && !t->visible && t->owner_id == 0, 57, "leave cancels pending");
	CHECK(forma_tooltip_next_wake_ms(window) == 0, 58, "no wake after cancel");

	/* Возврат курсора — расписание заново, показ по deadline. */
	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	CHECK(t->pending && !t->visible, 59, "re-scheduled on re-enter");
	for (int i = 0; i < 50 && !t->visible; i++) {
		(void)forma_window_wait_event(window, FORMA_WINDOW_WAIT_FOREVER);
		forma_window_render(window);
	}
	CHECK(t->visible, 60, "re-shown after delay");

	/* Видимая панель не порождает пробуждений: кадров в idle нет. */
	CHECK(forma_tooltip_next_wake_ms(window) == 0, 61, "no wake while visible");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Подавление: клик, drag, потеря фокуса окна ---------- */

static int scenario_suppress_close(void) {
	FormaWindow *window = forma_test_window("tooltip suppress");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 80, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Click hint"), 81, "set tooltip");
	forma_window_render(window);

	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, window->tooltip) == 0, 82, "shown");
	FormaTooltip *t = window->tooltip;

	/* Клик закрывает: Idle с сохранением владельца, без пере-планирования. */
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 30.0f);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(!t->visible && !t->pending && t->owner_id == rows[0]->object.id, 83, "click closes, owner kept");
	forma_window_render(window);
	forma_window_render(window);
	CHECK(!t->visible, 84, "stays closed while hover unchanged");

	/* Повторное открытие только после смены hover. */
	forma_test_push_motion(400.0f, 300.0f);
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, t) == 0, 85, "re-shown after hover change");

	/* Потеря фокуса окна закрывает панель. */
	forma_test_push_focus(false);
	forma_window_render(window);
	CHECK(!t->visible && !t->pending, 86, "window focus loss closes");

	/* Drag: DOWN закрывает, DRAG_START не возвращает панель. */
	forma_test_push_motion(400.0f, 300.0f);
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, t) == 0, 87, "re-shown for drag");
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(!t->visible, 88, "mouse down closes");
	forma_test_push_motion(520.0f, 30.0f); /* за порогом drag */
	forma_window_render(window);
	CHECK(!t->visible, 89, "drag start keeps closed");
	forma_test_push_button(SDL_BUTTON_LEFT, false, 520.0f, 30.0f);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Прозрачность ввода: без hit-регионов, клик под панелью ---------- */

static int scenario_input_transparency(void) {
	FormaWindow *window = forma_test_window("tooltip transparency");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 120, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Panel hint"), 121, "set tooltip");
	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_capture_sink, &g_capture);

	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, window->tooltip) == 0, 122, "shown");
	FormaTooltip *t = window->tooltip;

	/* Панель у курсора + (12,12), в границах окна. */
	FormaOverlayBounds panel;
	CHECK(forma_overlay_get_resolved_bounds(&window->overlays, t->overlay_id, &panel), 123, "resolved bounds");
	CHECK(panel.width > 1.0f && panel.height > 1.0f, 124, "panel sized");
	CHECK(panel.x >= -GEO_EPS && panel.y >= -GEO_EPS &&
		panel.x + panel.width <= 800.0f + GEO_EPS && panel.y + panel.height <= 600.0f + GEO_EPS,
		125, "panel inside window");
	/* Точка внутри панели и внутри row0 (y 0..60). */
	float px = panel.x + 3.0f;
	float py = panel.y + 3.0f;
	CHECK(py < 60.0f, 126, "panel point over row0");

	/* MOVE над панелью: цель — владелец под панелью, hover не меняется,
	 * BLOCKED-событий нет (панель не имеет hit-регионов и подложки). */
	forma_test_capture_reset();
	forma_test_push_motion(px, py);
	forma_window_render(window);
	CHECK(forma_test_find(FORMA_EVENT_MOUSE_MOVE, rows[0]) >= 0, 127, "move target is owner");
	CHECK(window->event_core.hover == rows[0]->object.id, 128, "hover unchanged");
	CHECK(forma_test_find(FORMA_EVENT_MOUSE_MOVE, NULL) < 0, 129, "no blocked move");

	/* Клик «под панелью» доходит до владельца, а не глотается. */
	forma_test_capture_reset();
	forma_test_push_button(SDL_BUTTON_LEFT, true, px, py);
	forma_window_render(window);
	CHECK(forma_test_find(FORMA_EVENT_MOUSE_DOWN, rows[0]) >= 0, 130, "click reaches owner");
	forma_test_push_button(SDL_BUTTON_LEFT, false, px, py);
	forma_window_render(window);

	/* Появление/жизнь панели не трогает фокус виджетов. */
	CHECK(forma_widget_set_focus(rows[1]), 131, "focus rows[1]");
	forma_window_render(window);
	CHECK(forma_widget_is_focused(rows[1]), 132, "focus kept");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. Изменение текста активного владельца ---------- */

static int scenario_text_update(void) {
	FormaWindow *window = forma_test_window("tooltip text update");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 160, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Alpha"), 161, "set tooltip");
	forma_window_render(window);

	forma_test_push_motion(400.0f, 30.0f);
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 162, "shown");

	CHECK(forma_widget_set_tooltip(rows[0], "Beta updated"), 163, "change text");
	forma_window_render(window);
	CHECK(t->visible, 164, "panel survives text change");
	FormaNodeIndex label_idx = forma_tree_find(&window->tree, t->label_id);
	CHECK(label_idx != FORMA_NODE_INVALID, 165, "label resolved");
	FormaWidget *label = forma_tree_widget(&window->tree, label_idx);
	FormaLabelConfig cfg = {0};
	CHECK(label && forma_label_get(label, &cfg) && cfg.text.value &&
		strcmp(cfg.text.value, "Beta updated") == 0, 166, "label text updated");

	/* Пустая строка: панель закрывается, владелец сбрасывается. */
	CHECK(forma_widget_set_tooltip(rows[0], ""), 167, "set empty");
	forma_window_render(window);
	CHECK(!t->visible && t->owner_id == 0 && !t->pending, 168, "empty closes");

	/* Непустой текст при том же физическом hover — расписание заново. */
	CHECK(forma_widget_set_tooltip(rows[0], "Gamma"), 169, "set gamma");
	forma_window_render(window);
	CHECK(t->pending, 170, "rescheduled");
	CHECK(forma_test_show(window, t) == 0, 171, "shown again");
	label_idx = forma_tree_find(&window->tree, t->label_id);
	label = label_idx == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, label_idx);
	CHECK(label && forma_label_get(label, &cfg) && cfg.text.value &&
		strcmp(cfg.text.value, "Gamma") == 0, 172, "gamma shown");

	CHECK(forma_widget_set_tooltip(rows[0], NULL), 173, "remove text");
	forma_window_render(window);
	CHECK(!t->visible && t->owner_id == 0, 174, "removed closes");
	CHECK(forma_widget_get_tooltip(rows[0]) == NULL, 175, "get NULL");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. Гейтинг модальных popup ---------- */

static int scenario_modal_gating(void) {
	FormaWindow *window = forma_test_window("tooltip modal gate");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 200, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Root hint"), 201, "set tooltip");
	forma_window_render(window);

	forma_test_push_motion(400.0f, 30.0f);
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 202, "shown");

	/* Открытая модалка: tooltip владельца вне её content скрывается. */
	FormaPopup *modal = forma_popup_create(window, forma_popup_config(.modal = forma_bool(true)));
	CHECK(modal != NULL, 203, "modal popup");
	CHECK(forma_popup_set_bounds(modal, 100.0f, 100.0f, 200.0f, 120.0f), 204, "modal bounds");
	FormaWidget *host = forma_popup_get_content(modal);
	FormaWidget *modal_btn = forma_button_create(window, forma_button_config(
		.text = forma_string("M"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	CHECK(host && modal_btn && forma_widget_add(host, modal_btn), 205, "modal content");
	CHECK(forma_widget_set_tooltip(modal_btn, "Modal hint"), 206, "modal tooltip");
	CHECK(forma_popup_open(modal), 207, "modal open");
	forma_window_render(window);
	CHECK(!t->visible, 208, "hidden while foreign modal open");

	/* Владелец внутри content верхней модалки — панель видна. */
	forma_test_push_motion(200.0f, 120.0f);
	CHECK(forma_test_show(window, t) == 0, 209, "shown over modal content");
	CHECK(t->owner_id == modal_btn->object.id, 210, "owner is modal button");

	/* Уничтожение модалки убивает владельца — панель закрывается. */
	CHECK(forma_popup_destroy(modal), 211, "modal destroy");
	forma_window_render(window);
	CHECK(!t->visible && t->owner_id == 0 && !t->pending, 212, "closed with owner");

	/* Модалки больше нет — tooltip возвращается после re-hover. */
	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, t) == 0, 213, "restored after modal gone");

	/* Не-модальный popup не гейтит показ. */
	FormaPopup *plain = forma_popup_create(window, NULL);
	CHECK(plain != NULL, 214, "plain popup");
	CHECK(forma_popup_set_bounds(plain, 10.0f, 10.0f, 100.0f, 60.0f), 215, "plain bounds");
	CHECK(forma_popup_open(plain), 216, "plain open");
	forma_window_render(window);
	CHECK(t->visible, 217, "plain popup does not gate");
	CHECK(forma_popup_destroy(plain), 218, "plain destroy");
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. Позиционирование: перенос длинного текста, края окна ---------- */

static int scenario_positioning(void) {
	FormaWindow *window = forma_test_window_sized("tooltip positioning", 240, 160);
	if (!window) return 1;
	FormaTooltipStyle style = {0};
	style.max_width = forma_metric(200.0f);
	style.delay = forma_duration_ms(0.0f);
	CHECK(forma_window_set_tooltip_style(window, &style), 250, "style max_width 200");

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	CHECK(root && forma_window_set_root(window, root), 251, "root");
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	CHECK(button && forma_widget_add(root, button) && forma_widget_set_tooltip(button, g_long_text),
		252, "long tooltip");
	forma_window_render(window);

	forma_test_push_motion(10.0f, 10.0f);
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 253, "shown");
	FormaOverlayBounds panel;
	CHECK(forma_overlay_get_resolved_bounds(&window->overlays, t->overlay_id, &panel), 254, "resolved bounds");
	/* Перенос: ширина панели = max_width, высота многострочная. */
	CHECK(fabsf(panel.width - 200.0f) <= 1.0f, 255, "wrapped to max_width");
	CHECK(panel.height >= 40.0f, 256, "multi-line height");
	CHECK(panel.x >= -GEO_EPS && panel.y >= -GEO_EPS &&
		panel.x + panel.width <= 240.0f + GEO_EPS && panel.y + panel.height <= 160.0f + GEO_EPS,
		257, "panel fits near top-left");

	/* Курсор у правого-нижнего края: панель разворачивается внутрь окна. */
	forma_test_push_motion(235.0f, 150.0f);
	forma_window_render(window);
	CHECK(t->visible, 258, "shown at corner");
	CHECK(forma_overlay_get_resolved_bounds(&window->overlays, t->overlay_id, &panel), 259, "corner bounds");
	CHECK(panel.x >= -GEO_EPS && panel.y >= -GEO_EPS &&
		panel.x + panel.width <= 240.0f + GEO_EPS && panel.y + panel.height <= 160.0f + GEO_EPS,
		260, "corner panel flipped inside");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. Уничтожение владельца при Visible и Pending ---------- */

static int scenario_owner_destroy(void) {
	FormaWindow *window = forma_test_window("tooltip owner destroy");
	if (!window) return 1;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 300, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "A hint") && forma_widget_set_tooltip(rows[1], "B hint"),
		301, "tooltips");
	forma_window_render(window);

	forma_test_push_motion(400.0f, 30.0f);
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 302, "shown on row0");
	/* Прикреплённые виджеты удаляются отложенно (forma_widget_delete,
	 * pending_delete): чтение полей после render недопустимо — sweep
	 * доуничтожает виджет. */
	CHECK(forma_widget_delete(rows[0]), 303, "delete visible owner");
	forma_window_render(window);
	CHECK(!t->visible && t->owner_id == 0 && !t->pending, 304, "closed on owner destroy");

	/* После удаления row0 стакан схлопывается: rows[1] занимает y 0..60. */
	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	CHECK(t->pending && t->owner_id == rows[1]->object.id, 305, "pending on row1");
	CHECK(forma_widget_delete(rows[1]), 306, "delete pending owner");
	forma_window_render(window);
	CHECK(!t->pending && !t->visible && t->owner_id == 0, 307, "pending cancelled");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. Уничтожение окна с активной панелью (утечки) ---------- */

static int scenario_window_destroy_active(void) {
	/* Visible на момент destroy: overlay + tooltip + content-Box/Label. */
	FormaWindow *window = forma_test_window("tooltip destroy visible");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 330, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Leak probe"), 331, "set tooltip");
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f);
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 332, "shown");
	forma_window_destroy(window);

	/* Pending (deadline далеко) на момент destroy. */
	window = forma_test_window("tooltip destroy pending");
	if (!window) return 3;
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 4; }
	CHECK(forma_test_set_delay(window, 60000.0f), 333, "long delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Pending probe"), 334, "set tooltip");
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	t = window->tooltip;
	CHECK(t && t->pending && !t->visible, 335, "pending state");
	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. Последовательные окна: состояния независимы ----------
 * Runtime однооконный (forma_runtime_start CAS — второе живое окно
 * отклоняется), поэтому инвариант проверяется по времени: новое окно
 * начинает с чистого Idle, а панель предыдущего не «переезжает». */

static int scenario_window_reuse(void) {
	FormaWindow *window = forma_test_window("tooltip window A");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }
	CHECK(forma_test_set_delay(window, 0.0f), 360, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Hint A"), 361, "set tooltip");
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f);
	FormaTooltip *ta = window->tooltip;
	CHECK(forma_test_show(window, ta) == 0, 362, "shown in A");
	forma_window_destroy(window);

	window = forma_test_window("tooltip window B");
	if (!window) return 3;
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 4; }
	CHECK(forma_test_set_delay(window, 0.0f), 363, "zero delay");
	CHECK(forma_widget_set_tooltip(rows[0], "Hint B"), 364, "set tooltip");
	forma_window_render(window);
	FormaTooltip *tb = window->tooltip;
	CHECK(tb && tb->owner_id == 0 && !tb->visible && !tb->pending,
		365, "fresh window starts idle");
	forma_test_push_motion(400.0f, 30.0f);
	CHECK(forma_test_show(window, tb) == 0, 366, "shown in B");

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. Декларативный .tooltip: универсальность и показ ---------- */

static int scenario_fui_tooltip(void) {
	FormaWindow *window = forma_test_window("tooltip fui");
	if (!window) return 1;

	FormaWidget *root = NULL;
	FormaWidget *btn = NULL;
	FormaWidget *lbl = NULL;
	FormaWidget *chk = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiButton(.text = forma_string("Connect"), .size.height = forma_size_fixed(60.0f),
				.tooltip = forma_string("Подключиться к серверу"), .out = &btn),
			FuiLabel(.text = forma_string("Status"), .tooltip = forma_string("Последнее состояние"), .out = &lbl),
			FuiCheckbox(.tooltip = forma_string("Автоподключение"), .out = &chk))));
	CHECK(forma_ui_ok(result), 400, "forma_ui_build");
	CHECK(root && btn && lbl && chk, 401, "widgets materialized");

	const char *tip = forma_widget_get_tooltip(btn);
	CHECK(tip && strcmp(tip, "Подключиться к серверу") == 0, 402, "button tooltip");
	tip = forma_widget_get_tooltip(lbl);
	CHECK(tip && strcmp(tip, "Последнее состояние") == 0, 403, "label tooltip");
	tip = forma_widget_get_tooltip(chk);
	CHECK(tip && strcmp(tip, "Автоподключение") == 0, 404, "checkbox tooltip");

	/* То же хранилище, что императивный API. */
	CHECK(forma_widget_set_tooltip(btn, "Override"), 405, "imperative override");
	tip = forma_widget_get_tooltip(btn);
	CHECK(tip && strcmp(tip, "Override") == 0, 406, "override read back");

	/* Показ работает тем же путём, что и императивный. */
	CHECK(forma_test_set_delay(window, 0.0f), 407, "zero delay");
	forma_window_render(window);
	forma_test_push_motion(400.0f, 30.0f); /* кнопка первая сверху */
	FormaTooltip *t = window->tooltip;
	CHECK(forma_test_show(window, t) == 0, 408, "shown over FUI button");
	CHECK(t->owner_id == btn->object.id, 409, "owner is FUI button");

	forma_window_destroy(window);
	return 0;
}

/* ---------- протокол стабильности счётчика аллокаций ---------- */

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
	/* Первый прогон оседает одноразовыми ленивыми кэшами SDL/библиотеки,
	 * повторный обязан вернуть счётчик к значению первого. */
	int code = scenario();
	if (code) {
		fprintf(stderr, "%s: FAIL %d (live %ld)\n", name, code, g_live);
		return 1;
	}
	/* Шум счётчика от перечисления HID-устройств SDL3 (см. test_popup_cleanup):
	 * повтор с событиями устройств или ненулевой дельтой переносится. */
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
			fprintf(stderr, "%s: repeat %d unstable (delta %ld, device events %ld), re-baseline\n",
				name, attempt + 1, delta, g_device_events);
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

int forma_test_entry_test_tooltip(int argc, char **argv) {
	(void)argc;
	(void)argv;
	forma_test_fixture_install(&s_fixture_vtable);
	forma_test_init_long_text();
	static const struct {
		const char *name;
		int (*fn)(void);
	} scenarios[] = {
		{ "api_and_style", scenario_api_and_style },
		{ "hover_delay_wake", scenario_hover_delay_wake },
		{ "suppress_close", scenario_suppress_close },
		{ "input_transparency", scenario_input_transparency },
		{ "text_update", scenario_text_update },
		{ "modal_gating", scenario_modal_gating },
		{ "positioning", scenario_positioning },
		{ "owner_destroy", scenario_owner_destroy },
		{ "window_destroy_active", scenario_window_destroy_active },
		{ "window_reuse", scenario_window_reuse },
		{ "fui_tooltip", scenario_fui_tooltip },
	};
	for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); i++)
		if (forma_test_scenario(scenarios[i].fn, scenarios[i].name)) return 1;
	printf("OK tooltip: 11 scenarios, allocation balance clean\n");
	return 0;
}
