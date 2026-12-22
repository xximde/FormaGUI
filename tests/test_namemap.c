#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/forma_namemap.h"

/*
 * Unit-тесты строкового индекса имён.
 *
 * Проверяются: сравнение ключей по содержимому (а не по указателю),
 * коллизии хеша и линейное пробирование, tombstone'ы с компакцией в reserve,
 * обязательный резерв перед вставкой, независимость поиска и удаления от
 * аллокаций и согласованность карты при отказе выделения памяти.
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

static bool is_power_of_two(uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }

static int check_shape(const FormaNameMap *map, const char *where) {
	CHECK(is_power_of_two(map->capacity) || map->capacity == 0, 2, where);
	CHECK(map->count <= map->used, 3, where);
	CHECK(map->used <= map->capacity, 4, where);
	CHECK(map->capacity == 0 || map->slots != NULL, 5, where);
	return 0;
}

/* Вставка после резерва, поиск, удаление; вставка без резерва отвергается.
 * Карту интересует содержимое ключа, но указатель на него должен жить всё
 * время пребывания записи - имена хранятся в статическом массиве. */
static int test_basic_flow(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	static char names[64][32];
	for (int i = 0; i < 64; i++) snprintf(names[i], sizeof names[i], "widget_%d", i);

	uintptr_t value = 0;
	CHECK(!forma_namemap_get(&map, names[0], &value), 10, "поиск в пустой карте");
	CHECK(!forma_namemap_remove(&map, names[0]), 11, "удаление из пустой карты");
	CHECK(!forma_namemap_insert(&map, names[0], 1), 12, "вставка без резерва");
	CHECK(map.slots == NULL && map.capacity == 0, 13, "неудачная вставка ничего не создала");

	for (int i = 0; i < 50; i++) {
		CHECK(forma_namemap_reserve(&map, 1), 14, "reserve");
		CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)(i + 1)), 15, "insert");
	}
	CHECK(map.count == 50, 16, "count после вставок");

	for (int i = 0; i < 50; i++)
		CHECK(forma_namemap_get(&map, names[i], &value) && value == (uintptr_t)(i + 1), 17, "get после вставки");

	/* Совпадение по содержимому, а не по указателю: обновление, а не дубль.
	 * Отдельный буфер с той же строкой - тот же ключ. */
	static char twin[32];
	strcpy(twin, "widget_7");
	CHECK(forma_namemap_reserve(&map, 1), 18, "reserve под обновление");
	CHECK(forma_namemap_insert(&map, twin, 777), 19, "insert по равной строке");
	CHECK(map.count == 50, 20, "обновление не добавило запись");
	CHECK(forma_namemap_get(&map, names[7], &value) && value == 777, 21, "get после обновления");
	CHECK(forma_namemap_get(&map, twin, &value) && value == 777, 22, "get по буферу-двойнику");

	for (int i = 0; i < 50; i++) CHECK(forma_namemap_remove(&map, names[i]), 23, "remove");
	CHECK(map.count == 0, 24, "count после удалений");
	for (int i = 0; i < 50; i++) CHECK(!forma_namemap_get(&map, names[i], &value), 25, "get после remove");

	int code = check_shape(&map, "basic");
	forma_namemap_destroy(&map);
	CHECK(map.slots == NULL && map.capacity == 0 && map.count == 0 && map.used == 0, 26, "destroy обнулил карту");
	return code;
}

/* Ключи с одинаковым префиксом и различающиеся концом не путаются. */
static int test_hash_collisions(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	static const char *keys[] = {
		"a", "b", "ab", "ba", "aa", "_", "a_", "_a", "widget", "widgat",
		"very_long_name_that_exceeds_any_single_block_cache_line_and_keeps_going",
		"very_long_name_that_exceeds_any_single_block_cache_line_and_keeps_goinh"
	};
	const size_t n = sizeof(keys) / sizeof(keys[0]);

	for (size_t i = 0; i < n; i++) {
		CHECK(forma_namemap_reserve(&map, 1), 30, "reserve коллизии");
		CHECK(forma_namemap_insert(&map, keys[i], (uintptr_t)(i + 1)), 31, "insert коллизии");
	}
	CHECK(map.count == n, 32, "все ключи приняты");

	for (size_t i = 0; i < n; i++) {
		uintptr_t value = 0;
		CHECK(forma_namemap_get(&map, keys[i], &value) && value == (uintptr_t)(i + 1), 33, "значение по ключу");
	}

	/* Удалённые не мешают соседям по цепочке пробирования. */
	for (size_t i = 0; i < n; i += 2) CHECK(forma_namemap_remove(&map, keys[i]), 34, "remove коллизии");
	for (size_t i = 1; i < n; i += 2) {
		uintptr_t value = 0;
		CHECK(forma_namemap_get(&map, keys[i], &value) && value == (uintptr_t)(i + 1), 35, "выжившие после remove");
	}
	for (size_t i = 0; i < n; i += 2) CHECK(!forma_namemap_get(&map, keys[i], NULL), 36, "удалённые не найдены");

	int code = check_shape(&map, "collisions");
	forma_namemap_destroy(&map);
	return code;
}

/* Tombstone'ы: повторные вставки после удалений и компакция в reserve. */
static int test_tombstones_and_compaction(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	static char names[8][32];
	for (int i = 0; i < 8; i++) snprintf(names[i], sizeof names[i], "n_%d", i);

	/* 4 записи при ёмкости 8: дальше без роста не вставить. */
	for (int i = 0; i < 4; i++) { CHECK(forma_namemap_reserve(&map, 1), 50, "reserve партии"); CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)i), 51, "insert партии"); }
	CHECK(map.capacity == 8 && map.used == 4, 52, "начальная ёмкость");

	hook_set(false);
	CHECK(forma_namemap_reserve(&map, 1), 53, "reserve роста");
	CHECK(g_alloc_calls == 1, 54, "ровно одна аллокация при росте");
	CHECK(map.capacity == 16, 55, "ёмкость увеличена");
	hook_reset();
	CHECK(forma_namemap_insert(&map, names[4], 4), 56, "insert после роста");

	/* Заполняем tombstone'ами до предела: компакция обязана вызываться в
	 * reserve, иначе поиск перестанет завершаться. */
	for (int round = 0; round < 8; round++) {
		for (int i = 0; i < 4; i++) CHECK(forma_namemap_remove(&map, names[i]), 57, "remove раунда");
		CHECK(map.count == 1, 58, "живая запись одна");
		CHECK(map.used > map.count, 59, "tombstone'ы остались");
		for (int i = 0; i < 4; i++) {
			CHECK(forma_namemap_reserve(&map, 1), 60, "reserve поверх tombstone'ов");
			CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)(100 + round * 4 + i)), 61, "insert поверх tombstone'ов");
		}
		CHECK(map.used <= map.capacity / 2, 62, "заполненность в пределах 0.5");
		uintptr_t value = 0;
		CHECK(forma_namemap_get(&map, "n_4", &value) && value == 4, 63, "старая запись цела");
		for (int i = 0; i < 4; i++) {
			CHECK(forma_namemap_get(&map, names[i], &value), 64, "свежая запись найдена");
			CHECK(value == (uintptr_t)(100 + round * 4 + i), 65, "свежее значение");
		}
	}

	int code = check_shape(&map, "tombstones");
	forma_namemap_destroy(&map);
	return code;
}

/* Отказ резерва: карта, её блок и содержимое не меняются, повтор успешен. */
static int test_reserve_oom_keeps_state(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	static char names[80][32];
	for (int i = 0; i < 80; i++) snprintf(names[i], sizeof names[i], "w_%d", i);
	for (int i = 0; i < 64; i++) { CHECK(forma_namemap_reserve(&map, 1), 70, "reserve наполнения"); CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)(i + 1000)), 71, "insert наполнения"); }
	CHECK(map.capacity == 128 && map.used == 64, 72, "карта заполнена до предела");

	uint32_t capacity_before = map.capacity;
	uint32_t count_before = map.count;
	uint32_t used_before = map.used;
	FormaNameMapSlot *slots_before = map.slots;

	hook_set(true);
	CHECK(!forma_namemap_reserve(&map, 1), 73, "reserve при OOM должен отказать");
	CHECK(map.slots == slots_before, 74, "блок не заменён");
	CHECK(map.capacity == capacity_before, 75, "ёмкость не изменилась");
	CHECK(map.count == count_before, 76, "count не изменился");
	CHECK(map.used == used_before, 77, "used не изменился");
	CHECK(g_alloc_calls == 1, 78, "одна попытка аллокации");
	/* Резерва нет - вставка не делается, запись отсутствует. */
	uintptr_t value = 0;
	for (int i = 0; i < 64; i++) CHECK(forma_namemap_get(&map, names[i], &value) && value == (uintptr_t)(i + 1000), 79, "старые записи целы");
	hook_reset();

	CHECK(forma_namemap_reserve(&map, 1), 80, "reserve после восстановления");
	CHECK(map.capacity > capacity_before, 81, "ёмкость выросла");
	CHECK(forma_namemap_insert(&map, names[64], 4242), 82, "insert после восстановления");
	CHECK(forma_namemap_get(&map, names[64], &value) && value == 4242, 83, "get после восстановления");

	int code = check_shape(&map, "reserve oom");
	forma_namemap_destroy(&map);
	return code;
}

/* insert, get и remove не аллоцируют вовсе - включая путь с ростом tombstone'ов. */
static int test_insert_get_remove_never_allocate(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	static char names[4000][32];
	for (int i = 0; i < 4000; i++) snprintf(names[i], sizeof names[i], "n_%d", i);
	for (int i = 0; i < 4000; i++) { CHECK(forma_namemap_reserve(&map, 1), 90, "reserve наполнения"); CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)i), 91, "insert наполнения"); }

	hook_set(true);
	for (int i = 1; i < 4000; i += 2) CHECK(forma_namemap_remove(&map, names[i]), 92, "remove");
	for (int i = 0; i < 4000; i += 2) {
		uintptr_t value = 0;
		CHECK(forma_namemap_get(&map, names[i], &value) && value == (uintptr_t)i, 93, "get");
	}
	for (int i = 1; i < 4000; i += 2) CHECK(!forma_namemap_get(&map, names[i], NULL), 94, "get удалённого");
	CHECK(g_alloc_calls == 0, 95, "ни одной аллокации при удалении и поиске");
	CHECK(map.count == 2000, 96, "count соответствует удалениям");

	/* Вставка в уже зарезервированное место тоже без аллокаций: reserve
	 * переиспользует tombstone'ы, а не просит новый блок. */
	for (int i = 1; i < 4000; i += 2) {
		CHECK(forma_namemap_reserve(&map, 1), 97, "reserve поверх tombstone'ов без аллокаций");
		CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)i), 98, "insert в tombstone");
		CHECK(g_alloc_calls == 0, 99, "reserve и insert не аллоцируют");
	}
	CHECK(map.used <= map.capacity / 2, 100, "переиспользование не увеличило заполненность");
	hook_reset();

	int code = check_shape(&map, "noalloc");
	forma_namemap_destroy(&map);
	return code;
}

/* Стресс: содержимое карты совпадает с ожидаемым на каждом шаге. */
static int test_stress_content(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	enum { k_total = 20000 };
	static char names[k_total][24];
	static unsigned char live[k_total];

	hook_set(false);
	for (int i = 0; i < k_total; i++) snprintf(names[i], sizeof names[i], "w_%d", i);

	for (int round = 0; round < 6; round++) {
		for (int i = 0; i < k_total; i++) {
			if (round % 2 == 0) {
				if (live[i]) continue;
				CHECK(forma_namemap_reserve(&map, 1), 110, "стресс reserve");
				CHECK(forma_namemap_insert(&map, names[i], (uintptr_t)(i + 1)), 111, "стресс insert");
				live[i] = 1;
				continue;
			}
			if (!live[i] || i % 3 != 1) continue;
			CHECK(forma_namemap_remove(&map, names[i]), 112, "стресс remove");
			live[i] = 0;
		}
		uint32_t expected = 0;
		for (int i = 0; i < k_total; i++) if (live[i]) expected++;
		CHECK(map.count == expected, 113, "count в стрессе");
		for (int i = 0; i < k_total; i += 97) {
			uintptr_t value = 0;
			bool found = forma_namemap_get(&map, names[i], &value);
			CHECK(found == (live[i] != 0), 114, "наличие в стрессе");
			if (found) CHECK(value == (uintptr_t)(i + 1), 115, "значение в стрессе");
		}
		CHECK(map.used <= map.capacity / 2, 116, "заполненность в стрессе");
		int code = check_shape(&map, "stress");
		if (code) { forma_namemap_destroy(&map); return code; }
	}
	hook_reset();

	forma_namemap_destroy(&map);
	return 0;
}

/* NULL-аргументы, пустой ключ и отсутствие резерва. */
static int test_invalid_arguments(void) {
	FormaNameMap map;
	forma_namemap_init(&map);

	CHECK(!forma_namemap_reserve(NULL, 1), 120, "reserve NULL");
	CHECK(!forma_namemap_insert(NULL, "a", 1), 121, "insert NULL");
	CHECK(!forma_namemap_get(NULL, "a", NULL), 122, "get NULL");
	CHECK(!forma_namemap_remove(NULL, "a"), 123, "remove NULL");
	forma_namemap_destroy(NULL);

	CHECK(!forma_namemap_get(&map, "a", NULL), 124, "get в пустой");
	CHECK(!forma_namemap_insert(&map, "a", 1), 125, "insert в неинициализированную");
	CHECK(map.slots == NULL && map.capacity == 0, 126, "пустая карта не аллоцировала");

	CHECK(forma_namemap_reserve(&map, 1), 127, "reserve");
	CHECK(!forma_namemap_insert(&map, NULL, 1), 128, "insert NULL-ключа");
	CHECK(!forma_namemap_get(&map, NULL, NULL), 129, "get NULL-ключа");
	CHECK(!forma_namemap_remove(&map, NULL), 130, "remove NULL-ключа");
	forma_namemap_destroy(&map);
	return 0;
}

int forma_test_entry_test_namemap(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"basic reserve/insert/get/remove", test_basic_flow},
		{"hash collisions", test_hash_collisions},
		{"tombstones and compaction", test_tombstones_and_compaction},
		{"reserve OOM keeps state", test_reserve_oom_keeps_state},
		{"insert get remove never allocate", test_insert_get_remove_never_allocate},
		{"20k keys stress", test_stress_content},
		{"invalid arguments", test_invalid_arguments}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		hook_reset();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_namemap: OK\n");
	return 0;
}
