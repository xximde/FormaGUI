#include <math.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_spinner.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

#define FORMA_SPINNER_DEFAULT_MAX_VISIBLE_ITEMS 200
#define FORMA_SPINNER_KEY_ESCAPE 0x1Bu
#define FORMA_SPINNER_DEFAULT_BORDER_WIDTH 1.0f
#define FORMA_SPINNER_DEFAULT_PADDING_X 12.0f
#define FORMA_SPINNER_DEFAULT_PADDING_Y 7.0f
#define FORMA_SPINNER_DEFAULT_RADIUS 7.0f
#define FORMA_SPINNER_DEFAULT_INDICATOR_SIZE 12.0f
#define FORMA_SPINNER_DEFAULT_INDICATOR_SPACING 8.0f
#define FORMA_SPINNER_DEFAULT_POPUP_BORDER_WIDTH 1.0f
#define FORMA_SPINNER_DEFAULT_POPUP_PADDING 4.0f
#define FORMA_SPINNER_DEFAULT_POPUP_OFFSET 4.0f
#define FORMA_SPINNER_DEFAULT_POPUP_RADIUS 7.0f
#define FORMA_SPINNER_DEFAULT_ITEM_HEIGHT 28.0f
#define FORMA_SPINNER_DEFAULT_ITEM_PADDING_X 10.0f
#define FORMA_SPINNER_DEFAULT_ITEM_SPACING 1.0f
#define FORMA_SPINNER_DEFAULT_ITEM_RADIUS 5.0f

/* P09: тестовый хук наблюдаемости — вызывается на каждый реально
 * отрисованный элемент popup (см. forma_spinner_overlay_render). */
void (*forma_spinner_item_render_hook)(size_t index) = NULL;

typedef struct {
	FormaWidget widget;
	char **values;
	size_t value_count;
	size_t selected;
	char *placeholder;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor open_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor border_color;
	float border_width;
	FormaPadding padding;
	FormaHorizontalAlign horizontal_alignment;
	bool disabled;
	FormaColor indicator_color;
	float indicator_size;
	float indicator_spacing;
	FormaColor popup_background;
	FormaColor popup_border_color;
	float popup_border_width;
	FormaPadding popup_padding;
	float popup_offset;
	float popup_rounding;
	FormaColor item_background;
	FormaColor item_hover_background;
	FormaColor item_active_background;
	FormaColor selected_item_background;
	FormaColor item_text_color;
	FormaColor item_hover_text_color;
	FormaColor selected_item_text_color;
	float item_height;
	FormaPadding item_padding;
	float item_spacing;
	float item_rounding;
	size_t max_visible_items;
	FormaOverlayId overlay_id;
	struct nk_style_window saved_window_style;
	struct nk_style_button saved_button_style;
	struct nk_style_scrollbar saved_scrollv_style;
	bool style_saved;
	bool scroll_to_selected;
	FormaSpinnerSelectFn on_select;
	void *userdata;
} FormaSpinner;

typedef struct {
	char **values;
	size_t value_count;
	size_t selected;
	char *placeholder;
	FormaDimensions dimensions;
	FormaColor background;
	float rounding;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor open_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor border_color;
	float border_width;
	FormaPadding padding;
	FormaHorizontalAlign horizontal_alignment;
	bool disabled;
	FormaColor indicator_color;
	float indicator_size;
	float indicator_spacing;
	FormaColor popup_background;
	FormaColor popup_border_color;
	float popup_border_width;
	FormaPadding popup_padding;
	float popup_offset;
	float popup_rounding;
	FormaColor item_background;
	FormaColor item_hover_background;
	FormaColor item_active_background;
	FormaColor selected_item_background;
	FormaColor item_text_color;
	FormaColor item_hover_text_color;
	FormaColor selected_item_text_color;
	float item_height;
	FormaPadding item_padding;
	float item_spacing;
	float item_rounding;
	size_t max_visible_items;
	FormaConstraints constraints;
} FormaSpinnerState;

static const FormaWidgetClass forma_spinner_class;

static FormaColor forma_spinner_default_background(void) { return forma_color_rgb(39, 41, 49); }
static FormaColor forma_spinner_default_hover_background(void) { return forma_color_rgb(45, 48, 57); }
static FormaColor forma_spinner_default_active_background(void) { return forma_color_rgb(34, 36, 44); }
static FormaColor forma_spinner_default_open_background(void) { return forma_color_rgb(34, 36, 44); }
static FormaColor forma_spinner_default_text_color(void) { return forma_color_rgb(232, 235, 243); }
static FormaColor forma_spinner_default_placeholder_color(void) { return forma_color_rgb(145, 150, 164); }
static FormaColor forma_spinner_default_border_color(void) { return forma_color_rgb(57, 60, 70); }
static FormaColor forma_spinner_default_indicator_color(void) { return forma_color_rgb(145, 150, 164); }
static FormaColor forma_spinner_default_popup_background(void) { return forma_color_rgb(30, 31, 37); }
static FormaColor forma_spinner_default_popup_border_color(void) { return forma_color_rgb(57, 60, 70); }
static FormaColor forma_spinner_default_item_background(void) { return forma_color_rgb(30, 31, 37); }
static FormaColor forma_spinner_default_item_hover_background(void) { return forma_color_rgb(45, 48, 57); }
static FormaColor forma_spinner_default_item_active_background(void) { return forma_color_rgb(55, 86, 135); }
static FormaColor forma_spinner_default_selected_item_background(void) { return forma_color_rgb(40, 52, 76); }
static FormaColor forma_spinner_default_item_text_color(void) { return forma_color_rgb(225, 228, 236); }
static FormaColor forma_spinner_default_item_hover_text_color(void) { return forma_color_rgb(240, 242, 248); }
static FormaColor forma_spinner_default_selected_item_text_color(void) { return forma_color_rgb(240, 244, 250); }

static char *forma_spinner_copy_text(const char *text) {
	if (!text) text = "";
	size_t length = strlen(text);
	if (length > INT_MAX) return NULL;
	size_t size = length + 1;
	char *copy = malloc(size);
	if (!copy) return NULL;
	memcpy(copy, text, size);
	return copy;
}

static void forma_spinner_free_values(char **values, size_t count) {
	if (!values) return;
	for (size_t i = 0; i < count; i++) free(values[i]);
	free(values);
}

static char **forma_spinner_copy_values(const char *const *values, size_t count) {
	if (!count || !values || count > SIZE_MAX / sizeof(char *)) return NULL;
	char **copy = calloc(count, sizeof(*copy));
	if (!copy) return NULL;

	for (size_t i = 0; i < count; i++) {
		if (!values[i]) {
			forma_spinner_free_values(copy, count);
			return NULL;
		}
		copy[i] = forma_spinner_copy_text(values[i]);
		if (!copy[i]) {
			forma_spinner_free_values(copy, count);
			return NULL;
		}
	}
	return copy;
}

static FormaSpinner *forma_spinner_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_spinner_class ? (FormaSpinner *)widget : NULL; }
static const FormaSpinner *forma_spinner_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_spinner_class ? (const FormaSpinner *)widget : NULL; }
static bool forma_spinner_alignment_valid(FormaHorizontalAlign alignment) {
	switch (alignment) {
		case FORMA_HORIZONTAL_ALIGN_UNSET:
		case FORMA_HORIZONTAL_ALIGN_LEFT:
		case FORMA_HORIZONTAL_ALIGN_CENTER:
		case FORMA_HORIZONTAL_ALIGN_RIGHT: return true;
		default: return false;
	}
}

static bool forma_spinner_config_valid(const FormaSpinnerConfig *config) {
	if (!config) return false;
	if (config->values.set) {
		if (config->values.count && !config->values.items) return false;
		if (!config->values.count && config->values.items) return false;
		for (size_t i = 0; i < config->values.count; i++) if (!config->values.items[i]) return false;
	}
	if (config->placeholder.set && config->placeholder.value && strlen(config->placeholder.value) > INT_MAX - 1) return false;
	if (!forma_spinner_alignment_valid(config->horizontal_alignment)) return false;
	if (!forma_metric_nonnegative_valid(config->border.width) || !forma_padding_nonnegative_valid(config->padding) ||
		!forma_rounding_nonnegative_valid(config->rounding) || !forma_metric_nonnegative_valid(config->indicator_size) || !forma_metric_nonnegative_valid(config->indicator_spacing) ||
		!forma_metric_nonnegative_valid(config->popup_border.width) || !forma_padding_nonnegative_valid(config->popup_padding) || !forma_metric_nonnegative_valid(config->popup_offset) ||
		!forma_rounding_nonnegative_valid(config->popup_rounding) || !forma_metric_nonnegative_valid(config->item_height) || !forma_padding_nonnegative_valid(config->item_padding) ||
		!forma_metric_nonnegative_valid(config->item_spacing) || !forma_rounding_nonnegative_valid(config->item_rounding)) return false;
	if (forma_metric_is_set(config->indicator_size) && config->indicator_size.value <= 0.0f) return false;
	if (forma_metric_is_set(config->item_height) && config->item_height.value <= 0.0f) return false;
	if (forma_count_is_set(config->max_visible_items) && config->max_visible_items.value == 0) return false;
	return true;
}

static void forma_spinner_state_from_spinner(const FormaSpinner *spinner, FormaSpinnerState *state) {
	*state = (FormaSpinnerState){
		.values = spinner->values,
		.value_count = spinner->value_count,
		.selected = spinner->selected,
		.placeholder = spinner->placeholder,
		.dimensions = spinner->widget.dimensions,
		.background = spinner->widget.background,
		.rounding = spinner->widget.rounding,
		.hover_background = spinner->hover_background,
		.active_background = spinner->active_background,
		.open_background = spinner->open_background,
		.text_color = spinner->text_color,
		.placeholder_color = spinner->placeholder_color,
		.border_color = spinner->border_color,
		.border_width = spinner->border_width,
		.padding = spinner->padding,
		.horizontal_alignment = spinner->horizontal_alignment,
		.disabled = spinner->disabled,
		.indicator_color = spinner->indicator_color,
		.indicator_size = spinner->indicator_size,
		.indicator_spacing = spinner->indicator_spacing,
		.popup_background = spinner->popup_background,
		.popup_border_color = spinner->popup_border_color,
		.popup_border_width = spinner->popup_border_width,
		.popup_padding = spinner->popup_padding,
		.popup_offset = spinner->popup_offset,
		.popup_rounding = spinner->popup_rounding,
		.item_background = spinner->item_background,
		.item_hover_background = spinner->item_hover_background,
		.item_active_background = spinner->item_active_background,
		.selected_item_background = spinner->selected_item_background,
		.item_text_color = spinner->item_text_color,
		.item_hover_text_color = spinner->item_hover_text_color,
		.selected_item_text_color = spinner->selected_item_text_color,
		.item_height = spinner->item_height,
		.item_padding = spinner->item_padding,
		.item_spacing = spinner->item_spacing,
		.item_rounding = spinner->item_rounding,
		.max_visible_items = spinner->max_visible_items,
		.constraints = forma_widget_stored_constraints(&spinner->widget)
	};
}

static void forma_spinner_state_defaults(FormaSpinnerState *state) {
	*state = (FormaSpinnerState){
		.selected = FORMA_SPINNER_NO_SELECTION,
		.placeholder = NULL,
		.dimensions = {.width = forma_size_auto(), .height = forma_size_auto()},
		.background = forma_spinner_default_background(),
		.rounding = FORMA_SPINNER_DEFAULT_RADIUS,
		.hover_background = forma_spinner_default_hover_background(),
		.active_background = forma_spinner_default_active_background(),
		.open_background = forma_spinner_default_open_background(),
		.text_color = forma_spinner_default_text_color(),
		.placeholder_color = forma_spinner_default_placeholder_color(),
		.border_color = forma_spinner_default_border_color(),
		.border_width = FORMA_SPINNER_DEFAULT_BORDER_WIDTH,
		.padding = forma_padding_xy(FORMA_SPINNER_DEFAULT_PADDING_X, FORMA_SPINNER_DEFAULT_PADDING_Y),
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT,
		.disabled = false,
		.indicator_color = forma_spinner_default_indicator_color(),
		.indicator_size = FORMA_SPINNER_DEFAULT_INDICATOR_SIZE,
		.indicator_spacing = FORMA_SPINNER_DEFAULT_INDICATOR_SPACING,
		.popup_background = forma_spinner_default_popup_background(),
		.popup_border_color = forma_spinner_default_popup_border_color(),
		.popup_border_width = FORMA_SPINNER_DEFAULT_POPUP_BORDER_WIDTH,
		.popup_padding = forma_padding(FORMA_SPINNER_DEFAULT_POPUP_PADDING),
		.popup_offset = FORMA_SPINNER_DEFAULT_POPUP_OFFSET,
		.popup_rounding = FORMA_SPINNER_DEFAULT_POPUP_RADIUS,
		.item_background = forma_spinner_default_item_background(),
		.item_hover_background = forma_spinner_default_item_hover_background(),
		.item_active_background = forma_spinner_default_item_active_background(),
		.selected_item_background = forma_spinner_default_selected_item_background(),
		.item_text_color = forma_spinner_default_item_text_color(),
		.item_hover_text_color = forma_spinner_default_item_hover_text_color(),
		.selected_item_text_color = forma_spinner_default_selected_item_text_color(),
		.item_height = FORMA_SPINNER_DEFAULT_ITEM_HEIGHT,
		.item_padding = forma_padding_xy(FORMA_SPINNER_DEFAULT_ITEM_PADDING_X, 0.0f),
		.item_spacing = FORMA_SPINNER_DEFAULT_ITEM_SPACING,
		.item_rounding = FORMA_SPINNER_DEFAULT_ITEM_RADIUS,
		.max_visible_items = FORMA_SPINNER_DEFAULT_MAX_VISIBLE_ITEMS
	};
}

static bool forma_spinner_prepare_state(const FormaSpinner *spinner, const FormaSpinnerConfig *config, bool creating, FormaSpinnerState *state, char ***new_values, char **new_placeholder) {
	if (!forma_spinner_config_valid(config)) return false;
	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (creating) forma_spinner_state_defaults(state);
	else forma_spinner_state_from_spinner(spinner, state);

	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;
	if (!forma_widget_constraints_state_valid(state->constraints)) return false;

	*new_values = NULL;
	*new_placeholder = NULL;

	if (config->values.set) {
		if (config->values.count) {
			*new_values = forma_spinner_copy_values(config->values.items, config->values.count);
			if (!*new_values) return false;
		}
		state->values = *new_values;
		state->value_count = config->values.count;
		state->selected = FORMA_SPINNER_NO_SELECTION;
	}

	if (config->selected.set) {
		if (config->selected.index != FORMA_SPINNER_NO_SELECTION && config->selected.index >= state->value_count) {
			forma_spinner_free_values(*new_values, config->values.set ? config->values.count : 0);
			*new_values = NULL;
			return false;
		}
		state->selected = config->selected.index;
	}

	if (config->placeholder.set) {
		if (config->placeholder.value) {
			*new_placeholder = forma_spinner_copy_text(config->placeholder.value);
			if (!*new_placeholder) {
				forma_spinner_free_values(*new_values, config->values.set ? config->values.count : 0);
				*new_values = NULL;
				return false;
			}
		}
		state->placeholder = *new_placeholder;
	}

	if (forma_size_is_set(config->size.width)) state->dimensions.width = config->size.width;
	if (forma_size_is_set(config->size.height)) state->dimensions.height = config->size.height;
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_color_is_set(config->hover_background)) state->hover_background = config->hover_background;
	if (forma_color_is_set(config->active_background)) state->active_background = config->active_background;
	if (forma_color_is_set(config->open_background)) state->open_background = config->open_background;
	if (forma_color_is_set(config->text_color)) state->text_color = config->text_color;
	if (forma_color_is_set(config->placeholder_color)) state->placeholder_color = config->placeholder_color;
	if (forma_color_is_set(config->border.color)) state->border_color = config->border.color;
	if (forma_metric_is_set(config->border.width)) state->border_width = config->border.width.value;
	if (forma_padding_is_set(config->padding)) state->padding = config->padding;
	if (forma_rounding_is_set(config->rounding)) state->rounding = config->rounding.value;
	if (config->horizontal_alignment != FORMA_HORIZONTAL_ALIGN_UNSET) state->horizontal_alignment = config->horizontal_alignment;
	if (forma_bool_is_set(config->disabled)) state->disabled = config->disabled.value;
	if (forma_color_is_set(config->indicator_color)) state->indicator_color = config->indicator_color;
	if (forma_metric_is_set(config->indicator_size)) state->indicator_size = config->indicator_size.value;
	if (forma_metric_is_set(config->indicator_spacing)) state->indicator_spacing = config->indicator_spacing.value;
	if (forma_color_is_set(config->popup_background)) state->popup_background = config->popup_background;
	if (forma_color_is_set(config->popup_border.color)) state->popup_border_color = config->popup_border.color;
	if (forma_metric_is_set(config->popup_border.width)) state->popup_border_width = config->popup_border.width.value;
	if (forma_padding_is_set(config->popup_padding)) state->popup_padding = config->popup_padding;
	if (forma_metric_is_set(config->popup_offset)) state->popup_offset = config->popup_offset.value;
	if (forma_rounding_is_set(config->popup_rounding)) state->popup_rounding = config->popup_rounding.value;
	if (forma_color_is_set(config->item_background)) state->item_background = config->item_background;
	if (forma_color_is_set(config->item_hover_background)) state->item_hover_background = config->item_hover_background;
	if (forma_color_is_set(config->item_active_background)) state->item_active_background = config->item_active_background;
	if (forma_color_is_set(config->selected_item_background)) state->selected_item_background = config->selected_item_background;
	if (forma_color_is_set(config->item_text_color)) state->item_text_color = config->item_text_color;
	if (forma_color_is_set(config->item_hover_text_color)) state->item_hover_text_color = config->item_hover_text_color;
	if (forma_color_is_set(config->selected_item_text_color)) state->selected_item_text_color = config->selected_item_text_color;
	if (forma_metric_is_set(config->item_height)) state->item_height = config->item_height.value;
	if (forma_padding_is_set(config->item_padding)) state->item_padding = config->item_padding;
	if (forma_metric_is_set(config->item_spacing)) state->item_spacing = config->item_spacing.value;
	if (forma_rounding_is_set(config->item_rounding)) state->item_rounding = config->item_rounding.value;
	if (forma_count_is_set(config->max_visible_items)) state->max_visible_items = config->max_visible_items.value;
	return true;
}

static void forma_spinner_commit_state(FormaSpinner *spinner, const FormaSpinnerState *state) {
	spinner->values = state->values;
	spinner->value_count = state->value_count;
	spinner->selected = state->selected;
	spinner->placeholder = state->placeholder;
	spinner->hover_background = state->hover_background;
	spinner->active_background = state->active_background;
	spinner->open_background = state->open_background;
	spinner->text_color = state->text_color;
	spinner->placeholder_color = state->placeholder_color;
	spinner->border_color = state->border_color;
	spinner->border_width = state->border_width;
	spinner->padding = state->padding;
	spinner->horizontal_alignment = state->horizontal_alignment;
	spinner->disabled = state->disabled;
	spinner->indicator_color = state->indicator_color;
	spinner->indicator_size = state->indicator_size;
	spinner->indicator_spacing = state->indicator_spacing;
	spinner->popup_background = state->popup_background;
	spinner->popup_border_color = state->popup_border_color;
	spinner->popup_border_width = state->popup_border_width;
	spinner->popup_padding = state->popup_padding;
	spinner->popup_offset = state->popup_offset;
	spinner->popup_rounding = state->popup_rounding;
	spinner->item_background = state->item_background;
	spinner->item_hover_background = state->item_hover_background;
	spinner->item_active_background = state->item_active_background;
	spinner->selected_item_background = state->selected_item_background;
	spinner->item_text_color = state->item_text_color;
	spinner->item_hover_text_color = state->item_hover_text_color;
	spinner->selected_item_text_color = state->selected_item_text_color;
	spinner->item_height = state->item_height;
	spinner->item_padding = state->item_padding;
	spinner->item_spacing = state->item_spacing;
	spinner->item_rounding = state->item_rounding;
	spinner->max_visible_items = state->max_visible_items;
	forma_widget_constraints_apply(&spinner->widget, &state->constraints);
	if (spinner->disabled || !spinner->value_count) forma_overlay_set_open(&spinner->widget.window->overlays, spinner->overlay_id, false);
}

static const char *forma_spinner_display_text(const FormaSpinner *spinner, bool *placeholder) {
	if (spinner->selected != FORMA_SPINNER_NO_SELECTION && spinner->selected < spinner->value_count) {
		if (placeholder) *placeholder = false;
		return spinner->values[spinner->selected];
	}
	if (placeholder) *placeholder = true;
	return spinner->placeholder ? spinner->placeholder : "";
}

static void forma_spinner_destroy(FormaWidget *widget) {
	FormaSpinner *spinner = (FormaSpinner *)widget;
	if (spinner->overlay_id) forma_overlay_remove(&widget->window->overlays, spinner->overlay_id);
	forma_spinner_free_values(spinner->values, spinner->value_count);
	free(spinner->placeholder);
	free(spinner);
}

static FormaWidgetSize forma_spinner_measure(FormaWidget *widget, void *context) {
	FormaSpinner *spinner = (FormaSpinner *)widget;
	struct nk_context *nk = context;
	if (!nk || !nk->style.font || !nk->style.font->width) return (FormaWidgetSize){0};

	const struct nk_user_font *font = nk->style.font;
	bool placeholder;
	const char *text = forma_spinner_display_text(spinner, &placeholder);
	(void)placeholder;

	float text_width = font->width(font->userdata, font->height, text, (int)strlen(text));
	float width = spinner->padding.left + text_width + spinner->indicator_spacing + spinner->indicator_size + spinner->padding.right;
	float height = font->height + spinner->padding.top + spinner->padding.bottom;
	return (FormaWidgetSize){.width = width, .height = height};
}

static struct nk_color forma_spinner_nk_color(FormaColor color) { return forma_nuklear_color(color); }

static void forma_spinner_draw_trigger(FormaSpinner *spinner, struct nk_context *nk, struct nk_rect bounds, bool hovered, bool pressed) {
	struct nk_command_buffer *canvas = forma_scope_canvas(spinner->widget.window);
	if (!canvas || !nk->style.font) return;
	/* nk_widget int-truncates bounds; the trigger text would still draw at
	 * full font height outside a sub-1.0 slot. */
	if ((int)bounds.w <= 0 || (int)bounds.h <= 0) return;

	bool open = forma_overlay_is_open(&spinner->widget.window->overlays, spinner->overlay_id);
	FormaColor background_color = spinner->widget.background;
	if (!spinner->disabled) {
		if (open) background_color = spinner->open_background;
		else if (pressed) background_color = spinner->active_background;
		else if (hovered) background_color = spinner->hover_background;
	}

	float radius = fminf(spinner->widget.rounding, bounds.h * 0.5f);
	struct nk_color background = forma_nuklear_disabled(forma_spinner_nk_color(background_color), spinner->disabled);
	nk_fill_rect(canvas, bounds, radius, background);
	if (spinner->border_width > 0.0f) {
		/* VQ-06: stroke центрируется на пути — без инсетта внешняя половина
		 * толщины рисовалась за пределами bounds widget'а и упиралась в
		 * соседнюю ячейку. */
		float border_inset = spinner->border_width * 0.5f;
		struct nk_rect border = nk_rect(bounds.x + border_inset, bounds.y + border_inset,
			fmaxf(0.0f, bounds.w - border_inset * 2.0f), fmaxf(0.0f, bounds.h - border_inset * 2.0f));
		float border_radius = fminf(radius, border.h * 0.5f);
		if (border.w > 0.0f && border.h > 0.0f) nk_stroke_rect(canvas, border, border_radius, spinner->border_width, forma_nuklear_disabled(forma_spinner_nk_color(spinner->border_color), spinner->disabled));
	}

	float inset = spinner->border_width + spinner->padding.right;
	float available_height = fmaxf(0.0f, bounds.h - 2.0f * spinner->border_width - spinner->padding.top - spinner->padding.bottom);
	float size = fminf(spinner->indicator_size, available_height);
	float indicator_right = bounds.x + bounds.w - inset;
	float center_x = indicator_right - size * 0.5f;
	float center_y = bounds.y + bounds.h * 0.5f;
	float half_width = size * 0.5f;
	float half_height = size * 0.25f;
	float direction = open ? -1.0f : 1.0f;

	if (size > 0.0f) {
		float thickness = fmaxf(1.0f, size / 7.0f);
		struct nk_color color = forma_nuklear_disabled(forma_spinner_nk_color(spinner->indicator_color), spinner->disabled);
		nk_stroke_line(canvas, center_x - half_width, center_y - direction * half_height, center_x, center_y + direction * half_height, thickness, color);
		nk_stroke_line(canvas, center_x, center_y + direction * half_height, center_x + half_width, center_y - direction * half_height, thickness, color);
	}

	bool placeholder;
	const char *text = forma_spinner_display_text(spinner, &placeholder);
	int text_length = (int)strlen(text);
	float text_left = bounds.x + spinner->border_width + spinner->padding.left;
	float text_right = indicator_right - size - spinner->indicator_spacing;
	float text_width = fmaxf(0.0f, text_right - text_left);
	float font_height = nk->style.font->height;
	float text_y = bounds.y + (bounds.h - font_height) * 0.5f;
	if (text_width <= 0.0f || !text_length) return;

	float measured = nk->style.font->width(nk->style.font->userdata, font_height, text, text_length);
	float text_x = text_left;
	if (spinner->horizontal_alignment == FORMA_HORIZONTAL_ALIGN_CENTER && measured < text_width) text_x += (text_width - measured) * 0.5f;
	else if (spinner->horizontal_alignment == FORMA_HORIZONTAL_ALIGN_RIGHT && measured < text_width) text_x += text_width - measured;

	struct nk_rect text_bounds = nk_rect(text_x, text_y, text_width - (text_x - text_left), font_height);
	FormaColor text_color = placeholder ? spinner->placeholder_color : spinner->text_color;
	nk_draw_text(canvas, text_bounds, text, text_length, nk->style.font, background, forma_nuklear_disabled(forma_spinner_nk_color(text_color), spinner->disabled));
}

static float forma_spinner_content_height(const FormaSpinner *spinner, size_t count) {
	float pad_y = spinner->popup_padding.top + spinner->popup_padding.bottom;
	if (!count) return pad_y;
	return pad_y + spinner->item_height * (float)count + spinner->item_spacing * (float)(count - 1);
}

static float forma_spinner_window_height(const FormaSpinner *spinner, size_t count) {
	return forma_spinner_content_height(spinner, count) + spinner->popup_border_width * 2.0f;
}

static bool forma_spinner_popup_bounds(const FormaSpinner *spinner, struct nk_rect trigger, float viewport_width, float viewport_height, FormaOverlayBounds *bounds, bool *scrollable) {
	if (!bounds || !scrollable || !isfinite(viewport_width) || !isfinite(viewport_height) || viewport_width <= 0.0f || viewport_height <= 0.0f || trigger.w <= 0.0f) return false;

	size_t visible = spinner->value_count < spinner->max_visible_items ? spinner->value_count : spinner->max_visible_items;
	float full_height = forma_spinner_window_height(spinner, spinner->value_count);
	float desired_height = forma_spinner_window_height(spinner, visible);
	float below_top = trigger.y + trigger.h + spinner->popup_offset;
	float below_space = fmaxf(0.0f, viewport_height - below_top);
	float above_bottom = trigger.y - spinner->popup_offset;
	float above_space = fmaxf(0.0f, above_bottom);
	bool above = below_space < desired_height && (above_space >= desired_height || above_space > below_space);
	float available = above ? above_space : below_space;
	if (available < 1.0f) return false;

	float height = fminf(desired_height, available);
	*scrollable = spinner->value_count > visible || full_height > height;

	float top = above ? above_bottom - height : below_top;
	float width = fminf(trigger.w, viewport_width);
	float left = fmaxf(0.0f, fminf(trigger.x, viewport_width - width));
	*bounds = (FormaOverlayBounds){left - trigger.x, top - trigger.y, width, height};
	return true;
}

static void forma_spinner_apply_popup_style(FormaSpinner *spinner, struct nk_context *nk) {
	float scrollbar_width = nk->style.window.scrollbar_size.x - 2.0f * (nk->style.scrollv.border + nk->style.scrollv.padding.x);
	if (!isfinite(scrollbar_width) || scrollbar_width < 1.0f) scrollbar_width = 1.0f;
	float scrollbar_slot = fmaxf(spinner->popup_padding.left + spinner->popup_padding.right, scrollbar_width + 2.0f * nk->style.scrollv.border);
	nk->style.window.fixed_background = nk_style_item_color(forma_spinner_nk_color(spinner->popup_background));
	nk->style.window.background = forma_spinner_nk_color(spinner->popup_background);
	nk->style.window.border_color = forma_spinner_nk_color(spinner->popup_border_color);
	nk->style.window.border = spinner->popup_border_width;
	nk->style.window.rounding = spinner->popup_rounding;
	/* Nuklear применяет vec2 симметрично: сумма сторон вертикального
	 * popup-отступа распределяется поровну; горизонтальный отступ задаётся
	 * явным позиционированием элементов (см. forma_spinner_overlay_render). */
	nk->style.window.padding = nk_vec2(0.0f, (spinner->popup_padding.top + spinner->popup_padding.bottom) * 0.5f);
	nk->style.window.spacing = nk_vec2(0.0f, 0.0f);
	nk->style.window.scrollbar_size.x = scrollbar_slot;
	nk->style.window.scrollbar_size.y = 0.0f;
	nk->style.scrollv.padding.x = fmaxf(0.0f, (scrollbar_slot - scrollbar_width) * 0.5f - nk->style.scrollv.border);
	nk->style.button.normal = nk_style_item_color(forma_spinner_nk_color(spinner->item_background));
	nk->style.button.hover = nk_style_item_color(forma_spinner_nk_color(spinner->item_hover_background));
	nk->style.button.active = nk_style_item_color(forma_spinner_nk_color(spinner->item_active_background));
	nk->style.button.text_normal = forma_spinner_nk_color(spinner->item_text_color);
	nk->style.button.text_hover = forma_spinner_nk_color(spinner->item_hover_text_color);
	nk->style.button.text_active = forma_spinner_nk_color(spinner->item_hover_text_color);
	nk->style.button.border = 0.0f;
	nk->style.button.rounding = spinner->item_rounding;
	nk->style.button.padding = nk_vec2((spinner->item_padding.left + spinner->item_padding.right) * 0.5f, (spinner->item_padding.top + spinner->item_padding.bottom) * 0.5f);
	nk->style.button.text_alignment = NK_TEXT_LEFT;
}

static void forma_spinner_overlay_before(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window;
	FormaSpinner *spinner = userdata;
	spinner->saved_window_style = nk->style.window;
	spinner->saved_button_style = nk->style.button;
	spinner->saved_scrollv_style = nk->style.scrollv;
	spinner->style_saved = true;
	forma_spinner_apply_popup_style(spinner, nk);
}

static void forma_spinner_overlay_after(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window;
	FormaSpinner *spinner = userdata;
	if (!spinner->style_saved) return;
	nk->style.scrollv = spinner->saved_scrollv_style;
	nk->style.button = spinner->saved_button_style;
	nk->style.window = spinner->saved_window_style;
	spinner->style_saved = false;
}

static void forma_spinner_overlay_render(FormaWindow *window, struct nk_context *nk, void *userdata) {
	FormaSpinner *spinner = userdata;
	if (spinner->disabled || !spinner->value_count) {
		forma_overlay_set_open(&window->overlays, spinner->overlay_id, false);
		return;
	}
	if (spinner->scroll_to_selected) {
		spinner->scroll_to_selected = false;

		float content_height = forma_scope_content_region(window).height;
		float stride = spinner->item_height + spinner->item_spacing;
		size_t visible = 1;

		if (content_height > 0.0f && stride > 0.0f) {
			float rows = floorf((content_height + spinner->item_spacing) / stride);
			if (rows >= 1.0f) {
				/* H02: item_height валиден при любом finite > 0, крошечный
				 * stride даёт rows до inf; float→size_t вне диапазона — UB.
				 * Кламп до value_count до конверсии, семантика прежняя
				 * (после конверсии всё равно клампится тем же значением). */
				float max_rows = (float)spinner->value_count;
				if (rows > max_rows) rows = max_rows;
				visible = (size_t)rows;
			}
		}
		if (visible > spinner->value_count) visible = spinner->value_count;

		size_t first = 0;
		if (spinner->selected != FORMA_SPINNER_NO_SELECTION && spinner->selected < spinner->value_count && visible && spinner->selected >= visible)
			first = spinner->selected - visible + 1;

		double offset = (double)first * (double)stride;
		forma_scope_set_scroll(window, 0,
			offset >= (double)UINT_MAX ? UINT_MAX : (unsigned)offset);
	}
	bool scrollable = forma_scope_scrollable(window);
	float pad_x = (spinner->popup_padding.left + spinner->popup_padding.right) * 0.5f;
	float pad_y = (spinner->popup_padding.top + spinner->popup_padding.bottom) * 0.5f;
	float content_width = forma_scope_content_region(window).width;
	float scrollbar_slot = nk->style.window.scrollbar_size.x;
	float item_width = fmaxf(0.0f, content_width - pad_x - (scrollable ? fmaxf(0.0f, pad_x - scrollbar_slot) : pad_x));
	float stride = spinner->item_height + spinner->item_spacing;
	float space_height = spinner->item_height * (float)spinner->value_count + spinner->item_spacing * (float)(spinner->value_count - 1) + pad_y;

	/* P09: рендер только видимого интервала строк. Элементы вне окна
	 * недостижимы для ввода (панель обрезает) и вырезаются клипом — полный
	 * проход O(value_count) делал работу открытого popup растущей с числом
	 * опций при фиксированной высоте. Клавиатурной навигации у popup нет,
	 * целей вне видимого интервала не требуется. Смещение прокрутки
	 * принадлежит скоупу Forma (K1): панель указывает на ячейку scroll_y,
	 * применённый scroll_to_selected виден сразу. */
	size_t first_row = 0, last_row = spinner->value_count;
	if (scrollable && stride > 0.0f) {
		float viewport = forma_scope_content_region(window).height;
		double scroll_y = (double)forma_scope_scroll_y(window);
		if (viewport > 0.0f && (double)space_height > (double)viewport) {
			double row = scroll_y / (double)stride;
			/* H02: клампы до сужающих конверсий - крошечный stride даёт
			 * row/visible_rows за диапазоном size_t; семантика прежняя,
			 * обе величины дальше ограничены value_count. */
			double max_row = (double)spinner->value_count;
			if (row > max_row) row = max_row;
			first_row = row > 0.0 ? (size_t)row : 0;
			if (first_row > spinner->value_count) first_row = spinner->value_count;
			double visible_rows = ceil((double)viewport / (double)stride) + 1.0;
			double max_visible_rows = (double)(spinner->value_count - first_row);
			if (visible_rows > max_visible_rows) visible_rows = max_visible_rows;
			if (visible_rows < 1.0) visible_rows = 1.0;
			last_row = first_row + (size_t)visible_rows;
			if (last_row > spinner->value_count) last_row = spinner->value_count;
		}
	}
	nk_layout_space_begin(nk, NK_STATIC, space_height, (int)(last_row - first_row));
	for (size_t i = first_row; i < last_row; i++) {
		if (forma_spinner_item_render_hook) forma_spinner_item_render_hook(i);
		nk_layout_space_push(nk, nk_rect(pad_x, (float)i * stride, item_width, spinner->item_height));
		bool selected = spinner->selected == i;
		nk_bool clicked;
		if (selected) {
			struct nk_style_item old_normal = nk->style.button.normal;
			struct nk_style_item old_hover = nk->style.button.hover;
			struct nk_color old_text_normal = nk->style.button.text_normal;
			struct nk_color old_text_hover = nk->style.button.text_hover;
			nk->style.button.normal = nk_style_item_color(forma_spinner_nk_color(spinner->selected_item_background));
			nk->style.button.hover = nk_style_item_color(forma_spinner_nk_color(spinner->selected_item_background));
			nk->style.button.text_normal = forma_spinner_nk_color(spinner->selected_item_text_color);
			nk->style.button.text_hover = forma_spinner_nk_color(spinner->selected_item_text_color);
			clicked = nk_button_label(nk, spinner->values[i]);
			nk->style.button.normal = old_normal;
			nk->style.button.hover = old_hover;
			nk->style.button.text_normal = old_text_normal;
			nk->style.button.text_hover = old_text_hover;
		} else clicked = nk_button_label(nk, spinner->values[i]);
		if (!clicked) continue;
		spinner->selected = i;
		forma_widget_measure_cache_touch(&spinner->widget);
		FormaSpinnerSelectFn callback = spinner->on_select;
		void *callback_userdata = spinner->userdata;
		FormaWidget *widget = &spinner->widget;
		const char *value = spinner->values[i];
		nk_layout_space_end(nk);
		forma_overlay_set_open(&window->overlays, spinner->overlay_id, false);
		if (callback) callback(widget, i, value, callback_userdata);
		return;
	}
	nk_layout_space_end(nk);
}

static bool forma_spinner_point_inside(struct nk_vec2 point, struct nk_rect bounds) {
	return point.x >= bounds.x && point.y >= bounds.y && point.x < bounds.x + bounds.w && point.y < bounds.y + bounds.h;
}

/* F2: клавиатурное управление focused спиннером. Стрелки коммитят выбор
 * немедленно (тот же callback, что клик по элементу); открытый popup
 * остаётся открытым и подскролливается к выбору. Enter/Space открывают
 * popup (закрытый триггер) либо закрывают его. Escape закрывает popup.
 * Значение никогда не меняется без on_select: display и selected всегда
 * согласованы. */
static bool forma_spinner_key(FormaWidget *widget, uint32_t keycode, uint32_t mods, bool repeat) {
	(void)mods;
	(void)repeat;
	FormaSpinner *spinner = (FormaSpinner *)widget;
	if (spinner->disabled) return false;
	FormaOverlayManager *manager = &spinner->widget.window->overlays;
	bool open = forma_overlay_is_open(manager, spinner->overlay_id);

	if (keycode == FORMA_SPINNER_KEY_ESCAPE) {
		if (!open) return false;
		forma_overlay_set_open(manager, spinner->overlay_id, false);
		return true;
	}

	FormaKeyClass key_class = forma_platform_key_class(keycode);
	bool up = key_class == FORMA_KEY_CLASS_NAV_UP;
	bool down = key_class == FORMA_KEY_CLASS_NAV_DOWN;
	if (up || down) {
		if (!spinner->value_count) return true;
		size_t selected = spinner->selected;
		if (selected == FORMA_SPINNER_NO_SELECTION) {
			selected = up ? spinner->value_count - 1 : 0;
		} else if (up && selected > 0) {
			selected--;
		} else if (down && selected + 1 < spinner->value_count) {
			selected++;
		} else {
			return true;
		}
		spinner->selected = selected;
		forma_widget_measure_cache_touch(&spinner->widget);
		if (open) spinner->scroll_to_selected = true;
		FormaSpinnerSelectFn callback = spinner->on_select;
		void *callback_userdata = spinner->userdata;
		FormaWidget *cb_widget = &spinner->widget;
		const char *value = spinner->values[selected];
		if (callback) callback(cb_widget, selected, value, callback_userdata);
		return true;
	}

	if (key_class == FORMA_KEY_CLASS_ENTER || key_class == FORMA_KEY_CLASS_SPACE) {
		if (open) {
			forma_overlay_set_open(manager, spinner->overlay_id, false);
		} else if (spinner->value_count && spinner->overlay_id) {
			spinner->scroll_to_selected = true;
			(void)forma_overlay_set_open(manager, spinner->overlay_id, true);
		}
		return true;
	}
	return false;
}

static FormaVisitResult forma_spinner_enter(FormaWidget *widget, void *context) {
	FormaSpinner *spinner = (FormaSpinner *)widget;
	struct nk_context *nk = context;
	if (!nk) return FORMA_VISIT_CHILDREN;
	FormaOverlayManager *manager = &widget->window->overlays;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);
	struct nk_command_buffer *canvas = forma_scope_canvas(widget->window);
	const FormaPlatformWindow *pf = widget->window->platform;
	struct nk_vec2 mouse = nk_vec2(widget->window->event_core.mouse_x, widget->window->event_core.mouse_y);
	bool left_down = forma_platform_input_button_down(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
	float press_x, press_y;
	forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &press_x, &press_y);
	/* Release-гейт (0.9.0-C1/C3): подавление окна (перехват клика
	 * scrollbar'ом), overlay blocking по позиции курсора и точке нажатия,
	 * disable, когерентность владельца UP-edge. Trigger клик
	 * release-активируемый: жест, начатый на спиннере, завершается им,
	 * даже если в батче начался чужой пресс. */
	bool input_allowed = forma_widget_input_release_allowed(widget, nk, spinner->disabled);
	bool hovered = input_allowed && forma_spinner_point_inside(mouse, bounds) && forma_spinner_point_inside(mouse, canvas->clip);
	bool pressed = hovered && left_down;
	bool focused = forma_focus_is_focused(widget->window, forma_object_id(&widget->object));
	bool clicked = hovered && !left_down && forma_platform_input_button_clicked(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT) && forma_spinner_point_inside(nk_vec2(press_x, press_y), bounds);
	bool open = forma_overlay_is_open(manager, spinner->overlay_id);
	if (open && (spinner->disabled || !spinner->value_count || clicked)) {
		forma_overlay_set_open(manager, spinner->overlay_id, false);
		open = false;
	} else if (!open && !spinner->disabled && spinner->value_count && clicked) {
		if (forma_overlay_set_open(manager, spinner->overlay_id, true)) {
			spinner->scroll_to_selected = true;
			open = true;
		}
	}
	if (open) {
		FormaOverlayBounds popup;
		float viewport_width, height;
		bool scrollable = false;
		if (!forma_platform_window_logical_size(widget->window->platform, &viewport_width, &height) ||
			!forma_spinner_popup_bounds(spinner, bounds, viewport_width, height, &popup, &scrollable) ||
			viewport_width <= 0.0f ||
			!forma_overlay_set_bounds(manager, spinner->overlay_id, popup) ||
			!forma_overlay_set_flags(manager, spinner->overlay_id,
				FORMA_SCOPE_BORDER | (scrollable ? 0u : (unsigned)FORMA_SCOPE_NO_STRIP))) {
			forma_overlay_set_open(manager, spinner->overlay_id, false);
		} else if (forma_platform_input_button_pressed(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT) && !clicked) {
			FormaOverlayBounds resolved;
			bool in_popup = forma_overlay_get_resolved_bounds(manager, spinner->overlay_id, &resolved) && forma_spinner_point_inside(nk_vec2(press_x, press_y), nk_rect(resolved.x, resolved.y, resolved.width, resolved.height));
			if (!in_popup && !forma_spinner_point_inside(nk_vec2(press_x, press_y), bounds)) forma_overlay_set_open(manager, spinner->overlay_id, false);
		}
	}
	/* F2: focused спиннер без hover использует hover-визуал триггера. */
	forma_spinner_draw_trigger(spinner, nk, bounds, hovered || focused, pressed);
	if (focused) forma_widget_draw_focus_ring(widget->window, bounds, spinner->widget.rounding, spinner->indicator_color);
	return FORMA_VISIT_CHILDREN;
}

static bool forma_spinner_is_enabled(const FormaWidget *widget) {
	return widget && !forma_spinner_from_widget_const(widget)->disabled;
}

static const FormaWidgetClass forma_spinner_class = {
	.accepts_children = false,
	.enter = forma_spinner_enter,
	.measure = forma_spinner_measure,
	.destroy = forma_spinner_destroy,
	.is_enabled = forma_spinner_is_enabled,
	.focusable = true,
	.key = forma_spinner_key
};

FormaWidget *forma_spinner_create(FormaWindow *window, const FormaSpinnerConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaSpinnerConfig initial = {0};
	if (config) initial = *config;

	FormaSpinnerState state;
	char **new_values = NULL;
	char *new_placeholder = NULL;
	if (!forma_spinner_prepare_state(NULL, &initial, true, &state, &new_values, &new_placeholder)) return NULL;

	FormaSpinner *spinner = calloc(1, sizeof(*spinner));
	if (!spinner) {
		forma_spinner_free_values(new_values, state.value_count);
		free(new_placeholder);
		return NULL;
	}

	if (!forma_widget_init(&spinner->widget, window, &forma_spinner_class)) {
		forma_spinner_free_values(new_values, state.value_count);
		free(new_placeholder);
		free(spinner);
		return NULL;
	}

	state.values = new_values;
	state.placeholder = new_placeholder;

	if (!forma_widget_set_dimensions(&spinner->widget, state.dimensions) || !forma_widget_set_background(&spinner->widget, state.background) || !forma_widget_set_rounding(&spinner->widget, state.rounding)) {
		forma_spinner_free_values(new_values, state.value_count);
		free(new_placeholder);
		forma_widget_destroy_unchecked(&spinner->widget);
		return NULL;
	}

	forma_spinner_commit_state(spinner, &state);
	FormaObjectId id = forma_object_id(&spinner->widget.object);
	spinner->overlay_id = forma_overlay_add(&window->overlays, id, (FormaOverlayBounds){0.0f, 0.0f, 1.0f, 1.0f}, forma_spinner_overlay_render, spinner);
	if (!spinner->overlay_id || !forma_overlay_set_anchor(&window->overlays, spinner->overlay_id, id) || !forma_overlay_set_style_callbacks(&window->overlays, spinner->overlay_id, forma_spinner_overlay_before, forma_spinner_overlay_after)) {
		forma_widget_destroy_unchecked(&spinner->widget);
		return NULL;
	}
	spinner->on_select = initial.on_select;
	spinner->userdata = initial.userdata;
	if (config && config->name.set && config->name.value && !forma_widget_name_register(&spinner->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&spinner->widget);
		return NULL;
	}
	return &spinner->widget;
}

bool forma_spinner_set(FormaWidget *widget, const FormaSpinnerConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner || !config) return false;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaSpinnerState state;
	char **new_values = NULL;
	char *new_placeholder = NULL;
	if (!forma_spinner_prepare_state(spinner, config, false, &state, &new_values, &new_placeholder)) {
		free(staged_name);
		return false;
	}

	FormaDimensions old_dimensions = spinner->widget.dimensions;
	FormaColor old_background = spinner->widget.background;
	float old_rounding = spinner->widget.rounding;

	if (!forma_widget_set_dimensions(&spinner->widget, state.dimensions)) goto fail;
	/* Unset background (clear_background) — допустимое состояние: шаг
	 * пропускается, текущее значение widget не трогается, иначе частичный
	 * set после clear падал бы на unset-цвете. */
	if (forma_color_is_set(state.background) && !forma_widget_set_background(&spinner->widget, state.background)) {
		forma_widget_set_dimensions(&spinner->widget, old_dimensions);
		goto fail;
	}
	if (!forma_widget_set_rounding(&spinner->widget, state.rounding)) {
		forma_widget_set_background(&spinner->widget, old_background);
		forma_widget_set_dimensions(&spinner->widget, old_dimensions);
		goto fail;
	}

	char **old_values = spinner->values;
	size_t old_value_count = spinner->value_count;
	char *old_placeholder = spinner->placeholder;

	if (!config->values.set) {
		state.values = old_values;
		state.value_count = old_value_count;
	}
	if (!config->placeholder.set) state.placeholder = old_placeholder;

	forma_spinner_commit_state(spinner, &state);
	if (config->values.set) forma_spinner_free_values(old_values, old_value_count);
	if (config->placeholder.set) free(old_placeholder);
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;

fail:
	spinner->widget.rounding = old_rounding;
	forma_spinner_free_values(new_values, config->values.set ? config->values.count : 0);
	free(new_placeholder);
	free(staged_name);
	return false;
}

bool forma_spinner_get(const FormaWidget *widget, FormaSpinnerConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaSpinner *spinner = forma_spinner_from_widget_const(widget);
	if (!spinner || !config) return false;

	*config = (FormaSpinnerConfig){
		.values = {.items = (const char *const *)spinner->values, .count = spinner->value_count, .set = true},
		.selected = {.index = spinner->selected, .set = true},
		.placeholder = forma_string(spinner->placeholder),
		.size = spinner->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&spinner->widget),
		.background = spinner->widget.background,
		.hover_background = spinner->hover_background,
		.active_background = spinner->active_background,
		.open_background = spinner->open_background,
		.text_color = spinner->text_color,
		.placeholder_color = spinner->placeholder_color,
		.border = forma_border(spinner->border_color, forma_metric(spinner->border_width)),
		.padding = spinner->padding,
		.rounding = forma_rounding(spinner->widget.rounding),
		.horizontal_alignment = spinner->horizontal_alignment,
		.disabled = forma_bool(spinner->disabled),
		.indicator_color = spinner->indicator_color,
		.indicator_size = forma_metric(spinner->indicator_size),
		.indicator_spacing = forma_metric(spinner->indicator_spacing),
		.popup_background = spinner->popup_background,
		.popup_border = forma_border(spinner->popup_border_color, forma_metric(spinner->popup_border_width)),
		.popup_padding = spinner->popup_padding,
		.popup_offset = forma_metric(spinner->popup_offset),
		.popup_rounding = forma_rounding(spinner->popup_rounding),
		.item_background = spinner->item_background,
		.item_hover_background = spinner->item_hover_background,
		.item_active_background = spinner->item_active_background,
		.selected_item_background = spinner->selected_item_background,
		.item_text_color = spinner->item_text_color,
		.item_hover_text_color = spinner->item_hover_text_color,
		.selected_item_text_color = spinner->selected_item_text_color,
		.item_height = forma_metric(spinner->item_height),
		.item_padding = spinner->item_padding,
		.item_spacing = forma_metric(spinner->item_spacing),
		.item_rounding = forma_rounding(spinner->item_rounding),
		.max_visible_items = forma_count(spinner->max_visible_items),
		.name = forma_string(spinner->widget.name)
	};
	return true;
}

bool forma_spinner_clear_placeholder_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->placeholder_color = forma_spinner_default_placeholder_color();
	return true;
}

bool forma_spinner_clear_hover_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->hover_background = forma_spinner_default_hover_background();
	return true;
}

bool forma_spinner_clear_active_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->active_background = forma_spinner_default_active_background();
	return true;
}

bool forma_spinner_clear_open_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->open_background = forma_spinner_default_open_background();
	return true;
}

bool forma_spinner_clear_popup_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->popup_background = forma_spinner_default_popup_background();
	return true;
}

bool forma_spinner_clear_item_hover_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->item_hover_background = forma_spinner_default_item_hover_background();
	return true;
}

bool forma_spinner_clear_item_active_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->item_active_background = forma_spinner_default_item_active_background();
	return true;
}

bool forma_spinner_clear_selected_item_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->selected_item_background = forma_spinner_default_selected_item_background();
	return true;
}

bool forma_spinner_clear_item_hover_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->item_hover_text_color = forma_spinner_default_item_hover_text_color();
	return true;
}

bool forma_spinner_clear_selected_item_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->selected_item_text_color = forma_spinner_default_selected_item_text_color();
	return true;
}

bool forma_spinner_set_on_select(FormaWidget *widget, FormaSpinnerSelectFn on_select, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaSpinner *spinner = forma_spinner_from_widget(widget);
	if (!spinner) return false;
	spinner->on_select = on_select;
	spinner->userdata = userdata;
	return true;
}