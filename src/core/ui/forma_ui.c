#include <forma/forma_ui.h>

#include "core/forma_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Walker декларативных описаний. Рекурсивно применяет FormaUINode к
 * реальному дереву окна строго через публичный API (конструкторы виджетов,
 * forma_widget_add, forma_widget_on, node-setters) — отдельной материализации
 * или второй копии дерева нет. Откат построенного: forma_widget_delete
 * поддерева; заполненные .out очищаются обходом статических дескрипторов,
 * поэтому walker вообще не аллоцирует память.
 *
 * S07: сессия сборки. Каждый публичный вход (build/add/popup) держит tree
 * mutation scope: tree-мутации компонент-колбэков (delete/reparent/detach
 * пути сборки, forma_window_destroy) откладываются до конца сессии, поэтому
 * walker не держит висячих указателей. После каждого компонент-колбэка
 * parent ревалидируется по ID (pending-delete или исчезновение — отказ
 * сборки). Вложенные сборки продолжают общий бюджет window->ui_build_depth,
 * поэтому рекурсивная компонента упирается в FORMA_UI_MAX_DEPTH, а повторный
 * forma_ui_build подменой root в активной сессии отклоняется.
 */

/* Ревалидация parent после компонент-колбэка / перед следующим ребёнком:
 * жив, не pending-delete (включая ancestors), окно не в teardown. */
static bool forma_ui_parent_valid(FormaWindow *window, const FormaWidget *parent) {
	if (window->destroy_pending) return false;
	FormaNodeIndex node = forma_tree_find(&window->tree, forma_object_id(&parent->object));
	return node != FORMA_NODE_INVALID && !forma_tree_is_pending_delete(&window->tree, node);
}

static FormaUIResult forma_ui_fail(FormaUIKind kind, uint32_t depth, uint32_t child_index, FormaUIError error) {
	return (FormaUIResult){.error = error, .kind = kind, .depth = depth, .child_index = child_index, .root = NULL};
}

static FormaUIResult forma_ui_pass(void) {
	return (FormaUIResult){.error = FORMA_UI_OK};
}

/* Материализует один дочерний узел под parent (прототип: применяется внутри
 * forma_ui_apply_node для детей). */
static FormaUIResult forma_ui_child(FormaWindow *window, const FormaUINode *node, FormaWidget *parent, uint32_t depth, uint32_t child_index);

static bool forma_ui_kind_valid(FormaUIKind kind) {
	switch (kind) {
		case FORMA_UI_BOX:
		case FORMA_UI_FLOAT:
		case FORMA_UI_LABEL:
		case FORMA_UI_BUTTON:
		case FORMA_UI_INPUT:
		case FORMA_UI_CHECKBOX:
		case FORMA_UI_SWITCH:
		case FORMA_UI_SLIDER:
		case FORMA_UI_SPINNER:
		case FORMA_UI_PROGRESS:
		case FORMA_UI_IMAGE:
		case FORMA_UI_SEPARATOR:
		case FORMA_UI_RECYCLER:
		case FORMA_UI_COMPONENT: return true;
		default: return false;
	}
}

static bool forma_ui_config_present(const FormaUINode *node) {
	switch (node->kind) {
		case FORMA_UI_BOX: return node->box != NULL;
		case FORMA_UI_FLOAT: return node->fbox != NULL;
		case FORMA_UI_LABEL: return node->label != NULL;
		case FORMA_UI_BUTTON: return node->button != NULL;
		case FORMA_UI_INPUT: return node->input != NULL;
		case FORMA_UI_CHECKBOX: return node->checkbox != NULL;
		case FORMA_UI_SWITCH: return node->switch_cfg != NULL;
		case FORMA_UI_SLIDER: return node->slider != NULL;
		case FORMA_UI_SPINNER: return node->spinner != NULL;
		case FORMA_UI_PROGRESS: return node->progress != NULL;
		case FORMA_UI_IMAGE: return node->image != NULL;
		case FORMA_UI_SEPARATOR: return node->separator != NULL;
		case FORMA_UI_RECYCLER: return node->recycler != NULL;
		case FORMA_UI_COMPONENT: return node->component != NULL && node->component->build != NULL;
		default: return false;
	}
}

static FormaWidget *forma_ui_create(FormaWindow *window, const FormaUINode *node) {
	switch (node->kind) {
		case FORMA_UI_BOX: return forma_box_create(window, node->box);
		case FORMA_UI_FLOAT: return forma_float_create(window, node->fbox);
		case FORMA_UI_LABEL: return forma_label_create(window, node->label);
		case FORMA_UI_BUTTON: return forma_button_create(window, node->button);
		case FORMA_UI_INPUT: return forma_input_create(window, node->input);
		case FORMA_UI_CHECKBOX: return forma_checkbox_create(window, node->checkbox);
		case FORMA_UI_SWITCH: return forma_switch_create(window, node->switch_cfg);
		case FORMA_UI_SLIDER: return forma_slider_create(window, node->slider);
		case FORMA_UI_SPINNER: return forma_spinner_create(window, node->spinner);
		case FORMA_UI_PROGRESS: return forma_progress_create(window, node->progress);
		case FORMA_UI_IMAGE: return forma_image_create(window, node->image);
		case FORMA_UI_SEPARATOR: return forma_separator_create(window, node->separator);
		case FORMA_UI_RECYCLER: return forma_recycler_create(window, node->recycler);
		default: return NULL;
	}
}

/* Удаляет widget, созданный этим вызовом walker'а: прикреплённый — через
 * forma_widget_delete (уводит subtree), неприкреплённый — forma_widget_destroy. */
static void forma_ui_discard(FormaWidget *widget) {
	if (!widget) return;
	if (!forma_widget_delete(widget)) (void)forma_widget_destroy(widget);
}

/* Очищает заполненные .out статического дерева дескрипторов. Глубина
 * ограничена FORMA_UI_MAX_DEPTH: глубже cap узлы не создавались и их .out
 * не заполнялись. */
static void forma_ui_clear_out(const FormaUINode *node, uint32_t depth) {
	if (!node || depth >= FORMA_UI_MAX_DEPTH) return;
	if (node->out) *node->out = NULL;
	if (!node->children) return;
	for (size_t i = 0; i < node->children->count; i++)
		forma_ui_clear_out(node->children->items[i], depth + 1);
}

static bool forma_ui_register_events(FormaWidget *widget, const FormaUIEvents *events) {
	if (events->on_move && !forma_widget_on(widget, FORMA_EVENT_MOUSE_MOVE, events->on_move, events->userdata)) return false;
	if (events->on_down && !forma_widget_on(widget, FORMA_EVENT_MOUSE_DOWN, events->on_down, events->userdata)) return false;
	if (events->on_up && !forma_widget_on(widget, FORMA_EVENT_MOUSE_UP, events->on_up, events->userdata)) return false;
	if (events->on_double_click && !forma_widget_on(widget, FORMA_EVENT_MOUSE_DOUBLE_CLICK, events->on_double_click, events->userdata)) return false;
	if (events->on_wheel && !forma_widget_on(widget, FORMA_EVENT_MOUSE_WHEEL, events->on_wheel, events->userdata)) return false;
	if (events->on_enter && !forma_widget_on(widget, FORMA_EVENT_MOUSE_ENTER, events->on_enter, events->userdata)) return false;
	if (events->on_leave && !forma_widget_on(widget, FORMA_EVENT_MOUSE_LEAVE, events->on_leave, events->userdata)) return false;
	if (events->on_drag_start && !forma_widget_on(widget, FORMA_EVENT_DRAG_START, events->on_drag_start, events->userdata)) return false;
	if (events->on_drag_move && !forma_widget_on(widget, FORMA_EVENT_DRAG_MOVE, events->on_drag_move, events->userdata)) return false;
	if (events->on_drag_end && !forma_widget_on(widget, FORMA_EVENT_DRAG_END, events->on_drag_end, events->userdata)) return false;
	return true;
}

/* Свойства узла поверх уже созданного виджета, затем .out и дети. */
static FormaUIResult forma_ui_apply_node(FormaWindow *window, const FormaUINode *node, FormaWidget *widget, uint32_t depth, uint32_t child_index) {
	if ((forma_pos_is_set(node->pos_x) || forma_pos_is_set(node->pos_y)) &&
		!forma_widget_set_position(widget, node->pos_x, node->pos_y))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (node->weight != 0.0f && !forma_widget_set_weight(widget, node->weight))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (node->margin != 0.0f && !forma_widget_set_margin(widget, node->margin))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (node->font && !forma_widget_set_font(widget, node->font))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (node->events && !forma_ui_register_events(widget, node->events))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_EVENT);
	if (node->out) *node->out = widget;

	if (!node->children) return forma_ui_pass();
	for (size_t i = 0; i < node->children->count; i++) {
		FormaUIResult result = forma_ui_child(window, node->children->items[i], widget, depth + 1, (uint32_t)i);
		if (!forma_ui_ok(result)) return result;
	}
	return forma_ui_pass();
}

/* Материализует один дочерний узел под parent. */
static FormaUIResult forma_ui_child(FormaWindow *window, const FormaUINode *node, FormaWidget *parent, uint32_t depth, uint32_t child_index) {
	if (!node) return forma_ui_fail(FORMA_UI_NONE, depth, child_index, FORMA_UI_ERR_NULL);
	if (depth >= FORMA_UI_MAX_DEPTH) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_DEPTH);
	if (!forma_ui_kind_valid(node->kind)) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_KIND);

	if (node->kind == FORMA_UI_COMPONENT) {
		if (!forma_ui_config_present(node))
			return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, FORMA_UI_ERR_CONFIG_MISSING);
		/* S07: вложенная сборка продолжают общий бюджет рекурсии; tree-мутации
		 * колбэка отложены scope'ом сессии. */
		window->ui_build_depth++;
		FormaUIResult nested = node->component->build(parent, node->component->userdata);
		window->ui_build_depth--;
		if (!forma_ui_ok(nested)) return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, FORMA_UI_ERR_COMPONENT);
		if (!forma_ui_parent_valid(window, parent))
			return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, FORMA_UI_ERR_COMPONENT);
		return forma_ui_pass();
	}

	if (!forma_ui_config_present(node)) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_CONFIG_MISSING);
	/* S07: предыдущий сосед-компонента мог удалить родителя (отложено до
	 * конца сессии) — дальнейшие дети под него не добавляются. */
	if (!forma_ui_parent_valid(window, parent))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_ADD);

	FormaWidget *widget = forma_ui_create(window, node);
	if (!widget) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_CREATE);
	if (!forma_widget_add(parent, widget)) {
		(void)forma_widget_destroy(widget);
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_ADD);
	}

	FormaUIResult result = forma_ui_apply_node(window, node, widget, depth, child_index);
	if (!forma_ui_ok(result)) {
		forma_ui_discard(widget);
		return result;
	}
	return (FormaUIResult){.error = FORMA_UI_OK, .root = widget};
}

FormaUIResult forma_ui_build(FormaWindow *window, const FormaUINode *root) {
	FORMA_THREAD_REJECT(forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_THREAD));
	if (!window || !root) return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	if (root->kind != FORMA_UI_BOX && root->kind != FORMA_UI_FLOAT)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_KIND);
	if (window->render_depth || window->destroy_pending)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	/* S07: подмена root внутри активной сессии сборки отклоняется. */
	if (window->ui_build_depth)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	if (!forma_ui_config_present(root)) return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_CONFIG_MISSING);

	FormaWidget *root_widget = forma_ui_create(window, root);
	if (!root_widget) return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_CREATE);
	if (!forma_window_set_root(window, root_widget)) {
		(void)forma_widget_destroy(root_widget);
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	}

	/* Id корня захватывается до сессии: колбэки компонент могут удалить
	 * корень, а scope_end закоммитит удаление и освободит виджет. */
	FormaObjectId root_id = forma_object_id(&root_widget->object);
	window->ui_build_depth = 1;
	forma_tree_mutation_scope_begin(&window->tree);
	FormaUIResult result = forma_ui_apply_node(window, root, root_widget, 0, 0);
	bool failed = !forma_ui_ok(result) || !forma_ui_parent_valid(window, root_widget);
	forma_tree_mutation_scope_end(&window->tree);
	window->ui_build_depth = 0;

	if (failed) {
		/* scope_end закоммитил отложенные мутации колбэков; откат root идёт
		 * вне scope — forma_window_set_root отклоняет вызовы внутри него.
		 * Корень, удалённый в ходе сессии, уже освобождён коммитом: откат
		 * по captured id, без разыменования виджета. */
		if (forma_tree_find(&window->tree, root_id) != FORMA_NODE_INVALID)
			(void)forma_widget_delete(root_widget);
		(void)forma_window_set_root(window, NULL);
		forma_ui_clear_out(root, 0);
		result.root = NULL;
		if (forma_ui_ok(result)) result = forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_COMPONENT);
		return result;
	}
	return (FormaUIResult){.error = FORMA_UI_OK, .kind = FORMA_UI_NONE, .root = root_widget};
}

FormaUIResult forma_ui_add(FormaWidget *parent, const FormaUINode *node) {
	FORMA_THREAD_REJECT(forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_THREAD));
	if (!parent || !node || !parent->window) return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	FormaWindow *window = parent->window;
	if (window->render_depth || window->destroy_pending)
		return forma_ui_fail(node->kind, 0, 0, FORMA_UI_ERR_ADD);
	/* S07: вложенная сборка продолжает общий бюджет рекурсии сессии. */
	uint32_t base = window->ui_build_depth;
	forma_tree_mutation_scope_begin(&window->tree);
	FormaUIResult result = forma_ui_child(window, node, parent, base, 0);
	bool parent_lost = !forma_ui_parent_valid(window, parent);
	forma_tree_mutation_scope_end(&window->tree);
	if (!forma_ui_ok(result)) forma_ui_clear_out(node, 0);
	if (forma_ui_ok(result) && parent_lost) {
		/* Родитель удалён колбэком: построенный узел уходит вместе с его
		 * subtree при commit; .out указатели не должны пережить это. */
		forma_ui_clear_out(node, 0);
		result = forma_ui_fail(node->kind, 0, 0, FORMA_UI_ERR_COMPONENT);
	}
	return result;
}

FormaPopup *forma_ui_popup(FormaWindow *window, const FormaPopupConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
	if (!forma_runtime_is_owner_thread()) {
		/* Чужой поток: пользовательские указатели (out_error) не
		 * разыменовываются — контракт thread-guard не трогает аргументы. */
		FORMA_THREAD_REPORT();
		return NULL;
	}
	if (out_error) *out_error = forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	if (!window || !config || !content) return NULL;
	if (window->destroy_pending) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_ADD);
		return NULL;
	}
	/* S07: popup-сборки входят в общий бюджет сессии — рекурсивная цепь
	 * popup->component->popup ограничена FORMA_UI_MAX_DEPTH. */
	if (window->ui_build_depth >= FORMA_UI_MAX_DEPTH) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_DEPTH);
		return NULL;
	}

	FormaPopup *popup = forma_popup_create(window, config);
	if (!popup) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_CREATE);
		return NULL;
	}
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) {
		(void)forma_popup_destroy(popup);
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_CREATE);
		return NULL;
	}

	/* S07: сессия сборки контента popup — общий бюджет и mutation scope. */
	uint32_t base = window->ui_build_depth;
	window->ui_build_depth = base + 1;
	forma_tree_mutation_scope_begin(&window->tree);
	FormaUIResult result = forma_ui_child(window, content, host, 0, 0);
	bool host_lost = !forma_ui_parent_valid(window, host);
	forma_tree_mutation_scope_end(&window->tree);
	window->ui_build_depth = base;

	if (!forma_ui_ok(result) || host_lost) {
		(void)forma_popup_destroy(popup);
		forma_ui_clear_out(content, 0);
		if (out_error) *out_error = forma_ui_ok(result) ? forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_COMPONENT) : result;
		return NULL;
	}
	if (out_error) *out_error = forma_ui_pass();
	return popup;
}

const char *forma_ui_error_name(FormaUIError error) {
	switch (error) {
		case FORMA_UI_OK: return "FORMA_UI_OK";
		case FORMA_UI_ERR_NULL: return "FORMA_UI_ERR_NULL";
		case FORMA_UI_ERR_KIND: return "FORMA_UI_ERR_KIND";
		case FORMA_UI_ERR_CONFIG_MISSING: return "FORMA_UI_ERR_CONFIG_MISSING";
		case FORMA_UI_ERR_PROPERTY: return "FORMA_UI_ERR_PROPERTY";
		case FORMA_UI_ERR_CREATE: return "FORMA_UI_ERR_CREATE";
		case FORMA_UI_ERR_ADD: return "FORMA_UI_ERR_ADD";
		case FORMA_UI_ERR_EVENT: return "FORMA_UI_ERR_EVENT";
		case FORMA_UI_ERR_DEPTH: return "FORMA_UI_ERR_DEPTH";
		case FORMA_UI_ERR_ROOT_KIND: return "FORMA_UI_ERR_ROOT_KIND";
		case FORMA_UI_ERR_ROOT_INSTALL: return "FORMA_UI_ERR_ROOT_INSTALL";
		case FORMA_UI_ERR_COMPONENT: return "FORMA_UI_ERR_COMPONENT";
		case FORMA_UI_ERR_THREAD: return "FORMA_UI_ERR_THREAD";
	}
	return "FORMA_UI_ERR_UNKNOWN";
}
