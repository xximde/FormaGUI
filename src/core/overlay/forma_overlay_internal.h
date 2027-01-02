#ifndef FORMA_OVERLAY_INTERNAL_H
#define FORMA_OVERLAY_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include "core/object/forma_object_internal.h"
#include "core/forma_idmap.h"
#include "core/scope/forma_scope.h"

typedef struct FormaWindow FormaWindow;
struct nk_context;
typedef uint64_t FormaOverlayId;

typedef struct {
	float x;
	float y;
	float width;
	float height;
} FormaOverlayBounds;

typedef void (*FormaOverlayRenderFn)(FormaWindow *window, struct nk_context *nk, void *userdata);
typedef void (*FormaOverlayStyleFn)(FormaWindow *window, struct nk_context *nk, void *userdata);

/* P10: узел индекса интересов — связывает widget_id (anchor или area) с
 * оверлеем. Живёт в FormaIdMap (widget_id -> голова цепочки) либо в
 * freelist менеджера. */
typedef struct FormaOverlay FormaOverlay;

/* Предел spill-буфера deferred-free при OOM роста очереди (см. manager). */
#define FORMA_OVERLAY_DEFERRED_SPILL_MAX 8

/* WIN-17: предел раундов render-обхода (см. forma_overlay_render). */
#define FORMA_OVERLAY_RENDER_ROUNDS_MAX 64

typedef struct FormaOverlayInterest {
	FormaOverlay *overlay;
	struct FormaOverlayInterest *next;
	bool is_area;
} FormaOverlayInterest;

typedef struct FormaOverlay {
	FormaOverlayId id;
	FormaObjectId owner_id;
	FormaObjectId anchor_id;
	FormaObjectId area_id;     /* Область позиционирования (0 — окно/legacy) */
	FormaOverlayBounds bounds;
	FormaOverlayBounds anchor_bounds;
	FormaOverlayBounds area_bounds;
	FormaOverlayBounds resolved_bounds;
	FormaOverlayRenderFn render;
	FormaOverlayStyleFn before_begin;
	FormaOverlayStyleFn after_end;
	void *userdata;
	struct FormaOverlay *next;
	struct FormaOverlay *open_next; /* P10: компактный список открытых (в порядке создания) */
	uint64_t order_seq;             /* P10: порядок создания для z-семантики гейтинга */
	/* Решения кадра для открытия скоупа панели — словарь FormaScopeFlag
	 * (K1/WP2): владелец панели формулирует их сам, перевод в контракт форка
	 * выполняется в forma_scope_open. */
	unsigned flags;
	bool anchor_seen;
	bool area_seen;
	bool resolved_valid;
	bool open;
	bool pending_remove;
	/* WIN-17: epoch последнего render-прохода (manager->render_epoch).
	 * Обход форма_overlay_render идёт раундами по актуальному списку:
	 * promote/insert из колбэка меняет связи/состав, уже обработанные
	 * панели помечены epoch и не рисуются повторно, пропущенные/новые
	 * добираются следующим раундом. */
	uint64_t render_seq;
	/* K1 (D4): носитель скоупа панели. Выделяется при первом открытии,
	 * освобождается forma_scope_dispose когда панель закрыла скоуп (open -> false,
	 * remove, destroy), а не в конце кадра: запись живёт у оверлея, поэтому её
	 * адрес и состояние виджетов стабильны между кадрами одного открытия. */
	FormaScope scope;
	/* Tooltip-режим (forma_tooltip): панель прозрачна для ввода — подложка
	 * (id==0 BLOCKED-регион) не добавляется, traversal контента не
	 * регистрирует hit-регионы. Обычные overlay (popup) не выставляют. */
	bool non_interactive;
} FormaOverlay;

/* Отложенное освобождение userdata render-фазы: компонент уничтожен из
 * колбэка внутри forma_overlay_render, но before_begin/after_end/render
 * этой фазы ещё вызываются с тем же userdata. Выполняется в конце
 * forma_overlay_render (LIFO); остаток — в forma_overlay_destroy. */
typedef struct {
	void *object;
	void (*destructor)(void *);
} FormaOverlayDeferredFree;

/* WIN-18: узел overflow-цепочки deferred-free (аллокация через
 * forma_overlay_alloc_hook, штатный free при дропе). */
typedef struct FormaOverlayDeferredOverflow {
	struct FormaOverlayDeferredOverflow *next;
	FormaOverlayDeferredFree entry;
} FormaOverlayDeferredOverflow;

typedef struct {
	FormaOverlay *head;
	FormaOverlay *tail;
	FormaOverlayId next_id;
	bool rendering;
	FormaOverlayDeferredFree *deferred;
	size_t deferred_count;
	size_t deferred_capacity;
	/* OOM роста очереди: владение переносится в буфер без аллокации и
	 * доживает до ближайшего flush вместо потери объекта. */
	FormaOverlayDeferredFree deferred_spill[FORMA_OVERLAY_DEFERRED_SPILL_MAX];
	size_t deferred_spill_count;
	/* WIN-18/MEM-07: переполнение spill больше не теряет объект — записи
	 * уходят в grow-цепочку узлов (аллокация на запись). Только когда и она
	 * не может вырасти (каскадный OOM), объект теряется со signal:
	 * journal-запись OVERLAY_DEFERRED_DROPPED один раз на streak и
	 * суммарный счётчик deferred_drop_count. */
	FormaOverlayDeferredOverflow *deferred_overflow;
	size_t deferred_overflow_count;
	unsigned long long deferred_drop_count;
	bool deferred_drop_reported;
	/* P10: индексы. overlay_map — id -> FormaOverlay* (поиск set_open,
	 * is_open, get_resolved_bounds без прохода по списку). interest_map —
	 * anchor/area widget_id -> цепочка FormaOverlayInterest (capture_anchor
	 * O(интересам), а не O(все оверлеи) на каждый виджет кадра). open_head —
	 * компактный список открытых оверлеев в порядке создания для гейтинга. */
	FormaIdMap overlay_map;
	FormaIdMap interest_map;
	FormaOverlayInterest *interest_pool;
	FormaOverlay *open_head;
	size_t open_count;
	uint64_t order_counter;
	/* WIN-17: монотонный epoch раунда render-обхода (см. FormaOverlay.render_seq). */
	uint64_t render_epoch;
	/* Владелец-окно (обратный указатель, назначается при создании окна):
	 * мутации визуального состояния overlay (open/bounds/anchor/area/promote/
	 * remove) открывают traversal через центральный dirty-сигнал needs_render -
	 * в спутнике без метки popup не открылся бы до следующей мутации. */
	FormaWindow *window;
} FormaOverlayManager;

void forma_overlay_init(FormaOverlayManager *manager);
void forma_overlay_destroy(FormaOverlayManager *manager);
FormaOverlayId forma_overlay_add(FormaOverlayManager *manager, FormaObjectId owner_id, FormaOverlayBounds bounds, FormaOverlayRenderFn render, void *userdata);
/* Жив ли overlay с данным id: ненулевой overlay_id потребителя (popup) не
 * доказательство жизни — overlay собирается при destroy owner/anchor. */
bool forma_overlay_exists(const FormaOverlayManager *manager, FormaOverlayId id);
bool forma_overlay_remove(FormaOverlayManager *manager, FormaOverlayId id);
bool forma_overlay_set_open(FormaOverlayManager *manager, FormaOverlayId id, bool open);
bool forma_overlay_is_open(const FormaOverlayManager *manager, FormaOverlayId id);
bool forma_overlay_set_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds);
bool forma_overlay_set_anchor(FormaOverlayManager *manager, FormaOverlayId id, FormaObjectId anchor_id);
/* Область позиционирования: bounds виджета задают умное размещение панели
 * (флип у краёв, кламп, ужим размера). 0 — обычное поведение. */
bool forma_overlay_set_area(FormaOverlayManager *manager, FormaOverlayId id, FormaObjectId area_id);
bool forma_overlay_set_style_callbacks(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayStyleFn before_begin, FormaOverlayStyleFn after_end);
bool forma_overlay_set_flags(FormaOverlayManager *manager, FormaOverlayId id, unsigned flags);
/* Tooltip-режим панели: без подложки и без hit-регионов контента. */
bool forma_overlay_set_non_interactive(FormaOverlayManager *manager, FormaOverlayId id, bool value);
/* Переносит overlay в хвост списка рендера: рисуется последним (topmost).
 * Порядок order_seq (гейтинг) не меняется. */
bool forma_overlay_promote(FormaOverlayManager *manager, FormaOverlayId id);
bool forma_overlay_get_resolved_bounds(const FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds *bounds);
bool forma_overlay_pointer_blocked(const FormaWindow *window, float x, float y);
/*
 * Верхняя по порядку отрисовки (head->next) интерактивная панель, содержащая
 * точку, или NULL. Единый авторитет z-порядка для блокировки ввода,
 * widget-гейта и решения Forma об активации скоупа (K1/WP2d).
 */
const FormaOverlay *forma_overlay_topmost_at(const FormaWindow *window, float x, float y);
/* Есть ли интерактивная панель строго выше данной в списке отрисовки; false ⇒
 * панель — получатель ввода кадра (K1/WP2d). */
bool forma_overlay_has_interactive_above(const FormaWindow *window, FormaOverlayId id);
/* Есть ли в окне хотя бы одна интерактивная панель-кандидат: иначе получатель
 * ввода кадра — корневой скоуп, и он обязан открыться без ROM (K1/WP2d). */
bool forma_overlay_has_interactive_input(const FormaWindow *window);
/* Открыт ли overlay с данным owner_id (content-хост popup). */
bool forma_overlay_owner_open(const FormaOverlayManager *manager, FormaObjectId owner_id);
/* Порядок создания открытого overlay (0 — overlay неизвестен или закрыт). */
uint64_t forma_overlay_order_seq(const FormaOverlayManager *manager, FormaOverlayId id);
/* Самый верхний открытый overlay (максимум order_seq среди open_head). */
bool forma_overlay_is_topmost_open(const FormaOverlayManager *manager, FormaOverlayId id);
/*
 * Widget-aware вариант: точка внутри панели блокирует built-in
 * взаимодействия всех виджетов, кроме поддерева owner самой верхней
 * панели, содержащей точку (панель не блокирует собственный контент;
 * вложенные панели перекрывают нижние как в hit-test). Без панели
 * в точке возвращает false.
 */
bool forma_overlay_input_blocked_for(const FormaWindow *window, FormaObjectId widget_id, float x, float y);
void forma_overlay_capture_anchor(FormaOverlayManager *manager, FormaObjectId widget_id, FormaOverlayBounds bounds, bool visible);
/*
 * Универсальный fit панели в прямоугольник области (flip у края, кламп
 * внутрь, ужим размера): preferred.x/y — предпочтительный origin. Общий
 * механизм place_in_area (не-anchor путь) и tooltip (позиция у курсора
 * против границ окна).
 */
FormaOverlayBounds forma_overlay_place_in_rect(FormaOverlayBounds preferred, float width, float height, FormaOverlayBounds area);
/* Backfill границ anchor вне traversal: помечает anchor_seen, чтобы
 * render того же кадра не закрыл панель по !anchor_seen. */
bool forma_overlay_apply_anchor_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds);
/* Backfill границ области позиционирования (симметрично anchor). */
bool forma_overlay_apply_area_bounds(FormaOverlayManager *manager, FormaOverlayId id, FormaOverlayBounds bounds);
void forma_overlay_on_widget_destroy(FormaOverlayManager *manager, FormaObjectId widget_id);
void forma_overlay_render(FormaWindow *window, struct nk_context *nk);
/*
 * Общий render-хелпер content-поддерева overlay (popup, tooltip): layout
 * space канвас + forma_widget_visit_subtree по id. Popup дополнительно
 * управляет modal-щитом и фокусом; неинтерактивный tooltip окружает вызов
 * подавлением регистрации hit-регионов (window->suppress_hit_regions).
 */
void forma_overlay_render_content(FormaWindow *window, struct nk_context *nk, FormaObjectId content_id, float inset_x, float inset_y);
void forma_overlay_defer_free(FormaOverlayManager *manager, void *object, void (*destructor)(void *));
/* OOM-инъекция тестами: подмена realloc роста очереди deferred-free
 * (D12 - отказ расширения не должен терять объект; см. spill-буфер).
 * NULL означает штатный realloc. */
extern void *(*forma_overlay_alloc_hook)(void *ptr, size_t size);
#endif
