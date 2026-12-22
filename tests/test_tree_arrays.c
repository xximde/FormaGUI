#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Тесты массивов дерева (nodes, pending_mutations) и ID-индекса при нехватке
 * памяти.
 *
 * Контракт, который проверяется: резерв ёмкости - единственная аллоцирующая
 * операция, поэтому отказ возможен только в росте массива; после отказа
 * содержимое, ёмкость и число записей не изменились, а операция повторительно
 * успешна, как только память доступна. Удаление узла не аллоцирует вовсе
 * (slots возвращаются в free-list, очередь мутаций очищается сменой длины).
 *
 * Алокации векторов дерева перехватывает forma_tree_alloc_hook, аллокации
 * hash-индекса - forma_idmap_alloc_hook. Хуки изолированы по контейнерам, а
 * libc-выделения (создание widget, окно) их не касаются.
 */

static size_t g_alloc_calls;
static bool g_fail_growth;
static bool g_fail_all;

/* Хук index: считает попытки и всегда отказывает. */
static size_t g_index_calls;

static void *index_alloc_fail(void *ptr, size_t size) {
	g_index_calls++;
	return ptr ? realloc(ptr, size) : NULL;
}

static void *test_alloc(void *ptr, size_t size) {
	g_alloc_calls++;
	/* Отказ имитирует realloc без памяти: исходный блок остаётся валидным. */
	if (g_fail_all) return NULL;
	if (g_fail_growth && ptr) return NULL;
	return realloc(ptr, size);
}

static void hook_set(bool fail_growth, bool fail_all) {
	g_alloc_calls = 0;
	g_fail_growth = fail_growth;
	g_fail_all = fail_all;
	forma_tree_alloc_hook = test_alloc;
}

static void hook_reset(void) {
	forma_tree_alloc_hook = NULL;
	g_fail_growth = false;
	g_fail_all = false;
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *test_window(const char *title) {
	return forma_window_create(forma_window_config(.title = forma_string(title), .width = 800, .height = 600));
}

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root) return NULL;
	if (!forma_window_set_root(window, root)) { forma_widget_destroy(root); return NULL; }
	return root;
}

static FormaWidget *test_label(FormaWindow *window) {
	return forma_label_create(window, forma_label_config(.text = forma_string("x")));
}

static FormaNodeIndex node_of(const FormaWidget *widget) {
	return forma_tree_find(&widget->window->tree, forma_object_id(&widget->object));
}

/* Живой child: создаёт label, прикрепляет к parent и добавляет в массив. */
static FormaWidget *add_child(FormaWindow *window, FormaWidget *parent, FormaWidget **kids, size_t *kid_count) {
	FormaWidget *kid = test_label(window);
	if (!kid) return NULL;
	if (!forma_widget_add(parent, kid)) { forma_widget_destroy(kid); return NULL; }
	kids[(*kid_count)++] = kid;
	return kid;
}

/* Инварианты storage: free-list без циклов и дублей, ровно на освобождённых
 * slots, занятые slots в нём отсутствуют; live-цепочка sibling'ов совпадает с
 * порядком создания; count равен числу живых узлов. */
static int check_invariants(FormaWindow *window, FormaWidget **live, size_t live_count, const char *where) {
	FormaTree *tree = &window->tree;
	CHECK(tree->nodes_count >= 1, 100, where);
	CHECK(tree->nodes != NULL, 101, where);
	CHECK(tree->nodes_count <= tree->nodes_capacity, 102, where);
	CHECK(tree->count == (uint32_t)(live_count + 1), 103, where);

	unsigned char *seen = calloc(tree->nodes_count, 1);
	CHECK(seen != NULL, 104, where);

	size_t freed = 0;
	FormaNodeIndex slot = tree->free_head;
	while (slot != FORMA_NODE_INVALID) {
		CHECK(slot > 0 && slot < tree->nodes_count, 105, where);
		CHECK(!seen[slot], 106, where);
		CHECK(tree->nodes[slot].widget == NULL, 107, where);
		seen[slot] = 1;
		freed++;
		slot = tree->nodes[slot].parent;
	}

	/* Slot занят тогда и только тогда, когда он не в free-list и имеет widget. */
	size_t occupied = 0;
	for (FormaNodeIndex i = 1; i < tree->nodes_count; i++) {
		bool is_freed = seen[i] != 0;
		CHECK(is_freed == (tree->nodes[i].widget == NULL), 108, where);
		if (!is_freed) occupied++;
	}
	free(seen);
	CHECK(occupied + freed + 1 == tree->nodes_count, 109, where);

	/* Очередь мутаций вне scope пуста. */
	CHECK(tree->mutations_count == 0, 110, where);

	/* ID-индекс покрывает ровно живые узлы. */
	CHECK(tree->index.count == tree->count, 116, where);

	/* Sibling chain корня: живые дети в порядке создания. */
	FormaNodeIndex root_node = node_of(forma_window_get_root(window));
	CHECK(root_node != FORMA_NODE_INVALID, 111, where);
	FormaNodeIndex child = forma_tree_first_child(tree, root_node);
	for (size_t i = 0; i < live_count; i++) {
		CHECK(child != FORMA_NODE_INVALID, 112, where);
		CHECK(forma_tree_widget(tree, child) == live[i], 113, where);
		CHECK(node_of(live[i]) == child, 114, where);
		child = forma_tree_next_sibling(tree, child);
	}
	CHECK(child == FORMA_NODE_INVALID, 115, where);
	return 0;
}

/* A1: первый reserve init при OOM - отказ с полностью обнулённым деревом. */
static int test_init_oom(void) {
	FormaTree tree;

	hook_set(false, true);
	if (forma_tree_init(&tree)) { hook_reset(); fprintf(stderr, "test_init_oom: init должен отказать\n"); return 1; }
	hook_reset();
	CHECK(tree.nodes == NULL && tree.nodes_count == 0 && tree.nodes_capacity == 0, 2, "init OOM: nodes");
	CHECK(tree.pending_mutations == NULL && tree.mutations_count == 0 && tree.mutations_capacity == 0, 3, "init OOM: mutations");
	CHECK(tree.index.slots == NULL && tree.index.capacity == 0 && tree.index.count == 0, 4, "init OOM: index");
	CHECK(tree.first_child == FORMA_NODE_INVALID && tree.free_head == FORMA_NODE_INVALID, 5, "init OOM: ссылки");
	CHECK(tree.count == 0 && tree.visit_depth == 0 && tree.mutation_scope_depth == 0, 6, "init OOM: counters");

	/* Уничтожение неинициализированного дерева безопасно. */
	forma_tree_destroy(&tree);

	CHECK(forma_tree_init(&tree), 7, "init после отказа");
	CHECK(tree.nodes_count == 1 && tree.nodes_capacity >= 1, 8, "slot 0 создан");
	forma_tree_destroy(&tree);
	CHECK(tree.nodes == NULL && tree.nodes_capacity == 0, 9, "destroy обнулил дерево");
	return 0;
}

/* A2 + A5: рост nodes при OOM отказывает без изменений, повтор успешен. */
static int test_attach_growth_oom(void) {
	FormaWindow *window = test_window("tree nodes oom");
	CHECK(window != NULL, 10, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 11, "set root");

	FormaTree *tree = &window->tree;
	size_t kid_count = 0;
	FormaWidget **kids = calloc(1024, sizeof(*kids));
	CHECK(kids != NULL, 12, "kids alloc");

	/* Заполняем slots ровно до текущей ёмкости: следующий attach обязан
	 * потребовать рост, а не переиспользование free-list. */
	hook_set(false, false);
	while (tree->nodes_count < tree->nodes_capacity) {
		CHECK(add_child(window, root, kids, &kid_count) != NULL, 13, "заполнение slots");
	}
	CHECK(tree->nodes_count == tree->nodes_capacity, 14, "slots полны");
	CHECK(tree->free_head == FORMA_NODE_INVALID, 15, "free-list пуст");
	CHECK(kid_count >= 1, 16, "есть дети");

	FormaTreeNode *nodes_before = tree->nodes;
	uint32_t capacity_before = tree->nodes_capacity;
	uint32_t count_before = tree->nodes_count;
	uint32_t live_before = tree->count;
	int code = check_invariants(window, kids, kid_count, "заполненный nodes");
	hook_reset();
	if (code) { free(kids); forma_window_destroy(window); return code; }

	/* A1: рост nodes теперь аллоцирует регистрация узла при forma_widget_init,
	 * а не attach. Отказ роста при create отклоняет создание целиком,
	 * ничего не меняя (попытка аллокации ровно одна). */
	hook_set(true, false);
	size_t calls_before = g_alloc_calls;
	FormaWidget *extra = test_label(window);
	CHECK(extra == NULL, 18, "create под отказом роста должен отказать");
	CHECK(g_alloc_calls == calls_before + 1, 19, "ровно одна попытка аллокации");
	CHECK(tree->nodes == nodes_before, 20, "указатель storage не изменился");
	CHECK(tree->nodes_capacity == capacity_before, 21, "ёмкость не изменилась");
	CHECK(tree->nodes_count == count_before, 22, "длина не изменилась");
	CHECK(tree->count == live_before, 23, "число узлов не изменилось");
	hook_reset();
	code = check_invariants(window, kids, kid_count, "после отказа роста");
	if (code) { free(kids); forma_window_destroy(window); return code; }

	/* A5: память снова доступна - та же операция проходит. */
	extra = test_label(window);
	CHECK(extra != NULL, 25, "create после отказа роста");
	CHECK(forma_widget_add(root, extra), 26, "attach после отказа роста");
	kids[kid_count++] = extra;
	CHECK(tree->nodes_capacity > capacity_before, 27, "ёмкость выросла");
	CHECK(node_of(extra) != FORMA_NODE_INVALID, 28, "widget найден");
	code = check_invariants(window, kids, kid_count, "после восстановления");
	free(kids);
	forma_window_destroy(window);
	if (code) return code;
	return 0;
}

/* A4: очередь отложенных мутаций отказывает при OOM без потери уже
 * поставленных в очередь записей; после восстановления очередь работает. */
static int test_queue_oom(void) {
	FormaWindow *window = test_window("tree queue oom");
	CHECK(window != NULL, 40, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 41, "set root");

	FormaTree *tree = &window->tree;
	size_t kid_count = 0;
	FormaWidget **kids = calloc(64, sizeof(*kids));
	CHECK(kids != NULL, 42, "kids alloc");
	for (int i = 0; i < 24; i++) CHECK(add_child(window, root, kids, &kid_count) != NULL, 43, "add child");

	hook_set(false, false);
	forma_tree_mutation_scope_begin(tree);

	/* Заполняем очередь до ёмкости: каждое request_detach добавляет запись. */
	size_t queued = 0;
	for (;;) {
		bool full = tree->mutations_capacity != 0 && tree->mutations_count == tree->mutations_capacity;
		if (full) break;
		CHECK(queued < kid_count, 44, "довольно widget для заполнения");
		FormaNodeIndex node = node_of(kids[queued]);
		CHECK(node != FORMA_NODE_INVALID, 45, "node найден");
		CHECK(forma_tree_request_detach(tree, node), 46, "queue detach");
		queued++;
	}
	CHECK(tree->mutations_count == tree->mutations_capacity, 47, "очередь полна");
	uint32_t count_before = tree->mutations_count;
	uint32_t capacity_before = tree->mutations_capacity;
	FormaTreeMutation *items_before = tree->pending_mutations;

	/* Следующая запись требует роста и должна быть отклонена. */
	FormaNodeIndex refused = node_of(kids[queued]);
	hook_set(true, false);
	size_t calls_before = g_alloc_calls;
	CHECK(!forma_tree_request_detach(tree, refused), 48, "queue должен отказать");
	CHECK(g_alloc_calls == calls_before + 1, 49, "ровно одна попытка аллокации");
	CHECK(tree->pending_mutations == items_before, 50, "буфер очереди не перемещён");
	CHECK(tree->mutations_count == count_before, 51, "длина очереди не изменилась");
	CHECK(tree->mutations_capacity == capacity_before, 52, "ёмкость очереди не изменилась");
	CHECK(forma_tree_is_detached(tree, refused) == false, 53, "отказавший node не скрыт");
	hook_reset();

	/* Отклонённая запись не «запомнена»: повтор после восстановления успешен. */
	CHECK(forma_tree_request_detach(tree, refused), 54, "queue после восстановления");
	queued++;
	CHECK(tree->mutations_count == count_before + 1, 55, "запись добавлена");
	CHECK(tree->mutations_capacity > capacity_before, 56, "рост разрешён при доступной памяти");

	size_t calls_before_commit = g_alloc_calls;
	forma_tree_mutation_scope_end(tree);
	CHECK(tree->mutations_count == 0, 57, "очередь очищена commit'ом");
	CHECK(g_alloc_calls == calls_before_commit, 58, "commit без аллокаций");
	for (size_t i = 0; i < queued; i++) CHECK(forma_widget_is_detached(kids[i]), 59, "queued detach применён");
	for (size_t i = queued; i < kid_count; i++) CHECK(!forma_widget_is_detached(kids[i]), 60, "нетронутый node виден");

	int code = check_invariants(window, kids, kid_count, "после commit");
	/* Повторный цикл: буфер переиспользуется без новых аллокаций. */
	hook_set(true, false);
	size_t reuse_calls = g_alloc_calls;
	forma_tree_mutation_scope_begin(tree);
	for (size_t i = 0; i < queued; i++) CHECK(forma_tree_request_attach(tree, node_of(kids[i])), 60, "повторная очередь без роста");
	forma_tree_mutation_scope_end(tree);
	CHECK(g_alloc_calls == reuse_calls, 61, "переиспользование буфера без аллокаций");
	hook_reset();
	for (size_t i = 0; i < kid_count; i++) CHECK(!forma_widget_is_detached(kids[i]), 62, "attach применён");

	free(kids);
	forma_window_destroy(window);
	if (code) return code;
	return 0;
}

/* Удаление узлов не аллоцирует: slots уходят в free-list, длина не растёт. */
static int test_delete_is_allocation_free(void) {
	FormaWindow *window = test_window("tree delete noalloc");
	CHECK(window != NULL, 70, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 71, "set root");

	FormaTree *tree = &window->tree;
	size_t kid_count = 0;
	FormaWidget **kids = calloc(200, sizeof(*kids));
	CHECK(kids != NULL, 72, "kids alloc");
	for (int i = 0; i < 120; i++) CHECK(add_child(window, root, kids, &kid_count) != NULL, 73, "add child");

	uint32_t nodes_count_before = tree->nodes_count;
	uint32_t nodes_capacity_before = tree->nodes_capacity;

	hook_set(true, true);
	for (size_t i = 0; i < kid_count; i++) CHECK(forma_widget_delete(kids[i]), 74, "delete без аллокаций");
	CHECK(g_alloc_calls == 0, 75, "ни одной аллокации при удалении");
	CHECK(tree->nodes_count == nodes_count_before, 76, "storage не сжимается");
	CHECK(tree->nodes_capacity == nodes_capacity_before, 77, "ёмкость сохранена");
	hook_reset();

	FormaWidget *survivors[1] = {root};
	int code = check_invariants(window, &survivors[0], 0, "после массового удаления");
	FormaNodeIndex freed = 0;
	for (FormaNodeIndex slot = tree->free_head; slot != FORMA_NODE_INVALID; slot = tree->nodes[slot].parent) freed++;
	/* Slots: slot 0 + root + все дети. Освобождены только дети. */
	CHECK(freed == nodes_count_before - 2, 78, "все slots детей в free-list");

	/* Переиспользование: новые attach берут slots из free-list без аллокаций. */
	kid_count = 0;
	hook_set(true, false);
	for (int i = 0; i < 50; i++) CHECK(add_child(window, root, kids, &kid_count) != NULL, 79, "attach из free-list");
	CHECK(g_alloc_calls == 0, 80, "переиспользование без аллокаций");
	hook_reset();
	code = check_invariants(window, kids, kid_count, "после переиспользования");

	free(kids);
	forma_window_destroy(window);
	if (code) return code;
	return 0;
}

/* Стресс: чередование add/delete с активным хуком - содержимое детерминировано. */
static int test_stress_add_delete(void) {
	FormaWindow *window = test_window("tree stress");
	CHECK(window != NULL, 90, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 91, "set root");

	FormaTree *tree = &window->tree;
	size_t capacity = 4096;
	FormaWidget **all = calloc(capacity, sizeof(*all));
	FormaWidget **live = calloc(capacity, sizeof(*live));
	CHECK(all != NULL && live != NULL, 92, "test arrays");

	hook_set(false, false);
	size_t total = 0;
	size_t live_count = 0;
	for (int round = 0; round < 40; round++) {
		for (int i = 0; i < 40; i++) {
			CHECK(total < capacity, 93, "вместимость теста");
			FormaWidget *kid = add_child(window, root, all, &total);
			CHECK(kid != NULL, 94, "add в стрессе");
			live[live_count++] = kid;
		}
		/* Удаляем каждый третий живой узел, сохраняя относительный порядок. */
		size_t kept = 0;
		for (size_t i = 0; i < live_count; i++) {
			if (i % 3 == 1) {
				CHECK(forma_widget_delete(live[i]), 95, "delete в стрессе");
				continue;
			}
			live[kept++] = live[i];
		}
		live_count = kept;
	}
	hook_reset();

	int code = check_invariants(window, live, live_count, "стресс");
	/* Пик одновременных узлов намного меньше числа созданных: slots
	 * переиспользуются, вектор не растёт под каждую вставку. */
	CHECK(tree->nodes_count >= live_count + 1, 96, "slots живых узлов");
	CHECK(tree->nodes_count < total + 2, 97, "переиспользование slots");

	free(all);
	free(live);
	forma_window_destroy(window);
	if (code) return code;
	return 0;
}

/* A3: отказ резерва index делает attach полностью unsuccessful - ни один
 * контейнер не изменён, потому что оба резерва выполняются до точки
 * невозврата. */
static int test_attach_index_oom(void) {
	FormaWindow *window = test_window("tree index oom");
	CHECK(window != NULL, 130, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 131, "set root");

	FormaTree *tree = &window->tree;
	size_t kid_count = 0;
	FormaWidget **kids = calloc(1024, sizeof(*kids));
	CHECK(kids != NULL, 132, "kids alloc");

	/* Заполняем index до предела коэффициента загрузки: следующая вставка
	 * обязана потребовать новый блок. */
	hook_set(false, false);
	while (tree->index.count < tree->index.capacity / 2)
		CHECK(add_child(window, root, kids, &kid_count) != NULL, 133, "заполнение index");
	CHECK(tree->index.used == tree->index.count, 134, "tombstone'ов нет");
	CHECK(tree->free_head == FORMA_NODE_INVALID, 135, "free-list пуст");
	CHECK(kid_count >= 1, 136, "есть дети");

	FormaTreeNode *nodes_before = tree->nodes;
	uint32_t nodes_capacity_before = tree->nodes_capacity;
	uint32_t nodes_count_before = tree->nodes_count;
	FormaNodeIndex free_head_before = tree->free_head;
	uint32_t live_before = tree->count;
	FormaIdMapSlot *slots_before = tree->index.slots;
	uint32_t index_capacity_before = tree->index.capacity;
	int code = check_invariants(window, kids, kid_count, "заполненный index");
	if (code) { free(kids); forma_window_destroy(window); return code; }

	/* A1: регистрация узла происходит при init виджета — проба OOM переехала
	 * с attach на create: idmap_reserve упирается в рост index, отказ
	 * атомарен, состояние дерева не меняется. */
	g_index_calls = 0;
	g_alloc_calls = 0;
	forma_idmap_alloc_hook = index_alloc_fail;

	FormaWidget *extra = test_label(window);
	CHECK(extra == NULL, 138, "create под отказом index должен отказать");
	CHECK(g_index_calls == 1, 139, "ровно одна попытка аллокации index");
	CHECK(g_alloc_calls == 0, 140, "векторы дерева не тронуты");
	CHECK(tree->nodes == nodes_before, 141, "storage узлов не изменился");
	CHECK(tree->nodes_capacity == nodes_capacity_before, 142, "ёмкость узлов не изменилась");
	CHECK(tree->nodes_count == nodes_count_before, 143, "длина узлов не изменилась");
	CHECK(tree->free_head == free_head_before, 144, "free-list не изменился");
	CHECK(tree->count == live_before, 145, "число узлов не изменилось");
	CHECK(tree->index.slots == slots_before, 146, "блок index не заменён");
	CHECK(tree->index.capacity == index_capacity_before, 147, "ёмкость index не изменилась");

	forma_idmap_alloc_hook = NULL;
	hook_reset();
	code = check_invariants(window, kids, kid_count, "после отказа index");
	if (code) { free(kids); forma_window_destroy(window); return code; }

	FormaWidget *again = test_label(window);
	CHECK(again != NULL, 150, "create label после отказа");
	CHECK(forma_widget_add(root, again), 151, "attach после восстановления");
	kids[kid_count++] = again;
	CHECK(tree->index.capacity > index_capacity_before, 152, "ёмкость index выросла");
	CHECK(node_of(again) != FORMA_NODE_INVALID, 153, "widget найден");
	code = check_invariants(window, kids, kid_count, "после восстановления index");
	free(kids);
	forma_window_destroy(window);
	if (code) return code;
	return 0;
}

int forma_test_entry_test_tree_arrays(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"init OOM", test_init_oom},
		{"attach growth OOM + recovery", test_attach_growth_oom},
		{"attach index OOM is atomic", test_attach_index_oom},
		{"mutation queue OOM + reuse", test_queue_oom},
		{"delete is allocation-free", test_delete_is_allocation_free},
		{"add/delete stress invariants", test_stress_add_delete}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		hook_reset();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_tree_arrays: OK\n");
	return 0;
}
