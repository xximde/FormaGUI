#ifndef FORMA_RECYCLER_INTERNAL_H
#define FORMA_RECYCLER_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <forma/forma_recycler.h>

#include "core/widgets/forma_widget_internal.h"

#define FORMA_RECYCLER_UNBOUND_INDEX UINT64_MAX

typedef struct {
	FormaObjectId root_id;
	FormaWidget *root;       /* кэш указателя, обновляется валидацией по root_id */
	uint64_t index;          /* FORMA_RECYCLER_UNBOUND_INDEX — экземпляр в pool */
	unsigned template_id;
	bool attached;           /* видим в viewport (иначе detached pool) */
	/* P04: головка next-free цепочки своего шаблона на время sync
	 * (позиция в instance-массиве); вне sync значения не имеет. */
	uint32_t next_free;
} FormaRecyclerInstance;

typedef struct {
	FormaWidget widget;

	FormaObjectId viewport_id;
	FormaObjectId spacer_id;

	FormaRecyclerTemplate *templates;
	uint32_t template_count;
	uint32_t template_capacity;

	FormaRecyclerInstance *instances;
	uint32_t instance_count;
	uint32_t instance_capacity;

	/* P04: scratch синхронизации — bound_slots[V] (позиция экземпляра + 1,
	 * 0 — слот свободен) и free_heads[T] (головы next_free-цепочек по
	 * позиции шаблона). Пересобирается одним O(P) проходом на sync;
	 * OOM выделения откатывает sync на прежние линейные сканы. */
	uint32_t *sync_scratch;
	uint32_t sync_scratch_capacity;

	/* prefix[i] — верхняя граница записи i; prefix[item_count] — суммарная
	 * виртуальная высота. double исключает накопление ошибки на 100k записей. */
	double *prefix;
	uint64_t prefix_capacity;
	uint64_t item_count;

	/* OPT-03: heights[i] — кэш высоты записи i, сопровождающий prefix.
	 * Валиден, когда heights_fn/heights_userdata совпадают с текущими
	 * height_fn/height_userdata (смена fn инвалидирует кэш целиком и
	 * локальные пути мутаций переключаются на полный перезапрос heights
	 * прежней семантики). При валидном кэше локальные мутации перечитывают
	 * высоты только затронутого диапазона, сдвиги переносятся memmove. */
	double *heights;
	uint64_t heights_capacity;
	FormaRecyclerHeightFn heights_fn;
	void *heights_userdata;

	FormaMetric default_item_height;
	FormaRecyclerHeightFn height_fn;
	void *height_userdata;
	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;
	uint32_t max_instances;
	FormaMetric overscan;
	FormaColor background;
	FormaMetric radius;

	uint64_t pending_scroll_index;
	bool pending_scroll_valid;

	/* S03: границы реентерабельных мутаций. set_count, notify_inserted,
	 * notify_removed, notify_changed, refresh и sync вызывают пользовательские
	 * unbind/bind/create; колбэк, вызвавший любую из этих операций повторно,
	 * получает отказ — итерации внешней операции не инвалидируются посреди
	 * цикла. */
	bool in_mutation;

	/* Запрос уничтожения из пользовательского колбэка (height_fn/bind/unbind/
	 * create) во время активной мутации: forma_recycler_destroy не освобождает
	 * виджет немедленно, откладывает до end_mutation. До обработки колбэки
	 * не вызываются (см. forma_recycler_gone). */
	bool destroy_requested;
} FormaRecycler;

/*
 * Пересчёт геометрии recycler'ов окна после смены метрик шрифтов
 * (forma_font_set_size/load → fonts_metrics_dirty): prefix/positions
 * перечитываются через height_fn, rebind не выполняется. Вызывается из
 * drain-фазы forma_window_render; set_size из height_fn отклоняется
 * begin_mutation и переносится на следующий кадр.
 */
void forma_recycler_font_metrics_changed(FormaWindow *window);

#endif
