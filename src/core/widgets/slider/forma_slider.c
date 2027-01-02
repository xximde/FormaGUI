#include <float.h>
#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_slider.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/widgets/forma_primitives.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "platform/platform.h"

#include "core/forma_internal.h"

#define FORMA_SLIDER_DEFAULT_MIN 0.0f
#define FORMA_SLIDER_DEFAULT_MAX 1.0f
#define FORMA_SLIDER_DEFAULT_VALUE 0.0f
#define FORMA_SLIDER_DEFAULT_STEP 0.01f
#define FORMA_SLIDER_DEFAULT_THUMB_WIDTH 16.0f
#define FORMA_SLIDER_DEFAULT_THUMB_HEIGHT 16.0f
#define FORMA_SLIDER_DEFAULT_THUMB_RADIUS 8.0f
#define FORMA_SLIDER_DEFAULT_THUMB_BORDER_WIDTH 0.0f

typedef enum {
	FORMA_SLIDER_STATE_NORMAL,
	FORMA_SLIDER_STATE_HOVER,
	FORMA_SLIDER_STATE_ACTIVE
} FormaSliderVisualState;

typedef struct {
	FormaWidget widget;
	float min;
	float max;
	float value;
	float step;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;
	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;
	FormaColor thumb_border_color;
	float track_height;
	float thumb_width;
	float thumb_height;
	float thumb_rounding;
	float thumb_border_width;
	bool disabled;
	bool dragging;
	FormaSliderChangeFn on_change;
	void *userdata;
} FormaSlider;

typedef struct {
	float min;
	float max;
	float value;
	float step;
	FormaSize width;
	FormaSize height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;
	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;
	FormaColor thumb_border_color;
	float track_height;
	float rounding;
	float thumb_width;
	float thumb_height;
	float thumb_rounding;
	float thumb_border_width;
	bool disabled;
	FormaConstraints constraints;
} FormaSliderState;

static const FormaWidgetClass forma_slider_class;

static FormaColor forma_slider_default_thumb(void) { return forma_color_rgb(160, 160, 160); }
static FormaColor forma_slider_default_thumb_hover(void) { return forma_color_rgb(92, 112, 232); }
static FormaColor forma_slider_default_thumb_active(void) { return forma_color_rgb(68, 88, 208); }
static FormaColor forma_slider_default_thumb_border(void) { return forma_color_rgba(0, 0, 0, 0); }

static FormaSlider *forma_slider_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_slider_class ? (FormaSlider *)widget : NULL; }
static const FormaSlider *forma_slider_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_slider_class ? (const FormaSlider *)widget : NULL; }

static bool forma_slider_domain_valid(float min, float max, float value, float step) {
	if (!isfinite(min) || !isfinite(max) || !isfinite(value) || !isfinite(step) || !(max > min) || !(step > 0.0f)) return false;
	float range = max - min;
	if (!forma_float_positive_valid(range)) return false;
	float clamped = forma_clampf(value, min, max);
	float scaled = (clamped - min) / step;
	return isfinite(scaled);
}

static float forma_slider_snap_values(float min, float max, float step, float value) {
	value = forma_clampf(value, min, max);
	if (value == min || value == max) return value;

	float scaled = (value - min) / step;
	float lower_steps = floorf(scaled);
	float upper_steps = ceilf(scaled);
	float lower = min + lower_steps * step;
	float upper = min + upper_steps * step;
	if (!isfinite(lower) || lower < min) lower = min;
	if (!isfinite(upper) || upper > max) upper = max;

	float lower_distance = fabsf(value - lower);
	float upper_distance = fabsf(value - upper);
	float max_distance = fabsf(value - max);
	float result = lower;
	float distance = lower_distance;

	if (upper_distance < distance) {
		result = upper;
		distance = upper_distance;
	}
	if (max_distance < distance) result = max;
	return forma_clampf(result, min, max);
}

static float forma_slider_ratio(const FormaSlider *slider) { return (slider->value - slider->min) / (slider->max - slider->min); }

static FormaSliderState forma_slider_default_state(void) {
	FormaColor background = forma_track_default_background();
	FormaColor fill = forma_track_default_fill();
	return (FormaSliderState){
		.min = FORMA_SLIDER_DEFAULT_MIN,
		.max = FORMA_SLIDER_DEFAULT_MAX,
		.value = FORMA_SLIDER_DEFAULT_VALUE,
		.step = FORMA_SLIDER_DEFAULT_STEP,
		.width = forma_size_auto(),
		.height = forma_size_auto(),
		.background = background,
		.hover_background = background,
		.active_background = background,
		.fill_color = fill,
		.fill_hover_color = fill,
		.fill_active_color = fill,
		.thumb_color = forma_slider_default_thumb(),
		.thumb_hover_color = forma_slider_default_thumb_hover(),
		.thumb_active_color = forma_slider_default_thumb_active(),
		.thumb_border_color = forma_slider_default_thumb_border(),
		.track_height = FORMA_TRACK_DEFAULT_HEIGHT,
		.rounding = FORMA_TRACK_DEFAULT_RADIUS,
		.thumb_width = FORMA_SLIDER_DEFAULT_THUMB_WIDTH,
		.thumb_height = FORMA_SLIDER_DEFAULT_THUMB_HEIGHT,
		.thumb_rounding = FORMA_SLIDER_DEFAULT_THUMB_RADIUS,
		.thumb_border_width = FORMA_SLIDER_DEFAULT_THUMB_BORDER_WIDTH,
		.disabled = false
	};
}
static FormaSliderState forma_slider_current_state(const FormaSlider *slider) {
	return (FormaSliderState){
		.min = slider->min,
		.max = slider->max,
		.value = slider->value,
		.step = slider->step,
		.width = slider->widget.dimensions.width,
		.height = slider->widget.dimensions.height,
		.background = slider->widget.background,
		.hover_background = slider->hover_background,
		.active_background = slider->active_background,
		.fill_color = slider->fill_color,
		.fill_hover_color = slider->fill_hover_color,
		.fill_active_color = slider->fill_active_color,
		.thumb_color = slider->thumb_color,
		.thumb_hover_color = slider->thumb_hover_color,
		.thumb_active_color = slider->thumb_active_color,
		.thumb_border_color = slider->thumb_border_color,
		.track_height = slider->track_height,
		.rounding = slider->widget.rounding,
		.thumb_width = slider->thumb_width,
		.thumb_height = slider->thumb_height,
		.thumb_rounding = slider->thumb_rounding,
		.thumb_border_width = slider->thumb_border_width,
		.disabled = slider->disabled,
		.constraints = forma_widget_stored_constraints(&slider->widget)
	};
}

static bool forma_slider_apply_config(FormaSliderState *state, const FormaSliderConfig *config) {
	if (!state || !config) return false;
	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (!forma_metric_nonnegative_valid(config->track_height) || !forma_rounding_nonnegative_valid(config->rounding) || !forma_metric_positive_valid(config->thumb_width) || !forma_metric_positive_valid(config->thumb_height) || !forma_rounding_nonnegative_valid(config->thumb_rounding) || !forma_metric_nonnegative_valid(config->thumb_border.width)) return false;

	if (forma_float_is_set(config->min)) state->min = config->min.value;
	if (forma_float_is_set(config->max)) state->max = config->max.value;
	if (forma_float_is_set(config->value)) state->value = config->value.value;
	if (forma_float_is_set(config->step)) state->step = config->step.value;
	if (forma_size_is_set(config->size.width)) state->width = config->size.width;
	if (forma_size_is_set(config->size.height)) state->height = config->size.height;
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_color_is_set(config->hover_background)) state->hover_background = config->hover_background;
	if (forma_color_is_set(config->active_background)) state->active_background = config->active_background;
	if (forma_color_is_set(config->fill_color)) state->fill_color = config->fill_color;
	if (forma_color_is_set(config->fill_hover_color)) state->fill_hover_color = config->fill_hover_color;
	if (forma_color_is_set(config->fill_active_color)) state->fill_active_color = config->fill_active_color;
	if (forma_color_is_set(config->thumb_color)) state->thumb_color = config->thumb_color;
	if (forma_color_is_set(config->thumb_hover_color)) state->thumb_hover_color = config->thumb_hover_color;
	if (forma_color_is_set(config->thumb_active_color)) state->thumb_active_color = config->thumb_active_color;
	if (forma_color_is_set(config->thumb_border.color)) state->thumb_border_color = config->thumb_border.color;
	if (forma_metric_is_set(config->track_height)) state->track_height = config->track_height.value;
	if (forma_rounding_is_set(config->rounding)) state->rounding = config->rounding.value;
	if (forma_metric_is_set(config->thumb_width)) state->thumb_width = config->thumb_width.value;
	if (forma_metric_is_set(config->thumb_height)) state->thumb_height = config->thumb_height.value;
	if (forma_rounding_is_set(config->thumb_rounding)) state->thumb_rounding = config->thumb_rounding.value;
	if (forma_metric_is_set(config->thumb_border.width)) state->thumb_border_width = config->thumb_border.width.value;
	if (forma_bool_is_set(config->disabled)) state->disabled = config->disabled.value;
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;

	if (!forma_slider_domain_valid(state->min, state->max, state->value, state->step)) return false;
	if (!forma_widget_constraints_state_valid(state->constraints)) return false;
	state->value = forma_slider_snap_values(state->min, state->max, state->step, state->value);
	return true;
}

static bool forma_slider_commit(FormaSlider *slider, const FormaSliderState *state) {
	if (!slider || !state) return false;

	FormaDimensions old_layout = slider->widget.dimensions;
	FormaColor old_background = slider->widget.background;

	if (!forma_widget_set_dimensions(&slider->widget, (FormaDimensions){.width = state->width, .height = state->height})) return false;
	/* Unset background (создание без фона, clear_background) — допустимое
	 * состояние: шаг пропускается, текущее значение widget не трогается,
	 * иначе частичный set после clear падал бы на unset-цвете. */
	if (forma_color_is_set(state->background) &&
		!forma_widget_set_background(&slider->widget, state->background)) {
		(void)forma_widget_set_dimensions(&slider->widget, old_layout);
		return false;
	}
	if (!forma_widget_set_rounding(&slider->widget, state->rounding)) {
		(void)forma_widget_set_background(&slider->widget, old_background);
		(void)forma_widget_set_dimensions(&slider->widget, old_layout);
		return false;
	}

	slider->min = state->min;
	slider->max = state->max;
	slider->value = state->value;
	slider->step = state->step;
	slider->hover_background = state->hover_background;
	slider->active_background = state->active_background;
	slider->fill_color = state->fill_color;
	slider->fill_hover_color = state->fill_hover_color;
	slider->fill_active_color = state->fill_active_color;
	slider->thumb_color = state->thumb_color;
	slider->thumb_hover_color = state->thumb_hover_color;
	slider->thumb_active_color = state->thumb_active_color;
	slider->thumb_border_color = state->thumb_border_color;
	slider->track_height = state->track_height;
	slider->thumb_width = state->thumb_width;
	slider->thumb_height = state->thumb_height;
	slider->thumb_rounding = state->thumb_rounding;
	slider->thumb_border_width = state->thumb_border_width;
	slider->disabled = state->disabled;
	forma_widget_constraints_apply(&slider->widget, &state->constraints);
	if (slider->disabled) slider->dragging = false;
	return true;
}

static bool forma_slider_rect_intersection(struct nk_rect a, struct nk_rect b, struct nk_rect *result) {
	float x1 = a.x > b.x ? a.x : b.x;
	float y1 = a.y > b.y ? a.y : b.y;
	float x2 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
	float y2 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;

	if (x2 <= x1 || y2 <= y1) {
		if (result) *result = nk_rect(0, 0, 0, 0);
		return false;
	}
	if (result) *result = nk_rect(x1, y1, x2 - x1, y2 - y1);
	return true;
}

static bool forma_slider_point_inside(struct nk_vec2 point, struct nk_rect rect) { return point.x >= rect.x && point.x <= rect.x + rect.w && point.y >= rect.y && point.y <= rect.y + rect.h; }

static bool forma_slider_update_value_from_x(FormaSlider *slider, struct nk_rect bounds, float thumb_width, float x) {
	float effective_thumb_width = thumb_width;
	if (effective_thumb_width > bounds.w) effective_thumb_width = bounds.w;

	float start = bounds.x + effective_thumb_width * 0.5f;
	float end = bounds.x + bounds.w - effective_thumb_width * 0.5f;
	float width = end - start;
	if (width <= 0.0f) return false;

	float ratio = (x - start) / width;
	if (ratio < 0.0f) ratio = 0.0f;
	if (ratio > 1.0f) ratio = 1.0f;

	float raw = slider->min + ratio * (slider->max - slider->min);
	float value = forma_slider_snap_values(slider->min, slider->max, slider->step, raw);
	if (value == slider->value) return false;

	slider->value = value;
	return true;
}

static bool forma_slider_update(FormaSlider *slider, struct nk_context *nk, struct nk_rect bounds, struct nk_rect visible_bounds) {
	if (slider->disabled) {
		slider->dragging = false;
		return false;
	}

	const FormaPlatformWindow *pf = forma_widget_platform(&slider->widget);
	float cursor_x, cursor_y;
	forma_widget_cursor(&slider->widget, &cursor_x, &cursor_y);
	/* Slider не ходит через nk_widget: гейт press-стороны (подавление окна,
	 * overlay, когерентность цели DOWN-edge) применяется к захвату drag;
	 * продолжение - по собственному флагу dragging (pointer capture). */
	float press_x, press_y;
	forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &press_x, &press_y);
	if (forma_platform_input_button_pressed(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT) && forma_widget_input_allowed(&slider->widget, nk, slider->disabled) && forma_slider_point_inside(nk_vec2(press_x, press_y), visible_bounds)) slider->dragging = true;

	bool changed = false;
	bool left_down = forma_platform_input_button_down(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
	if (slider->dragging && left_down) changed = forma_slider_update_value_from_x(slider, bounds, slider->thumb_width, cursor_x);
	/* !down шире release-edge: снимает dragging и когда UP пришёл в предыдущем
	 * кадре (форк здесь давал ту же ветку через left->down). */
	if (!left_down) slider->dragging = false;
	return changed;
}

static void forma_slider_destroy(FormaWidget *widget) { free((FormaSlider *)widget); }

/* F2: клавиатурное управление focused слайдером. Стрелки - step в
 * соответствующую сторону, Home/End - min/max. Значение проходит тот же
 * snap, что мышь; изменение уходит в on_change из dispatch-фазы (до
 * traversal), как click-активация action-виджетов. Повтор зажатой клавиши
 * шагает значение. */
static bool forma_slider_key(FormaWidget *widget, uint32_t keycode, uint32_t mods, bool repeat) {
	(void)mods;
	(void)repeat;
	FormaSlider *slider = (FormaSlider *)widget;
	if (slider->disabled) return false;
	float value = slider->value;
	switch (forma_platform_key_class(keycode)) {
		case FORMA_KEY_CLASS_NAV_LEFT:
		case FORMA_KEY_CLASS_NAV_UP:
			value = forma_slider_snap_values(slider->min, slider->max, slider->step, value - slider->step);
			break;
		case FORMA_KEY_CLASS_NAV_RIGHT:
		case FORMA_KEY_CLASS_NAV_DOWN:
			value = forma_slider_snap_values(slider->min, slider->max, slider->step, value + slider->step);
			break;
		case FORMA_KEY_CLASS_SCROLL_START:
			value = slider->min;
			break;
		case FORMA_KEY_CLASS_SCROLL_END:
			value = slider->max;
			break;
		default:
			return false;
	}
	if (value != slider->value) {
		slider->value = value;
		if (slider->on_change) {
			FormaSliderChangeFn callback = slider->on_change;
			void *userdata = slider->userdata;
			callback(widget, value, userdata);
		}
	}
	return true;
}

static FormaWidgetSize forma_slider_measure(FormaWidget *widget, void *context) {
	(void)context;
	const FormaSlider *slider = (const FormaSlider *)widget;
	float height = slider->track_height > slider->thumb_height ? slider->track_height : slider->thumb_height;
	/* LAY-33: intrinsic ширина = размер ползунка — AUTO-ширина в Box больше
	 * не нулевая (контрол виден и хватает), высота = max(track, thumb).
	 * Длину трека задаёт пользователь через FILL/FIXED/PERCENT. */
	return (FormaWidgetSize){.width = slider->thumb_width, .height = height};
}

static void forma_slider_draw(const FormaSlider *slider, struct nk_rect bounds, FormaSliderVisualState state) {
	struct nk_command_buffer *canvas = forma_scope_canvas(slider->widget.window);
	float thumb_width = slider->thumb_width < bounds.w ? slider->thumb_width : bounds.w;
	float thumb_height = slider->thumb_height < bounds.h ? slider->thumb_height : bounds.h;
	if (thumb_width < 0.0f) thumb_width = 0.0f;
	if (thumb_height < 0.0f) thumb_height = 0.0f;

	float start = bounds.x + thumb_width * 0.5f;
	float end = bounds.x + bounds.w - thumb_width * 0.5f;
	float track_width = end - start;
	if (track_width < 0.0f) track_width = 0.0f;

	float ratio = forma_slider_ratio(slider);
	float thumb_x = start + track_width * ratio;
	FormaColor track = state == FORMA_SLIDER_STATE_ACTIVE ? slider->active_background : state == FORMA_SLIDER_STATE_HOVER ? slider->hover_background : slider->widget.background;
	FormaColor fill = state == FORMA_SLIDER_STATE_ACTIVE ? slider->fill_active_color : state == FORMA_SLIDER_STATE_HOVER ? slider->fill_hover_color : slider->fill_color;
	FormaColor thumb = state == FORMA_SLIDER_STATE_ACTIVE ? slider->thumb_active_color : state == FORMA_SLIDER_STATE_HOVER ? slider->thumb_hover_color : slider->thumb_color;

	struct nk_color track_color = forma_nuklear_color(track);
	struct nk_color fill_color = forma_nuklear_color(fill);
	struct nk_color thumb_color = forma_nuklear_color(thumb);
	struct nk_color border_color = forma_nuklear_color(slider->thumb_border_color);

	if (slider->disabled) {
		track_color = forma_nuklear_disabled(track_color, true);
		fill_color = forma_nuklear_disabled(fill_color, true);
		thumb_color = forma_nuklear_disabled(thumb_color, true);
		border_color = forma_nuklear_disabled(border_color, true);
	}

	FormaTrackGeometry geometry = forma_track_geometry(start, track_width, bounds.y, bounds.h, slider->track_height, slider->widget.rounding, ratio);
	forma_track_draw(canvas, &geometry, track_color, fill_color);
	if (thumb_width <= 0.0f || thumb_height <= 0.0f) return;

	/* VQ-05: floorf смещал thumb по Y до 1 px вниз от центра при
	 * дробном (bounds.h - thumb_height); roundf даёт ближайший пиксель. */
	struct nk_rect thumb_rect = nk_rect(thumb_x - thumb_width * 0.5f, roundf(bounds.y + (bounds.h - thumb_height) * 0.5f), thumb_width, thumb_height);
	float radius = slider->thumb_rounding;
	float max_radius = (thumb_width < thumb_height ? thumb_width : thumb_height) * 0.5f;
	if (radius > max_radius) radius = max_radius;

	nk_fill_rect(canvas, thumb_rect, radius, thumb_color);

	float border_width = slider->thumb_border_width;
	float max_border = (thumb_width < thumb_height ? thumb_width : thumb_height) * 0.5f;
	if (border_width > max_border) border_width = max_border;
	if (border_width > 0.0f && slider->thumb_border_color.a > 0) nk_stroke_rect(canvas, thumb_rect, radius, border_width, border_color);
}

static FormaVisitResult forma_slider_enter(FormaWidget *widget, void *context) {
	FormaSlider *slider = (FormaSlider *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);

	struct nk_command_buffer *canvas = forma_scope_canvas(widget->window);
	struct nk_rect visible_bounds;
	bool visible = forma_slider_rect_intersection(bounds, canvas->clip, &visible_bounds);
	float old_value = slider->value;
	bool changed = false;

	if (visible || slider->dragging) changed = forma_slider_update(slider, nk, bounds, visible ? visible_bounds : nk_rect(0, 0, 0, 0));

	bool focused = forma_focus_is_focused(widget->window, forma_object_id(&slider->widget.object));
	float cursor_x, cursor_y;
	forma_widget_cursor(widget, &cursor_x, &cursor_y);
	bool hovered = visible && !forma_overlay_pointer_blocked(widget->window, cursor_x, cursor_y) && cursor_x >= visible_bounds.x && cursor_x < visible_bounds.x + visible_bounds.w && cursor_y >= visible_bounds.y && cursor_y < visible_bounds.y + visible_bounds.h;
	/* F2: focused слайдер без hover использует hover-визуал. */
	FormaSliderVisualState state = slider->dragging ? FORMA_SLIDER_STATE_ACTIVE : hovered || focused ? FORMA_SLIDER_STATE_HOVER : FORMA_SLIDER_STATE_NORMAL;
	forma_slider_draw(slider, bounds, state);
	if (focused) forma_widget_draw_focus_ring(widget->window, bounds, slider->widget.rounding, slider->fill_hover_color);

	if (!changed || slider->value == old_value || !slider->on_change) return FORMA_VISIT_CHILDREN;

	FormaSliderChangeFn callback = slider->on_change;
	void *userdata = slider->userdata;
	float value = slider->value;
	callback(widget, value, userdata);
	return FORMA_VISIT_CHILDREN;
}

static bool forma_slider_is_enabled(const FormaWidget *widget) {
	return widget && !forma_slider_from_widget_const(widget)->disabled;
}

static const FormaWidgetClass forma_slider_class = {
	.accepts_children = false,
	.enter = forma_slider_enter,
	.measure = forma_slider_measure,
	.destroy = forma_slider_destroy,
	.is_enabled = forma_slider_is_enabled,
	.focusable = true,
	.key = forma_slider_key
};

FormaWidget *forma_slider_create(FormaWindow *window, const FormaSliderConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaSliderState state = forma_slider_default_state();
	/* The defaults already pass apply_config, so a missing config needs no merge pass. */
	if (config && !forma_slider_apply_config(&state, config)) return NULL;

	FormaSlider *slider = calloc(1, sizeof(*slider));
	if (!slider) return NULL;
	if (!forma_widget_init(&slider->widget, window, &forma_slider_class)) {
		free(slider);
		return NULL;
	}

	if (!forma_slider_commit(slider, &state)) {
		forma_widget_destroy_unchecked(&slider->widget);
		return NULL;
	}

	if (config) {
		slider->on_change = config->on_change;
		slider->userdata = config->userdata;
	}

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&slider->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&slider->widget);
		return NULL;
	}
	return &slider->widget;
}

bool forma_slider_set(FormaWidget *widget, const FormaSliderConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaSlider *slider = forma_slider_from_widget(widget);
	if (!slider || !config) return false;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaSliderState state = forma_slider_current_state(slider);
	if (!forma_slider_apply_config(&state, config)) {
		free(staged_name);
		return false;
	}
	if (!forma_slider_commit(slider, &state)) {
		free(staged_name);
		return false;
	}
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_slider_get(const FormaWidget *widget, FormaSliderConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaSlider *slider = forma_slider_from_widget_const(widget);
	if (!slider || !config) return false;

	*config = (FormaSliderConfig){
		.min = forma_float(slider->min),
		.max = forma_float(slider->max),
		.value = forma_float(slider->value),
		.step = forma_float(slider->step),
		.size = slider->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&slider->widget),
		.background = slider->widget.background,
		.hover_background = slider->hover_background,
		.active_background = slider->active_background,
		.fill_color = slider->fill_color,
		.fill_hover_color = slider->fill_hover_color,
		.fill_active_color = slider->fill_active_color,
		.thumb_color = slider->thumb_color,
		.thumb_hover_color = slider->thumb_hover_color,
		.thumb_active_color = slider->thumb_active_color,
		.thumb_border = forma_border(slider->thumb_border_color, forma_metric(slider->thumb_border_width)),
		.track_height = forma_metric(slider->track_height),
		.rounding = forma_rounding(slider->widget.rounding),
		.thumb_width = forma_metric(slider->thumb_width),
		.thumb_height = forma_metric(slider->thumb_height),
		.thumb_rounding = forma_rounding(slider->thumb_rounding),
		.disabled = forma_bool(slider->disabled),
		.name = forma_string(slider->widget.name),
		.on_change = NULL,
		.userdata = NULL
	};
	return true;
}

bool forma_slider_set_on_change(FormaWidget *widget, FormaSliderChangeFn callback, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaSlider *slider = forma_slider_from_widget(widget);
	if (!slider) return false;
	slider->on_change = callback;
	slider->userdata = userdata;
	return true;
}