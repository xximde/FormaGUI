#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_box.h>
#include <forma/forma_popup.h>
#include <forma/forma_widget.h>

#include "core/components/popup/forma_popup_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/events/forma_event_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#include "core/forma_internal.h"

/* Escape в payload KEY_DOWN - сырой SDL_Keycode (контракт forma_event.h);
 * SDLK_ESCAPE стабилен и не требует зависимости core от SDL-заголовков. */
#define FORMA_POPUP_KEY_ESCAPE 0x1Bu

static bool forma_popup_point_in_bounds(float x, float y, FormaOverlayBounds b) {
	return x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height;
}

/* Содержит ли поддерево content виджет с данным id (итеративный DFS). */
static bool forma_popup_subtree_contains(FormaWindow *window, FormaWidget *content, FormaObjectId id) {
	FormaTree *tree = &window->tree;
	FormaNodeIndex root = forma_tree_find(tree, forma_object_id(&content->object));
	if (root == FORMA_NODE_INVALID) return false;

	FormaNodeIndex node = root;
	while (node != FORMA_NODE_INVALID) {
		if (tree->nodes[node].widget && forma_object_id(&tree->nodes[node].widget->object) == id) return true;
		if (tree->nodes[node].first_child != FORMA_NODE_INVALID) {
			node = tree->nodes[node].first_child;
		} else {
			while (node != FORMA_NODE_INVALID && tree->nodes[node].next_sibling == FORMA_NODE_INVALID)
				node = tree->nodes[node].parent;
			if (node == FORMA_NODE_INVALID || node == root) return false;
			node = tree->nodes[node].next_sibling;
		}
	}
	return false;
}

/* Наблюдатель MOUSE_DOWN окна (Event Core observers): закрытие по клику
 * мимо панели. Наблюдатель видит и клики без цели (фон, BLOCKED-щит), что
 * подпискам уровня виджета недоступно. */static void forma_popup_window_mouse_down(FormaEvent *event, void *userdata) {
	FormaPopup *popup = (FormaPopup *)userdata;
	if (!popup->close_on_outside_click || !popup->overlay_id) return;
	if (!forma_popup_is_open(popup)) return;

	FormaWindow *window = popup->window;
	FormaOverlayBounds bounds;
	/* Панель без resolved bounds (первый кадр открытия) не закрывается:
	 * решать «клик мимо» без геометрии рано. */
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &bounds)) return;
	if (forma_popup_point_in_bounds(event->as.mouse_button.x, event->as.mouse_button.y, bounds)) return;

	forma_popup_close(popup);
	/* Клик, закрывший панель, не активирует built-in press виджета под ней. */
	event->default_prevented = true;
}

static void forma_popup_window_key_down(FormaEvent *event, void *userdata) {
	FormaPopup *popup = (FormaPopup *)userdata;
	if (!popup->close_on_escape || event->as.key.keycode != FORMA_POPUP_KEY_ESCAPE) return;
	if (!forma_popup_is_open(popup)) return;
	/* F3: Escape закрывает только самую верхнюю открытую панель — панель
	 * ниже верхней (даже подписанная на Escape) не реагирует: один
	 * Escape — одно закрытие обеспечивает topmost-проверка, а не
	 * остановка доставки. EVT-25 (variant C): закрытие отмечает событие
	 * default_prevented (built-in/native-потребление Escape гасится), а
	 * не handled — пользовательские подписчики получают событие. */
	if (!forma_overlay_is_topmost_open(&popup->window->overlays, popup->overlay_id)) return;
	forma_popup_close(popup);
	event->default_prevented = true;
}

static void forma_popup_style_before_begin(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window;
	FormaPopup *popup = (FormaPopup *)userdata;
	/* Панель обязана совпадать с bounds: padding/border окна сдвинули бы
	 * контент-регион относительно hit-региона подложки и resolved bounds. */
	(void)nk_style_push_vec2(nk, &nk->style.window.padding, nk_vec2(0.0f, 0.0f));
	(void)nk_style_push_float(nk, &nk->style.window.border, 0.0f);
	if (popup->background_set)
		(void)nk_style_push_style_item(nk, &nk->style.window.fixed_background, nk_style_item_color(forma_nuklear_color(popup->background)));
	if (popup->rounding_set)
		(void)nk_style_push_float(nk, &nk->style.window.rounding, popup->rounding);
}

static void forma_popup_style_after_end(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window;
	FormaPopup *popup = (FormaPopup *)userdata;
	if (popup->rounding_set) nk_style_pop_float(nk);
	if (popup->background_set) nk_style_pop_style_item(nk);
	nk_style_pop_float(nk);
	nk_style_pop_vec2(nk);
}

/* Живой content по content_id: единственный авторитетный способ получить
 * виджет — поле-указатель в структуре отсутствует намеренно (S01). */
static FormaWidget *forma_popup_resolve_content(FormaPopup *popup) {
	if (!popup || !popup->window) return NULL;
	FormaNodeIndex node = forma_tree_find(&popup->window->tree, popup->content_id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&popup->window->tree, node);
}

void forma_popup_render(FormaWindow *window, struct nk_context *nk, void *userdata) {
	FormaPopup *popup = (FormaPopup *)userdata;
	if (!popup || !popup->window) return;
	FormaWidget *content = forma_popup_resolve_content(popup);
	if (!content) return;

	/* Модальный щит: fullscreen id==0 регион добавляется после регионов
	 * основного traversal и до регионов контента - клики/hover/wheel вне
	 * контента получают FORMA_HIT_TEST_BLOCKED. Порядок фокуса ограничивается
	 * контентом: порядок основного traversal сбрасывается до traversal
	 * панели. */
	if (popup->modal) {
		float width = 0.0f, height = 0.0f;
		(void)forma_platform_window_logical_size(window->platform, &width, &height);
		(void)forma_window_add_hit_region(window, 0.0f, 0.0f, width, height, false, 0);
		/* WIN-26: сброс через канонический forma_focus_reset_frame (один
		 * владелец состояния порядка), а не прямая мутация поля - снимается
		 * и order_oom флажок. */
		forma_focus_reset_frame(window);
	}

	forma_overlay_render_content(window, nk, popup->content_id, 0.0f, 0.0f);
}

/* Unlink из реестра окна; идемпотентен: popup вне реестра — no-op. Нужен
 * failure-путям forma_popup_create: реестр линкуется до первого действия,
 * которое может отказаться, и освобождение записи без unlink оставляет
 * висячий указатель в popups_head. */
static void forma_popup_registry_unlink(FormaWindow *window, FormaPopup *popup) {
	FormaPopup **link = &window->popups_head;
	while (*link && *link != popup) link = &(*link)->next_popup;
	if (*link) *link = popup->next_popup;
	popup->next_popup = NULL;
}

/* СОНУС D05: overlay собирается при destroy owner/anchor (collect) —
 * ненулевой overlay_id сам по себе не доказательство жизни. Устаревший id
 * сбрасывается: следующий open пересоздаёт overlay, close/is_open/observers
 * корректно считают панель закрытой. */
static void forma_popup_overlay_validate(FormaPopup *popup) {
	if (!popup || !popup->window || !popup->overlay_id) return;
	if (forma_overlay_exists(&popup->window->overlays, popup->overlay_id)) return;
	popup->overlay_id = 0;
}

/* Создаёт overlay с текущими bounds и привязками. overlay_id становится
 * ненулевым и живёт до forma_popup_destroy. */
static bool forma_popup_ensure_overlay(FormaPopup *popup) {
	if (popup->overlay_id) return true;
	FormaWindow *window = popup->window;
	/* Живость content проверяется по id: хост мог быть удалён пользователем
	 * до первого открытия, указателя на него у popup больше нет. */
	if (forma_tree_find(&window->tree, popup->content_id) == FORMA_NODE_INVALID) return false;
	FormaOverlayId id = forma_overlay_add(&window->overlays,
		popup->content_id,
		(FormaOverlayBounds){popup->bounds_x, popup->bounds_y, popup->bounds_width, popup->bounds_height},
		forma_popup_render, popup);
	if (!id) return false;
	popup->overlay_id = id;
	(void)forma_overlay_set_flags(&popup->window->overlays, id,
		FORMA_SCOPE_BORDER | FORMA_SCOPE_NO_STRIP | FORMA_SCOPE_CHROME_SELF);
	(void)forma_overlay_set_style_callbacks(&popup->window->overlays, id,
		forma_popup_style_before_begin, forma_popup_style_after_end);
	return true;
}

FormaPopup *forma_popup_create(FormaWindow *window, const FormaPopupConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;

	FormaPopup *popup = calloc(1, sizeof(*popup));
	if (!popup) return NULL;
	/* Р-4: идентичность панели; насыщение счётчика id отклоняет создание. */
	if (!forma_object_init(&popup->object)) {
		free(popup);
		return NULL;
	}
	popup->window = window;
	/* Реестр линкуется до всего, что может вызвать destroy на failure-пути:
	 * unlink идемпотентен. */
	popup->next_popup = window->popups_head;
	window->popups_head = popup;

	/* Контент-хост: вертикальный Box FILLxFILL внутри панели popup;
	 * отдельный корень леса, основной traversal его не достигает.
	 * Scrollable: ужатая площадью позиционирования панель делает
	 * переполневший контент доступным прокруткой (FormaScrollState). */
	FormaWidget *content = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size = {.width = forma_size_fill(), .height = forma_size_fill()},
		.background = config && forma_color_is_set(config->background) ? config->background : forma_color_rgb(0, 0, 0),
		.rounding = config && forma_rounding_is_set(config->rounding) ? config->rounding : forma_rounding(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!content) {
		forma_popup_registry_unlink(window, popup);
		free(popup);
		return NULL;
	}
	popup->content_id = forma_object_id(&content->object);

	if (forma_tree_attach(&window->tree, content, FORMA_NODE_INVALID) == FORMA_NODE_INVALID) {
		(void)forma_widget_destroy_unchecked(content);
		forma_popup_registry_unlink(window, popup);
		free(popup);
		return NULL;
	}

	popup->modal = config && forma_bool_is_set(config->modal) && config->modal.value;
	popup->close_on_outside_click = config && forma_bool_is_set(config->close_on_outside_click) && config->close_on_outside_click.value;
	popup->close_on_escape = config && forma_bool_is_set(config->close_on_escape) && config->close_on_escape.value;
	popup->background_set = true;
	popup->background = config && forma_color_is_set(config->background) ? config->background : forma_color_rgb(38, 38, 38);
	popup->rounding_set = true;
	popup->rounding = config && forma_rounding_is_set(config->rounding) ? config->rounding.value : 0.0f;

	if (!forma_event_core_observer_add(window, FORMA_EVENT_MOUSE_DOWN, forma_popup_window_mouse_down, popup) ||
		!(popup->key_sub = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_popup_window_key_down, popup))) {
		forma_popup_destroy(popup);
		return NULL;
	}
	return popup;
}

FormaWidget *forma_popup_get_content(const FormaPopup *popup) {
	FORMA_THREAD_REJECT(NULL);
	if (!popup || !popup->window) return NULL;
	FormaNodeIndex node = forma_tree_find(&popup->window->tree, popup->content_id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&popup->window->tree, node);
}

/*
 * Р-4: Identity API панели. Идентичность живёт в ядре (FormaObject.id),
 * назначается при создании, не переиспользуется; открытие/закрытие панели её
 * не меняет. NULL popup возвращает 0.
 */
FORMA_API FormaObjectId forma_popup_get_id(const FormaPopup *popup) {
	FORMA_THREAD_REJECT(0);
	if (!popup) return 0;
	return forma_object_id(&popup->object);
}

/*
 * Р-4: разрешает идентификатор панели в живую панель этого Window. Реестр
 * панелей — per-window (popups_head): дескриптор панели имеет смысл в
 * области окна, как forma_widget_resolve для виджетов. Возвращает NULL,
 * если id равен 0, window равен NULL либо панель с таким идентификатором
 * не жива в этом окне (уничтожена или создана в другом окне). После
 * forma_popup_destroy идентификатор перестаёт разрешаться; новая панель
 * получает собственный идентификатор. Возвращаемый указатель подчиняется
 * обычным правилам времени жизни панели.
 */
FORMA_API FormaPopup *forma_popup_resolve(FormaWindow *window, FormaObjectId id) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !id) return NULL;
	for (FormaPopup *popup = window->popups_head; popup; popup = popup->next_popup) {
		if (forma_object_id(&popup->object) == id) return popup;
	}
	return NULL;
}

bool forma_popup_set_bounds(FormaPopup *popup, float x, float y, float width, float height) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window) return false;
	if (!isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height) || width <= 0.0f || height <= 0.0f) return false;
	forma_popup_overlay_validate(popup);

	popup->bounds_x = x;
	popup->bounds_y = y;
	popup->bounds_width = width;
	popup->bounds_height = height;
	popup->bounds_set = true;

	if (popup->overlay_id)
		return forma_overlay_set_bounds(&popup->window->overlays, popup->overlay_id,
			(FormaOverlayBounds){x, y, width, height});
	return true;
}

/* Синхронизация anchor в overlay: установка id + заливка границ anchor
 * из последнего traversal. Заливка обязательна при открытии из on_click
 * во время traversal: захват этого anchor уже прошёл (раньше dispatch
 * колбэка), и без anchor_seen render панели того же кадра закрыл бы её
 * по !anchor_seen. forma_widget_get_bounds валидирует свежесть границ по
 * layout-кадрам и видимость anchor (невидимый anchor не заливается и
 * закрывает панель как обычно). */
static bool forma_popup_sync_anchor(FormaPopup *popup) {
	if (!popup->anchor_id || !popup->overlay_id) return true;
	FormaWindow *window = popup->window;
	if (!forma_overlay_set_anchor(&window->overlays, popup->overlay_id, popup->anchor_id)) return false;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, popup->anchor_id);
	FormaWidget *anchor = node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(tree, node);
	FormaRect bounds;
	if (anchor && forma_widget_get_bounds(anchor, &bounds))
		(void)forma_overlay_apply_anchor_bounds(&window->overlays, popup->overlay_id,
			(FormaOverlayBounds){bounds.x, bounds.y, bounds.width, bounds.height});
	return true;
}

bool forma_popup_set_anchor(FormaPopup *popup, const FormaWidget *anchor) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window) return false;
	forma_popup_overlay_validate(popup);
	if (!anchor) {
		/* Контракт заголовка: anchor = NULL отвязывает (SONUS D15). */
		popup->anchor_id = 0;
		if (popup->overlay_id)
			return forma_overlay_set_anchor(&popup->window->overlays, popup->overlay_id, 0);
		return true;
	}
	if (anchor->window != popup->window) return false;
	popup->anchor_id = forma_object_id(&anchor->object);
	return forma_popup_sync_anchor(popup);
}

bool forma_popup_clear_anchor(FormaPopup *popup) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window) return false;
	forma_popup_overlay_validate(popup);
	popup->anchor_id = 0;
	if (popup->overlay_id)
		return forma_overlay_set_anchor(&popup->window->overlays, popup->overlay_id, 0);
	return true;
}

/* Синхронизация области позиционирования в overlay: симметрично anchor —
 * установка id + заливка границ области из последнего traversal (открытие
 * из on_click во время traversal: захват этой области уже прошёл, без
 * area_seen render панели того же кадра закрыл бы её по !area_seen).
 * forma_widget_get_bounds валидирует свежесть границ и видимость области
 * (невидимая область не заливается и закрывает панель как обычно). */
static bool forma_popup_sync_area(FormaPopup *popup) {
	if (!popup->area_id || !popup->overlay_id) return true;
	FormaWindow *window = popup->window;
	if (!forma_overlay_set_area(&window->overlays, popup->overlay_id, popup->area_id)) return false;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, popup->area_id);
	FormaWidget *area = node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(tree, node);
	FormaRect bounds;
	if (area && forma_widget_get_bounds(area, &bounds))
		(void)forma_overlay_apply_area_bounds(&window->overlays, popup->overlay_id,
			(FormaOverlayBounds){bounds.x, bounds.y, bounds.width, bounds.height});
	return true;
}

bool forma_popup_set_placement_area(FormaPopup *popup, const FormaWidget *area) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window) return false;
	forma_popup_overlay_validate(popup);
	if (area && area->window != popup->window) return false;
	popup->area_id = area ? forma_object_id(&area->object) : 0;
	if (!popup->area_id && popup->overlay_id)
		return forma_overlay_set_area(&popup->window->overlays, popup->overlay_id, 0);
	return forma_popup_sync_area(popup);
}

static bool forma_popup_open_impl(FormaPopup *popup);

bool forma_popup_open(FormaPopup *popup) {
	FORMA_THREAD_REJECT(false);
	/* Op-контекст до impl, восстановление в единственной точке выхода:
	 * ранние возвраты impl не оставляют ambient. */
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	bool result = forma_popup_open_impl(popup);
	forma_diag_op_ctx_restore(saved_op);
	return result;
}

/* Шаги операции независимы (rollback в forma_popup_open нет — Phase 0):
 * каждый шаг при отказе пишет свою терминальную ERROR-запись. */
static bool forma_popup_open_impl(FormaPopup *popup) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_POPUP,
		FORMA_DIAG_REASON_POPUP_OPEN_BEGIN, 0, 0);
	if (!popup || !popup->window || !popup->bounds_set) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_POPUP_INVALID_ARGS, 0, 0);
		return false;
	}
	forma_popup_overlay_validate(popup);
	if (!forma_popup_ensure_overlay(popup)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED, popup->content_id, 0);
		return false;
	}

	FormaWindow *window = popup->window;
	if (!forma_popup_sync_anchor(popup)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED, popup->content_id, 0);
		return false;
	}
	if (!forma_popup_sync_area(popup)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED, popup->content_id, 0);
		return false;
	}

	/* Фокус до открытия запоминается для восстановления при close
	 * (F1); повторный open уже открытой панели его не перетирает. */
	if (!forma_popup_is_open(popup)) popup->restore_focus_id = window->focus.focus_id;

	/* Модальный popup: фокус вне контента покидает окно; порядок Tab
	 * пересобирается рендером панели этого кадра.
	 * WIN-26: прямого сброса window->focus.order_count здесь больше нет -
	 * мутация общего состояния из не-render фазы дублировала сброс
	 * forma_popup_render и создавала окно, в котором порядок пуст без
	 * пересборки. До ближайшего overlay-прохода Tab-кандидаты за модалкой
	 * отсекаются forma_focus_candidate_valid (popup scope), так что
	 * arbitration не меняется. */
	if (popup->modal) {
		FormaWidget *content = forma_popup_resolve_content(popup);
		FormaObjectId focused = window->focus.focus_id;
		if (content && focused && !forma_popup_subtree_contains(window, content, focused))
			forma_focus_clear(window, focused);
	}

	if (!forma_overlay_set_open(&window->overlays, popup->overlay_id, true)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_POPUP,
			FORMA_DIAG_REASON_POPUP_OPEN_FAILED, popup->content_id, 0);
		return false;
	}
	return true;
}

bool forma_popup_open_at(FormaPopup *popup, float x, float y) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window || !popup->bounds_set) return false;
	if (!isfinite(x) || !isfinite(y)) return false;
	/* Контекст-меню у курсора не должно вылезать за окно: origin клампится
	 * в логические границы окна (панель шире/выше окна прижимается к 0).
	 * Координаты события и logical size - одно пространство, scale учтён.
	 * С областью позиционирования кламп не нужен: placement умещает панель
	 * в границы области-виджета (forma_overlay_place_in_area). */
	if (!popup->area_id) {
		float window_width = 0.0f, window_height = 0.0f;
		if (forma_platform_window_logical_size(popup->window->platform, &window_width, &window_height)) {
			if (x + popup->bounds_width > window_width) x = window_width - popup->bounds_width;
			if (y + popup->bounds_height > window_height) y = window_height - popup->bounds_height;
			if (x < 0.0f) x = 0.0f;
			if (y < 0.0f) y = 0.0f;
		}
	}
	if (!forma_popup_set_bounds(popup, x, y, popup->bounds_width, popup->bounds_height)) return false;
	return forma_popup_open(popup);
}

/* F1: восстановление фокуса при закрытии. Фокус, застрявший в content
 * (виджеты content уходят из effective visibility вместе с overlay), либо
 * любой фокус модального popup заменяется на фокус до открытия; невалидный
 * restore-кандидат сбрасывает фокус в 0. */
static void forma_popup_restore_focus(FormaPopup *popup) {
	FormaWindow *window = popup->window;
	FormaObjectId focused = window->focus.focus_id;
	FormaWidget *content = forma_popup_resolve_content(popup);
	bool stranded = focused && content && forma_popup_subtree_contains(window, content, focused);
	if (!stranded && !popup->modal) return;
	FormaObjectId restore = popup->restore_focus_id;
	popup->restore_focus_id = 0;
	if (focused) forma_focus_clear(window, focused);
	if (!restore || restore == focused) return;
	if (!forma_window_widget_effectively_visible(window, restore)) return;
	FormaNodeIndex node = forma_tree_find(&window->tree, restore);
	FormaWidget *widget = node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, node);
	if (!widget || !widget->klass || !widget->klass->focusable || !forma_event_widget_enabled(widget)) return;
	if (!forma_popup_focus_scope_allows(window, restore)) return;
	forma_focus_set(window, restore);
}

bool forma_popup_close(FormaPopup *popup) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window) return false;
	forma_popup_overlay_validate(popup);
	if (!popup->overlay_id) return false;
	bool was_open = forma_overlay_is_open(&popup->window->overlays, popup->overlay_id);
	if (!forma_overlay_set_open(&popup->window->overlays, popup->overlay_id, false)) return false;
	if (was_open) forma_popup_restore_focus(popup);
	return true;
}

bool forma_popup_is_open(const FormaPopup *popup) {
	FORMA_THREAD_REJECT(false);
	if (!popup || !popup->window || !popup->overlay_id) return false;
	return forma_overlay_is_open(&popup->window->overlays, popup->overlay_id);
}

bool forma_popup_set_close_on_outside_click(FormaPopup *popup, bool value) {
	FORMA_THREAD_REJECT(false);
	if (!popup) return false;
	popup->close_on_outside_click = value;
	return true;
}

bool forma_popup_set_close_on_escape(FormaPopup *popup, bool value) {
	FORMA_THREAD_REJECT(false);
	if (!popup) return false;
	popup->close_on_escape = value;
	return true;
}

bool forma_popup_focus_scope_allows(FormaWindow *window, FormaObjectId target_id) {
	if (!window || !target_id) return true;
	FormaPopup *topmost_modal = NULL;
	uint64_t topmost_modal_seq = 0;
	for (FormaPopup *popup = window->popups_head; popup; popup = popup->next_popup) {
		if (!popup->modal || !popup->overlay_id || !forma_popup_is_open(popup)) continue;
		uint64_t seq = forma_overlay_order_seq(&window->overlays, popup->overlay_id);
		if (!topmost_modal || seq > topmost_modal_seq) {
			topmost_modal = popup;
			topmost_modal_seq = seq;
		}
	}
	if (!topmost_modal) return true;
	FormaWidget *content = forma_popup_resolve_content(topmost_modal);
	if (content && forma_popup_subtree_contains(window, content, target_id)) return true;
	/* Popup'ы поверх верхней модалки (созданы позже неё): их content —
	 * отдельный корень леса, в поддерево модалки не входит. */
	for (FormaPopup *popup = window->popups_head; popup; popup = popup->next_popup) {
		if (popup == topmost_modal || !popup->overlay_id || !forma_popup_is_open(popup)) continue;
		if (forma_overlay_order_seq(&window->overlays, popup->overlay_id) <= topmost_modal_seq) continue;
		FormaWidget *popup_content = forma_popup_resolve_content(popup);
		if (popup_content && forma_popup_subtree_contains(window, popup_content, target_id)) return true;
	}
	return false;
}

bool forma_popup_destroy(FormaPopup *popup) {
	FORMA_THREAD_REJECT(false);
	if (!popup) return false;

	FormaWindow *window = popup->window;
	if (window) {
		/* Unlink из реестра окна до любых deferred-путей: реестр не держит
		 * висячих указателей. */
		forma_popup_registry_unlink(window, popup);

		if (popup->overlay_id && forma_popup_is_open(popup)) forma_popup_restore_focus(popup);
		forma_event_core_observer_remove(window, forma_popup_window_mouse_down, popup);
		if (popup->key_sub) (void)forma_window_off(window, popup->key_sub);
		if (popup->overlay_id) (void)forma_overlay_remove(&window->overlays, popup->overlay_id);
		FormaNodeIndex node = forma_tree_find(&window->tree, popup->content_id);
		if (node != FORMA_NODE_INVALID) (void)forma_tree_remove(&window->tree, node);
		/* Иначе хоста в дереве нет: либо уже удалён пользователем публичным
		 * forma_widget_delete (remove_now освободил виджет, повторное destroy
		 * недопустимо), либо не создан (failure-путь create чистит сам). */
		if (popup->overlay_id && window->overlays.rendering) {
			/* Destroy из колбэка ребёнка во время render-фазы: после текущего
			 * render ещё выполняются forma_scope_close/after_end с popup как userdata
			 * (forma_overlay_render зовёт after_end без проверки pending_remove). Финализация
			 * откладывается до конца forma_overlay_render. */
			forma_overlay_defer_free(&window->overlays, popup, free);
			return true;
		}
	}
	free(popup);
	return true;
}
