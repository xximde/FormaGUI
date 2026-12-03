#include <forma/forma_ui.h>

#include <stddef.h>

#include "core/forma_internal.h"
#include "core/diag/forma_diag_internal.h"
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
 * Свойства узла не переосмысляются: поля описания вида — точные зеркала
 * соответствующего forma_*_config (плоское копирование в локальный config
 * перед вызовом конструктора; любое расхождение имён/типов ловится
 * компиляцией), универсальные узловые свойства применяются существующими
 * forma_widget_set_* в порядке конфигурация → position → weight →
 * font → font_size → tooltip → события → out → дети.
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

/* Форма декларативных описаний привязана к форме конфигураций: расхождение
 * (переименование, добавление, удаление или перестановка поля конфигурации)
 * ломает общий префикс и ловится сборкой здесь, а не молча теряется в walker'е. */
#define FORMA_UI_MIRROR_CHECK(kind_node, config_type) \
	_Static_assert(sizeof(config_type) == offsetof(kind_node, children), #kind_node " mirror of " #config_type " drifted")

FORMA_UI_MIRROR_CHECK(FormaUIBoxNode, FormaBoxConfig);
FORMA_UI_MIRROR_CHECK(FormaUIFloatNode, FormaFloatConfig);
FORMA_UI_MIRROR_CHECK(FormaUILabelNode, FormaLabelConfig);
FORMA_UI_MIRROR_CHECK(FormaUIButtonNode, FormaButtonConfig);
FORMA_UI_MIRROR_CHECK(FormaUIInputNode, FormaInputConfig);
FORMA_UI_MIRROR_CHECK(FormaUICheckboxNode, FormaCheckboxConfig);
FORMA_UI_MIRROR_CHECK(FormaUISwitchNode, FormaSwitchConfig);
FORMA_UI_MIRROR_CHECK(FormaUISliderNode, FormaSliderConfig);
FORMA_UI_MIRROR_CHECK(FormaUISpinnerNode, FormaSpinnerConfig);
FORMA_UI_MIRROR_CHECK(FormaUIProgressNode, FormaProgressConfig);
FORMA_UI_MIRROR_CHECK(FormaUIImageNode, FormaImageConfig);
FORMA_UI_MIRROR_CHECK(FormaUISeparatorNode, FormaSeparatorConfig);
FORMA_UI_MIRROR_CHECK(FormaUIRecyclerNode, FormaRecyclerConfig);

/* Ревалидация parent после компонент-колбэка / перед следующим ребёнком:
 * жив, не pending-delete (включая ancestors), окно не в teardown. */
static bool forma_ui_parent_valid(FormaWindow *window, const FormaWidget *parent) {
	if (window->destroy_pending) return false;
	FormaNodeIndex node = forma_tree_find(&window->tree, forma_object_id(&parent->object));
	return node != FORMA_NODE_INVALID && !forma_tree_is_pending_delete(&window->tree, node);
}

/* Единая точка отказа UI-walker'а: каждый FormaUIError получает
 * ERROR-запись в журнал (op-контекст разрешается из ambient — ошибки
 * forma_ui_build/forma_ui_add коррелируют с активной операцией сборки).
 * value упаковывает (depth << 16) | child_index — легенда в forma/diag.h. */
static uint16_t forma_ui_diag_reason(FormaUIError error) {
	switch (error) {
		case FORMA_UI_ERR_NULL: return FORMA_DIAG_REASON_UI_ERR_NULL;
		case FORMA_UI_ERR_KIND: return FORMA_DIAG_REASON_UI_ERR_KIND;
		case FORMA_UI_ERR_CONFIG_MISSING: return FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING;
		case FORMA_UI_ERR_PROPERTY: return FORMA_DIAG_REASON_UI_ERR_PROPERTY;
		case FORMA_UI_ERR_CREATE: return FORMA_DIAG_REASON_UI_ERR_CREATE;
		case FORMA_UI_ERR_ADD: return FORMA_DIAG_REASON_UI_ERR_ADD;
		case FORMA_UI_ERR_EVENT: return FORMA_DIAG_REASON_UI_ERR_EVENT;
		case FORMA_UI_ERR_DEPTH: return FORMA_DIAG_REASON_UI_ERR_DEPTH;
		case FORMA_UI_ERR_ROOT_KIND: return FORMA_DIAG_REASON_UI_ERR_ROOT_KIND;
		case FORMA_UI_ERR_ROOT_INSTALL: return FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL;
		case FORMA_UI_ERR_COMPONENT: return FORMA_DIAG_REASON_UI_ERR_COMPONENT;
		case FORMA_UI_ERR_THREAD: return FORMA_DIAG_REASON_UI_ERR_THREAD;
		case FORMA_UI_ERR_META: return FORMA_DIAG_REASON_UI_ERR_META;
		default: return FORMA_DIAG_REASON_GENERIC_FAILED;
	}
}

static FormaUIResult forma_ui_fail(FormaUIKind kind, uint32_t depth, uint32_t child_index, FormaUIError error) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_UI,
		forma_ui_diag_reason(error), 0, (depth << 16) | (child_index & 0xFFFFu));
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

/* Универсальные узловые свойства и композиция — единый срез всех видов
 * описаний (у component-узла узловые свойства отсутствуют). */
typedef struct {
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUINodeCommon;

static FormaUINodeCommon forma_ui_node_common(const FormaUINode *node) {
	switch (node->kind) {
		case FORMA_UI_BOX: {
			const FormaUIBoxNode *n = node->box;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_FLOAT: {
			const FormaUIFloatNode *n = node->fbox;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_LABEL: {
			const FormaUILabelNode *n = node->label;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_BUTTON: {
			const FormaUIButtonNode *n = node->button;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_INPUT: {
			const FormaUIInputNode *n = node->input;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_CHECKBOX: {
			const FormaUICheckboxNode *n = node->checkbox;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_SWITCH: {
			const FormaUISwitchNode *n = node->switch_cfg;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_SLIDER: {
			const FormaUISliderNode *n = node->slider;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_SPINNER: {
			const FormaUISpinnerNode *n = node->spinner;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_PROGRESS: {
			const FormaUIProgressNode *n = node->progress;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_IMAGE: {
			const FormaUIImageNode *n = node->image;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_SEPARATOR: {
			const FormaUISeparatorNode *n = node->separator;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		case FORMA_UI_RECYCLER: {
			const FormaUIRecyclerNode *n = node->recycler;
			return n ? (FormaUINodeCommon){.children = n->children, .events = n->events, .out = n->out, .pos_x = n->pos_x, .pos_y = n->pos_y, .weight = n->weight, .font = n->font, .font_size = n->font_size, .tooltip = n->tooltip, .draggable = n->draggable, .meta_titlebar_self = n->meta_titlebar_self} : (FormaUINodeCommon){0};
		}
		default: return (FormaUINodeCommon){0};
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
		/* SONUS B6: FUI_COMPONENT(NULL) — проверяем и внешний descriptor,
		 * и сам component: разыменование NULL-компонента контролированно
		 * даёт CONFIG_MISSING, а не краш. */
		case FORMA_UI_COMPONENT: return node->component != NULL &&
			node->component->component != NULL &&
			node->component->component->build != NULL;
		default: return false;
	}
}

/* Плоские копии зеркал в реальные конфигурации: каждое поле явно, любое
 * расхождение с forma_*_config ловится компиляцией этих строк. */

static FormaWidget *forma_ui_create_box(FormaWindow *window, const FormaUIBoxNode *n) {
	FormaBoxConfig cfg = {0};
	cfg.direction = n->direction;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.padding = n->padding;
	cfg.spacing = n->spacing;
	cfg.background = n->background;
	cfg.radius = n->radius;
	cfg.scrollable = n->scrollable;
	cfg.effects = n->effects;
	cfg.name = n->name;
	cfg.justify = n->justify;
	return forma_box_create(window, &cfg);
}

static FormaWidget *forma_ui_create_float(FormaWindow *window, const FormaUIFloatNode *n) {
	FormaFloatConfig cfg = {0};
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.padding = n->padding;
	cfg.background = n->background;
	cfg.radius = n->radius;
	cfg.scrollable = n->scrollable;
	cfg.effects = n->effects;
	cfg.name = n->name;
	return forma_float_create(window, &cfg);
}

static FormaWidget *forma_ui_create_label(FormaWindow *window, const FormaUILabelNode *n) {
	FormaLabelConfig cfg = {0};
	cfg.text = n->text;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.text_color = n->text_color;
	cfg.padding_x = n->padding_x;
	cfg.padding_y = n->padding_y;
	cfg.radius = n->radius;
	cfg.alignment = n->alignment;
	cfg.vertical_alignment = n->vertical_alignment;
	cfg.overflow = n->overflow;
	cfg.effects = n->effects;
	cfg.name = n->name;
	return forma_label_create(window, &cfg);
}

static FormaWidget *forma_ui_create_button(FormaWindow *window, const FormaUIButtonNode *n) {
	FormaButtonConfig cfg = {0};
	cfg.text = n->text;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.active_background = n->active_background;
	cfg.text_color = n->text_color;
	cfg.hover_text_color = n->hover_text_color;
	cfg.active_text_color = n->active_text_color;
	cfg.border_color = n->border_color;
	cfg.border_width = n->border_width;
	cfg.padding_x = n->padding_x;
	cfg.padding_y = n->padding_y;
	cfg.radius = n->radius;
	cfg.alignment = n->alignment;
	cfg.overflow = n->overflow;
	cfg.disabled = n->disabled;
	cfg.effects = n->effects;
	cfg.on_click = n->on_click;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_button_create(window, &cfg);
}

static FormaWidget *forma_ui_create_input(FormaWindow *window, const FormaUIInputNode *n) {
	FormaInputConfig cfg = {0};
	cfg.text = n->text;
	cfg.placeholder = n->placeholder;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.focus_background = n->focus_background;
	cfg.text_color = n->text_color;
	cfg.placeholder_color = n->placeholder_color;
	cfg.border_color = n->border_color;
	cfg.cursor_color = n->cursor_color;
	cfg.selection_color = n->selection_color;
	cfg.selected_text_color = n->selected_text_color;
	cfg.border_width = n->border_width;
	cfg.padding_x = n->padding_x;
	cfg.padding_y = n->padding_y;
	cfg.cursor_width = n->cursor_width;
	cfg.caret = n->caret;
	cfg.radius = n->radius;
	cfg.max_length = n->max_length;
	cfg.read_only = n->read_only;
	cfg.select_all_on_focus = n->select_all_on_focus;
	cfg.multiline = n->multiline;
	cfg.filter = n->filter;
	cfg.on_change = n->on_change;
	cfg.on_submit = n->on_submit;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_input_create(window, &cfg);
}

static FormaWidget *forma_ui_create_checkbox(FormaWindow *window, const FormaUICheckboxNode *n) {
	FormaCheckboxConfig cfg = {0};
	cfg.checked = n->checked;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.active_background = n->active_background;
	cfg.checked_background = n->checked_background;
	cfg.mark_color = n->mark_color;
	cfg.indicator_size = n->indicator_size;
	cfg.mark_inset = n->mark_inset;
	cfg.radius = n->radius;
	cfg.disabled = n->disabled;
	cfg.on_change = n->on_change;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_checkbox_create(window, &cfg);
}

static FormaWidget *forma_ui_create_switch(FormaWindow *window, const FormaUISwitchNode *n) {
	FormaSwitchConfig cfg = {0};
	cfg.checked = n->checked;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.active_background = n->active_background;
	cfg.checked_background = n->checked_background;
	cfg.thumb_color = n->thumb_color;
	cfg.radius = n->radius;
	cfg.thumb_padding = n->thumb_padding;
	cfg.disabled = n->disabled;
	cfg.on_change = n->on_change;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_switch_create(window, &cfg);
}

static FormaWidget *forma_ui_create_slider(FormaWindow *window, const FormaUISliderNode *n) {
	FormaSliderConfig cfg = {0};
	cfg.min = n->min;
	cfg.max = n->max;
	cfg.value = n->value;
	cfg.step = n->step;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.active_background = n->active_background;
	cfg.fill_color = n->fill_color;
	cfg.fill_hover_color = n->fill_hover_color;
	cfg.fill_active_color = n->fill_active_color;
	cfg.thumb_color = n->thumb_color;
	cfg.thumb_hover_color = n->thumb_hover_color;
	cfg.thumb_active_color = n->thumb_active_color;
	cfg.thumb_border_color = n->thumb_border_color;
	cfg.track_height = n->track_height;
	cfg.radius = n->radius;
	cfg.thumb_width = n->thumb_width;
	cfg.thumb_height = n->thumb_height;
	cfg.thumb_radius = n->thumb_radius;
	cfg.thumb_border_width = n->thumb_border_width;
	cfg.disabled = n->disabled;
	cfg.on_change = n->on_change;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_slider_create(window, &cfg);
}

static FormaWidget *forma_ui_create_spinner(FormaWindow *window, const FormaUISpinnerNode *n) {
	FormaSpinnerConfig cfg = {0};
	cfg.values = n->values;
	cfg.selected = n->selected;
	cfg.placeholder = n->placeholder;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.hover_background = n->hover_background;
	cfg.active_background = n->active_background;
	cfg.open_background = n->open_background;
	cfg.text_color = n->text_color;
	cfg.placeholder_color = n->placeholder_color;
	cfg.border_color = n->border_color;
	cfg.border_width = n->border_width;
	cfg.padding_x = n->padding_x;
	cfg.padding_y = n->padding_y;
	cfg.radius = n->radius;
	cfg.alignment = n->alignment;
	cfg.disabled = n->disabled;
	cfg.indicator_color = n->indicator_color;
	cfg.indicator_size = n->indicator_size;
	cfg.indicator_spacing = n->indicator_spacing;
	cfg.popup_background = n->popup_background;
	cfg.popup_border_color = n->popup_border_color;
	cfg.popup_border_width = n->popup_border_width;
	cfg.popup_padding = n->popup_padding;
	cfg.popup_offset = n->popup_offset;
	cfg.popup_radius = n->popup_radius;
	cfg.item_background = n->item_background;
	cfg.item_hover_background = n->item_hover_background;
	cfg.item_active_background = n->item_active_background;
	cfg.selected_item_background = n->selected_item_background;
	cfg.item_text_color = n->item_text_color;
	cfg.item_hover_text_color = n->item_hover_text_color;
	cfg.selected_item_text_color = n->selected_item_text_color;
	cfg.item_height = n->item_height;
	cfg.item_padding_x = n->item_padding_x;
	cfg.item_spacing = n->item_spacing;
	cfg.item_radius = n->item_radius;
	cfg.max_visible_items = n->max_visible_items;
	cfg.on_select = n->on_select;
	cfg.userdata = n->userdata;
	cfg.name = n->name;
	return forma_spinner_create(window, &cfg);
}

static FormaWidget *forma_ui_create_progress(FormaWindow *window, const FormaUIProgressNode *n) {
	FormaProgressConfig cfg = {0};
	cfg.min = n->min;
	cfg.max = n->max;
	cfg.value = n->value;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.background = n->background;
	cfg.fill_color = n->fill_color;
	cfg.track_height = n->track_height;
	cfg.radius = n->radius;
	cfg.name = n->name;
	return forma_progress_create(window, &cfg);
}

static FormaWidget *forma_ui_create_image(FormaWindow *window, const FormaUIImageNode *n) {
	FormaImageConfig cfg = {0};
	cfg.source = n->source;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.fit = n->fit;
	cfg.horizontal_alignment = n->horizontal_alignment;
	cfg.vertical_alignment = n->vertical_alignment;
	cfg.region = n->region;
	cfg.tint = n->tint;
	cfg.name = n->name;
	return forma_image_create(window, &cfg);
}

static FormaWidget *forma_ui_create_separator(FormaWindow *window, const FormaUISeparatorNode *n) {
	FormaSeparatorConfig cfg = {0};
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.color = n->color;
	cfg.thickness = n->thickness;
	cfg.dash_length = n->dash_length;
	cfg.gap_length = n->gap_length;
	cfg.style = n->style;
	cfg.orientation = n->orientation;
	cfg.name = n->name;
	return forma_separator_create(window, &cfg);
}

static FormaWidget *forma_ui_create_recycler(FormaWindow *window, const FormaUIRecyclerNode *n) {
	FormaRecyclerConfig cfg = {0};
	cfg.name = n->name;
	cfg.direction = n->direction;
	cfg.width = n->width;
	cfg.height = n->height;
	cfg.min_width = n->min_width;
	cfg.max_width = n->max_width;
	cfg.min_height = n->min_height;
	cfg.max_height = n->max_height;
	cfg.padding = n->padding;
	cfg.spacing = n->spacing;
	cfg.background = n->background;
	cfg.radius = n->radius;
	cfg.scrollable = n->scrollable;
	cfg.effects = n->effects;
	cfg.justify = n->justify;
	cfg.default_item_height = n->default_item_height;
	cfg.height_fn = n->height_fn;
	cfg.height_userdata = n->height_userdata;
	cfg.template_fn = n->template_fn;
	cfg.template_userdata = n->template_userdata;
	cfg.max_instances = n->max_instances;
	cfg.overscan = n->overscan;
	return forma_recycler_create(window, &cfg);
}

static FormaWidget *forma_ui_create(FormaWindow *window, const FormaUINode *node) {
	switch (node->kind) {
		case FORMA_UI_BOX: return forma_ui_create_box(window, node->box);
		case FORMA_UI_FLOAT: return forma_ui_create_float(window, node->fbox);
		case FORMA_UI_LABEL: return forma_ui_create_label(window, node->label);
		case FORMA_UI_BUTTON: return forma_ui_create_button(window, node->button);
		case FORMA_UI_INPUT: return forma_ui_create_input(window, node->input);
		case FORMA_UI_CHECKBOX: return forma_ui_create_checkbox(window, node->checkbox);
		case FORMA_UI_SWITCH: return forma_ui_create_switch(window, node->switch_cfg);
		case FORMA_UI_SLIDER: return forma_ui_create_slider(window, node->slider);
		case FORMA_UI_SPINNER: return forma_ui_create_spinner(window, node->spinner);
		case FORMA_UI_PROGRESS: return forma_ui_create_progress(window, node->progress);
		case FORMA_UI_IMAGE: return forma_ui_create_image(window, node->image);
		case FORMA_UI_SEPARATOR: return forma_ui_create_separator(window, node->separator);
		case FORMA_UI_RECYCLER: return forma_ui_create_recycler(window, node->recycler);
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
	FormaUINodeCommon common = forma_ui_node_common(node);
	if (common.out) *common.out = NULL;
	if (!common.children) return;
	for (size_t i = 0; i < common.children->count; i++)
		forma_ui_clear_out(common.children->items[i], depth + 1);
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

/* Декларативных назначений titlebar в одном описании — максимум одно.
 * Второй .meta_titlebar_self=true диагностируется до создания виджетов:
 * окно не затрагивается, «молчаливого последнего победителя» нет.
 * Назначения в разных вызовах перекрываются по императивной replace-
 * семантике forma_window_set_custom_titlebar. */
static FormaUIResult forma_ui_validate_titlebar(const FormaUINode *node, uint32_t depth, uint32_t child_index, bool *claimed) {
	/* SONUS B7: лимит глубины ДО рекурсии — циклические descriptors
	 * (constructible через статические address-константы) уводили обход в
	 * бесконечную рекурсию до любой проверки. Формально same cap, что и в
	 * forma_ui_child. */
	if (depth >= FORMA_UI_MAX_DEPTH) return forma_ui_fail(node ? node->kind : FORMA_UI_BOX, depth, child_index, FORMA_UI_ERR_DEPTH);
	if (!node || !forma_ui_kind_valid(node->kind)) return forma_ui_pass();
	FormaUINodeCommon common = forma_ui_node_common(node);
	if (common.meta_titlebar_self) {
		if (*claimed) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_META);
		*claimed = true;
	}
	if (!common.children) return forma_ui_pass();
	for (size_t i = 0; i < common.children->count; i++) {
		FormaUIResult result = forma_ui_validate_titlebar(common.children->items[i], depth + 1, (uint32_t)i, claimed);
		if (!forma_ui_ok(result)) return result;
	}
	return forma_ui_pass();
}

/* Свойства узла поверх уже созданного виджета, затем .out и дети. */
static FormaUIResult forma_ui_apply_node(FormaWindow *window, const FormaUINode *node, FormaWidget *widget, uint32_t depth, uint32_t child_index) {
	FormaUINodeCommon common = forma_ui_node_common(node);
	if ((forma_pos_is_set(common.pos_x) || forma_pos_is_set(common.pos_y)) &&
		!forma_widget_set_position(widget, common.pos_x, common.pos_y))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (common.weight != 0.0f && !forma_widget_set_weight(widget, common.weight))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (common.font && !forma_widget_set_font(widget, common.font))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	/* .font применяется раньше .font_size: set_font сбрасывает size-override,
	 * поэтому базой переопределения становится font узла (или default font). */
	if (common.font_size != 0.0f && !forma_widget_set_font_size(widget, common.font_size))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	/* .tooltip: NULL — не задавать (сеттер с NULL удаляет tooltip, для
	 * декларативного описания это означало бы скрытое свойство); непустая
	 * строка и пустая строка применяются как в императивном API. */
	if (common.tooltip && !forma_widget_set_tooltip(widget, common.tooltip))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	/* .draggable: false — не менять (set_draggable(false) сбросил бы
	 * императивно выставленный флаг); true делегируется напрямую. */
	if (common.draggable && !forma_widget_set_draggable(widget, true))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	/* .meta_titlebar_self: false — не менять; true — виджет уже в дереве
	 * (add/корень root install'ятся до apply), требования императивного
	 * API — attached+visible — действуют полностью; отказ window после
	 * назначения откатом безопасен: уничтожение виджета-titlebar само
	 * возвращает native decorations. */
	if (common.meta_titlebar_self && !forma_window_set_custom_titlebar(window, widget))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
	if (common.events && !forma_ui_register_events(widget, common.events))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_EVENT);
	if (common.out) *common.out = widget;

	if (!common.children) return forma_ui_pass();
	for (size_t i = 0; i < common.children->count; i++) {
		FormaUIResult result = forma_ui_child(window, common.children->items[i], widget, depth + 1, (uint32_t)i);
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
		const FormaUIComponent *component = node->component->component;
		FormaUIResult nested = component->build(parent, component->userdata);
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
		/* add отклонён — виджет остался staged-верхом (никогда не был в
		 * active topology). destroy в render-фазе отклоняется blanket-гейтом,
		 * поэтому откат идёт через S05-форму discard_unattached: она
		 * разрешена в кадре именно для never-exposed виджетов. */
		(void)forma_widget_discard_unattached(widget);
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_ADD);
	}

	FormaUIResult result = forma_ui_apply_node(window, node, widget, depth, child_index);
	if (!forma_ui_ok(result)) {
		forma_ui_discard(widget);
		return result;
	}
	return (FormaUIResult){.error = FORMA_UI_OK, .root = widget};
}

static FormaUIResult forma_ui_build_impl(FormaWindow *window, const FormaUINode *root);

FormaUIResult forma_ui_build(FormaWindow *window, const FormaUINode *root) {
	/* Thread-отказ идёт через собственный recorded-путь forma_ui_fail
	 * (UI_ERR_THREAD): централизованный макрос добавил бы второй
	 * WRONG_THREAD-записи на тот же отказ. */
	if (!forma_runtime_is_owner_thread())
		return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_THREAD);
	/* Op-контекст до impl, восстановление в единственной точке выхода:
	 * ранние возвраты impl (валидация, create, apply) не оставляют ambient.
	 * forma_diag_op_begin создаёт самостоятельную операцию с parent = op
	 * внешней сборки (вложенный forma_ui_build из компонента). */
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	FormaUIResult result = forma_ui_build_impl(window, root);
	forma_diag_op_ctx_restore(saved_op);
	return result;
}

static FormaUIResult forma_ui_build_impl(FormaWindow *window, const FormaUINode *root) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_UI,
		FORMA_DIAG_REASON_UI_BUILD_BEGIN, 0, 0);
	if (!window || !root) return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	if (root->kind != FORMA_UI_BOX && root->kind != FORMA_UI_FLOAT)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_KIND);
	if (window->render_depth || window->destroy_pending)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	/* S07: подмена root внутри активной сессии сборки отклоняется. */
	if (window->ui_build_depth)
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	if (!forma_ui_config_present(root)) return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_CONFIG_MISSING);

	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(root, 0, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		forma_ui_clear_out(root, 0);
		/* Паритет семантики отката (проверяет test_ui deep_nesting): провал
		 * build оставляет окно без корня, включая провал preflight до
		 * создания виджетов. forma_ui_add в отличие от build корень не
		 * трогает. */
		(void)forma_window_set_root(window, NULL);
		return precheck;
	}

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
		forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
			FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, root_id, 0);
		if (forma_tree_find(&window->tree, root_id) != FORMA_NODE_INVALID)
			(void)forma_widget_delete(root_widget);
		(void)forma_window_set_root(window, NULL);
		forma_ui_clear_out(root, 0);
		result.root = NULL;
		if (forma_ui_ok(result)) result = forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_COMPONENT);
		/* Терминальная запись операции: value = FormaUIError первичной
		 * ошибки (легенда в forma/diag.h). */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_UI,
			FORMA_DIAG_REASON_UI_BUILD_FAILED, root_id, (uint32_t)result.error);
		return result;
	}
	return (FormaUIResult){.error = FORMA_UI_OK, .kind = FORMA_UI_NONE, .root = root_widget};
}

FormaUIResult forma_ui_add(FormaWidget *parent, const FormaUINode *node) {
	/* Thread-отказ через forma_ui_fail (см. forma_ui_build): одна запись. */
	if (!forma_runtime_is_owner_thread())
		return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_THREAD);
	if (!parent || !node || !parent->window) return forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	FormaWindow *window = parent->window;
	if (window->destroy_pending)
		return forma_ui_fail(node->kind, 0, 0, FORMA_UI_ERR_ADD);
	if (window->render_depth) {
		/* S2/R2/F2: паритет с forma_widget_add — в render-фазе разрешён add
		 * под staged-дерево (parent linked, но не active; глубина композиции
		 * произвольна); мутация active topology отклоняется, кроме
		 * fill-фазы Recycler (factory_depth, D02). Root-install
		 * (forma_ui_build/set_root) остаётся отклонённым в кадре
		 * независимо от parent. */
		FormaNodeIndex parent_node = forma_tree_find(&window->tree,
			forma_object_id(&parent->object));
		if (parent_node == FORMA_NODE_INVALID ||
			(!window->factory_depth &&
				forma_tree_node_active(&window->tree, parent_node)))
			return forma_ui_fail(node->kind, 0, 0, FORMA_UI_ERR_ADD);
	}
	/* S07: вложенная сборка продолжает общий бюджет рекурсии сессии. */
	uint32_t base = window->ui_build_depth;
	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(node, base, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		forma_ui_clear_out(node, 0);
		return precheck;
	}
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
	/* Чужой поток: пользовательские указатели (out_error) не
	 * разыменовываются — контракт thread-guard не трогает аргументы. */
	FORMA_THREAD_REJECT(NULL);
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

	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(content, 0, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		forma_ui_clear_out(content, 0);
		if (out_error) *out_error = precheck;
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

FormaWindow *forma_ui_floatwin(FormaWindow *owner, const FormaFloatWinConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
	/* Чужой поток: пользовательские указатели (out_error) не
	 * разыменовываются — контракт thread-guard не трогает аргументы. */
	FORMA_THREAD_REJECT(NULL);
	if (out_error) *out_error = forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_NULL);
	if (!owner || !config || !content) return NULL;
	if (owner->destroy_pending) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_ADD);
		return NULL;
	}
	/* S07: паритет popup — budget его окна; сборка контента ведётся в
	 * свежий спутник (своя build-сессия), цепочки через component-колбэки
	 * ограничены общим бюджетом рекурсии колбэков. */
	if (owner->ui_build_depth >= FORMA_UI_MAX_DEPTH) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_DEPTH);
		return NULL;
	}
	/* Preflight содержания до создания поверхности: те же отказы, что у
	 * forma_ui_build, не оставляют после себя одноразовый спутник. */
	if (content->kind != FORMA_UI_BOX && content->kind != FORMA_UI_FLOAT) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_ROOT_KIND);
		return NULL;
	}
	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(content, 0, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		forma_ui_clear_out(content, 0);
		if (out_error) *out_error = precheck;
		return NULL;
	}

	FormaWindow *floatwin = forma_floatwin_create(owner, config);
	if (!floatwin) {
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_CREATE);
		return NULL;
	}
	/* Свежий спутник принимает root-сборку и в dispatch-фазе владельца:
	 * forma_ui_build валидирует только своё окно (render_depth/build-сессия
	 * спутника нулевые); неудача сама откатывает root и очищает .out. */
	FormaUIResult result = forma_ui_build(floatwin, content);
	if (!forma_ui_ok(result)) {
		(void)forma_window_destroy(floatwin);
		if (out_error) *out_error = result;
		return NULL;
	}
	if (out_error) *out_error = forma_ui_pass();
	return floatwin;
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
		case FORMA_UI_ERR_META: return "FORMA_UI_ERR_META";
	}
	return "FORMA_UI_ERR_UNKNOWN";
}
