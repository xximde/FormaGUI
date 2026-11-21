#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * D02: двухстадийный шаблон Recycler. create возвращает корень строки,
 * fill достраивает композитное поддерево (Box + label + button + подписка)
 * публичным API после attach корня — единственное место render-фазы, где
 * forma_widget_add разрешён. Проверки: состав поддерева и текст из bind,
 * отказ forma_widget_add вне fill (внутри bind он по-прежнему отклонён),
 * переиспользование экземпляра из пула без повторного fill, удаление
 * корня внутри fill эквивалентно отказу создания.
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define TID_COMPOSITE 1u
#define TID_DELETER 2u

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *recycler;
} Scene;

typedef struct {
	FormaWidget *root;
	FormaWidget *label;
	FormaWidget *button;
} Row;

#define MAX_ROWS 32

static Scene g_scene;
static Row g_rows[MAX_ROWS];
static size_t g_row_count;
static long g_fill_calls;
static long g_deleter_calls;
static long g_bind_calls;
static long g_unbind_calls;
static long g_enter_events;
static long g_orphans_created;
static int g_bind_add_allowed;   /* >0: forma_widget_add прошёл в bind — не должен */

static void tracking_reset(void) {
	g_row_count = 0;
	g_fill_calls = 0;
	g_deleter_calls = 0;
	g_bind_calls = 0;
	g_unbind_calls = 0;
	g_enter_events = 0;
	g_orphans_created = 0;
	g_bind_add_allowed = 0;
	memset(g_rows, 0, sizeof(g_rows));
}

static Row *row_of(FormaWidget *root) {
	for (size_t i = 0; i < g_row_count; i++)
		if (g_rows[i].root == root) return &g_rows[i];
	return NULL;
}

static Row *row_add(FormaWidget *root) {
	if (g_row_count >= MAX_ROWS) return NULL;
	Row *row = &g_rows[g_row_count++];
	memset(row, 0, sizeof(*row));
	row->root = root;
	return row;
}

/* ---------- инфраструктура сцены (зеркало test_recycler.c) ---------- */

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

static bool scene_init(Scene *s, const char *title, FormaRecyclerTemplateFn template_fn) {
	memset(s, 0, sizeof(*s));
	tracking_reset();
	s->window = forma_test_window(title);
	if (!s->window) return false;
	g_scene = *s;
	s->root = forma_box_create(s->window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!s->root || !forma_window_set_root(s->window, s->root)) return false;
	s->recycler = forma_recycler_create(s->window, &(FormaRecyclerConfig){
		.width = forma_size_fill(), .height = forma_size_fill(),
		.template_fn = template_fn
	});
	if (!s->recycler || !forma_widget_add(s->root, s->recycler)) return false;
	g_scene = *s;
	return true;
}

static void scene_destroy(Scene *s) {
	if (s->window) forma_window_destroy(s->window);
	memset(s, 0, sizeof(*s));
	g_scene = (Scene){0};
}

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

typedef struct {
	int physical;
	int attached;
} Census;

static Census recycler_census(FormaWindow *window, FormaWidget *recycler) {
	Census census = {0, 0};
	FormaWidget *viewport = recycler_viewport(window, recycler);
	if (!viewport) return census;
	FormaTree *tree = &window->tree;
	FormaNodeIndex viewport_node = forma_tree_find(tree, forma_object_id(&viewport->object));
	if (viewport_node == FORMA_NODE_INVALID) return census;
	for (FormaNodeIndex child = forma_tree_first_child(tree, viewport_node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (!widget) continue;
		if (widget->layout.width.mode == FORMA_SIZE_FIXED && widget->layout.width.value == 0.0f) continue;
		census.physical++;
		if (!forma_tree_is_detached(tree, child)) census.attached++;
	}
	return census;
}

static int tree_child_count(FormaWindow *window, FormaWidget *widget) {
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	if (node == FORMA_NODE_INVALID) return -1;
	int count = 0;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child))
		count++;
	return count;
}

static bool row_in_tree(const Row *row) {
	if (!row->root || !row->root->window) return false;
	return forma_tree_find(&row->root->window->tree, forma_object_id(&row->root->object)) != FORMA_NODE_INVALID;
}

/* ---------- шаблоны ---------- */

static FormaWidget *composite_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	return forma_box_create(g_scene.window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fixed(0.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(4.0f)
	));
}

static void enter_event_cb(FormaEvent *event, void *userdata) {
	(void)event;
	(*(long *)userdata)++;
}

/* fill: достраивает строку публичным API — единственное место render-фазы,
 * где forma_widget_add разрешён. */
static void row_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	g_fill_calls++;
	Row *row = row_add(root);
	if (!row) return;
	row->label = forma_label_create(root->window, forma_label_config(
		.text = "", .width = forma_size_fill()
	));
	row->button = forma_button_create(root->window, forma_button_config(
		.text = "+", .width = forma_size_fixed(40.0f)
	));
	if (row->label && !forma_widget_add(root, row->label)) row->label = NULL;
	if (row->button && !forma_widget_add(root, row->button)) row->button = NULL;
	if (row->button) forma_widget_on(row->button, FORMA_EVENT_MOUSE_ENTER, enter_event_cb, &g_enter_events);
}

static void row_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	g_bind_calls++;
	Row *row = row_of(item);
	char text[32];
	snprintf(text, sizeof(text), "row %llu", (unsigned long long)index);
	if (row && row->label) forma_label_set(row->label, forma_label_config(.text = text));
	/* Негативная проверка D02: вне fill forma_widget_add в render-фазе
	 * по-прежнему отклоняется. */
	FormaWidget *orphan = forma_label_create(item->window, forma_label_config(.text = "x"));
	if (orphan) {
		g_orphans_created++;
		if (forma_widget_add(item, orphan)) g_bind_add_allowed++;
		else (void)forma_widget_discard_unattached(orphan);
	}
}

static void row_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	(void)userdata;
	g_unbind_calls++;
}

/* fill, удаляющий корень: эквивалент отказа создания, запись пропускается. */
static void deleter_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	g_deleter_calls++;
	(void)forma_widget_delete(root);
}

/* ---------- 1. композитная строка ---------- */

static int test_composite_row(void) {
	Scene s;
	if (!scene_init(&s, "recycler template composite", NULL)) return 1;
	FormaRecyclerTemplate t = {
		.template_id = TID_COMPOSITE, .create = composite_create, .bind = row_bind,
		.unbind = row_unbind, .fill = row_fill
	};
	if (!forma_recycler_add_template(s.recycler, &t)) return 2;
	if (!forma_recycler_set_count(s.recycler, 3)) return 3;

	forma_window_render(s.window);

	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 3 || census.physical != 3) return 4;
	if (g_fill_calls != 3 || g_bind_calls != 3) return 5;

	/* Состав каждой строки: корень + label + button, текст из bind. */
	for (size_t i = 0; i < g_row_count; i++) {
		const Row *row = &g_rows[i];
		if (!row_in_tree(row)) return 6;
		if (tree_child_count(s.window, row->root) != 2) return 7;
		if (!row->label || !row->button) return 8;
		FormaLabelConfig got;
		if (!forma_label_get(row->label, &got) || !got.text) return 9;
		char expected[32];
		uint64_t index = 0;
		/* порядок обхода детей в тесте не важен: ищем текст по индексам 0..2 */
		for (uint64_t k = 0; k < 3; k++) {
			snprintf(expected, sizeof(expected), "row %llu", (unsigned long long)k);
			if (strcmp(got.text, expected) == 0) { index = k + 1; break; }
		}
		if (index == 0) return 10;
		if (row->button->subscription_count != 1) return 11;
	}

	/* Негатив: в bind (вне fill) forma_widget_add отклонён. */
	if (g_orphans_created == 0) return 12;
	if (g_bind_add_allowed != 0) return 13;

	scene_destroy(&s);
	return 0;
}

/* ---------- 2. переиспользование: fill не повторяется ---------- */

static int test_reuse_no_refill(void) {
	Scene s;
	if (!scene_init(&s, "recycler template reuse", NULL)) return 1;
	FormaRecyclerTemplate t = {
		.template_id = TID_COMPOSITE, .create = composite_create, .bind = row_bind,
		.unbind = row_unbind, .fill = row_fill
	};
	if (!forma_recycler_add_template(s.recycler, &t)) return 2;
	if (!forma_recycler_set_count(s.recycler, 3)) return 3;
	forma_window_render(s.window);
	if (g_fill_calls != 3 || g_bind_calls != 3) return 4;

	/* Возврат к 0: все экземпляры в pool, подписки строки очищены. */
	if (!forma_recycler_set_count(s.recycler, 0)) return 5;
	forma_window_render(s.window);
	if (g_unbind_calls != 3) return 6;
	for (size_t i = 0; i < g_row_count; i++)
		if (g_rows[i].button && g_rows[i].button->subscription_count != 0) return 7;

	/* Снова 3: reuse из пула — без create/fill, bind обновляет текст. */
	long fill_before = g_fill_calls;
	if (!forma_recycler_set_count(s.recycler, 3)) return 8;
	forma_window_render(s.window);
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 3) return 9;
	if (g_fill_calls != fill_before) return 10;
	if (g_bind_calls != 6) return 11;
	for (size_t i = 0; i < g_row_count; i++) {
		if (!row_in_tree(&g_rows[i])) return 12;
		if (tree_child_count(s.window, g_rows[i].root) != 2) return 13;
	}

	scene_destroy(&s);
	return 0;
}

/* ---------- 3. удаление корня внутри fill = отказ создания ---------- */

static unsigned template_self_destruct_on_one(uint64_t index, void *userdata) {
	(void)userdata;
	return index == 1 ? TID_DELETER : TID_COMPOSITE;
}

static int test_fill_deletes_root(void) {
	Scene s;
	if (!scene_init(&s, "recycler template delete root", template_self_destruct_on_one)) return 1;
	FormaRecyclerTemplate composite = {
		.template_id = TID_COMPOSITE, .create = composite_create, .bind = row_bind,
		.unbind = row_unbind, .fill = row_fill
	};
	FormaRecyclerTemplate deleter = {
		.template_id = TID_DELETER, .create = composite_create, .bind = row_bind,
		.unbind = row_unbind, .fill = deleter_fill
	};
	if (!forma_recycler_add_template(s.recycler, &composite)) return 2;
	if (!forma_recycler_add_template(s.recycler, &deleter)) return 3;
	if (!forma_recycler_set_count(s.recycler, 3)) return 5;

	forma_window_render(s.window);

	/* Запись 1 (deleter) не отображается: экземпляр не остался, записи 0 и 2
	 * живут. Никаких признаков UAF — ASan в санитайзерных прогонах. */
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 2 || census.physical != 2) return 6;
	if (g_fill_calls != 2 || g_deleter_calls != 1) return 7; /* два композита + один deleter */
	size_t bound = 0;
	for (size_t i = 0; i < g_row_count; i++)
		if (row_in_tree(&g_rows[i])) bound++;
	if (bound != 2) return 8;

	scene_destroy(&s);
	return 0;
}

/* ---------- 4. fill без композита: одноэлементный шаблон совместим ---------- */

static int test_fill_optional(void) {
	Scene s;
	if (!scene_init(&s, "recycler template fill null", NULL)) return 1;
	FormaRecyclerTemplate t = {
		.template_id = TID_COMPOSITE, .create = composite_create, .bind = row_bind,
		.unbind = row_unbind
	};
	if (!forma_recycler_add_template(s.recycler, &t)) return 2;
	if (!forma_recycler_set_count(s.recycler, 2)) return 3;
	forma_window_render(s.window);
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 2) return 4;
	if (g_fill_calls != 0 || g_bind_calls != 2) return 5;

	scene_destroy(&s);
	return 0;
}

int main(void) {
	int code;
	if ((code = test_composite_row())) { fprintf(stderr, "test_composite_row: FAIL %d\n", code); return code; }
	printf("OK composite row via fill: label+button attached, bind text, add rejected outside fill\n");
	if ((code = test_reuse_no_refill())) { fprintf(stderr, "test_reuse_no_refill: FAIL %d\n", code); return code; }
	printf("OK pool reuse without repeated fill, subscriptions cleared on unbind\n");
	if ((code = test_fill_deletes_root())) { fprintf(stderr, "test_fill_deletes_root: FAIL %d\n", code); return code; }
	printf("OK root deletion inside fill equals creation failure, record skipped\n");
	if ((code = test_fill_optional())) { fprintf(stderr, "test_fill_optional: FAIL %d\n", code); return code; }
	printf("OK fill optional: single-widget template unchanged\n");
	printf("test_recycler_template: OK\n");
	return 0;
}
