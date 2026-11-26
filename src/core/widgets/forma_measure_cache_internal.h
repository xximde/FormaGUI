#ifndef FORMA_MEASURE_CACHE_INTERNAL_H
#define FORMA_MEASURE_CACHE_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

/* Forward-объявления на уровне file scope: struct-тег в списке параметров
 * без них получает prototype-scope, несовместимый с определением типа в
 * forma_tree_internal.h / forma_widget_internal.h. */
struct FormaTree;
struct FormaWidget;

/* Measurement cache is scoped to a single render pass. */
void forma_widget_measure_cache_begin(void);
void forma_widget_measure_cache_end(void);
/* Teardown окна: освобождает хранилище adaptive-варианта (static-вариант
 * только инвалидирует). После вызова следующий проход начинает с базовой
 * ёмкости; stale-записи невозможны. */
void forma_widget_measure_cache_reset(void);
/* OPT-02: mutator-driven invalidation. Mutators that change measurement
 * inputs (immediate property writes: text, padding, layout size,
 * constraints, font; recycler dataset/row lifetime) must call this right
 * after the change so measures after an in-pass callback read fresh state —
 * the old blanket invalidation in forma_widget_visit_enter did that per
 * enter and forced O(depth^2) re-measure on deep AUTO trees. Tree
 * structural ops (add/delete/detach/attach/reparent) are exempt: they are
 * queued by the mutation scope and commit after measure_cache_end. */
void forma_widget_measure_cache_invalidate(void);
/*
 * MC3: per-widget инвалидация свойства. Изменение measure-входов widget:
 * в pass-вариантах эквивалентно forma_widget_measure_cache_invalidate
 * (глобальная эпоха), в persistent-варианте повышает revision widget и всех
 * его ancestors — их кэшированные measure агрегируют размер widget. Вызывается
 * свойственными мутаторами (text, layout, constraints, font, padding) и
 * traversal-внутренними изменениями состояния (edit Input, выбор Spinner).
 */
void forma_widget_measure_cache_touch(struct FormaWidget *widget);
/*
 * MC3: изменение topology дерева (attach/detach/reparent/delete/visibility
 * commit). В pass-вариантах no-op (структурные операции ставятся в очередь
 * mutation scope и коммитятся после measure_cache_end), в persistent —
 * повышает revisions ancestors node: набор/видимость детей меняет агрегат.
 * node — изменённый узел; предки читаются по parent-цепочке дерева.
 */
void forma_measure_cache_topology_changed(struct FormaTree *tree, uint32_t node);
/*
 * MC5: переход видимости subtree (detach/attach, visibility-commit, линковка
 * staged-поддерева). Помимо узла и предков повышает revision каждого widget
 * поддерева node: пока узел скрыт, прямой measure скрытых потомков складывает
 * в кэш нулевые записи (Box пропускает невидимых детей по цепочке предков);
 * после возврата видимости такие записи недопустимы.
 */
void forma_measure_cache_visibility_changed(struct FormaTree *tree, uint32_t node);

/* P02: диагностика насыщения кэша. Обнуляются вызывающим кодом (тесты,
 * бенчмарк); заполняются только пока кэш активен внутри render-прохода. */
typedef struct {
	size_t hits;
	size_t misses;
} FormaMeasureCacheStats;

extern FormaMeasureCacheStats forma_measure_cache_stats;

/* B1: текущий объём хранилища кэша в байтах (статическая таблица или
 * растущий буфер adaptive-варианта). */
size_t forma_measure_cache_memory_bytes(void);

#endif
