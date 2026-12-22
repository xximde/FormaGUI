#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "core/forma_namemap.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Тесты индекса имён Window при нехватке памяти.
 *
 * Проверяется контракт двух фаз: резерв индекса выполняется в stage вместе с
 * копией имени, поэтому commit и снятие имени не аллоцируют вовсе. Отказ
 * stage оставляет прежнее имя widget и прежнюю запись индекса; после
 * восстановления памяти та же операция проходит, старое имя перестаёт
 * резолвиться - в индексе не остаётся ни дублей, ни висячих ключей.
 *
 * Хук forma_namemap_alloc_hook перехватывает только аллокации самого индекса;
 * выделения widget'ов, дерева и SDL он не касается.
 *
 * Ожидаемые имена хранятся в собственных буферах теста: буфер имени widget
 * принадлежит widget'у и освобождается при удалении или переименовании, а
 * проверять содержимое индекса нужно и после таких событий.
 */

static size_t g_alloc_calls;
static bool g_fail_all;

static void *test_alloc(void *ptr, size_t size) {
	g_alloc_calls++;
	if (g_fail_all) return NULL;
	return realloc(ptr, size);
}

static void hook_set(bool fail_all) {
	g_alloc_calls = 0;
	g_fail_all = fail_all;
	forma_namemap_alloc_hook = test_alloc;
}

static void hook_reset(void) {
	forma_namemap_alloc_hook = NULL;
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

static FormaWidget *named_label(FormaWindow *window, const char *name) {
	return forma_label_create(window, forma_label_config(.text = forma_string("x"), .name = forma_string(name)));
}

/* Индекс содержит ровно ожидаемое число записей, каждое живое имя резолвится
 * в свой widget, а каждое снятое или отказавшее имя не резолвится вовсе. */
static int check_names(FormaWindow *window, FormaWidget **live, char live_names[][32], size_t live_count, const char *const *dead, size_t dead_count, const char *where) {
	CHECK(window->name_index.count == (uint32_t)live_count, 100, where);
	for (size_t i = 0; i < live_count; i++) {
		CHECK(forma_window_find_widget(window, live_names[i]) == live[i], 101, where);
		CHECK(live[i]->name && strcmp(live[i]->name, live_names[i]) == 0, 102, where);
	}
	for (size_t i = 0; i < dead_count; i++)
		CHECK(forma_window_find_widget(window, dead[i]) == NULL, 103, where);
	return 0;
}

/* Имена заполняют индекс ровно до предела коэффициента загрузки: следующий
 * stage обязан потребовать новый блок. Widget'ы прикрепляются к root, чтобы
 * проверка удаления шла через обычный путь forma_widget_delete. */
static int fill_to_boundary(FormaWindow *window, FormaWidget *root, FormaWidget **kids, char names[][32], size_t *count) {
	FormaNameMap *index = &window->name_index;
	/* Первый create выделяет блок индекса (ёмкость 8): без него предела
	 * заполнения ещё нет, и условие цикла было бы ложно. */
	while (index->capacity == 0 || index->count < index->capacity / 2) {
		char buf[32];
		snprintf(buf, sizeof buf, "kid_%zu", *count);
		FormaWidget *kid = named_label(window, buf);
		CHECK(kid != NULL, 110, "create именованного label");
		CHECK(*count < 64, 111, "вместимость теста");
		CHECK(forma_widget_add(root, kid), 113, "attach");
		snprintf(names[(*count)], 32, "%s", buf);
		kids[(*count)++] = kid;
	}
	CHECK(index->count == index->capacity / 2, 112, "индекс заполнен до предела");
	return 0;
}

/* C1: OOM резерва при создании widget с именем - create отказывает,
 * остальные имена целы, повтор после восстановления успешен. */
static int test_create_named_oom(void) {
	FormaWindow *window = test_window("names create oom");
	CHECK(window != NULL, 10, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 11, "set root");

	static FormaWidget *kids[64];
	static char names[64][32];
	size_t kid_count = 0;
	int code = fill_to_boundary(window, root, kids, names, &kid_count);
	CHECK(code == 0, 12, "наполнение индекса");
	CHECK(window->name_index.used == window->name_index.count, 13, "tombstone'ов нет");

	hook_set(true);
	size_t calls_before = g_alloc_calls;
	CHECK(named_label(window, "late") == NULL, 14, "create при OOM должен отказать");
	CHECK(g_alloc_calls == calls_before + 1, 15, "ровно одна попытка аллокации");
	CHECK(window->name_index.count == (uint32_t)kid_count, 16, "записей не добавилось");
	CHECK(forma_window_find_widget(window, "late") == NULL, 17, "отказавшее имя не в индексе");
	hook_reset();

	code = check_names(window, kids, names, kid_count, (const char *[]){"late"}, 1, "после отказа создания");
	if (code) { forma_window_destroy(window); return code; }

	FormaWidget *late = named_label(window, "late");
	CHECK(late != NULL, 18, "create после восстановления");
	CHECK(window->name_index.capacity > window->name_index.used, 19, "ёмкость выросла");
	snprintf(names[kid_count], 32, "late");
	kids[kid_count++] = late;
	code = check_names(window, kids, names, kid_count, NULL, 0, "после восстановления");
	forma_window_destroy(window);
	return code;
}

/* C2: OOM при переименовании - прежнее имя и его запись сохраняются. */
static int test_rename_oom_keeps_old_name(void) {
	FormaWindow *window = test_window("names rename oom");
	CHECK(window != NULL, 30, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 31, "set root");

	static FormaWidget *kids[64];
	static char names[64][32];
	size_t kid_count = 0;
	int code = fill_to_boundary(window, root, kids, names, &kid_count);
	CHECK(code == 0, 32, "наполнение индекса");

	FormaWidget *target = kids[0];
	CHECK(target != NULL && kid_count >= 2, 33, "есть переименуемый");

	hook_set(true);
	size_t calls_before = g_alloc_calls;
	CHECK(!forma_widget_set_name(target, "renamed"), 34, "set_name при OOM должен отказать");
	CHECK(g_alloc_calls == calls_before + 1, 35, "ровно одна попытка аллокации");
	CHECK(window->name_index.count == (uint32_t)kid_count, 36, "число записей не изменилось");
	CHECK(target->name && strcmp(target->name, names[0]) == 0, 37, "прежнее имя сохранено");
	CHECK(forma_window_find_widget(window, names[0]) == target, 38, "прежнее имя резолвится");
	CHECK(forma_window_find_widget(window, "renamed") == NULL, 39, "новое имя не в индексе");
	hook_reset();

	code = check_names(window, kids, names, kid_count, (const char *[]){"renamed"}, 1, "после отказа rename");
	if (code) { forma_window_destroy(window); return code; }

	CHECK(forma_widget_set_name(target, "renamed"), 40, "set_name после восстановления");
	CHECK(window->name_index.count == (uint32_t)kid_count, 41, "rename заменил запись, не добавил");
	char old_copy[32];
	snprintf(old_copy, sizeof old_copy, "%s", names[0]);
	const char *old_names[1] = { old_copy };
	snprintf(names[0], 32, "renamed");
	code = check_names(window, kids, names, kid_count, old_names, 1, "после восстановления rename");
	forma_window_destroy(window);
	return code;
}

/* Удаление именованных widget не аллоцирует и снимает их имена из индекса. */
static int test_delete_is_allocation_free(void) {
	FormaWindow *window = test_window("names delete noalloc");
	CHECK(window != NULL, 50, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 51, "set root");

	static FormaWidget *kids[64];
	static char names[64][32];
	size_t kid_count = 0;
	int code = fill_to_boundary(window, root, kids, names, &kid_count);
	CHECK(code == 0, 52, "наполнение индекса");

	hook_set(true);
	for (size_t i = 0; i < kid_count; i++) CHECK(forma_widget_delete(kids[i]), 53, "delete без аллокаций");
	CHECK(g_alloc_calls == 0, 54, "ни одной аллокации при удалении");
	CHECK(window->name_index.count == 0, 55, "индекс очищен");
	for (size_t i = 0; i < kid_count; i++) CHECK(forma_window_find_widget(window, names[i]) == NULL, 56, "имена удалённых не резолвятся");

	/* Компакция tombstone'ов - это аллокация, поэтому при запрещённой памяти
	 * создание именованного widget корректно отказывает, не трогая индекс. */
	FormaNameMapSlot *slots_before = window->name_index.slots;
	uint32_t capacity_before = window->name_index.capacity;
	for (int i = 0; i < 4; i++) {
		char buf[32];
		snprintf(buf, sizeof buf, "fresh_%d", i);
		CHECK(named_label(window, buf) == NULL, 57, "create при OOM компакции должен отказать");
	}
	CHECK(window->name_index.count == 0 && window->name_index.used == kid_count, 58, "отказ не изменил счётчики");
	CHECK(window->name_index.slots == slots_before, 59, "блок индекса не заменён");
	CHECK(window->name_index.capacity == capacity_before, 60, "ёмкость индекса не изменилась");
	hook_reset();

	static FormaWidget *fresh[4];
	static char fresh_names[4][32];
	for (int i = 0; i < 4; i++) {
		char buf[32];
		snprintf(buf, sizeof buf, "fresh_%d", i);
		fresh[i] = named_label(window, buf);
		CHECK(fresh[i] != NULL, 61, "create после восстановления памяти");
		snprintf(fresh_names[i], 32, "%s", buf);
	}
	CHECK(window->name_index.count == 4, 62, "компакция перенесла только живые записи");
	CHECK(window->name_index.used == 4, 63, "tombstone'ы схлопнуты");
	code = check_names(window, fresh, fresh_names, 4, (const char *[]){names[0]}, 1, "после компакции");
	forma_window_destroy(window);
	return code;
}

/* Чередование переименований: старое имя исчезает из индекса сразу, новое
 * появляется; дублей и висячих ключей не остаётся. */
static int test_rename_churn(void) {
	FormaWindow *window = test_window("names churn");
	CHECK(window != NULL, 70, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 71, "set root");

	enum { k_count = 12 };
	FormaWidget *kids[k_count];
	char current[k_count][32];
	char previous[k_count][32];

	for (int i = 0; i < k_count; i++) {
		snprintf(current[i], sizeof current[i], "start_%d", i);
		kids[i] = named_label(window, current[i]);
		CHECK(kids[i] != NULL, 72, "create");
	}

	hook_set(false);
	for (int round = 1; round <= 40; round++) {
		for (int i = 0; i < k_count; i++) {
			snprintf(previous[i], sizeof previous[i], "%s", current[i]);
			snprintf(current[i], sizeof current[i], "round_%d_%d", round, i);
			CHECK(forma_widget_set_name(kids[i], current[i]), 73, "rename раунда");
		}
		for (int i = 0; i < k_count; i++) {
			CHECK(forma_window_find_widget(window, current[i]) == kids[i], 74, "новое имя резолвится");
			CHECK(kids[i]->name && strcmp(kids[i]->name, current[i]) == 0, 75, "имя widget совпадает");
			CHECK(forma_window_find_widget(window, previous[i]) == NULL, 76, "прежнее имя удалено из индекса");
		}
		CHECK(window->name_index.count == k_count, 77, "записей ровно по числу widget");
		CHECK(window->name_index.used <= window->name_index.capacity / 2, 78, "заполненность в пределах 0.5");
	}
	hook_reset();

	forma_window_destroy(window);
	return 0;
}

/* Массовое создание и удаление имёнованных widget с проверкой содержимого. */
static int test_mass_names(void) {
	FormaWindow *window = test_window("names mass");
	CHECK(window != NULL, 90, "create window");
	FormaWidget *root = test_root(window);
	CHECK(root != NULL, 91, "set root");

	enum { k_total = 1000 };
	FormaWidget **kids = calloc(k_total, sizeof(*kids));
	CHECK(kids != NULL, 92, "массив widget");
	char (*names)[32] = calloc(k_total, sizeof(*names));
	CHECK(names != NULL, 93, "массив имён");

	for (int i = 0; i < k_total; i++) {
		snprintf(names[i], 32, "w_%d", i);
		kids[i] = named_label(window, names[i]);
		CHECK(kids[i] != NULL, 94, "create");
		CHECK(forma_widget_add(root, kids[i]), 109, "attach");
	}
	CHECK(window->name_index.count == k_total, 95, "все имена приняты");

	for (int i = 0; i < k_total; i += 7) CHECK(forma_window_find_widget(window, names[i]) == kids[i], 96, "резолв по имени");

	/* Дубликат имени другого widget - отказ, индекс не тронут. */
	CHECK(!forma_widget_set_name(kids[5], names[9]), 97, "дубликат должен отказать");
	CHECK(window->name_index.count == k_total, 98, "дубликат не изменил индекс");
	CHECK(forma_window_find_widget(window, names[9]) == kids[9], 99, "владелец дубликата сохранён");

	/* Снятие имени: NULL освобождает запись без аллокаций. */
	hook_set(true);
	CHECK(forma_widget_set_name(kids[3], NULL), 100, "снятие имени");
	CHECK(window->name_index.count == k_total - 1, 101, "запись снята");
	CHECK(forma_window_find_widget(window, names[3]) == NULL, 102, "снятое имя не резолвится");
	CHECK(g_alloc_calls == 0, 103, "снятие имени не аллоцирует");
	for (int i = 0; i < k_total; i++) {
		if (i == 3) continue;
		CHECK(forma_window_find_widget(window, names[i]) == kids[i], 104, "прочие имена целы");
	}
	hook_reset();

	for (int i = 0; i < k_total; i += 2) CHECK(forma_widget_delete(kids[i]), 105, "delete");
	uint32_t expected = 0;
	for (int i = 1; i < k_total; i += 2) {
		if (i == 3) continue; /* без имени */
		CHECK(forma_window_find_widget(window, names[i]) == kids[i], 106, "выжившие имена");
		expected++;
	}
	CHECK(window->name_index.count == expected, 107, "индекс после массового удаления");
	CHECK(forma_window_find_widget(window, names[0]) == NULL, 108, "имя удалённого исчезло");

	free(kids);
	free(names);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_widget_names_oom(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"create named under OOM", test_create_named_oom},
		{"rename OOM keeps old name", test_rename_oom_keeps_old_name},
		{"named delete is allocation-free", test_delete_is_allocation_free},
		{"rename churn index content", test_rename_churn},
		{"1000 names mass operations", test_mass_names}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		hook_reset();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_widget_names_oom: OK\n");
	return 0;
}
