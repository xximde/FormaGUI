#ifndef FORMA_IDMAP_H
#define FORMA_IDMAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Карта ObjectId -> значение для внутренних индексов FormaGUI.
 *
 * Открытая адресация с линейным пробированием и коэффициентом
 * заполнения 0.5. Ключом служит ObjectId, нулевой ObjectId не
 * существует, поэтому в slot'ах ключ хранится со смещением
 * FORMA_IDMAP_KEY_BIAS: 0 - slot пуст, 1 - slot освобождён (tombstone),
 * значения >= 2 - занятые записи.
 *
 * Контракт отказоустойчивости:
 *
 *   forma_idmap_reserve - единственная функция, выделяющая память. При
 *       нехватке она возвращает false, полностью сохраняя старое содержимое
 *       карты, и позволяет вызывающему коду отказать операции согласованно.
 *       Здесь же выполняется перестроирование: компакция tombstone'ов и
 *       рост ёмкости - одна и та же операция.
 *
 *   forma_idmap_put - вставка или обновление записи. Резервирует место
 *       внутренним вызовом reserve до первой правки, поэтому false
 *       означает только нехватку памяти: карта остаётся ровно такой,
 *       какой была до вызова.
 *
 *   forma_idmap_get и forma_idmap_remove не аллоцируют никогда. Удаление
 *       помечает slot tombstone'ом, поэтому оно не зависит от успешности
 *       выделения памяти; физическая компакция отложена в reserve.
 */

typedef struct {
	uint64_t key;
	uintptr_t value;
} FormaIdMapSlot;

typedef struct {
	FormaIdMapSlot *slots;
	uint32_t capacity; /* степень двойки; 0 - карта не выделялась */
	uint32_t used;     /* занятых slots вместе с tombstone'ами */
	uint32_t count;    /* занятых slots */
} FormaIdMap;

/* Тестовый хук аллокатора (инъекция OOM); NULL - realloc/free. Реализация
 * вызывается только как alloc(NULL, size) и обязана возвращать блок,
 * освобождаемый стандартным free(). */
extern void *(*forma_idmap_alloc_hook)(void *ptr, size_t size);

#define FORMA_IDMAP_KEY_BIAS 2ull
#define FORMA_IDMAP_SLOT_EMPTY 0ull
#define FORMA_IDMAP_SLOT_DELETED 1ull

void forma_idmap_init(FormaIdMap *map);
void forma_idmap_destroy(FormaIdMap *map);

/* Гарантирует место ещё для extra новых записей. false - память не выдана,
 * карта не изменена. */
bool forma_idmap_reserve(FormaIdMap *map, uint32_t extra);

bool forma_idmap_put(FormaIdMap *map, uint64_t id, uintptr_t value);
bool forma_idmap_get(const FormaIdMap *map, uint64_t id, uintptr_t *out_value);
bool forma_idmap_remove(FormaIdMap *map, uint64_t id);

#endif
