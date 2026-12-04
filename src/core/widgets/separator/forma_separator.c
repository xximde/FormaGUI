#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_separator.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

#define FORMA_SEPARATOR_DEFAULT_THICKNESS 1.0f
#define FORMA_SEPARATOR_DEFAULT_DASH_LENGTH 6.0f
#define FORMA_SEPARATOR_DEFAULT_GAP_LENGTH 4.0f
#define FORMA_SEPARATOR_DEFAULT_COLOR forma_rgba(255, 255, 255, 24)

typedef struct {
	FormaWidget widget;
	FormaColor color;
	float thickness;
	float dash_length;
	float gap_length;
	FormaSeparatorStyle style;
	FormaSeparatorOrientation orientation;
} FormaSeparator;

static const FormaWidgetClass forma_separator_class;

static FormaSeparator *forma_separator_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_separator_class ? (FormaSeparator *)widget : NULL; }
static const FormaSeparator *forma_separator_from_const_widget(const FormaWidget *widget) { return widget && widget->klass == &forma_separator_class ? (const FormaSeparator *)widget : NULL; }

static bool forma_separator_orientation_valid(FormaSeparatorOrientation orientation) {
	switch (orientation) {
		case FORMA_SEPARATOR_ORIENTATION_UNSET:
		case FORMA_SEPARATOR_HORIZONTAL:
		case FORMA_SEPARATOR_VERTICAL: return true;
		default: return false;
	}
}

static bool forma_separator_style_valid(FormaSeparatorStyle style) {
	switch (style) {
		case FORMA_SEPARATOR_STYLE_UNSET:
		case FORMA_SEPARATOR_STYLE_SOLID:
		case FORMA_SEPARATOR_STYLE_DASHED:
		case FORMA_SEPARATOR_STYLE_DOTTED: return true;
		default: return false;
	}
}

static void forma_separator_destroy(FormaWidget *widget) { free((FormaSeparator *)widget); }

static FormaWidgetSize forma_separator_measure(FormaWidget *widget, void *context) {
	(void)context;
	FormaSeparator *separator = (FormaSeparator *)widget;
	/* LAY-33: intrinsic минимум по обеим осям = толщина разделителя:
	 * AUTO-размер перпендикулярно линии был нулевым — разделитель невидим.
	 * Протяжённость линии (как и прогресс-бара) задаётся пользователем
	 * через FILL/FIXED/PERCENT; ориентация на меру больше не влияет. */
	return (FormaWidgetSize){.width = separator->thickness, .height = separator->thickness};
}

static void forma_separator_draw_solid(struct nk_command_buffer *canvas, struct nk_rect bounds, float thickness, FormaSeparatorOrientation orientation, struct nk_color color) {
	if (orientation == FORMA_SEPARATOR_VERTICAL) {
		float x = bounds.x + (bounds.w - thickness) * 0.5f;
		nk_fill_rect(canvas, nk_rect(x, bounds.y, thickness, bounds.h), 0.0f, color);
		return;
	}
	float y = bounds.y + (bounds.h - thickness) * 0.5f;
	nk_fill_rect(canvas, nk_rect(bounds.x, y, bounds.w, thickness), 0.0f, color);
}

/* Ограничение защищает Nuklear command buffer от чрезмерного числа примитивов. */
#define FORMA_SEPARATOR_MAX_SEGMENTS 4096

static void forma_separator_draw_pattern(struct nk_command_buffer *canvas, struct nk_rect bounds, float thickness, float segment_length, float gap_length, FormaSeparatorOrientation orientation, struct nk_color color, bool dotted) {
	float length = orientation == FORMA_SEPARATOR_VERTICAL ? bounds.h : bounds.w;
	if (!isfinite(length) || length <= 0.0f || !isfinite(thickness) || thickness <= 0.0f) return;

	float segment = fminf(segment_length, length);
	float step = segment + gap_length;
	if (!isfinite(step) || step <= 0.0f) return;

	/* Считаем в double, не преобразуя произвольно большое значение в size_t. */
	double raw_count = floor(((double)length + gap_length) / step);
	size_t count = raw_count < 1.0 ? 1 : raw_count > FORMA_SEPARATOR_MAX_SEGMENTS ? FORMA_SEPARATOR_MAX_SEGMENTS : (size_t)raw_count;
	if (raw_count > FORMA_SEPARATOR_MAX_SEGMENTS && count > 1) step = (length - segment) / (float)(count - 1);
	float pattern_length = (float)((double)segment + (double)(count - 1) * step);
	float start = (length - pattern_length) * 0.5f;
	float cross = orientation == FORMA_SEPARATOR_VERTICAL ? bounds.x + (bounds.w - thickness) * 0.5f : bounds.y + (bounds.h - thickness) * 0.5f;

	for (size_t i = 0; i < count; i++) {
		float position = start + (float)i * step;
		struct nk_rect rect = orientation == FORMA_SEPARATOR_VERTICAL ? nk_rect(cross, bounds.y + position, thickness, segment) : nk_rect(bounds.x + position, cross, segment, thickness);
		if (dotted) nk_fill_circle(canvas, rect, color);
		else nk_fill_rect(canvas, rect, 0.0f, color);
	}
}

static void forma_separator_draw_dashed(struct nk_command_buffer *canvas, struct nk_rect bounds, float thickness, float dash_length, float gap_length, FormaSeparatorOrientation orientation, struct nk_color color) {
	forma_separator_draw_pattern(canvas, bounds, thickness, dash_length, gap_length, orientation, color, false);
}

static void forma_separator_draw_dotted(struct nk_command_buffer *canvas, struct nk_rect bounds, float thickness, float gap_length, FormaSeparatorOrientation orientation, struct nk_color color) {
	float length = orientation == FORMA_SEPARATOR_VERTICAL ? bounds.h : bounds.w;
	forma_separator_draw_pattern(canvas, bounds, thickness, fminf(thickness, length), gap_length, orientation, color, true);
}

static FormaVisitResult forma_separator_enter(FormaWidget *widget, void *context) {
	FormaSeparator *separator = (FormaSeparator *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);

	float cross_size = separator->orientation == FORMA_SEPARATOR_VERTICAL ? bounds.w : bounds.h;
	float length = separator->orientation == FORMA_SEPARATOR_VERTICAL ? bounds.h : bounds.w;
	if (cross_size <= 0.0f || length <= 0.0f || separator->thickness <= 0.0f) return FORMA_VISIT_CHILDREN;

	float thickness = separator->thickness;
	if (thickness > cross_size) thickness = cross_size;

	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	struct nk_color color = forma_nuklear_color(separator->color);

	switch (separator->style) {
		case FORMA_SEPARATOR_STYLE_DASHED:
			forma_separator_draw_dashed(canvas, bounds, thickness, separator->dash_length, separator->gap_length, separator->orientation, color);
			break;
		case FORMA_SEPARATOR_STYLE_DOTTED:
			forma_separator_draw_dotted(canvas, bounds, thickness, separator->gap_length, separator->orientation, color);
			break;
		case FORMA_SEPARATOR_STYLE_SOLID:
		default:
			forma_separator_draw_solid(canvas, bounds, thickness, separator->orientation, color);
			break;
	}
	return FORMA_VISIT_CHILDREN;
}

static const FormaWidgetClass forma_separator_class = {
	.accepts_children = false,
	.enter = forma_separator_enter,
	.measure = forma_separator_measure,
	.destroy = forma_separator_destroy
};

FormaWidget *forma_separator_create(FormaWindow *window, const FormaSeparatorConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name && !forma_widget_name_valid(config->name)) return NULL;

	FormaSeparatorConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.width) || !forma_optional_size_valid(initial.height)) return NULL;
	if (!forma_metric_nonnegative_valid(initial.thickness) || !forma_metric_positive_valid(initial.dash_length) || !forma_metric_nonnegative_valid(initial.gap_length)) return NULL;
	if (!forma_separator_style_valid(initial.style) || !forma_separator_orientation_valid(initial.orientation)) return NULL;

	FormaConstraints constraints = {
		.min_width = initial.min_width,
		.max_width = initial.max_width,
		.min_height = initial.min_height,
		.max_height = initial.max_height
	};
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaSeparator *separator = calloc(1, sizeof(*separator));
	if (!separator) return NULL;
	if (!forma_widget_init(&separator->widget, window, &forma_separator_class)) {
		free(separator);
		return NULL;
	}

	separator->color = forma_color_is_set(initial.color) ? initial.color : FORMA_SEPARATOR_DEFAULT_COLOR;
	separator->thickness = forma_metric_is_set(initial.thickness) ? initial.thickness.value : FORMA_SEPARATOR_DEFAULT_THICKNESS;
	separator->dash_length = forma_metric_is_set(initial.dash_length) ? initial.dash_length.value : FORMA_SEPARATOR_DEFAULT_DASH_LENGTH;
	separator->gap_length = forma_metric_is_set(initial.gap_length) ? initial.gap_length.value : FORMA_SEPARATOR_DEFAULT_GAP_LENGTH;
	separator->style = initial.style != FORMA_SEPARATOR_STYLE_UNSET ? initial.style : FORMA_SEPARATOR_STYLE_SOLID;
	separator->orientation = initial.orientation != FORMA_SEPARATOR_ORIENTATION_UNSET ? initial.orientation : FORMA_SEPARATOR_HORIZONTAL;

	if (!forma_widget_set_layout(&separator->widget, (FormaLayout){.width = forma_widget_resolve_size(initial.width), .height = forma_widget_resolve_size(initial.height)})) {
		forma_widget_destroy_unchecked(&separator->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&separator->widget, &constraints);
	if (config && !forma_widget_name_register(&separator->widget, config->name)) {
		forma_widget_destroy_unchecked(&separator->widget);
		return NULL;
	}
	return &separator->widget;
}

bool forma_separator_set(FormaWidget *widget, const FormaSeparatorConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaSeparator *separator = forma_separator_from_widget(widget);
	if (!separator || !config) return false;

	if (!forma_optional_size_valid(config->width) || !forma_optional_size_valid(config->height)) return false;
	if (!forma_metric_nonnegative_valid(config->thickness) || !forma_metric_positive_valid(config->dash_length) || !forma_metric_nonnegative_valid(config->gap_length)) return false;
	if (!forma_separator_style_valid(config->style) || !forma_separator_orientation_valid(config->orientation)) return false;

	FormaConstraints constraints = {
		.min_width = config->min_width,
		.max_width = config->max_width,
		.min_height = config->min_height,
		.max_height = config->max_height
	};
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	char *staged_name = NULL;
	if (config->name && !forma_widget_name_stage(widget, config->name, &staged_name)) return false;

	FormaLayout layout = separator->widget.layout;
	if (forma_size_is_set(config->width)) layout.width = config->width;
	if (forma_size_is_set(config->height)) layout.height = config->height;

	FormaColor color = separator->color;
	float thickness = separator->thickness;
	float dash_length = separator->dash_length;
	float gap_length = separator->gap_length;
	FormaSeparatorStyle style = separator->style;
	FormaSeparatorOrientation orientation = separator->orientation;

	if (forma_color_is_set(config->color)) color = config->color;
	if (forma_metric_is_set(config->thickness)) thickness = config->thickness.value;
	if (forma_metric_is_set(config->dash_length)) dash_length = config->dash_length.value;
	if (forma_metric_is_set(config->gap_length)) gap_length = config->gap_length.value;
	if (config->style != FORMA_SEPARATOR_STYLE_UNSET) style = config->style;
	if (config->orientation != FORMA_SEPARATOR_ORIENTATION_UNSET) orientation = config->orientation;

	separator->widget.layout = layout;
	separator->color = color;
	separator->thickness = thickness;
	separator->dash_length = dash_length;
	separator->gap_length = gap_length;
	separator->style = style;
	separator->orientation = orientation;
	forma_widget_constraints_apply(widget, &constraints);
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_separator_get(const FormaWidget *widget, FormaSeparatorConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaSeparator *separator = forma_separator_from_const_widget(widget);
	if (!separator || !config) return false;

	*config = (FormaSeparatorConfig){
		.width = separator->widget.layout.width,
		.height = separator->widget.layout.height,
		.min_width = separator->widget.min_width,
		.max_width = separator->widget.max_width,
		.min_height = separator->widget.min_height,
		.max_height = separator->widget.max_height,
		.color = separator->color,
		.thickness = forma_metric(separator->thickness),
		.dash_length = forma_metric(separator->dash_length),
		.gap_length = forma_metric(separator->gap_length),
		.style = separator->style,
		.orientation = separator->orientation,
		.name = separator->widget.name
	};
	return true;
}