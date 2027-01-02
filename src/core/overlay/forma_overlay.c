#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/overlay/forma_overlay_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

void *(*forma_overlay_alloc_hook)(void *ptr, size_t size) = NULL;

static FormaOverlay *forma_overlay_find(const FormaOverlayManager *manager, FormaOverlayId id) {
	if (!manager || !id) return NULL;
	uintptr_t value = 0;
	/* P10: поиск по индексу id -> overlay; между пометкой pending_remove и
	 * collect запись ещё в карте — контракт find пропускает такие. */
	if (!forma_idmap_get(&manager->overlay_map, id, &value)) return NULL;
	FormaOverlay *overlay = (FormaOverlay *)value;
	if (!overlay || overlay->pending_remove) return NULL;
	return overlay;
}

static bool forma_overlay_bounds_valid(FormaOverlayBounds bounds) {
	return isfinite(bounds.x) && isfinite(bounds.y) && isfinite(bounds.width) && isfinite(bounds.height) && bounds.width > 0.0f && bounds.height > 0.0f;
}

static void forma_overlay_open_flag(FormaOverlayManager *manager, FormaOverlay *overlay, bool open);
static void forma_overlay_interest_unlink(FormaOverlayManager *manager, FormaOverlay *overlay, bool is_area);

/* K1: контекст владельца для снятия носителя со списка кадрового обхода.
 * Вне окна и после уничтожения платформы — NULL: список умирает вместе с
 * контекстом, и освобождать запись можно без unlink. */
static struct nk_context *forma_overlay_nuklear(const FormaOverlayManager *manager) {
	if (!manager || !manager->window || !manager->window->platform) return NULL;
	return forma_platform_nuklear(manager->window->platform);
}

static void forma_overlay_collect(FormaOverlayManager *manager) {
	if (!manager || manager->rendering) return;
	struct nk_context *nk = forma_overlay_nuklear(manager);
	FormaOverlay *previous = NULL;
	FormaOverlay *overlay = manager->head;
	while (overlay) {
		FormaOverlay *next = overlay->next;
		if (overlay->pending_remove) {
			if (previous) previous->next = next;
			else manager->head = next;
			if (manager->tail == overlay) manager->tail = previous;
			/* P10: снять индексные записи до free, иначе capture/gating
			 * получили бы висячие указатели. */
			forma_overlay_interest_unlink(manager, overlay, false);
			forma_overlay_interest_unlink(manager, overlay, true);
			forma_idmap_remove(&manager->overlay_map, overlay->id);
			forma_overlay_open_flag(manager, overlay, false);
			/* Носитель скоупа освобождается до free(overlay): вместе с записью
			 * панели уходит и её carrier, выделенный Forma (K1). */
			forma_scope_dispose(manager->window, nk, &overlay->scope);
			free(overlay);
		} else {
			/* Закрытая панель теряет носитель здесь, а не в сборщике мусора
			 * конца кадра. Если закрытие произошло из render-колбэка той же
			 * панели, её скоуп ещё открыт и освобождение невозможно — повторная
			 * попытка в следующем collect этого же обхода. */
			if (!overlay->open) forma_scope_dispose(manager->window, nk, &overlay->scope);
			previous = overlay;
		}
		overlay = next;
	}
}

static bool forma_overlay_widget_valid(const FormaTree *tree, FormaObjectId id) {
	if (!id) return true;
	FormaNodeIndex node = forma_tree_find(tree, id);
	return node != FORMA_NODE_INVALID && forma_tree_is_visible(tree, node) && !forma_tree_is_pending_delete(tree, node);
}

/* P10: узлы интересов переиспользуются через freelist. */
static FormaOverlayInterest *forma_overlay_interest_alloc(FormaOverlayManager *manager) {
	FormaOverlayInterest *node = manager->interest_pool;
	if (node) {
		manager->interest_pool = node->next;
	} else {
		node = malloc(sizeof(*node));
		if (!node) return NULL;
	}
	node->next = NULL;
	return node;
}

static void forma_overlay_interest_release(FormaOverlayManager *manager, FormaOverlayInterest *node) {
	node->overlay = NULL;
	node->is_area = false;
	node->next = manager->interest_pool;
	manager->interest_pool = node;
}

static uintptr_t forma_overlay_interest_head(const FormaOverlayManager *manager, FormaObjectId widget_id) {
	uintptr_t value = 0;
	if (!widget_id || !forma_idmap_get(&manager->interest_map, widget_id, &value)) return 0;
	return value;
}

/* Снимает цепочку ссылок ключа целиком: деградация (оверлеи теряют capture
 * и auto-close) вместо висячего указателя при отказе put-замены головы. */
static void forma_overlay_interest_drop_key(FormaOverlayManager *manager, FormaObjectId widget_id) {
	uintptr_t head_raw = 0;
	if (!forma_idmap_get(&manager->interest_map, widget_id, &head_raw)) return;
	FormaOverlayInterest *node = (FormaOverlayInterest *)head_raw;
	while (node) {
		FormaOverlayInterest *next = node->next;
		forma_overlay_interest_release(manager, node);
		node = next;
	}
	forma_idmap_remove(&manager->interest_map, widget_id);
}

/* Снимает ссылку overlay заданной роли. Отказов нет: отсутствие ссылки
 * (после OOM-деградации link) трактуется как снятая; отказ put-замены
 * головы снимает цепочку ключа целиком. */
static void forma_overlay_interest_unlink(FormaOverlayManager *manager, FormaOverlay *overlay, bool is_area) {
	FormaObjectId widget_id = is_area ? overlay->area_id : overlay->anchor_id;
	if (!widget_id) return;
	uintptr_t head_raw = forma_overlay_interest_head(manager, widget_id);
	FormaOverlayInterest *node = (FormaOverlayInterest *)head_raw;
	FormaOverlayInterest *previous = NULL;
	while (node && !(node->overlay == overlay && node->is_area == is_area)) {
		previous = node;
		node = node->next;
	}
	if (!node) return;
	if (previous) {
		previous->next = node->next;
		forma_overlay_interest_release(manager, node);
	} else if (node->next) {
		uintptr_t new_head = (uintptr_t)node->next;
		forma_overlay_interest_release(manager, node);
		if (!forma_idmap_put(&manager->interest_map, widget_id, new_head))
			forma_overlay_interest_drop_key(manager, widget_id);
	} else {
		forma_overlay_interest_release(manager, node);
		forma_idmap_remove(&manager->interest_map, widget_id);
	}
}

/* Добавляет ссылку (widget_id -> overlay, роль). false — OOM: индекс не
 * изменён, вызывающий откатывает set_anchor/set_area целиком. */
static bool forma_overlay_interest_link(FormaOverlayManager *manager, FormaOverlay *overlay, FormaObjectId widget_id, bool is_area) {
	if (!widget_id) return true;
	FormaOverlayInterest *node = forma_overlay_interest_alloc(manager);
	if (!node) return false;
	node->overlay = overlay;
	node->is_area = is_area;
	uintptr_t head = forma_overlay_interest_head(manager, widget_id);
	node->next = (FormaOverlayInterest *)head;
	if (!forma_idmap_put(&manager->interest_map, widget_id, (uintptr_t)node)) {
		forma_overlay_interest_release(manager, node);
		return false;
	}
	return true;
}

/* Этап 3 (FloatWin): мутация визуального состояния overlay — центральный
 * dirty-сигнал окна (needs_render). В спутнике без метки popup не открылся бы
 * до следующей мутации; колбэки уже метит forma_event_emit — это программные
 * пути между кадрами (forma_popup_open/close/set_bounds/..., tooltip close). */
static void forma_overlay_dirty(const FormaOverlayManager *manager) {
	if (manager && manager->window) manager->window->needs_render = true;
}

/* P10: все мутации флага open идут через этот хелпер, чтобы компактный
 * список открытых не расходился с флагами (render/disable-пути тоже). */
static void forma_overlay_open_flag(FormaOverlayManager *manager, FormaOverlay *overlay, bool open) {
	if (overlay->open == open) return;
	if (open) {
		/* Вставка по order_seq: список открытых повторяет порядок создания
		 * основного списка — topmost в гейтинге совпадает со старой
		 * семантикой прохода head->next. */
		FormaOverlay **link = &manager->open_head;
		while (*link && (*link)->order_seq < overlay->order_seq) link = &(*link)->open_next;
		overlay->open_next = *link;
		*link = overlay;
		manager->open_count++;
	} else {
		FormaOverlay **link = &manager->open_head;
		while (*link && *link != overlay) link = &(*link)->open_next;
		if (*link) {
			*link = overlay->open_next;
			manager->open_count--;
		}
	}
	overlay->open = open;
	if (!open) overlay->resolved_valid = false;
	forma_overlay_dirty(manager);
}

void forma_overlay_init(FormaOverlayManager *manager) {
	if (!manager) return;
	*manager = (FormaOverlayManager){0};
	forma_idmap_init(&manager->overlay_map);
	forma_idmap_init(&manager->interest_map);
}

static void forma_overlay_flush_deferred(FormaOverlayManager *manager);

void forma_overlay_destroy(FormaOverlayManager *manager) {
	if (!manager) return;
	forma_overlay_flush_deferred(manager);
	/* Контекст ещё жив: forma_window_cleanup уничтожает платформу после
	 * оверлеев, поэтому носители снимаются со списка обхода, а не просто
	 * освобождаются. */
	struct nk_context *nk = forma_overlay_nuklear(manager);
	FormaOverlay *overlay = manager->head;
	while (overlay) {
		FormaOverlay *next = overlay->next;
		forma_overlay_interest_unlink(manager, overlay, false);
		forma_overlay_interest_unlink(manager, overlay, true);
		forma_scope_dispose(manager->window, nk, &overlay->scope);
		free(overlay);
		overlay = next;
	}
	while (manager->interest_pool) {
		FormaOverlayInterest *node = manager->interest_pool;
		manager->interest_pool = node->next;
		free(node);
	}
	forma_idmap_destroy(&manager->overlay_map);
	forma_idmap_destroy(&manager->interest_map);
	*manager = (FormaOverlayManager){0};
}

void forma_overlay_defer_free(FormaOverlayManager *manager, void *object, void (*destructor)(void *)) {
	if (!manager || !object || !destructor) return;
	if (manager->deferred_count == manager->deferred_capacity) {
		size_t capacity = manager->deferred_capacity ? manager->deferred_capacity * 2 : 4;
		void *(*alloc_fn)(void *, size_t) = forma_overlay_alloc_hook ? forma_overlay_alloc_hook : realloc;
		FormaOverlayDeferredFree *grown = alloc_fn(manager->deferred, capacity * sizeof(*grown));
		if (!grown) {
			/* OOM в defer: освободить немедленно нельзя — render-фаза ещё
			 * дерзит userdata. Владение переносится в spill-буфер (без
			 * аллокации), затем — в overflow-цепочку (WIN-18: переполнение
			 * spill больше не теряет запись). Потеря объекта — только при
			 * отказе узла цепочки, и это больше не тихо: journal
			 * OVERLAY_DEFERRED_DROPPED на streak + deferred_drop_count. */
			if (manager->deferred_spill_count < FORMA_OVERLAY_DEFERRED_SPILL_MAX) {
				manager->deferred_spill[manager->deferred_spill_count++] = (FormaOverlayDeferredFree){.object = object, .destructor = destructor};
				manager->deferred_drop_reported = false;
				return;
			}
			FormaOverlayDeferredOverflow *node = alloc_fn(NULL, sizeof(*node));
			if (!node) {
				if (!manager->deferred_drop_reported) {
					manager->deferred_drop_reported = true;
					forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
						FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED, 0,
						(unsigned long long)(manager->deferred_drop_count + 1));
				}
				manager->deferred_drop_count++;
				return;
			}
			node->entry = (FormaOverlayDeferredFree){.object = object, .destructor = destructor};
			node->next = manager->deferred_overflow;
			manager->deferred_overflow = node;
			manager->deferred_overflow_count++;
			manager->deferred_drop_reported = false;
			return;
		}
		manager->deferred = grown;
		manager->deferred_capacity = capacity;
	}
	manager->deferred[manager->deferred_count++] = (FormaOverlayDeferredFree){.object = object, .destructor = destructor};
	manager->deferred_drop_reported = false;
}

static void forma_overlay_flush_deferred(FormaOverlayManager *manager) {
	/* Основная очередь, spill и overflow-цепочка обрабатываются одним
	 * циклом: деструктор может поставить в очередь новые записи — цикл
	 * обрабатывает и их. */
	for (;;) {
		FormaOverlayDeferredFree entry;
		if (manager->deferred_count > 0)
			entry = manager->deferred[--manager->deferred_count];
		else if (manager->deferred_spill_count > 0)
			entry = manager->deferred_spill[--manager->deferred_spill_count];
		else if (manager->deferred_overflow) {
			FormaOverlayDeferredOverflow *node = manager->deferred_overflow;
			manager->deferred_overflow = node->next;
			manager->deferred_overflow_count--;
			entry = node->entry;
			free(node);
		}
		else
			break;
		entry.destructor(entry.object);
	}
	free(manager->deferred);
	manager->deferred = NULL;
	manager->deferred_capacity = 0;
	manager->deferred_spill_count = 0;
}

FormaOverlayId forma_overlay_add(FormaOverlayManager *manager, FormaObjectId owner_id, FormaOverlayBounds bounds, FormaOverlayRenderFn render, void *userdata) {
	if (!manager || !render || !forma_overlay_bounds_valid(bounds) || manager->next_id == UINT64_MAX) return 0;
	FormaOverlay *overlay = calloc(1, sizeof(*overlay));
	if (!overlay) return 0;
	overlay->id = ++manager->next_id;
	overlay->owner_id = owner_id;
	overlay->bounds = bounds;
	overlay->render = render;
	overlay->userdata = userdata;
	overlay->flags = FORMA_SCOPE_BORDER;
	overlay->order_seq = ++manager->order_counter;
	if (!forma_idmap_put(&manager->overlay_map, overlay->id, (uintptr_t)overlay)) {
		manager->next_id--;
		manager->order_counter--;
		free(overlay);
		return 0;
	}
	if (manager->tail) manager->tail->next = overlay;
	else manager->head = overlay;
	manager->tail = overlay;
	return overlay->id;
}

bool forma_overlay_exists(const FormaOverlayManager *manager, FormaOverlayId id) {
	return manager && id && forma_overlay_find(manager, id) != NULL;
}

bool forma_overlay_remove(FormaOverlayManager *manager, FormaOverlayId id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	forma_overlay_open_flag(manager, overlay, false);
	overlay->pending_remove = true;
	forma_overlay_collect(manager);
	return true;
}

bool forma_overlay_set_open(FormaOverlayManager *manager, FormaOverlayId id, bool open) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	forma_overlay_open_flag(manager, overlay, open);
	return true;
}

bool forma_overlay_is_open(const FormaOverlayManager *manager, FormaOverlayId id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	return overlay && overlay->open;
}

bool forma_overlay_set_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay || !forma_overlay_bounds_valid(bounds)) return false;
	overlay->bounds = bounds;
	forma_overlay_dirty(manager);
	return true;
}

bool forma_overlay_set_anchor(FormaOverlayManager *manager, FormaOverlayId id, FormaObjectId anchor_id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	if (overlay->anchor_id == anchor_id) return true;
	/* anchor_seen/anchor_bounds не сбрасываются: при установке anchor из
	 * on_click во время traversal захват этого виджета уже прошёл (capture
	 * идёт раньше dispatch колбэка), и сброс закрывал панель в том же
	 * кадре — forma_overlay_render видел !anchor_seen. Пока anchor тот же,
	 * снятые границы остаются достоверными; смена идёт через apply. */
	/* P10: новая ссылка индекса ставится до снятия старой — отказ OOM
	 * оставляет set целиком неизменным. */
	if (!forma_overlay_interest_link(manager, overlay, anchor_id, false)) return false;
	forma_overlay_interest_unlink(manager, overlay, false);
	overlay->anchor_id = anchor_id;
	overlay->resolved_valid = false;
	forma_overlay_dirty(manager);
	return true;
}

bool forma_overlay_set_area(FormaOverlayManager *manager, FormaOverlayId id, FormaObjectId area_id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	if (overlay->area_id == area_id) return true;
	if (!forma_overlay_interest_link(manager, overlay, area_id, true)) return false;
	forma_overlay_interest_unlink(manager, overlay, true);
	overlay->area_id = area_id;
	overlay->resolved_valid = false;
	forma_overlay_dirty(manager);
	return true;
}

/* Backfill границ anchor вне traversal (on_click, open между кадрами):
 * помечает anchor_seen, чтобы render этого кадра не закрыл панель. */
bool forma_overlay_apply_anchor_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	overlay->anchor_bounds = bounds;
	overlay->anchor_seen = true;
	forma_overlay_dirty(manager);
	return true;
}

/* Backfill границ области позиционирования (симметрично anchor). */
bool forma_overlay_apply_area_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	overlay->area_bounds = bounds;
	overlay->area_seen = true;
	forma_overlay_dirty(manager);
	return true;
}

bool forma_overlay_set_style_callbacks(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayStyleFn before_begin, FormaOverlayStyleFn after_end) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay || (!!before_begin != !!after_end)) return false;
	overlay->before_begin = before_begin;
	overlay->after_end = after_end;
	return true;
}

bool forma_overlay_set_flags(FormaOverlayManager *manager, FormaOverlayId id, unsigned flags) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	overlay->flags = flags;
	return true;
}

bool forma_overlay_set_non_interactive(FormaOverlayManager *manager, FormaOverlayId id, bool value) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay) return false;
	overlay->non_interactive = value;
	return true;
}

/* Перенос в хвост списка рендера (head->next — порядок отрисовки). Соседи
 * перелинковываются локально; tail всегда хвост. open_head и order_seq
 * (гейтинг, topmost-Escape) не затрагиваются: порядок создания не равен
 * порядку отрисовки, tooltip обязан быть topmost при любом возрасте. */
bool forma_overlay_promote(FormaOverlayManager *manager, FormaOverlayId id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay || manager->tail == overlay) return true;
	FormaOverlay *previous = NULL;
	for (FormaOverlay *node = manager->head; node != overlay; node = node->next) previous = node;
	if (previous) previous->next = overlay->next;
	else manager->head = overlay->next;
	if (manager->tail) manager->tail->next = overlay;
	else manager->head = overlay;
	manager->tail = overlay;
	overlay->next = NULL;
	forma_overlay_dirty(manager);
	return true;
}

bool forma_overlay_get_resolved_bounds(const FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds *bounds) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay || !overlay->open || !overlay->resolved_valid || !bounds) return false;
	*bounds = overlay->resolved_bounds;
	return true;
}

/* Панель участвует в z-споре этого кадра: открыта, не снята, геометрия
 * посчитана и обе привязки живы. Единый предикат для pointer-гейта,
 * widget-гейта и решения об активации. */
static bool forma_overlay_renderable(const FormaWindow *window, const FormaOverlay *overlay) {
	if (!overlay || !overlay->open || overlay->pending_remove || !overlay->resolved_valid) return false;
	return forma_overlay_widget_valid(&window->tree, overlay->owner_id) &&
		forma_overlay_widget_valid(&window->tree, overlay->anchor_id);
}

bool forma_overlay_pointer_blocked(const FormaWindow *window, float x, float y) {
	return forma_overlay_topmost_at(window, x, y) != NULL;
}

/* Верхняя по ПОРЯДКУ ОТРИСОВКИ панель, содержащая точку (NULL — вне панелей).
 * Обход head->next, а не open_head: z-порядок кадра принадлежит Forma и
 * меняется единственным способом — forma_overlay_promote, поэтому «кто владеет
 * точкой» и «кто рисуется поверх» обязаны считаться по одному списку. Тот же
 * обход даёт и решение об активации (K1/WP2d), и гейтинг ввода: два
 * авторитета по разным порядкам — это и был дефект потерянного клика. */
const FormaOverlay *forma_overlay_topmost_at(const FormaWindow *window, float x, float y) {
	if (!window || !isfinite(x) || !isfinite(y)) return NULL;
	const FormaOverlay *topmost = NULL;
	for (const FormaOverlay *overlay = window->overlays.head; overlay; overlay = overlay->next) {
		if (!forma_overlay_renderable(window, overlay) || overlay->non_interactive) continue;
		FormaOverlayBounds b = overlay->resolved_bounds;
		if (x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height) topmost = overlay;
	}
	return topmost;
}

/* Панель — кандидат на владение вводом этого кадра: открыта, не снята,
 * привязки живы, интерактивна. В отличие от forma_overlay_renderable здесь НЕ
 * требуется resolved_valid: впервые открываемая панель обязана участвовать в
 * споре в том же кадре появления (иначе он прошёл бы под чужим ROM). */
static bool forma_overlay_input_candidate(const FormaWindow *window, const FormaOverlay *overlay) {
	if (!overlay->open || overlay->pending_remove || overlay->non_interactive) return false;
	return forma_overlay_widget_valid(&window->tree, overlay->owner_id) &&
		forma_overlay_widget_valid(&window->tree, overlay->anchor_id) &&
		forma_overlay_widget_valid(&window->tree, overlay->area_id);
}

/* Есть ли интерактивная панель строго выше данной в списке отрисовки: false
 * ⇒ панель и есть получатель ввода кадра. Неинтерактивные слои (tooltip) над
 * кандидатом не считаются: они не владеют вводом и не обязаны уступать
 * порядок (подъём над них только испортил бы z-порядок подсказки). */
bool forma_overlay_has_interactive_above(const FormaWindow *window, FormaOverlayId id) {
	if (!window) return false;
	bool past = false;
	for (const FormaOverlay *overlay = window->overlays.head; overlay; overlay = overlay->next) {
		if (past) {
			if (forma_overlay_input_candidate(window, overlay)) return true;
		} else if (overlay->id == id) past = true;
	}
	return false;
}

bool forma_overlay_has_interactive_input(const FormaWindow *window) {
	if (!window) return false;
	for (const FormaOverlay *overlay = window->overlays.head; overlay; overlay = overlay->next)
		if (forma_overlay_input_candidate(window, overlay)) return true;
	return false;
}

bool forma_overlay_owner_open(const FormaOverlayManager *manager, FormaObjectId owner_id) {
	if (!manager || !owner_id) return false;
	for (const FormaOverlay *overlay = manager->head; overlay; overlay = overlay->next)
		if (overlay->owner_id == owner_id && overlay->open && !overlay->pending_remove) return true;
	return false;
}

uint64_t forma_overlay_order_seq(const FormaOverlayManager *manager, FormaOverlayId id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	return overlay && overlay->open && !overlay->pending_remove ? overlay->order_seq : 0;
}

bool forma_overlay_is_topmost_open(const FormaOverlayManager *manager, FormaOverlayId id) {
	FormaOverlay *overlay = forma_overlay_find(manager, id);
	if (!overlay || !overlay->open || overlay->pending_remove) return false;
	/* SONUS B5: non_interactive слои (tooltips) не участвуют в z-споре —
	 * подсказка над popup не делает popup "не topmost", иначе close_on_escape
	 * у popup умирал под любым tooltip. Модальные сканы (modal_allows и
	 * blocking-проверки) не skipаются: non_interactive флаг ставят только
	 * tooltips. */
	for (const FormaOverlay *it = manager->open_head; it; it = it->open_next)
		if (it->open && !it->pending_remove && !it->non_interactive &&
			it->order_seq > overlay->order_seq) return false;
	return true;
}

/* Принадлежит ли виджет поддереву с корнем root_id (подъём по parent до
 * корня леса). */
static bool forma_overlay_in_owner_subtree(const FormaTree *tree, FormaObjectId root_id, FormaObjectId widget_id) {
	if (!root_id || !widget_id) return false;
	FormaNodeIndex node = forma_tree_find(tree, widget_id);
	while (node != FORMA_NODE_INVALID) {
		FormaWidget *widget = forma_tree_widget(tree, node);
		if (widget && forma_object_id(&widget->object) == root_id) return true;
		node = tree->nodes[node].parent;
	}
	return false;
}

bool forma_overlay_input_blocked_for(const FormaWindow *window, FormaObjectId widget_id, float x, float y) {
	const FormaOverlay *topmost = forma_overlay_topmost_at(window, x, y);
	if (!topmost) return false;
	return !forma_overlay_in_owner_subtree(&window->tree, topmost->owner_id, widget_id);
}

void forma_overlay_capture_anchor(FormaOverlayManager *manager, FormaObjectId widget_id, FormaOverlayBounds bounds, bool visible) {
	if (!manager || !widget_id) return;
	/* P10: индекс интересов — capture не проходит по всем оверлеям на
	 * каждый виджет кадра. */
	uintptr_t head_raw = 0;
	if (!forma_idmap_get(&manager->interest_map, widget_id, &head_raw)) return;
	for (FormaOverlayInterest *node = (FormaOverlayInterest *)head_raw; node; node = node->next) {
		FormaOverlay *overlay = node->overlay;
		if (!overlay || overlay->pending_remove) continue;
		if (node->is_area) {
			overlay->area_seen = visible;
			if (visible) overlay->area_bounds = bounds;
		} else {
			overlay->anchor_seen = visible;
			if (visible) overlay->anchor_bounds = bounds;
		}
	}
}

void forma_overlay_on_widget_destroy(FormaOverlayManager *manager, FormaObjectId widget_id) {
	if (!manager || !widget_id) return;
	for (FormaOverlay *overlay = manager->head; overlay; overlay = overlay->next) {
		if (overlay->owner_id != widget_id && overlay->anchor_id != widget_id) continue;
		forma_overlay_open_flag(manager, overlay, false);
		overlay->resolved_valid = false;
		overlay->pending_remove = true;
	}
	forma_overlay_collect(manager);
}

/* Универсальный fit: preferred origin флипается у края области (справа не
 * влезает — слева от preferred, снизу — выше), клампится внутрь; размер
 * ужимается до области. Общий механизм place_in_area (не-anchor путь) и
 * tooltip (панель у курсора против границ окна). */
FormaOverlayBounds forma_overlay_place_in_rect(FormaOverlayBounds preferred, float width, float height, FormaOverlayBounds area) {
	if (width > area.width) width = area.width;
	if (height > area.height) height = area.height;
	float x = preferred.x;
	float y = preferred.y;
	if (x + width > area.x + area.width) x = preferred.x - width;
	if (y + height > area.y + area.height) y = preferred.y - height;
	if (x < area.x) x = area.x;
	if (x > area.x + area.width - width) x = area.x + area.width - width;
	if (y < area.y) y = area.y;
	if (y > area.y + area.height - height) y = area.y + area.height - height;
	return (FormaOverlayBounds){x, y, width, height};
}

/* Умное позиционирование панели в области area. Предпочтительный origin —
 * anchor-смещения (anchored) либо абсолютные bounds (context menu у точки
 * клика). Anchor-путь флипает относительно anchor-прямоугольника; не-anchor
 * — универсальный fit preferred в область. Переполнение контента
 * обслуживает scroll Box. */
static FormaOverlayBounds forma_overlay_place_in_area(const FormaOverlay *overlay) {
	const FormaOverlayBounds *area = &overlay->area_bounds;
	const FormaOverlayBounds *b = &overlay->bounds;
	float width = b->width;
	float height = b->height;
	if (overlay->anchor_id) {
		width = width > area->width ? area->width : width;
		height = height > area->height ? area->height : height;
		float x = overlay->anchor_bounds.x + b->x;
		float y = overlay->anchor_bounds.y + b->y;
		if (x + width > area->x + area->width)
			x = overlay->anchor_bounds.x + overlay->anchor_bounds.width - b->x - width;
		if (y + height > area->y + area->height)
			y = overlay->anchor_bounds.y + overlay->anchor_bounds.height - b->y - height;
		if (x < area->x) x = area->x;
		if (x > area->x + area->width - width) x = area->x + area->width - width;
		if (y < area->y) y = area->y;
		if (y > area->y + area->height - height) y = area->y + area->height - height;
		return (FormaOverlayBounds){x, y, width, height};
	}
	return forma_overlay_place_in_rect(*b, width, height, *area);
}

/* Общий render-хелпер content-поддерева overlay (popup, tooltip): resolve
 * виджета по id из owning FormaTree, layout space канвас на весь
 * content-регион панели, traversal поддерева. Панель обязана иметь
 * zero padding/border окна (style-колбэки), иначе content-регион
 * разъезжается с hit-регионами и resolved bounds. Инсеты сужают
 * content-слот относительно панели (визуальный отступ tooltip) и не
 * влияют на фон/границы самой панели. */
void forma_overlay_render_content(FormaWindow *window, struct nk_context *nk, FormaObjectId content_id, float inset_x, float inset_y) {
	if (!window || !nk || !content_id) return;
	FormaNodeIndex node = forma_tree_find(&window->tree, content_id);
	if (node == FORMA_NODE_INVALID) return;
	FormaWidget *content = forma_tree_widget(&window->tree, node);
	if (!content) return;
	FormaRect region = forma_scope_content_region(window);
	nk_layout_space_begin(nk, NK_STATIC, region.height, 1);
	nk_layout_space_push(nk, nk_rect(inset_x, inset_y,
		region.width - 2.0f * inset_x, region.height - 2.0f * inset_y));
	forma_widget_visit_subtree(&window->tree, content, nk);
	nk_layout_space_end(nk);
}

void forma_overlay_render(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk || window->destroy_pending) return;
	FormaOverlayManager *manager = &window->overlays;
	if (manager->rendering) return;
	manager->rendering = true;
	/* WIN-17: promote/insert из колбэков панели меняют связи и состав списка
	 * во время прохода - сохранённый next пропускал последующие оверлеи
	 * (кадровая дыра hit-регионов, фликер). Обход раундами: раунд идёт по
	 * актуальному списку и помечает обработанные панели render_seq эпохи
	 * кадра; пропущенные (перелинковка) и новые (insert в хвост) добираются
	 * следующим раундом. Каждый продуктивный раунд помечает минимум одну
	 * панель; по достижении предела раундов непройденные считаются с
	 * ERROR-журналом (тихая пропускка кадра запрещена, Q8). */
	uint64_t epoch = ++manager->render_epoch;
	bool round_processed = true;
	for (unsigned round = 0; round < FORMA_OVERLAY_RENDER_ROUNDS_MAX && round_processed &&
		!window->destroy_pending; round++) {
		round_processed = false;
		for (FormaOverlay *overlay = manager->head; overlay && !window->destroy_pending; overlay = overlay->next) {
			if (overlay->render_seq == epoch) continue;
			overlay->render_seq = epoch;
			round_processed = true;
			if (overlay->open && !overlay->pending_remove) {
				bool owner_valid = forma_overlay_widget_valid(&window->tree, overlay->owner_id);
				bool anchor_valid = forma_overlay_widget_valid(&window->tree, overlay->anchor_id);
				bool area_valid = forma_overlay_widget_valid(&window->tree, overlay->area_id);
				if (!owner_valid || !anchor_valid || !area_valid ||
					(overlay->anchor_id && !overlay->anchor_seen) ||
					(overlay->area_id && !overlay->area_seen)) {
					forma_overlay_open_flag(manager, overlay, false);
				} else if (forma_overlay_bounds_valid(overlay->bounds)) {
					FormaOverlayBounds bounds;
					if (overlay->area_id) bounds = forma_overlay_place_in_area(overlay);
					else {
						bounds = overlay->bounds;
						if (overlay->anchor_id) { bounds.x += overlay->anchor_bounds.x; bounds.y += overlay->anchor_bounds.y; }
					}
					if (forma_overlay_bounds_valid(bounds)) {
						/* K1: идентификатор панели — сама запись оверлея. Имя
						 * nk_begin("FormaOverlay:%llu") было ключом реестра
						 * Nuklear; носитель теперь принадлежит оверлею, поэтому
						 * строка больше не нужна. */
						/* Регион-подложка панели добавляется ДО render: регионы
						 * контента (регистрируются traversal внутри render) ложатся
						 * поверх и выигрывают hit-test; подложка перекрывает основное
						 * дерево на площади панели, где контента нет. Неинтерактивным
						 * панелям (tooltip) подложка не нужна: панель прозрачна для
						 * ввода целиком. */
						if (!overlay->non_interactive)
							(void)forma_window_add_hit_region(window, bounds.x, bounds.y, bounds.width, bounds.height, false, 0);
						if (overlay->before_begin) overlay->before_begin(window, nk, overlay->userdata);
						/* EVT-31 (variant A): non_interactive панелям ставится
						 * NO_INPUT — иначе сама панель-окно участвует в
						 * activation-перекладывании Nuklear (ctx->active) и
						 * съедает нажатия виджетов под ней, независимо от
						 * гейтинга Forma. */
						unsigned panel_flags = overlay->flags |
							(overlay->non_interactive ? (unsigned)FORMA_SCOPE_NO_INPUT : 0u) |
							(forma_overlay_has_interactive_above(window, overlay->id) ?
								(unsigned)FORMA_SCOPE_READ_ONLY : 0u);
						if (forma_scope_open(window, nk, &overlay->scope, bounds.x, bounds.y,
								bounds.width, bounds.height, panel_flags)) {
							/* K1/WP2: панель забрала подложку себе (CHROME_SELF) —
							 * emit до первой команды контента, как это делал
							 * nk_panel_begin. */
							forma_scope_draw_background(window, nk);
							if (!overlay->pending_remove && overlay->open && !window->destroy_pending) overlay->render(window, nk, overlay->userdata);
						}
						forma_scope_close(window, nk, &overlay->scope);
						if (overlay->after_end) overlay->after_end(window, nk, overlay->userdata);
						if (!overlay->pending_remove && overlay->open && !window->destroy_pending) {
							overlay->resolved_bounds = bounds;
							overlay->resolved_valid = true;
						} else overlay->resolved_valid = false;
					} else {
						forma_overlay_open_flag(manager, overlay, false);
					}
				} else {
					forma_overlay_open_flag(manager, overlay, false);
				}
			} else overlay->resolved_valid = false;
		}
	}
	if (round_processed && !window->destroy_pending) {
		/* Предел раундов: колбэки продолжали плодить/пропускать панели.
		 * Необработанные в этом кадре остались - сигнал вместо тихой дыры. */
		size_t skipped = 0;
		for (FormaOverlay *overlay = manager->head; overlay; overlay = overlay->next)
			if (overlay->render_seq != epoch) skipped++;
		if (skipped) forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED, 0, (unsigned long long)skipped);
	}
	for (FormaOverlay *overlay = manager->head; overlay; overlay = overlay->next) {
		overlay->anchor_seen = false;
		overlay->area_seen = false;
	}
	manager->rendering = false;
	forma_overlay_collect(manager);
	forma_overlay_flush_deferred(manager);
}