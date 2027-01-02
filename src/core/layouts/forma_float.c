#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_float.h>
#include <forma/forma_widget.h>

#include "rendering/forma_effect_state_internal.h"
#include "core/forma_validate_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"

#include "core/forma_internal.h"

typedef struct {
	FormaWidget widget;
	FormaEffectState effects;
	FormaPadding padding;
	/* Сдвиг детей в layout space по X: left - min(left, right) >= 0;
	 * Nuklear запекает group_padding.x = min(left, right), поэтому
	 * асимметрия left/right компенсируется координатами children. */
	float pad_offset_x;
	bool scrollable;
	bool clip;

	float available_width;
	float available_height;

	/*
	 * Хранилище подсистемы прокрутки FormaGUI (см. FormaBox::scroll):
	 * offset — источник истины, native-ячейки — представление для
	 * placement; прокрутка всегда NO_SCROLLBAR со стороны Nuklear.
	 */
	FormaScrollState scroll;
	bool layout_space_open;
	/* Идентификатор восстановления цепи от group_begin этого кадра
	 * (см. forma_box_internal.h); восстанавливается group_end. */
	unsigned int clip_restore_id;

	char name[64];
} FormaFloatLayout;

typedef struct {
	FormaDimensions dimensions;
	FormaConstraints constraints;
	FormaPadding padding;
	FormaColor background;
	float rounding;
	bool scrollable;
	bool clip;
	FormaEffectState effects;
} FormaFloatState;

static const FormaWidgetClass forma_float_class;

static FormaFloatLayout *forma_float_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_float_class ? (FormaFloatLayout *)widget : NULL; }
static const FormaFloatLayout *forma_float_from_widget_const(const FormaWidget *widget) { return widget && widget->klass == &forma_float_class ? (const FormaFloatLayout *)widget : NULL; }

static FormaFloatState forma_float_default_state(void) {
	return (FormaFloatState){
		.dimensions = {
			.width = forma_size_auto(),
			.height = forma_size_auto()
		}
	};
}

static FormaFloatState forma_float_current_state(const FormaFloatLayout *floating) {
	return (FormaFloatState){
		.dimensions = floating->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&floating->widget),
		.padding = floating->padding,
		.background = floating->widget.background,
		.rounding = floating->widget.rounding,
		.scrollable = floating->scrollable,
		.clip = floating->clip,
		.effects = floating->effects
	};
}

static bool forma_float_prepare_state(FormaFloatState *state, const FormaFloatConfig *config) {
	if (!state || !config) return false;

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

	if (forma_color_is_set(config->background)) state->background = config->background;

	if (forma_rounding_is_set(config->rounding)) {
		if (!forma_float_nonnegative_valid(config->rounding.value)) return false;
		state->rounding = config->rounding.value;
	}

	if (forma_bool_is_set(config->scrollable)) state->scrollable = config->scrollable.value;
	if (forma_bool_is_set(config->clip)) state->clip = config->clip.value;
	if (config->constraints.min_width.set) state->constraints.min_width = config->constraints.min_width;
	if (config->constraints.max_width.set) state->constraints.max_width = config->constraints.max_width;
	if (config->constraints.min_height.set) state->constraints.min_height = config->constraints.min_height;
	if (config->constraints.max_height.set) state->constraints.max_height = config->constraints.max_height;
	if (!forma_effect_state_prepare(&state->effects, config->effects)) return false;

	return forma_required_size_valid(state->dimensions.width) &&
		forma_required_size_valid(state->dimensions.height) &&
		forma_widget_constraints_state_valid(state->constraints) &&
		forma_padding_nonnegative_valid(state->padding) &&
		forma_float_nonnegative_valid(state->rounding);
}

static void forma_float_commit_state(FormaFloatLayout *floating, const FormaFloatState *state) {
	bool disable_scroll = floating->scrollable && !state->scrollable;

	floating->widget.dimensions = state->dimensions;
	floating->padding = state->padding;
	floating->widget.background = state->background;
	floating->widget.rounding = state->rounding;
	floating->scrollable = state->scrollable;
	floating->clip = state->clip;
	floating->effects = state->effects;
	forma_widget_constraints_apply(&floating->widget, &state->constraints);

	if (disable_scroll) {
		/* Отключение прокрутки сбрасывает offset в ноль; native-представление
		 * синхронизируется в следующем enter(). */
		forma_scroll_set_offset(&floating->scroll, FORMA_SCROLL_X, 0.0f);
		forma_scroll_set_offset(&floating->scroll, FORMA_SCROLL_Y, 0.0f);
	}
}

static FormaNodeIndex forma_float_node(const FormaFloatLayout *floating) {
	if (!floating || !floating->widget.window) return FORMA_NODE_INVALID;
	return forma_tree_find(&floating->widget.window->tree, forma_object_id(&floating->widget.object));
}

/*
 * Возвращает preferred размер FloatLayout.
 *
 * Intrinsic-размер Float зависит только от размеров видимых children и
 * собственного padding. Позиции children относятся только к Arrange.
 */
static FormaWidgetSize forma_float_measure(FormaWidget *widget, void *context) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	FormaNodeIndex node = forma_float_node(floating);
	if (node == FORMA_NODE_INVALID) return (FormaWidgetSize){0};

	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);
	float width = 0.0f;
	float height = 0.0f;

	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);

		if (child && forma_tree_is_visible(tree, child_node)) {
			FormaWidgetSize child_size = forma_widget_measure_both_axes(child, context);
			if (child_size.width > width) width = child_size.width;
			if (child_size.height > height) height = child_size.height;
		}

		child_node = forma_tree_next_sibling(tree, child_node);
	}

	width += floating->padding.left + floating->padding.right;
	height += floating->padding.top + floating->padding.bottom;

	return (FormaWidgetSize){
		.width = width,
		.height = height
	};
}

/*
 * L1: preferred размер FloatLayout при ограниченной ширине — максимум высот
 * children при их итоговой ширине плюс padding; позиции в измерении не
 * участвуют, как в unconstrained measure. AUTO-высота child измеряется
 * при его ширине (FIXED — значение, FILL — min — как в measure_both_axes);
 * резерв полос прокрутки в измерении не учитывается.
 *
 * SONUS B1: available_width — уже финальная ширина Float, разрешённая и
 * заклампленная родителем (FIXED-кламп, PERCENT-доля, AUTO-intrinsic);
 * declared режим здесь не читается, иначе FIXED+max, PERCENT и AUTO+max
 * измеряют контент не при той ширине, при которой произойдёт layout.
 */
static FormaWidgetSize forma_float_measure_constrained(FormaWidget *widget, void *context, float available_width) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	FormaNodeIndex node = forma_float_node(floating);
	if (node == FORMA_NODE_INVALID) return (FormaWidgetSize){0};
	if (!isfinite(available_width) || available_width < 0.0f) return forma_float_measure(widget, context);

	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);

	float width = available_width;

	float inner_width = width - floating->padding.left - floating->padding.right;
	if (inner_width < 0.0f) inner_width = 0.0f;

	float height = 0.0f;
	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);
		if (child && forma_tree_is_visible(tree, child_node)) {
			float child_width = forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, inner_width, context);
			float child_height = forma_widget_resolve_intrinsic_axis_constrained(child, FORMA_WIDGET_AXIS_HEIGHT, child_width, context);
			if (child_height > height) height = child_height;
		}
		child_node = forma_tree_next_sibling(tree, child_node);
	}

	height += floating->padding.top + floating->padding.bottom;
	return (FormaWidgetSize){.width = width, .height = height};
}

/*
 * Открывает Nuklear group, занимающую slot родительского layout; прокрутка
 * под управлением FormaGUI, механика открытия и стилей общая,
 * см. forma_nuklear_group_begin().
 */
static FormaVisitResult forma_float_enter(FormaWidget *widget, void *context) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	struct nk_context *nk = context;

	floating->available_width = 0.0f;
	floating->available_height = 0.0f;
	floating->layout_space_open = false;
	floating->scroll.content.x = 0.0f;
	floating->scroll.content.y = 0.0f;
	forma_scroll_sync_native(&floating->scroll);

	/* Guarded so a plain float container never pays for nk_widget_bounds(). */
	if (floating->effects.gauss_enabled) forma_effect_state_draw(&floating->effects, nk, forma_scope_canvas(widget->window), nk_widget_bounds(nk), widget->rounding);

	/* Nuklear group_padding симметричен по X и запекается в bounds/clip:
	 * берём min(left, right), асимметрия компенсируется координатами
	 * children в before_child. Vertical padding становится origin'ом
	 * layout space (фиксирован при скролле). */
	float pad_nk_x = fminf(floating->padding.left, floating->padding.right);
	if (!forma_nuklear_group_begin(widget->window, nk, floating->name,
			&floating->scroll.native_offset_x, &floating->scroll.native_offset_y,
			widget->background, widget->rounding, pad_nk_x, floating->padding.top,
			&FORMA_CLIP_FUNNEL_VIEW(widget->window), floating->clip, &floating->clip_restore_id))
		return FORMA_SKIP_CHILDREN;

	/* Собственный регион контейнера гейтится собственной цепью (CLIP_OFF =
	 * цепи нет — патч не нужен, регион остаётся с id предка). */
	if (floating->clip_restore_id != FORMA_NUKLEAR_GROUP_CLIP_OFF)
		forma_window_patch_hit_region_clip(widget->window, forma_object_id(&widget->object),
			widget->window->clip_current_id);

	struct nk_panel *panel = forma_scope_layout(widget->window);
	floating->scroll.group_bounds = panel->bounds;
	floating->scroll.visible_rect = panel->clip;

	return FORMA_VISIT_CHILDREN;
}

/*
 * Подготавливает свободное статическое layout space.
 *
 * Nuklear запёк group_padding.x = min(left, right) в bounds, поэтому полная
 * ширина content area = bounds.w + 2*min - left - right; вертикальный
 * group_padding (= top) входит в начальную row и origin layout space,
 * bottom вычитается вручную. Схема идентична Box, см.
 * forma_box_children_begin: content area (screen space) захватывается в
 * scroll.content_rect для forma_scrollbar_leave, дети сдвигаются на
 * pad_offset_x = left - min.
 *
 * Высота layout space не меньше viewport height и расширяется до нижней
 * границы content. Это позволяет штатному Nuklear group обеспечить
 * вертикальный scrolling.
 */
static void forma_float_children_begin(FormaWidget *widget, void *context) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	struct nk_context *nk = context;
	FormaNodeIndex node = forma_float_node(floating);
	if (node == FORMA_NODE_INVALID) return;

	struct nk_panel *panel = forma_scope_layout(widget->window);
	if (!panel) return;

	float pad_nk_x = fminf(floating->padding.left, floating->padding.right);
	floating->pad_offset_x = floating->padding.left - pad_nk_x;

	float content_width = panel->bounds.w + 2.0f * pad_nk_x - floating->padding.left - floating->padding.right;
	float content_height = panel->bounds.h - floating->padding.top - floating->padding.bottom;
	if (content_width < 0.0f) content_width = 0.0f;
	if (content_height < 0.0f) content_height = 0.0f;
	if (floating->scrollable)
		floating->scroll.content_rect = nk_rect(panel->bounds.x + floating->pad_offset_x, panel->bounds.y + floating->padding.top, content_width, content_height);

	/* Reserved-space scrollbar (этап 3): резерв — как у Box, см.
	 * forma_box_children_begin. */
	floating->available_width = content_width -
		(floating->scrollable ? forma_scrollbar_reserve_x(&floating->scroll, nk) : 0.0f);
	floating->available_height = content_height -
		(floating->scrollable ? forma_scrollbar_reserve_y(&floating->scroll, nk) : 0.0f);

	if (floating->available_width < 0.0f) floating->available_width = 0.0f;
	if (floating->available_height < 0.0f) floating->available_height = 0.0f;

	float scroll_extent_limit = forma_nuklear_scroll_extent_limit(nk, panel);
	float space_height = floating->available_height < scroll_extent_limit
		? floating->available_height : scroll_extent_limit;
	uint32_t visible_count = 0;

	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex child_node = forma_tree_first_child(tree, node);

	while (child_node != FORMA_NODE_INVALID) {
		FormaWidget *child = forma_tree_widget(tree, child_node);

		if (child && forma_tree_is_visible(tree, child_node)) {
			float child_width = forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, floating->available_width, nk);
			float child_height = child->dimensions.height.mode == FORMA_SIZE_AUTO
				/* L1: AUTO-высота при итоговой ширине child — как в before_child. */
				? forma_widget_resolve_intrinsic_axis_constrained(child, FORMA_WIDGET_AXIS_HEIGHT, child_width, nk)
				: forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_HEIGHT, floating->available_height, nk);
			float y = 0.0f;
			/* Pivot применяется так же, как в before_child: extent должен
			 * отражать фактическое размещение child. */
			if (forma_pos_resolve_pivot(child->position_y, floating->available_height, child_height, child->pivot_y, &y)) {
				double bottom = (double)y + (double)child_height;
				if (isfinite(bottom) && bottom > space_height && bottom <= scroll_extent_limit)
					space_height = (float)bottom;
			}
			visible_count++;
		}

		child_node = forma_tree_next_sibling(tree, child_node);
	}

	if (space_height < 0.0f) space_height = 0.0f;

	nk_layout_space_begin(nk, NK_STATIC, space_height, (int)visible_count);
	floating->layout_space_open = true;
}

static void forma_float_before_child(FormaWidget *widget, FormaWidget *child, void *context) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	struct nk_context *nk = context;
	if (!floating->layout_space_open) return;

	float x = 0.0f, y = 0.0f;
	float width = forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_WIDTH, floating->available_width, nk);
	float height = child->dimensions.height.mode == FORMA_SIZE_AUTO
		/* L1: AUTO-высота при итоговой ширине child. */
		? forma_widget_resolve_intrinsic_axis_constrained(child, FORMA_WIDGET_AXIS_HEIGHT, width, nk)
		: forma_widget_resolve_axis(child, FORMA_WIDGET_AXIS_HEIGHT, floating->available_height, nk);
	if (!forma_pos_resolve_pivot(child->position_x, floating->available_width, width, child->pivot_x, &x) ||
		!forma_pos_resolve_pivot(child->position_y, floating->available_height, height, child->pivot_y, &y)) {
		nk_layout_space_push(nk, nk_rect(0.0f, 0.0f, 0.0f, 0.0f));
		return;
	}

	struct nk_rect slot = nk_rect(x + floating->pad_offset_x, y, width, height);
	/* LAY-42: источник истины слота — контейнер: unsafe-rect (inf/NaN/выход
	 * из домена кастов Nuklear) выталкивается пустым слотом и не участвует
	 * в учёте extent. Домен проверяется в РЕЗОЛВЕННЫХ координатах: у
	 * прокручиваемого layout content-координата ребёнка может быть вне
	 * SHRT-домена, а итоговый widget-bound (то, что сверяет forma_widget.c)
	 * — мал после вычитания offset. */
	struct nk_rect resolved = slot;
	if (floating->scrollable) {
		resolved.x -= floating->scroll.offset.x;
		resolved.y -= floating->scroll.offset.y;
	}
	if (!forma_widget_nuklear_bounds_safe(resolved)) slot = nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
	else if (floating->scrollable) {
		/* Content extent для scroll core: правый/нижний край child в
		 * координатах content area (layout space минус pad_offset_x — FILL
		 * children обязаны давать extent ровно viewport, иначе асимметрия
		 * left > right дала бы фантомный scroll_max). Отрицательные координаты
		 * не расширяют extent: offset прокрутки неотрицателен, контент левее
		 * или выше origin недостижим прокруткой. */
		float right = x + width;
		float bottom = y + height;
		if (isfinite(right) && right > floating->scroll.content.x) floating->scroll.content.x = right;
		if (isfinite(bottom) && bottom > floating->scroll.content.y) floating->scroll.content.y = bottom;
	}

	nk_layout_space_push(nk, slot);
}

/*
 * Завершает кадр прокручиваемого FloatLayout: geometry, флаги полос,
 * track/thumb, hover и отрисовка — общая подсистема scroll, см.
 * forma_scrollbar.c и forma_box_leave (viewport — как у Box). Кламп offset
 * при изменении viewport/content виден в следующем кадре —
 * native-представление синхронизируется в enter().
 *
 * leave вызывается traversal только если enter вернул
 * FORMA_VISIT_CHILDREN, поэтому nk_group_end() внутри
 * forma_nuklear_group_end() соответствует успешному begin.
 */
static void forma_float_leave(FormaWidget *widget, void *context) {
	FormaFloatLayout *floating = (FormaFloatLayout *)widget;
	struct nk_context *nk = context;

	if (floating->scrollable) {
		forma_scroll_include_trailing_padding(&floating->scroll, floating->padding.right, floating->padding.bottom);
		forma_scrollbar_leave(widget->window, nk, widget, &floating->scroll);
		forma_scroll_update_steps(&floating->scroll);
	}

	float pad_nk_x = fminf(floating->padding.left, floating->padding.right);
	forma_nuklear_group_end(widget->window, nk, pad_nk_x, floating->padding.top, &floating->layout_space_open,
		&FORMA_CLIP_FUNNEL_VIEW(widget->window), floating->clip_restore_id);
}

static void forma_float_destroy(FormaWidget *widget) {
	free((FormaFloatLayout *)widget);
}

static FormaScrollState *forma_float_scroll_state(FormaWidget *widget) {
	FormaFloatLayout *floating = forma_float_from_widget(widget);
	return floating && floating->scrollable ? &floating->scroll : NULL;
}

static const FormaWidgetClass forma_float_class = {
	.capabilities = FORMA_WIDGET_CAP_LAYOUT_ROOT,
	.accepts_children = true,
	.enter = forma_float_enter,
	.children_begin = forma_float_children_begin,
	.before_child = forma_float_before_child,
	.leave = forma_float_leave,
	.measure = forma_float_measure,
	.measure_constrained = forma_float_measure_constrained,
	.scroll_state = forma_float_scroll_state,
	.destroy = forma_float_destroy
};

FormaScrollState *forma_float_scroll(FormaWidget *widget) {
	FormaFloatLayout *floating = forma_float_from_widget(widget);
	return floating ? &floating->scroll : NULL;
}

FormaWidget *forma_float_create(FormaWindow *window, const FormaFloatConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && forma_string_is_set(config->name) && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaFloatState state = forma_float_default_state();
	if (config && !forma_float_prepare_state(&state, config)) return NULL;

	FormaFloatLayout *floating = calloc(1, sizeof(*floating));
	if (!floating) return NULL;

	if (!forma_widget_init(&floating->widget, window, &forma_float_class)) {
		free(floating);
		return NULL;
	}

	forma_float_commit_state(floating, &state);
	snprintf(floating->name, sizeof(floating->name), "FormaFloat:%llu", (unsigned long long)forma_object_id(&floating->widget.object));

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&floating->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&floating->widget);
		return NULL;
	}
	return &floating->widget;
}

bool forma_float_set(FormaWidget *widget, const FormaFloatConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaFloatLayout *floating = forma_float_from_widget(widget);
	if (!floating || !config) return false;

	char *staged_name = NULL;
	if (forma_string_is_set(config->name) && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	FormaFloatState state = forma_float_current_state(floating);
	if (!forma_float_prepare_state(&state, config)) {
		free(staged_name);
		return false;
	}

	forma_float_commit_state(floating, &state);
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_float_get(const FormaWidget *widget, FormaFloatConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaFloatLayout *floating = forma_float_from_widget_const(widget);
	if (!floating || !config) return false;

	*config = (FormaFloatConfig){
		.size = {.width = floating->widget.dimensions.width, .height = floating->widget.dimensions.height},
		.constraints = {
			.min_width = floating->widget.min_width,
			.max_width = floating->widget.max_width,
			.min_height = floating->widget.min_height,
			.max_height = floating->widget.max_height
		},
		.padding = floating->padding,
		.background = floating->widget.background,
		.rounding = forma_rounding(floating->widget.rounding),
		.scrollable = forma_bool(floating->scrollable),
		.clip = forma_bool(floating->clip),
		.effects = forma_effect_state_get(&floating->effects),
		.name = forma_string(floating->widget.name)
	};

	return true;
}
