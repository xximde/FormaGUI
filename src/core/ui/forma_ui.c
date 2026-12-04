#include <forma/forma_ui.h>

#include <stddef.h>
#include <stdlib.h>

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
 * Откат заполненных .out: обходом статических дескрипторов (верхний уровень)
 * и сессионным журналом слотов (зона component-колбэков, FUI-05/V-A);
 * аллокации walker'а ограничены снапшотом границы колбэка и этим журналом.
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

/* FUI-09/FUI-10: форма декларативных описаний привязана к форме
 * конфигураций. Граница префикса (sizeof == offsetof(children)) сама по
 * себе зеркальность не доказывает: перестановка полей равного размера
 * оставляла её целой, поэтому каждая пара (поле зеркала узла, поле
 * конфигурации) проверяется offsetof-assert'ом — расхождение порядка,
 * имени или типа ловится сборкой, а не молча теряется в walker'е.
 * Общий срез (FormaUINodeCommon) извлекается по именам единственной
 * macro-формой: добавление общего поля требует одной правки. */
#define FORMA_UI_MIRROR_CHECK(kind_node, config_type) \
	_Static_assert(sizeof(config_type) == offsetof(kind_node, children), #kind_node " mirror of " #config_type " drifted")

#define FORMA_UI_MIRROR_FIELD(kind_node, config_type, field) \
	_Static_assert(offsetof(kind_node, field) == offsetof(config_type, field), #kind_node "." #field " mirror drift")

/* FormaUIBoxNode зеркалит FormaBoxConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, direction);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, padding);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, spacing);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, scrollable);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, effects);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, name);
FORMA_UI_MIRROR_FIELD(FormaUIBoxNode, FormaBoxConfig, justify);

/* FormaUIFloatNode зеркалит FormaFloatConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, padding);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, scrollable);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, effects);
FORMA_UI_MIRROR_FIELD(FormaUIFloatNode, FormaFloatConfig, name);

/* FormaUILabelNode зеркалит FormaLabelConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, text);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, text_color);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, padding_x);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, padding_y);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, alignment);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, vertical_alignment);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, overflow);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, effects);
FORMA_UI_MIRROR_FIELD(FormaUILabelNode, FormaLabelConfig, name);

/* FormaUIButtonNode зеркалит FormaButtonConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, text);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, active_background);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, text_color);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, hover_text_color);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, active_text_color);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, border_color);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, border_width);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, padding_x);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, padding_y);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, alignment);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, overflow);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, disabled);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, effects);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, on_click);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUIButtonNode, FormaButtonConfig, name);

/* FormaUIInputNode зеркалит FormaInputConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, text);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, placeholder);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, focus_background);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, text_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, placeholder_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, border_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, cursor_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, selection_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, selected_text_color);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, border_width);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, padding_x);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, padding_y);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, cursor_width);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, caret);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, max_length);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, read_only);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, select_all_on_focus);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, multiline);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, filter);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, on_change);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, on_submit);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUIInputNode, FormaInputConfig, name);

/* FormaUICheckboxNode зеркалит FormaCheckboxConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, checked);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, active_background);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, checked_background);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, mark_color);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, indicator_size);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, mark_inset);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, disabled);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, on_change);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUICheckboxNode, FormaCheckboxConfig, name);

/* FormaUISwitchNode зеркалит FormaSwitchConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, checked);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, active_background);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, checked_background);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, thumb_color);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, thumb_padding);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, disabled);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, on_change);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUISwitchNode, FormaSwitchConfig, name);

/* FormaUISliderNode зеркалит FormaSliderConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, min);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, max);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, value);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, step);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, active_background);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, fill_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, fill_hover_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, fill_active_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_hover_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_active_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_border_color);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, track_height);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_width);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_height);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_radius);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, thumb_border_width);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, disabled);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, on_change);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUISliderNode, FormaSliderConfig, name);

/* FormaUISpinnerNode зеркалит FormaSpinnerConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, values);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, selected);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, placeholder);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, hover_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, active_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, open_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, text_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, placeholder_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, border_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, border_width);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, padding_x);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, padding_y);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, alignment);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, disabled);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, indicator_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, indicator_size);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, indicator_spacing);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_border_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_border_width);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_padding);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_offset);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, popup_radius);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_hover_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_active_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, selected_item_background);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_text_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_hover_text_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, selected_item_text_color);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_height);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_padding_x);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_spacing);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, item_radius);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, max_visible_items);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, on_select);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, userdata);
FORMA_UI_MIRROR_FIELD(FormaUISpinnerNode, FormaSpinnerConfig, name);

/* FormaUIProgressNode зеркалит FormaProgressConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, min);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, max);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, value);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, fill_color);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, track_height);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIProgressNode, FormaProgressConfig, name);

/* FormaUIImageNode зеркалит FormaImageConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, source);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, fit);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, horizontal_alignment);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, vertical_alignment);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, region);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, tint);
FORMA_UI_MIRROR_FIELD(FormaUIImageNode, FormaImageConfig, name);

/* FormaUISeparatorNode зеркалит FormaSeparatorConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, color);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, thickness);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, dash_length);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, gap_length);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, style);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, orientation);
FORMA_UI_MIRROR_FIELD(FormaUISeparatorNode, FormaSeparatorConfig, name);

/* FormaUIRecyclerNode зеркалит FormaRecyclerConfig по каждому полю */
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, forma_reserved);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, name);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, direction);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, width);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, height);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, min_width);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, max_width);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, min_height);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, max_height);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, padding);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, spacing);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, background);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, radius);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, scrollable);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, effects);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, justify);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, default_item_height);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, height_fn);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, height_userdata);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, template_fn);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, template_userdata);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, max_instances);
FORMA_UI_MIRROR_FIELD(FormaUIRecyclerNode, FormaRecyclerConfig, overscan);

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
 * value упаковывает (child_index << 8) | depth — легенда в forma/diag.h. */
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
		forma_ui_diag_reason(error), 0, ((child_index & 0xFFFFFFu) << 8) | (depth & 0xFFu));
	return (FormaUIResult){.error = error, .kind = kind, .depth = depth, .child_index = child_index, .root = NULL};
}

/* API-49: каноническая форма thread-отказа UI-входов — одна запись
 * forma_ui_fail(UI_ERR_THREAD) (категория UI), а не централизованный
 * WRONG_THREAD-макрос: второй записи на тот же отказ нет, формат един для
 * build/add/popup/floatwin. Чужой поток не разыменовывает пользовательские
 * out-указатели — вызывающий пишет out_error только на owner-потоке. */
static bool forma_ui_thread_reject(void) {
	if (forma_runtime_is_owner_thread()) return false;
	(void)forma_ui_fail(FORMA_UI_NONE, 0, 0, FORMA_UI_ERR_THREAD);
	return true;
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

/* Единый срез общих полей узла: имена перечислены ровно один раз (FUI-09). */
#define FORMA_UI_COMMON_OF(n) ((FormaUINodeCommon){\
	.children = (n)->children, .events = (n)->events, .out = (n)->out, \
	.pos_x = (n)->pos_x, .pos_y = (n)->pos_y, .weight = (n)->weight, \
	.font = (n)->font, .font_size = (n)->font_size, .tooltip = (n)->tooltip, \
	.draggable = (n)->draggable, .meta_titlebar_self = (n)->meta_titlebar_self })
static FormaUINodeCommon forma_ui_node_common(const FormaUINode *node) {
	switch (node->kind) {
		case FORMA_UI_BOX: {
			const FormaUIBoxNode *n = node->box;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_FLOAT: {
			const FormaUIFloatNode *n = node->fbox;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_LABEL: {
			const FormaUILabelNode *n = node->label;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_BUTTON: {
			const FormaUIButtonNode *n = node->button;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_INPUT: {
			const FormaUIInputNode *n = node->input;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_CHECKBOX: {
			const FormaUICheckboxNode *n = node->checkbox;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_SWITCH: {
			const FormaUISwitchNode *n = node->switch_cfg;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_SLIDER: {
			const FormaUISliderNode *n = node->slider;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_SPINNER: {
			const FormaUISpinnerNode *n = node->spinner;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_PROGRESS: {
			const FormaUIProgressNode *n = node->progress;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_IMAGE: {
			const FormaUIImageNode *n = node->image;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_SEPARATOR: {
			const FormaUISeparatorNode *n = node->separator;
			return FORMA_UI_COMMON_OF(n);
		}
		case FORMA_UI_RECYCLER: {
			const FormaUIRecyclerNode *n = node->recycler;
			return FORMA_UI_COMMON_OF(n);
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
	/* FUI-09: общий срез живёт в config — узел без описания не содержит
	 * .out-слотов и непроходим; рекурсия сюда приходит и из отказов walker'а
	 * по вручную собранным дескрипторам. */
	if (!forma_ui_config_present(node)) return;
	FormaUINodeCommon common = forma_ui_node_common(node);
	if (common.out) *common.out = NULL;
	if (!common.children) return;
	for (size_t i = 0; i < common.children->count; i++)
		forma_ui_clear_out(common.children->items[i], depth + 1);
}

/* --- FUI-05 (V-A): сессионный журнал out-слотов ------------------------------
 * Запись .out синхронна (слот жив: запись идёт в стеке внешней сессии), но
 * дескрипторы component-колбэка — временные, и обход clear_out до слотов
 * содержимого не достает. Каждый слот, записанный в зоне ui_component_depth,
 * регистрируется в журнале окна до записи; не удалось зарегистрировать
 * (OOM) — слот не трогается, узел отказывается. Границы: отказ компонента
 * откатает слоты по курсору входа в колбэк; отказ внешней сессии — все;
 * успех внешней сессии освобождает журнал без обнуления (значения живут).
 * Адресов после release журнал не хранит. */
void *(*forma_ui_alloc_hook)(void *ptr, size_t size) = NULL;

static void forma_ui_journal_release(FormaWindow *window) {
	free(window->ui_out_slots);
	window->ui_out_slots = NULL;
	window->ui_out_count = 0;
	window->ui_out_cap = 0;
}

static void forma_ui_journal_clear(FormaWindow *window, size_t cursor) {
	for (size_t i = cursor; i < window->ui_out_count; i++) *window->ui_out_slots[i] = NULL;
	window->ui_out_count = cursor;
}

static bool forma_ui_journal_add(FormaWindow *window, FormaWidget **slot) {
	if (window->ui_out_count == window->ui_out_cap) {
		size_t want = window->ui_out_cap ? window->ui_out_cap * 2 : 16;
		void *(*alloc)(void *, size_t) = forma_ui_alloc_hook ? forma_ui_alloc_hook : realloc;
		FormaWidget ***grown = alloc(window->ui_out_slots, want * sizeof(*grown));
		if (!grown) return false;
		window->ui_out_slots = grown;
		window->ui_out_cap = want;
	}
	window->ui_out_slots[window->ui_out_count++] = slot;
	return true;
}

/* --- FUI-04: граница component-колбэка --------------------------------------
 * Снапшот поддерева parent (pre-order: узел, число детей) берётся до колбэка;
 * при отказе дети, добавленные после снапшота, уничтожаются. Р1 (строгий
 * откат по принадлежности): перед уничтожением весь обход верифицируется —
 * хвостовой кандидат с ObjectId ниже watermark колбэка означает
 * предсуществующий виджет (re-parent), откат не выполняется вовсе (diag
 * value=4),tree остаётся нетронутой. Pending-delete детей считаются, но не
 * обходятся (subtree уже уничтожается); staged-узлы (unlinked) появляются в
 * child-списке только на commit и убиваются отказами themselves. Снапшот или
 * сверка рассогласованы — откат не выполняется (состояние = прежнее до
 * фикса) с diag-записью. */
typedef struct {
	FormaObjectId id;
	uint32_t count;
} FormaUISnapEntry;

typedef struct {
	FormaUISnapEntry *entries;
	size_t count, capacity;
	/* FUI-04/R1: первый ObjectId, который может принадлежать виджету,
	 * созданному в колбэке (счётчик монотонный, id не переиспользуются). */
	FormaObjectId watermark;
	bool ok;
} FormaUISnapshot;

static bool forma_ui_snapshot_grow(FormaUISnapshot *snap) {
	size_t want = snap->capacity ? snap->capacity * 2 : 16;
	void *(*alloc)(void *, size_t) = forma_ui_alloc_hook ? forma_ui_alloc_hook : realloc;
	FormaUISnapEntry *grown = alloc(snap->entries, want * sizeof(*grown));
	if (!grown) { snap->ok = false; return false; }
	snap->entries = grown;
	snap->capacity = want;
	return true;
}

static void forma_ui_snapshot_node(FormaUISnapshot *snap, FormaWindow *window,
	FormaNodeIndex node, uint32_t depth) {
	if (!snap->ok) return;
	if (depth >= FORMA_UI_MAX_DEPTH) { snap->ok = false; return; }
	FormaWidget *widget = forma_tree_widget(&window->tree, node);
	if (!widget) { snap->ok = false; return; }
	if (snap->count == snap->capacity && !forma_ui_snapshot_grow(snap)) return;
	uint32_t count = 0;
	for (FormaNodeIndex c = forma_tree_first_child(&window->tree, node);
	     c != FORMA_NODE_INVALID; c = forma_tree_next_sibling(&window->tree, c))
		count++;
	snap->entries[snap->count++] = (FormaUISnapEntry){
		.id = forma_object_id(&widget->object), .count = count};
	for (FormaNodeIndex c = forma_tree_first_child(&window->tree, node);
	     c != FORMA_NODE_INVALID; c = forma_tree_next_sibling(&window->tree, c)) {
		if (forma_tree_is_pending_delete(&window->tree, c)) continue;
		forma_ui_snapshot_node(snap, window, c, depth + 1);
		if (!snap->ok) return;
	}
}

/* Уничтожает детей, добавленных после снапшота; возвращает false при
 * рассогласовании обхода (курсор snapshot/truncate разошёлся). */
static bool forma_ui_truncate_node(FormaUISnapshot *snap, FormaWindow *window,
	FormaNodeIndex node, size_t *cursor, uint32_t depth) {
	if (*cursor >= snap->count || depth >= FORMA_UI_MAX_DEPTH) return false;
	FormaWidget *widget = forma_tree_widget(&window->tree, node);
	if (!widget || forma_object_id(&widget->object) != snap->entries[*cursor].id)
		return false;
	uint32_t baseline = snap->entries[*cursor].count;
	(*cursor)++;
	FormaNodeIndex child = forma_tree_first_child(&window->tree, node);
	for (uint32_t i = 0; i < baseline && child != FORMA_NODE_INVALID; i++) {
		if (!forma_tree_is_pending_delete(&window->tree, child) &&
			!forma_ui_truncate_node(snap, window, child, cursor, depth + 1))
			return false;
		child = forma_tree_next_sibling(&window->tree, child);
	}
	/* Хвост после baseline — добавлен колбэком. Отложенное удаление
	 * сохраняет links до commit scope'а, sibling-chain при обходе не рвётся. */
	while (child != FORMA_NODE_INVALID) {
		FormaNodeIndex next = forma_tree_next_sibling(&window->tree, child);
		if (!forma_tree_is_pending_delete(&window->tree, child) &&
			forma_tree_node_linked(&window->tree, child)) {
			FormaWidget *extra = forma_tree_widget(&window->tree, child);
			if (extra) forma_ui_discard(extra);
		}
		child = next;
	}
	return true;
}

/* FUI-04/R1: верификация перед уничтожением — тот же обход, что и у
 * truncate_node, но без мутаций. Хвостовой кандидат с id < watermark
 * предсуществует колбэку (re-parent переместил его в хвост) — уничтожать
 * нельзя. Возврат: 0 = откат безопасен, 1 = рассогласование обхода,
 * 2 = предсуществующий виджет в хвосте. */
static int forma_ui_verify_node(const FormaUISnapshot *snap, FormaWindow *window,
	FormaNodeIndex node, size_t *cursor, uint32_t depth) {
	if (*cursor >= snap->count || depth >= FORMA_UI_MAX_DEPTH) return 1;
	FormaWidget *widget = forma_tree_widget(&window->tree, node);
	if (!widget || forma_object_id(&widget->object) != snap->entries[*cursor].id)
		return 1;
	uint32_t baseline = snap->entries[*cursor].count;
	(*cursor)++;
	FormaNodeIndex child = forma_tree_first_child(&window->tree, node);
	for (uint32_t i = 0; i < baseline && child != FORMA_NODE_INVALID; i++) {
		if (!forma_tree_is_pending_delete(&window->tree, child)) {
			int v = forma_ui_verify_node(snap, window, child, cursor, depth + 1);
			if (v) return v;
		}
		child = forma_tree_next_sibling(&window->tree, child);
	}
	while (child != FORMA_NODE_INVALID) {
		if (!forma_tree_is_pending_delete(&window->tree, child) &&
			forma_tree_node_linked(&window->tree, child)) {
			FormaWidget *extra = forma_tree_widget(&window->tree, child);
			/* id == 0 (переполнение счётчика) не классифицируем — считаем
			 * предсуществующим: отказ от деструктивного пути безопаснее. */
			if (extra && forma_object_id(&extra->object) < snap->watermark)
				return 2;
		}
		child = forma_tree_next_sibling(&window->tree, child);
	}
	return 0;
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
 * Содержимое component-колбэков здесь непроверяемо (opaque-граница) —
 * предел сессии держит forma_ui_apply_node по window->ui_titlebar_claim
 * (FUI-27). Назначения в разных вызовах верхнего уровня перекрываются по
 * императивной replace-семантике forma_window_set_custom_titlebar. */
static FormaUIResult forma_ui_validate_titlebar(const FormaUINode *node, uint32_t depth, uint32_t child_index, bool *claimed) {
	/* SONUS B7: лимит глубины ДО рекурсии — циклические descriptors
	 * (constructible через статические address-константы) уводили обход в
	 * бесконечную рекурсию до любой проверки. Формально same cap, что и в
	 * forma_ui_child. */
	if (depth >= FORMA_UI_MAX_DEPTH) return forma_ui_fail(node ? node->kind : FORMA_UI_BOX, depth, child_index, FORMA_UI_ERR_DEPTH);
	if (!node || !forma_ui_kind_valid(node->kind)) return forma_ui_success();
	/* FUI-09: префиксные поля лежат ВНУТРИ config — узел без описания
	 * (ручной конструктор) непроходим для среза; обходчик откажет тем же
	 * ERR_CONFIG_MISSING, что и до precheck. */
	if (!forma_ui_config_present(node)) return forma_ui_success();
	FormaUINodeCommon common = forma_ui_node_common(node);
	if (common.meta_titlebar_self) {
		if (*claimed) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_META);
		*claimed = true;
	}
	if (!common.children) return forma_ui_success();
	for (size_t i = 0; i < common.children->count; i++) {
		FormaUIResult result = forma_ui_validate_titlebar(common.children->items[i], depth + 1, (uint32_t)i, claimed);
		if (!forma_ui_ok(result)) return result;
	}
	return forma_ui_success();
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
	 * возвращает native decorations.
	 * FUI-27: в одной декларативной сессии — максимум одно декларативное
	 * объявление, повтор через границу компонента отклоняется ERR_META
	 * (предел описания уже покрыт forma_ui_validate_titlebar); перекрывание
	 * в отдельных вызовах сохраняет императивную replace-семантику —
	 * маркер сессии сбрасывается на старте build/add/popup верхнего уровня. */
	if (common.meta_titlebar_self) {
		if (window->ui_titlebar_claim)
			return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_META);
		if (!forma_window_set_custom_titlebar(window, widget))
			return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
		window->ui_titlebar_claim = forma_object_id(&widget->object);
	}
	if (common.events && !forma_ui_register_events(widget, common.events))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_EVENT);
	/* FUI-05 (V-A): .out внутри component-колбэка пишется синхронно, но
	 * только после регистрации слота в сессионном журнале: запись живёт в
	 * стеке внешней сессии (отложенных записей нет — исходный UAF-путь
	 * невозможен), а отказ компонента/сессии обнулит слот по журналу.
	 * Регистрация не удалась (OOM) — слот не трогается, узел отказывается. */
	if (common.out) {
		if (window->ui_component_depth && !forma_ui_journal_add(window, common.out))
			return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_PROPERTY);
		*common.out = widget;
	}

	if (!common.children) return forma_ui_success();
	/* FUI-16: .children у узла kind, который детей не принимает,
	 * отклоняется на самом узле (его kind/depth/child_index), а не на
	 * первом ребёнке с чужим индексом — диагностика указывает на
	 * настоящий источник ошибки. */
	if (!widget->klass || !widget->klass->accepts_children)
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_ADD);
	for (size_t i = 0; i < common.children->count; i++) {
		FormaUIResult result = forma_ui_child(window, common.children->items[i], widget, depth + 1, (uint32_t)i);
		if (!forma_ui_ok(result)) return result;
	}
	return forma_ui_success();
}

/* Материализует один дочерний узел под parent. */
static FormaUIResult forma_ui_child(FormaWindow *window, const FormaUINode *node, FormaWidget *parent, uint32_t depth, uint32_t child_index) {
	if (!node) return forma_ui_fail(FORMA_UI_NONE, depth, child_index, FORMA_UI_ERR_NULL);
	if (depth >= FORMA_UI_MAX_DEPTH) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_DEPTH);
	if (!forma_ui_kind_valid(node->kind)) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_KIND);

	if (node->kind == FORMA_UI_COMPONENT) {
		if (!forma_ui_config_present(node))
			return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, FORMA_UI_ERR_CONFIG_MISSING);
		/* FUI-04: граница колбэка — снапшот поддерева parent до входа +
		 * watermark ObjectId (R1) + курсор журнала out-слотов (V-A).
		 * S07: вложенная сборка продолжают общий бюджет рекурсии;
		 * tree-мутации колбэка отложены scope'ом сессии. */
		FormaUISnapshot snap = {.ok = true, .watermark = forma_runtime_peek_object_id()};
		size_t out_cursor = window->ui_out_count;
		FormaNodeIndex pnode = forma_tree_find(&window->tree,
			forma_object_id(&parent->object));
		if (pnode != FORMA_NODE_INVALID &&
			!forma_tree_is_pending_delete(&window->tree, pnode))
			forma_ui_snapshot_node(&snap, window, pnode, 0);
		else
			snap.ok = false;
		window->ui_build_depth++;
		window->ui_component_depth++;
		const FormaUIComponent *component = node->component->component;
		FormaUIResult nested = component->build(parent, component->userdata);
		window->ui_component_depth--;
		window->ui_build_depth--;
		if (!forma_ui_ok(nested)) {
			/* FUI-05 (V-A): слоты, записанные колбэком, не переживают его
			 * отказ — обнуляются по курсору входа независимо от результата
			 * tree-отката (так же внешняя сессия обнуляет .out у живых
			 * после abort виджетов). */
			forma_ui_journal_clear(window, out_cursor);
			/* FUI-04 (R1): уничтожается только верифицированное содержимое
			 * колбэка — хвостовые узлы с ObjectId >= watermark. Виджет,
			 * перемещённый в хвост re-parent'ом (предсуществующий id), или
			 * рассогласование обхода отменяют откат целиком (дерево
			 * остаётся как после колбэка) с diag value=4/value=2. */
			bool rolled = false;
			uint32_t reason = 2;
			if (snap.ok && pnode != FORMA_NODE_INVALID) {
				size_t cursor = 0;
				int v = forma_ui_verify_node(&snap, window, pnode, &cursor, 0);
				if (v == 0 && cursor == snap.count) {
					cursor = 0;
					rolled = forma_ui_truncate_node(&snap, window, pnode, &cursor, 0) &&
						cursor == snap.count;
					reason = 2;
				} else {
					reason = v == 2 ? 4 : 2;
				}
			}
			if (!rolled)
				forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
					FORMA_DIAG_REASON_UI_BUILD_ROLLBACK,
					forma_object_id(&parent->object), reason);
			free(snap.entries);
			return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, FORMA_UI_ERR_COMPONENT);
		}
		free(snap.entries);
		if (!forma_ui_parent_valid(window, parent)) {
			/* FUI-17 (вариант A): колбэк вернул успех, но родитель потерян —
			 * «компонент-функция вернула неудачу» здесь буквально ложен.
			 * Точные существующие коды: корень потерян — установка корня
			 * не удержана (ROOT_INSTALL), иначе — add отклонён (родитель
			 * недоступен). Уничтожение окна колбэком — отказ, causally
			 * принадлежащий компоненте: код сохраняется. */
			FormaUIError loss;
			if (window->destroy_pending) loss = FORMA_UI_ERR_COMPONENT;
			else if (parent == forma_window_get_root(window)) loss = FORMA_UI_ERR_ROOT_INSTALL;
			else loss = FORMA_UI_ERR_ADD;
			if (loss != FORMA_UI_ERR_COMPONENT)
				forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
					FORMA_DIAG_REASON_UI_BUILD_ROLLBACK,
					forma_object_id(&parent->object), 5);
			return forma_ui_fail(FORMA_UI_COMPONENT, depth, child_index, loss);
		}
		return forma_ui_success();
	}

	if (!forma_ui_config_present(node)) return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_CONFIG_MISSING);
	/* S07: предыдущий сосед-компонента мог удалить родителя (отложено до
	 * конца сессии) — дальнейшие дети под него не добавляются. */
	if (!forma_ui_parent_valid(window, parent))
		return forma_ui_fail(node->kind, depth, child_index, FORMA_UI_ERR_ADD);

	/* FUI-16: родитель-лист (accepts_children == false) отклоняется до
	 * create/discard-карусели: отказ классифицируется по родителю (diag
	 * PARENT_INVALID с его ObjectId), а не по уже созданному child. */
	if (!parent->klass || !parent->klass->accepts_children)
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

/* FUI-35: сброс root при откате под контролем результата. Отказ set_root
 * (окно умерло, кадр, scope) означал бы, что окно осталось указывать на
 * уничтоженное откатом дерево — молча не игнорируется: вторичная запись
 * value=1 (легенда в forma/diag.h). Обход гейтов не практикуется. */
static void forma_ui_reset_root(FormaWindow *window, FormaObjectId root_id) {
	if (forma_window_set_root(window, NULL)) return;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
		FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, root_id, 1);
}

FormaUIResult forma_ui_build(FormaWindow *window, const FormaUINode *root) {
	/* Thread-отказ идёт через собственный recorded-путь forma_ui_fail
	 * (UI_ERR_THREAD): централизованный макрос добавил бы второй
	 * WRONG_THREAD-записи на тот же отказ. */
	if (forma_ui_thread_reject())
		return (FormaUIResult){.error = FORMA_UI_ERR_THREAD, .kind = FORMA_UI_NONE};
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
	/* FUI-27: старт новой декларативной сессии — маркер titlebar-объявления
	 * живёт только в её пределах (вложенный build отклонён гейтом выше). */
	window->ui_titlebar_claim = 0;

	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(root, 0, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		forma_ui_clear_out(root, 0);
		/* Паритет семантики отката (проверяет test_ui deep_nesting): провал
		 * build оставляет окно без корня, включая провал preflight до
		 * создания виджетов. forma_ui_add в отличие от build корень не
		 * трогает. */
		forma_ui_reset_root(window, 0);
		return precheck;
	}

	FormaWidget *root_widget = forma_ui_create(window, root);
	if (!root_widget) {
		/* FUI-37 (паритет с отказами forma_ui_add): заполненные .out
		 * очищаются на любом отказе build; прежнее дерево на этом шаге
		 * сохранено — отказ до установки корня его не касался. */
		forma_ui_clear_out(root, 0);
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_CREATE);
	}
	if (!forma_window_set_root(window, root_widget)) {
		(void)forma_widget_destroy(root_widget);
		forma_ui_clear_out(root, 0);
		return forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
	}

	/* Id корня захватывается до сессии: колбэки компонент могут удалить
	 * корень, а scope_end закоммитит удаление и освободит виджет. */
	FormaObjectId root_id = forma_object_id(&root_widget->object);
	window->ui_build_depth = 1;
	forma_tree_mutation_scope_begin(&window->tree);
	FormaUIResult result = forma_ui_apply_node(window, root, root_widget, 0, 0);
	bool root_alive = forma_ui_parent_valid(window, root_widget);
	bool failed = !forma_ui_ok(result) || !root_alive;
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
		forma_ui_reset_root(window, root_id);
		/* FUI-05 (V-A): внешняя сессия отказала — все записанные в ней
		 * компонент-слоты обнуляются (дескрипторы колбэков уже мертвы,
		 * clear_out их не покрывает) и журнал освобождается. */
		forma_ui_journal_clear(window, 0);
		forma_ui_journal_release(window);
		forma_ui_clear_out(root, 0);
		result.root = NULL;
		/* FUI-17 (вариант A): корень потерян в ходе сессии, а не
		 * «компонент-функция вернула неудачу» — отказ компонента уже
		 * отмечен собственным ERR_COMPONENT в result. Точная группа
		 * существующего кода: установка корня не удержана (rollback
		 * записан выше, терминал несёт код в value). Сюда же — обход
		 * отвердел generic ERR_ADD («родитель недоступен») где-то в
		 * цепочке под удалённым корнем: доминирующий факт для всей
		 * сборки — корень не удержан. */
		if (forma_ui_ok(result) || (!root_alive && result.error == FORMA_UI_ERR_ADD))
			result = forma_ui_fail(root->kind, 0, 0, FORMA_UI_ERR_ROOT_INSTALL);
		/* Терминальная запись операции: value = FormaUIError первичной
		 * ошибки (легенда в forma/diag.h). */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_UI,
			FORMA_DIAG_REASON_UI_BUILD_FAILED, root_id, (uint32_t)result.error);
		return result;
	}
	forma_ui_journal_release(window);
	return (FormaUIResult){.error = FORMA_UI_OK, .kind = FORMA_UI_NONE, .root = root_widget};
}

static FormaUIResult forma_ui_add_impl(FormaWidget *parent, const FormaUINode *node);

FormaUIResult forma_ui_add(FormaWidget *parent, const FormaUINode *node) {
	/* FUI-19: add получает op-контекст наравне с build — отказы коррелируются
	 * отдельной операцией, parent-ссылка ведёт к внешней сессии (вложенный
	 * add из component-колбэка). Thread-отказ — каноническая форма API-49. */
	if (forma_ui_thread_reject())
		return (FormaUIResult){.error = FORMA_UI_ERR_THREAD, .kind = FORMA_UI_NONE};
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	FormaUIResult result = forma_ui_add_impl(parent, node);
	forma_diag_op_ctx_restore(saved_op);
	return result;
}

static FormaUIResult forma_ui_add_impl(FormaWidget *parent, const FormaUINode *node) {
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
	/* FUI-27: add верхнего уровня — новая декларативная сессия; вложенный
	 * add из component-колбэка остаётся в сессии вызывающей сборки. */
	if (base == 0) window->ui_titlebar_claim = 0;
	bool titlebar_claimed = false;
	FormaUIResult precheck = forma_ui_validate_titlebar(node, base, 0, &titlebar_claimed);
	if (!forma_ui_ok(precheck)) {
		if (precheck.depth >= base) precheck.depth -= base; /* FUI-07 */
		forma_ui_clear_out(node, 0);
		return precheck;
	}
	/* FUI-17: id родителя захватывается до сессии — при parent_lost виджет
	 * уже освобождён коммитом, разыменовывать его нельзя. */
	FormaObjectId parent_id = forma_object_id(&parent->object);
	forma_tree_mutation_scope_begin(&window->tree);
	/* FUI-08: верхний-level add держит сессию открытой на время обхода —
	 * иначе forma_ui_build из component-колбэка проходил гейт :1003
	 * (ui_build_depth==0) и подменял root посреди мутации add. Тот же
	 * idiom, что у popup (base+1 на время сборки, паритет бюджета). */
	window->ui_build_depth = base + 1;
	FormaUIResult result = forma_ui_child(window, node, parent, base, 0);
	bool parent_lost = !forma_ui_parent_valid(window, parent);
	window->ui_build_depth = base;
	forma_tree_mutation_scope_end(&window->tree);
	if (!forma_ui_ok(result)) {
		/* FUI-07: глубина отказа — от корня вызова (0 — сам аргумент node),
		 * как документировано у FormaUIResult; walker считает её от корня
		 * окна (общий бюджет рекурсии) — нормализуем. Ранние отказы add
		 * (гейды, preflight) идут с literal 0 и не затронуты. */
		if (result.depth >= base) result.depth -= base;
		forma_ui_clear_out(node, 0);
		/* FUI-05 (V-A): внешняя сессия (base==0) отказала — журнал
		 * обнуляется целиком и освобождается; вложенный add остаётся
		 * ответственностью границы своего компонента. */
		if (base == 0) {
			forma_ui_journal_clear(window, 0);
			forma_ui_journal_release(window);
		}
		return result;
	}
	if (parent_lost) {
		/* Родитель удалён колбэком: построенный узел уходит вместе с его
		 * subtree при commit; .out указатели не должны пережить это.
		 * FUI-17 (вариант A): родитель потерян — не отказ компоненты;
		 * точный существующий код — add отклонён (родитель недоступен),
		 * первопричина (потеря host в сессии) — SECONDARY-запись
		 * UI_BUILD_ROLLBACK value=5. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
			FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, parent_id, 5);
		forma_ui_clear_out(node, 0);
		if (base == 0) {
			forma_ui_journal_clear(window, 0);
			forma_ui_journal_release(window);
		}
		return forma_ui_fail(node->kind, 0, 0, FORMA_UI_ERR_ADD);
	}
	if (base == 0) forma_ui_journal_release(window);
	return result;
}

static FormaPopup *forma_ui_popup_impl(FormaWindow *window, const FormaPopupConfig *config,
	const FormaUINode *content, FormaUIResult *out_error);

FormaPopup *forma_ui_popup(FormaWindow *window, const FormaPopupConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
	/* Чужой поток: пользовательские указатели (out_error) не
	 * разыменовываются — контракт thread-guard не трогает аргументы;
	 * отказ — каноническая форма API-49 (одна UI_ERR_THREAD-запись).
	 * FUI-19: op-контекст наравне с build/add. */
	if (forma_ui_thread_reject()) return NULL;
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	FormaPopup *popup = forma_ui_popup_impl(window, config, content, out_error);
	forma_diag_op_ctx_restore(saved_op);
	return popup;
}

static FormaPopup *forma_ui_popup_impl(FormaWindow *window, const FormaPopupConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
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
		/* FUI-33: отказ отката не молчит — на владельце destroy всегда true,
		 * false означает потерю согласованности (popup пережил отказ). */
		if (!forma_popup_destroy(popup))
			forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
				FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, 0, 3);
		if (out_error) *out_error = forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_CREATE);
		return NULL;
	}

	/* S07: сессия сборки контента popup — общий бюджет и mutation scope. */
	uint32_t base = window->ui_build_depth;
	/* FUI-27: popup верхнего уровня — новая декларативная сессия. */
	if (base == 0) window->ui_titlebar_claim = 0;
	/* FUI-05 (V-A): курсор журнала на входе — отказ popup откатывает слоты,
	 * записанные его содержимым (вложенные компоненты — в общем журнале). */
	size_t popup_cursor = window->ui_out_count;
	/* FUI-17: id хоста до сессии — при host_lost виджет освобождён коммитом. */
	FormaObjectId host_id = forma_object_id(&host->object);
	window->ui_build_depth = base + 1;
	forma_tree_mutation_scope_begin(&window->tree);
	FormaUIResult result = forma_ui_child(window, content, host, 0, 0);
	bool host_lost = !forma_ui_parent_valid(window, host);
	forma_tree_mutation_scope_end(&window->tree);
	window->ui_build_depth = base;

	if (!forma_ui_ok(result) || host_lost) {
		if (!forma_popup_destroy(popup))
			forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
				FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, 0, 3);
		/* FUI-17 (вариант A): host потерян при успешном обходе — не отказ
		 * компоненты; точный код — add отклонён (хост недоступен),
		 * первопричина — SECONDARY UI_BUILD_ROLLBACK value=5. */
		if (forma_ui_ok(result) && host_lost)
			forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_UI,
				FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, host_id, 5);
		forma_ui_clear_out(content, 0);
		forma_ui_journal_clear(window, popup_cursor);
		if (base == 0) forma_ui_journal_release(window);
		if (out_error) *out_error = forma_ui_ok(result) ? forma_ui_fail(content->kind, 0, 0, FORMA_UI_ERR_ADD) : result;
		return NULL;
	}
	if (base == 0) forma_ui_journal_release(window);
	if (out_error) *out_error = forma_ui_success();
	return popup;
}

static FormaWindow *forma_ui_floatwin_impl(FormaWindow *owner, const FormaFloatWinConfig *config,
	const FormaUINode *content, FormaUIResult *out_error);

FormaWindow *forma_ui_floatwin(FormaWindow *owner, const FormaFloatWinConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
	/* Чужой поток: пользовательские указатели (out_error) не
	 * разыменовываются — контракт thread-guard не трогает аргументы;
	 * отказ — каноническая форма API-49 (одна UI_ERR_THREAD-запись).
	 * FUI-19: op-контекст наравне с build/add. */
	if (forma_ui_thread_reject()) return NULL;
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	FormaWindow *floatwin = forma_ui_floatwin_impl(owner, config, content, out_error);
	forma_diag_op_ctx_restore(saved_op);
	return floatwin;
}

static FormaWindow *forma_ui_floatwin_impl(FormaWindow *owner, const FormaFloatWinConfig *config,
	const FormaUINode *content, FormaUIResult *out_error) {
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
	if (out_error) *out_error = forma_ui_success();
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
