#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Fault-injection тесты буфера hit-регионов окна при нехватке памяти.
 *
 * Контракт: рост буфера - единственная аллоцирующая операция; отказ роста
 * отклоняет регион, но не меняет состояние окна (буфер, ёмкость, count и
 * содержимое целы), а восстановление памяти возвращает операцию в строй.
 * Заполненные регионы остаются в hit-test. Устоявшийся кадр (перезапись
 * регионов в пределах накопленной ёмкости) не аллоцирует вовсе - этим
 * объясняется самовосстановление после кадра с отказом.
 *
 * Хук forma_window_hit_region_alloc_hook перехватывает только рост буфера
 * регионов; libc-выделения окна, дерева и SDL он не касается.
 */

static size_t g_alloc_calls;
static bool g_fail_all;
static void *g_last_ptr;

static void *test_alloc(void *ptr, size_t size) {
	g_alloc_calls++;
	g_last_ptr = ptr;
	if (g_fail_all) return NULL;
	return realloc(ptr, size);
}

static void hook_set(bool fail_all) {
	g_alloc_calls = 0;
	g_fail_all = fail_all;
	forma_window_hit_region_alloc_hook = test_alloc;
}

static void hook_reset(void) {
	forma_window_hit_region_alloc_hook = NULL;
	g_fail_all = false;
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *test_window(void) {
	return forma_window_create(forma_window_config(.title = forma_string("hit region oom"), .width = 800, .height = 600));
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

/* Ячейка 50x50 без перекрытий: index -> (x, y) левого верхнего угла. */
enum { k_cell = 50 };

static float cell_x(size_t index) { return (float)((index % 16) * k_cell); }
static float cell_y(size_t index) { return (float)((index / 16) * k_cell); }

static bool add_region(FormaWindow *window, size_t index, FormaObjectId id) {
	return forma_window_add_hit_region(window, cell_x(index), cell_y(index), (float)k_cell, (float)k_cell, false, id);
}

static bool region_matches(const FormaPlatformHitRegion *r, size_t index, FormaObjectId id) {
	return r->x == cell_x(index) && r->y == cell_y(index) && r->width == (float)k_cell &&
		r->height == (float)k_cell && !r->draggable && r->id == id;
}

/* A1: рост при OOM отклоняет регион, состояние окна не меняется; после
 * восстановления тот же регион принимается, рост происходит, hit-test
 * видит восстановленный регион, а переживший буфер продолжает работать. */
static int test_growth_oom_keeps_state(void) {
	FormaWindow *window = test_window();
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 2, "set root");
	FormaObjectId root_id = forma_object_id(&root->object);
	CHECK(root_id != 0, 3, "root identity");

	hook_set(false);
	CHECK(add_region(window, 0, root_id), 4, "первый регион");
	CHECK(g_alloc_calls == 1, 5, "первый рост аллоцирует");
	CHECK(window->hit_region_capacity == 16, 6, "начальная ёмкость");
	for (size_t i = 1; i < 16; i++) CHECK(add_region(window, i, root_id), 7, "наполнение");
	CHECK(g_alloc_calls == 1, 8, "наполнение в пределах ёмкости не аллоцирует");
	CHECK(window->hit_region_count == 16, 9, "буфер полон");

	FormaPlatformHitRegion *buffer_before = window->hit_regions;
	FormaPlatformHitRegion snapshot[16];
	memcpy(snapshot, window->hit_regions, sizeof snapshot);

	hook_set(true);
	size_t attempts = g_alloc_calls;
	/* Ячейка 16: (0, 50) - внутри буфера места нет, требуется рост. */
	CHECK(!add_region(window, 16, root_id), 10, "рост при OOM должен отказать");
	CHECK(g_alloc_calls == attempts + 1, 11, "ровно одна попытка аллокации");
	CHECK(g_last_ptr == (void *)buffer_before, 12, "хук получил прежний блок");
	CHECK(window->hit_regions == buffer_before, 13, "буфер не заменён");
	CHECK(window->hit_region_capacity == 16, 14, "ёмкость не изменилась");
	CHECK(window->hit_region_count == 16, 15, "count не изменился");
	CHECK(memcmp(window->hit_regions, snapshot, sizeof snapshot) == 0, 16, "содержимое буфера цело");
	CHECK(forma_window_hit_test(window, 25.0f, 75.0f).kind == FORMA_HIT_TEST_NONE, 17, "отказавший регион не в hit-test");
	FormaHitTestTarget survivor = forma_window_hit_test(window, 25.0f, 25.0f);
	CHECK(survivor.kind == FORMA_HIT_TEST_WIDGET && survivor.id == root_id && survivor.enabled, 18, "пережившие регионы срабатывают");

	/* Повторный отказ: состояние остаётся стабильным. */
	CHECK(!add_region(window, 16, root_id), 19, "повторный рост при OOM отказывает");
	CHECK(window->hit_regions == buffer_before && window->hit_region_count == 16 && window->hit_region_capacity == 16, 20, "повторный отказ не изменил состояние");
	hook_reset();

	hook_set(false);
	CHECK(add_region(window, 16, root_id), 21, "тот же регион после восстановления");
	CHECK(window->hit_region_capacity == 32, 22, "ёмкость выросла");
	CHECK(window->hit_region_count == 17, 23, "регион зарегистрирован");
	CHECK(region_matches(&window->hit_regions[16], 16, root_id), 24, "содержимое восстановленного региона");
	FormaHitTestTarget recovered = forma_window_hit_test(window, 25.0f, 75.0f);
	CHECK(recovered.kind == FORMA_HIT_TEST_WIDGET && recovered.id == root_id && recovered.enabled, 25, "hit-test видит восстановленный регион");
	hook_reset();

	forma_window_destroy(window);
	return 0;
}

/* A2: перезапись регионов нового кадра в пределах накопленной ёмкости не
 * аллоцирует вовсе - кадр после отказа восстанавливается без памяти. */
static int test_frame_rebuild_never_allocates(void) {
	FormaWindow *window = test_window();
	CHECK(window != NULL, 30, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 31, "set root");
	FormaObjectId root_id = forma_object_id(&root->object);

	hook_set(false);
	for (size_t i = 0; i < 64; i++) CHECK(add_region(window, i, root_id), 32, "наполнение");
	CHECK(window->hit_region_capacity == 64, 33, "ёмкость выросла до 64");
	CHECK(g_alloc_calls == 3, 34, "три роста: 16, 32, 64");
	hook_reset();

	hook_set(true);
	/* Имитация начала кадра: forma_window_render сбрасывает count перед
	 * traversal, ёмкость сохраняется. */
	window->hit_region_count = 0;
	for (size_t i = 0; i < 64; i++) CHECK(add_region(window, i, root_id), 35, "регионы нового кадра");
	CHECK(g_alloc_calls == 0, 36, "устоявшийся кадр не аллоцирует");
	CHECK(window->hit_region_count == 64, 37, "все регионы кадра зарегистрированы");
	/* Один регион сверх ёмкости при OOM отказывает и не рвёт кадр. */
	CHECK(!add_region(window, 64, root_id), 38, "регион сверх ёмкости при OOM отказывает");
	CHECK(window->hit_region_count == 64, 39, "count после отказа");
	for (size_t i = 0; i < 64; i += 7)
		CHECK(region_matches(&window->hit_regions[i], i, root_id), 40, "выборочная проверка содержимого");
	hook_reset();

	forma_window_destroy(window);
	return 0;
}

/* NULL-аргументы и первый рост при OOM: отказ без побочных эффектов. */
static int test_invalid_arguments_and_first_growth_oom(void) {
	CHECK(!forma_window_add_hit_region(NULL, 0.0f, 0.0f, 10.0f, 10.0f, false, 0), 50, "NULL-окно");

	FormaWindow *window = test_window();
	CHECK(window != NULL, 51, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 52, "set root");
	FormaObjectId root_id = forma_object_id(&root->object);

	hook_set(true);
	CHECK(!forma_window_add_hit_region(window, 0.0f, 0.0f, 50.0f, 50.0f, false, root_id), 53, "первый рост при OOM отказывает");
	CHECK(window->hit_regions == NULL && window->hit_region_capacity == 0 && window->hit_region_count == 0, 54, "пустая карта не изменилась");
	CHECK(forma_window_hit_test(window, 25.0f, 25.0f).kind == FORMA_HIT_TEST_NONE, 55, "hit-test пуст");
	hook_reset();

	hook_set(false);
	CHECK(add_region(window, 0, root_id), 56, "первый регион после восстановления");
	CHECK(window->hit_region_capacity == 16 && window->hit_region_count == 1, 57, "рост состоялся");
	hook_reset();

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_hit_region_oom(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"growth OOM keeps state", test_growth_oom_keeps_state},
		{"frame rebuild never allocates", test_frame_rebuild_never_allocates},
		{"invalid arguments and first growth OOM", test_invalid_arguments_and_first_growth_oom}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		hook_reset();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_hit_region_oom: OK\n");
	return 0;
}
