#ifndef FORMA_MEASURE_CACHE_INTERNAL_H
#define FORMA_MEASURE_CACHE_INTERNAL_H

#include <stddef.h>

/* Measurement cache is scoped to a single render pass. */
void forma_widget_measure_cache_begin(void);
void forma_widget_measure_cache_end(void);
void forma_widget_measure_cache_invalidate(void);

/* P02: диагностика насыщения кэша. Обнуляются вызывающим кодом (тесты,
 * бенчмарк); заполняются только пока кэш активен внутри render-прохода. */
typedef struct {
	size_t hits;
	size_t misses;
} FormaMeasureCacheStats;

extern FormaMeasureCacheStats forma_measure_cache_stats;

#endif
