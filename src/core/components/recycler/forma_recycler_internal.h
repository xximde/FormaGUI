#ifndef FORMA_RECYCLER_INTERNAL_H
#define FORMA_RECYCLER_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <forma/forma_recycler.h>

#include "core/layouts/forma_box_internal.h"
#include "core/widgets/forma_widget_internal.h"

#define FORMA_RECYCLER_UNBOUND_INDEX UINT64_MAX

typedef struct {
	FormaObjectId root_id;
	FormaWidget *root;       /* кэш указателя, обновляется валидацией по root_id */
	uint64_t index;          /* FORMA_RECYCLER_UNBOUND_INDEX — экземпляр в pool */
	unsigned template_id;
	bool attached;           /* видим в списке (иначе detached pool) */
	/* P04: головка next-free цепочки своего шаблона на время sync
	 * (позиция в instance-массиве); вне sync значения не имеет, в
	 * fallback-пути sync используется как marker «уже переставлен». */
	uint32_t next_free;
	/* LAY-23: учёт осей, которые recycler перезаписал у корня экземпляра
	 * (главная — fixed-размер строки, поперечная — AUTO→FILL, при смене
	 * direction — бывшая главная). При unbind оси возвращаются к
	 * оригиналу, только если текущее значение всё ещё записано recycler —
	 * правки bind/unbind колбэков сохраняются. [0]=width, [1]=height. */
	FormaSize lay_orig[2];
	FormaSize lay_applied[2];
	uint8_t lay_mask;
} FormaRecyclerInstance;

/*
 * Явный размер логической записи по главной оси (forma_recycler_item_set_height).
 * Массив отсортирован по index; размер принадлежит СОДЕРЖИМОМУ записи — при
 * notify_inserted/notify_removed ключи сдвигаются вместе с содержимым,
 * как heights-кэш memmove'ом. Приоритет: override > height_fn >
 * default_item_height. Сброса API нет: override заменяется следующим
 * set, отбрасывается при удалении записи (notify_removed, усечение
 * set_count) либо при уничтожении RecyclerView.
 */
typedef struct {
	uint64_t index;
	double height;
} FormaRecyclerOverride;

/*
 * RecyclerView — специализированный Box. FormaBox встроен первым полем:
 * widget RecyclerView — &box.widget, traversal-протокол (enter/leave/
 * before_child/scroll), свойства layout и состояние прокрутки наследуются.
 * Специализированное состояние — шаблоны, пул экземпляров, префиксная
 * геометрия записей (prefix хранит РАЗМЕРЫ записей по главной оси; позиции
 * top/bottom добавляют index * spacing главной оси), отложенные операции.
 */
typedef struct {
	FormaBox box;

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

	/* prefix[i] — накопленный размер записей [0, i) по главной оси (без
	 * spacing); prefix[item_count] — суммарный размер. double исключает
	 * накопление ошибки на 100k записей. */
	double *prefix;
	uint64_t prefix_capacity;
	uint64_t item_count;

	/* OPT-03: heights[i] — кэш размера записи i, сопровождающий prefix.
	 * Валиден, когда heights_fn/heights_userdata совпадают с текущими
	 * height_fn/height_userdata (смена fn инвалидирует кэш целиком и
	 * локальные пути мутаций переключаются на полный перезапрос heights
	 * прежней семантики). При валидном кэше локальные мутации перечитывают
	 * размеры только затронутого диапазона, сдвиги переносятся memmove. */
	double *heights;
	uint64_t heights_capacity;
	FormaRecyclerHeightFn heights_fn;
	void *heights_userdata;
	/* Снимок default_item_height при заполнении кэша: смена default делает
	 * кэш невалидным (fallback-размеры устарели), даже если fn/userdata
	 * не менялись. */
	float heights_default;
	/* Поколение метрик шрифтов окна при заполнении кэша: совпадение с
	 * fonts_metrics_generation окна означает, что heights уже отражают
	 * актуальные метрики — font_metrics_changed не перечитывает их. */
	uint32_t heights_metrics_gen;

	FormaMetric default_item_height;
	FormaRecyclerHeightFn height_fn;
	void *height_userdata;
	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;
	uint32_t max_instances;
	FormaMetric overscan;

	/* Явные размеры записей (forma_recycler_item_set_height); NULL/0 — нет. */
	FormaRecyclerOverride *overrides;
	uint64_t override_count;
	uint64_t override_capacity;

	/*
	 * Отложенная геометрия setter'а, вызванного внутри активной мутации
	 * (bind/height_fn): map и heights обновляются немедленно, prefix/
	 * reposition применяются в end_mutation от минимального затронутого
	 * индекса. Погашается также sync'ом следующего кадра.
	 */
	bool pending_item_height;
	uint64_t pending_item_height_index;

	/* true на время пользовательского unbind-колбэка: setter внутри unbind
	 * отклоняется — индекс экземпляра в notify_inserted/notify_removed ещё
	 * старый, а карта override'ов уже переведена на новые индексы. */
	bool in_unbind;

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

/* Тестовый хук аллокатора резервов recycler (prefix/heights/overrides/
 * sync_scratch; инъекция OOM); NULL — realloc. Реализация обязана
 * сохранять исходный блок при отказе, как realloc: после false содержимое
 * массива и его ёмкость не изменились. */
extern void *(*forma_recycler_alloc_hook)(void *ptr, size_t size);

#endif
