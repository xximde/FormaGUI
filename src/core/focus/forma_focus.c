#include <stdlib.h>

#include "core/focus/forma_focus_internal.h"

#include "core/components/popup/forma_popup_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Focus manager (0.9.1 §4). Единственный keyboard-фокус на окно в виде
 * identity; порядок Tab-обхода собирается на traversal кадра и валидируется
 * по дереву на каждый шаг навигации. Подробности инвариантов -
 * forma_focus_internal.h.
 */

void *(*forma_focus_order_alloc_hook)(void *ptr, size_t size) = NULL;

static FormaWidget *forma_focus_widget_by_id(FormaWindow *window, FormaObjectId id) {
	FormaNodeIndex node = forma_tree_find(&window->tree, id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, node);
}

static bool forma_focus_candidate_valid(FormaWindow *window, FormaObjectId id) {
	if (!id || !forma_window_widget_effectively_visible(window, id)) return false;
	FormaWidget *widget = forma_focus_widget_by_id(window, id);
	if (!widget || !widget->klass || !widget->klass->focusable || !forma_event_widget_enabled(widget)) return false;
	/* F1: виджет за открытой модалкой фокус не получает — ни через Tab,
	 * ни через programmatic set_focus, ни через Enter-активацию. */
	return forma_popup_focus_scope_allows(window, id);
}

void forma_focus_init(FormaFocusManager *focus) {
	if (!focus) return;
	focus->focus_id = 0;
	focus->edit_focus_id = 0;
	focus->edit_focus_prev = 0;
	focus->order = NULL;
	focus->order_count = 0;
	focus->order_capacity = 0;
	focus->order_oom = false;
}

void forma_focus_cleanup(FormaFocusManager *focus) {
	if (!focus) return;
	free(focus->order);
	forma_focus_init(focus);
}

void forma_focus_reset_frame(FormaWindow *window) {
	if (!window) return;
	window->focus.order_count = 0;
	window->focus.order_oom = false;
}

void forma_focus_begin_dispatch(FormaWindow *window) {
	if (!window) return;
	FormaFocusManager *focus = &window->focus;

	/* Click-to-focus adoption: активация edit Input кликом в кадре N
	 * переносит фокус в N+1. Только по смене edit_focus_id - постоянно
	 * активный Input не спорит с programmatic set_focus другого виджета
	 * (его unfocus деактивирует edit, и следующий клик в Input снова даст
	 * смену значения). */
	if (focus->edit_focus_id && focus->edit_focus_id != focus->edit_focus_prev) {
		if (forma_focus_candidate_valid(window, focus->edit_focus_id))
			focus->focus_id = focus->edit_focus_id;
	}
	focus->edit_focus_prev = focus->edit_focus_id;

	if (focus->focus_id && !forma_focus_candidate_valid(window, focus->focus_id))
		focus->focus_id = 0;
}

void forma_focus_order_append(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	FormaFocusManager *focus = &window->focus;
	if (focus->order_count == focus->order_capacity) {
		size_t capacity = focus->order_capacity ? focus->order_capacity * 2 : 16;
		if (capacity > (size_t)-1 / sizeof(*focus->order)) { focus->order_oom = true; return; }
		void *(*alloc_fn)(void *, size_t) = forma_focus_order_alloc_hook ? forma_focus_order_alloc_hook : realloc;
		FormaObjectId *grown = alloc_fn(focus->order, capacity * sizeof(*grown));
		if (!grown) {
			/* Порядок кадра неполный: Tab-навигация отключается до успешного
			 * кадра; фокус и interplay с Input не зависят от порядка. */
			focus->order_oom = true;
			return;
		}
		focus->order = grown;
		focus->order_capacity = capacity;
	}
	focus->order[focus->order_count++] = id;
}

bool forma_focus_is_focused(const FormaWindow *window, FormaObjectId id) {
	return window && id && window->focus.focus_id == id;
}

void forma_focus_set(FormaWindow *window, FormaObjectId id) {
	if (!window) return;
	window->focus.focus_id = id;
}

void forma_focus_clear(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	FormaFocusManager *focus = &window->focus;
	if (focus->focus_id == id) focus->focus_id = 0;
	/* Сброс фокуса отменяет и незавершённый click-to-focus adoption:
	 * edit-активность прошлого кадра не должна вернуть фокус виджету,
	 * который модальная панель, переработка или удаление только что
	 * покинули (иначе begin_dispatch следующего кадра вернёт его). */
	if (focus->edit_focus_id == id) focus->edit_focus_id = 0;
}

void forma_focus_advance(FormaWindow *window, bool backward) {
	if (!window) return;
	FormaFocusManager *focus = &window->focus;
	if (focus->order_oom) return;
	size_t count = focus->order_count;
	if (!count) return;

	size_t index = count;
	for (size_t i = 0; i < count; i++) {
		if (focus->order[i] == focus->focus_id) { index = i; break; }
	}

	if (index == count) {
		/* Фокуса нет либо он вне порядка кадра: крайние живые кандидаты. */
		for (size_t step = 0; step < count; step++) {
			size_t pos = backward ? count - 1 - step : step;
			if (forma_focus_candidate_valid(window, focus->order[pos])) {
				focus->focus_id = focus->order[pos];
				return;
			}
		}
		return;
	}

	for (size_t step = 1; step <= count; step++) {
		size_t pos = backward ? (index + count - (step % count)) % count : (index + step) % count;
		if (forma_focus_candidate_valid(window, focus->order[pos])) {
			focus->focus_id = focus->order[pos];
			return;
		}
	}
}

void forma_focus_edit_record(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	window->focus.edit_focus_id = id;
}

void forma_focus_edit_release(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	if (window->focus.edit_focus_id == id) window->focus.edit_focus_id = 0;
}

void forma_focus_on_widget_destroy(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	if (window->focus.focus_id == id) window->focus.focus_id = 0;
	if (window->focus.edit_focus_id == id) window->focus.edit_focus_id = 0;
}

FormaWidget *forma_focus_get_widget(FormaWindow *window) {
	if (!window || !window->focus.focus_id) return NULL;
	return forma_focus_widget_by_id(window, window->focus.focus_id);
}

FormaWidget *forma_focus_get_active_candidate(FormaWindow *window) {
	if (!window || !window->focus.focus_id) return NULL;
	if (!forma_focus_candidate_valid(window, window->focus.focus_id)) return NULL;
	return forma_focus_widget_by_id(window, window->focus.focus_id);
}
