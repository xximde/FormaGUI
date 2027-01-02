#include <stdlib.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include <forma/forma_switch.h>
#include <forma/forma_widget.h>
#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_toggle_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

#define FORMA_SWITCH_DEFAULT_WIDTH 42.0f
#define FORMA_SWITCH_DEFAULT_HEIGHT 22.0f
#define FORMA_SWITCH_DEFAULT_RADIUS 11.0f
#define FORMA_SWITCH_DEFAULT_THUMB_PADDING 3.0f

typedef struct {
	FormaWidget widget;
	bool checked;
	bool disabled;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor thumb_color;
	FormaPadding thumb_padding;
	FormaToggleInteraction interaction;
	FormaSwitchChangeFn on_change;
	void *userdata;
} FormaSwitch;

typedef struct {
	bool checked;
	bool disabled;
	FormaSize width;
	FormaSize height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor thumb_color;
	float rounding;
	FormaPadding thumb_padding;
	FormaConstraints constraints;
} FormaSwitchState;

static const FormaWidgetClass forma_switch_class;
static FormaSwitch *forma_switch_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_switch_class ? (FormaSwitch *)widget : NULL; }
static const FormaSwitch *forma_switch_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_switch_class ? (const FormaSwitch *)widget : NULL; }

static void forma_switch_destroy(FormaWidget *widget) { free((FormaSwitch *)widget); }
static FormaWidgetSize forma_switch_measure(FormaWidget *widget, void *context) {
	(void)widget;
	(void)context;
	return (FormaWidgetSize){.width = FORMA_SWITCH_DEFAULT_WIDTH, .height = FORMA_SWITCH_DEFAULT_HEIGHT};
}

static FormaSwitchState forma_switch_state(const FormaSwitch *toggle) {
	return (FormaSwitchState){
		.checked = toggle->checked,
		.disabled = toggle->disabled,
		.width = toggle->widget.dimensions.width,
		.height = toggle->widget.dimensions.height,
		.background = toggle->widget.background,
		.hover_background = toggle->hover_background,
		.active_background = toggle->active_background,
		.checked_background = toggle->checked_background,
		.thumb_color = toggle->thumb_color,
		.rounding = toggle->widget.rounding,
		.thumb_padding = toggle->thumb_padding,
		.constraints = forma_widget_stored_constraints(&toggle->widget)
	};
}

static bool forma_switch_state_valid(const FormaSwitchState *state) {
	if (!state) return false;
	return forma_float_nonnegative_valid(state->rounding) && forma_padding_nonnegative_valid(state->thumb_padding) &&
		forma_widget_constraints_state_valid(state->constraints);
}

static void forma_switch_merge(FormaSwitchState *state, const FormaSwitchConfig *config) {
	if (forma_bool_is_set(config->checked)) state->checked = config->checked.value;
	if (forma_bool_is_set(config->disabled)) state->disabled = config->disabled.value;
	if (forma_size_is_set(config->size.width)) state->width = config->size.width;
	if (forma_size_is_set(config->size.height)) state->height = config->size.height;
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_color_is_set(config->hover_background)) state->hover_background = config->hover_background;
	if (forma_color_is_set(config->active_background)) state->active_background = config->active_background;
	if (forma_color_is_set(config->checked_background)) state->checked_background = config->checked_background;
	if (forma_color_is_set(config->thumb_color)) state->thumb_color = config->thumb_color;
	if (forma_rounding_is_set(config->rounding)) state->rounding = config->rounding.value;
	if (forma_padding_is_set(config->thumb_padding)) state->thumb_padding = config->thumb_padding;
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;
}

static bool forma_switch_commit(FormaSwitch *toggle, const FormaSwitchState *state) {
	FormaDimensions old_layout = toggle->widget.dimensions;
	FormaColor old_background = toggle->widget.background;
	if (!forma_widget_set_dimensions(&toggle->widget, (FormaDimensions){.width = state->width, .height = state->height})) return false;
	/* Unset background (создание без фона, clear_background) — допустимое
	 * состояние: шаг пропускается, текущее значение widget не трогается,
	 * иначе частичный set после clear падал бы на unset-цвете. */
	if (forma_color_is_set(state->background) &&
		!forma_widget_set_background(&toggle->widget, state->background)) {
		(void)forma_widget_set_dimensions(&toggle->widget, old_layout);
		return false;
	}
	if (!forma_widget_set_rounding(&toggle->widget, state->rounding)) {
		(void)forma_widget_set_background(&toggle->widget, old_background);
		(void)forma_widget_set_dimensions(&toggle->widget, old_layout);
		return false;
	}
	toggle->checked = state->checked;
	toggle->disabled = state->disabled;
	toggle->hover_background = state->hover_background;
	toggle->active_background = state->active_background;
	toggle->checked_background = state->checked_background;
	toggle->thumb_color = state->thumb_color;
	toggle->thumb_padding = state->thumb_padding;
	forma_widget_constraints_apply(&toggle->widget, &state->constraints);
	if (toggle->disabled) toggle->interaction.pressed = false;
	return true;
}

static struct nk_color forma_switch_background(const FormaSwitch *toggle, bool hovered, bool active) {
	FormaColor color = toggle->checked ? toggle->checked_background : toggle->widget.background;
	if (!toggle->checked) {
		if (active) color = toggle->active_background;
		else if (hovered) color = toggle->hover_background;
	}
	return forma_nuklear_disabled(forma_nuklear_color(color), toggle->disabled);
}

static void forma_switch_draw(const FormaSwitch *toggle, struct nk_rect bounds, bool hovered, bool active) {
	if (bounds.w <= 0.0f || bounds.h <= 0.0f) return;
	struct nk_command_buffer *canvas = forma_scope_canvas(toggle->widget.window);
	/* VQ-01: при h > w ползунок движется по вертикальной оси. Радиус
	 * клампится к min(w, h); thumb вписан в прямоугольник, отступлённый
	 * thumb_padding по всем четырём сторонам. */
	bool vertical = bounds.h > bounds.w;
	float radius = toggle->widget.rounding;
	float max_radius = (vertical ? bounds.w : bounds.h) * 0.5f;
	if (radius > max_radius) radius = max_radius;
	nk_fill_rect(canvas, bounds, radius, forma_switch_background(toggle, hovered, active));
	float inner_w = bounds.w - (toggle->thumb_padding.left + toggle->thumb_padding.right);
	float inner_h = bounds.h - (toggle->thumb_padding.top + toggle->thumb_padding.bottom);
	float thumb_size = inner_w < inner_h ? inner_w : inner_h;
	if (thumb_size <= 0.0f) return;
	struct nk_rect thumb;
	if (vertical) {
		float min_y = bounds.y + toggle->thumb_padding.top;
		float max_y = bounds.y + bounds.h - toggle->thumb_padding.bottom - thumb_size;
		if (max_y < min_y) { min_y = bounds.y + (bounds.h - thumb_size) * 0.5f; max_y = min_y; }
		float thumb_y = toggle->checked ? max_y : min_y;
		thumb = nk_rect(bounds.x + (bounds.w - thumb_size) * 0.5f, thumb_y, thumb_size, thumb_size);
	} else {
		float min_x = bounds.x + toggle->thumb_padding.left;
		float max_x = bounds.x + bounds.w - toggle->thumb_padding.right - thumb_size;
		if (max_x < min_x) { min_x = bounds.x + (bounds.w - thumb_size) * 0.5f; max_x = min_x; }
		float thumb_x = toggle->checked ? max_x : min_x;
		float thumb_y = bounds.y + toggle->thumb_padding.top + (inner_h - thumb_size) * 0.5f;
		thumb = nk_rect(thumb_x, thumb_y, thumb_size, thumb_size);
	}
	nk_fill_circle(canvas, thumb, forma_nuklear_disabled(forma_nuklear_color(toggle->thumb_color), toggle->disabled));
}

static FormaVisitResult forma_switch_enter(FormaWidget *widget, void *context) {
	FormaSwitch *toggle = (FormaSwitch *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);
	struct nk_command_buffer *canvas = forma_scope_canvas(widget->window);
	bool input_allowed = forma_widget_input_allowed(widget, nk, toggle->disabled);
	bool release_allowed = forma_widget_input_release_allowed(widget, nk, toggle->disabled);
	float cursor_x, cursor_y;
	forma_widget_cursor(widget, &cursor_x, &cursor_y);
	FormaToggleInteractionResult interaction = forma_toggle_interaction_update(&toggle->interaction, forma_widget_platform(widget), cursor_x, cursor_y, bounds, canvas->clip, toggle->disabled, input_allowed, release_allowed);
	if (interaction.activated) toggle->checked = !toggle->checked;
	/* F2: focused switch без hover использует hover-визуал. */
	bool focused = forma_focus_is_focused(widget->window, forma_object_id(&widget->object));
	forma_switch_draw(toggle, bounds, interaction.hovered || focused, interaction.active);
	if (focused) forma_widget_draw_focus_ring(widget->window, bounds, toggle->widget.rounding, toggle->thumb_color);
	if (interaction.activated && toggle->on_change) {
		FormaSwitchChangeFn callback = toggle->on_change;
		void *userdata = toggle->userdata;
		bool checked = toggle->checked;
		callback(widget, checked, userdata);
		return FORMA_VISIT_CHILDREN;
	}
	return FORMA_VISIT_CHILDREN;
}

static bool forma_switch_is_enabled(const FormaWidget *widget) {	return widget && !forma_switch_from_widget_const(widget)->disabled;
}

/* Клавиатурная активация focused switch (Enter/Space, 0.9.1 §4): тот же
 * flip + on_change, что и click-путь traversal. */
static void forma_switch_activate(FormaWidget *widget) {
	FormaSwitch *toggle = forma_switch_from_widget(widget);
	if (!toggle || toggle->disabled) return;
	toggle->checked = !toggle->checked;
	if (toggle->on_change) {
		FormaSwitchChangeFn callback = toggle->on_change;
		void *userdata = toggle->userdata;
		bool checked = toggle->checked;
		callback(widget, checked, userdata);
	}
}

static const FormaWidgetClass forma_switch_class = {
	.accepts_children = false,
	.enter = forma_switch_enter,
	.measure = forma_switch_measure,
	.destroy = forma_switch_destroy,
	.is_enabled = forma_switch_is_enabled,
	.focusable = true,
	.activate = forma_switch_activate
};

FormaWidget *forma_switch_create(FormaWindow *window, const FormaSwitchConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;
	FormaSwitch *toggle = calloc(1, sizeof(*toggle));
	if (!toggle) return NULL;
	if (!forma_widget_init(&toggle->widget, window, &forma_switch_class)) { free(toggle); return NULL; }
	FormaSwitchState state = {
		.checked = false,
		.disabled = false,
		.width = forma_size_auto(),
		.height = forma_size_auto(),
		.background = forma_color_rgb(45, 47, 55),
		.hover_background = forma_color_rgb(50, 52, 60),
		.active_background = forma_color_rgb(55, 57, 65),
		.checked_background = forma_color_rgb(68, 105, 165),
		.thumb_color = forma_color_rgb(245, 247, 252),
		.rounding = FORMA_SWITCH_DEFAULT_RADIUS,
		.thumb_padding = forma_padding(FORMA_SWITCH_DEFAULT_THUMB_PADDING)
	};
	if (config) forma_switch_merge(&state, config);
	if (!forma_switch_state_valid(&state) || !forma_switch_commit(toggle, &state)) { forma_widget_destroy_unchecked(&toggle->widget); return NULL; }
	if (config) { toggle->on_change = config->on_change; toggle->userdata = config->userdata; }
	if (config && config->name.set && config->name.value && !forma_widget_name_register(&toggle->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&toggle->widget);
		return NULL;
	}
	return &toggle->widget;
}

bool forma_switch_set(FormaWidget *widget, const FormaSwitchConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaSwitch *toggle = forma_switch_from_widget(widget);
	if (!toggle || !config) return false;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaSwitchState state = forma_switch_state(toggle);
	forma_switch_merge(&state, config);
	if (!forma_switch_state_valid(&state)) {
		free(staged_name);
		return false;
	}
	if (!forma_switch_commit(toggle, &state)) {
		free(staged_name);
		return false;
	}
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	return true;
}

bool forma_switch_get(const FormaWidget *widget, FormaSwitchConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaSwitch *toggle = forma_switch_from_widget_const(widget);
	if (!toggle || !config) return false;
	*config = (FormaSwitchConfig){
		.checked = forma_bool(toggle->checked),
		.size = toggle->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&toggle->widget),
		.background = toggle->widget.background,
		.hover_background = toggle->hover_background,
		.active_background = toggle->active_background,
		.checked_background = toggle->checked_background,
		.thumb_color = toggle->thumb_color,
		.rounding = forma_rounding(toggle->widget.rounding),
		.thumb_padding = toggle->thumb_padding,
		.disabled = forma_bool(toggle->disabled),
		.name = forma_string(toggle->widget.name)
	};
	return true;
}

bool forma_switch_set_on_change(FormaWidget *widget, FormaSwitchChangeFn callback, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaSwitch *toggle = forma_switch_from_widget(widget);
	if (!toggle) return false;
	toggle->on_change = callback;
	toggle->userdata = userdata;
	return true;
}
