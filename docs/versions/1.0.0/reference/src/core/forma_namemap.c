#include <stdlib.h>
#include <string.h>

#include "core/forma_namemap.h"

/*
 * Реализация одна: выделение - только forma_namemap_reserve, вставка, поиск
 * и удаление работают поверх уже гарантированной ёмкости.
 *
 * Ключи приходят из пользовательского ввода (имена widget'ов), поэтому хеш
 * обязан равномерно распределять короткие строки, различающиеся последним
 * символом: FNV-1a сам по себе этого не даёт, и в пробировании используется
 * его финализированное значение.
 */

#define FORMA_NAMEMAP_MIN_CAPACITY 8u

void *(*forma_namemap_alloc_hook)(void *ptr, size_t size) = NULL;

static uint64_t forma_namemap_hash(const char *key) {
	uint64_t hash = 14695981039346656037ull;
	for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
		hash ^= (uint64_t)*p;
		hash *= 1099511628211ull;
	}

	/* Финализатор splitmix64: младшие биты FNV почти не зависят от
	 * последних символов, а индекс slot'а берёт именно их. */
	hash += 0x9e3779b97f4a7c15ull;
	hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9ull;
	hash = (hash ^ (hash >> 27)) * 0x94d049bb133111ebull;
	return hash ^ (hash >> 31);
}

/* Наименьшая степень двойки, вмещающая entries при коэффициенте 0.5.
 * 0 - запрошенное количество не размещается в доступной ёмкости. */
static uint32_t forma_namemap_capacity_for(uint64_t entries) {
	uint64_t capacity = FORMA_NAMEMAP_MIN_CAPACITY;
	while (capacity / 2 < entries) {
		if (capacity > UINT32_MAX / 2) return 0;
		capacity *= 2;
	}
	return (uint32_t)capacity;
}

void forma_namemap_init(FormaNameMap *map) { if (map) *map = (FormaNameMap){0}; }

void forma_namemap_destroy(FormaNameMap *map) {
	if (!map) return;
	free(map->slots);
	*map = (FormaNameMap){0};
}

/*
 * Перестроирование карты под новую ёмкость.
 *
 * Ёмкость только растёт: ужатия при удалении нет, иначе карта дёргалась бы
 * между размерами на чередующихся вставках и удалениях. Новый блок
 * заполняется только живыми записями, поэтому tombstone'ы исчезают -
 * компакция выполняется тем же путём, что и рост. Старый блок освобождается
 * после успешного переноса: при нехватке памяти карта остаётся ровно такой,
 * какой была.
 *
 * Ключи не копируются и не освобождаются - переносится только указатель,
 * ownership строки остаётся у widget.
 */
bool forma_namemap_reserve(FormaNameMap *map, uint32_t extra) {
	if (!map) return false;

	uint32_t capacity = forma_namemap_capacity_for((uint64_t)map->count + extra);
	if (!capacity) return false;
	if (capacity < map->capacity) capacity = map->capacity;
	if (map->slots && capacity == map->capacity && (uint64_t)map->used + extra <= capacity / 2) return true;

	/* Блок всегда новый: realloc(NULL, size) эквивалентен malloc(size), а
	 * единая сигнатура хука совпадает с хуками массивов дерева. */
	void *(*alloc_fn)(void *, size_t) = forma_namemap_alloc_hook ? forma_namemap_alloc_hook : realloc;
	FormaNameMapSlot *fresh = alloc_fn(NULL, (size_t)capacity * sizeof(*fresh));
	if (!fresh) return false;
	memset(fresh, 0, (size_t)capacity * sizeof(*fresh));

	uint32_t mask = capacity - 1;
	uint32_t moved = 0;
	for (uint32_t i = 0; i < map->capacity; i++) {
		const char *key = map->slots[i].key;
		if (!key || key == FORMA_NAMEMAP_TOMBSTONE) continue;
		uint32_t probe = (uint32_t)map->slots[i].hash & mask;
		while (fresh[probe].key) probe = (probe + 1) & mask;
		fresh[probe] = map->slots[i];
		moved++;
	}

	if (map->slots) free(map->slots);
	map->slots = fresh;
	map->capacity = capacity;
	map->used = moved;
	return true;
}

bool forma_namemap_insert(FormaNameMap *map, const char *key, uintptr_t value) {
	if (!map || !map->slots || !key) return false;

	uint64_t hash = forma_namemap_hash(key);
	uint32_t mask = map->capacity - 1;
	uint32_t probe = (uint32_t)hash & mask;
	uint32_t reusable = UINT32_MAX;

	for (uint32_t step = 0; step < map->capacity; step++) {
		const char *slot_key = map->slots[probe].key;
		if (!slot_key) {
			if (reusable == UINT32_MAX) reusable = probe;
			break;
		}
		if (slot_key == FORMA_NAMEMAP_TOMBSTONE) {
			if (reusable == UINT32_MAX) reusable = probe;
		} else if (strcmp(slot_key, key) == 0) {
			map->slots[probe].value = value;
			return true;
		}
		probe = (probe + 1) & mask;
	}

	/* Отказ возможен только если вызывающий код вставил запись между reserve
	 * и insert, то есть нарушил контракт двух фаз. */
	if (reusable == UINT32_MAX) return false;

	bool was_empty = map->slots[reusable].key == NULL;
	map->slots[reusable] = (FormaNameMapSlot){.hash = hash, .key = key, .value = value};
	map->count++;
	if (was_empty) map->used++;
	return true;
}

/* Индекс slot'а с ключом, равным по содержимому, либо UINT32_MAX. Пробирование
 * завершается на пустом slot'е: за ним записи с этим хешем нет. */
static uint32_t forma_namemap_find(const FormaNameMap *map, const char *key) {
	uint32_t probe = (uint32_t)forma_namemap_hash(key) & (map->capacity - 1);

	for (uint32_t step = 0; step < map->capacity; step++) {
		const char *slot_key = map->slots[probe].key;
		if (!slot_key) return UINT32_MAX;
		if (slot_key != FORMA_NAMEMAP_TOMBSTONE && strcmp(slot_key, key) == 0) return probe;
		probe = (probe + 1) & (map->capacity - 1);
	}
	return UINT32_MAX;
}

bool forma_namemap_get(const FormaNameMap *map, const char *key, uintptr_t *out_value) {
	if (!map || !map->count || !key) return false;

	uint32_t found = forma_namemap_find(map, key);
	if (found == UINT32_MAX) return false;
	if (out_value) *out_value = map->slots[found].value;
	return true;
}

/* Помечает slot tombstone'ом: удаление не зависит от аллокаций и выполняется
 * до освобождения буфера имени. */
bool forma_namemap_remove(FormaNameMap *map, const char *key) {
	if (!map || !map->count || !key) return false;

	uint32_t found = forma_namemap_find(map, key);
	if (found == UINT32_MAX) return false;

	map->slots[found] = (FormaNameMapSlot){.key = FORMA_NAMEMAP_TOMBSTONE};
	map->count--;
	return true;
}
