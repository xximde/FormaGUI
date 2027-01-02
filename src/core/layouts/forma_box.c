#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_box.h>

#include "core/layouts/forma_box_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "rendering/forma_effect_state_internal.h"
#include "core/forma_validate_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"

#include "core/forma_internal.h"

void *(*forma_box_alloc_hook)(size_t size) = NULL;
void (*forma_box_free_hook)(void *ptr) = NULL;

/* Единственный путь освобождения блока FormaBox: парный к alloc-шву.
 * Без free-шва перехват alloc бессмысленен — блок уходит хостному free,
 * и тест не может закрепить адрес (сценарий A4 в measure-кэше). */
static void forma_box_release(void *box) {
	if (forma_box_free_hook) forma_box_free_hook(box);
	else free(box);
}

typedef struct {
	FormaDirection direction;
	FormaDimensions dimensions;
	FormaConstraints constraints;
	FormaPadding padding;
	FormaSpacing spacing;
	FormaColor background;
	float rounding;
	bool scrollable;
	bool clip;
	FormaEffectState effects;
	FormaJustify justify;
} FormaBoxState;

static const FormaWidgetClass forma_box_class;

static FormaBox *forma_box_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_box_class ? (FormaBox *)widget : NULL; }
static const FormaBox *forma_box_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_box_class ? (const FormaBox *)widget : NULL; }
static bool forma_box_direction_valid(FormaDirection direction) { return direction == FORMA_DIRECTION_VERTICAL || direction == FORMA_DIRECTION_HORIZONTAL; }

static FormaBoxState forma_box_default_state(void) {
	return (FormaBoxState){
		.direction = FORMA_DIRECTION_VERTICAL,
		.dimensions = {.width = forma_size_auto(), .height = forma_size_auto()}
	};
}

static FormaBoxState forma_box_current_state(const FormaBox *box) {
	return (FormaBoxState){
		.direction = box->direction,
		.dimensions = box->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&box->widget),
		.padding = box->padding,
		.spacing = box->spacing,
		.background = box->widget.background,
		.rounding = box->widget.rounding,
		.scrollable = box->scrollable,
		.clip = box->clip,
		.effects = box->effects,
		.justify = box->justify
	};
}

static bool forma_box_prepare_state(FormaBoxState *state, const FormaBoxConfig *config) {
	if (!state || !config) return false;

	if (config->direction != FORMA_DIRECTION_UNSET) {
		if (!forma_box_direction_valid(config->direction)) return false;
		state->direction = config->direction;
	}
	if (forma_size_is_set(config->size.width)) {
		if (!forma_required_size_valid(config->size.width)) return false;
		state->dimensions.width = config->size.width;
	}
	if (forma_size_is_set(config->size.height)) {
		if (!forma_required_size_valid(config->size.height)) return false;
		state->dimensions.height = config->size.height;
	}
	if (forma_padding_is_set(config->padding)) {
		if (!forma_padding_nonnegative_valid(config->padding)) return false;
		state->padding = config->padding;
	}
	if (forma_spacing_is_set(config->spacing)) {
		if (!forma_spacing_nonnegative_valid(config->spacing)) return false;
		state->spacing = config->spacing;
	}
	if (forma_color_is_set(config->background)) state->background = config->background;
	if (forma_rounding_is_set(config->rounding)) {
		if (!forma_float_nonnegative_valid(config->rounding.value)) return false;
		state->rounding = config->rounding.value;
	}
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;
	if (forma_bool_is_set(config->scrollable)) state->scrollable = config->scrollable.value;
	if (forma_bool_is_set(config->clip)) state->clip = config->clip.value;
	if (config->justify != FORMA_JUSTIFY_UNSET) {
		switch (config->justify) {
			case FORMA_JUSTIFY_START:
			case FORMA_JUSTIFY_CENTER:
			case FORMA_JUSTIFY_END:
			case FORMA_JUSTIFY_SPACE_BETWEEN:
			case FORMA_JUSTIFY_SPACE_EVENLY: state->justify = config->justify; break;
			default: return false;
		}
	}
	if (!forma_effect_state_prepare(&state->effects, config->effects)) return false;

	return forma_box_direction_valid(state->direction) &&
		forma_required_size_valid(state->dimensions.width) &&
		forma_required_size_valid(state->dimensions.height) &&
		forma_widget_constraints_state_valid(state->constraints) &&
		forma_padding_nonnegative_valid(state->padding) &&
		forma_spacing_nonnegative_valid(state->spacing) &&
		forma_float_nonnegative_valid(state->rounding);
}

static void forma_box_commit_state(FormaBox *box, const FormaBoxState *state) {
	bool disable_scroll = box->scrollable && !state->scrollable;
	box->direction = state->direction;
	box->widget.dimensions = state->dimensions;
	box->padding = state->padding;
	box->spacing = state->spacing;
	box->widget.background = state->background;
	box->widget.rounding = state->rounding;
	box->scrollable = state->scrollable;
	box->clip = state->clip;
	box->effects = state->effects;
	box->justify = state->justify;
	forma_widget_constraints_apply(&box->widget, &state->constraints);
	if (disable_scroll) {
		/* Отключение прокрутки сбрасывает offset в ноль; native-представление
		 * синхронизируется в следующем enter(). */
		forma_scroll_set_offset(&box->scroll, FORMA_SCROLL_X, 0.0f);
		forma_scroll_set_offset(&box->scroll, FORMA_SCROLL_Y, 0.0f);
	}
}

bool forma_box_state_init(FormaBox *box, const FormaBoxConfig *config) {
	if (!box) return false;
	FormaBoxState state = forma_box_default_state();
	if (config && !forma_box_prepare_state(&state, config)) return false;
	forma_box_commit_state(box, &state);
	return true;
}

bool forma_box_state_apply(FormaBox *box, const FormaBoxConfig *config) {
	if (!box || !config) return false;
	FormaBoxState state = forma_box_current_state(box);
	if (!forma_box_prepare_state(&state, config)) return false;
	forma_box_commit_state(box, &state);
	forma_widget_measure_cache_touch(&box->widget);
	return true;
}

static FormaNodeIndex forma_box_node(FormaBox *box) {
	if (!box || !box->widget.window) return FORMA_NODE_INVALID;
	return forma_tree_find(&box->widget.window->tree, forma_object_id(&box->widget.object));
}

static FormaWidgetAxis forma_box_main_axis(const FormaBox *box) { return box->direction == FORMA_DIRECTION_VERTICAL ? FORMA_WIDGET_AXIS_HEIGHT : FORMA_WIDGET_AXIS_WIDTH; }
static FormaWidgetAxis forma_box_cross_axis(const FormaBox *box) { return box->direction == FORMA_DIRECTION_VERTICAL ? FORMA_WIDGET_AXIS_WIDTH : FORMA_WIDGET_AXIS_HEIGHT; }
static FormaSize forma_box_axis_size(const FormaWidget *widget, FormaWidgetAxis axis) { return axis == FORMA_WIDGET_AXIS_WIDTH ? widget->dimensions.width : widget->dimensions.height; }

static FormaMetric forma_box_axis_min(const FormaWidget *widget, FormaWidgetAxis axis) { return axis == FORMA_WIDGET_AXIS_WIDTH ? widget->min_width : widget->min_height; }
static FormaMetric forma_box_axis_max(const FormaWidget *widget, FormaWidgetAxis axis) { return axis == FORMA_WIDGET_AXIS_WIDTH ? widget->max_width : widget->max_height; }

/*
 * Обходит видимых FILL-children main axis и возвращает g(level) =
 * Σ clamp(level·weight[i], min[i], max[i]). g монотонно неубывает по level,
 * что даёт корректную бисекцию. Попутно считает children, для которых
 * min < level·weight < max строго: только им можно раздать остаток
 * округления, не выйдя за границы. Сумма в double (SONUS B3): float-сумма
 * больших max деградировала в inf внутри бисекции.
 */
static double forma_box_fill_level_eval(FormaTree *tree, FormaNodeIndex node, FormaWidgetAxis main_axis, float level, uint32_t *mid_count) {
	double sum = 0.0;
	uint32_t mid = 0;

	FormaNodeIndex child_node = forma_tree_first_child(tree, node);
	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			FormaSize main_size = forma_box_axis_size(child, main_axis);
			if (main_size.mode == FORMA_SIZE_FILL) {
				FormaMetric min_metric = forma_box_axis_min(child, main_axis);
				FormaMetric max_metric = forma_box_axis_max(child, main_axis);
				float min_value = min_metric.set ? min_metric.value : 0.0f;
				float max_value = max_metric.set ? max_metric.value : FLT_MAX;
				float target = level * child->weight;
				float value = target < min_value ? min_value : target > max_value ? max_value : target;
				sum += (double)value;
				if (target > min_value && target < max_value) mid++;
			}
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}

	if (mid_count) *mid_count = mid;
	return sum;
}

/*
 * Окончательный main-axis размер очередного FILL-child — чистая функция от
 * scalar-состояния Box и ограничений child, без per-child массивов:
 *
 * MIN_FLOOR: дефицит — каждый FILL-child получает свой min, содержимое
 * выходит за доступную область.
 * MAX_CAP: все max конечны и суммарно не превышают остаток — каждый получает
 * свой max.
 * LEVEL: единый уровень s*, найденный бисекцией из условия
 * Σ clamp(s*·weight, min, max) = remaining; строго внутренним по отношению
 * к своим границам children дополнительно достаётся остаток округления.
 * weight = 1 воспроизводит деление остатка поровну.
 */
static float forma_box_fill_child_size(const FormaBox *box, const FormaWidget *child) {
	if (box->fill_mode == FORMA_BOX_FILL_NONE) return (float)box->fill_main_size;

	FormaWidgetAxis main_axis = forma_box_main_axis(box);
	FormaMetric min_metric = forma_box_axis_min(child, main_axis);
	FormaMetric max_metric = forma_box_axis_max(child, main_axis);
	float min_value = min_metric.set ? min_metric.value : 0.0f;
	float max_value = max_metric.set ? max_metric.value : FLT_MAX;

	double value;
	switch (box->fill_mode) {
		case FORMA_BOX_FILL_MIN_FLOOR: value = min_value; break;
		case FORMA_BOX_FILL_MAX_CAP: value = max_value; break;
		case FORMA_BOX_FILL_SINGLE: value = box->fill_main_size; break;
		case FORMA_BOX_FILL_LEVEL:
			/* SONUS B3: произведение уровня на вес в double — при
			 * subnormal-весах уровень достигает ~1e47, float-произведение
			 * теряло весь диапазон; результат клампится и возвращается
			 * во float. */
			value = box->fill_main_size * (double)child->weight;
			if (value > (double)min_value && value < (double)max_value && box->fill_mid_count)
				value += box->fill_residual / (double)box->fill_mid_count;
			break;
		case FORMA_BOX_FILL_NONE:
		default: value = box->fill_main_size; break;
	}

	if (value < (double)min_value) value = min_value;
	if (value > (double)max_value) value = max_value;
	return (float)value;
}

/*
 * Возвращает preferred размер Box.
 *
 * FIXED children используют заданный размер, AUTO — concrete measure,
 * FILL/PERCENT вносят в intrinsic-размер только собственный min: без него
 * родитель не смог бы гарантировать минимум такому child при измерении
 * AUTO-контейнера.
 *
 * Margin child входит обеими сторонами: в главную ось (сумма) и в поперечную
 * (max). Фактически скрытые children не участвуют в измерении.
 *
 * Padding входит с обеих сторон, spacing — только между видимыми children.
 */
static FormaWidgetSize forma_box_measure(FormaWidget *widget, void *context) {
	FormaBox *box = (FormaBox *)widget;
	FormaNodeIndex node = forma_box_node(box);
	if (node == FORMA_NODE_INVALID) return (FormaWidgetSize){0};

	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);
	float width = 0.0f, height = 0.0f;
	uint32_t count = 0;

	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			FormaWidgetSize child_size = forma_widget_measure_both_axes(child, context);
			float child_width = child_size.width;
			float child_height = child_size.height;

			if (box->direction == FORMA_DIRECTION_VERTICAL) {
				if (child_width > width) width = child_width;
				height += child_height;
			} else {
				width += child_width;
				if (child_height > height) height = child_height;
			}
			count++;
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}

	if (count > 1) {
		if (box->direction == FORMA_DIRECTION_VERTICAL) height += box->spacing.value * (float)(count - 1);
		else width += box->spacing.value * (float)(count - 1);
	}

	width += box->padding.left + box->padding.right;
	height += box->padding.top + box->padding.bottom;
	return (FormaWidgetSize){.width = width, .height = height};
}

/*
 * Решает распределение главной оси между FILL-children и записывает
 * scalar-состояние Box (fill_mode/fill_main_size/fill_residual), общее для
 * arrange-фазы и height-for-width измерения горизонтального Box.
 *
 * Проходит видимых children: non-FILL main-размеры входят в used (PERCENT —
 * доля available_main; AUTO-высота вертикального Box — при итоговой ширине
 * available_width, та же последовательность, что в before_child), FILL —
 * собирают суммы min/max/весов. Затем remaining = available_main - used
 * распределяется water-filling'ом: size[i] = clamp(level·weight[i], min[i],
 * max[i]) с общим уровнем. Возвращает used; visible_count и суммы min/max —
 * наружу (justify и content_main_size в children_begin).
 *
 * SONUS B3: сумма весов в double — float-сумма конечных весов переполняется
 * в inf, уровень обнуляется, разность даёт NaN; subnormal-веса дают
 * уровень > FLT_MAX (children получают FLT_MAX).
 */
static float forma_box_solve_fill_main(FormaBox *box, FormaTree *tree, FormaNodeIndex node,
	FormaWidgetAxis main_axis, float available_main, float available_width, void *context,
	uint32_t *out_visible_count, float *out_fill_mins_sum, float *out_fill_maxs_sum) {
	float used = 0.0f;
	float fill_mins_sum = 0.0f;
	float fill_maxs_sum = 0.0f;
	double fill_weight_sum = 0.0;
	bool fill_all_maxs = true;
	bool fill_constrained = false;
	uint32_t fill_count = 0;
	uint32_t visible_count = 0;

	FormaNodeIndex child_node = forma_tree_first_child(tree, node);
	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			FormaSize main_size = forma_box_axis_size(child, main_axis);
			visible_count++;
			if (main_size.mode == FORMA_SIZE_FILL) {
				FormaMetric min_metric = forma_box_axis_min(child, main_axis);
				FormaMetric max_metric = forma_box_axis_max(child, main_axis);
				fill_mins_sum += min_metric.set ? min_metric.value : 0.0f;
				if (max_metric.set) fill_maxs_sum += max_metric.value;
				else fill_all_maxs = false;
				fill_weight_sum += (double)child->weight;
				if (min_metric.set || max_metric.set) fill_constrained = true;
				fill_count++;
			} else if (main_size.mode == FORMA_SIZE_PERCENT) {
				used += forma_widget_resolve_axis(child, main_axis, available_main, context);
			} else if (box->direction == FORMA_DIRECTION_VERTICAL && main_size.mode == FORMA_SIZE_AUTO) {
				/* L1: AUTO-высота при итоговой ширине child — та же
				 * разрешающая последовательность, что в before_child. */
				float child_width = forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, available_width, context);
				used += forma_widget_resolve_intrinsic_axis_constrained(child, main_axis, child_width, context);
			} else {
				used += forma_widget_resolve_intrinsic_axis(child, main_axis, context);
			}
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}

	float main_spacing = box->spacing.value;
	if (visible_count > 1) used += main_spacing * (float)(visible_count - 1);

	float remaining = available_main - used;
	box->fill_main_size = 0.0;
	box->fill_residual = 0.0;
	box->fill_mid_count = 0;
	box->fill_mode = FORMA_BOX_FILL_NONE;

	if (fill_count && remaining > 0.0f && fill_mins_sum < remaining) {
		if (fill_all_maxs && fill_maxs_sum <= remaining) {
			box->fill_mode = FORMA_BOX_FILL_MAX_CAP;
		} else if (fill_count == 1) {
			/* Точный путь: единственный FILL-child забирает весь остаток.
			 * Ветка гарантирует min < remaining и (max не задан или
			 * max > remaining), иначе сработали бы MAX_CAP/MIN_FLOOR,
			 * поэтому clamp в fill_child_size не изменит remaining. */
			box->fill_mode = FORMA_BOX_FILL_SINGLE;
			box->fill_main_size = remaining;
		} else if (!fill_constrained) {
			/* Точный путь: у всех FILL-children нет min/max, веса > 0 —
			 * g(level) = level·Σw, level = remaining/Σw решает уравнение
			 * без бисекции. Все children строго внутри границ, остаток
			 * round-off делится как в LEVEL. */
			box->fill_mode = FORMA_BOX_FILL_LEVEL;
			box->fill_main_size = (double)remaining / fill_weight_sum;
			box->fill_residual = (double)remaining - box->fill_main_size * fill_weight_sum;
			box->fill_mid_count = fill_count;
		} else {
			/* Бисекция g(level) = remaining: g(0) = Σ min < remaining по
			 * условию ветки. Верхняя граница удваивается, пока g(high) <
			 * remaining: вес < 1 может сдвинуть нужный уровень выше remaining,
			 * веса > 0 гарантируют монотонный рост g. Берётся нижняя граница:
			 * g(low) <= remaining, поэтому остаток round-off неотрицателен и
			 * алгебраически сокращает ошибку бисекции — каждый внутренний
			 * child получает точно (remaining - Σ pinned) / mid_count. */
			float low = 0.0f;
			float high = remaining;
			while (forma_box_fill_level_eval(tree, node, main_axis, high, NULL) < remaining && high <= FLT_MAX / 4.0f)
				high *= 2.0f;
			for (int iteration = 0; iteration < 32; iteration++) {
				float mid = low + (high - low) * 0.5f;
				if (forma_box_fill_level_eval(tree, node, main_axis, mid, NULL) < remaining) low = mid;
				else high = mid;
			}

			uint32_t mid_count = 0;
			double level_sum = forma_box_fill_level_eval(tree, node, main_axis, low, &mid_count);
			box->fill_mode = FORMA_BOX_FILL_LEVEL;
			box->fill_main_size = low;
			box->fill_residual = (double)remaining - level_sum;
			box->fill_mid_count = mid_count;
		}
	} else if (fill_count) {
		/* remaining <= 0 или Σ min >= remaining: минимальные размеры не
		 * помещаются, каждый FILL-child получает свой min (overflow). */
		box->fill_mode = FORMA_BOX_FILL_MIN_FLOOR;
	}

	if (out_visible_count) *out_visible_count = visible_count;
	if (out_fill_mins_sum) *out_fill_mins_sum = fill_mins_sum;
	if (out_fill_maxs_sum) *out_fill_maxs_sum = fill_maxs_sum;
	return used;
}

/*
 * L1 height-for-width: preferred размер горизонтального Box при ограниченной
 * ширине. Ширина каждого child разрешается тем же FILL-solver, что и в
 * arrange-фазе (резерв полос прокрутки в измерении не учитывается — его
 * знает только arrange), после чего высота Box — максимум intrinsic-высот
 * children при их итоговых ширинах, плюс вертикальный padding. SONUS:
 * ранее AUTO-высоты измерялись без привязки к ширине, и вертикальная
 * обёртка текста (WRAP Label во вложенном VBox) занижала высоту HBox.
 */
static FormaWidgetSize forma_box_measure_hfw(FormaWidget *widget, void *context, float available_width) {
	FormaBox *box = (FormaBox *)widget;
	FormaNodeIndex node = forma_box_node(box);
	if (node == FORMA_NODE_INVALID) return (FormaWidgetSize){0};
	if (!isfinite(available_width) || available_width < 0.0f) return forma_box_measure(widget, context);

	float inner_width = available_width - box->padding.left - box->padding.right;
	if (inner_width < 0.0f) inner_width = 0.0f;

	FormaTree *tree = &widget->window->tree;
	forma_box_solve_fill_main(box, tree, node, FORMA_WIDGET_AXIS_WIDTH, inner_width, inner_width, context,
		NULL, NULL, NULL);

	float height = 0.0f;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);
	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			float child_width = forma_box_axis_size(child, FORMA_WIDGET_AXIS_WIDTH).mode == FORMA_SIZE_FILL
				? forma_box_fill_child_size(box, child)
				: forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, inner_width, context);
			float child_height = forma_widget_resolve_intrinsic_axis_constrained(child, FORMA_WIDGET_AXIS_HEIGHT, child_width, context);
			if (child_height > height) height = child_height;
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}

	height += box->padding.top + box->padding.bottom;
	return (FormaWidgetSize){.width = available_width, .height = height};
}

/*
 * L1: preferred размер вертикального Box при ограниченной ширине — AUTO-
 * высоты children измеряются при их итоговой ширине, как в arrange-фазе.
 * SONUS B1: available_width — уже финальная ширина Box, разрешённая и
 * заклампленная родителем (FIXED-кламп, PERCENT-доля, AUTO-intrinsic);
 * declared режим здесь не читается, иначе FIXED+max, PERCENT и AUTO+max
 * измеряют контент не при той ширине, при которой произойдёт layout.
 * Горизонтальный Box не зависит от ограничения ширины (см. измерение
 * height-for-width ниже). Резерв полос прокрутки в измерении не
 * учитывается: его знает только arrange-фаза.
 */
static FormaWidgetSize forma_box_measure_constrained(FormaWidget *widget, void *context, float available_width) {
	FormaBox *box = (FormaBox *)widget;
	if (box->direction != FORMA_DIRECTION_VERTICAL) return forma_box_measure_hfw(widget, context, available_width);
	FormaNodeIndex node = forma_box_node(box);
	if (node == FORMA_NODE_INVALID) return (FormaWidgetSize){0};
	if (!isfinite(available_width) || available_width < 0.0f) return forma_box_measure(widget, context);

	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);

	float width = available_width;

	float inner_width = width - box->padding.left - box->padding.right;
	if (inner_width < 0.0f) inner_width = 0.0f;

	float height = 0.0f;
	uint32_t count = 0;
	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			float child_width = forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, inner_width, context);
			float child_height = forma_widget_resolve_intrinsic_axis_constrained(child, FORMA_WIDGET_AXIS_HEIGHT, child_width, context);
			height += child_height;
			count++;
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}
	if (count > 1) height += box->spacing.value * (float)(count - 1);
	height += box->padding.top + box->padding.bottom;
	return (FormaWidgetSize){.width = width, .height = height};
}

/*
 * Открывает Nuklear group Box; прокрутка под управлением FormaGUI,
 * механика открытия и стилей общая, см. forma_nuklear_group_begin().
 *
 * Group сначала занимает slot родителя с родительским spacing. Только после
 * этого текущий Box начинает собственный layout непосредственных children.
 */
FormaVisitResult forma_box_enter(FormaWidget *widget, void *context) {
	FormaBox *box = (FormaBox *)widget;
	struct nk_context *nk = context;

	box->layout_space_open = false;
	box->fill_main_size = 0.0f;
	box->fill_residual = 0.0f;
	box->fill_mid_count = 0;
	box->fill_mode = FORMA_BOX_FILL_NONE;
	box->cross_size = 0.0f;
	box->main_cursor = 0.0f;
	box->main_available = 0.0f;
	box->justify_shift = 0.0f;
	box->justify_gap = 0.0f;
	box->scroll.content.x = 0.0f;
	box->scroll.content.y = 0.0f;
	forma_scroll_sync_native(&box->scroll);

	/* Guarded so a plain box never pays for nk_widget_bounds(). */
	if (box->effects.gauss_enabled) forma_effect_state_draw(&box->effects, nk, forma_scope_canvas(widget->window), nk_widget_bounds(nk), widget->rounding);

	/* Nuklear group_padding симметричен по X и запекается в bounds/clip:
	 * min(left, right), асимметрия компенсируется в children_begin/
	 * before_child. Vertical padding становится origin'ом layout space
	 * (фиксирован при прокрутке); bottom учитывается вручную. */
	float pad_nk_x = fminf(box->padding.left, box->padding.right);
	if (!forma_nuklear_group_begin(widget->window, nk, box->name,
			&box->scroll.native_offset_x, &box->scroll.native_offset_y,
			widget->background, widget->rounding, pad_nk_x, box->padding.top,
			&FORMA_CLIP_FUNNEL_VIEW(widget->window), box->clip, &box->clip_restore_id))
		return FORMA_SKIP_CHILDREN;

	/* Собственный регион контейнера гейтится собственной цепью (CLIP_OFF =
	 * цепи нет — патч не нужен, регион остаётся с id предка). */
	if (box->clip_restore_id != FORMA_NUKLEAR_GROUP_CLIP_OFF)
		forma_window_patch_hit_region_clip(widget->window, forma_object_id(&widget->object),
			widget->window->clip_current_id);

	struct nk_panel *panel = forma_scope_layout(widget->window);
	box->scroll.group_bounds = panel->bounds;
	box->scroll.visible_rect = panel->clip;

	return FORMA_VISIT_CHILDREN;
}

/*
 * Подготавливает единый linear layout для обеих ориентаций Box.
 *
 * Отступы TRBL: Nuklear запёк group_padding.x = min(left, right), поэтому
 * content width = alloc.w - left - right восстанавливается из bounds.w
 * добавлением 2*min и вычетом left/right; вертикальная вставка top сидит в
 * origin layout space (запечена начальной строкой), bottom вычитается
 * вручную. Асимметрия left/right компенсируется сдвигом детей
 * pad_offset_x = left - min. Content area кадра (screen space, без резерва
 * полос) захватывается в scroll.content_rect для forma_scrollbar_leave.
 *
 * Main axis:
 * FIXED/AUTO занимают собственный размер (с учётом их min/max), PERCENT —
 * долю content-box главной оси, FILL-children делят положительный остаток
 * доступной области по water-filling с весами:
 * size[i] = clamp(level·weight[i], min[i], max[i]) с общим уровнем.
 * Дефицит оставляет каждому FILL-child его min (overflow), суммарные max
 * дают каждому его max. Margin child расходует главную ось обеими
 * сторонами у любого size mode.
 *
 * Положительный остаток после content (fill-LEVEL потребляет его целиком)
 * распределяется justify-политикой Box.
 *
 * Cross axis разрешается отдельно для каждого child в before_child.
 *
 * Nuklear spacing здесь не используется: spacing Box входит непосредственно
 * в координаты children (одно значение главной оси).
 */
static void forma_box_children_begin(FormaWidget *widget, void *context) {
	if (forma_box_children_prepare(widget, context))
		forma_box_children_solve(widget, context);
}

/* Фаза 1 children_begin: guards, pad-математика, content_rect, резервы полос,
 * cross/main available. Итерации по children нет; false означает, что solve
 * выполнять нельзя (нет node/panel — layout space не открыт). */
bool forma_box_children_prepare(FormaWidget *widget, void *context) {
	FormaBox *box = (FormaBox *)widget;
	struct nk_context *nk = context;
	FormaNodeIndex node = forma_box_node(box);
	if (node == FORMA_NODE_INVALID) return false;

	struct nk_panel *panel = forma_scope_layout(widget->window);
	if (!panel) return false;

	float pad_nk_x = fminf(box->padding.left, box->padding.right);
	box->pad_offset_x = box->padding.left - pad_nk_x;

	/* Reserved-space scrollbar (этап 3): полосы текущего кадра уже
	 * зарезервированы прошлым leave(); доступная область детей — content
	 * area без strip'ов полос. У не-прокручиваемого Box резерв всегда
	 * нулевой. bounds.w = alloc.w - 2*min(left,right), поэтому полная
	 * ширина content area = bounds.w + 2*min - left - right. */
	float content_width = panel->bounds.w + 2.0f * pad_nk_x - box->padding.left - box->padding.right;
	float content_height = panel->bounds.h - box->padding.top - box->padding.bottom;
	if (content_width < 0.0f) content_width = 0.0f;
	if (content_height < 0.0f) content_height = 0.0f;
	if (box->scrollable)
		box->scroll.content_rect = nk_rect(panel->bounds.x + box->pad_offset_x, panel->bounds.y + box->padding.top, content_width, content_height);

	float available_width = content_width - (box->scrollable ? forma_scrollbar_reserve_x(&box->scroll, nk) : 0.0f);
	float available_height = content_height - (box->scrollable ? forma_scrollbar_reserve_y(&box->scroll, nk) : 0.0f);
	if (available_width < 0.0f) available_width = 0.0f;
	if (available_height < 0.0f) available_height = 0.0f;

	box->cross_size = box->direction == FORMA_DIRECTION_VERTICAL ? available_width : available_height;
	box->main_available = box->direction == FORMA_DIRECTION_VERTICAL ? available_height : available_width;
	return true;
}

/* Фаза 2 children_begin: FILL-solver, justify, extent-кламп и открытие
 * layout space. Вызывается после успешной prepare. */
void forma_box_children_solve(FormaWidget *widget, void *context) {
	FormaBox *box = (FormaBox *)widget;
	struct nk_context *nk = context;
	FormaNodeIndex node = forma_box_node(box);
	if (node == FORMA_NODE_INVALID) return;
	/* Подготовка гарантирует валидный panel; повторное чтение без guard. */
	struct nk_panel *panel = forma_scope_layout(widget->window);

	FormaTree *tree = &widget->window->tree;
	FormaWidgetAxis main_axis = forma_box_main_axis(box);
	float available_main = box->main_available;
	float available_width = box->direction == FORMA_DIRECTION_VERTICAL ? box->cross_size : available_main;

	uint32_t visible_count = 0;
	float fill_mins_sum = 0.0f;
	float fill_maxs_sum = 0.0f;
	float used = forma_box_solve_fill_main(box, tree, node, main_axis, available_main, available_width, nk,
		&visible_count, &fill_mins_sum, &fill_maxs_sum);

	float remaining = available_main - used;

	float content_main_size;
	switch (box->fill_mode) {
		case FORMA_BOX_FILL_MIN_FLOOR: content_main_size = used + fill_mins_sum; break;
		case FORMA_BOX_FILL_MAX_CAP: content_main_size = used + fill_maxs_sum; break;
		case FORMA_BOX_FILL_SINGLE: content_main_size = used + box->fill_main_size; break;
		case FORMA_BOX_FILL_LEVEL: content_main_size = used + remaining; break;
		case FORMA_BOX_FILL_NONE:
		default: content_main_size = used; break;
	}

	/* Justify распределяет только положительный остаток: LEVEL потребляет
	 * его целиком, MIN_FLOOR переполняет — там no-op. */
	float justify_leftover = available_main - content_main_size;
	if (content_main_size < available_main) content_main_size = available_main;

	box->justify_shift = 0.0f;
	box->justify_gap = 0.0f;
	if (justify_leftover > 0.0f) {
		switch (box->justify) {
			case FORMA_JUSTIFY_CENTER: box->justify_shift = justify_leftover * 0.5f; break;
			case FORMA_JUSTIFY_END: box->justify_shift = justify_leftover; break;
			case FORMA_JUSTIFY_SPACE_BETWEEN:
				if (visible_count > 1) box->justify_gap = justify_leftover / (float)(visible_count - 1);
				break;
			case FORMA_JUSTIFY_SPACE_EVENLY:
				box->justify_gap = justify_leftover / (float)(visible_count + 1);
				box->justify_shift = box->justify_gap;
				break;
			case FORMA_JUSTIFY_START:
			case FORMA_JUSTIFY_UNSET: break;
		}
	}

	float space_height = box->direction == FORMA_DIRECTION_VERTICAL ? content_main_size : box->cross_size;
	float extent_limit = forma_nuklear_scroll_extent_limit(nk, panel);
	/* Виртуальная высота layout space ограничена int-доменом внутренних
	 * вычислений Nuklear так же, как у FloatLayout. Ограничение не затрагивает
	 * размеры children и распределение FILL. */
	if (!isfinite(space_height) || space_height > extent_limit) space_height = extent_limit;
	if (space_height < 0.0f) space_height = 0.0f;

	nk_layout_space_begin(nk, NK_STATIC, space_height, (int)visible_count);
	box->layout_space_open = true;
}

/*
 * Вычисляет окончательный rect очередного непосредственного child.
 *
 * Main axis располагается последовательно (justify-сдвиг первого child и
 * justify-зазоры входят в cursor), PERCENT-размер разрешается от
 * content-box главной оси.
 *
 * Cross-axis FIXED/AUTO сохраняет собственный размер и центрируется внутри
 * content-box; FILL/PERCENT занимают её долю. Заданный position-hint
 * разрешается с pivot child внутри content-box.
 */
void forma_box_before_child(FormaWidget *widget, FormaWidget *child, void *context) {
	FormaBox *box = (FormaBox *)widget;
	struct nk_context *nk = context;
	if (!box->layout_space_open) return;

	FormaWidgetAxis main_axis = forma_box_main_axis(box);
	FormaWidgetAxis cross_axis = forma_box_cross_axis(box);
	FormaSize main_size_mode = forma_box_axis_size(child, main_axis);
	float main_fill_size = main_size_mode.mode == FORMA_SIZE_PERCENT
		? box->main_available
		: forma_box_fill_child_size(box, child);

	float cross_available = box->cross_size;

	float main_size, cross_size;
	if (box->direction == FORMA_DIRECTION_VERTICAL) {
		/* L1: cross (width) разрешается до main (height) — AUTO-высота
		 * измеряется при итоговой ширине child (та же ширина, что в
		 * used children_begin). */
		cross_size = forma_widget_resolve_axis(child, cross_axis, cross_available, nk);
		main_size = main_size_mode.mode == FORMA_SIZE_AUTO
			? forma_widget_resolve_intrinsic_axis_constrained(child, main_axis, cross_size, nk)
			: forma_widget_resolve_axis(child, main_axis, main_fill_size, nk);
	} else {
		/* L1: cross (height) разрешается после main (width) — AUTO-высота
		 * измеряется при итоговой ширине child, как в measure_hfw. */
		main_size = forma_widget_resolve_axis(child, main_axis, main_fill_size, nk);
		cross_size = child->dimensions.height.mode == FORMA_SIZE_AUTO
			? forma_widget_resolve_intrinsic_axis_constrained(child, cross_axis, main_size, nk)
			: forma_widget_resolve_axis(child, cross_axis, cross_available, nk);
	}
	FormaPos cross_position = cross_axis == FORMA_WIDGET_AXIS_WIDTH ? child->position_x : child->position_y;
	float cross_pivot = cross_axis == FORMA_WIDGET_AXIS_WIDTH ? child->pivot_x : child->pivot_y;
	if (!cross_position.set) {
		FormaSize size = forma_box_axis_size(child, cross_axis);
		cross_position = size.mode != FORMA_SIZE_FILL && cross_size < cross_available
			? forma_pos_center(0.5f)
			: forma_pos_px(0.0f);
	}
	float cross_offset = 0.0f;
	bool position_valid = forma_pos_resolve_pivot(cross_position, cross_available, cross_size, cross_pivot, &cross_offset);
	struct nk_rect rect;

	/* cursor — начало main box child; advance включает justify-зазор.
	 * X сдвигается на pad_offset_x: layout space origin сидит на
	 * min(left, right), фактическая content area начинается на left. */
	box->main_cursor += box->justify_shift;
	if (!position_valid) rect = nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
	else {
		if (box->direction == FORMA_DIRECTION_VERTICAL) rect = nk_rect(cross_offset + box->pad_offset_x, box->main_cursor, cross_size, main_size);
		else rect = nk_rect(box->main_cursor + box->pad_offset_x, cross_offset, main_size, cross_size);

		/* LAY-42: источник истины слота — контейнер: unsafe-rect (inf/NaN/
		 * выход child-размера из домена кастов Nuklear) заменяется пустым
		 * слотом до учёта extent и до сдвига курсора — иначе курсор сохраняет
		 * unsafe main_size и сдвигает всех последующих детей. Проверка
		 * берёт РЕЗОЛВЕННЫЕ (viewport-относительные) координаты: в
		 * прокручиваемом контейнере main_cursor — контентная координата
		 * (в Recycler до десятков миллионов px) и вне вычитания offset
		 * ложно попадала бы в SHRT-домен-гейт, хотя итоговый widget-bound
		 * мал (тот же домен, что проверяет forma_widget.c before-child). */
		struct nk_rect resolved = rect;
		if (box->scrollable) {
			if (box->direction == FORMA_DIRECTION_VERTICAL) resolved.y -= box->scroll.offset.y;
			else resolved.x -= box->scroll.offset.x;
		}
		if (!forma_widget_nuklear_bounds_safe(resolved)) {
			rect = nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
			main_size = 0.0f;
		} else if (box->scrollable) {
			/* Content extent для scroll core: правый/нижний край child в
			 * координатах content area (layout space минус pad_offset_x —
			 * константный сдвиг не влияет на прокрутку, но FILL-children
			 * обязаны давать extent ровно viewport: иначе асимметрия
			 * left > right дала бы фантомный scroll_max). */
			float right = rect.x + rect.w - box->pad_offset_x;
			float bottom = rect.y + rect.h;
			if (isfinite(right) && right > box->scroll.content.x) box->scroll.content.x = right;
			if (isfinite(bottom) && bottom > box->scroll.content.y) box->scroll.content.y = bottom;
		}
	}

	nk_layout_space_push(nk, rect);
	float main_spacing = box->spacing.value;
	box->main_cursor += main_size + box->justify_gap + main_spacing;
	box->justify_shift = 0.0f;
}

/*
 * Завершает кадр прокручиваемого Box: geometry от зарезервированного
 * viewport, флаги полос следующего кадра, track/thumb, hover и отрисовка
 * полос — общая подсистема scroll (см. forma_scrollbar.c). Viewport берётся
 * из content_rect, захваченного в children_begin (content area без резерва
 * полос: bounds минус TRBL-отступы). Кламп offset при
 * изменении viewport/content виден в следующем кадре — native-представление
 * синхронизируется в enter().
 */
void forma_box_leave(FormaWidget *widget, void *context) {
	FormaBox *box = (FormaBox *)widget;
	struct nk_context *nk = context;

	if (box->scrollable) {
		forma_scroll_include_trailing_padding(&box->scroll, box->padding.right, box->padding.bottom);
		forma_scrollbar_leave(widget->window, nk, widget, &box->scroll);
		forma_scroll_update_steps(&box->scroll);
	}

	float pad_nk_x = fminf(box->padding.left, box->padding.right);
	forma_nuklear_group_end(widget->window, nk, pad_nk_x, box->padding.top, &box->layout_space_open,
		&FORMA_CLIP_FUNNEL_VIEW(widget->window), box->clip_restore_id);
}

static void forma_box_destroy(FormaWidget *widget) { forma_box_release((FormaBox *)widget); }

static FormaScrollState *forma_box_scroll_state(FormaWidget *widget) {
	FormaBox *box = forma_box_from_widget(widget);
	return box && box->scrollable ? &box->scroll : NULL;
}

static const FormaWidgetClass forma_box_class = {
	.capabilities = FORMA_WIDGET_CAP_LAYOUT_ROOT,
	.accepts_children = true,
	.enter = forma_box_enter,
	.children_begin = forma_box_children_begin,
	.before_child = forma_box_before_child,
	.leave = forma_box_leave,
	.measure = forma_box_measure,
	.measure_constrained = forma_box_measure_constrained,
	.scroll_state = forma_box_scroll_state,
	.destroy = forma_box_destroy
};

FormaScrollState *forma_box_scroll(FormaWidget *widget) {
	FormaBox *box = forma_box_from_widget(widget);
	return box ? &box->scroll : NULL;
}

FormaWidget *forma_box_create(FormaWindow *window, const FormaBoxConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && forma_string_is_set(config->name) && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaBox *box = forma_box_alloc_hook ? forma_box_alloc_hook(sizeof(*box)) : calloc(1, sizeof(*box));
	if (!box) return NULL;
	/* hook-путь несёт malloc-семантику (у hook нет calloc-варианта): код ниже
	 * рассчитан на обнулённую запись, как у calloc-ветки. */
	if (forma_box_alloc_hook) memset(box, 0, sizeof(*box));
	if (!forma_widget_init(&box->widget, window, &forma_box_class)) {
		forma_box_release(box);
		return NULL;
	}

	if (!forma_box_state_init(box, config)) {
		forma_widget_destroy_unchecked(&box->widget);
		return NULL;
	}
	snprintf(box->name, sizeof(box->name), "FormaBox:%llu", (unsigned long long)forma_object_id(&box->widget.object));

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&box->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&box->widget);
		return NULL;
	}
	return &box->widget;
}

bool forma_box_set(FormaWidget *widget, const FormaBoxConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaBox *box = forma_box_from_widget(widget);
	if (!box || !config) return false;

	char *staged_name = NULL;
	if (forma_string_is_set(config->name) && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	if (!forma_box_state_apply(box, config)) {
		free(staged_name);
		return false;
	}
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	return true;
}

bool forma_box_get(const FormaWidget *widget, FormaBoxConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaBox *box = forma_box_from_widget_const(widget);
	if (!box || !config) return false;

	*config = (FormaBoxConfig){
		.direction = box->direction,
		.size = {.width = box->widget.dimensions.width, .height = box->widget.dimensions.height},
		.constraints = {
			.min_width = box->widget.min_width,
			.max_width = box->widget.max_width,
			.min_height = box->widget.min_height,
			.max_height = box->widget.max_height
		},
		.padding = box->padding,
		.spacing = box->spacing,
		.background = box->widget.background,
		.rounding = forma_rounding(box->widget.rounding),
		.scrollable = forma_bool(box->scrollable),
		.clip = forma_bool(box->clip),
		.effects = forma_effect_state_get(&box->effects),
		.name = forma_string(box->widget.name),
		.justify = box->justify
	};
	return true;
}
