#ifndef FORMA_MEASURE_CACHE_INTERNAL_H
#define FORMA_MEASURE_CACHE_INTERNAL_H

#include <stddef.h>

/* Measurement cache is scoped to a single render pass. */
void forma_widget_measure_cache_begin(void);
void forma_widget_measure_cache_end(void);
/* OPT-02: mutator-driven invalidation. Mutators that change measurement
 * inputs (immediate property writes: text, padding, layout size, margins,
 * constraints, font; recycler dataset/row lifetime) must call this right
 * after the change so measures after an in-pass callback read fresh state —
 * the old blanket invalidation in forma_widget_visit_enter did that per
 * enter and forced O(depth^2) re-measure on deep AUTO trees. Tree
 * structural ops (add/delete/detach/attach/reparent) are exempt: they are
 * queued by the mutation scope and commit after measure_cache_end. */
void forma_widget_measure_cache_invalidate(void);

/* P02: диагностика насыщения кэша. Обнуляются вызывающим кодом (тесты,
 * бенчмарк); заполняются только пока кэш активен внутри render-прохода. */
typedef struct {
	size_t hits;
	size_t misses;
} FormaMeasureCacheStats;

extern FormaMeasureCacheStats forma_measure_cache_stats;

#endif
