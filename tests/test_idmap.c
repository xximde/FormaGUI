#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/forma_idmap.h"

/*
 * Unit-тесты внутренней карты ObjectId -> значение.
 *
 * Проверяются: корректность поиска при коллизиях и tombstone'ах,
 * перестроирование, инварианты ёмкости, независимость удаления от аллокаций
 * и согласованность карты при отказе выделения памяти (содержимое, ёмкость и
 * указатель блока не меняются, повторная операция успешна).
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
	forma_idmap_alloc_hook = test_alloc;
}

static void hook_reset(void) {
	forma_idmap_alloc_hook = NULL;
	g_fail_all = false;
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static bool is_power_of_two(uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }

static int check_shape(const FormaIdMap *map, const char *where) {
	CHECK(is_power_of_two(map->capacity) || map->capacity == 0, 2, where);
	CHECK(map->count <= map->used, 3, where);
	CHECK(map->used <= map->capacity, 4, where);
	CHECK(map->capacity == 0 || map->slots != NULL, 5, where);
	return 0;
}

/* Вставка, поиск, обновление, удаление отсутствующего ключа. */
static int test_basic_flow(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	uintptr_t value = 0;
	CHECK(!forma_idmap_get(&map, 7, &value), 10, "поиск в пустой карте");
	CHECK(!forma_idmap_remove(&map, 7), 11, "удаление из пустой карты");

	for (uint64_t id = 1; id <= 50; id++) CHECK(forma_idmap_put(&map, id, (uintptr_t)(id * 3)), 12, "put");
	CHECK(map.count == 50, 13, "count после вставок");

	for (uint64_t id = 1; id <= 50; id++) {
		CHECK(forma_idmap_get(&map, id, &value) && value == (uintptr_t)(id * 3), 14, "get после вставки");
	}

	CHECK(forma_idmap_put(&map, 20, 999), 15, "обновление");
	CHECK(map.count == 50, 16, "обновление не меняет count");
	CHECK(forma_idmap_get(&map, 20, &value) && value == 999, 17, "get после обновления");

	CHECK(!forma_idmap_get(&map, 51, &value), 18, "промах");
	CHECK(!forma_idmap_remove(&map, 51), 19, "удаление отсутствующего");

	for (uint64_t id = 1; id <= 50; id++) CHECK(forma_idmap_remove(&map, id), 20, "remove");
	CHECK(map.count == 0, 21, "count после удалений");
	for (uint64_t id = 1; id <= 50; id++) CHECK(!forma_idmap_get(&map, id, &value), 22, "get после remove");

	int code = check_shape(&map, "basic");
	forma_idmap_destroy(&map);
	CHECK(map.slots == NULL && map.capacity == 0 && map.count == 0 && map.used == 0, 23, "destroy обнулил карту");
	return code;
}

/* Коллизии хеша: ключи, различающиеся только старшими битами смещения. */
static int test_hash_collisions(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	static const uint64_t keys[] = {
		1, 2, 3, 0x100000000ull, 0x100000001ull, 0xFFFFFFFFull, 0x1000000000000000ull,
		UINT64_MAX - FORMA_IDMAP_KEY_BIAS, 4096, 8192, 12288, 0x8000000000000000ull
	};
	const size_t n = sizeof(keys) / sizeof(keys[0]);

	for (size_t i = 0; i < n; i++) CHECK(forma_idmap_put(&map, keys[i], (uintptr_t)(i + 1)), 30, "put коллизии");
	CHECK(map.count == n, 31, "все ключи приняты");

	for (size_t i = 0; i < n; i++) {
		uintptr_t value = 0;
		CHECK(forma_idmap_get(&map, keys[i], &value), 32, "get коллизии");
		CHECK(value == (uintptr_t)(i + 1), 33, "значение по ключу коллизии");
	}

	for (size_t i = 0; i < n; i += 2) CHECK(forma_idmap_remove(&map, keys[i]), 34, "remove коллизии");
	for (size_t i = 1; i < n; i += 2) {
		uintptr_t value = 0;
		CHECK(forma_idmap_get(&map, keys[i], &value) && value == (uintptr_t)(i + 1), 35, "выжившие после remove");
	}
	for (size_t i = 0; i < n; i += 2) CHECK(!forma_idmap_get(&map, keys[i], NULL), 36, "удалённые не найдены");

	int code = check_shape(&map, "collisions");
	forma_idmap_destroy(&map);
	return code;
}

/* Граница кодирования ключа: id, который нельзя сместить, отвергается. */
static int test_key_bias_boundary(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	CHECK(!forma_idmap_put(&map, UINT64_MAX, 1), 40, "put id=UINT64_MAX");
	CHECK(!forma_idmap_put(&map, UINT64_MAX - 1, 1), 41, "put id=UINT64_MAX-1");
	CHECK(forma_idmap_put(&map, UINT64_MAX - FORMA_IDMAP_KEY_BIAS, 7), 42, "put предельного id");
	uintptr_t value = 0;
	CHECK(forma_idmap_get(&map, UINT64_MAX - FORMA_IDMAP_KEY_BIAS, &value) && value == 7, 43, "get предельного id");
	CHECK(!forma_idmap_get(&map, UINT64_MAX, &value), 44, "get id за границей");
	CHECK(!forma_idmap_remove(&map, UINT64_MAX), 45, "remove id за границей");

	forma_idmap_destroy(&map);
	return 0;
}

/* Tombstone'ы: повторные вставки после удалений и компакция в reserve. */
static int test_tombstones_and_compaction(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	/* 4 записи в ёмкости 8: заполненность 4 = предел коэффициента 0.5. */
	for (uint64_t id = 1; id <= 4; id++) CHECK(forma_idmap_put(&map, id, (uintptr_t)id), 50, "первая партия");
	uint32_t capacity_first = map.capacity;
	CHECK(capacity_first == 8 && map.used == 4, 51, "начальная ёмкость");

	/* Пятая запись требует роста: compact+rehash в новый блок. */
	hook_set(false);
	CHECK(forma_idmap_put(&map, 5, 5), 52, "рост через rehash");
	CHECK(g_alloc_calls == 1, 53, "ровно одна аллокация при росте");
	CHECK(map.capacity > capacity_first, 54, "ёмкость увеличена");
	CHECK(map.used == map.count, 55, "tombstone'ов после rehash нет");
	hook_reset();

	for (uint64_t id = 1; id <= 5; id++) {
		uintptr_t value = 0;
		CHECK(forma_idmap_get(&map, id, &value) && value == (uintptr_t)id, 56, "get после rehash");
	}

	/* Заполняем tombstone'ами до предела без роста: put обязан вызвать
	 * компакцию, иначе поиск перестанет завершаться. */
	for (int round = 0; round < 8; round++) {
		for (int i = 1; i <= 4; i++) {
			uint64_t dead = round == 0 ? (uint64_t)i : (uint64_t)(100 + (round - 1) * 10 + i);
			CHECK(forma_idmap_remove(&map, dead), 57, "remove раунда");
		}
		CHECK(map.count == 1, 58, "живая запись одна");
		for (int i = 1; i <= 4; i++) CHECK(forma_idmap_put(&map, 100 + (uint64_t)round * 10 + (uint64_t)i, (uintptr_t)i), 59, "put поверх tombstone'ов");
		CHECK(map.used <= map.capacity / 2, 60, "заполненность в пределах 0.5");
		uintptr_t value = 0;
		CHECK(forma_idmap_get(&map, 5, &value) && value == 5, 61, "старая запись цела");
	}

	int code = check_shape(&map, "tombstones");
	forma_idmap_destroy(&map);
	return code;
}

/* Отказ аллокации: put возвращает false, карта не меняется, повтор успешен. */
static int test_put_oom_keeps_state(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	/* Заполняем ровно до предела коэффициента 0.5: следующая вставка
	 * обязана потребовать новый блок. */
	for (uint64_t id = 1; id <= 64; id++) CHECK(forma_idmap_put(&map, id, (uintptr_t)(id + 1000)), 70, "наполнение");
	CHECK(map.capacity == 128 && map.used == 64, 71, "карта заполнена до предела");

	uint32_t capacity_before = map.capacity;
	uint32_t count_before = map.count;
	uint32_t used_before = map.used;
	FormaIdMapSlot *slots_before = map.slots;

	hook_set(true);
	CHECK(!forma_idmap_put(&map, 65, 1), 72, "put при OOM должен отказать");
	CHECK(map.slots == slots_before, 73, "блок не заменён");
	CHECK(map.capacity == capacity_before, 74, "ёмкость не изменилась");
	CHECK(map.count == count_before, 75, "count не изменился");
	CHECK(map.used == used_before, 76, "used не изменился");
	CHECK(g_alloc_calls == 1, 77, "одна попытка аллокации");
	uintptr_t value = 0;
	for (uint64_t id = 1; id <= 64; id++) {
		CHECK(forma_idmap_get(&map, id, &value) && value == (uintptr_t)(id + 1000), 78, "старые записи целы");
	}
	CHECK(!forma_idmap_get(&map, 65, &value), 79, "отказавшая запись отсутствует");
	hook_reset();

	CHECK(forma_idmap_put(&map, 65, 4242), 80, "повторный put после восстановления");
	CHECK(forma_idmap_get(&map, 65, &value) && value == 4242, 81, "get после восстановления");

	int code = check_shape(&map, "put oom");
	forma_idmap_destroy(&map);
	return code;
}

/* reserve отдельной операцией: достаточная ёмкость не аллоцирует. */
static int test_reserve_is_idempotent(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	hook_set(false);
	CHECK(forma_idmap_reserve(&map, 1), 90, "первый reserve");
	CHECK(g_alloc_calls == 1, 91, "одна аллокация");
	CHECK(forma_idmap_reserve(&map, 3), 92, "reserve в пределах ёмкости");
	CHECK(g_alloc_calls == 1, 93, "повторный reserve без аллокации");
	hook_reset();

	/* reserve без роста не добавляет записей: put после него обязан пройти
	 * вообще без аллокаций. */
	hook_set(true);
	for (uint64_t id = 1; id <= 3; id++) CHECK(forma_idmap_put(&map, id, (uintptr_t)id), 94, "put в зарезервированное место");
	CHECK(g_alloc_calls == 0, 95, "put без аллокаций после reserve");
	hook_reset();

	CHECK(map.count == 3 && map.used == 3, 96, "счётчики после резерва");
	int code = check_shape(&map, "reserve");
	forma_idmap_destroy(&map);
	return code;
}

/* Удаление и поиск не аллоцируют вообще. */
static int test_remove_and_get_never_allocate(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	for (uint64_t id = 1; id <= 5000; id++) CHECK(forma_idmap_put(&map, id, (uintptr_t)id), 100, "наполнение");

	hook_set(true);
	size_t removals = 0;
	for (uint64_t id = 1; id <= 5000; id += 2) { CHECK(forma_idmap_remove(&map, id), 101, "remove"); removals++; }
	for (uint64_t id = 2; id <= 5000; id += 2) {
		uintptr_t value = 0;
		CHECK(forma_idmap_get(&map, id, &value) && value == (uintptr_t)id, 102, "get");
	}
	for (uint64_t id = 1; id <= 5000; id += 2) CHECK(!forma_idmap_get(&map, id, NULL), 103, "get удалённого");
	CHECK(g_alloc_calls == 0, 104, "ни одной аллокации при удалении и поиске");
	CHECK(map.count == 5000 - removals, 105, "count соответствует удалениям");
	hook_reset();

	int code = check_shape(&map, "remove noalloc");
	forma_idmap_destroy(&map);
	return code;
}

/* Стресс: содержимое карты совпадает с ожидаемым на каждом шаге. */
static int test_stress_content(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	enum { k_total = 20000 };
	static unsigned char live[k_total];

	hook_set(false);
	for (int round = 0; round < 6; round++) {
		for (int i = 0; i < k_total; i++) {
			uint64_t id = (uint64_t)i + 1;
			if (round % 2 == 0) {
				if (live[i]) continue;
				CHECK(forma_idmap_put(&map, id, (uintptr_t)(i + 1)), 110, "стресс put");
				live[i] = 1;
				continue;
			}
			if (!live[i] || i % 3 != 1) continue;
			CHECK(forma_idmap_remove(&map, id), 111, "стресс remove");
			live[i] = 0;
		}
		uint32_t expected = 0;
		for (int i = 0; i < k_total; i++) if (live[i]) expected++;
		CHECK(map.count == expected, 112, "count в стрессе");
		for (int i = 0; i < k_total; i += 97) {
			uint64_t id = (uint64_t)i + 1;
			uintptr_t value = 0;
			bool found = forma_idmap_get(&map, id, &value);
			CHECK(found == (live[i] != 0), 113, "наличие в стрессе");
			if (found) CHECK(value == (uintptr_t)(i + 1), 114, "значение в стрессе");
		}
		CHECK(map.used <= map.capacity / 2, 115, "заполненность в стрессе");
		int code = check_shape(&map, "stress");
		if (code) { forma_idmap_destroy(&map); return code; }
	}
	hook_reset();

	forma_idmap_destroy(&map);
	return 0;
}

/* NULL-аргументы и пустая карта: отказ без побочных эффектов. */
static int test_invalid_arguments(void) {
	FormaIdMap map;
	forma_idmap_init(&map);

	CHECK(!forma_idmap_reserve(NULL, 1), 120, "reserve NULL");
	CHECK(!forma_idmap_put(NULL, 1, 1), 121, "put NULL");
	CHECK(!forma_idmap_get(NULL, 1, NULL), 122, "get NULL");
	CHECK(!forma_idmap_remove(NULL, 1), 123, "remove NULL");
	forma_idmap_destroy(NULL);

	CHECK(!forma_idmap_get(&map, 1, NULL), 124, "get в пустой");
	CHECK(map.slots == NULL && map.capacity == 0, 125, "пустая карта не аллоцировала");
	forma_idmap_destroy(&map);
	return 0;
}

int forma_test_entry_test_idmap(int argc, char **argv) {
    (void)argc; (void)argv;
	struct { const char *name; int (*fn)(void); } tests[] = {
		{"basic put/get/remove", test_basic_flow},
		{"hash collisions", test_hash_collisions},
		{"key encoding boundary", test_key_bias_boundary},
		{"tombstones and compaction", test_tombstones_and_compaction},
		{"put OOM keeps state", test_put_oom_keeps_state},
		{"reserve is idempotent", test_reserve_is_idempotent},
		{"remove and get never allocate", test_remove_and_get_never_allocate},
		{"20k keys stress", test_stress_content},
		{"invalid arguments", test_invalid_arguments}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		hook_reset();
		if (code) { fprintf(stderr, "%s: FAIL [%d]\n", tests[i].name, code); return code; }
		printf("OK %s\n", tests[i].name);
	}
	printf("test_idmap: OK\n");
	return 0;
}
