#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_checkbox.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_toggle_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

#define FORMA_CHECKBOX_DEFAULT_SIZE 18.0f
#define FORMA_CHECKBOX_DEFAULT_MARK_INSET 4.0f

typedef struct {
	FormaWidget widget;
	bool checked;
	bool disabled;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor mark_color;
	float indicator_size;
	float mark_inset;
	FormaToggleInteraction interaction;
	FormaCheckboxChangeFn on_change;
	void *userdata;
} FormaCheckbox;

typedef struct {
	bool checked;
	bool disabled;
	FormaSize width;
	FormaSize height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor mark_color;
	float indicator_size;
	float mark_inset;
	float rounding;
	FormaConstraints constraints;
} FormaCheckboxState;

static const FormaWidgetClass forma_checkbox_class;

static FormaCheckbox *forma_checkbox_from_widget(FormaWidget *widget) {
	return widget && widget->klass == &forma_checkbox_class ? (FormaCheckbox *)widget : NULL;
}

static const FormaCheckbox *forma_checkbox_from_widget_const(const FormaWidget *widget) {
	return widget && widget->klass == &forma_checkbox_class ? (const FormaCheckbox *)widget : NULL;
}

static void forma_checkbox_destroy(FormaWidget *widget) {
	FormaCheckbox *checkbox = (FormaCheckbox *)widget;
	free(checkbox);
}

static FormaWidgetSize forma_checkbox_measure(FormaWidget *widget, void *context) {
	(void)context;
	FormaCheckbox *checkbox = (FormaCheckbox *)widget;
	return (FormaWidgetSize){.width = checkbox->indicator_size, .height = checkbox->indicator_size};
}

static FormaCheckboxState forma_checkbox_state(const FormaCheckbox *checkbox) {
	return (FormaCheckboxState){
		.checked = checkbox->checked,
		.disabled = checkbox->disabled,
		.width = checkbox->widget.dimensions.width,
		.height = checkbox->widget.dimensions.height,
		.background = checkbox->widget.background,
		.hover_background = checkbox->hover_background,
		.active_background = checkbox->active_background,
		.checked_background = checkbox->checked_background,
		.mark_color = checkbox->mark_color,
		.indicator_size = checkbox->indicator_size,
		.mark_inset = checkbox->mark_inset,
		.rounding = checkbox->widget.rounding,
		.constraints = forma_widget_stored_constraints(&checkbox->widget)
	};
}

static bool forma_checkbox_state_valid(const FormaCheckboxState *state) {
	if (!state) return false;
	return forma_float_nonnegative_valid(state->indicator_size) &&
		forma_float_nonnegative_valid(state->mark_inset) &&
		forma_float_nonnegative_valid(state->rounding) &&
		forma_widget_constraints_state_valid(state->constraints);
}

static void forma_checkbox_merge(FormaCheckboxState *state, const FormaCheckboxConfig *config) {
	if (forma_bool_is_set(config->checked)) state->checked = config->checked.value;
	if (forma_bool_is_set(config->disabled)) state->disabled = config->disabled.value;
	if (forma_size_is_set(config->size.width)) state->width = config->size.width;
	if (forma_size_is_set(config->size.height)) state->height = config->size.height;
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_color_is_set(config->hover_background)) state->hover_background = config->hover_background;
	if (forma_color_is_set(config->active_background)) state->active_background = config->active_background;
	if (forma_color_is_set(config->checked_background)) state->checked_background = config->checked_background;
	if (forma_color_is_set(config->mark_color)) state->mark_color = config->mark_color;
	if (forma_metric_is_set(config->indicator_size)) state->indicator_size = config->indicator_size.value;
	if (forma_metric_is_set(config->mark_inset)) state->mark_inset = config->mark_inset.value;
	if (forma_rounding_is_set(config->rounding)) state->rounding = config->rounding.value;
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;
}

static bool forma_checkbox_commit(FormaCheckbox *checkbox, const FormaCheckboxState *state) {
	FormaDimensions old_layout = checkbox->widget.dimensions;
	FormaColor old_background = checkbox->widget.background;

	if (!forma_widget_set_dimensions(&checkbox->widget, (FormaDimensions){.width = state->width, .height = state->height}))
		return false;

	/* Unset background (создание без фона, clear_background) — допустимое
	 * состояние: шаг пропускается, текущее значение widget не трогается,
	 * иначе частичный set после clear падал бы на unset-цвете. */
	if (forma_color_is_set(state->background) &&
		!forma_widget_set_background(&checkbox->widget, state->background)) {
		(void)forma_widget_set_dimensions(&checkbox->widget, old_layout);
		return false;
	}

	if (!forma_widget_set_rounding(&checkbox->widget, state->rounding)) {
		(void)forma_widget_set_background(&checkbox->widget, old_background);
		(void)forma_widget_set_dimensions(&checkbox->widget, old_layout);
		return false;
	}

	checkbox->checked = state->checked;
	checkbox->disabled = state->disabled;
	checkbox->hover_background = state->hover_background;
	checkbox->active_background = state->active_background;
	checkbox->checked_background = state->checked_background;
	checkbox->mark_color = state->mark_color;
	checkbox->indicator_size = state->indicator_size;
	checkbox->mark_inset = state->mark_inset;
	forma_widget_constraints_apply(&checkbox->widget, &state->constraints);

	if (checkbox->disabled) checkbox->interaction.pressed = false;
	return true;
}

static struct nk_color forma_checkbox_background(const FormaCheckbox *checkbox, bool hovered, bool active) {
	FormaColor color = checkbox->checked ? checkbox->checked_background : checkbox->widget.background;
	if (!checkbox->checked) {
		if (active) color = checkbox->active_background;
		else if (hovered) color = checkbox->hover_background;
	}
	return forma_nuklear_disabled(forma_nuklear_color(color), checkbox->disabled);
}

static void forma_checkbox_draw(
	const FormaCheckbox *checkbox,
	struct nk_rect bounds,
	bool hovered,
	bool active
) {
	struct nk_command_buffer *canvas = forma_scope_canvas(checkbox->widget.window);

	float control_size = checkbox->indicator_size;
	if (control_size > bounds.w) control_size = bounds.w;
	if (control_size > bounds.h) control_size = bounds.h;
	if (control_size < 0.0f) control_size = 0.0f;

	struct nk_rect control = nk_rect(
		bounds.x,
		bounds.y + (bounds.h - control_size) * 0.5f,
		control_size,
		control_size
	);

	float radius = checkbox->widget.rounding;
	float max_radius = control_size * 0.5f;
	if (radius > max_radius) radius = max_radius;

	if (control.w > 0.0f && control.h > 0.0f)
		nk_fill_rect(canvas, control, radius, forma_checkbox_background(checkbox, hovered, active));

	if (checkbox->checked && control_size > 0.0f) {
		float inset = checkbox->mark_inset;
		float max_inset = control_size * 0.5f;
		if (inset > max_inset) inset = max_inset;

		struct nk_rect mark = nk_rect(
			control.x + inset,
			control.y + inset,
			control.w - inset * 2.0f,
			control.h - inset * 2.0f
		);

		if (mark.w > 0.0f && mark.h > 0.0f) {
			float mark_radius = radius * 0.5f;
			float max_mark_radius = (mark.w < mark.h ? mark.w : mark.h) * 0.5f;
			if (mark_radius > max_mark_radius) mark_radius = max_mark_radius;
			nk_fill_rect(canvas, mark, mark_radius, forma_nuklear_disabled(forma_nuklear_color(checkbox->mark_color), checkbox->disabled));
		}
	}
}

static FormaVisitResult forma_checkbox_enter(FormaWidget *widget, void *context) {
	FormaCheckbox *checkbox = (FormaCheckbox *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);

	struct nk_command_buffer *canvas = forma_scope_canvas(widget->window);
	bool input_allowed = forma_widget_input_allowed(widget, nk, checkbox->disabled);
	bool release_allowed = forma_widget_input_release_allowed(widget, nk, checkbox->disabled);
	float cursor_x, cursor_y;
	forma_widget_cursor(widget, &cursor_x, &cursor_y);
	FormaToggleInteractionResult interaction = forma_toggle_interaction_update(
		&checkbox->interaction,
		forma_widget_platform(widget),
		cursor_x,
		cursor_y,
		bounds,
		canvas->clip,
		checkbox->disabled,
		input_allowed,
		release_allowed
	);

	if (interaction.activated) checkbox->checked = !checkbox->checked;

	/* F2: focused checkbox без hover использует hover-визуал. */
	bool focused = forma_focus_is_focused(widget->window, forma_object_id(&widget->object));
	forma_checkbox_draw(checkbox, bounds, interaction.hovered || focused, interaction.active);
	if (focused) forma_widget_draw_focus_ring(widget->window, bounds, checkbox->widget.rounding, checkbox->mark_color);

	if (interaction.activated && checkbox->on_change) {
		FormaCheckboxChangeFn callback = checkbox->on_change;
		void *userdata = checkbox->userdata;
		bool checked = checkbox->checked;
		callback(widget, checked, userdata);
		return FORMA_VISIT_CHILDREN;
	}

	return FORMA_VISIT_CHILDREN;
}

static bool forma_checkbox_is_enabled(const FormaWidget *widget) {
	return widget && !forma_checkbox_from_widget_const(widget)->disabled;
}

/* Клавиатурная активация focused checkbox (Enter/Space, 0.9.1 §4): тот же
 * flip + on_change, что и click-путь traversal. */
static void forma_checkbox_activate(FormaWidget *widget) {
	FormaCheckbox *checkbox = forma_checkbox_from_widget(widget);
	if (!checkbox || checkbox->disabled) return;
	checkbox->checked = !checkbox->checked;
	if (checkbox->on_change) {
		FormaCheckboxChangeFn callback = checkbox->on_change;
		void *userdata = checkbox->userdata;
		bool checked = checkbox->checked;
		callback(widget, checked, userdata);
	}
}

static const FormaWidgetClass forma_checkbox_class = {
	.accepts_children = false,
	.enter = forma_checkbox_enter,
	.measure = forma_checkbox_measure,
	.destroy = forma_checkbox_destroy,
	.is_enabled = forma_checkbox_is_enabled,
	.focusable = true,
	.activate = forma_checkbox_activate
};

FormaWidget *forma_checkbox_create(FormaWindow *window, const FormaCheckboxConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaCheckbox *checkbox = calloc(1, sizeof(*checkbox));
	if (!checkbox) return NULL;

	if (!forma_widget_init(&checkbox->widget, window, &forma_checkbox_class)) {
		free(checkbox);
		return NULL;
	}

	FormaCheckboxState state = {
		.checked = false,
		.disabled = false,
		.width = forma_size_auto(),
		.height = forma_size_auto(),
		.background = forma_color_rgb(40, 40, 40),
		.hover_background = forma_color_rgb(50, 50, 50),
		.active_background = forma_color_rgb(60, 60, 60),
		.checked_background = forma_color_rgb(70, 100, 150),
		.mark_color = forma_color_rgb(245, 247, 252),
		.indicator_size = FORMA_CHECKBOX_DEFAULT_SIZE,
		.mark_inset = FORMA_CHECKBOX_DEFAULT_MARK_INSET,
		.rounding = 0.0f
	};

	if (config) forma_checkbox_merge(&state, config);
	if (!forma_checkbox_state_valid(&state)) {
		forma_widget_destroy_unchecked(&checkbox->widget);
		return NULL;
	}

	if (!forma_checkbox_commit(checkbox, &state)) {
		forma_widget_destroy_unchecked(&checkbox->widget);
		return NULL;
	}

	if (config) {
		checkbox->on_change = config->on_change;
		checkbox->userdata = config->userdata;
	}

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&checkbox->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&checkbox->widget);
		return NULL;
	}

	return &checkbox->widget;
}

bool forma_checkbox_set(FormaWidget *widget, const FormaCheckboxConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaCheckbox *checkbox = forma_checkbox_from_widget(widget);
	if (!checkbox || !config) return false;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaCheckboxState state = forma_checkbox_state(checkbox);
	forma_checkbox_merge(&state, config);
	if (!forma_checkbox_state_valid(&state)) {
		free(staged_name);
		return false;
	}

	if (!forma_checkbox_commit(checkbox, &state)) {
		free(staged_name);
		return false;
	}

	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_checkbox_get(const FormaWidget *widget, FormaCheckboxConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaCheckbox *checkbox = forma_checkbox_from_widget_const(widget);
	if (!checkbox || !config) return false;

	*config = (FormaCheckboxConfig){
		.checked = forma_bool(checkbox->checked),
		.size = checkbox->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&checkbox->widget),
		.background = checkbox->widget.background,
		.hover_background = checkbox->hover_background,
		.active_background = checkbox->active_background,
		.checked_background = checkbox->checked_background,
		.mark_color = checkbox->mark_color,
		.indicator_size = forma_metric(checkbox->indicator_size),
		.mark_inset = forma_metric(checkbox->mark_inset),
		.rounding = forma_rounding(checkbox->widget.rounding),
		.disabled = forma_bool(checkbox->disabled),
		.name = forma_string(checkbox->widget.name)
	};

	return true;
}

bool forma_checkbox_set_on_change(FormaWidget *widget, FormaCheckboxChangeFn callback, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaCheckbox *checkbox = forma_checkbox_from_widget(widget);
	if (!checkbox) return false;
	checkbox->on_change = callback;
	checkbox->userdata = userdata;
	return true;
}