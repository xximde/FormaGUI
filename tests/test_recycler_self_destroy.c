#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * LIFETIME-2: самоуничтожение RecyclerView из пользовательских колбэков.
 *
 * height_fn/bind/unbind вызываются внутри операций мутации (set_count,
 * notify_*, refresh, set). Колбэк, уничтожающий сам recycler — напрямую
 * (forma_recycler_destroy) или через общий widget API (forma_widget_delete) —
 * не должен оставлять вызывающую операцию над освобождённой памятью, должен
 * приводить к ровно одному освобождению и обязан прекращать дальнейшие
 * вызовы пользовательских колбэков (повторного callback после destruction
 * быть не должно).
 *
 * Механика: мутаторы держат дерево под forma_tree_mutation_scope (удаление
 * из колбэка откладывается до конца операции), forma_recycler_destroy под
 * in_mutation откладывает освобождение флагом destroy_requested до
 * end_mutation, а циклы колбэков прекращаются по forma_recycler_gone.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *g_window;
static long g_height_calls;
static long g_bind_calls;
static long g_unbind_calls;
static bool g_destroy_on_bind;
static bool g_destroy_on_unbind;

static void counters_reset(void) {
	g_height_calls = 0;
	g_bind_calls = 0;
	g_unbind_calls = 0;
	g_destroy_on_bind = false;
	g_destroy_on_unbind = false;
}

static FormaWidget *test_scene(void) {
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("recycler self destroy"), .width = 400, .height = 300
	));
	if (!g_window) return NULL;
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(g_window, root)) return NULL;
	return root;
}

static FormaWidget *make_recycler(FormaRecyclerHeightFn height_fn, void *height_userdata) {
	FormaWidget *rec = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill()
	));
	if (!rec) return NULL;
	if (height_fn && !forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_fn, .height_userdata = height_userdata
	))) return NULL;
	return rec;
}

/* ---------- колбэки ---------- */

static void destroy_in_callback(FormaWidget *rec, FormaRecyclerHeightFn *slot) {
	(void)slot;
	g_height_calls++;
	/* Прямой публичный путь уничтожения: под in_mutation откладывается до
	 * end_mutation, колбэки прекращаются. */
	forma_recycler_destroy(rec);
}

static void delete_in_callback(FormaWidget *rec, void *userdata) {
	(void)userdata;
	g_height_calls++;
	/* Общий widget API: forma_widget_delete под mutation scope откладывается. */
	forma_widget_delete(rec);
}

static float height_destroy_direct(uint64_t index, void *userdata) {
	(void)index;
	destroy_in_callback((FormaWidget *)userdata, NULL);
	return 20.0f;
}

static float height_delete_generic(uint64_t index, void *userdata) {
	(void)index;
	delete_in_callback((FormaWidget *)userdata, userdata);
	return 20.0f;
}

static FormaWidget *tpl_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	return forma_button_create(g_window, forma_button_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)
	));
}

static void tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	g_bind_calls++;
	if (g_destroy_on_bind) forma_recycler_destroy((FormaWidget *)userdata);
}

static void tpl_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	g_unbind_calls++;
	if (g_destroy_on_unbind) forma_recycler_destroy((FormaWidget *)userdata);
}

/* ---------- тесты ---------- */

/* height_fn уничтожает recycler (прямой forma_recycler_destroy) во время
 * prefix_rebuild в forma_recycler_set_count: операция завершается, колбэк
 * вызывается ровно один раз, окно закрывается без двойного освобождения. */
static int test_height_fn_destroy_in_set_count(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");
	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_widget_add(root, rec), 4, "attach recycler");
	CHECK(forma_recycler_add_template(rec, &(FormaRecyclerTemplate){
		.template_id = 1, .create = tpl_create, .bind = tpl_bind, .unbind = tpl_unbind,
		.userdata = rec
	}), 5, "add template");
	/* height_fn ставится после attach: userdata — сам recycler. */
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_direct, .height_userdata = rec
	)), 6, "set destroying height_fn");

	CHECK(forma_recycler_set_count(rec, 5), 7, "set_count with destroying height_fn");
	CHECK(g_height_calls == 1, 8, "height_fn called more than once after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: height_fn forma_recycler_destroy inside set_count\n");
	return 0;
}

/* height_fn уничтожает recycler через forma_widget_delete (общий widget API):
 * deferred-delete под mutation scope, дальнейшие height_fn не вызываются. */
static int test_height_fn_widget_delete_in_set_count(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");
	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_widget_add(root, rec), 4, "attach recycler");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_delete_generic, .height_userdata = rec
	)), 5, "set destroying height_fn");

	CHECK(forma_recycler_set_count(rec, 5), 6, "set_count");
	CHECK(g_height_calls == 1, 7, "height_fn called after delete request");

	forma_window_destroy(g_window);
	printf("OK recycler: height_fn forma_widget_delete inside set_count\n");
	return 0;
}

/* unbind-колбэк уничтожает recycler во время forma_recycler_notify_removed:
 * итерация пула прекращается, bind после запроса не вызывается, операция
 * возвращает true. */
static int test_unbind_destroy_in_notify_removed(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_widget_add(root, rec), 4, "attach recycler");
	CHECK(forma_recycler_add_template(rec, &(FormaRecyclerTemplate){
		.template_id = 1, .create = tpl_create, .bind = tpl_bind, .unbind = tpl_unbind,
		.userdata = rec
	}), 5, "add template");
	CHECK(forma_recycler_set_count(rec, 2), 6, "set_count");

	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls >= 1, 7, "no instance bound after render");

	counters_reset();
	g_destroy_on_unbind = true;
	CHECK(forma_recycler_notify_removed(rec, 0, 1), 8, "notify_removed with destroying unbind");
	CHECK(g_unbind_calls == 1, 9, "unbind called more than once after destroy request");
	CHECK(g_bind_calls == 0, 10, "bind invoked after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: unbind forma_recycler_destroy inside notify_removed\n");
	return 0;
}

/* bind-колбэк уничтожает recycler во время forma_recycler_refresh:
 * rebind-цикл прекращается, операция завершается без UAF. */
static int test_bind_destroy_in_refresh(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_widget_add(root, rec), 4, "attach recycler");
	CHECK(forma_recycler_add_template(rec, &(FormaRecyclerTemplate){
		.template_id = 1, .create = tpl_create, .bind = tpl_bind, .unbind = tpl_unbind,
		.userdata = rec
	}), 5, "add template");
	CHECK(forma_recycler_set_count(rec, 1), 6, "set_count");
	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(g_bind_calls == 1, 7, "instance bound");

	counters_reset();
	g_destroy_on_bind = true;
	CHECK(forma_recycler_refresh(rec), 8, "refresh with destroying bind");
	CHECK(g_unbind_calls == 1, 9, "rebind unbind not invoked exactly once");
	CHECK(g_bind_calls == 1, 10, "bind invoked after destroy request (extra call)");

	forma_window_destroy(g_window);
	printf("OK recycler: bind forma_recycler_destroy inside refresh\n");
	return 0;
}

/* forma_recycler_set с height_fn на uniform-списке с записями: height_fn
 * уничтожает recycler — set отклоняется, конфиг не дозаписывается. */
static int test_set_height_fn_destroy_rejected(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");
	FormaWidget *root = forma_window_get_root(g_window);
	CHECK(root, 2, "root");

	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 3, "recycler create");
	CHECK(forma_widget_add(root, rec), 4, "attach recycler");
	CHECK(forma_recycler_set_count(rec, 3), 5, "set_count uniform");

	bool applied = forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_direct, .height_userdata = rec
	));
	CHECK(applied == false, 6, "set must reject after destroy from height_fn");

	forma_window_destroy(g_window);
	printf("OK recycler: set rejected when height_fn destroys recycler\n");
	return 0;
}

/* Never-attached recycler (вне дерева): forma_recycler_destroy из height_fn
 * откладывается флагом и выполняется forma_widget_destroy в end_mutation —
 * операция не работает с освобождённой памятью. */
static int test_out_of_tree_destroy_deferred(void) {
	counters_reset();
	CHECK(test_scene(), 1, "scene");

	/* Создан, но не добавлен в корень: staged-верх (A1 — узел существует
	 * от create, unattached == unlinked). */
	FormaWidget *rec = make_recycler(NULL, NULL);
	CHECK(rec, 2, "recycler create");
	CHECK(forma_recycler_set(rec, forma_recycler_config(
		.height_fn = height_destroy_direct, .height_userdata = rec
	)), 3, "set destroying height_fn");
	CHECK(!forma_tree_node_linked(&g_window->tree, forma_tree_find(&g_window->tree, forma_object_id(&rec->object))), 4, "recycler must be out of tree");

	CHECK(forma_recycler_set_count(rec, 5), 5, "set_count on out-of-tree recycler");
	CHECK(g_height_calls == 1, 6, "height_fn called after destroy request");

	forma_window_destroy(g_window);
	printf("OK recycler: out-of-tree destroy deferred to end_mutation\n");
	return 0;
}

int forma_test_entry_test_recycler_self_destroy(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_height_fn_destroy_in_set_count())) return code;
	if ((code = test_height_fn_widget_delete_in_set_count())) return code;
	if ((code = test_unbind_destroy_in_notify_removed())) return code;
	if ((code = test_bind_destroy_in_refresh())) return code;
	if ((code = test_set_height_fn_destroy_rejected())) return code;
	if ((code = test_out_of_tree_destroy_deferred())) return code;
	printf("test_recycler_self_destroy: OK\n");
	return 0;
}
