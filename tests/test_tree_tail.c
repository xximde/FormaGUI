#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * P01: инвариант хвоста sibling chain (last_child) при O(1) append.
 *
 * ФормаTree хранит last_child для корневого леса и каждого node; все точки
 * изменения цепочки (attach, remove, reorder, reparent) обязаны его
 * поддерживать, иначе следующий append попадёт на устаревший хвост и chain
 * разорвётся. Тест гоняет детерминированный набор граничных случаев и
 * рандомизированную смесь операций, после каждой проверяя для каждого живого
 * parent совпадение last_child с фактическим хвостом цепочки, parent-указатели
 * детей и отсутствие циклов.
 */

static FormaWindow *g_win;

static FormaTree *tree(void) { return &g_win->tree; }

static FormaNodeIndex node_of(FormaWidget *w) {
	return forma_tree_find(tree(), forma_object_id(&w->object));
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

/* Совпадение last_child с фактическим хвостом цепочки parent, корректность
 * parent-указателей детей, отсутствие циклов. parent == FORMA_NODE_INVALID
 * означает корневой лес. */
static int check_parent(FormaNodeIndex parent) {
	FormaTree *t = tree();
	FormaNodeIndex head = parent == FORMA_NODE_INVALID ? t->first_child : t->nodes[parent].first_child;
	FormaNodeIndex last = parent == FORMA_NODE_INVALID ? t->last_child : t->nodes[parent].last_child;
	FormaNodeIndex cur = head, tail = FORMA_NODE_INVALID;
	int count = 0;
	while (cur != FORMA_NODE_INVALID) {
		if (t->nodes[cur].parent != parent) return 1;
		tail = cur;
		cur = t->nodes[cur].next_sibling;
		if (++count > 100000) return 2; /* цикл в chain */
	}
	if (tail != last) return 3;
	return 0;
}

/* Лес и каждый живой node как parent. */
static int check_all(void) {
	int rc = check_parent(FORMA_NODE_INVALID);
	if (rc) return rc;
	for (uint32_t i = 1; i < tree()->nodes_count; i++) {
		/* Свободные slot'ы free-list различимы по NULL widget после {0}-сброса
		 * только для никогда не занятых; занятость проверяем через id-поиск. */
		FormaWidget *w = tree()->nodes[i].widget;
		if (!w) continue;
		/* freed slot хранит устаревший widget, поэтому parent-проверка от
		 * несуществующего в цепочке узла просто вернёт пустой chain. */
		rc = check_parent((FormaNodeIndex)i);
		if (rc) return rc;
	}
	return 0;
}

/* Свободные slot'ы: free_node пишет {.parent = free_head} — остальные поля
 * обнуляются, в том числе widget, поэтому живость различима по NULL. */

static FormaWindow *test_window(void) {
	return forma_window_create(forma_window_config(.title = forma_string("tree tail"), .width = 400, .height = 300));
}

/* Контейнер верхнего уровня: создаётся unattached и прикрепляется к корневому
 * лесу напрямую. */
static FormaWidget *make_forest_box(void) {
	FormaWidget *box = forma_box_create(g_win, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box) return NULL;
	if (forma_tree_attach(tree(), box, FORMA_NODE_INVALID) == FORMA_NODE_INVALID) return NULL;
	return box;
}

static FormaWidget *make_box(FormaWidget *parent) {
	FormaWidget *box = forma_box_create(g_win, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box) return NULL;
	if (parent && !forma_widget_add(parent, box)) return NULL;
	return box;
}

static FormaWidget *make_leaf(FormaWidget *parent) {
	FormaWidget *label = forma_label_create(g_win, forma_label_config(
		.text = forma_string("leaf"), .size.height = forma_size_fixed(20.0f)));
	if (!label) return NULL;
	if (!forma_widget_add(parent, label)) return NULL;
	return label;
}

/* ---------- граничные случаи ---------- */

static int test_tail_edges(void) {
	g_win = test_window();
	CHECK(g_win != NULL, 1, "create window");

	FormaWidget *root = make_forest_box();
	CHECK(root != NULL, 2, "create root");
	FormaNodeIndex root_node = node_of(root);
	CHECK(root_node != FORMA_NODE_INVALID, 3, "root not in tree");

	/* Пустой parent: head == last == INVALID. */
	CHECK(check_all() == 0, 4, "пустое дерево");

	FormaWidget *a = make_leaf(root);
	CHECK(a && check_all() == 0, 5, "первый append: last == единственный");

	FormaWidget *b = make_leaf(root);
	FormaWidget *c = make_leaf(root);
	CHECK(b && c && check_all() == 0, 6, "append в хвост");
	CHECK(node_of(c) == tree()->nodes[root_node].last_child, 7, "last == последний append");

	/* Снятие хвоста через remove. */
	CHECK(forma_widget_delete(c), 8, "delete tail");
	CHECK(node_of(b) == tree()->nodes[root_node].last_child, 9, "last == новый хвост");
	CHECK(check_all() == 0, 10, "инвариант после delete tail");

	/* Снятие единственного ребёнка. */
	CHECK(forma_widget_delete(b), 11, "delete b");
	CHECK(forma_widget_delete(a), 12, "delete a");
	CHECK(tree()->nodes[root_node].first_child == FORMA_NODE_INVALID &&
	      tree()->nodes[root_node].last_child == FORMA_NODE_INVALID, 13, "пустой parent");
	CHECK(check_all() == 0, 14, "инвариант после опустошения");

	/* Снятие из середины не трогает last. */
	FormaWidget *d = make_leaf(root);
	FormaWidget *e = make_leaf(root);
	FormaWidget *f = make_leaf(root);
	CHECK(d && e && f && check_all() == 0, 15, "три ребёнка");
	CHECK(forma_widget_delete(e), 16, "delete middle");
	CHECK(node_of(f) == tree()->nodes[root_node].last_child, 17, "last не изменился");
	CHECK(check_all() == 0, 18, "инвариант после delete middle");

	/* Reorder: LAST -> moved становится хвостом. */
	CHECK(forma_tree_reorder(tree(), node_of(d), FORMA_TREE_SIBLING_LAST), 19, "reorder LAST");
	CHECK(node_of(d) == tree()->nodes[root_node].last_child, 20, "last == moved");
	CHECK(check_all() == 0, 21, "инвариант после reorder LAST");

	/* Reorder: FIRST на хвосте -> last == prev. */
	CHECK(forma_tree_reorder(tree(), node_of(f), FORMA_TREE_SIBLING_FIRST), 22, "reorder FIRST");
	CHECK(node_of(d) == tree()->nodes[root_node].last_child, 23, "last == прежний хвост-сосед");
	CHECK(check_all() == 0, 24, "инвариант после reorder FIRST");

	/* Reorder: PREV на хвосте -> last == prev. */
	CHECK(forma_tree_reorder(tree(), node_of(d), FORMA_TREE_SIBLING_PREV), 25, "reorder PREV");
	CHECK(tree()->nodes[root_node].last_child == node_of(f), 26, "prev стал хвостом");
	CHECK(check_all() == 0, 27, "инвариант после reorder PREV");

	/* Reorder: NEXT на предпоследнем -> moved становится хвостом. */
	CHECK(forma_tree_reorder(tree(), node_of(d), FORMA_TREE_SIBLING_NEXT), 28, "reorder NEXT");
	CHECK(node_of(d) == tree()->nodes[root_node].last_child, 29, "moved стал хвостом");
	CHECK(check_all() == 0, 30, "инвариант после reorder NEXT");

	/* Reparent tail к другому parent. */
	FormaWidget *other = make_forest_box();
	CHECK(other != NULL, 31, "create other");
	CHECK(forma_tree_reparent_now(tree(), node_of(d), node_of(other)), 32, "reparent tail");
	CHECK(tree()->nodes[root_node].last_child == node_of(f), 33, "старый last == f");
	CHECK(tree()->nodes[node_of(other)].last_child == node_of(d), 34, "новый last == d");
	CHECK(check_all() == 0, 35, "инвариант после reparent tail");

	/* Reparent единственного ребёнка. */
	CHECK(forma_tree_reparent_now(tree(), node_of(d), root_node), 36, "reparent only child");
	CHECK(tree()->nodes[node_of(other)].first_child == FORMA_NODE_INVALID &&
	      tree()->nodes[node_of(other)].last_child == FORMA_NODE_INVALID, 37, "other опустошён");
	CHECK(check_all() == 0, 38, "инвариант после reparent only");

	/* Append после reparent-only: хвост восстанавливается корректно. */
	FormaWidget *g = make_leaf(other);
	CHECK(g && check_all() == 0, 39, "append в опустошённый parent");

	forma_window_destroy(g_win);
	g_win = NULL;
	return 0;
}

/* ---------- рандомизированная смесь ---------- */

static uint32_t lcg(uint32_t *state) {
	*state = *state * 1664525u + 1013904223u;
	return *state;
}

static int test_tail_random(void) {
	g_win = test_window();
	CHECK(g_win != NULL, 1, "create window");

	enum { k_max = 64 };
	FormaWidget *live[k_max];
	size_t live_count = 0;

	FormaWidget *containers[4];
	for (int i = 0; i < 4; i++) {
		containers[i] = i == 0 ? make_forest_box() : make_box(containers[i - 1]);
		CHECK(containers[i] != NULL, 2, "create containers");
	}
	FormaWidget *parents[5] = {NULL};
	for (int i = 0; i < 4; i++) parents[i] = containers[i];
	/* Корневой лес как пятый parent: контейнер нулевого уровня живёт в лесу. */
	FormaNodeIndex parent_nodes[5];
	for (int i = 0; i < 4; i++) parent_nodes[i] = node_of(containers[i]);
	parent_nodes[4] = FORMA_NODE_INVALID;
	/* parent 4 (лес): для forma_widget_add нужен widget-parent, поэтому лес
	 * наполняем только через forma_tree_attach узла существующего widget. */

	uint32_t rng = 0x12345678u;
	for (int step = 0; step < 4000; step++) {
		uint32_t op = lcg(&rng) % 100;
		size_t pi = lcg(&rng) % 5;
		if (op < 45) {
			/* attach листа (в лес - через attach последнего контейнера? нет:
			 * лес пополняем репарентом). */
			if (live_count == k_max) continue;
			if (pi == 4) {
				/* в лес: перенос случайного живого узла в корневой лес */
				if (!live_count) continue;
				FormaWidget *victim = live[lcg(&rng) % live_count];
				CHECK(forma_tree_reparent_now(tree(), node_of(victim), FORMA_NODE_INVALID), 3, "reparent to forest");
			} else {
				FormaWidget *leaf = make_leaf(parents[pi]);
				CHECK(leaf != NULL, 4, "create leaf");
				live[live_count++] = leaf;
			}
		} else if (op < 65) {
			/* delete случайного листа */
			if (!live_count) continue;
			size_t idx = lcg(&rng) % live_count;
			CHECK(forma_widget_delete(live[idx]), 5, "delete leaf");
			live[idx] = live[--live_count];
		} else if (op < 85) {
			/* reorder случайного живого узла */
			if (!live_count) continue;
			FormaWidget *victim = live[lcg(&rng) % live_count];
			static const FormaTreeSiblingPos positions[] = {
				FORMA_TREE_SIBLING_FIRST, FORMA_TREE_SIBLING_LAST,
				FORMA_TREE_SIBLING_PREV, FORMA_TREE_SIBLING_NEXT
			};
			FormaTreeSiblingPos pos = positions[lcg(&rng) % 4];
			CHECK(forma_tree_reorder(tree(), node_of(victim), pos), 6, "reorder");
		} else {
			/* reparent случайного живого узла под случайного контейнер */
			if (!live_count) continue;
			FormaWidget *victim = live[lcg(&rng) % live_count];
			size_t target = lcg(&rng) % 4;
			CHECK(forma_tree_reparent_now(tree(), node_of(victim), parent_nodes[target]), 7, "reparent");
		}
		int rc = check_all();
		if (rc) {
			fprintf(stderr, "инвариант нарушен на шаге %d (op %u): [%d]\n", step, op, rc);
			return 8 + step % 2;
		}
	}

	forma_window_destroy(g_win);
	g_win = NULL;
	return 0;
}

int forma_test_entry_test_tree_tail(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"tail edge cases", test_tail_edges},
		{"tail random mix", test_tail_random},
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_tree_tail: OK\n");
	return 0;
}
