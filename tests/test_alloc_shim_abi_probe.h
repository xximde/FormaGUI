/*
 * Позиционный layout-проб для аудита force-include шима аллокатора:
 * два TU (с FORMA_TEST_ALLOC_SHIM и без) независимо вычисляют размеры и
 * смещения ключевых структур; main сравнивает массивы поэлементно.
 * sizeof/offsetof вычисляются из одинаковых объявлений, поэтому совпадение
 * массивов доказывает, что макросы malloc/calloc/realloc/free не создают
 * расхождений layout/ABI между TU. Имена членов не участвуют в layout,
 * но сравнение проверяет и переименование nk_allocator.free -> forma_test_free
 * (позиция слота должна совпасть с оригинальной позицией free).
 */
#ifndef FORMA_ABI_LAYOUT_PROBE_H
#define FORMA_ABI_LAYOUT_PROBE_H

#include <stddef.h>

#define FORMA_ABI_PROBE_SLOTS 64

typedef struct { size_t values[FORMA_ABI_PROBE_SLOTS]; } FormaAbiLayout;

const FormaAbiLayout *forma_abi_layout_shim(void);
const FormaAbiLayout *forma_abi_layout_plain(void);

#endif /* FORMA_ABI_LAYOUT_PROBE_H */
