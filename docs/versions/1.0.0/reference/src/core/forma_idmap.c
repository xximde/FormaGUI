#include <stdlib.h>
#include <string.h>

#include "core/forma_idmap.h"

/*
 * Реализация одна: выделение - только forma_idmap_reserve, всё остальное
 * работает поверх уже гарантированной ёмкости.
 *
 * Ключи выдаёт процессный счётчик ObjectId, а не внешний ввод, поэтому
 * соль в хеше не нужна: mix() достаточно перемешивает последовательные
 * значения, чтобы линейное пробирование оставалось коротким.
 */

#define FORMA_IDMAP_MIN_CAPACITY 8u

void *(*forma_idmap_alloc_hook)(void *ptr, size_t size) = NULL;

static uint64_t forma_idmap_mix(uint64_t key) {
	key += 0x9e3779b97f4a7c15ull;
	key = (key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ull;
	key = (key ^ (key >> 27)) * 0x94d049bb133111ebull;
	return key ^ (key >> 31);
}

/* Наименьшая степень двойки, вмещающая entries при коэффициенте 0.5.
 * 0 - запрошенное количество не размещается в доступной ёмкости. */
static uint32_t forma_idmap_capacity_for(uint64_t entries) {
	uint64_t capacity = FORMA_IDMAP_MIN_CAPACITY;
	while (capacity / 2 < entries) {
		if (capacity > UINT32_MAX / 2) return 0;
		capacity *= 2;
	}
	return (uint32_t)capacity;
}

void forma_idmap_init(FormaIdMap *map) { if (map) *map = (FormaIdMap){0}; }

void forma_idmap_destroy(FormaIdMap *map) {
	if (!map) return;
	free(map->slots);
	*map = (FormaIdMap){0};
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
 */
bool forma_idmap_reserve(FormaIdMap *map, uint32_t extra) {
	if (!map) return false;

	uint32_t capacity = forma_idmap_capacity_for((uint64_t)map->count + extra);
	if (!capacity) return false;
	if (capacity < map->capacity) capacity = map->capacity;
	if (map->slots && capacity == map->capacity && (uint64_t)map->used + extra <= capacity / 2) return true;

	/* Блок всегда новый: realloc(NULL, size) эквивалентен malloc(size), а
	 * единая сигнатура хука совпадает с хуками массивов дерева. */
	void *(*alloc_fn)(void *, size_t) = forma_idmap_alloc_hook ? forma_idmap_alloc_hook : realloc;
	FormaIdMapSlot *fresh = alloc_fn(NULL, (size_t)capacity * sizeof(*fresh));
	if (!fresh) return false;
	memset(fresh, 0, (size_t)capacity * sizeof(*fresh));

	uint32_t mask = capacity - 1;
	uint32_t moved = 0;
	for (uint32_t i = 0; i < map->capacity; i++) {
		uint64_t key = map->slots[i].key;
		if (key < FORMA_IDMAP_KEY_BIAS) continue;
		uint32_t probe = (uint32_t)forma_idmap_mix(key) & mask;
		while (fresh[probe].key != FORMA_IDMAP_SLOT_EMPTY) probe = (probe + 1) & mask;
		fresh[probe] = map->slots[i];
		moved++;
	}

	if (map->slots) free(map->slots);
	map->slots = fresh;
	map->capacity = capacity;
	map->used = moved;
	return true;
}

static uint32_t forma_idmap_probe(const FormaIdMap *map, uint64_t key) {
	return (uint32_t)forma_idmap_mix(key) & (map->capacity - 1);
}

/* Вставляет или обновляет запись. Резерв выполняется до первой правки,
 * поэтому false возможно только при нехватке памяти и состояние карты не
 * меняется. */
bool forma_idmap_put(FormaIdMap *map, uint64_t id, uintptr_t value) {
	if (!map || id > UINT64_MAX - FORMA_IDMAP_KEY_BIAS) return false;
	if (!forma_idmap_reserve(map, 1)) return false;

	uint64_t key = id + FORMA_IDMAP_KEY_BIAS;
	uint32_t mask = map->capacity - 1;
	uint32_t probe = forma_idmap_probe(map, key);
	uint32_t reusable = UINT32_MAX;

	for (uint32_t step = 0; step < map->capacity; step++) {
		uint64_t slot_key = map->slots[probe].key;
		if (slot_key == key) {
			map->slots[probe].value = value;
			return true;
		}
		if (slot_key == FORMA_IDMAP_SLOT_DELETED && reusable == UINT32_MAX) reusable = probe;
		if (slot_key == FORMA_IDMAP_SLOT_EMPTY) {
			if (reusable == UINT32_MAX) reusable = probe;
			break;
		}
		probe = (probe + 1) & mask;
	}

	/* reserve гарантирует свободный slot; защита на случай нарушения
	 * инвариантов ёмкости. */
	if (reusable == UINT32_MAX) return false;

	bool was_empty = map->slots[reusable].key == FORMA_IDMAP_SLOT_EMPTY;
	map->slots[reusable] = (FormaIdMapSlot){.key = key, .value = value};
	map->count++;
	if (was_empty) map->used++;
	return true;
}

bool forma_idmap_get(const FormaIdMap *map, uint64_t id, uintptr_t *out_value) {
	if (!map || !map->count || id > UINT64_MAX - FORMA_IDMAP_KEY_BIAS) return false;

	uint64_t key = id + FORMA_IDMAP_KEY_BIAS;
	uint32_t probe = forma_idmap_probe(map, key);

	for (uint32_t step = 0; step < map->capacity; step++) {
		uint64_t slot_key = map->slots[probe].key;
		if (slot_key == key) {
			if (out_value) *out_value = map->slots[probe].value;
			return true;
		}
		if (slot_key == FORMA_IDMAP_SLOT_EMPTY) return false;
		probe = (probe + 1) & (map->capacity - 1);
	}
	return false;
}

/* Помечает slot tombstone'ом: удаления не зависят от аллокаций. */
bool forma_idmap_remove(FormaIdMap *map, uint64_t id) {
	if (!map || !map->count || id > UINT64_MAX - FORMA_IDMAP_KEY_BIAS) return false;

	uint64_t key = id + FORMA_IDMAP_KEY_BIAS;
	uint32_t probe = forma_idmap_probe(map, key);

	for (uint32_t step = 0; step < map->capacity; step++) {
		uint64_t slot_key = map->slots[probe].key;
		if (slot_key == key) {
			map->slots[probe] = (FormaIdMapSlot){.key = FORMA_IDMAP_SLOT_DELETED, .value = 0};
			map->count--;
			return true;
		}
		if (slot_key == FORMA_IDMAP_SLOT_EMPTY) return false;
		probe = (probe + 1) & (map->capacity - 1);
	}
	return false;
}
