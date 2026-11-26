#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_button.h>
#include <forma/forma_widget.h>

#include "rendering/forma_effect_state_internal.h"
#include "core/forma_validate_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_text_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

#define FORMA_BUTTON_DEFAULT_BORDER_WIDTH 1.0f
#define FORMA_BUTTON_DEFAULT_PADDING_X 2.0f
#define FORMA_BUTTON_DEFAULT_PADDING_Y 2.0f
#define FORMA_BUTTON_DEFAULT_RADIUS 0.0f

typedef struct {
	FormaWidget widget;
	FormaEffectState effects;
	char *text;
	char *ellipsis_buffer;
	size_t ellipsis_capacity;
	FormaColor text_color;
	FormaColor hover_text_color;
	FormaColor active_text_color;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor border_color;
	float border_width;
	float padding_x;
	float padding_y;
	FormaButtonAlign alignment;
	FormaTextOverflow overflow;
	bool disabled;
	FormaButtonClickFn on_click;
	void *userdata;
} FormaButton;

static const FormaWidgetClass forma_button_class;

static char *forma_button_copy_text(const char *text) {
	if (!text) text = "";
	size_t size = strlen(text) + 1;
	char *copy = malloc(size);
	if (!copy) return NULL;
	memcpy(copy, text, size);
	return copy;
}

/* P07: ellipsis-буфер живёт только в режиме ELLIPSIS, растёт вместе с
 * текстом и сохраняет ёмкость между обновлениями. false — выделение не
 * удалось, состояние button не меняется. */
static bool forma_button_ellipsis_reserve(FormaButton *button, size_t text_length) {
	size_t needed = text_length + FORMA_TEXT_ELLIPSIS_EXTRA;
	if (button->ellipsis_capacity >= needed) return true;
	void *(*alloc_fn)(void *, size_t) = forma_text_ellipsis_alloc_hook ? forma_text_ellipsis_alloc_hook : realloc;
	char *grown = alloc_fn(button->ellipsis_buffer, needed);
	if (!grown) return false;
	button->ellipsis_buffer = grown;
	button->ellipsis_capacity = needed;
	return true;
}

static void forma_button_ellipsis_release(FormaButton *button) {
	free(button->ellipsis_buffer);
	button->ellipsis_buffer = NULL;
	button->ellipsis_capacity = 0;
}

static FormaButton *forma_button_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_button_class ? (FormaButton *)widget : NULL; }
static const FormaButton *forma_button_from_const_widget(const FormaWidget *widget) { return widget && widget->klass == &forma_button_class ? (const FormaButton *)widget : NULL; }
static bool forma_button_string_valid(const char *text) { return !text || strlen(text) <= INT_MAX - 1; }
static bool forma_button_alignment_valid(FormaButtonAlign alignment) { return alignment >= FORMA_BUTTON_ALIGN_UNSET && alignment <= FORMA_BUTTON_ALIGN_RIGHT; }
static bool forma_button_overflow_valid(FormaTextOverflow overflow) { return overflow == FORMA_TEXT_OVERFLOW_UNSET || overflow == FORMA_TEXT_OVERFLOW_CLIP || overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS; }

static nk_flags forma_button_nuklear_alignment(FormaButtonAlign alignment) {
	switch (alignment) {
		case FORMA_BUTTON_ALIGN_LEFT: return NK_TEXT_LEFT;
		case FORMA_BUTTON_ALIGN_RIGHT: return NK_TEXT_RIGHT;
		case FORMA_BUTTON_ALIGN_CENTER:
		default: return NK_TEXT_CENTERED;
	}
}

static FormaColor forma_button_state_background(const FormaWidget *widget, const FormaColor *state_color) { return forma_color_is_set(*state_color) ? *state_color : widget->background; }
static FormaColor forma_button_state_text_color(const FormaButton *button, const FormaColor *state_color) { return forma_color_is_set(*state_color) ? *state_color : button->text_color; }

static void forma_button_destroy(FormaWidget *widget) {
	FormaButton *button = (FormaButton *)widget;
	free(button->text);
	free(button->ellipsis_buffer);
	free(button);
}

static FormaWidgetSize forma_button_measure(FormaWidget *widget, void *context) {
	FormaButton *button = (FormaButton *)widget;
	struct nk_context *nk = context;
	if (!nk || !nk->style.font || !nk->style.font->width) return (FormaWidgetSize){0};

	const struct nk_user_font *font = nk->style.font;
	int length = (int)strlen(button->text);
	float width = font->width(font->userdata, font->height, button->text, length);
	/* Nuklear uses rounding as content inset on both axes (nk_do_button). */
	return (FormaWidgetSize){
		.width = width + 2.0f * (button->padding_x + button->border_width + widget->radius),
		.height = font->height + 2.0f * (button->padding_y + button->border_width + widget->radius)
	};
}

static FormaVisitResult forma_button_enter(FormaWidget *widget, void *context) {
	FormaButton *button = (FormaButton *)widget;
	struct nk_context *nk = context;

	/* nk_button_label draws its label unconditionally, so a sub-1.0 extent
	 * (nk_widget int-truncates bounds) would render text outside the slot. */
	struct nk_rect bounds = nk_widget_bounds(nk);
	if ((int)bounds.w <= 0 || (int)bounds.h <= 0) {
		nk_spacer(nk);
		return FORMA_VISIT_CHILDREN;
	}

	FormaColor normal_background = widget->background;
	FormaColor hover_background = forma_button_state_background(widget, &button->hover_background);
	FormaColor active_background = forma_button_state_background(widget, &button->active_background);
	bool has_normal_background = forma_color_is_set(normal_background);
	bool has_hover_background = forma_color_is_set(hover_background);
	bool has_active_background = forma_color_is_set(active_background);

	FormaColor normal_text_color = button->text_color;
	FormaColor hover_text_color = forma_button_state_text_color(button, &button->hover_text_color);
	FormaColor active_text_color = forma_button_state_text_color(button, &button->active_text_color);
	bool has_normal_text_color = forma_color_is_set(normal_text_color);
	bool has_hover_text_color = forma_color_is_set(hover_text_color);
	bool has_active_text_color = forma_color_is_set(active_text_color);
	bool has_border_color = forma_color_is_set(button->border_color);

	/* F2: видимое указание клавиатурного фокуса - focused кнопка без hover
	 * использует hover-визуал плюс кольцо фокуса (после отрисовки). */
	bool hovered = !button->disabled &&
		nk_input_is_mouse_hovering_rect(&nk->input, bounds) &&
		!forma_overlay_pointer_blocked(widget->window, nk->input.mouse.pos.x, nk->input.mouse.pos.y);
	bool focus_visual = forma_focus_is_focused(widget->window, forma_object_id(&widget->object)) && !hovered;
	if (focus_visual) {
		normal_background = hover_background;
		normal_text_color = hover_text_color;
		has_normal_background = forma_color_is_set(normal_background);
		has_normal_text_color = forma_color_is_set(normal_text_color);
	}

	unsigned items = 0, colors = 0, floats = 0, vec2s = 0;
	if (has_normal_background) items += nk_style_push_style_item(nk, &nk->style.button.normal, nk_style_item_color(forma_nuklear_color(normal_background)));
	if (has_hover_background) items += nk_style_push_style_item(nk, &nk->style.button.hover, nk_style_item_color(forma_nuklear_color(hover_background)));
	if (has_active_background) items += nk_style_push_style_item(nk, &nk->style.button.active, nk_style_item_color(forma_nuklear_color(active_background)));

	if (has_normal_text_color) colors += nk_style_push_color(nk, &nk->style.button.text_normal, forma_nuklear_color(normal_text_color));
	if (has_hover_text_color) colors += nk_style_push_color(nk, &nk->style.button.text_hover, forma_nuklear_color(hover_text_color));
	if (has_active_text_color) colors += nk_style_push_color(nk, &nk->style.button.text_active, forma_nuklear_color(active_text_color));
	if (has_border_color) colors += nk_style_push_color(nk, &nk->style.button.border_color, forma_nuklear_color(button->border_color));

	floats += nk_style_push_float(nk, &nk->style.button.border, button->border_width);
	floats += nk_style_push_float(nk, &nk->style.button.rounding, widget->radius);
	vec2s += nk_style_push_vec2(nk, &nk->style.button.padding, nk_vec2(button->padding_x, button->padding_y));

	nk_flags old_alignment = nk->style.button.text_alignment;
	nk->style.button.text_alignment = forma_button_nuklear_alignment(button->alignment);

	/* B02: у кнопки вне canvas-clip текст отбрасывается в nk_draw_text по
	 * пересечению (до измерения), а клик по ней невозможен - ellipsize не
	 * выполняется. Сама nk_button_label идёт прежним путём: слот и
	 * click-состояние должны обрабатываться всегда. */
	const char *render_text = button->text;
	{
		struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
		struct nk_rect clip = canvas->clip;
		bool text_visible = !canvas->use_clipping ||
			NK_INTERSECT(bounds.x, bounds.y, bounds.w, bounds.h, clip.x, clip.y, clip.w, clip.h);
		if (text_visible && button->overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS && button->ellipsis_buffer && nk->style.font) {
			float available = bounds.w - 2.0f * (nk->style.button.padding.x + nk->style.button.border + nk->style.button.rounding);
			size_t capacity = forma_text_ellipsis_capacity(button->text);
			if (forma_text_ellipsize(nk->style.font, button->text, available, button->ellipsis_buffer, capacity)) render_text = button->ellipsis_buffer;
		}
	}

	forma_effect_state_draw(&button->effects, nk, bounds, widget->radius);
	if (button->disabled) nk_widget_disable_begin(nk);
	nk_bool clicked = nk_button_label(nk, render_text);
	if (button->disabled) nk_widget_disable_end(nk);

	nk->style.button.text_alignment = old_alignment;

	while (vec2s--) nk_style_pop_vec2(nk);
	while (floats--) nk_style_pop_float(nk);
	while (colors--) nk_style_pop_color(nk);
	while (items--) nk_style_pop_style_item(nk);

	if (forma_focus_is_focused(widget->window, forma_object_id(&widget->object)))
		forma_widget_draw_focus_ring(nk, bounds, widget->radius,
			has_border_color ? button->border_color : hover_text_color);

	/* nk_button_label активируется по press-edge позиционно; гейт press-стороны
	 * (0.9.0-C1) разрешает активацию только цели DOWN-edge кадра, чтобы
	 * перекрытый сверху виджет не срабатывал под ним. */
	if (clicked && forma_widget_input_allowed(widget, nk, button->disabled) && button->on_click) button->on_click(widget, button->userdata);
	return FORMA_VISIT_CHILDREN;
}

static bool forma_button_is_enabled(const FormaWidget *widget) {
	return widget && !((const FormaButton *)widget)->disabled;
}

/* Клавиатурная активация focused кнопки (Enter/Space, 0.9.1 §4): тот же
 * callback, что и click-путь traversal. */
static void forma_button_activate(FormaWidget *widget) {
	const FormaButton *button = forma_button_from_const_widget(widget);
	if (!button || button->disabled || !button->on_click) return;
	button->on_click(widget, button->userdata);
}

static const FormaWidgetClass forma_button_class = {
	.enter = forma_button_enter,
	.measure = forma_button_measure,
	.destroy = forma_button_destroy,
	.is_enabled = forma_button_is_enabled,
	.focusable = true,
	.activate = forma_button_activate
};

FormaWidget *forma_button_create(FormaWindow *window, const FormaButtonConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name && !forma_widget_name_valid(config->name)) return NULL;

	FormaButtonConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.width) || !forma_optional_size_valid(initial.height)) return NULL;
	if (!forma_metric_nonnegative_valid(initial.border_width) || !forma_metric_nonnegative_valid(initial.padding_x) || !forma_metric_nonnegative_valid(initial.padding_y) || !forma_metric_nonnegative_valid(initial.radius)) return NULL;
	if (!forma_button_alignment_valid(initial.alignment) || !forma_button_overflow_valid(initial.overflow) || !forma_button_string_valid(initial.text)) return NULL;

	FormaConstraints constraints = {
		.min_width = initial.min_width,
		.max_width = initial.max_width,
		.min_height = initial.min_height,
		.max_height = initial.max_height
	};
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaEffectState effects = {0};
	if (!forma_effect_state_prepare(&effects, initial.effects)) return NULL;

	FormaButton *button = calloc(1, sizeof(*button));
	if (!button) return NULL;
	if (!forma_widget_init(&button->widget, window, &forma_button_class)) {
		free(button);
		return NULL;
	}

	button->text = forma_button_copy_text(initial.text);
	if (!button->text) {
		forma_widget_destroy_unchecked(&button->widget);
		return NULL;
	}

	/* P07: ellipsis-буфер нужен только режиму ELLIPSIS. */
	button->overflow = initial.overflow != FORMA_TEXT_OVERFLOW_UNSET ? initial.overflow : FORMA_TEXT_OVERFLOW_CLIP;
	if (button->overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS &&
		!forma_button_ellipsis_reserve(button, strlen(button->text))) {
		forma_widget_destroy_unchecked(&button->widget);
		return NULL;
	}

	button->effects = effects;
	button->hover_background = initial.hover_background;
	button->active_background = initial.active_background;
	button->text_color = initial.text_color;
	button->hover_text_color = initial.hover_text_color;
	button->active_text_color = initial.active_text_color;
	button->border_color = initial.border_color;
	button->border_width = forma_metric_is_set(initial.border_width) ? initial.border_width.value : FORMA_BUTTON_DEFAULT_BORDER_WIDTH;
	button->padding_x = forma_metric_is_set(initial.padding_x) ? initial.padding_x.value : FORMA_BUTTON_DEFAULT_PADDING_X;
	button->padding_y = forma_metric_is_set(initial.padding_y) ? initial.padding_y.value : FORMA_BUTTON_DEFAULT_PADDING_Y;
	button->alignment = initial.alignment != FORMA_BUTTON_ALIGN_UNSET ? initial.alignment : FORMA_BUTTON_ALIGN_CENTER;
	button->disabled = forma_bool_is_set(initial.disabled) ? initial.disabled.value : false;
	button->on_click = initial.on_click;
	button->userdata = initial.userdata;

	FormaLayout layout = {.width = forma_widget_resolve_size(initial.width), .height = forma_widget_resolve_size(initial.height)};
	float radius = forma_metric_is_set(initial.radius) ? initial.radius.value : FORMA_BUTTON_DEFAULT_RADIUS;

	if (!forma_widget_set_layout(&button->widget, layout) ||
		(forma_color_is_set(initial.background) && !forma_widget_set_background(&button->widget, initial.background)) ||
		!forma_widget_set_radius(&button->widget, radius)) {
		forma_widget_destroy_unchecked(&button->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&button->widget, &constraints);

	if (config && !forma_widget_name_register(&button->widget, config->name)) {
		forma_widget_destroy_unchecked(&button->widget);
		return NULL;
	}
	return &button->widget;
}

bool forma_button_set(FormaWidget *widget, const FormaButtonConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button || !config) return false;

	if (!forma_optional_size_valid(config->width) || !forma_optional_size_valid(config->height)) return false;
	if (!forma_metric_nonnegative_valid(config->border_width) || !forma_metric_nonnegative_valid(config->padding_x) || !forma_metric_nonnegative_valid(config->padding_y) || !forma_metric_nonnegative_valid(config->radius)) return false;
	if (!forma_button_alignment_valid(config->alignment) || !forma_button_overflow_valid(config->overflow) || !forma_button_string_valid(config->text)) return false;

	FormaConstraints constraints = {
		.min_width = config->min_width,
		.max_width = config->max_width,
		.min_height = config->min_height,
		.max_height = config->max_height
	};
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	FormaEffectState effects = button->effects;
	if (!forma_effect_state_prepare(&effects, config->effects)) return false;

	FormaLayout layout = button->widget.layout;
	if (forma_size_is_set(config->width)) layout.width = config->width;
	if (forma_size_is_set(config->height)) layout.height = config->height;

	char *staged_name = NULL;
	if (config->name && !forma_widget_name_stage(widget, config->name, &staged_name)) return false;

	char *text = NULL;

	/* P07: тот же текст не перераспределяет буферы; копирование до
	 * освобождения старого — config->text может псевдонимить button->text. */
	if (config->text && strcmp(config->text, button->text) != 0) {
		text = forma_button_copy_text(config->text);
		if (!text) {
			free(staged_name);
			return false;
		}
	}

	/* Режим ELLIPSIS гарантирует буфер нужной ёмкости (в т.ч. при смене
	 * текста без смены режима); уход из ELLIPSIS освобождает буфер. */
	if ((config->overflow != FORMA_TEXT_OVERFLOW_UNSET ? config->overflow : button->overflow) == FORMA_TEXT_OVERFLOW_ELLIPSIS) {
		if (!forma_button_ellipsis_reserve(button, text ? strlen(text) : strlen(button->text))) {
			free(text);
			free(staged_name);
			return false;
		}
	} else if (config->overflow != FORMA_TEXT_OVERFLOW_UNSET) {
		forma_button_ellipsis_release(button);
	}

	if (text) {
		free(button->text);
		button->text = text;
	}

	button->effects = effects;
	button->widget.layout = layout;
	if (forma_color_is_set(config->background)) button->widget.background = config->background;
	if (forma_color_is_set(config->hover_background)) button->hover_background = config->hover_background;
	if (forma_color_is_set(config->active_background)) button->active_background = config->active_background;
	if (forma_color_is_set(config->text_color)) button->text_color = config->text_color;
	if (forma_color_is_set(config->hover_text_color)) button->hover_text_color = config->hover_text_color;
	if (forma_color_is_set(config->active_text_color)) button->active_text_color = config->active_text_color;
	if (forma_color_is_set(config->border_color)) button->border_color = config->border_color;
	if (forma_metric_is_set(config->border_width)) button->border_width = config->border_width.value;
	if (forma_metric_is_set(config->padding_x)) button->padding_x = config->padding_x.value;
	if (forma_metric_is_set(config->padding_y)) button->padding_y = config->padding_y.value;
	if (forma_metric_is_set(config->radius)) button->widget.radius = config->radius.value;
	if (config->alignment != FORMA_BUTTON_ALIGN_UNSET) button->alignment = config->alignment;
	if (config->overflow != FORMA_TEXT_OVERFLOW_UNSET) button->overflow = config->overflow;
	if (forma_bool_is_set(config->disabled)) button->disabled = config->disabled.value;

	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_constraints_apply(widget, &constraints);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_button_get(const FormaWidget *widget, FormaButtonConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaButton *button = forma_button_from_const_widget(widget);
	if (!button || !config) return false;

	*config = (FormaButtonConfig){
		.text = button->text,
		.width = button->widget.layout.width,
		.height = button->widget.layout.height,
		.min_width = button->widget.min_width,
		.max_width = button->widget.max_width,
		.min_height = button->widget.min_height,
		.max_height = button->widget.max_height,
		.background = button->widget.background,
		.hover_background = button->hover_background,
		.active_background = button->active_background,
		.text_color = button->text_color,
		.hover_text_color = button->hover_text_color,
		.active_text_color = button->active_text_color,
		.border_color = button->border_color,
		.border_width = forma_metric(button->border_width),
		.padding_x = forma_metric(button->padding_x),
		.padding_y = forma_metric(button->padding_y),
		.radius = forma_metric(button->widget.radius),
		.alignment = button->alignment,
		.overflow = button->overflow,
		.disabled = forma_bool(button->disabled),
		.effects = forma_effect_state_get(&button->effects),
		.name = button->widget.name,
		.on_click = NULL,
		.userdata = NULL
	};
	return true;
}

bool forma_button_clear_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->text_color = (FormaColor){0};
	return true;
}

bool forma_button_clear_hover_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->hover_background = (FormaColor){0};
	return true;
}

bool forma_button_clear_active_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->active_background = (FormaColor){0};
	return true;
}

bool forma_button_clear_hover_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->hover_text_color = (FormaColor){0};
	return true;
}

bool forma_button_clear_active_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->active_text_color = (FormaColor){0};
	return true;
}

bool forma_button_set_on_click(FormaWidget *widget, FormaButtonClickFn on_click, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaButton *button = forma_button_from_widget(widget);
	if (!button) return false;
	button->on_click = on_click;
	button->userdata = userdata;
	return true;
}
