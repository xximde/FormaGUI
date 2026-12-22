#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_progress.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_primitives.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"

#include "core/forma_internal.h"

#define FORMA_PROGRESS_DEFAULT_MIN 0.0f
#define FORMA_PROGRESS_DEFAULT_MAX 1.0f
#define FORMA_PROGRESS_DEFAULT_VALUE 0.0f

typedef struct {
	FormaWidget widget;
	float min;
	float max;
	float value;
	FormaColor fill_color;
	float track_height;
} FormaProgress;

typedef struct {
	float min;
	float max;
	float value;
	FormaSize width;
	FormaSize height;
	FormaColor background;
	FormaColor fill_color;
	float track_height;
	float rounding;
	FormaConstraints constraints;
} FormaProgressState;

static const FormaWidgetClass forma_progress_class;

static FormaProgress *forma_progress_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_progress_class ? (FormaProgress *)widget : NULL; }
static const FormaProgress *forma_progress_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_progress_class ? (const FormaProgress *)widget : NULL; }

static bool forma_progress_domain_valid(float min, float max, float value) {
	if (!isfinite(min) || !isfinite(max) || !isfinite(value) || !(max > min)) return false;
	float range = max - min;
	return forma_float_positive_valid(range);
}

static float forma_progress_ratio(const FormaProgress *progress) { return (progress->value - progress->min) / (progress->max - progress->min); }

static FormaProgressState forma_progress_default_state(void) {
	return (FormaProgressState){
		.min = FORMA_PROGRESS_DEFAULT_MIN,
		.max = FORMA_PROGRESS_DEFAULT_MAX,
		.value = FORMA_PROGRESS_DEFAULT_VALUE,
		.width = forma_size_auto(),
		.height = forma_size_auto(),
		.background = forma_track_default_background(),
		.fill_color = forma_track_default_fill(),
		.track_height = FORMA_TRACK_DEFAULT_HEIGHT,
		.rounding = FORMA_TRACK_DEFAULT_RADIUS
	};
}

static FormaProgressState forma_progress_current_state(const FormaProgress *progress) {
	return (FormaProgressState){
		.min = progress->min,
		.max = progress->max,
		.value = progress->value,
		.width = progress->widget.dimensions.width,
		.height = progress->widget.dimensions.height,
		.background = progress->widget.background,
		.fill_color = progress->fill_color,
		.track_height = progress->track_height,
		.rounding = progress->widget.rounding,
		.constraints = forma_widget_stored_constraints(&progress->widget)
	};
}

static bool forma_progress_apply_config(FormaProgressState *state, const FormaProgressConfig *config) {
	if (!state || !config) return false;
	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (!forma_metric_nonnegative_valid(config->track_height) || !forma_rounding_nonnegative_valid(config->rounding)) return false;

	if (forma_float_is_set(config->min)) state->min = config->min.value;
	if (forma_float_is_set(config->max)) state->max = config->max.value;
	if (forma_float_is_set(config->value)) state->value = config->value.value;
	if (forma_size_is_set(config->size.width)) state->width = config->size.width;
	if (forma_size_is_set(config->size.height)) state->height = config->size.height;
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_color_is_set(config->fill_color)) state->fill_color = config->fill_color;
	if (forma_metric_is_set(config->track_height)) state->track_height = config->track_height.value;
	if (forma_rounding_is_set(config->rounding)) state->rounding = config->rounding.value;
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;

	if (!forma_progress_domain_valid(state->min, state->max, state->value)) return false;
	if (!forma_widget_constraints_state_valid(state->constraints)) return false;
	state->value = forma_clampf(state->value, state->min, state->max);
	return true;
}

static bool forma_progress_commit(FormaProgress *progress, const FormaProgressState *state) {
	if (!progress || !state) return false;

	FormaDimensions old_layout = progress->widget.dimensions;
	FormaColor old_background = progress->widget.background;

	if (!forma_widget_set_dimensions(&progress->widget, (FormaDimensions){.width = state->width, .height = state->height})) return false;
	/* Unset background (создание без фона, clear_background) — допустимое
	 * состояние: шаг пропускается, текущее значение widget не трогается,
	 * иначе частичный set после clear падал бы на unset-цвете. */
	if (forma_color_is_set(state->background) &&
		!forma_widget_set_background(&progress->widget, state->background)) {
		(void)forma_widget_set_dimensions(&progress->widget, old_layout);
		return false;
	}
	if (!forma_widget_set_rounding(&progress->widget, state->rounding)) {
		(void)forma_widget_set_background(&progress->widget, old_background);
		(void)forma_widget_set_dimensions(&progress->widget, old_layout);
		return false;
	}

	progress->min = state->min;
	progress->max = state->max;
	progress->value = state->value;
	progress->fill_color = state->fill_color;
	progress->track_height = state->track_height;
	forma_widget_constraints_apply(&progress->widget, &state->constraints);
	return true;
}

static void forma_progress_destroy(FormaWidget *widget) { free((FormaProgress *)widget); }

static FormaWidgetSize forma_progress_measure(FormaWidget *widget, void *context) {
	(void)context;
	const FormaProgress *progress = (const FormaProgress *)widget;
	/* LAY-33: intrinsic минимум по обеим осям = высота трека — AUTO-размер
	 * в Box даёт видимый чип вместо невидимого нуля. Длину бара задаёт
	 * пользователь через FILL/FIXED/PERCENT. */
	return (FormaWidgetSize){.width = progress->track_height, .height = progress->track_height};
}

static void forma_progress_draw(const FormaProgress *progress, struct nk_context *nk, struct nk_rect bounds) {
	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	FormaTrackGeometry geometry = forma_track_geometry(bounds.x, bounds.w, bounds.y, bounds.h, progress->track_height, progress->widget.rounding, forma_progress_ratio(progress));
	FormaColor background = progress->widget.background;
	FormaColor fill = progress->fill_color;
	forma_track_draw(canvas, &geometry, forma_nuklear_color(background), forma_nuklear_color(fill));
}

static FormaVisitResult forma_progress_enter(FormaWidget *widget, void *context) {
	FormaProgress *progress = (FormaProgress *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);
	forma_progress_draw(progress, nk, bounds);
	return FORMA_VISIT_CHILDREN;
}

static const FormaWidgetClass forma_progress_class = {
	.accepts_children = false,
	.enter = forma_progress_enter,
	.measure = forma_progress_measure,
	.destroy = forma_progress_destroy
};

FormaWidget *forma_progress_create(FormaWindow *window, const FormaProgressConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaProgressState state = forma_progress_default_state();
	/* The defaults already pass apply_config, so a missing config needs no merge pass. */
	if (config && !forma_progress_apply_config(&state, config)) return NULL;

	FormaProgress *progress = calloc(1, sizeof(*progress));
	if (!progress) return NULL;
	if (!forma_widget_init(&progress->widget, window, &forma_progress_class)) {
		free(progress);
		return NULL;
	}

	if (!forma_progress_commit(progress, &state)) {
		forma_widget_destroy_unchecked(&progress->widget);
		return NULL;
	}

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&progress->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&progress->widget);
		return NULL;
	}
	return &progress->widget;
}

bool forma_progress_set(FormaWidget *widget, const FormaProgressConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaProgress *progress = forma_progress_from_widget(widget);
	if (!progress || !config) return false;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaProgressState state = forma_progress_current_state(progress);
	if (!forma_progress_apply_config(&state, config)) {
		free(staged_name);
		return false;
	}
	if (!forma_progress_commit(progress, &state)) {
		free(staged_name);
		return false;
	}
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_progress_get(const FormaWidget *widget, FormaProgressConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaProgress *progress = forma_progress_from_widget_const(widget);
	if (!progress || !config) return false;

	*config = (FormaProgressConfig){
		.min = forma_float(progress->min),
		.max = forma_float(progress->max),
		.value = forma_float(progress->value),
		.size = progress->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&progress->widget),
		.background = progress->widget.background,
		.fill_color = progress->fill_color,
		.track_height = forma_metric(progress->track_height),
		.rounding = forma_rounding(progress->widget.rounding),
		.name = forma_string(progress->widget.name)
	};
	return true;
}