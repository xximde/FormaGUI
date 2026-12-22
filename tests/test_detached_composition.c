#include <stdio.h>
#include <stdlib.h>

#include <forma/forma.h>

#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * A1 (1.0.1): универсальная detached-композиция.
 *
 * Инварианты новой модели дерева:
 * 1. Узел рождается в forma_widget_init: свежий виджет существует в дереве
 *    как staged-верх (unlinked) — find валиден, linked == false.
 * 2. Staged-поддерево строится произвольно (add под staged-родителя),
 *    подключается одним forma_widget_add к active-родителю; ObjectId,
 *    NodeIndex и указатели потомков сохраняются, потомки не пересоздаются.
 * 3. forma_widget_destroy на staged-верхе нерекурсивен: дети становятся
 *    самостоятельными staged-верхами; forma_widget_delete рекурсивен.
 * 4. forma_tree_find != INVALID больше не означает «в активной топологии»:
 *    активность проверяется forma_tree_node_active, изоляция — is_visible.
 * 5. Циклы и двойное родительство отклоняются; освобождение ровно одно.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *g_window;

static FormaWidget *scene(void) {
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("detached composition"), .width = 400, .height = 300
	));
	if (!g_window) return NULL;
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(g_window, root)) return NULL;
	return root;
}

static FormaObjectId wid(const FormaWidget *w) { return forma_object_id(&w->object); }

/* Т1: узел при init; staged-верх изолирован от active topology. */
static int test_init_node_invariant(void) {
	FormaWidget *root = scene();
	CHECK(root, 1, "scene");

	FormaWidget *fresh = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	CHECK(fresh, 2, "create");
	FormaObjectId id = wid(fresh);

	FormaNodeIndex node = forma_tree_find(&g_window->tree, id);
	CHECK(node != FORMA_NODE_INVALID, 3, "node must exist at init (A1)");
	CHECK(!forma_tree_node_linked(&g_window->tree, node), 4, "fresh node must be unlinked");
	CHECK(!forma_tree_is_visible(&g_window->tree, node), 5, "staged top must be invisible");
	CHECK(!forma_window_widget_valid(g_window, id), 6, "staged top must fail window validity");
	CHECK(!forma_widget_is_detached(fresh), 7, "staged top has no visibility state");

	/* visibility-операции на staged-верхе отклоняются. */
	CHECK(!forma_widget_detach(fresh), 8, "detach of staged top must fail");
	CHECK(!forma_widget_attach(fresh), 9, "attach of staged top must fail");

	/* Активный виджет уничтожается только через delete; staged — через destroy. */
	CHECK(!forma_widget_destroy(root), 10, "destroy of active root must fail");
	CHECK(forma_widget_destroy(fresh), 11, "destroy of staged top must succeed");
	CHECK(forma_tree_find(&g_window->tree, id) == FORMA_NODE_INVALID, 12, "node freed with widget");

	forma_window_destroy(g_window);
	printf("OK detached: init node invariant\n");
	return 0;
}

/* Т2: staged-композиция (глубина 3, siblings) и подключение одним add;
 * NodeIndex и указатели потомков сохраняются. */
static int test_staged_compose_and_link(void) {
	FormaWidget *root = scene();
	CHECK(root, 1, "scene");

	FormaWidget *top = forma_box_create(g_window, forma_box_config(.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f)));
	CHECK(top, 2, "staged top");
	FormaNodeIndex top_node = forma_tree_find(&g_window->tree, wid(top));
	CHECK(top_node != FORMA_NODE_INVALID && !forma_tree_node_linked(&g_window->tree, top_node), 3, "staged top unlinked");

	FormaWidget *mid = forma_box_create(g_window, forma_box_config(.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	FormaWidget *mid2 = forma_box_create(g_window, forma_box_config(.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(mid && mid2, 4, "mid boxes");
	CHECK(forma_widget_add(top, mid) && forma_widget_add(top, mid2), 5, "add under staged parent");

	FormaWidget *leaf = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	CHECK(leaf, 6, "leaf");
	CHECK(forma_widget_add(mid, leaf), 7, "depth-3 composition under staged");

	FormaObjectId top_id = wid(top), mid_id = wid(mid), mid2_id = wid(mid2), leaf_id = wid(leaf);
	FormaNodeIndex mid_node = forma_tree_find(&g_window->tree, mid_id);
	FormaWidget *leaf_ptr = leaf;

	/* Подключение одним add к активному родителю. */
	CHECK(forma_widget_add(root, top), 8, "link staged tree under active parent");
	CHECK(forma_tree_node_active(&g_window->tree, top_node), 9, "top became active");
	CHECK(forma_tree_node_linked(&g_window->tree, mid_node), 10, "descendant linked");
	CHECK(forma_tree_find(&g_window->tree, mid_id) == mid_node, 11, "NodeIndex preserved");
	CHECK(forma_tree_widget(&g_window->tree, forma_tree_find(&g_window->tree, leaf_id)) == leaf_ptr, 12, "widget pointer preserved");

	/* Структура: два sibling под top, leaf под mid. */
	CHECK(forma_tree_first_child(&g_window->tree, top_node) == mid_node, 13, "sibling chain head");
	FormaNodeIndex mid2_node = forma_tree_find(&g_window->tree, mid2_id);
	CHECK(forma_tree_next_sibling(&g_window->tree, mid_node) == mid2_node, 14, "sibling chain order");
	CHECK(forma_tree_parent(&g_window->tree, forma_tree_find(&g_window->tree, leaf_id)) == mid_node, 15, "leaf parent");

	forma_window_render(g_window);
	CHECK(forma_tree_is_visible(&g_window->tree, forma_tree_find(&g_window->tree, leaf_id)), 16, "linked subtree visible after render");

	forma_window_destroy(g_window);
	printf("OK detached: staged compose + one-shot link\n");
	return 0;
}

/* Т3: нерекурсивный destroy staged-верха с promote детей. */
static int test_staged_destroy_promotes_children(void) {
	scene();
	CHECK(g_window, 1, "scene");

	FormaWidget *top = forma_box_create(g_window, forma_box_config());
	CHECK(top, 2, "top");
	FormaWidget *a = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	FormaWidget *b = forma_box_create(g_window, forma_box_config());
	CHECK(a && b, 3, "children");
	CHECK(forma_widget_add(top, a) && forma_widget_add(top, b), 4, "compose");
	FormaWidget *leaf = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	CHECK(leaf && forma_widget_add(b, leaf), 5, "nested leaf");

	FormaObjectId a_id = wid(a), b_id = wid(b), leaf_id = wid(leaf), top_id = wid(top);
	CHECK(forma_widget_destroy(top), 6, "staged destroy must succeed");
	CHECK(forma_tree_find(&g_window->tree, top_id) == FORMA_NODE_INVALID, 7, "top node freed");

	/* Дети пережили destroy: самостоятельные staged-верхы, b хранит leaf. */
	CHECK(forma_tree_find(&g_window->tree, a_id) != FORMA_NODE_INVALID, 8, "child a alive");
	CHECK(!forma_tree_node_linked(&g_window->tree, forma_tree_find(&g_window->tree, a_id)), 9, "child a promoted to staged top");
	CHECK(!forma_tree_node_linked(&g_window->tree, forma_tree_find(&g_window->tree, b_id)), 10, "child b promoted to staged top");
	CHECK(forma_tree_parent(&g_window->tree, forma_tree_find(&g_window->tree, leaf_id)) == forma_tree_find(&g_window->tree, b_id), 11, "leaf still under b");
	/* Дети — самостоятельные staged-верхы: destroy каждого работает. */
	CHECK(forma_widget_destroy(a), 12, "promoted child a is destroyable");
	/* Уничтожение b с живым leaf: leaf остаётся. */
	CHECK(forma_widget_destroy(b), 13, "destroy staged b");
	CHECK(forma_tree_find(&g_window->tree, leaf_id) != FORMA_NODE_INVALID, 14, "leaf survives b destroy");
	CHECK(forma_widget_destroy(leaf), 15, "destroy promoted leaf");

	forma_window_destroy(g_window);
	printf("OK detached: staged destroy promotes children\n");
	return 0;
}

/* Т4: рекурсивный delete staged-поддерева. */
static int test_staged_delete_recursive(void) {
	scene();
	CHECK(g_window, 1, "scene");

	FormaWidget *top = forma_box_create(g_window, forma_box_config());
	CHECK(top, 2, "top");
	FormaWidget *kids[8];
	for (int i = 0; i < 8; i++) {
		kids[i] = forma_box_create(g_window, forma_box_config());
		CHECK(kids[i], 3, "kid create");
		CHECK(forma_widget_add(top, kids[i]), 4, "kid add");
		FormaWidget *leaf = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
		CHECK(leaf && forma_widget_add(kids[i], leaf), 5, "leaf add");
	}

	FormaObjectId top_id = wid(top);
	FormaObjectId kid_ids[8];
	for (int i = 0; i < 8; i++)
		kid_ids[i] = wid(kids[i]);
	CHECK(forma_widget_delete(top), 6, "staged delete must succeed");
	CHECK(forma_tree_find(&g_window->tree, top_id) == FORMA_NODE_INVALID, 7, "top gone");
	for (int i = 0; i < 8; i++)
		CHECK(forma_tree_find(&g_window->tree, kid_ids[i]) == FORMA_NODE_INVALID, 8, "whole subtree freed recursively");

	forma_window_destroy(g_window);
	printf("OK detached: staged delete recursive\n");
	return 0;
}

/* Т5: set_root принимает staged-верх; замена корня уничтожает старое
 * поддерево; повторный set_root активного виджета отклоняется. */
static int test_set_root_staged(void) {
	scene();
	CHECK(g_window, 1, "scene");

	FormaWidget *r1 = forma_box_create(g_window, forma_box_config(.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(r1, 2, "r1");
	FormaWidget *inner = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	CHECK(inner && forma_widget_add(r1, inner), 3, "compose r1");
	FormaObjectId inner_id = wid(inner);

	CHECK(forma_window_set_root(g_window, r1), 4, "set_root staged top");
	CHECK(forma_window_get_root(g_window) == r1, 5, "root installed");
	CHECK(forma_tree_node_linked(&g_window->tree, forma_tree_find(&g_window->tree, wid(r1))), 6, "root linked into forest");
	CHECK(forma_window_set_root(g_window, r1), 7, "re-set same root is no-op");
	CHECK(!forma_window_set_root(g_window, inner), 8, "set_root of active child must fail");

	/* Замена: старое поддерево уничтожается (контракт set_root). */
	FormaWidget *r2 = forma_box_create(g_window, forma_box_config(.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(r2 && forma_window_set_root(g_window, r2), 9, "swap root");
	CHECK(forma_tree_find(&g_window->tree, inner_id) == FORMA_NODE_INVALID, 10, "old subtree destroyed on swap");
	CHECK(forma_window_get_root(g_window) == r2, 11, "new root active");

	forma_window_destroy(g_window);
	printf("OK detached: set_root staged\n");
	return 0;
}

/* Т6: reparent staged<->active, циклы, двойное родительство. */
static int test_reparent_staged_active_and_cycles(void) {
	FormaWidget *root = scene();
	CHECK(root, 1, "scene");

	FormaWidget *active_parent = forma_box_create(g_window, forma_box_config());
	CHECK(active_parent && forma_widget_add(root, active_parent), 2, "active parent");

	FormaWidget *staged_top = forma_box_create(g_window, forma_box_config());
	CHECK(staged_top, 3, "staged top");
	FormaWidget *staged_kid = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
	CHECK(staged_kid && forma_widget_add(staged_top, staged_kid), 4, "staged kid");

	/* staged -> active: поддерево целиком становится активным. */
	CHECK(forma_widget_reparent(staged_top, active_parent), 5, "reparent staged into active");
	CHECK(forma_tree_node_active(&g_window->tree, forma_tree_find(&g_window->tree, wid(staged_top))), 6, "staged tree now active");

	/* active -> staged: ветка уходит в staged-контекст. */
	FormaWidget *staged_sink = forma_box_create(g_window, forma_box_config());
	CHECK(staged_sink, 7, "staged sink");
	CHECK(forma_widget_reparent(staged_kid, staged_sink), 8, "reparent active child under staged sink");
	CHECK(!forma_tree_node_active(&g_window->tree, forma_tree_find(&g_window->tree, wid(staged_kid))), 9, "branch moved to staged");

	/* Цикл: активный родитель под собственного потомка. */
	CHECK(!forma_widget_reparent(active_parent, staged_top), 10, "cycle rejected");
	/* Двойное родительство: add уже линкованного виджета. */
	CHECK(!forma_widget_add(staged_top, staged_kid), 11, "double parent rejected");

	forma_window_destroy(g_window);
	printf("OK detached: reparent staged/active + cycles\n");
	return 0;
}

/* Т7: большое staged-дерево (сотни виджетов), подключение одним link,
 * структурная целостность после подключения. */
static int test_large_staged_tree(void) {
	FormaWidget *root = scene();
	CHECK(root, 1, "scene");

	enum { BRANCHES = 40, KIDS = 25 }; /* 1000 + верх */
	FormaWidget *top = forma_box_create(g_window, forma_box_config());
	CHECK(top, 2, "top");
	FormaWidget **branches = malloc((size_t)BRANCHES * sizeof *branches);
	CHECK(branches, 3, "alloc");
	for (int i = 0; i < BRANCHES; i++) {
		branches[i] = forma_box_create(g_window, forma_box_config());
		if (!branches[i] || !forma_widget_add(top, branches[i])) { free(branches); return 4; }
		for (int k = 0; k < KIDS; k++) {
			FormaWidget *leaf = forma_button_create(g_window, forma_button_config(.text = forma_string("")));
			if (!leaf || !forma_widget_add(branches[i], leaf)) { free(branches); return 5; }
		}
	}

	CHECK(!forma_tree_node_active(&g_window->tree, forma_tree_find(&g_window->tree, wid(top))), 6, "staged before link");
	CHECK(forma_widget_add(root, top), 7, "one-shot link of 1001-node subtree");
	CHECK(forma_tree_node_active(&g_window->tree, forma_tree_find(&g_window->tree, wid(top))), 8, "active after link");

	/* Точечная проверка структуры: ветвь 7, ребёнок 3. */
	FormaNodeIndex b7 = forma_tree_find(&g_window->tree, wid(branches[7]));
	CHECK(forma_tree_parent(&g_window->tree, b7) == forma_tree_find(&g_window->tree, wid(top)), 9, "branch parent intact");
	FormaNodeIndex kid = forma_tree_first_child(&g_window->tree, b7);
	for (int k = 0; k < 3; k++) kid = forma_tree_next_sibling(&g_window->tree, kid);
	CHECK(kid != FORMA_NODE_INVALID && forma_tree_parent(&g_window->tree, kid) == b7, 10, "leaf intact");
	forma_window_render(g_window);
	CHECK(forma_tree_is_visible(&g_window->tree, kid), 11, "deep leaf visible");

	free(branches);
	forma_window_destroy(g_window);
	printf("OK detached: large staged tree one-shot link\n");
	return 0;
}

/* Т8: окно уничтожается с живыми staged-деревьями; повторное использование
 * ObjectIds и освобождение узлов не оставляет следов. */
static int test_window_destroy_with_staged(void) {
	scene();
	CHECK(g_window, 1, "scene");

	for (int i = 0; i < 5; i++) {
		FormaWidget *top = forma_box_create(g_window, forma_box_config());
		CHECK(top, 2, "staged top");
		CHECK(forma_widget_add(top, forma_button_create(g_window, forma_button_config(.text = forma_string("")))), 3, "compose staged");
		/* часть остаётся staged до конца окна */
	}

	forma_window_destroy(g_window);
	g_window = NULL;
	printf("OK detached: window destroy with staged trees\n");
	return 0;
}

int forma_test_entry_test_detached_composition(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_init_node_invariant())) return code;
	if ((code = test_staged_compose_and_link())) return code;
	if ((code = test_staged_destroy_promotes_children())) return code;
	if ((code = test_staged_delete_recursive())) return code;
	if ((code = test_set_root_staged())) return code;
	if ((code = test_reparent_staged_active_and_cycles())) return code;
	if ((code = test_large_staged_tree())) return code;
	if ((code = test_window_destroy_with_staged())) return code;
	printf("test_detached_composition: OK\n");
	return 0;
}
