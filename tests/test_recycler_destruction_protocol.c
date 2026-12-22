#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Astra Task D: единый lifetime-протокол уничтожения RecyclerView.
 *
 * 1. Generic forma_widget_destroy / forma_widget_discard_unattached из
 *    пользовательского колбэка на unattached recycler не освобождают память
 *    во время активной операции: классовый request_destroy-перехват принимает
 *    запрос (sticky), освобождение откладывается до end_mutation.
 * 2. Отказ forma_recycler_set после begin_mutation балансирует
 *    mutation-scope; последующие операции работают.
 * 3. После принятого destroy-запроса новые пользовательские колбэки
 *    (unbind/bind/create/fill) не запускаются; forma_recycler_destroy в
 *    колбэке возвращает true.
 * 4. Отказ постановки отложенного удаления (OOM очереди мутаций) не теряет
 *    запрос: sticky-состояние отклоняет операции; следующая операция
 *    завершает уничтожение (одна попытка на вход, без retries).
 * 5. Прерванная перестройка prefix не читается: reposition/spacer/
 *    detach_out_of_count пропускаются — unbind «хвостовых» экземпляров не
 *    выполняется после запроса уничтожения.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *g_window;
static long g_height_calls;
static long g_bind_calls;
static long g_unbind_calls;
static long g_create_calls;
static long g_fill_calls;
static long g_destroy_on_unbind_after;  /* N-й unbind принимает destroy-запрос; 0 — никогда */
static long g_destroy_on_bind_after;
static bool g_destroy_on_create;
static bool g_recycler_destroy_ret;
static bool g_widget_destroy_ret;
static uint64_t g_count_seen;

static void counters_reset(void) {
	g_height_calls = 0;
	g_bind_calls = 0;
	g_unbind_calls = 0;
	g_create_calls = 0;
	g_fill_calls = 0;
	g_destroy_on_unbind_after = 0;
	g_destroy_on_bind_after = 0;
	g_destroy_on_create = false;
	g_recycler_destroy_ret = false;
	g_widget_destroy_ret = false;
	g_count_seen = 0;
}

static FormaWidget *test_scene(void) {
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("recycler destruction protocol"), .width = 400, .height = 300
	));
	if (!g_window) return NULL;
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(g_window, root)) return NULL;
	return root;
}

static FormaWidget *make_recycler(FormaWidget *root, FormaRecyclerHeightFn height_fn, void *height_userdata) {
	FormaWidget *rec = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill()
	));
	if (!rec) return NULL;
	if (root && !forma_widget_add(root, rec)) return NULL;
	if (height_fn && !forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_fn, .height_userdata = height_userdata
	))) return NULL;
	return rec;
}

/* ---------- колбэки ---------- */

static float height_benign(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	g_height_calls++;
	return 20.0f;
}

static float height_destroy_recycler(uint64_t index, void *userdata) {
	(void)index;
	g_height_calls++;
	forma_recycler_destroy((FormaWidget *)userdata);
	return 20.0f;
}

/* finding 1: generic forma_widget_destroy из height_fn. Память обязана
 * остаться валидной до конца операции — get_count сразу после запроса
 * доказывает отсутствие немедленного освобождения. */
static float height_destroy_generic(uint64_t index, void *userdata) {
	(void)index;
	g_height_calls++;
	g_widget_destroy_ret = forma_widget_destroy((FormaWidget *)userdata);
	g_count_seen = forma_recycler_get_count((FormaWidget *)userdata);
	return 20.0f;
}

static float height_destroy_discard(uint64_t index, void *userdata) {
	(void)index;
	g_height_calls++;
	g_widget_destroy_ret = forma_widget_discard_unattached((FormaWidget *)userdata);
	g_count_seen = forma_recycler_get_count((FormaWidget *)userdata);
	return 20.0f;
}

static FormaWidget *tpl_create(unsigned template_id, void *userdata) {
	(void)template_id;
	g_create_calls++;
	FormaWidget *root = forma_button_create(g_window, forma_button_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)
	));
	if (g_destroy_on_create && root) g_recycler_destroy_ret = forma_recycler_destroy((FormaWidget *)userdata);
	return root;
}

static void tpl_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)root;
	(void)template_id;
	(void)userdata;
	g_fill_calls++;
}

static void tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	g_bind_calls++;
	if (g_destroy_on_bind_after && g_bind_calls >= g_destroy_on_bind_after)
		g_recycler_destroy_ret = forma_recycler_destroy((FormaWidget *)userdata);
}

static void tpl_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	g_unbind_calls++;
	if (g_destroy_on_unbind_after && g_unbind_calls >= g_destroy_on_unbind_after)
		g_recycler_destroy_ret = forma_recycler_destroy((FormaWidget *)userdata);
}

static FormaRecyclerTemplate proto_template(void) {
	/* userdata проставляется вызывающей стороной через поле. */
	FormaRecyclerTemplate tpl = {
		.template_id = 1, .create = tpl_create, .bind = tpl_bind,
		.unbind = tpl_unbind, .fill = tpl_fill
	};
	return tpl;
}

/* ---------- finding 1: generic destroy из колбэка ---------- */

/* Unattached recycler: forma_widget_destroy из height_fn во время
 * set_count. Перехват request_destroy принимает запрос — память жива
 * (get_count в колбэке), освобождение ровно одно, в end_mutation. */
static int test_widget_destroy_from_height_fn_unattached(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");

	FormaWidget *rec = make_recycler(NULL, NULL, NULL);
	CHECK(rec, 2, "recycler create");
	/* A1: узел существует от create; unattached = unlinked staged-верх. */
	CHECK(!forma_tree_node_linked(&g_window->tree, forma_tree_find(&g_window->tree, forma_object_id(&rec->object))), 3, "recycler must be unattached");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_generic, .height_userdata = rec
	)), 4, "set destroying height_fn");

	CHECK(forma_recycler_set_count(rec, 5), 5, "set_count with generic destroy from height_fn");
	CHECK(g_widget_destroy_ret == true, 6, "forma_widget_destroy must accept deferred request");
	CHECK(g_count_seen == 5, 7, "recycler memory freed under callback (UAF)");
	CHECK(g_height_calls == 1, 8, "height_fn called after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: generic forma_widget_destroy from height_fn on unattached recycler\n");
	return 0;
}

/* Тот же протокол для forma_widget_discard_unattached (второй generic-путь
 * уничтожения unattached-виджетов). */
static int test_discard_unattached_from_height_fn(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");

	FormaWidget *rec = make_recycler(NULL, NULL, NULL);
	CHECK(rec, 2, "recycler create");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_discard, .height_userdata = rec
	)), 3, "set destroying height_fn");

	CHECK(forma_recycler_set_count(rec, 5), 4, "set_count with discard from height_fn");
	CHECK(g_widget_destroy_ret == true, 5, "discard_unattached must accept deferred request");
	CHECK(g_count_seen == 5, 6, "recycler memory freed under callback (UAF)");
	CHECK(g_height_calls == 1, 7, "height_fn called after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: forma_widget_discard_unattached from height_fn on unattached recycler\n");
	return 0;
}

/* ---------- finding 2: баланс scope/mutation при отказе set ---------- */

/* Некорректные constraints и отказ prefix_reserve (переполнение count)
 * отклоняют forma_recycler_set / set_count после begin_mutation: выход
 * обязан балансировать end_mutation и scope_end, иначе recycler навсегда
 * теряет работоспособность (pre-fix: следующий set_count возвращал false,
 * очередь мутаций дерева переставала коммититься). */
static int test_scope_balance_after_failed_set(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_benign
	)), 4, "set benign height_fn");

	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.constraints.min_width = forma_metric(100.0f), .constraints.max_width = forma_metric(10.0f)
	)) == false, 5, "invalid constraints must be rejected");

	CHECK(forma_recycler_set_count(rec, 5), 6, "set_count after rejected set (scope leak)");
	CHECK(forma_recycler_set_count(rec, UINT64_MAX) == false, 7, "prefix reserve overflow must be rejected");
	CHECK(forma_recycler_set_count(rec, 7), 8, "set_count after balanced reserve failure");
	/* OPT-03: heights-кэш измеряет полный диапазон только при первом
	 * заполнении (5 вызовов), равный count не вызывает height_fn, рост
	 * перечитывает только новые записи (5 -> 7: два вызова). До OPT-03
	 * каждый рост перестраивал префикс целиком: 5 + 0 + 7 = 12. */
	CHECK(g_height_calls == 7, 9, "height_fn call count mismatch");

	forma_window_destroy(g_window);

	/* Runtime recreation: предыдущее окно закрыто без последствий утечки. */
	CHECK(test_scene(), 10, "scene recreate");
	root = forma_window_get_root(g_window);
	CHECK(root, 11, "root recreate");
	rec = make_recycler(root, height_benign, NULL);
	CHECK(rec, 12, "recycler recreate");
	CHECK(forma_recycler_set_count(rec, 3), 13, "set_count on fresh window");
	forma_window_destroy(g_window);
	printf("OK recycler: failed set keeps scope/mutation balanced\n");
	return 0;
}

/* ---------- finding 3: колбэки после принятого destroy-запроса ---------- */

/* Astra repro: unbind -> forma_recycler_destroy(rec) == true -> bind не
 * вызывается. Путь notify_removed: экземпляр удалённого диапазона. */
static int test_unbind_destroy_no_bind_notify_removed(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 2), 5, "set_count");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 2, 6, "instances bound after render");

	counters_reset();
	g_destroy_on_unbind_after = 1;
	CHECK(forma_recycler_notify_removed(rec, 0, 1), 7, "notify_removed");
	CHECK(g_unbind_calls == 1, 8, "unbind not invoked exactly once");
	CHECK(g_recycler_destroy_ret == true, 9, "forma_recycler_destroy must report accepted request");
	CHECK(g_bind_calls == 0, 10, "bind invoked after accepted destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: unbind destroy in notify_removed stops bind\n");
	return 0;
}

/* Тот же инвариант для shift-пути notify_removed: первый unbind проходит
 * без запроса, shift-unbind второго экземпляра принимает destroy-запрос —
 * bind сдвинутого экземпляра и unbind третьего не выполняются. */
static int test_unbind_destroy_no_bind_shift(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 3), 5, "set_count");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 3, 6, "instances bound after render");

	counters_reset();
	g_destroy_on_unbind_after = 2;
	CHECK(forma_recycler_notify_removed(rec, 0, 1), 7, "notify_removed");
	CHECK(g_unbind_calls == 2, 8, "removed-range and shift unbind expected");
	CHECK(g_recycler_destroy_ret == true, 9, "forma_recycler_destroy must report accepted request");
	CHECK(g_bind_calls == 0, 10, "bind invoked after accepted destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: unbind destroy in notify_removed shift stops bind\n");
	return 0;
}

/* rebind-путь forma_recycler_refresh: первый rebind проходит полностью,
 * unbind второго принимает destroy-запрос — bind второго и весь третий
 * экземпляр не обрабатываются. */
static int test_unbind_destroy_no_bind_refresh(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 3), 5, "set_count");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 3, 6, "instances bound after render");

	counters_reset();
	g_destroy_on_unbind_after = 2;
	CHECK(forma_recycler_refresh(rec), 7, "refresh");
	CHECK(g_unbind_calls == 2, 8, "rebind unbinds not exactly two");
	CHECK(g_recycler_destroy_ret == true, 9, "forma_recycler_destroy must report accepted request");
	CHECK(g_bind_calls == 1, 10, "bind ran after accepted destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: unbind destroy in refresh rebind stops bind\n");
	return 0;
}

/* Shift-путь notify_inserted: первый rebind проходит полностью, unbind
 * второго экземпляра принимает destroy-запрос — bind второго не
 * выполняется. */
static int test_unbind_destroy_no_bind_notify_inserted(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 3), 5, "set_count");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 3, 6, "instances bound after render");

	counters_reset();
	g_destroy_on_unbind_after = 2;
	CHECK(forma_recycler_notify_inserted(rec, 0, 1), 7, "notify_inserted");
	CHECK(g_unbind_calls == 2, 8, "shift unbinds not exactly two");
	CHECK(g_recycler_destroy_ret == true, 9, "forma_recycler_destroy must report accepted request");
	CHECK(g_bind_calls == 1, 10, "bind ran after accepted destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: unbind destroy in notify_inserted shift stops bind\n");
	return 0;
}

/* create-колбэк во время render-синхронизации уничтожает recycler:
 * fill/bind экземпляра не запускаются, свежесозданный корень очищается,
 * render завершается без UAF. */
static int test_create_destroy_during_sync(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 2), 5, "set_count");

	g_destroy_on_create = true;
	forma_window_render(g_window);
	CHECK(g_create_calls == 1, 6, "sync continued after accepted destroy request");
	CHECK(g_recycler_destroy_ret == true, 7, "forma_recycler_destroy must report accepted request");
	CHECK(g_fill_calls == 0, 8, "fill invoked after accepted destroy request");
	CHECK(g_bind_calls == 0, 9, "bind invoked after accepted destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: create destroy during sync stops fill/bind\n");
	return 0;
}

/* ---------- finding 4: sticky destruction при OOM очереди мутаций ---------- */

static void *failing_alloc(void *ptr, size_t size) {
	(void)ptr;
	(void)size;
	return NULL;
}

/* Постановка отложенного удаления требует роста очереди мутаций дерева;
 * отказ аллокации не теряет запрос: recycler не возвращается к обычной
 * работе (операции отклоняются, height_fn не вызывается), следующая
 * операция завершает уничтожение. Очередь предварительно заполнена до
 * ёмкости 16 (16 detached-виджетов под внешним scope), чтобы постановка
 * удаления гарантированно требовала роста. */
static int test_sticky_destroy_oom(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_recycler, .height_userdata = rec
	)), 4, "set destroying height_fn with self userdata");

	FormaWidget *fillers[16];
	for (int i = 0; i < 16; i++) {
		fillers[i] = forma_button_create(g_window, forma_button_config(
			.text = forma_string(""), .size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)
		));
		CHECK(fillers[i], 5, "filler create");
		CHECK(forma_widget_add(root, fillers[i]), 6, "filler attach");
	}

	FormaTree *tree = &g_window->tree;
	FormaObjectId rec_id = forma_object_id(&rec->object);
	forma_tree_mutation_scope_begin(tree);
	for (int i = 0; i < 16; i++)
		CHECK(forma_widget_detach(fillers[i]), 7, "filler detach queues mutation");
	CHECK(tree->mutations_count == tree->mutations_capacity && tree->mutations_capacity >= 16, 8, "mutation queue not at capacity");

	forma_tree_alloc_hook = failing_alloc;
	bool first = forma_recycler_set_count(rec, 5);
	forma_tree_alloc_hook = NULL;
	CHECK(first == true, 9, "set_count completing with sticky destruction");
	CHECK(g_height_calls == 1, 10, "height_fn call count after deferred destroy");
	CHECK(forma_tree_find(tree, forma_object_id(&rec->object)) != FORMA_NODE_INVALID, 11, "queued delete failed but recycler vanished");

	/* Sticky: операции отклоняются, колбэки не запускаются, retries нет. */
	forma_tree_alloc_hook = failing_alloc;
	bool second = forma_recycler_set_count(rec, 6);
	forma_tree_alloc_hook = NULL;
	CHECK(second == false, 12, "operation must be rejected while destruction pending");
	CHECK(g_height_calls == 1, 13, "height_fn called after failed enqueue");

	/* Восстановление: следующая операция завершает уничтожение. */
	bool third = forma_recycler_set_count(rec, 7);
	CHECK(third == false, 14, "operation after accepted destroy request must be rejected");
	forma_tree_mutation_scope_end(tree);
	CHECK(forma_tree_find(tree, rec_id) == FORMA_NODE_INVALID, 15, "deferred delete not committed");
	CHECK(g_height_calls == 1, 16, "height_fn called during recovery");

	forma_window_destroy(g_window);
	printf("OK recycler: OOM in mutation queue keeps destruction sticky\n");
	return 0;
}

/* ---------- finding 5: прерванная перестройка prefix ---------- */

/* Увеличение count при уничтожении из первого height_fn: неполный prefix не
 * читается — reposition/spacer/detach пропускаются, колбэки не
 * перезапускаются, уничтожение завершается ровно один раз. */
static int test_prefix_interruption_count_increase(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, height_benign, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 2), 5, "set_count uniform->variable");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 2, 6, "instances bound after render");

	counters_reset();
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_recycler, .height_userdata = rec
	)), 7, "swap to destroying height_fn");
	CHECK(forma_recycler_set_count(rec, 5), 8, "set_count increase with destroy from first height_fn");
	CHECK(g_height_calls == 1, 9, "height_fn called after destroy request");
	CHECK(g_unbind_calls == 0, 10, "unbind restarted after destroy request");
	CHECK(g_bind_calls == 0, 11, "bind restarted after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: interrupted prefix rebuild skips dependent ops (increase)\n");
	return 0;
}

/* Уменьшение count (3 -> 2): перестройка прерывается на i=1, pre-fix
 * detach_out_of_count отвязывал «хвостовой» экземпляр (новый unbind-колбэк
 * после принятого destroy-запроса). После исправления зависимые операции
 * пропускаются — unbind не вызывается. */
static int test_prefix_interruption_no_unbind(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(root, height_benign, NULL);
	CHECK(rec, 3, "recycler create");
	FormaRecyclerTemplate tpl = proto_template();
	tpl.userdata = rec;
	CHECK(forma_recycler_add_template(rec, &tpl), 4, "add template");
	CHECK(forma_recycler_set_count(rec, 3), 5, "set_count uniform->variable");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 3, 6, "instances bound after render");

	counters_reset();
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_recycler, .height_userdata = rec
	)), 7, "swap to destroying height_fn");
	CHECK(forma_recycler_set_count(rec, 2), 8, "set_count decrease with destroy from first height_fn");
	CHECK(g_height_calls == 1, 9, "height_fn called after destroy request");
	CHECK(g_unbind_calls == 0, 10, "detach_out_of_count ran after destroy request (stale prefix use)");

	forma_window_destroy(g_window);
	printf("OK recycler: interrupted prefix rebuild skips detach_out_of_count\n");
	return 0;
}

int forma_test_entry_test_recycler_destruction_protocol(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_widget_destroy_from_height_fn_unattached())) return code;
	if ((code = test_discard_unattached_from_height_fn())) return code;
	if ((code = test_scope_balance_after_failed_set())) return code;
	if ((code = test_unbind_destroy_no_bind_notify_removed())) return code;
	if ((code = test_unbind_destroy_no_bind_shift())) return code;
	if ((code = test_unbind_destroy_no_bind_refresh())) return code;
	if ((code = test_unbind_destroy_no_bind_notify_inserted())) return code;
	if ((code = test_create_destroy_during_sync())) return code;
	if ((code = test_sticky_destroy_oom())) return code;
	if ((code = test_prefix_interruption_count_increase())) return code;
	if ((code = test_prefix_interruption_no_unbind())) return code;
	printf("test_recycler_destruction_protocol: OK\n");
	return 0;
}
