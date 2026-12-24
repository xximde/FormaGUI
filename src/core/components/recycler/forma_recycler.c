#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_recycler.h>
#include <forma/forma_widget.h>

#include "core/components/recycler/forma_recycler_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"

#include "core/forma_internal.h"

#define FORMA_RECYCLER_DEFAULT_MAX_INSTANCES 200u
#define FORMA_RECYCLER_DEFAULT_ITEM_HEIGHT 24.0f

/*
 * RecyclerView — виртуализированный список на базе встроенного FormaBox.
 *
 * FormaRecycler встраивает FormaBox первым полем: traversal-протокол Box
 * (group, layout space, before_child/leave), свойства layout и механика
 * прокрутки наследуются целиком (forma_box_enter/children_prepare/solve/
 * before_child/leave). Экземпляры записей — прямые children узла recycler:
 * Box размещает их курсором главной оси в порядке sibling-цепочки, поэтому
 * sync после привязки выстраивает привязанные экземпляры в цепочке по
 * возрастанию индексов. Extent виртуализации задаётся напрямую
 * (scroll.content главной оси = total префикса) — Range/overscan/scrollbar
 * считаются Box-механикой по главной оси. Spec-фаза (children_begin):
 * forma_box_children_prepare → вычисление видимого диапазона → sync →
 * forma_box_children_solve.
 *
 * Все изменения пула (attach/detach/создание/удаление экземпляров) выполняются
 * в children_begin recycler — до начала обхода детей, поэтому layout-фаза этого
 * же кадра видит итоговое множество. forma_tree_* операции безопасны в этой
 * точке: visit-цикл держит индексы (realloc nodes безопасен), а обход детей
 * ещё не начался.
 */

static const FormaWidgetClass forma_recycler_class;

static FormaRecycler *forma_recycler_from_widget(FormaWidget *widget) {
	return widget && widget->klass == &forma_recycler_class ? (FormaRecycler *)widget : NULL;
}

static const FormaRecycler *forma_recycler_from_widget_const(const FormaWidget *widget) {
	return widget && widget->klass == &forma_recycler_class ? (const FormaRecycler *)widget : NULL;
}

static float forma_recycler_default_height(const FormaRecycler *recycler) {
	float value = recycler->default_item_height.set ? recycler->default_item_height.value : FORMA_RECYCLER_DEFAULT_ITEM_HEIGHT;
	if (!isfinite(value) || value < 0.0f) return 0.0f;
	return value;
}

/* Тестовый хук OOM-инъекции (форма_tree_alloc_hook прецедент): NULL — realloc;
 * реализация сохраняет исходный блок при отказе. */
void *(*forma_recycler_alloc_hook)(void *ptr, size_t size) = NULL;

static void *forma_recycler_realloc(void *ptr, size_t bytes) {
	if (forma_recycler_alloc_hook) return forma_recycler_alloc_hook(ptr, bytes);
	return realloc(ptr, bytes);
}

/* Двоичный поиск override'а записи index; NULL — override'а нет. */
static const FormaRecyclerOverride *forma_recycler_override_find(const FormaRecycler *recycler, uint64_t index) {
	uint64_t low = 0;
	uint64_t high = recycler->override_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->overrides[mid].index < index) low = mid + 1;
		else high = mid;
	}
	if (low < recycler->override_count && recycler->overrides[low].index == index)
		return &recycler->overrides[low];
	return NULL;
}

/* Резерв массива override'ов под entries записей. */
static bool forma_recycler_override_reserve(FormaRecycler *recycler, uint64_t entries) {
	if (entries == 0 || entries == UINT64_MAX) return false;
	if (recycler->overrides && entries <= recycler->override_capacity) return true;

	size_t bytes = (size_t)entries * sizeof(FormaRecyclerOverride);
	if (bytes / sizeof(FormaRecyclerOverride) != entries) return false;

	FormaRecyclerOverride *grown = forma_recycler_realloc(recycler->overrides, bytes);
	if (!grown) return false;
	recycler->overrides = grown;
	recycler->override_capacity = entries;
	return true;
}

/* Вставка/обновление override'а; ёмкость зарезервирована заранее, отказов
 * выделения внутри нет. */
static void forma_recycler_override_put(FormaRecycler *recycler, uint64_t index, double height) {
	uint64_t low = 0;
	uint64_t high = recycler->override_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->overrides[mid].index < index) low = mid + 1;
		else high = mid;
	}
	if (low < recycler->override_count && recycler->overrides[low].index == index) {
		recycler->overrides[low].height = height;
		return;
	}
	memmove(recycler->overrides + low + 1, recycler->overrides + low,
		(size_t)(recycler->override_count - low) * sizeof *recycler->overrides);
	recycler->overrides[low].index = index;
	recycler->overrides[low].height = height;
	recycler->override_count++;
}

/* Высоты записей >= from сдвигаются на delta (содержимое записей переехало
 * при notify_inserted/notify_removed — override следует за записью).
 * Предусловие при delta < 0: override'ы диапазона [from+delta, from) уже
 * удалены (forma_recycler_override_drop_range) — иначе сортировка нарушилась
 * бы на границе сдвига. */
static void forma_recycler_override_shift(FormaRecycler *recycler, uint64_t from, int64_t delta) {
	for (uint64_t i = 0; i < recycler->override_count; i++) {
		if (recycler->overrides[i].index >= from)
			recycler->overrides[i].index = (uint64_t)((int64_t)recycler->overrides[i].index + delta);
	}
}

/* Удаляет override'ы записей [from, to). */
static void forma_recycler_override_drop_range(FormaRecycler *recycler, uint64_t from, uint64_t to) {
	uint64_t low = 0;
	uint64_t high = recycler->override_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->overrides[mid].index < from) low = mid + 1;
		else high = mid;
	}
	uint64_t start = low;
	uint64_t end = start;
	while (end < recycler->override_count && recycler->overrides[end].index < to) end++;
	if (end == start) return;
	memmove(recycler->overrides + start, recycler->overrides + end,
		(size_t)(recycler->override_count - end) * sizeof *recycler->overrides);
	recycler->override_count -= end - start;
}

/* Удаляет override'ы записей >= from (усечение set_count). */
static void forma_recycler_override_drop_ge(FormaRecycler *recycler, uint64_t from) {
	uint64_t low = 0;
	uint64_t high = recycler->override_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->overrides[mid].index < from) low = mid + 1;
		else high = mid;
	}
	recycler->override_count = low;
}

/* Запрос уничтожения из колбэка: определения ниже, prefix-циклы объявлены
 * раньше (определение после begin_mutation). */
static bool forma_recycler_gone(const FormaRecycler *recycler, FormaNodeIndex self);
static FormaNodeIndex forma_recycler_self_index(const FormaRecycler *recycler);
static bool forma_recycler_gone_prefix(const FormaRecycler *recycler, FormaNodeIndex self, uint32_t *deletes_snap);
static bool forma_recycler_try_complete_destroy(FormaRecycler *recycler);

/* Высота записи: явный override (forma_recycler_item_set_height), затем
 * height_fn, а для NaN/отрицательных/бесконечных значений —
 * default_item_height (недопустимый default — 0). Без height_fn и override
 * все записи имеют default_item_height. */
static float forma_recycler_height_of(const FormaRecycler *recycler, uint64_t index) {
	const FormaRecyclerOverride *override = forma_recycler_override_find(recycler, index);
	if (override) return (float)override->height;
	if (!recycler->height_fn) return forma_recycler_default_height(recycler);
	float height = recycler->height_fn(index, recycler->height_userdata);
	if (!isfinite(height) || height < 0.0f) height = forma_recycler_default_height(recycler);
	if (!isfinite(height) || height < 0.0f) height = 0.0f;
	return height;
}

/*
 * P05: без height_fn и явных override'ов все записи имеют одну высоту —
 * метаданные считаются арифметически, prefix-массив не создаётся (у 1M
 * записей это ~8 MB double и O(N) на каждую мутацию счётчика). Первый
 * override материализует prefix+heights (см. forma_recycler_item_store).
 * top/bottom — единые источники геометрии записи; double сохраняет
 * R05-точность на больших индексах.
 */
static bool forma_recycler_uniform_height(const FormaRecycler *recycler) {
	return recycler->height_fn == NULL && recycler->override_count == 0;
}

static double forma_recycler_uniform_h(const FormaRecycler *recycler) {
	return (double)forma_recycler_default_height(recycler);
}

/* Зазор между соседними записями по главной оси (семантика Box): одно
 * значение для обоих направлений, сохраняется при смене direction. */
static double forma_recycler_spacing(const FormaRecycler *recycler) {
	double value = (double)recycler->box.spacing.value;
	if (!isfinite(value) || value < 0.0) value = 0.0;
	return value;
}

/*
 * Логическая геометрия записи: prefix хранит накопленные РАЗМЕРЫ записей
 * (без spacing), позиционные функции добавляют index * spacing главной оси.
 * top(i) — координата начала записи i в content-пространстве списка;
 * bottom(i) — конец записи i. double сохраняет R05-точность на больших
 * индексах.
 */
static double forma_recycler_top(const FormaRecycler *recycler, uint64_t index) {
	double prefix_top = forma_recycler_uniform_height(recycler)
		? (double)index * forma_recycler_uniform_h(recycler)
		: recycler->prefix[index];
	return prefix_top + (double)index * forma_recycler_spacing(recycler);
}

static double forma_recycler_bottom(const FormaRecycler *recycler, uint64_t index) {
	double prefix_bottom = forma_recycler_uniform_height(recycler)
		? (double)(index + 1) * forma_recycler_uniform_h(recycler)
		: recycler->prefix[index + 1];
	return prefix_bottom + (double)index * forma_recycler_spacing(recycler);
}

static double forma_recycler_total(const FormaRecycler *recycler) {
	return recycler->item_count ? forma_recycler_bottom(recycler, recycler->item_count - 1) : 0.0;
}

static bool forma_recycler_prefix_reserve(FormaRecycler *recycler, uint64_t entries) {
	if (entries == 0 || entries == UINT64_MAX) return false;
	if (recycler->prefix && entries <= recycler->prefix_capacity) return true;

	size_t bytes = (size_t)entries * sizeof(double);
	if (bytes / sizeof(double) != entries) return false;

	double *grown = forma_recycler_realloc(recycler->prefix, bytes);
	if (!grown) return false;
	recycler->prefix = grown;
	recycler->prefix_capacity = entries;
	return true;
}

/* OPT-03: резерв heights-массива под entries записей. */
static bool forma_recycler_heights_reserve(FormaRecycler *recycler, uint64_t entries) {
	if (entries == 0 || entries == UINT64_MAX) return false;
	if (recycler->heights && entries <= recycler->heights_capacity) return true;

	size_t bytes = (size_t)entries * sizeof(double);
	if (bytes / sizeof(double) != entries) return false;

	double *grown = forma_recycler_realloc(recycler->heights, bytes);
	if (!grown) return false;
	recycler->heights = grown;
	recycler->heights_capacity = entries;
	return true;
}

/* OPT-03: heights-кэш соответствует текущим height_fn/height_userdata и
 * default_item_height на момент заполнения. Смена fn/userdata (forma_recycler_set)
 * либо default инвалидирует кэш целиком: при активной fn fallback-высоты
 * зависят от default, при fn == NULL heights_fill в forma_recycler_set
 * перечитывает кэш по новому default. */
static bool forma_recycler_heights_valid(const FormaRecycler *recycler) {
	return recycler->heights_fn == recycler->height_fn &&
		recycler->heights_userdata == recycler->height_userdata &&
		recycler->heights_default == forma_recycler_default_height(recycler);
}

/* OPT-03: арифметика префикса из heights-кэша, без вызовов height_fn.
 * Вызывается только при валидном кэше — прерываться не может. */
static void forma_recycler_prefix_from_cache(FormaRecycler *recycler, uint64_t from) {
	if (from > recycler->item_count) from = recycler->item_count;
	for (uint64_t i = from; i < recycler->item_count; i++)
		recycler->prefix[i + 1] = recycler->prefix[i] + recycler->heights[i];
}

/* OPT-03: перечитывает высоты записей [from, to) в heights-кэш и помечает
 * его валидным. Вызывается при валидном кэше (старые записи уже актуальны)
 * либо на полном покрытии [0, item_count). Контроль gone-запросов из
 * height_fn — как в prefix_rebuild. */
static bool forma_recycler_heights_fill(FormaRecycler *recycler, uint64_t from, uint64_t to) {
	FormaNodeIndex self = recycler->box.widget.window
		? forma_tree_find(&recycler->box.widget.window->tree, forma_object_id(&recycler->box.widget.object))
		: FORMA_NODE_INVALID;
	uint32_t deletes_snap = 0;
	if (self != FORMA_NODE_INVALID && recycler->box.widget.window) {
		deletes_snap = recycler->box.widget.window->tree.deletes_pending;
		if (deletes_snap && forma_tree_is_pending_delete(&recycler->box.widget.window->tree, self)) return false;
	}
	for (uint64_t i = from; i < to; i++) {
		if (forma_recycler_gone_prefix(recycler, self, &deletes_snap)) return false;
		recycler->heights[i] = (double)forma_recycler_height_of(recycler, i);
	}
	recycler->heights_fn = recycler->height_fn;
	recycler->heights_userdata = recycler->height_userdata;
	recycler->heights_default = forma_recycler_default_height(recycler);
	if (from == 0 && recycler->box.widget.window)
		recycler->heights_metrics_gen = recycler->box.widget.window->fonts_metrics_generation;
	return true;
}

/* Перестраивает prefix[0..item_count]; префикс зарезервирован заранее.
 * Запрос уничтожения из height_fn (форма_recycler_gone) останавливает
 * вызовы колбэка. Возврат: true — префикс полон; false — перестройка
 * прервана (recycler погибает), хвост prefix содержит устаревшие значения
 * и НЕ ДОЛЖЕН читаться: вызывающая сторона пропускает зависимые операции
 * (reposition) — recycler в этом состоянии умирает в конце мутации.
 * OPT-03: полный перезапрос также заполняет heights-кэш; при отказе
 * выделения heights кэш не заполняется (остаётся невалидным), префикс
 * строится как прежде. */
static bool forma_recycler_prefix_rebuild(FormaRecycler *recycler) {
	FormaNodeIndex self = recycler->box.widget.window
		? forma_tree_find(&recycler->box.widget.window->tree, forma_object_id(&recycler->box.widget.object))
		: FORMA_NODE_INVALID;
	uint32_t deletes_snap = 0;
	if (self != FORMA_NODE_INVALID && recycler->box.widget.window) {
		deletes_snap = recycler->box.widget.window->tree.deletes_pending;
		if (deletes_snap && forma_tree_is_pending_delete(&recycler->box.widget.window->tree, self)) return false;
	}
	bool cache = recycler->item_count > 0 && forma_recycler_heights_reserve(recycler, recycler->item_count);
	recycler->prefix[0] = 0.0;
	for (uint64_t i = 0; i < recycler->item_count; i++) {
		if (forma_recycler_gone_prefix(recycler, self, &deletes_snap)) return false;
		double height = (double)forma_recycler_height_of(recycler, i);
		if (cache) recycler->heights[i] = height;
		recycler->prefix[i + 1] = recycler->prefix[i] + height;
	}
	if (cache) {
		recycler->heights_fn = recycler->height_fn;
		recycler->heights_userdata = recycler->height_userdata;
		recycler->heights_default = forma_recycler_default_height(recycler);
		if (recycler->box.widget.window)
			recycler->heights_metrics_gen = recycler->box.widget.window->fonts_metrics_generation;
	}
	return true;
}

/* Перестраивает префикс от записи from (prefix[from] сохраняется): высоты
 * записей >= from перечитываются. Возврат — как у prefix_rebuild. */
static bool forma_recycler_prefix_rebuild_from(FormaRecycler *recycler, uint64_t from) {
	if (from > recycler->item_count) from = recycler->item_count;
	FormaNodeIndex self = recycler->box.widget.window
		? forma_tree_find(&recycler->box.widget.window->tree, forma_object_id(&recycler->box.widget.object))
		: FORMA_NODE_INVALID;
	uint32_t deletes_snap = 0;
	if (self != FORMA_NODE_INVALID && recycler->box.widget.window) {
		deletes_snap = recycler->box.widget.window->tree.deletes_pending;
		if (deletes_snap && forma_tree_is_pending_delete(&recycler->box.widget.window->tree, self)) return false;
	}
	for (uint64_t i = from; i < recycler->item_count; i++) {
		if (forma_recycler_gone_prefix(recycler, self, &deletes_snap)) return false;
		recycler->prefix[i + 1] = recycler->prefix[i] + (double)forma_recycler_height_of(recycler, i);
	}
	return true;
}

/* Первый индекс, чья нижняя граница строго выше pos; item_count, если все
 * записи левее. LAY-24: границы сравниваются с учётом spacing (тот же
 * bottom(i)=prefix[i+1]+i*s, что и у forma_recycler_bottom), иначе при s>0
 * диапазон недооценивается. */
static uint64_t forma_recycler_range_first(const FormaRecycler *recycler, double pos) {
	double s = forma_recycler_spacing(recycler);
	if (forma_recycler_uniform_height(recycler)) {
		double pitch = forma_recycler_uniform_h(recycler) + s;
		if (pitch <= 0.0) return recycler->item_count;
		double ratio = pos / pitch;
		uint64_t index = ratio <= 0.0 ? 0
			: ratio >= (double)recycler->item_count ? recycler->item_count
			: (uint64_t)ratio;
		/* Коррекция ±1 сравнивает те же double-границы, что и бисекция ниже,
		 * поэтому результат совпадает с точностью до границы записей. */
		while (index > 0 && !(forma_recycler_bottom(recycler, index - 1) <= pos)) index--;
		while (index < recycler->item_count && !(forma_recycler_bottom(recycler, index) > pos)) index++;
		return index;
	}

	uint64_t low = 0;
	uint64_t high = recycler->item_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->prefix[mid + 1] + (double)mid * s > pos) high = mid;
		else low = mid + 1;
	}
	return low;
}

/* Первый индекс с верхней границей >= pos: записи [first, result) пересекают
 * диапазон [pos_low, pos_high). LAY-24: сравнения включают spacing
 * (top(i)=prefix[i]+i*s). */
static uint64_t forma_recycler_range_end(const FormaRecycler *recycler, double pos) {
	double s = forma_recycler_spacing(recycler);
	if (forma_recycler_uniform_height(recycler)) {
		double pitch = forma_recycler_uniform_h(recycler) + s;
		if (pitch <= 0.0) return pos <= 0.0 ? 0 : recycler->item_count;
		double ratio = pos / pitch;
		uint64_t index = ratio <= 0.0 ? 0
			: ratio >= (double)recycler->item_count ? recycler->item_count
			: (uint64_t)ratio;
		while (index > 0 && !(forma_recycler_top(recycler, index - 1) < pos)) index--;
		while (index < recycler->item_count && !(forma_recycler_top(recycler, index) >= pos)) index++;
		return index;
	}

	uint64_t low = 0;
	uint64_t high = recycler->item_count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (recycler->prefix[mid] + (double)mid * s >= pos) high = mid;
		else low = mid + 1;
	}
	return low;
}

static const FormaRecyclerTemplate *forma_recycler_template_lookup(const FormaRecycler *recycler, unsigned template_id) {
	for (uint32_t i = 0; i < recycler->template_count; i++)
		if (recycler->templates[i].template_id == template_id) return &recycler->templates[i];
	return NULL;
}

static unsigned forma_recycler_template_for(const FormaRecycler *recycler, uint64_t index) {
	if (recycler->template_fn) return recycler->template_fn(index, recycler->template_userdata);
	return recycler->template_count ? recycler->templates[0].template_id : 0;
}

/* Позиция шаблона в массиве по id; template_count — не найден. */
static uint32_t forma_recycler_template_slot(const FormaRecycler *recycler, unsigned template_id) {
	for (uint32_t i = 0; i < recycler->template_count; i++)
		if (recycler->templates[i].template_id == template_id) return i;
	return recycler->template_count;
}

/* P04: scratch синхронизации — bound_slots[visible] + free_heads[T]. */
static bool forma_recycler_sync_scratch_reserve(FormaRecycler *recycler, size_t entries) {
	if (recycler->sync_scratch && entries <= recycler->sync_scratch_capacity) return true;

	size_t bytes = entries * sizeof(uint32_t);
	if (bytes / sizeof(uint32_t) != entries) return false;

	uint32_t *grown = forma_recycler_realloc(recycler->sync_scratch, bytes);
	if (!grown) return false;
	recycler->sync_scratch = grown;
	recycler->sync_scratch_capacity = (uint32_t)entries;
	return true;
}

/* S03: вход в область мутации пула. Повторный вход (колбэк unbind/bind/
 * create вызвал notify_inserted, notify_removed, notify_changed, refresh,
 * set_count, add_template или sync повторно) отклоняется — вызывающая
 * операция продолжает итерировать по валидному состоянию.
 *
 * Sticky destruction: принятый destroy-запрос завершается здесь, при входе
 * в следующую операцию (одна попытка на вызов — без бесконечных retries);
 * неудача (OOM постановки удаления) отклоняет операцию — recycler не
 * возвращается к обычной работе, пока уничтожение не выполнено. */
static bool forma_recycler_begin_mutation(FormaRecycler *recycler) {
	if (recycler->in_mutation) return false;
	if (recycler->destroy_requested) {
		/* Sticky destruction: одна попытка завершения на вход; операция в
		 * любом случае отклоняется — новые пользовательские колбэки после
		 * принятого destroy-запроса не запускаются, retries нет. */
		(void)forma_recycler_try_complete_destroy(recycler);
		return false;
	}
	recycler->in_mutation = true;
	return true;
}

/* Завершает принятый destroy-запрос: виджет в дереве — forma_widget_delete
 * (дерево обёрнуто mutation scope → отложенное удаление; вне scope —
 * немедленное), вне дерева — forma_widget_destroy. Флаг сбрасывается
 * только при гарантированном переходе в безопасное состояние: успех,
 * либо делегирование teardown окна. Отказ (OOM очереди мутаций, отказ
 * render-фазы) сохраняет sticky-состояние — запрос не теряется. */
static bool forma_recycler_try_complete_destroy(FormaRecycler *recycler) {
	FormaWidget *widget = &recycler->box.widget;
	FormaWindow *window = widget->window;
	if (!window || window->destroy_pending) {
		/* Уничтожение делегировано teardown окна; live-состояния нет. */
		recycler->destroy_requested = false;
		return true;
	}
	/* A1: узел существует всегда; staged-верх (не в active topology)
	 * освобождается немедленно через forma_widget_destroy — recycler после
	 * вызова не читается; линкованный recycler удаляется через дерево. */
	FormaNodeIndex node = forma_tree_find(&window->tree, forma_object_id(&widget->object));
	if (!forma_tree_node_linked(&window->tree, node)) {
		return forma_widget_destroy(widget);
	}
	recycler->destroy_requested = false;
	if (forma_widget_delete(widget)) return true;
	/* Постановка отложенного удаления не удалась (OOM очереди мутаций):
	 * sticky — запрос не потерян, операции отклоняются до завершения. */
	recycler->destroy_requested = true;
	return false;
}

/* Выход из области мутации. Отложенная геометрия setter'а высоты (вызов
 * forma_recycler_item_set_height из bind/height_fn внутри активной мутации)
 * выполняется здесь ДО снятия in_mutation: height_fn внутри
 * prefix_rebuild_from по-прежнему защищён S03-протоколом. Остаточный
 * pending (setter из height_fn внутри самого применения) погашается
 * end_mutation'ом следующей операции — sync выполняет begin/end_mutation
 * каждый кадр, поэтому геометрия не зависает. Отложенный destroy_requested
 * (запрос уничтожения из колбэка) выполняется после flush: все обращения к
 * recycler в мутаторе и в flush уже завершились. */
static void forma_recycler_reposition_from(FormaRecycler *recycler, uint64_t from);

static void forma_recycler_item_height_flush(FormaRecycler *recycler) {
	uint64_t index = recycler->pending_item_height_index;
	recycler->pending_item_height = false;
	if (index >= recycler->item_count) return;
	if (forma_recycler_gone(recycler, forma_recycler_self_index(recycler))) return;
	/* heights-кэш уже несёт override'ы (write-through в setter'е); suffix
	 * префикса пересчитывается арифметикой кэша, при невалидном кэше —
	 * перечитывается через height_of (override > height_fn > default).
	 * Условие не привязано к height_fn: после сброса fn в NULL кэш
	 * остаётся невалидным (heights_fn прежний), и расчёт из кэша дал бы
	 * высоты уже удалённой fn. */
	if (!forma_recycler_heights_valid(recycler)) {
		if (!forma_recycler_prefix_rebuild_from(recycler, index)) return;
	} else {
		forma_recycler_prefix_from_cache(recycler, index);
	}
	forma_recycler_reposition_from(recycler, index);
}

static void forma_recycler_end_mutation(FormaRecycler *recycler) {
	if (recycler->pending_item_height) forma_recycler_item_height_flush(recycler);
	recycler->in_mutation = false;
	if (recycler->destroy_requested) (void)forma_recycler_try_complete_destroy(recycler);
}

/* true — recycler уничтожен либо помечен на удаление: пользовательские
 * колбэки (height_fn/bind/unbind/create) прекращают вызываться, итерация
 * останавливается. self — кэшированный node recycler: один forma_tree_find
 * на функцию, дальше O(1) проверка pending-delete (deferred delete под
 * mutation scope помечает node, не освобождая память). recycler вне дерева
 * детектится флагом destroy_requested. */
static bool forma_recycler_gone(const FormaRecycler *recycler, FormaNodeIndex self) {
	if (recycler->destroy_requested) return true;
	if (!recycler->box.widget.window) return true;
	if (self != FORMA_NODE_INVALID)
		return forma_tree_is_pending_delete(&recycler->box.widget.window->tree, self);
	return false;
}

/* Node recycler в дереве окна; один forma_tree_find на вызов. */
static FormaNodeIndex forma_recycler_self_index(const FormaRecycler *recycler) {
	return recycler->box.widget.window
		? forma_tree_find(&recycler->box.widget.window->tree, forma_object_id(&recycler->box.widget.object))
		: FORMA_NODE_INVALID;
}

/* Классовый перехват общего forma_widget_destroy / forma_widget_discard_unattached
 * (finding 1): во время активной операции recycler принимает запрос на себя
 * тем же протоколом, что и forma_recycler_destroy — освобождение откладывается
 * до end_mutation, память не исчезает под колбэком. Вне операции — false:
 * немедленное уничтожение разрешено. */
static bool forma_recycler_request_destroy(FormaWidget *widget) {
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !recycler->in_mutation) return false;
	recycler->destroy_requested = true;
	return true;
}

/* Быстрая gone-проверка для O(N) prefix-циклов: точный обход parent-цепочки
 * с поиском по очереди мутаций выполняется только когда счётчик отложенных
 * удалений изменился со снапшота; между изменениями проверка — три
 * локальных загрузки. *deletes_snap захватывается до цикла (0 при пустой
 * очереди); ненулевой снапшот на входе означает возможный pre-existing
 * pending-delete — вызывающая сторона делает один точный check до цикла. */
static bool forma_recycler_gone_prefix(const FormaRecycler *recycler, FormaNodeIndex self, uint32_t *deletes_snap) {
	if (recycler->destroy_requested) return true;
	if (!recycler->box.widget.window) return true;
	if (recycler->box.widget.window->destroy_pending) return true;
	if (self == FORMA_NODE_INVALID) return false;
	FormaTree *tree = &recycler->box.widget.window->tree;
	if (tree->deletes_pending == *deletes_snap) return false;
	*deletes_snap = tree->deletes_pending;
	return forma_tree_is_pending_delete(tree, self);
}

/* Обход subtree экземпляра по дереву; мутаций дерева внутри walk нет. */
static void forma_recycler_for_each_widget(FormaTree *tree, FormaNodeIndex node, void (*fn)(FormaWidget *widget, FormaWindow *window, void *userdata), FormaWindow *window, void *userdata) {
	if (node == FORMA_NODE_INVALID) return;

	FormaWidget *widget = forma_tree_widget(tree, node);
	if (widget) fn(widget, window, userdata);

	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child))
		forma_recycler_for_each_widget(tree, child, fn, window, userdata);
}

static void forma_recycler_clear_subscriptions(FormaWidget *widget, FormaWindow *window, void *userdata) {
	(void)window;
	(void)userdata;
	forma_widget_events_clear(widget);
}

static void forma_recycler_clear_focus(FormaWidget *widget, FormaWindow *window, void *userdata) {
	(void)userdata;
	FormaObjectId id = forma_object_id(&widget->object);
	if (forma_focus_is_focused(window, id)) forma_focus_clear(window, id);
}

/* S02: ID записи — авторитет, указатель перечитывается из дерева. Возвращает
 * живой root и обновляет кэш instance->root; NULL — запись протухла
 * (виджет удалён или помечен pending-delete) и подлежит удалению из пула. */
static FormaWidget *forma_recycler_instance_resolve(FormaRecycler *recycler, FormaRecyclerInstance *instance) {
	FormaWindow *window = recycler->box.widget.window;
	if (!window) return NULL;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
	if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(tree, node)) return NULL;
	FormaWidget *root = forma_tree_widget(tree, node);
	if (root) instance->root = root;
	return root;
}

/* LAY-23: каноническая точка перезаписи оси, которую ведёт recycler. При
 * первой перезаписи оси запоминается оригинал шаблона; повторные записи
 * (rebind, смена direction) обновляют «последнее записанное». */
static void forma_recycler_set_axis_size(FormaWidget *root, FormaRecyclerInstance *instance,
	bool is_width, FormaSize applied, bool only_if_auto) {
	FormaSize *cur = is_width ? &root->dimensions.width : &root->dimensions.height;
	int slot = is_width ? 0 : 1;
	if (only_if_auto && cur->mode != FORMA_SIZE_AUTO) return;
	if (!(instance->lay_mask & (1u << slot))) {
		instance->lay_orig[slot] = *cur;
		instance->lay_mask |= (uint8_t)(1u << slot);
	}
	instance->lay_applied[slot] = applied;
	*cur = applied;
}

static bool forma_recycler_size_same(FormaSize a, FormaSize b) {
	return a.mode == b.mode && a.value == b.value && a.set == b.set;
}

/* LAY-23: возврат экземпляра в пул — оси, тронутые recycler, откатываются
 * к оригиналу шаблона, если с тех пор значение не менял пользователь
 * (bind/unbind колбэки выполняются до возврата и остаются в силе). */
static void forma_recycler_restore_template_layout(FormaRecycler *recycler, FormaRecyclerInstance *instance) {
	if (!instance->lay_mask) return;
	uint8_t mask = instance->lay_mask;
	instance->lay_mask = 0;
	FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
	if (!root) return; /* экземпляр удалён — откатывать нечего */
	bool changed = false;
	for (int slot = 0; slot < 2; slot++) {
		if (!(mask & (1u << slot))) continue;
		FormaSize *cur = slot == 0 ? &root->dimensions.width : &root->dimensions.height;
		if (forma_recycler_size_same(*cur, instance->lay_applied[slot])) {
			*cur = instance->lay_orig[slot];
			changed = true;
		}
	}
	if (changed) forma_widget_measure_cache_touch(root);
}

/* Отвязывает экземпляр от записи: unbind + очистка подписок subtree. После
 * вызова экземпляр не связан ни с какой записью (pool). */
static void forma_recycler_unbind_instance(FormaRecycler *recycler, FormaRecyclerInstance *instance) {
	if (instance->index == FORMA_RECYCLER_UNBOUND_INDEX) return;

	uint64_t index = instance->index;
	unsigned template_id = instance->template_id;
	const FormaRecyclerTemplate *template_ = forma_recycler_template_lookup(recycler, template_id);
	FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
	if (template_ && template_->unbind && root) {
		recycler->in_unbind = true;
		template_->unbind(root, index, template_->userdata);
		recycler->in_unbind = false;
		/* unbind — пользовательский колбэк: мог удалить корень экземпляра
		 * (публичный forma_widget_delete — отложенный, но commit мог пройти
		 * между кадрами) или перестроить пул. Живость перечитывается по id. */
		root = forma_recycler_instance_resolve(recycler, instance);
	}
	if (root && root->window) {
		FormaWindow *window = root->window;
		/* Экземпляр переиспользуется: подписки предыдущей записи не должны
		 * дожить до bind новой (контракт «безопасный rebind»). */
		forma_recycler_for_each_widget(&window->tree, forma_tree_find(&window->tree, instance->root_id), forma_recycler_clear_subscriptions, window, NULL);
	}
	/* LAY-23: шаблон возвращается к исходным размерам до ухода в пул. */
	forma_recycler_restore_template_layout(recycler, instance);
	instance->index = FORMA_RECYCLER_UNBOUND_INDEX;
}

static void forma_recycler_hide_instance(FormaRecycler *recycler, FormaRecyclerInstance *instance) {
	(void)recycler;
	FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
	if (!instance->attached || !root || !root->window) return;

	FormaWindow *window = root->window;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
	if (node != FORMA_NODE_INVALID) {
		forma_recycler_for_each_widget(tree, node, forma_recycler_clear_focus, window, NULL);
		(void)forma_tree_detach(tree, node);
	}
	instance->attached = false;
}

static void forma_recycler_rebind_instance(FormaRecycler *recycler, FormaRecyclerInstance *instance) {
	unsigned template_id = instance->template_id;
	uint64_t index = instance->index;
	const FormaRecyclerTemplate *template_ = forma_recycler_template_lookup(recycler, template_id);
	FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
	if (!template_ || !root) return;
	if (forma_recycler_gone(recycler, forma_recycler_self_index(recycler))) return;

	recycler->in_unbind = true;
	if (template_->unbind) template_->unbind(root, index, template_->userdata);
	recycler->in_unbind = false;
	/* destroy-запрос из unbind прекращает перезапуск колбэков: bind после
	 * принятого запроса не выполняется. */
	if (forma_recycler_gone(recycler, forma_recycler_self_index(recycler))) return;
	/* После unbind-колбэка корень перечитывается по id, шаблон — по id
	 * (колбэк мог добавить шаблоны: realloc сдвинул массив). */
	root = forma_recycler_instance_resolve(recycler, instance);
	template_ = forma_recycler_template_lookup(recycler, template_id);
	if (!root || !template_) return;
	if (root->window) {
		FormaWindow *window = root->window;
		forma_recycler_for_each_widget(&window->tree, forma_tree_find(&window->tree, instance->root_id), forma_recycler_clear_subscriptions, window, NULL);
	}
	template_->bind(root, index, template_->userdata);
}

/* Привязывает экземпляр (pool либо свежесозданный) к записи: размер главной
 * оси, при необходимости attach, затем bind. Поперечная ось и позиционные
 * hints не трогаются: unset-размер (AUTO) трактуется как FILL — полная
 * поперечная полоса (исторический контракт строк), заданный шаблоном размер
 * разрешается правилами Box (выравнивание, pivot). Позицию главной оси
 * вычисляет Box курсором — hints не нужны и не задаются. */
static bool forma_recycler_apply_binding(FormaRecycler *recycler, FormaRecyclerInstance *instance, uint64_t index, unsigned template_id, const FormaRecyclerTemplate *template_) {
	/* Колбэки (create/fill) до этого вызова могли принять destroy-запрос —
	 * bind после него не запускается. */
	if (forma_recycler_gone(recycler, forma_recycler_self_index(recycler))) return false;
	FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
	if (!root || !root->window) return false;

	FormaTree *tree = &root->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
	if (node == FORMA_NODE_INVALID) return false;

	/* R05: размер вычитается в double и сужается один раз - раздельные
	 * (float)-преобразования top/bottom при больших офсетах (порядка 2^28)
	 * дают нулевые/искажённые размеры строк. */
	double top_d = forma_recycler_top(recycler, index);
	double bottom_d = forma_recycler_bottom(recycler, index);
	float main = (float)(bottom_d > top_d && isfinite(bottom_d) ? bottom_d - top_d : 0.0);

	if (recycler->box.direction == FORMA_DIRECTION_VERTICAL) {
		forma_recycler_set_axis_size(root, instance, false, forma_size_fixed(main), false);
		forma_recycler_set_axis_size(root, instance, true, forma_size_fill(), true);
	} else {
		forma_recycler_set_axis_size(root, instance, true, forma_size_fixed(main), false);
		forma_recycler_set_axis_size(root, instance, false, forma_size_fill(), true);
	}
	/* Layout — measure-вход; прямой обход set_layout требует явного touch
	 * (persistent-вариант measure cache). Хук attach ниже покрывает только
	 * предков, не собственную запись root. */
	forma_widget_measure_cache_touch(root);

	if (!instance->attached) {
		(void)forma_tree_attach_node(tree, node);
		instance->attached = true;
	}

	instance->template_id = template_id;
	instance->index = index;
	template_->bind(root, index, template_->userdata);
	return true;
}

/* Синхронизирует физические экземпляры с диапазоном записей [first, last).
 * Порядок: валидация записей пула → отвязка вне диапазона → привязка/создание
 * → усечение pool до max_instances. */
static void forma_recycler_sync(FormaRecycler *recycler, uint64_t first, uint64_t last) {
	FormaWindow *window = recycler->box.widget.window;
	if (!window) return;
	/* S03: bind/unbind-колбэки внутри sync не должны мутровать состояние —
	 * идёт итерация по instance-массиву, prefix и дереву. */
	forma_tree_mutation_scope_begin(&window->tree);
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(&window->tree);
		return;
	}
	FormaTree *tree = &window->tree;
	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));

	/* Валидация: экземпляр, удалённый или перемещённый пользователем мимо
	 * RecyclerView, покидает массив; отсоединённый пользователем переводится
	 * в pool с отвязкой. */
	for (uint32_t i = 0; i < recycler->instance_count;) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
		FormaWidget *root = node != FORMA_NODE_INVALID ? forma_tree_widget(tree, node) : NULL;

		if (!root || forma_tree_parent(tree, node) != self || forma_tree_is_pending_delete(tree, node)) {
			*instance = recycler->instances[--recycler->instance_count];
			continue;
		}

		bool attached = !forma_tree_is_detached(tree, node);
		if (instance->attached && !attached) forma_recycler_unbind_instance(recycler, instance);
		instance->root = root;
		instance->attached = attached;
		i++;
	}

	/* Отвязка: attached-экземпляры вне диапазона либо с чужим шаблоном
	 * уходят в pool. */
	for (uint32_t i = 0; i < recycler->instance_count; i++) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX) continue;

		bool needed = instance->index >= first && instance->index < last && instance->index < recycler->item_count;
		if (needed) {
			unsigned wanted = forma_recycler_template_for(recycler, instance->index);
			if (wanted == instance->template_id && forma_recycler_template_lookup(recycler, wanted)) continue;
		}
		forma_recycler_unbind_instance(recycler, instance);
		forma_recycler_hide_instance(recycler, instance);
	}

	/* Привязка/создание по возрастанию индекса. P04: прежний код сканировал
	 * весь instance-массив на каждый index (проверка привязки + поиск
	 * кандидата) — O(V × P). Вместо этого один O(P) проход строит
	 * bound_slots (index → позиция) и per-template free-цепочки; consume —
	 * O(1) на index. OOM scratch откатывает к прежним линейным сканам. */
	uint64_t visible = last >= first ? last - first : 0;
	bool indexed = visible > 0 &&
		visible + recycler->template_count <= (uint64_t)UINT32_MAX - 1u &&
		forma_recycler_sync_scratch_reserve(recycler, (size_t)visible + recycler->template_count);
	uint32_t *bound_slots = NULL;
	uint32_t *free_heads = NULL;
	const uint32_t no_free = UINT32_MAX;
	if (indexed) {
		bound_slots = recycler->sync_scratch;
		free_heads = recycler->sync_scratch + visible;
		memset(bound_slots, 0, (size_t)visible * sizeof *bound_slots);
		for (uint32_t t = 0; t < recycler->template_count; t++) free_heads[t] = no_free;
		/* bound_slots: first-wins в порядке массива — тот же экземпляр, что
		 * находил первый линейный скан старого кода. */
		for (uint32_t i = 0; i < recycler->instance_count; i++) {
			FormaRecyclerInstance *instance = &recycler->instances[i];
			if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX) continue;
			if (instance->index < first || instance->index >= last || instance->index >= recycler->item_count) continue;
			unsigned wanted = forma_recycler_template_for(recycler, instance->index);
			if (wanted != instance->template_id || !forma_recycler_template_lookup(recycler, wanted)) continue;
			if (!bound_slots[instance->index - first]) bound_slots[instance->index - first] = i + 1;
		}
		/* Обратный проход: LIFO-поп выдаёт свободные экземпляры в порядке
		 * возрастания позиций — first-fit старого кода. */
		for (uint32_t i = recycler->instance_count; i-- > 0;) {
			FormaRecyclerInstance *instance = &recycler->instances[i];
			if (instance->attached) continue;
			uint32_t slot = forma_recycler_template_slot(recycler, instance->template_id);
			if (slot == recycler->template_count) continue;
			instance->next_free = free_heads[slot];
			free_heads[slot] = i;
		}
	}

	for (uint64_t index = first; index < last; index++) {
		if (forma_recycler_gone(recycler, self)) break;
		unsigned template_id = forma_recycler_template_for(recycler, index);
		const FormaRecyclerTemplate *template_ = forma_recycler_template_lookup(recycler, template_id);
		if (!template_) continue;

		bool bound = false;
		FormaRecyclerInstance *candidate = NULL;
		if (indexed) {
			uint32_t marked = bound_slots[index - first];
			if (marked) {
				FormaRecyclerInstance *instance = &recycler->instances[marked - 1];
				/* Колбэки между построением scratch и этим index могли
				 * сделать отметку устаревшей — перепроверяем по факту. */
				if (instance->attached && instance->index == index && instance->template_id == template_id)
					bound = true;
			}
			if (!bound) {
				uint32_t slot = forma_recycler_template_slot(recycler, template_id);
				while (slot < recycler->template_count && free_heads[slot] != no_free) {
					uint32_t pos = free_heads[slot];
					free_heads[slot] = recycler->instances[pos].next_free;
					FormaRecyclerInstance *instance = &recycler->instances[pos];
					if (!instance->attached && instance->template_id == template_id) {
						candidate = instance;
						break;
					}
				}
			}
		} else {
			for (uint32_t i = 0; i < recycler->instance_count; i++) {
				FormaRecyclerInstance *instance = &recycler->instances[i];
				if (instance->attached && instance->index == index && instance->template_id == template_id) {
					bound = true;
					break;
				}
			}
			if (!bound) {
				for (uint32_t i = 0; i < recycler->instance_count; i++) {
					FormaRecyclerInstance *instance = &recycler->instances[i];
					if (!instance->attached && instance->template_id == template_id) {
						candidate = instance;
						break;
					}
				}
			}
		}
		if (bound) continue;

		if (candidate && forma_recycler_apply_binding(recycler, candidate, index, template_id, template_)) {
			/* bound_slots построены до bind-цикла: без этой записи reorder-пасс
			 * пропустит свежую привязку и она останется не на своём месте
			 * sibling-цепочки. */
			if (indexed) bound_slots[index - first] = (uint32_t)(candidate - recycler->instances) + 1;
			continue;
		}

		/* Создание нового экземпляра. Предел экземпляров мягкий: видимая
		 * область всегда получает физику, записи не теряются и порядок не
		 * нарушается; усечение до предела выполняется ниже по pool. */
		if (recycler->instance_count == recycler->instance_capacity) {
			uint32_t capacity = recycler->instance_capacity ? recycler->instance_capacity * 2u : 8u;
			FormaRecyclerInstance *grown = realloc(recycler->instances, (size_t)capacity * sizeof *recycler->instances);
			if (!grown) continue;
			recycler->instances = grown;
			recycler->instance_capacity = capacity;
		}

		FormaWidget *root = template_->create(template_id, template_->userdata);
		/* create — пользовательский колбэк: мог расширить массив шаблонов
		 * (realloc). Указатель перечитывается по id. */
		template_ = forma_recycler_template_lookup(recycler, template_id);
		/* create принял destroy-запрос: bind/fill не запускаются; свежий
		 * корень, не попавший в дерево, очищается сразу (discard сам
		 * проверяет attach и destroy_pending). */
		if (forma_recycler_gone(recycler, self)) {
			if (root && root->window == window) (void)forma_widget_discard_unattached(root);
			break;
		}
		if (!template_) continue;
		if (!root) continue;
		if (!root->window || root->window != window) {
			(void)forma_widget_discard_unattached(root);
			continue;
		}
		/* A1: узел корня существует от create; пропускаются только корни,
		 * уже линкованные в topology (self-attach). Staged-корень линкуется
		 * attach'ем ниже. */
		FormaNodeIndex root_node = forma_tree_find(tree, forma_object_id(&root->object));
		if (forma_tree_node_linked(tree, root_node)) continue;
		FormaNodeIndex node = forma_tree_attach(tree, root, self);
		if (node == FORMA_NODE_INVALID) {
			/* S05: forma_widget_destroy отказал бы в render-фазе и оставил
			 * виджет window-owned до закрытия окна; discard чистит сразу. */
			(void)forma_widget_discard_unattached(root);
			continue;
		}

		FormaRecyclerInstance *instance = &recycler->instances[recycler->instance_count++];
		*instance = (FormaRecyclerInstance){
			.root_id = forma_object_id(&root->object),
			.root = root,
			.index = FORMA_RECYCLER_UNBOUND_INDEX,
			.template_id = template_id,
			.attached = true
		};

		/* D02: двухстадийный шаблон — fill достраивает композитное поддерево
		 * публичным API после attach корня. Как и create, fill — пользовательский
		 * колбэк: указатель шаблона перечитывается по id. */
		if (template_->fill) {
			window->factory_depth++;
			template_->fill(root, template_id, template_->userdata);
			window->factory_depth--;
			template_ = forma_recycler_template_lookup(recycler, template_id);
			/* fill принял destroy-запрос: bind не запускается; экземпляр
			 * уходит вместе с subtree recycler при commit удаления. */
			if (forma_recycler_gone(recycler, self)) break;
			if (!template_) {
				recycler->instance_count--;
				(void)forma_tree_remove(tree, node);
				continue;
			}
		}

		if (!forma_recycler_apply_binding(recycler, instance, index, template_id, template_)) {
			recycler->instance_count--;
			(void)forma_tree_remove(tree, node);
		} else if (indexed) {
			bound_slots[index - first] = (uint32_t)(instance - recycler->instances) + 1;
		}
	}

	/* Порядок sibling-цепочки: Box размещает детей курсором главной оси в
	 * порядке цепочки, поэтому привязанные экземпляры обязаны стоять в ней
	 * по возрастанию индексов — переиспользование pool ставит переиспянутый
	 * корень в конец цепочки, порядок нарушается. Каждый bound-экземпляр
	 * переносится хвостом в порядке возрастания индекса (O(цепочки) на
	 * перенос; детачед-экземпляры traversal пропускает, их порядок не важен).
	 * P04-слоты дают O(1) поиск; OOM-путь сортирует выбором по next_free-
	 * маркеру. */
	if (!forma_recycler_gone(recycler, self)) {
		if (indexed) {
			for (uint64_t index = first; index < last; index++) {
				uint32_t marked = bound_slots[index - first];
				if (!marked) continue;
				FormaRecyclerInstance *instance = &recycler->instances[marked - 1];
				/* bound_slots могли устареть от колбэков — сверяем привязку. */
				if (!instance->attached || instance->index != index) continue;
				FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
				if (node != FORMA_NODE_INVALID) (void)forma_tree_reorder(tree, node, FORMA_TREE_SIBLING_LAST);
			}
		} else {
			for (uint32_t i = 0; i < recycler->instance_count; i++)
				recycler->instances[i].next_free = 0;
			for (;;) {
				uint64_t best = UINT64_MAX;
				uint32_t best_pos = 0;
				for (uint32_t i = 0; i < recycler->instance_count; i++) {
					FormaRecyclerInstance *instance = &recycler->instances[i];
					if (instance->next_free || !instance->attached) continue;
					if (instance->index == FORMA_RECYCLER_UNBOUND_INDEX) continue;
					if (instance->index < first || instance->index >= last) continue;
					if (instance->index < best) {
						best = instance->index;
						best_pos = i;
					}
				}
				if (best == UINT64_MAX) break;
				FormaNodeIndex node = forma_tree_find(tree, recycler->instances[best_pos].root_id);
				if (node != FORMA_NODE_INVALID) (void)forma_tree_reorder(tree, node, FORMA_TREE_SIBLING_LAST);
				recycler->instances[best_pos].next_free = 1;
			}
		}
	}

	/* Усечение pool: лишние отвязанные экземпляры уничтожаются, пока их не
	 * останется не больше max_instances. */
	if (recycler->max_instances > 0 && !forma_recycler_gone(recycler, self)) {
		uint32_t pooled = 0;
		for (uint32_t i = 0; i < recycler->instance_count; i++)
			if (!recycler->instances[i].attached) pooled++;

		for (uint32_t i = 0; i < recycler->instance_count && pooled > recycler->max_instances;) {
			FormaRecyclerInstance *instance = &recycler->instances[i];
			if (instance->attached) {
				i++;
				continue;
			}
			FormaNodeIndex node = forma_tree_find(tree, instance->root_id);
			if (node != FORMA_NODE_INVALID) (void)forma_tree_remove(tree, node);
			*instance = recycler->instances[--recycler->instance_count];
			pooled--;
		}
	}

	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(&window->tree);
}

/*
 * enter recycler: отложенный scroll_to применяется ДО forma_box_enter —
 * offset записывается до forma_scroll_sync_native, поэтому native-ячейки
 * этого же кадра несут целевую прокрутку. Размер viewport читается из slot
 * recycler (nk_widget_bounds), кламп — по total префикса.
 */
static FormaVisitResult forma_recycler_enter(FormaWidget *widget, void *context) {
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	struct nk_context *nk = context;
	if (recycler && nk && recycler->pending_scroll_valid) {
		recycler->pending_scroll_valid = false;
		struct nk_rect bounds = nk_widget_bounds(nk);
		float viewport_main = recycler->box.direction == FORMA_DIRECTION_VERTICAL ? bounds.h : bounds.w;
		if (!isfinite(viewport_main) || viewport_main < 0.0f) viewport_main = 0.0f;

		double total = forma_recycler_total(recycler);
		double target = recycler->pending_scroll_index < recycler->item_count
			? forma_recycler_top(recycler, recycler->pending_scroll_index)
			: total;
		double max_offset = total - (double)viewport_main;
		if (max_offset < 0.0) max_offset = 0.0;
		if (target > max_offset) target = max_offset;
		if (target < 0.0) target = 0.0;
		if (recycler->box.direction == FORMA_DIRECTION_VERTICAL)
			recycler->box.scroll.offset.y = (float)target;
		else
			recycler->box.scroll.offset.x = (float)target;
	}
	return forma_box_enter(widget, context);
}

/*
 * Spec-фаза кадра: prepare Box (guards, content area, резервы полос) →
 * видимый диапазон по offset/overscan главной оси → sync пула → solve Box
 * (FILL/justify, открытие layout space). Extent виртуализации задаётся
 * после solve: scroll.content главной оси = total префикса — авторитет
 * префиксной геометрии вместо максимума нижних границ детей (Box-накопление
 * в before_child остаётся консервативной надстройкой).
 */
static void forma_recycler_children_begin(FormaWidget *widget, void *context) {
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	struct nk_context *nk = context;
	if (!recycler || !nk || !widget->window) return;

	if (!forma_box_children_prepare(widget, context)) return;

	float viewport_main = recycler->box.main_available;
	if (!isfinite(viewport_main) || viewport_main < 0.0f) viewport_main = 0.0f;

	float overscan = recycler->overscan.set ? recycler->overscan.value : 0.25f * viewport_main;
	if (!isfinite(overscan) || overscan < 0.0f) overscan = 0.25f * viewport_main;
	if (!isfinite(overscan) || overscan < 0.0f) overscan = 0.0f;

	double offset = recycler->box.direction == FORMA_DIRECTION_VERTICAL
		? (double)recycler->box.scroll.offset.y
		: (double)recycler->box.scroll.offset.x;

	double start = offset - (double)overscan;
	if (start < 0.0) start = 0.0;
	double end = offset + (double)viewport_main + (double)overscan;

	uint64_t first = forma_recycler_range_first(recycler, start);
	uint64_t last = forma_recycler_range_end(recycler, end);
	if (last > recycler->item_count) last = recycler->item_count;
	if (first > last) first = last;

	forma_recycler_sync(recycler, first, last);

	/* Курсор Box — единственный источник позиции главной оси: seed = top(first)
	 * ставит первый видимый экземпляр на его prefix-координату, шаг курсора
	 * (размер + spacing) даёт top(i) для остальных автоматически. */
	double seed = forma_recycler_top(recycler, first);
	recycler->box.main_cursor = isfinite(seed) && seed > 0.0 ? (float)seed : 0.0f;

	forma_box_children_solve(widget, context);

	double total = forma_recycler_total(recycler);
	if (recycler->box.direction == FORMA_DIRECTION_VERTICAL)
		recycler->box.scroll.content.y = (float)total;
	else
		recycler->box.scroll.content.x = (float)total;
}

/* RecyclerView не имеет intrinsic-размера: записи виртуальные. Размещайте
 * widget с FIXED/FILL размерами либо min-ограничениями. */
static FormaWidgetSize forma_recycler_measure(FormaWidget *widget, void *context) {
	(void)widget;
	(void)context;
	return (FormaWidgetSize){0};
}

static void forma_recycler_destroy_widget(FormaWidget *widget) {
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler) return;
	free(recycler->templates);
	free(recycler->instances);
	free(recycler->prefix);
	free(recycler->heights);
	free(recycler->overrides);
	free(recycler->sync_scratch);
	free(recycler);
}

static FormaScrollState *forma_recycler_scroll_state(FormaWidget *widget) {
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	return recycler && recycler->box.scrollable ? &recycler->box.scroll : NULL;
}

static const FormaWidgetClass forma_recycler_class = {
	.accepts_children = false,
	.capabilities = FORMA_WIDGET_CAP_LAYOUT_ROOT,
	.enter = forma_recycler_enter,
	.children_begin = forma_recycler_children_begin,
	.before_child = forma_box_before_child,
	.leave = forma_box_leave,
	.measure = forma_recycler_measure,
	.scroll_state = forma_recycler_scroll_state,
	.request_destroy = forma_recycler_request_destroy,
	.destroy = forma_recycler_destroy_widget
};

static bool forma_recycler_state_valid(const FormaRecyclerConfig *config) {
	if (config->default_item_height.set && (!isfinite(config->default_item_height.value) || config->default_item_height.value < 0.0f)) return false;
	if (config->overscan.set && (!isfinite(config->overscan.value) || config->overscan.value < 0.0f)) return false;
	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (config->max_instances.set && config->max_instances.value > UINT32_MAX) return false;
	return true;
}

/*
 * LAY-24: геометрия recycler строится по prefix-модели top(i)=prefix[i]+
 * i*spacing; before_child Box добавляет к курсору justify_gap, которого в
 * префиксе нет — при justify != START привязанные экземпляры уезжают от
 * своей геометрии. Такой конфиг отклоняется целиком с ERROR-записью
 * (молчаливый приём неприменимого поля запрещён, Q8).
 */
static bool forma_recycler_justify_rejected(const FormaRecycler *recycler, FormaJustify justify) {
	if (justify != FORMA_JUSTIFY_UNSET && justify != FORMA_JUSTIFY_START) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_UI,
			FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED,
			recycler ? forma_object_id(&recycler->box.widget.object) : 0,
			(unsigned long long)justify);
		return true;
	}
	return false;
}

FormaWidget *forma_recycler_create(FormaWindow *window, const FormaRecyclerConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaRecycler *recycler = calloc(1, sizeof(*recycler));
	if (!recycler) return NULL;
	if (!forma_widget_init(&recycler->box.widget, window, &forma_recycler_class)) {
		free(recycler);
		return NULL;
	}

	if (config) {
		if (forma_recycler_justify_rejected(recycler, config->justify)) goto failure;
		/* Box-поля маппятся 1:1; scrollable по умолчанию true — список
		 * прокручиваем. Валидация direction/размеров/padding/spacing/rounding/
		 * effects/justify выполняется forma_box_state_init. */
		FormaBoxConfig box_config = {0};
		box_config.direction = config->direction;
		box_config.size = config->size;
		box_config.constraints = config->constraints;
		box_config.padding = config->padding;
		box_config.spacing = config->spacing;
		box_config.background = config->background;
		box_config.rounding = config->rounding;
		box_config.scrollable = forma_bool_is_set(config->scrollable) ? config->scrollable : forma_bool(true);
		box_config.clip = config->clip;
		box_config.effects = config->effects;
		box_config.justify = config->justify;
		if (!forma_box_state_init(&recycler->box, &box_config)) goto failure;

		recycler->default_item_height = config->default_item_height;
		recycler->height_fn = config->height_fn;
		recycler->height_userdata = config->height_userdata;
		recycler->template_fn = config->template_fn;
		recycler->template_userdata = config->template_userdata;
		recycler->max_instances = config->max_instances.set ? (uint32_t)config->max_instances.value : FORMA_RECYCLER_DEFAULT_MAX_INSTANCES;
		recycler->overscan = config->overscan;
	}
	else {
		recycler->max_instances = FORMA_RECYCLER_DEFAULT_MAX_INSTANCES;
	}

	if (recycler->height_fn) {
		if (!forma_recycler_prefix_reserve(recycler, 1)) goto failure;
		recycler->prefix[0] = 0.0;
	}

	snprintf(recycler->box.name, sizeof(recycler->box.name), "FormaRecycler:%llu",
		(unsigned long long)forma_object_id(&recycler->box.widget.object));

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&recycler->box.widget, config->name.value)) goto failure;
	return &recycler->box.widget;

failure:
	forma_widget_destroy_unchecked(&recycler->box.widget);
	return NULL;
}

/* Обновляет размер главной оси attached-экземпляров с индексом >= from по
 * текущему префиксу (вызывается после перестроения префикса). S02: записи
 * валидируются по root_id, протухшие покидают пул; индексы за пределами
 * item_count (рассинхрон пула) отвязываются вместо чтения префикса. */
static void forma_recycler_reposition_from(FormaRecycler *recycler, uint64_t from) {
	FormaWindow *window = recycler->box.widget.window;
	if (!window) return;
	FormaNodeIndex self = forma_tree_find(&window->tree, forma_object_id(&recycler->box.widget.object));

	for (uint32_t i = 0; i < recycler->instance_count;) {
		if (forma_recycler_gone(recycler, self)) return;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX || instance->index < from) {
			i++;
			continue;
		}
		if (instance->index >= recycler->item_count) {
			forma_recycler_unbind_instance(recycler, instance);
			forma_recycler_hide_instance(recycler, instance);
			i++;
			continue;
		}
		FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
		if (!root) {
			*instance = recycler->instances[--recycler->instance_count];
			continue;
		}
		/* R05: вычитание в double, сужение один раз (как в apply_binding). */
		double top_d = forma_recycler_top(recycler, instance->index);
		double bottom_d = forma_recycler_bottom(recycler, instance->index);
		float main = (float)(bottom_d > top_d && isfinite(bottom_d) ? bottom_d - top_d : 0.0);
		if (recycler->box.direction == FORMA_DIRECTION_VERTICAL)
			forma_recycler_set_axis_size(root, instance, false, forma_size_fixed(main), false);
		else
			forma_recycler_set_axis_size(root, instance, true, forma_size_fixed(main), false);
		/* Layout — measure-вход; прямой обход set_layout требует явного touch. */
		forma_widget_measure_cache_touch(root);
		i++;
	}
}

static void forma_recycler_detach_out_of_count(FormaRecycler *recycler) {
	FormaWindow *window = recycler->box.widget.window;
	FormaNodeIndex self = window
		? forma_tree_find(&window->tree, forma_object_id(&recycler->box.widget.object))
		: FORMA_NODE_INVALID;
	for (uint32_t i = 0; i < recycler->instance_count; i++) {
		if (forma_recycler_gone(recycler, self)) return;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (instance->attached && instance->index != FORMA_RECYCLER_UNBOUND_INDEX && instance->index >= recycler->item_count) {
			forma_recycler_unbind_instance(recycler, instance);
			forma_recycler_hide_instance(recycler, instance);
		}
	}
}

/* Смена direction: список начинается с начала (offset обеих осей в 0 —
 * прежняя главная ось стала поперечной, её offset смысла не имеет),
 * отложенный scroll_to сбрасывается; прежняя главная ось экземпляров стала
 * поперечной — размер сбрасывается в FILL (unset-семантика строк),
 * позиционный hint снимается; размеры новой главной оси применяются
 * reposition_from по новому направлению. */
static void forma_recycler_on_direction_changed(FormaRecycler *recycler, FormaDirection old_direction) {
	FormaWindow *window = recycler->box.widget.window;
	if (!window) return;
	FormaTree *tree = &window->tree;
	forma_scroll_set_offset(&recycler->box.scroll, FORMA_SCROLL_X, 0.0f);
	forma_scroll_set_offset(&recycler->box.scroll, FORMA_SCROLL_Y, 0.0f);
	recycler->pending_scroll_valid = false;

	bool old_vertical = old_direction == FORMA_DIRECTION_VERTICAL;
	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));
	for (uint32_t i = 0; i < recycler->instance_count; i++) {
		if (forma_recycler_gone(recycler, self)) return;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		/* LAY-23: экземпляр в пуле — это чистый шаблон; перезапись бывшей
		 * главной оси и снятие hints только для привязанных. */
		if (instance->index == FORMA_RECYCLER_UNBOUND_INDEX) continue;
		FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
		if (!root) continue;
		if (old_vertical) {
			forma_recycler_set_axis_size(root, instance, false, forma_size_fill(), false);
			root->position_y = (FormaPos){0};
		} else {
			forma_recycler_set_axis_size(root, instance, true, forma_size_fill(), false);
			root->position_x = (FormaPos){0};
		}
		/* Layout — measure-вход; прямой обход set_layout требует явного touch. */
		forma_widget_measure_cache_touch(root);
	}
	forma_recycler_reposition_from(recycler, 0);
}

bool forma_recycler_set(FormaWidget *widget, const FormaRecyclerConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !config || !widget->window) return false;
	if (!forma_recycler_state_valid(config)) return false;
	if (forma_recycler_justify_rejected(recycler, config->justify)) return false;

	/* S03: set вызывает height_fn при переходе uniform -> variable; как и
	 * остальные мутаторы, отклоняет реентерабельный вызов и держит дерево
	 * под mutation scope (удаление из колбэка откладывается). */
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) {
		forma_recycler_end_mutation(recycler);
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	/* Box-состояние: partial config из set-полей; unset-поля сохраняют
	 * прежние значения (state_apply стартует от current_state). Валидация —
	 * forma_box_state_apply; отказ откатывает всё Box-состояние целиком. */
	FormaBoxConfig box_config = {0};
	bool has_box_state = false;
	if (config->direction != FORMA_DIRECTION_UNSET) { box_config.direction = config->direction; has_box_state = true; }
	if (forma_size_is_set(config->size.width)) { box_config.size.width = config->size.width; has_box_state = true; }
	if (forma_size_is_set(config->size.height)) { box_config.size.height = config->size.height; has_box_state = true; }
	if (config->constraints.min_width.set) { box_config.constraints.min_width = config->constraints.min_width; has_box_state = true; }
	if (config->constraints.max_width.set) { box_config.constraints.max_width = config->constraints.max_width; has_box_state = true; }
	if (config->constraints.min_height.set) { box_config.constraints.min_height = config->constraints.min_height; has_box_state = true; }
	if (config->constraints.max_height.set) { box_config.constraints.max_height = config->constraints.max_height; has_box_state = true; }
	if (forma_padding_is_set(config->padding)) { box_config.padding = config->padding; has_box_state = true; }
	if (forma_spacing_is_set(config->spacing)) { box_config.spacing = config->spacing; has_box_state = true; }
	if (forma_color_is_set(config->background)) { box_config.background = config->background; has_box_state = true; }
	if (forma_rounding_is_set(config->rounding)) { box_config.rounding = config->rounding; has_box_state = true; }
	if (forma_bool_is_set(config->scrollable)) { box_config.scrollable = config->scrollable; has_box_state = true; }
	if (forma_bool_is_set(config->clip)) { box_config.clip = config->clip; has_box_state = true; }
	if (config->effects.set) { box_config.effects = config->effects; has_box_state = true; }
	if (config->justify != FORMA_JUSTIFY_UNSET) { box_config.justify = config->justify; has_box_state = true; }

	if (has_box_state) {
		FormaDirection old_direction = recycler->box.direction;
		if (!forma_box_state_apply(&recycler->box, &box_config)) {
			/* Отказ после begin_mutation: баланс scope/mutation обязателен,
			 * иначе recycler навсегда теряет работоспособность (S03). */
			free(staged_name);
			forma_recycler_end_mutation(recycler);
			forma_tree_mutation_scope_end(tree);
			return false;
		}
		if (old_direction != recycler->box.direction)
			forma_recycler_on_direction_changed(recycler, old_direction);
	}
	float uniform_default_before = forma_recycler_default_height(recycler);
	if (config->default_item_height.set) recycler->default_item_height = config->default_item_height;
	if (config->height_fn || config->height_userdata) {
		/* P05: переход uniform -> variable материализует префикс; отказ
		 * выделения отклоняет set целиком (состояние не меняется). Смена
		 * одной fn на другую (A -> B) префикс не перестраивает: высоты
		 * перечитываются при следующей мутации, как и до P05. */
		bool was_uniform = recycler->height_fn == NULL;
		/* Резерв обязателен и для пустого recycler (item_count == 0): prefix[0]
		 * - член prefix-массива, prefix_rebuild пишет его безусловно. */
		if (config->height_fn && was_uniform &&
			(!recycler->prefix || recycler->prefix_capacity < recycler->item_count + 1) &&
			!forma_recycler_prefix_reserve(recycler, recycler->item_count + 1)) {
			free(staged_name);
			forma_recycler_end_mutation(recycler);
			forma_tree_mutation_scope_end(tree);
			return false;
		}
		recycler->height_fn = config->height_fn;
		recycler->height_userdata = config->height_userdata;
		if (config->height_fn && was_uniform && recycler->prefix &&
			recycler->prefix_capacity >= recycler->item_count + 1) {
			/* Прерванная перестройка (destroy-запрос из height_fn): неполный
			 * prefix не читается — reposition пропускается. */
			if (forma_recycler_prefix_rebuild(recycler)) {
				/* sync пропускает уже привязанные экземпляры, позиции применяются
				 * только при bind — после материализации префикса tops всех записей
				 * меняются, привязанные экземпляры перепозиционируются здесь. */
				forma_recycler_reposition_from(recycler, 0);
			}
		}
		/* height_fn уничтожил recycler: оставшиеся записи конфига и name
		 * не применяются — операции над уничтоженным объектом запрещены. */
		if (forma_recycler_gone(recycler, forma_tree_find(tree, forma_object_id(&recycler->box.widget.object)))) {
			free(staged_name);
			forma_recycler_end_mutation(recycler);
			forma_tree_mutation_scope_end(tree);
			return false;
		}
	}
	/* Смена default_item_height в uniform-режиме (без перехода на variable)
	 * меняет top/bottom всех записей: привязанные экземпляры
	 * перепозиционируются сразу — sync рендера привязанные экземпляры
	 * пропускает. */
	if (!recycler->height_fn && config->default_item_height.set &&
		forma_recycler_uniform_h(recycler) != (double)uniform_default_before) {
		if (recycler->override_count > 0) {
			/* Массивный режим (материализован item_set_height): heights
			 * перечитываются — override-высоты сохраняются через map,
			 * остальные получают новый default. */
			if (forma_recycler_heights_fill(recycler, 0, recycler->item_count))
				forma_recycler_prefix_from_cache(recycler, 0);
		}
		forma_recycler_reposition_from(recycler, 0);
	}
	if (config->template_fn || config->template_userdata) {
		recycler->template_fn = config->template_fn;
		recycler->template_userdata = config->template_userdata;
	}
	if (config->max_instances.set) recycler->max_instances = (uint32_t)config->max_instances.value;
	if (config->overscan.set) recycler->overscan = config->overscan;

	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	return true;
}

bool forma_recycler_add_template(FormaWidget *widget, const FormaRecyclerTemplate *template_) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !template_ || !template_->template_id || !template_->create || !template_->bind) return false;
	/* S03: realloc массива шаблонов внутри чужой области мутации инвалидирует
	 * её итерацию по instance-записям и указателям template_. */
	if (recycler->in_mutation) return false;
	if (forma_recycler_template_lookup(recycler, template_->template_id)) return false;

	if (recycler->template_count == recycler->template_capacity) {
		uint32_t capacity = recycler->template_capacity ? recycler->template_capacity * 2u : 4u;
		FormaRecyclerTemplate *grown = realloc(recycler->templates, (size_t)capacity * sizeof *recycler->templates);
		if (!grown) return false;
		recycler->templates = grown;
		recycler->template_capacity = capacity;
	}

	recycler->templates[recycler->template_count++] = *template_;
	return true;
}

bool forma_recycler_set_count(FormaWidget *widget, uint64_t count) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window) return false;
	/* Окно переживает мутацию (deferred destroy), сам recycler может быть
	 * уничтожен колбэком и освобождён end_mutation'ом — метка по captured
	 * указателю, не по widget->window после flush. */
	FormaWindow *mark_window = widget->window;
	/* Дерево под mutation scope: forma_widget_delete/recycler_destroy из
	 * height_fn откладывается до конца операции, память не освобождается
	 * посреди итерации. */
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	/* S03: реентерабельный вызов из unbind/bind-колбэка отклоняется. */
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}
	/* P05: uniform-список (height_fn == NULL, override'ов нет) обходится без
	 * prefix-массива. */
	if (recycler->height_fn || recycler->override_count > 0) {
		if (!forma_recycler_prefix_reserve(recycler, count + 1) ||
			(forma_recycler_heights_valid(recycler) && count > recycler->item_count &&
				!forma_recycler_heights_reserve(recycler, count))) {
			forma_recycler_end_mutation(recycler);
			forma_tree_mutation_scope_end(tree);
			return false;
		}
	}

	uint64_t old_count = recycler->item_count;
	recycler->item_count = count;
	/* Override'ы усечённых записей умирают вместе с записями. */
	forma_recycler_override_drop_ge(recycler, count);
	/* Прерванная перестройка (destroy-запрос из height_fn): неполный prefix
	 * не читается, новые unbind-колбэки не запускаются.
	 * OPT-03: при валидном heights-кэше рост перечитывает только новые
	 * записи, усечение/равенство не вызывает height_fn вовсе — высоты
	 * существующих индексов не меняются (set_count GEOMETRY-ONLY). */
	bool geometry_ok = false;
	if (recycler->height_fn || recycler->override_count > 0) {
		if (forma_recycler_heights_valid(recycler) && count > old_count) {
			geometry_ok = forma_recycler_heights_fill(recycler, old_count, count);
			if (geometry_ok) forma_recycler_prefix_from_cache(recycler, old_count);
		}
		else if (forma_recycler_heights_valid(recycler)) {
			forma_recycler_prefix_from_cache(recycler, count);
			geometry_ok = true;
		}
		else {
			geometry_ok = forma_recycler_prefix_rebuild(recycler);
		}
	} else {
		/* LAY-26: uniform-списку prefix не нужен — геометрия определена;
		 * усечение обязано отцепить вышедшие за count экземпляры наравне с
		 * variable-режимом (иначе detached-строки остаются привязанными). */
		geometry_ok = true;
	}
	if (geometry_ok) {
		forma_recycler_detach_out_of_count(recycler);
	}
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Мутация датасета не затрагивает measure-кэш реквайринга: обязательная
	 * метка окна открывает traversal спутника (dirty-гейт, этап 3). */
	if (count != old_count) mark_window->needs_render = true;
	return true;
}

uint64_t forma_recycler_get_count(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(0);
	const FormaRecycler *recycler = forma_recycler_from_widget_const(widget);
	return recycler ? recycler->item_count : 0;
}

bool forma_recycler_notify_inserted(FormaWidget *widget, uint64_t index, uint64_t count) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window || count == 0 || index > recycler->item_count) return false;
	if (count > UINT64_MAX - recycler->item_count) return false;
	/* Окно переживает мутацию; recycler может быть освобождён end_mutation'ом. */
	FormaWindow *mark_window = widget->window;
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	/* S03: реентерабельный вызов из unbind/bind-колбэка отклоняется. */
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	uint64_t new_count = recycler->item_count + count;
	uint64_t old_count = recycler->item_count;
	if ((recycler->height_fn || recycler->override_count > 0) &&
		(!forma_recycler_prefix_reserve(recycler, new_count + 1) ||
		(forma_recycler_heights_valid(recycler) && !forma_recycler_heights_reserve(recycler, new_count)))) {
		forma_recycler_end_mutation(recycler);
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));
	recycler->item_count = new_count;
	/* Override-ключи следуют за содержимым записей (как heights memmove):
	 * сдвиг выполняется до перепривязки — setter'ы из bind-колбэков пишут
	 * уже под новыми индексами. */
	forma_recycler_override_shift(recycler, index, (int64_t)count);
	/* Арифметика heights/prefix выполняется до перепривязки: write-through
	 * setter'а из bind-колбэка должен остаться в heights (memmove после
	 * цикла затёр бы запись). reposition остаётся после цикла — позициям
	 * экземпляров нужны финальные индексы. */
	bool geometry_ok = true;
	if (recycler->height_fn || recycler->override_count > 0) {
		if (forma_recycler_heights_valid(recycler)) {
			memmove(recycler->heights + index + count, recycler->heights + index,
				(size_t)(old_count - index) * sizeof(double));
			geometry_ok = forma_recycler_heights_fill(recycler, index, index + count);
			if (geometry_ok) forma_recycler_prefix_from_cache(recycler, index);
		}
		else {
			geometry_ok = forma_recycler_prefix_rebuild(recycler);
		}
	}

	/* Экземпляры записей >= index перепривязываются к сдвинутым записям:
	 * содержимое прежней записи не должно остаться под новым индексом. */
	for (uint32_t i = 0; i < recycler->instance_count; i++) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX || instance->index < index) continue;

		unsigned template_id = instance->template_id;
		uint64_t old_index = instance->index;
		const FormaRecyclerTemplate *template_ = forma_recycler_template_lookup(recycler, template_id);
		FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
		if (template_ && template_->unbind && root) {
			recycler->in_unbind = true;
			template_->unbind(root, old_index, template_->userdata);
			recycler->in_unbind = false;
		}
		/* destroy-запрос из unbind прекращает перезапуск колбэков. */
		if (forma_recycler_gone(recycler, self)) break;
		/* unbind — пользовательский колбэк: корень мог быть удалён, шаблон —
		 * перевыделен (добавление шаблонов сдвигает массив). */
		root = forma_recycler_instance_resolve(recycler, instance);
		if (root && root->window) {
			FormaWindow *window = root->window;
			forma_recycler_for_each_widget(&window->tree, forma_tree_find(&window->tree, instance->root_id), forma_recycler_clear_subscriptions, window, NULL);
		}
		if (!forma_recycler_instance_resolve(recycler, instance)) {
			/* S02: удалённый из колбэка экземпляр покидает пул; swap-перемещённая
			 * с хвоста запись обрабатывается на этой же позиции. */
			*instance = recycler->instances[--recycler->instance_count];
			i--;
			continue;
		}
		template_ = forma_recycler_template_lookup(recycler, template_id);
		if (!template_) {
			instance->index = FORMA_RECYCLER_UNBOUND_INDEX;
			continue;
		}
		instance->index = old_index + count;
		template_->bind(root, instance->index, template_->userdata);
	}

	/* Геометрия привязанных экземпляров обновляется независимо от режима
	 * высот: в uniform-режиме префикса нет, но индексы сдвинутых записей
	 * меняют top/bottom. */
	if (geometry_ok) {
		forma_recycler_reposition_from(recycler, index);
	}
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Мутация датасета не затрагивает measure-кэш: метка окна (dirty-гейт). */
	mark_window->needs_render = true;
	return true;
}

bool forma_recycler_notify_removed(FormaWidget *widget, uint64_t index, uint64_t count) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window || count == 0 || index >= recycler->item_count) return false;
	if (count > recycler->item_count - index) count = recycler->item_count - index;
	uint64_t removed_end = index + count;
	/* Окно переживает мутацию; recycler может быть освобождён end_mutation'ом. */
	FormaWindow *mark_window = widget->window;
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	/* S03: реентерабельный вызов из unbind/bind-колбэка отклоняется. */
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));
	recycler->item_count -= count;
	/* Override-ключи следуют за содержимым: высоты удалённого диапазона
	 * отбрасываются, последующие сдвигаются вниз — до перепривязки, чтобы
	 * setter'ы из bind-колбэков писали уже под новыми индексами. */
	forma_recycler_override_drop_range(recycler, index, removed_end);
	forma_recycler_override_shift(recycler, removed_end, -(int64_t)count);
	/* Арифметика heights/prefix до перепривязки (см. notify_inserted):
	 * memmove высот не должен затереть write-through setter'а из bind. */
	bool geometry_ok = true;
	if (recycler->height_fn || recycler->override_count > 0) {
		if (forma_recycler_heights_valid(recycler)) {
			memmove(recycler->heights + index, recycler->heights + removed_end,
				(size_t)(recycler->item_count - index) * sizeof(double));
			forma_recycler_prefix_from_cache(recycler, index);
			geometry_ok = true;
		}
		else {
			geometry_ok = forma_recycler_prefix_rebuild(recycler);
		}
	}

	/* Экземпляры удалённого диапазона отвязываются; последующие
	 * перепривязываются к сдвинутым записям. */
	for (uint32_t i = 0; i < recycler->instance_count;) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (instance->index == FORMA_RECYCLER_UNBOUND_INDEX) {
			i++;
			continue;
		}

		if (instance->index >= index && instance->index < removed_end) {
			forma_recycler_unbind_instance(recycler, instance);
			forma_recycler_hide_instance(recycler, instance);
			if (!forma_recycler_instance_resolve(recycler, instance)) {
				/* S02: корень удалён в unbind-колбэке — мёртвая запись уходит. */
				*instance = recycler->instances[--recycler->instance_count];
				continue;
			}
			i++;
			continue;
		}
		if (instance->index < removed_end) {
			i++;
			continue;
		}

		unsigned template_id = instance->template_id;
		uint64_t old_index = instance->index;
		const FormaRecyclerTemplate *template_ = forma_recycler_template_lookup(recycler, template_id);
		FormaWidget *root = forma_recycler_instance_resolve(recycler, instance);
		if (template_ && template_->unbind && root) {
			recycler->in_unbind = true;
			template_->unbind(root, old_index, template_->userdata);
			recycler->in_unbind = false;
		}
		/* destroy-запрос из unbind прекращает перезапуск колбэков. */
		if (forma_recycler_gone(recycler, self)) break;
		root = forma_recycler_instance_resolve(recycler, instance);
		if (root && root->window) {
			FormaWindow *window = root->window;
			forma_recycler_for_each_widget(&window->tree, forma_tree_find(&window->tree, instance->root_id), forma_recycler_clear_subscriptions, window, NULL);
		}
		if (!forma_recycler_instance_resolve(recycler, instance)) {
			/* S02: удалённый из колбэка экземпляр покидает пул; swap-запись
			 * с хвоста обрабатывается на этой же позиции. */
			*instance = recycler->instances[--recycler->instance_count];
			continue;
		}
		template_ = forma_recycler_template_lookup(recycler, template_id);
		if (!template_) {
			instance->index = FORMA_RECYCLER_UNBOUND_INDEX;
			i++;
			continue;
		}
		instance->index = old_index - count;
		template_->bind(root, instance->index, template_->userdata);
		i++;
	}

	/* Геометрия привязанных экземпляров обновляется независимо от режима
	 * высот (см. notify_inserted). */
	if (geometry_ok) {
		forma_recycler_reposition_from(recycler, index);
	}
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Мутация датасета не затрагивает measure-кэш: метка окна (dirty-гейт). */
	mark_window->needs_render = true;
	return true;
}

bool forma_recycler_notify_changed(FormaWidget *widget, uint64_t index, uint64_t count) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window || count == 0 || index >= recycler->item_count) return false;
	if (count > recycler->item_count - index) count = recycler->item_count - index;
	uint64_t changed_end = index + count;
	/* Окно переживает мутацию; recycler может быть освобождён end_mutation'ом. */
	FormaWindow *mark_window = widget->window;
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	/* S03: реентерабельный вызов из unbind/bind-колбэка отклоняется. */
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	/* OPT-03: при валидном heights-кэше перечитываются только высоты
	 * диапазона [index, changed_end) — по контракту «высоты диапазона
	 * перечитываются»; арифметика префикса за диапазоном — из кэша.
	 * Невалидный кэш (смена height_fn) сохраняет прежнее поведение:
	 * перечитываются высоты всех записей >= index. */
	if (recycler->height_fn || recycler->override_count > 0) {
		bool geometry_ok = false;
		if (forma_recycler_heights_valid(recycler)) {
			geometry_ok = forma_recycler_heights_fill(recycler, index, changed_end);
			if (geometry_ok) forma_recycler_prefix_from_cache(recycler, index);
		}
		else {
			geometry_ok = forma_recycler_prefix_rebuild_from(recycler, index);
		}
		if (geometry_ok) forma_recycler_reposition_from(recycler, index);
	}

	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));
	for (uint32_t i = 0; i < recycler->instance_count;) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX || instance->index < index || instance->index >= changed_end) {
			i++;
			continue;
		}
		forma_recycler_rebind_instance(recycler, instance);
		/* rebind — пользовательские колбэки: корень мог быть удалён. */
		if (!forma_recycler_instance_resolve(recycler, instance)) {
			*instance = recycler->instances[--recycler->instance_count];
			continue;
		}
		i++;
	}
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Перепривязка/геометрия не затрагивают measure-кэш: метка окна. */
	mark_window->needs_render = true;
	return true;
}

bool forma_recycler_refresh(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window) return false;
	/* Окно переживает мутацию; recycler может быть освобождён end_mutation'ом. */
	FormaWindow *mark_window = widget->window;
	FormaTree *tree = &widget->window->tree;
	forma_tree_mutation_scope_begin(tree);
	/* S03: реентерабельный вызов из unbind/bind-колбэка отклоняется. */
	if (!forma_recycler_begin_mutation(recycler)) {
		forma_tree_mutation_scope_end(tree);
		return false;
	}

	/* Геометрия независимо от режима высот: смена default_item_height в
	 * uniform-режиме меняет top/bottom всех записей. */
	if (recycler->height_fn || recycler->override_count > 0) {
		if (forma_recycler_prefix_rebuild(recycler))
			forma_recycler_reposition_from(recycler, 0);
	}
	else {
		forma_recycler_reposition_from(recycler, 0);
	}

	FormaNodeIndex self = forma_tree_find(tree, forma_object_id(&recycler->box.widget.object));
	for (uint32_t i = 0; i < recycler->instance_count;) {
		if (forma_recycler_gone(recycler, self)) break;
		FormaRecyclerInstance *instance = &recycler->instances[i];
		if (!instance->attached || instance->index == FORMA_RECYCLER_UNBOUND_INDEX) {
			i++;
			continue;
		}
		forma_recycler_rebind_instance(recycler, instance);
		if (!forma_recycler_instance_resolve(recycler, instance)) {
			*instance = recycler->instances[--recycler->instance_count];
			continue;
		}
		i++;
	}
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Перепривязка/геометрия не затрагивают measure-кэш: метка окна. */
	mark_window->needs_render = true;
	return true;
}

/*
 * Пересчёт геометрии recycler'ов окна после смены метрик шрифтов
 * (forma_font_set_size/load): prefix и позиции перечитываются через
 * height_fn — колбэк пользователя читает уже новые метрики. Rebind не
 * выполняется: содержимое записей не менялось, меняется только геометрия.
 * Кэш heights, заполненный после последнего изменения метрик (поколение
 * совпадает), не перечитывается — heights уже актуальны (forma_font_load
 * до set_count).
 * set_size из height_fn (перереентрабельно): begin_mutation отказывает и
 * recycler пропускается — apply_descriptions взводит fonts_metrics_dirty
 * повторно, пересчёт повторится в drain следующего кадра.
 */
void forma_recycler_font_metrics_changed(FormaWindow *window) {
	if (!window || window->destroy_pending) return;
	for (FormaWidget *widget = window->widgets_head; widget; widget = widget->owner_next) {
		FormaRecycler *recycler = forma_recycler_from_widget(widget);
		if (!recycler) continue;
		FormaTree *tree = &window->tree;
		forma_tree_mutation_scope_begin(tree);
		if (!forma_recycler_begin_mutation(recycler)) {
			forma_tree_mutation_scope_end(tree);
			continue;
		}
		/* Uniform-режим (без height_fn): высоты арифметические, метрики
		 * шрифтов на геометрию не влияют. */
		if (recycler->height_fn) {
			/* Кэш, заполненный после последнего изменения метрик (forma_font_load
			 * до set_count), уже отражает актуальные шрифты — перезапрос height_fn
			 * избыточен. Невалидный/устаревший кэш пересчитывается как прежде. */
			if (!forma_recycler_heights_valid(recycler) ||
				recycler->heights_metrics_gen != window->fonts_metrics_generation) {
				if (forma_recycler_prefix_rebuild(recycler)) {
					forma_recycler_reposition_from(recycler, 0);
				}
			}
		}
		forma_recycler_end_mutation(recycler);
		forma_tree_mutation_scope_end(tree);
	}
}

bool forma_recycler_scroll_to(FormaWidget *widget, uint64_t index) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler) return false;

	recycler->pending_scroll_index = index;
	recycler->pending_scroll_valid = true;
	if (recycler->box.widget.window) recycler->box.widget.window->needs_render = true;
	return true;
}

bool forma_recycler_destroy(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaRecycler *recycler = forma_recycler_from_widget(widget);
	if (!recycler || !widget->window || widget->window->destroy_pending) return false;

	/* Запрос из пользовательского колбэка во время мутации (height_fn/
	 * bind/unbind/create уничтожают сам recycler): освобождение откладывается
	 * до end_mutation — вызывающая операция не работает с освобождённой
	 * памятью, колбэки после запроса не вызываются (forma_recycler_gone). */
	if (recycler->in_mutation) {
		recycler->destroy_requested = true;
		return true;
	}

	FormaWindow *window = widget->window;
	/* A1: staged-верх уничтожается немедленно, линкованный recycler — через
	 * forma_widget_delete (deferred-семантика дерева). */
	FormaNodeIndex node = forma_tree_find(&window->tree, forma_object_id(&widget->object));
	if (forma_tree_node_linked(&window->tree, node)) return forma_widget_delete(widget);
	return forma_widget_destroy(widget);
}

/*
 * forma_recycler_item_set_height / forma_recycler_item_get_height
 *
 * Явная высота логической записи (forma_recycler_override): setter принимает
 * физический корень экземпляра (тот, что получен в bind()), определяет
 * логическую запись по instance->index и пишет в map override'ов — высота
 * принадлежит СОДЕРЖИМОМУ записи, переиспользование экземпляра для другой
 * записи её не наследует. Приоритет высоты: override > height_fn >
 * default_item_height. getter читает текущую высоту той же цепочкой
 * приоритетов: успешный setter виден getter'ом немедленно (map пишется
 * синхронно).
 *
 * Геометрия (prefix/позиции): map и heights (write-through)
 * обновляются немедленно; prefix/reposition применяются в end_mutation от
 * минимального затронутого индекса — внутри активной мутации (bind/height_fn)
 * откладываются до её завершения (flush), вне мутации — в собственной
 * операции begin/end_mutation. Остаточный pending погашается sync'ом
 * следующего кадра.
 */

/* Отложенная геометрия: минимальный затронутый индекс. */
static void forma_recycler_item_height_stage(FormaRecycler *recycler, uint64_t index) {
	if (!recycler->pending_item_height || index < recycler->pending_item_height_index)
		recycler->pending_item_height_index = index;
	recycler->pending_item_height = true;
}

/* Материализация uniform -> массивный режим при первом override (height_fn
 * == NULL, override'ов нет): prefix+heights заполняются default-высотой
 * без пользовательских колбэков. Массивы могли остаться от прежних
 * override'ов с устаревшим default — перезаполняются целиком. Отказ
 * выделения состояние не меняет (резервы сохраняют исходный блок). */
static bool forma_recycler_item_materialize(FormaRecycler *recycler) {
	if (!forma_recycler_prefix_reserve(recycler, recycler->item_count + 1)) return false;
	if (!forma_recycler_heights_reserve(recycler, recycler->item_count)) return false;
	recycler->prefix[0] = 0.0;
	for (uint64_t i = 0; i < recycler->item_count; i++) {
		double height = (double)forma_recycler_default_height(recycler);
		recycler->heights[i] = height;
		recycler->prefix[i + 1] = recycler->prefix[i] + height;
	}
	recycler->heights_fn = recycler->height_fn;
	recycler->heights_userdata = recycler->height_userdata;
	recycler->heights_default = forma_recycler_default_height(recycler);
	return true;
}

/* Записывает явную высоту записи: map (авторитет) и heights (write-through)
 * немедленно, геометрия — отложенно до end_mutation (внутри мутации) либо
 * в собственной операции begin/end_mutation. old == value: pin записывается
 * (высота переживёт смену height_fn/refresh), prefix/reposition не
 * выполняются — эффективная высота не изменилась. Отказ резерва/материализации
 * до map-записи — состояние не изменилось. */
static bool forma_recycler_item_store(FormaRecycler *recycler, uint64_t index, float height) {
	const FormaRecyclerOverride *existing = forma_recycler_override_find(recycler, index);
	if (!existing && !forma_recycler_override_reserve(recycler, recycler->override_count + 1)) return false;
	if (recycler->height_fn == NULL && recycler->override_count == 0 &&
		recycler->item_count > 0 && !forma_recycler_item_materialize(recycler)) return false;

	bool cache_ok = forma_recycler_heights_valid(recycler) && index < recycler->item_count;
	double value = (double)height;
	double old = cache_ok ? recycler->heights[index] : (double)forma_recycler_height_of(recycler, index);
	forma_recycler_override_put(recycler, index, value);
	if (cache_ok) recycler->heights[index] = value;
	if (old == value) return true;

	if (recycler->in_mutation) {
		forma_recycler_item_height_stage(recycler, index);
		return true;
	}
	/* Окно переживает мутацию; recycler может быть освобождён end_mutation'ом. */
	FormaWindow *mark_window = recycler->box.widget.window;
	FormaTree *tree = &recycler->box.widget.window->tree;
	forma_tree_mutation_scope_begin(tree);
	(void)forma_recycler_begin_mutation(recycler);
	forma_recycler_item_height_stage(recycler, index);
	forma_recycler_end_mutation(recycler);
	forma_tree_mutation_scope_end(tree);
	/* Override не затрагивает measure-кэш: метка окна (dirty-гейт). */
	mark_window->needs_render = true;
	return true;
}

/* Определяет (recycler, логическую запись) по физическому виджету: поднимается
 * по дереву до recycler-класса, затем ищет экземпляр пула с root_id == id
 * виджета. false — виджет не является корнем привязанного экземпляра (child,
 * сам recycler, произвольный widget), экземпляр отвязан (pool) либо индекс
 * вне диапазона. */
static bool forma_recycler_item_resolve(const FormaWidget *item, const FormaRecycler **out_recycler, uint64_t *out_index) {
	if (!item || !item->window || item->window->destroy_pending) return false;
	FormaTree *tree = &item->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&item->object));
	if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(tree, node)) return false;

	FormaRecycler *recycler = NULL;
	for (FormaNodeIndex n = forma_tree_parent(tree, node); n != FORMA_NODE_INVALID; n = forma_tree_parent(tree, n)) {
		FormaWidget *widget = forma_tree_widget(tree, n);
		if (widget && widget->klass == &forma_recycler_class) {
			recycler = (FormaRecycler *)widget;
			break;
		}
	}
	if (!recycler) return false;

	FormaObjectId item_id = forma_object_id(&item->object);
	for (uint32_t i = 0; i < recycler->instance_count; i++) {
		const FormaRecyclerInstance *instance = &recycler->instances[i];
		if (instance->root_id != item_id) continue;
		if (instance->index == FORMA_RECYCLER_UNBOUND_INDEX || instance->index >= recycler->item_count) return false;
		*out_recycler = recycler;
		*out_index = instance->index;
		return true;
	}
	return false;
}

bool forma_recycler_item_set_height(FormaWidget *item, FormaMetric height) {
	FORMA_THREAD_REJECT(false);
	if (!item || !height.set || !isfinite(height.value) || height.value < 0.0f) return false;
	const FormaRecycler *recycler = NULL;
	uint64_t index = 0;
	if (!forma_recycler_item_resolve(item, &recycler, &index)) return false;
	if (recycler->in_unbind) return false;
	if (forma_recycler_gone(recycler, forma_recycler_self_index(recycler))) return false;
	return forma_recycler_item_store((FormaRecycler *)recycler, index, height.value);
}

bool forma_recycler_item_get_height(const FormaWidget *item, float *out_height) {
	FORMA_THREAD_REJECT(false);
	if (!item || !out_height) return false;
	const FormaRecycler *recycler = NULL;
	uint64_t index = 0;
	if (!forma_recycler_item_resolve(item, &recycler, &index)) return false;
	if (recycler->in_unbind) return false;
	*out_height = forma_recycler_height_of(recycler, index);
	return true;
}
