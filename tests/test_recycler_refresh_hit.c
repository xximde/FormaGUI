#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Регрессионная проверка рассинхронизации hit-test после полного
 * refresh/rebind RecyclerView из колбэка строки (мутация из mid-traversal
 * callback: forma_recycler_set_count + forma_recycler_refresh, как в
 * исходной FORMA STUDIO row_check_cb).
 *
 * Строка = Box горизонтальный: [checkbox 24][spacer FILL][menu-кнопка 30].
 * bind привязывает menu-кнопке on_click с userdata = индекс записи, поэтому
 * клик по нарисованной позиции строки K обязан вернуть userdata K. Клик
 * выполняется по координатам, зафиксированным ДО мутации (как у
 * пользователя: экранная позиция строки не меняется от refresh), и
 * сверяется с forma_window_hit_test и фактическими bounds.
 *
 * Сценарии: refresh с тем же count, refresh с уменьшением count, повторные
 * клики, прямая установка offset, переиспользование pool-экземпляров,
 * вариант «свежий процесс» (один кадр перед мутацией).
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define ROW_H 50.0f
#define EPS 1.5f
#define UNBOUND UINT64_MAX
#define MAX_TRACKED 64

#define TID_ROW 1u

typedef enum {
	MUT_NONE,
	MUT_SAME,
	MUT_SHRINK
} MutationMode;

typedef struct {
	FormaWidget *root;
	FormaWidget *check;
	FormaWidget *menu;
	uint64_t index;
} Tracked;

static FormaWindow *g_window;
static FormaWidget *g_root;
static FormaWidget *g_recycler;
static Tracked g_tracked[MAX_TRACKED];
static size_t g_tracked_count;

static MutationMode g_mutation;
static uint64_t g_target_count;

static long g_bind_calls;
static long g_unbind_calls;
static long g_check_fired;
static uint64_t g_check_index;
static long g_refresh_from_cb;
static long g_menu_fired;
static uint64_t g_fired_index;
static FormaObjectId g_fired_id;
static bool g_fired_bounds_ok;
static FormaRect g_fired_bounds;

static void menu_cb(FormaWidget *widget, void *userdata);
static void check_cb(FormaWidget *widget, bool checked, void *userdata);

/* ---------- tracking ---------- */

static void tracking_reset(void) {
	g_tracked_count = 0;
	g_bind_calls = 0;
	g_unbind_calls = 0;
	g_check_fired = 0;
	g_check_index = UNBOUND;
	g_refresh_from_cb = 0;
	g_menu_fired = 0;
	g_fired_index = UNBOUND;
	g_fired_id = 0;
	g_fired_bounds_ok = false;
	memset(&g_fired_bounds, 0, sizeof(g_fired_bounds));
}

static Tracked *track_of(FormaWidget *root) {
	for (size_t i = 0; i < g_tracked_count; i++)
		if (g_tracked[i].root == root) return &g_tracked[i];
	return NULL;
}

/* ---------- шаблон строки ---------- */

static FormaWidget *tpl_create(unsigned template_id, void *userdata) {
	(void)userdata;
	if (template_id != TID_ROW) return NULL;
	/* create возвращает только корень; составное поддерево — в fill. */
	return forma_box_create(g_window, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
		.width = forma_size_fill(), .height = forma_size_fixed(0.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static void tpl_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)userdata;
	if (template_id != TID_ROW) return;

	FormaWidget *check = forma_checkbox_create(g_window, forma_checkbox_config(
		.width = forma_size_fixed(24.0f), .height = forma_size_fixed(28.0f)
	));
	FormaWidget *spacer = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fixed(28.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *menu = forma_button_create(g_window, forma_button_config(
		.text = "", .width = forma_size_fixed(30.0f), .height = forma_size_fixed(28.0f)
	));
	if (!check || !spacer || !menu ||
		!forma_widget_add(root, check) || !forma_widget_add(root, spacer) ||
		!forma_widget_add(root, menu)) return;

	if (g_tracked_count >= MAX_TRACKED) return;
	Tracked *t = &g_tracked[g_tracked_count++];
	t->root = root;
	t->check = check;
	t->menu = menu;
	t->index = UNBOUND;
}

static void tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	Tracked *t = track_of(item);
	if (!t) return;
	char text[32];
	snprintf(text, sizeof(text), "M%llu", (unsigned long long)index);
	forma_button_set(t->menu, forma_button_config(.text = text));
	/* Set-конфигурация не переносит callback-поля: привязка dedicated-сеттером,
	 * userdata = индекс записи (контракт актуальности binding). */
	forma_button_set_on_click(t->menu, menu_cb, (void *)(uintptr_t)index);
	forma_checkbox_set_on_change(t->check, check_cb, (void *)(uintptr_t)index);
	t->index = index;
	g_bind_calls++;
}

static void tpl_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	Tracked *t = track_of(item);
	if (t) t->index = UNBOUND;
	g_unbind_calls++;
}

static float height_uniform(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	return ROW_H;
}

/* ---------- колбэки строки ---------- */

static void menu_cb(FormaWidget *widget, void *userdata) {
	g_menu_fired++;
	g_fired_index = (uint64_t)(uintptr_t)userdata;
	g_fired_id = forma_object_id(&widget->object);
	g_fired_bounds_ok = forma_widget_get_bounds(widget, &g_fired_bounds);
}

static void check_cb(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget;
	(void)checked;
	g_check_fired++;
	g_check_index = (uint64_t)(uintptr_t)userdata;
	if (g_mutation == MUT_NONE || !g_recycler) return;
	forma_recycler_set_count(g_recycler, g_target_count);
	forma_recycler_refresh(g_recycler);
	g_refresh_from_cb++;
}

/* ---------- инфраструктура сцены ---------- */

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = title, .width = (int)WINDOW_W, .height = (int)WINDOW_H
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static bool forma_test_near(float value, float expected) {
	return fabsf(value - expected) <= EPS;
}

static void forma_test_push_motion(int x, int y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = (float)x;
	event.motion.y = (float)y;
	event.motion.xrel = 0.0f;
	event.motion.yrel = 0.0f;
	SDL_PushEvent(&event);
}

static void forma_test_push_button_down(int x, int y) {
	SDL_Event down;
	SDL_zero(down);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = SDL_BUTTON_LEFT;
	down.button.x = (float)x;
	down.button.y = (float)y;
	down.button.clicks = 1;
	down.button.down = true;
	SDL_PushEvent(&down);
}

static void forma_test_push_button_up(int x, int y) {
	SDL_Event up;
	SDL_zero(up);
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.button = SDL_BUTTON_LEFT;
	up.button.x = (float)x;
	up.button.y = (float)y;
	up.button.clicks = 1;
	up.button.down = false;
	SDL_PushEvent(&up);
}

/* DOWN-кадр (press-edge активирует) и UP-кадр отдельными рендерами. */
static void click_two_frames(int x, int y) {
	forma_test_push_motion(x, y);
	forma_test_push_button_down(x, y);
	forma_window_render(g_window);
	forma_test_push_button_up(x, y);
	forma_window_render(g_window);
}

typedef struct {
	int physical;
	int attached;
} Census;

static FormaWidget *recycler_viewport(FormaWindow *window, FormaWidget *recycler) {
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&recycler->object));
	if (node == FORMA_NODE_INVALID) return NULL;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (widget && forma_float_scroll(widget)) return widget;
	}
	return NULL;
}

static FormaScrollState *recycler_scroll(void) {
	FormaWidget *viewport = recycler_viewport(g_window, g_recycler);
	return viewport ? forma_float_scroll(viewport) : NULL;
}

static Census recycler_census(void) {
	Census census = {0, 0};
	FormaWidget *viewport = recycler_viewport(g_window, g_recycler);
	if (!viewport) return census;
	FormaTree *tree = &g_window->tree;
	FormaNodeIndex viewport_node = forma_tree_find(tree, forma_object_id(&viewport->object));
	if (viewport_node == FORMA_NODE_INVALID) return census;
	for (FormaNodeIndex child = forma_tree_first_child(tree, viewport_node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (!widget) continue;
		/* spacer: FIXED 0 ширины (корни экземпляров всегда FILL) */
		if (widget->layout.width.mode == FORMA_SIZE_FIXED && widget->layout.width.value == 0.0f) continue;
		census.physical++;
		if (!forma_tree_is_detached(tree, child)) census.attached++;
	}
	return census;
}

/* Каждая привязанная запись i: корень в окне на y = i*ROW_H - offset. */
static int verify_geometry(float offset) {
	for (size_t i = 0; i < g_tracked_count; i++) {
		Tracked *t = &g_tracked[i];
		if (t->index == UNBOUND) continue;
		if (!t->root->window) return 1;
		FormaTree *tree = &t->root->window->tree;
		FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&t->root->object));
		if (node == FORMA_NODE_INVALID || forma_tree_is_detached(tree, node)) return 2;
		FormaRect rect;
		if (!forma_widget_get_bounds(t->root, &rect)) return 3;
		float expected_y = (float)t->index * ROW_H - offset;
		if (expected_y >= -ROW_H && expected_y <= WINDOW_H) {
			if (!forma_test_near(rect.y, expected_y)) {
				fprintf(stderr, "geometry: idx=%llu y=%.2f expected=%.2f offset=%.1f\n",
					(unsigned long long)t->index, rect.y, expected_y, offset);
				return 4;
			}
		}
	}
	return 0;
}

/* Вертикальное смещение меню-кнопки внутри строки и её x — из строки 0. */
static float g_menu_x;
static float g_menu_intra_y;

static int grab_menu_anchor(float offset) {
	FormaRect menu;
	if (!forma_widget_get_bounds(g_tracked[0].menu, &menu)) return 1;
	g_menu_x = menu.x;
	g_menu_intra_y = menu.y - offset;
	return 0;
}

static bool scene_init(int renders) {
	tracking_reset();
	g_mutation = MUT_NONE;
	g_target_count = 0;
	g_window = forma_test_window("recycler refresh hit");
	if (!g_window) { fprintf(stderr, "scene_init: window failed\n"); return false; }

	g_root = forma_float_create(g_window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	g_recycler = forma_recycler_create(g_window, forma_recycler_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.height_fn = height_uniform, .default_item_height = forma_metric(ROW_H)
	));
	if (!g_root || !g_recycler || !forma_window_set_root(g_window, g_root) ||
		!forma_widget_add(g_root, g_recycler)) {
		fprintf(stderr, "scene_init: root=%p recycler=%p\n", (void *)g_root, (void *)g_recycler);
		return false;
	}

	FormaRecyclerTemplate row = {
		.template_id = TID_ROW, .create = tpl_create, .bind = tpl_bind,
		.unbind = tpl_unbind, .fill = tpl_fill, .userdata = NULL
	};
	if (!forma_recycler_add_template(g_recycler, &row)) {
		fprintf(stderr, "scene_init: add_template failed\n");
		return false;
	}
	if (!forma_recycler_set_count(g_recycler, 16)) {
		fprintf(stderr, "scene_init: set_count failed\n");
		return false;
	}

	for (int i = 0; i < renders; i++)
		forma_window_render(g_window);
	return true;
}

static void scene_destroy(void) {
	if (g_window) forma_window_destroy(g_window);
	g_window = NULL;
	g_root = NULL;
	g_recycler = NULL;
	tracking_reset();
}

/* ---------- 1. refresh с тем же count из колбэка чекбокса ---------- */

static int test_same_count_refresh(void) {
	if (!scene_init(3)) return 1;

	Census census = recycler_census();
	if (census.physical < 15 || census.attached != census.physical) {
		fprintf(stderr, "census: physical=%d attached=%d viewport=%p\n",
			census.physical, census.attached,
			(void *)recycler_viewport(g_window, g_recycler));
		return 2;
	}

	float offset = recycler_scroll() ? recycler_scroll()->offset.y : 0.0f;
	if (verify_geometry(offset)) return 3;
	if (grab_menu_anchor(offset)) return 4;

	/* Триггер: клик чекбокса строки 0 -> on_change mid-traversal ->
	 * set_count(16) + forma_recycler_refresh (мутация демо). */
	g_mutation = MUT_SAME;
	g_target_count = 16;
	FormaRect check0;
	if (!forma_widget_get_bounds(g_tracked[0].check, &check0)) return 5;
	click_two_frames((int)(check0.x + check0.width * 0.5f), (int)(check0.y + check0.height * 0.5f));

	if (g_check_fired != 1 || g_check_index != 0 || g_refresh_from_cb != 1) {
		fprintf(stderr, "trigger: check=%ld idx=%llu refresh=%ld\n",
			g_check_fired, (unsigned long long)g_check_index, g_refresh_from_cb);
		return 6;
	}

	census = recycler_census();
	if (census.attached != 15) return 7;
	offset = recycler_scroll() ? recycler_scroll()->offset.y : 0.0f;
	if (verify_geometry(offset)) return 8;

	/* Инцидентный шаг: клик меню-кнопки строки 0 по экранной позиции,
	 * вычисленной независимо от фактических bounds: x = menu_x + w/2,
	 * y = intra_y + h/2 строки 0. userdata обязан быть 0. */
	int click_x = (int)(g_menu_x + 15.0f);
	int click_y0 = (int)(g_menu_intra_y + 14.0f);
	forma_test_push_motion(click_x, click_y0);
	forma_test_push_button_down(click_x, click_y0);
	forma_window_render(g_window);

	if (g_menu_fired != 1 || g_fired_index != 0) {
		fprintf(stderr, "menu click: ud=%llu bounds_ok=%d (%.0f,%.0f %.0fx%.0f) clicked=(%d,%d)\n",
			(unsigned long long)g_fired_index, (int)g_fired_bounds_ok,
			g_fired_bounds.x, g_fired_bounds.y, g_fired_bounds.width, g_fired_bounds.height,
			click_x, click_y0);
		return 9;
	}
	if (!g_fired_bounds_ok ||
		!forma_test_near(g_fired_bounds.x, g_menu_x) ||
		!forma_test_near(g_fired_bounds.y, g_menu_intra_y)) return 10;

	FormaHitTestTarget target = forma_window_hit_test(g_window, (float)click_x, (float)click_y0);
	if (target.kind != FORMA_HIT_TEST_WIDGET || target.id != g_fired_id || !target.enabled) return 11;

	forma_test_push_button_up(click_x, click_y0);
	forma_window_render(g_window);

	/* Повторный клик той же кнопки. */
	click_two_frames(click_x, click_y0);
	if (g_menu_fired != 2 || g_fired_index != 0) return 12;

	/* Прямая прокрутка: клик по позиции строки 2 обязан вернуть userdata 2. */
	FormaScrollState *scroll = recycler_scroll();
	if (!scroll) return 13;
	scroll->offset.y = 100.0f;
	forma_window_render(g_window);
	forma_window_render(g_window);
	if (verify_geometry(100.0f)) return 14;

	int click_y2 = (int)(2.0f * ROW_H - 100.0f + g_menu_intra_y + 14.0f);
	forma_test_push_motion(click_x, click_y2);
	forma_test_push_button_down(click_x, click_y2);
	forma_window_render(g_window);
	if (g_menu_fired != 3 || g_fired_index != 2) {
		fprintf(stderr, "menu click offset: ud=%llu clicked=(%d,%d)\n",
			(unsigned long long)g_fired_index, click_x, click_y2);
		return 15;
	}
	forma_test_push_button_up(click_x, click_y2);
	forma_window_render(g_window);

	scene_destroy();
	return 0;
}

/* ---------- 2. refresh с уменьшением count + переиспользование pool ---------- */

static int test_shrink_refresh_and_reuse(void) {
	if (!scene_init(3)) return 1;

	if (grab_menu_anchor(0.0f)) return 2;
	FormaRect check0;
	if (!forma_widget_get_bounds(g_tracked[0].check, &check0)) return 3;

	g_mutation = MUT_SHRINK;
	g_target_count = 12;
	click_two_frames((int)(check0.x + check0.width * 0.5f), (int)(check0.y + check0.height * 0.5f));
	if (g_check_fired != 1 || g_refresh_from_cb != 1) return 4;

	Census census = recycler_census();
	if (census.attached != 12) return 5;
	if (verify_geometry(0.0f)) return 6;

	/* Клик меню-кнопки строки 3 по фиксированной формуле позиции. */
	int click_x = (int)(g_menu_x + 15.0f);
	int click_y3 = (int)(3.0f * ROW_H + g_menu_intra_y + 14.0f);
	forma_test_push_motion(click_x, click_y3);
	forma_test_push_button_down(click_x, click_y3);
	forma_window_render(g_window);
	if (g_menu_fired != 1 || g_fired_index != 3) {
		fprintf(stderr, "shrink menu: ud=%llu clicked=(%d,%d)\n",
			(unsigned long long)g_fired_index, click_x, click_y3);
		return 7;
	}
	forma_test_push_button_up(click_x, click_y3);
	forma_window_render(g_window);

	/* Строка 11 (нижняя видимая): активна и даёт userdata 11. */
	int click_y11 = (int)(11.0f * ROW_H + g_menu_intra_y + 14.0f);
	click_two_frames(click_x, click_y11);
	if (g_menu_fired != 2 || g_fired_index != 11) return 8;

	/* Отвязанные строки 12..15 не реагируют на свои прежние позиции. */
	FormaHitTestTarget target = forma_window_hit_test(g_window, g_menu_x + 15.0f, 12.0f * ROW_H + g_menu_intra_y + 14.0f);
	if (target.kind == FORMA_HIT_TEST_WIDGET && target.id == forma_object_id(&g_tracked[12].menu->object)) return 9;

	/* Возврат count через API: строки 12..15 из pool с пере-привязкой. */
	if (!forma_recycler_set_count(g_recycler, 16)) return 10;
	forma_window_render(g_window);
	forma_window_render(g_window);
	census = recycler_census();
	if (census.attached != 15) return 11;
	if (verify_geometry(0.0f)) return 12;

	/* Прокрутка к хвосту и клик строки 14 (переиспользованный экземпляр). */
	FormaScrollState *scroll = recycler_scroll();
	if (!scroll) return 13;
	scroll->offset.y = 200.0f;
	forma_window_render(g_window);
	forma_window_render(g_window);

	int click_y14 = (int)(14.0f * ROW_H - 200.0f + g_menu_intra_y + 14.0f);
	forma_test_push_motion(click_x, click_y14);
	forma_test_push_button_down(click_x, click_y14);
	forma_window_render(g_window);
	if (g_menu_fired != 3 || g_fired_index != 14) {
		fprintf(stderr, "reuse menu: ud=%llu clicked=(%d,%d)\n",
			(unsigned long long)g_fired_index, click_x, click_y14);
		return 14;
	}
	/* Контент актуален: текст кнопки соответствует записи. */
	FormaButtonConfig config;
	if (!forma_button_get(g_tracked[14].menu, &config) || !config.text ||
		strcmp(config.text, "M14") != 0) return 15;
	forma_test_push_button_up(click_x, click_y14);
	forma_window_render(g_window);

	scene_destroy();
	return 0;
}

/* ---------- 3. «свежий процесс»: один кадр перед мутацией ---------- */

static int test_fresh_process_few_frames(void) {
	if (!scene_init(1)) return 1;

	if (grab_menu_anchor(0.0f)) return 2;
	FormaRect check0;
	if (!forma_widget_get_bounds(g_tracked[0].check, &check0)) return 3;

	g_mutation = MUT_SAME;
	g_target_count = 16;
	click_two_frames((int)(check0.x + check0.width * 0.5f), (int)(check0.y + check0.height * 0.5f));
	if (g_check_fired != 1 || g_refresh_from_cb != 1) return 4;

	int click_x = (int)(g_menu_x + 15.0f);
	int click_y0 = (int)(g_menu_intra_y + 14.0f);
	forma_test_push_motion(click_x, click_y0);
	forma_test_push_button_down(click_x, click_y0);
	forma_window_render(g_window);
	if (g_menu_fired != 1 || g_fired_index != 0) {
		fprintf(stderr, "fresh menu: ud=%llu bounds_ok=%d (%.0f,%.0f) clicked=(%d,%d)\n",
			(unsigned long long)g_fired_index, (int)g_fired_bounds_ok,
			g_fired_bounds.x, g_fired_bounds.y, click_x, click_y0);
		return 5;
	}
	forma_test_push_button_up(click_x, click_y0);
	forma_window_render(g_window);

	scene_destroy();
	return 0;
}

int main(void) {
	int failures = 0;
	struct {
		const char *name;
		int (*fn)(void);
	} tests[] = {
		{ "test_same_count_refresh", test_same_count_refresh },
		{ "test_shrink_refresh_and_reuse", test_shrink_refresh_and_reuse },
		{ "test_fresh_process_few_frames", test_fresh_process_few_frames }
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int result = tests[i].fn();
		scene_destroy();
		if (result) {
			fprintf(stderr, "%s FAILED at %d\n", tests[i].name, result);
			failures++;
		}
	}
	if (!failures) printf("test_recycler_refresh_hit: all passed\n");
	return failures ? 1 : 0;
}
