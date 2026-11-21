#ifndef FORMA_NAMEMAP_H
#define FORMA_NAMEMAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Карта имени widget -> значение для индекса имён Window.
 *
 * Открытая адресация с линейным пробированием и коэффициентом заполнения
 * 0.5; ключом служит собственный буфер имени widget, сравнение - по
 * содержимому (strcmp), а не по указателю. Slot'ы хранят также хеш ключа,
 * поэтому перестроирование не переписывает строки заново.
 *
 * Карта не владеет строками: указатель key остаётся валидным ровно столько,
 * сколько живёт имя widget. Отсюда порядок правок в вызывающем коде -
 * запись удаляется до освобождения буфера имени.
 *
 * Состояние slot'а кодируется полем key: NULL - slot пуст,
 * FORMA_NAMEMAP_TOMBSTONE - slot освобождён, остальные значения - занятые
 * записи. Единица не может быть адресом строки, выделенной аллокатором.
 *
 * Контракт отказоустойкости (тот же, что у forma_idmap.h, но вставка
 * вынесена в отдельную функцию):
 *
 *   forma_namemap_reserve - единственная функция, выделяющая память. При
 *       нехватке возвращает false, полностью сохраняя прежнее содержимое
 *       карты. Здесь же выполняется перестроирование: компакция tombstone'ов
 *       и рост ёмкости - одна и та же операция.
 *
 *   forma_namemap_insert - вставка или обновление записи, памяти не просит.
 *       Она требует предварительного reserve: false означает, что места под
 *       ключ не зарезервировано, и карта при этом не изменена. Такое
 *       разделение нужно, чтобы вызывающий код мог выделить строку и
 *       зарезервировать индекс в одной отказоопасной фазе, а применить обе -
 *       во второй, где отказ уже невозможен.
 *
 *   forma_namemap_get и forma_namemap_remove не аллоцируют никогда.
 *       Удаление помечает slot tombstone'ом, поэтому не зависит от успешности
 *       выделения памяти.
 */

typedef struct {
	uint64_t hash;
	const char *key; /* NULL - пусто, FORMA_NAMEMAP_TOMBSTONE - удалено */
	uintptr_t value;
} FormaNameMapSlot;

typedef struct {
	FormaNameMapSlot *slots;
	uint32_t capacity; /* степень двойки; 0 - карта не выделялась */
	uint32_t used;     /* занятых slots вместе с tombstone'ами */
	uint32_t count;    /* занятых slots */
} FormaNameMap;

/* Тестовый хук аллокатора (инъекция OOM); NULL - realloc/free. Реализация
 * вызывается только как alloc(NULL, size) и обязана возвращать блок,
 * освобождаемый стандартным free(). */
extern void *(*forma_namemap_alloc_hook)(void *ptr, size_t size);

#define FORMA_NAMEMAP_TOMBSTONE ((const char *)1u)

void forma_namemap_init(FormaNameMap *map);
void forma_namemap_destroy(FormaNameMap *map);

/* Гарантирует место ещё для extra новых записей. false - память не выдана,
 * карта не изменена. */
bool forma_namemap_reserve(FormaNameMap *map, uint32_t extra);

/* Вставка без аллокаций; требует, чтобы reserve оставил свободный slot.
 * Совпавший по содержимому ключ обновляется. false - зарезервированного
 * места не хватает, карта не изменена. */
bool forma_namemap_insert(FormaNameMap *map, const char *key, uintptr_t value);

bool forma_namemap_get(const FormaNameMap *map, const char *key, uintptr_t *out_value);
bool forma_namemap_remove(FormaNameMap *map, const char *key);

#endif
