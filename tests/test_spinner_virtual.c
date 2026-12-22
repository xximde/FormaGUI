#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/overlay/forma_overlay_internal.h"

/*
 * P09: рендер popup спиннера виртуализован. Открытый popup посещает только
 * видимый интервал строк (плюс одна частичная), а не все value_count:
 * работа кадра ограничена высотой popup, а не числом опций. Ветки:
 * NO_SCROLLBAR (все опции влезают) рендерит целиком; scroll_to_selected
 * открывает окно на хвост списка (применённый offset сразу виден через
 * panel->offset_y -> win->scrollbar.y); выбор первого/последнего элемента;
 * повторные открытия остаются ограниченными.
 *
 * Наблюдаемость — forma_spinner_item_render_hook: счётчик и диапазон
 * индексов за кадр. Клик-инъекция: тот же кадр DOWN+UP открывает trigger
 * и выбирает элементы (release-активация); закрытие кликом вне popup
 * требует расщепления DOWN/UP по кадрам (is_mouse_pressed).
 */

extern void (*forma_spinner_item_render_hook)(size_t index);

#define LARGE_COUNT 100000

static char g_storage[LARGE_COUNT][12];
static const char *g_values[LARGE_COUNT];
static int g_hook_calls;
static size_t g_hook_min, g_hook_max;
static size_t g_selected;
static bool g_selected_fired;

static void hook_count(size_t index) {
	if (!g_hook_calls || index < g_hook_min) g_hook_min = index;
	if (!g_hook_calls || index > g_hook_max) g_hook_max = index;
	g_hook_calls++;
}

static void select_cb(FormaWidget *widget, size_t index, const char *value, void *userdata) {
	(void)widget; (void)value; (void)userdata;
	g_selected = index;
	g_selected_fired = true;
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

static void push_click(float x, float y) {
	push_motion(x, y);
	push_button(x, y, true);
	push_button(x, y, false);
}

static void init_values(size_t count) {
	for (size_t i = 0; i < count; i++) {
		snprintf(g_storage[i], sizeof g_storage[i], "v%zu", i);
		g_values[i] = g_storage[i];
	}
}

static FormaWindow *test_window(const char *title) {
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

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static FormaWidget *test_spinner(FormaWindow *window, FormaWidget *root, size_t count, bool with_selection, size_t selected, size_t max_visible) {
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(g_values, count),
		.selected = with_selection ? forma_spinner_selection(selected) : forma_spinner_no_selection(),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.max_visible_items = forma_count(max_visible),
		.popup_padding = forma_padding(4.0f),
		.popup_border.width = forma_metric(1.0f),
		.item_height = forma_metric(28.0f),
		.item_spacing = forma_metric(1.0f),
		.on_select = select_cb
	));
	if (!spinner || !forma_widget_add(root, spinner)) return NULL;
	return spinner;
}

static bool popup_bounds(FormaWindow *window, FormaOverlayBounds *out) {
	for (FormaOverlay *o = window->overlays.head; o; o = o->next)
		if (o->open && o->resolved_valid) { *out = o->resolved_bounds; return true; }
	return false;
}

static bool any_open(FormaWindow *window) {
	for (FormaOverlay *o = window->overlays.head; o; o = o->next)
		if (o->open) return true;
	return false;
}

/* Закрытие кликом вне popup: DOWN и UP в разных кадрах (is_mouse_pressed). */
static int close_outside(FormaWindow *window) {
	push_motion(700.0f, 500.0f);
	push_button(700.0f, 500.0f, true);
	forma_window_render(window);
	push_button(700.0f, 500.0f, false);
	forma_window_render(window);
	return any_open(window) ? 1 : 0;
}

/* ---------- 1. NO_SCROLLBAR: все опции влезают - рендер целиком ---------- */

static int test_render_all(void) {
	FormaWindow *window = test_window("P09 spinner render all");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *spinner = test_spinner(window, root, 10, false, 0, 10);
	if (!spinner) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	g_hook_calls = 0;
	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!any_open(window)) {
		int n = 0;
		for (FormaOverlay *o = window->overlays.head; o; o = o->next, n++)
			fprintf(stderr, "overlay[%d] id=%llu open=%d resolved_valid=%d\n", n,
				(unsigned long long)o->id, o->open, o->resolved_valid);
		if (!n) fprintf(stderr, "no overlays registered\n");
		fprintf(stderr, "focused=%d bounds=(%g,%g %gx%g) valid=%d\n", forma_widget_is_focused(spinner),
			spinner->bounds_x, spinner->bounds_y, spinner->bounds_w, spinner->bounds_h, spinner->bounds_valid);
		forma_window_destroy(window);
		return 4;
	}
	if (g_hook_calls != 10) { fprintf(stderr, "render_all calls=%d\n", g_hook_calls); forma_window_destroy(window); return 5; }

	/* Выбор первого и среднего элемента - полный клик по строке popup. */
	FormaOverlayBounds bounds;
	if (!popup_bounds(window, &bounds)) { forma_window_destroy(window); return 6; }
	g_selected_fired = false;
	push_click(bounds.x + 30.0f, bounds.y + 19.0f);
	forma_window_render(window);
	if (!g_selected_fired || g_selected != 0) { forma_window_destroy(window); return 7; }
	if (any_open(window)) { forma_window_destroy(window); return 8; }

	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!popup_bounds(window, &bounds)) { forma_window_destroy(window); return 9; }
	g_selected_fired = false;
	push_click(bounds.x + 30.0f, bounds.y + 19.0f + 5 * 29.0f);
	forma_window_render(window);
	if (!g_selected_fired || g_selected != 5) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. 100000 опций: окно строк ограничено ---------- */

static int test_virtual_large(void) {
	FormaWindow *window = test_window("P09 spinner virtual large");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *spinner = test_spinner(window, root, LARGE_COUNT, false, 0, 5);
	if (!spinner) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	g_hook_calls = 0;
	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!any_open(window)) { forma_window_destroy(window); return 4; }
	if (g_hook_calls < 5 || g_hook_calls > 7 || g_hook_min != 0) {
		fprintf(stderr, "open frame calls=%d min=%zu max=%zu\n", g_hook_calls, g_hook_min, g_hook_max);
		forma_window_destroy(window);
		return 5;
	}

	/* Следующий кадр: окно по *panel->offset_y, интервал тот же. */
	g_hook_calls = 0;
	forma_window_render(window);
	if (g_hook_calls < 5 || g_hook_calls > 7 || g_hook_min != 0) {
		fprintf(stderr, "idle frame calls=%d min=%zu max=%zu\n", g_hook_calls, g_hook_min, g_hook_max);
		forma_window_destroy(window);
		return 6;
	}

	if (close_outside(window)) { forma_window_destroy(window); return 7; }

	/* Выбранный хвостовой элемент: scroll_to_selected открывает на
	 * 99995..99999, максимальный индекс отрисован. */
	if (!forma_spinner_set(spinner, &(FormaSpinnerConfig){.selected = forma_spinner_selection(LARGE_COUNT - 1)})) {
		forma_window_destroy(window);
		return 8;
	}
	g_hook_calls = 0;
	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!any_open(window)) { forma_window_destroy(window); return 9; }
	if (g_hook_calls < 5 || g_hook_calls > 7 || g_hook_max != LARGE_COUNT - 1) {
		fprintf(stderr, "tail frame calls=%d min=%zu max=%zu\n", g_hook_calls, g_hook_min, g_hook_max);
		forma_window_destroy(window);
		return 10;
	}

	/* Клик по последней видимой строке выбирает 99999. */
	FormaOverlayBounds bounds;
	if (!popup_bounds(window, &bounds)) { forma_window_destroy(window); return 11; }
	g_selected_fired = false;
	push_click(bounds.x + 30.0f, bounds.y + bounds.height - 19.0f);
	forma_window_render(window);
	if (!g_selected_fired || g_selected != LARGE_COUNT - 1) {
		fprintf(stderr, "last select got=%zu fired=%d\n", g_selected, g_selected_fired);
		forma_window_destroy(window);
		return 12;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Повторные открытия остаются ограниченными ---------- */

static int test_repeated_open(void) {
	FormaWindow *window = test_window("P09 spinner repeated");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *spinner = test_spinner(window, root, 1000, false, 0, 5);
	if (!spinner) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	for (int cycle = 0; cycle < 5; cycle++) {
		g_hook_calls = 0;
		push_click(spinner->bounds_x + 30.0f, 20.0f);
		forma_window_render(window);
		if (!any_open(window)) { forma_window_destroy(window); return 4; }
		if (g_hook_calls < 5 || g_hook_calls > 7) {
			fprintf(stderr, "cycle %d calls=%d\n", cycle, g_hook_calls);
			forma_window_destroy(window);
			return 5;
		}
		if (close_outside(window)) { forma_window_destroy(window); return 6; }
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. H02: экстремальные, но валидные метрики строк ---------- */

/*
 * item_height валиден при любом finite > 0. Крошечный height + нулевой
 * spacing даёт rows/visible_rows за диапазоном size_t (до inf) в
 * scroll_to_selected; огромный height даёт контент popup за диапазоном
 * int в скролл-математике Nuklear. Оба пути обязаны быть определёнными.
 */
static int test_extreme_metrics(void) {
	/* Крошечный stride: scroll_to_selected клампит rows до конверсии. */
	FormaWindow *window = test_window("H02 spinner tiny stride");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(g_values, 3),
		.selected = forma_spinner_selection(0),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.popup_padding = forma_padding(4.0f),
		.item_height = forma_metric(1.0e-38f),
		.item_spacing = forma_metric(0.0f),
		.on_select = select_cb
	));
	if (!spinner || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 3; }
	forma_window_render(window);

	g_hook_calls = 0;
	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!any_open(window)) { forma_window_destroy(window); return 4; }
	if (g_hook_calls != 3) {
		fprintf(stderr, "tiny stride hooks=%d\n", g_hook_calls);
		forma_window_destroy(window);
		return 5;
	}
	forma_window_destroy(window);

	/* Огромный height: popup ужимается до viewport, контент (at_y) за
	 * диапазоном int — сатурация scroll_target в Nuklear. */
	window = test_window("H02 spinner huge item");
	if (!window) return 6;
	root = test_root(window);
	if (!root) { forma_window_destroy(window); return 7; }
	spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(g_values, 3),
		.selected = forma_spinner_selection(0),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.popup_padding = forma_padding(4.0f),
		.item_height = forma_metric(1.0e30f),
		.item_spacing = forma_metric(0.0f),
		.on_select = select_cb
	));
	if (!spinner || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 8; }
	forma_window_render(window);

	g_hook_calls = 0;
	push_click(spinner->bounds_x + 30.0f, 20.0f);
	forma_window_render(window);
	if (!any_open(window)) { forma_window_destroy(window); return 9; }
	/* Второй кадр: скролл-блок Nuklear выполняется каждый открытый кадр;
	 * строка = first_row + ceil(viewport/stride) + 1 = 2 при огромном
	 * stride (ceil крошечного частного = 1). */
	g_hook_calls = 0;
	forma_window_render(window);
	if (g_hook_calls != 2) {
		fprintf(stderr, "huge item hooks=%d\n", g_hook_calls);
		forma_window_destroy(window);
		return 10;
	}
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_spinner_virtual(int argc, char **argv) {
    (void)argc; (void)argv;
	forma_spinner_item_render_hook = hook_count;
	init_values(LARGE_COUNT);

	int rc = test_render_all();
	if (rc) { fprintf(stderr, "spinner virtual FAIL %d (render_all)\n", rc); return rc; }
	rc = test_virtual_large();
	if (rc) { fprintf(stderr, "spinner virtual FAIL %d (virtual_large)\n", rc); return 100 + rc; }
	rc = test_repeated_open();
	if (rc) { fprintf(stderr, "spinner virtual FAIL %d (repeated_open)\n", rc); return 200 + rc; }
	rc = test_extreme_metrics();
	if (rc) { fprintf(stderr, "spinner virtual FAIL %d (extreme_metrics)\n", rc); return 300 + rc; }

	puts("OK spinner virtual: popup renders visible interval only, tail scroll-to-selected covered, render-all branch intact, selections hit first/middle/last rows, extreme metrics defined");
	return 0;
}
