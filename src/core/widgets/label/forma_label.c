#include <float.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_label.h>
#include <forma/forma_widget.h>

#include "rendering/forma_effect_state_internal.h"
#include "core/forma_validate_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_text_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/forma_internal.h"

typedef struct {
	FormaWidget widget;
	FormaEffectState effects;
	char *text;
	char *ellipsis_buffer;
	size_t ellipsis_capacity;
	FormaColor text_color;
	FormaPadding padding;
	FormaHorizontalAlign horizontal_alignment;
	FormaVerticalAlign vertical_alignment;
	FormaTextOverflow overflow;
} FormaLabel;

static const FormaWidgetClass forma_label_class;

static char *forma_label_copy_text(const char *text) {
	if (!text) text = "";
	size_t size = strlen(text) + 1;
	char *copy = malloc(size);
	if (!copy) return NULL;
	memcpy(copy, text, size);
	return copy;
}

/* P07: ellipsis-буфер живёт только в режиме ELLIPSIS, растёт вместе с
 * текстом и сохраняет ёмкость между обновлениями. false — выделение не
 * удалось, состояние label не меняется. */
static bool forma_label_ellipsis_reserve(FormaLabel *label, size_t text_length) {
	size_t needed = text_length + FORMA_TEXT_ELLIPSIS_EXTRA;
	if (label->ellipsis_capacity >= needed) return true;
	void *(*alloc_fn)(void *, size_t) = forma_text_ellipsis_alloc_hook ? forma_text_ellipsis_alloc_hook : realloc;
	char *grown = alloc_fn(label->ellipsis_buffer, needed);
	if (!grown) return false;
	label->ellipsis_buffer = grown;
	label->ellipsis_capacity = needed;
	return true;
}

static void forma_label_ellipsis_release(FormaLabel *label) {
	free(label->ellipsis_buffer);
	label->ellipsis_buffer = NULL;
	label->ellipsis_capacity = 0;
}

static FormaLabel *forma_label_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_label_class ? (FormaLabel *)widget : NULL; }
static const FormaLabel *forma_label_from_const_widget(const FormaWidget *widget) { return widget && widget->klass == &forma_label_class ? (const FormaLabel *)widget : NULL; }
static bool forma_label_text_valid(FormaString text) { return !forma_string_is_set(text) || !text.value || strlen(text.value) <= INT_MAX - 1; }
static bool forma_label_alignment_valid(FormaHorizontalAlign alignment) {
	switch (alignment) {
		case FORMA_HORIZONTAL_ALIGN_UNSET:
		case FORMA_HORIZONTAL_ALIGN_LEFT:
		case FORMA_HORIZONTAL_ALIGN_CENTER:
		case FORMA_HORIZONTAL_ALIGN_RIGHT: return true;
		default: return false;
	}
}

static bool forma_label_vertical_alignment_valid(FormaVerticalAlign alignment) {
	switch (alignment) {
		case FORMA_VERTICAL_ALIGN_UNSET:
		case FORMA_VERTICAL_ALIGN_TOP:
		case FORMA_VERTICAL_ALIGN_CENTER:
		case FORMA_VERTICAL_ALIGN_BOTTOM: return true;
		default: return false;
	}
}

static bool forma_label_overflow_valid(FormaTextOverflow overflow) {
	return overflow == FORMA_TEXT_OVERFLOW_UNSET || overflow == FORMA_TEXT_OVERFLOW_CLIP || overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS || overflow == FORMA_TEXT_OVERFLOW_WRAP;
}

static nk_flags forma_label_horizontal_alignment(FormaHorizontalAlign alignment) {
	switch (alignment) {
		case FORMA_HORIZONTAL_ALIGN_CENTER: return NK_TEXT_ALIGN_CENTERED;
		case FORMA_HORIZONTAL_ALIGN_RIGHT: return NK_TEXT_ALIGN_RIGHT;
		case FORMA_HORIZONTAL_ALIGN_LEFT:
		default: return NK_TEXT_ALIGN_LEFT;
	}
}

static nk_flags forma_label_vertical_alignment(FormaVerticalAlign alignment) {
	switch (alignment) {
		case FORMA_VERTICAL_ALIGN_TOP: return NK_TEXT_ALIGN_TOP;
		case FORMA_VERTICAL_ALIGN_BOTTOM: return NK_TEXT_ALIGN_BOTTOM;
		case FORMA_VERTICAL_ALIGN_CENTER:
		default: return NK_TEXT_ALIGN_MIDDLE;
	}
}

static void forma_label_destroy(FormaWidget *widget) {
	FormaLabel *label = (FormaLabel *)widget;
	free(label->text);
	free(label->ellipsis_buffer);
	free(label);
}

/* Разбивка строк (L1), определена ниже; нужна measure до её определения. */
static int forma_label_next_line(const struct nk_user_font *font, const char *text, int len, int start, float text_width, int *out_next, float *out_width);

static FormaWidgetSize forma_label_measure(FormaWidget *widget, void *context) {
	FormaLabel *label = (FormaLabel *)widget;
	struct nk_context *nk = context;
	if (!nk || !nk->style.font || !nk->style.font->width) return (FormaWidgetSize){0};

	const struct nk_user_font *font = nk->style.font;
	int length = (int)strlen(label->text);
	/* WRAP: '\n' — жёсткие разрывы, intrinsic = max ширина строк × суммарная
	 * высота (та же разбивка L1, что в measure_constrained и draw). Без
	 * этого '\n'-текст измеряется однострочным — tooltip/Box AUTO получают
	 * неверную высоту панели/слота. */
	if (label->overflow == FORMA_TEXT_OVERFLOW_WRAP) {
		float max_line_width = 0.0f;
		int lines = 0;
		int done = 0;
		while (done < length) {
			float line_width;
			int next;
			if (forma_label_next_line(font, label->text, length, done, FLT_MAX, &next, &line_width) < 0) break;
			done = next;
			lines++;
			if (line_width > max_line_width) max_line_width = line_width;
		}
		if (lines < 1) lines = 1;
		return (FormaWidgetSize){
			.width = max_line_width + label->padding.left + label->padding.right,
			.height = (float)lines * font->height + label->padding.top + label->padding.bottom
		};
	}
	float width = font->width(font->userdata, font->height, label->text, length);
	return (FormaWidgetSize){.width = width + label->padding.left + label->padding.right, .height = font->height + label->padding.top + label->padding.bottom};
}

static nk_rune forma_label_separators[] = {' '};

/*
 * Единая разбивка WRAP-текста на строки для measure и draw (L1): '\n' —
 * жёсткий разрыв (пустой сегмент — отдельная строка нулевой длины), внутри
 * сегмента — перенос по пробелам (nk_text_clamp). Возвращает длину строки
 * в байтах от start (0 для пустой строки) или -1, если строк больше нет —
 * сегмент, не помещающийся ни одним глифом, завершает разбивку так же, как
 * draw прекращает отрисовку. *out_next — смещение следующей строки,
 * *out_width — ширина строки; оба параметра допускают NULL.
 */
static int forma_label_next_line(const struct nk_user_font *font, const char *text, int len, int start, float text_width, int *out_next, float *out_width) {
	int i = start;
	while (i < len && text[i] != '\n') i++;
	int seg_len = i - start;
	if (seg_len == 0) {
		if (out_next) *out_next = i < len ? i + 1 : -1;
		if (out_width) *out_width = 0.0f;
		return i < len ? 0 : -1;
	}
	int glyphs;
	float width = 0.0f;
	int fitting = nk_text_clamp(font, text + start, seg_len, text_width, &glyphs, &width, forma_label_separators, 1);
	if (!fitting) {
		if (out_next) *out_next = -1;
		return -1;
	}
	if (out_width) *out_width = width;
	if (fitting == seg_len) {
		if (out_next) *out_next = i < len ? i + 1 : seg_len + start;
		return seg_len;
	}
	if (out_next) *out_next = start + fitting;
	return fitting;
}

/* L1: высота WRAP-метки при ограниченной ширине — та же разбивка на строки,
 * что в draw_wrapped. CLIP/ELLIPSIS однострочны — unconstrained measure.
 * Минимум одна строка: нулевая ширина и пустой текст измеряются как
 * однострочная метка, как и в unconstrained-измерении. */
static FormaWidgetSize forma_label_measure_constrained(FormaWidget *widget, void *context, float available_width) {
	FormaLabel *label = (FormaLabel *)widget;
	if (label->overflow != FORMA_TEXT_OVERFLOW_WRAP) return forma_label_measure(widget, context);

	struct nk_context *nk = context;
	if (!nk || !nk->style.font || !nk->style.font->width) return (FormaWidgetSize){0};

	const struct nk_user_font *font = nk->style.font;
	float text_width = available_width - (label->padding.left + label->padding.right);
	int len = (int)strlen(label->text);

	int lines = 0;
	int done = 0;
	while (done < len) {
		int next;
		if (forma_label_next_line(font, label->text, len, done, text_width, &next, NULL) < 0) break;
		done = next;
		lines++;
	}
	if (lines < 1) lines = 1;

	return (FormaWidgetSize){
		.width = text_width > 0.0f ? available_width : label->padding.left + label->padding.right,
		.height = (float)lines * font->height + label->padding.top + label->padding.bottom
	};
}

/* Перенос по словам (разделитель — пробел, nk_text_clamp), отрисовка строк
 * nk_draw_text в canvas. В отличие от nk_label_wrap не потребляет
 * layout-слоты: Label остаётся одним виджетом traversal. '\n' — жёсткий
 * разрыв строки (общая разбивка с forma_label_measure_constrained);
 * не поместившиеся строки не рисуются (высота Label должна вмещать
 * желаемое число строк). */
static void forma_label_draw_wrapped(FormaLabel *label, struct nk_context *nk, struct nk_rect bounds) {
	const struct nk_user_font *font = nk->style.font;
	if (!font || !font->width || !label->text[0]) return;

	float text_width = bounds.w - (label->padding.left + label->padding.right);
	if (text_width <= 0.0f) return;

	int len = (int)strlen(label->text);

	int lines = 0;
	int done = 0;
	while (done < len) {
		int next;
		if (forma_label_next_line(font, label->text, len, done, text_width, &next, NULL) < 0) break;
		done = next;
		lines++;
	}
	if (!lines) return;

	float line_height = font->height;
	float total_height = (float)lines * line_height;
	float bottom = bounds.y + bounds.h - label->padding.bottom;

	float y;
	if (total_height > bounds.h - (label->padding.top + label->padding.bottom)) {
		/* Не влезает: рисуем сверху (позиции не центрируются за пределы bounds). */
		y = bounds.y + label->padding.top;
	} else {
		switch (label->vertical_alignment) {
			case FORMA_VERTICAL_ALIGN_TOP: y = bounds.y + label->padding.top; break;
			case FORMA_VERTICAL_ALIGN_BOTTOM: y = bottom - total_height; break;
			default: y = bounds.y + (bounds.h - total_height) * 0.5f; break;
		}
	}

	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	struct nk_color transparent = nk_rgba(0, 0, 0, 0);
	struct nk_color color = nk->style.text.color;

	done = 0;
	while (done < len && y + line_height <= bottom) {
		float width;
		int next;
		int line_len = forma_label_next_line(font, label->text, len, done, text_width, &next, &width);
		if (line_len < 0) break;

		float x;
		switch (label->horizontal_alignment) {
			case FORMA_HORIZONTAL_ALIGN_CENTER: x = bounds.x + (bounds.w - width) * 0.5f; break;
			case FORMA_HORIZONTAL_ALIGN_RIGHT: x = bounds.x + bounds.w - label->padding.right - width; break;
			default: x = bounds.x + label->padding.left; break;
		}

		if (line_len > 0)
			nk_draw_text(canvas, nk_rect(x, y, width, line_height), &label->text[done], line_len, font, transparent, color);
		done = next;
		y += line_height;
	}
}

static FormaVisitResult forma_label_enter(FormaWidget *widget, void *context) {
	FormaLabel *label = (FormaLabel *)widget;
	struct nk_context *nk = context;
	bool has_background = forma_color_is_set(widget->background);
	bool has_text_color = forma_color_is_set(label->text_color);

	struct nk_rect bounds = nk_widget_bounds(nk);
	/* nk_widget int-truncates bounds, so a sub-1.0 extent still renders glyphs
	 * outside the zero-area slot unless drawing is skipped and the slot consumed. */
	if ((int)bounds.w <= 0 || (int)bounds.h <= 0) {
		nk_spacer(nk);
		return FORMA_VISIT_CHILDREN;
	}

	forma_effect_state_draw(&label->effects, nk, bounds, widget->rounding);

	if (has_background) {
		struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
		nk_fill_rect(canvas, bounds, widget->rounding, forma_nuklear_color(widget->background));
	}

	unsigned vec2s = 0, colors = 0;
	/* nk_label применяет vec2 симметрично, поэтому сумма сторон padding
	 * распределяется поровну на обе стороны оси (собственный WRAP-путь
	 * использует стороны напрямую). */
	vec2s += nk_style_push_vec2(nk, &nk->style.text.padding,
		nk_vec2((label->padding.left + label->padding.right) * 0.5f, (label->padding.top + label->padding.bottom) * 0.5f));
	colors += nk_style_push_color(nk, &nk->style.window.background, nk_rgba(0, 0, 0, 0));
	if (has_text_color) colors += nk_style_push_color(nk, &nk->style.text.color, forma_nuklear_color(label->text_color));

	nk_flags alignment = forma_label_horizontal_alignment(label->horizontal_alignment) | forma_label_vertical_alignment(label->vertical_alignment);
	const char *render_text = label->text;

	/* B02: текст вне canvas-clip всё равно отбрасывается в nk_draw_text по
	 * пересечению, поэтому ellipsize и wrap-разбивка для таких меток не
	 * выполняются. Эффекты и фон рисуются до проверки: их ореол может
	 * попадать в clip из-за bounds. */
	{
		struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
		struct nk_rect clip = canvas->clip;
		if (canvas->use_clipping &&
			!NK_INTERSECT(bounds.x, bounds.y, bounds.w, bounds.h, clip.x, clip.y, clip.w, clip.h)) {
			while (colors--) nk_style_pop_color(nk);
			while (vec2s--) nk_style_pop_vec2(nk);
			nk_spacer(nk);
			return FORMA_VISIT_CHILDREN;
		}
	}

	if (label->overflow == FORMA_TEXT_OVERFLOW_WRAP) {
		forma_label_draw_wrapped(label, nk, bounds);
		while (colors--) nk_style_pop_color(nk);
		while (vec2s--) nk_style_pop_vec2(nk);
		return FORMA_VISIT_CHILDREN;
	}

	if (label->overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS && label->ellipsis_buffer && nk->style.font) {
		float available = bounds.w - (label->padding.left + label->padding.right);
		size_t capacity = forma_text_ellipsis_capacity(label->text);

		if (forma_text_ellipsize(nk->style.font, label->text, available, label->ellipsis_buffer, capacity)) render_text = label->ellipsis_buffer;
	}

	nk_label(nk, render_text, alignment);

	while (colors--) nk_style_pop_color(nk);
	while (vec2s--) nk_style_pop_vec2(nk);
	return FORMA_VISIT_CHILDREN;
}

static const FormaWidgetClass forma_label_class = {
	.enter = forma_label_enter,
	.measure = forma_label_measure,
	.measure_constrained = forma_label_measure_constrained,
	.destroy = forma_label_destroy
};

FormaWidget *forma_label_create(FormaWindow *window, const FormaLabelConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaLabelConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.size.width) || !forma_optional_size_valid(initial.size.height)) return NULL;
	if (!forma_padding_nonnegative_valid(initial.padding) || !forma_rounding_nonnegative_valid(initial.rounding)) return NULL;
	if (!forma_label_alignment_valid(initial.horizontal_alignment) || !forma_label_vertical_alignment_valid(initial.vertical_alignment)) return NULL;
	if (!forma_label_overflow_valid(initial.overflow) || !forma_label_text_valid(initial.text)) return NULL;

	FormaConstraints constraints = initial.constraints;
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaEffectState effects = {0};
	if (!forma_effect_state_prepare(&effects, initial.effects)) return NULL;

	FormaLabel *label = calloc(1, sizeof(*label));
	if (!label) return NULL;
	if (!forma_widget_init(&label->widget, window, &forma_label_class)) {
		free(label);
		return NULL;
	}

	label->text = forma_label_copy_text(initial.text.set ? initial.text.value : NULL);
	if (!label->text) {
		forma_widget_destroy_unchecked(&label->widget);
		return NULL;
	}

	/* P07: ellipsis-буфер нужен только режиму ELLIPSIS. */
	label->overflow = initial.overflow != FORMA_TEXT_OVERFLOW_UNSET ? initial.overflow : FORMA_TEXT_OVERFLOW_CLIP;
	if (label->overflow == FORMA_TEXT_OVERFLOW_ELLIPSIS &&
		!forma_label_ellipsis_reserve(label, strlen(label->text))) {
		forma_widget_destroy_unchecked(&label->widget);
		return NULL;
	}

	label->effects = effects;
	label->text_color = initial.text_color;
	label->padding = forma_padding_is_set(initial.padding) ? initial.padding : forma_padding(0.0f);
	label->horizontal_alignment = initial.horizontal_alignment != FORMA_HORIZONTAL_ALIGN_UNSET ? initial.horizontal_alignment : FORMA_HORIZONTAL_ALIGN_LEFT;
	label->vertical_alignment = initial.vertical_alignment != FORMA_VERTICAL_ALIGN_UNSET ? initial.vertical_alignment : FORMA_VERTICAL_ALIGN_CENTER;

	FormaDimensions dimensions = {.width = forma_widget_resolve_size(initial.size.width), .height = forma_widget_resolve_size(initial.size.height)};
	float rounding = forma_rounding_is_set(initial.rounding) ? initial.rounding.value : 0.0f;

	if (!forma_widget_set_dimensions(&label->widget, dimensions) ||
		(forma_color_is_set(initial.background) && !forma_widget_set_background(&label->widget, initial.background)) ||
		!forma_widget_set_rounding(&label->widget, rounding)) {
		forma_widget_destroy_unchecked(&label->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&label->widget, &constraints);

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&label->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&label->widget);
		return NULL;
	}
	return &label->widget;
}

bool forma_label_set(FormaWidget *widget, const FormaLabelConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaLabel *label = forma_label_from_widget(widget);
	if (!label || !config) return false;

	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (!forma_padding_nonnegative_valid(config->padding) || !forma_rounding_nonnegative_valid(config->rounding)) return false;
	if (!forma_label_alignment_valid(config->horizontal_alignment) || !forma_label_vertical_alignment_valid(config->vertical_alignment)) return false;
	if (!forma_label_overflow_valid(config->overflow) || !forma_label_text_valid(config->text)) return false;

	FormaConstraints constraints = config->constraints;
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	FormaEffectState effects = label->effects;
	if (!forma_effect_state_prepare(&effects, config->effects)) return false;

	FormaDimensions dimensions = label->widget.dimensions;
	if (forma_size_is_set(config->size.width)) dimensions.width = config->size.width;
	if (forma_size_is_set(config->size.height)) dimensions.height = config->size.height;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	char *text = NULL;

	/* P07: тот же текст не перераспределяет буферы; копирование до
	 * освобождения старого — config->text.value может псевдонимить
	 * label->text. forma_string(NULL) — явная очистка в пустую строку. */
	if (config->text.set) {
		const char *requested = config->text.value ? config->text.value : "";
		if (strcmp(requested, label->text) != 0) {
			text = forma_label_copy_text(requested);
			if (!text) {
				free(staged_name);
				return false;
			}
		}
	}

	/* Режим ELLIPSIS гарантирует буфер нужной ёмкости (в т.ч. при смене
	 * текста без смены режима); уход из ELLIPSIS освобождает буфер. */
	if ((config->overflow != FORMA_TEXT_OVERFLOW_UNSET ? config->overflow : label->overflow) == FORMA_TEXT_OVERFLOW_ELLIPSIS) {
		if (!forma_label_ellipsis_reserve(label, text ? strlen(text) : strlen(label->text))) {
			free(text);
			free(staged_name);
			return false;
		}
	} else if (config->overflow != FORMA_TEXT_OVERFLOW_UNSET) {
		forma_label_ellipsis_release(label);
	}

	if (text) {
		free(label->text);
		label->text = text;
	}

	label->effects = effects;
	label->widget.dimensions = dimensions;
	if (forma_color_is_set(config->background)) label->widget.background = config->background;
	if (forma_color_is_set(config->text_color)) label->text_color = config->text_color;
	if (forma_padding_is_set(config->padding)) label->padding = config->padding;
	if (forma_rounding_is_set(config->rounding)) label->widget.rounding = config->rounding.value;
	if (config->horizontal_alignment != FORMA_HORIZONTAL_ALIGN_UNSET) label->horizontal_alignment = config->horizontal_alignment;
	if (config->vertical_alignment != FORMA_VERTICAL_ALIGN_UNSET) label->vertical_alignment = config->vertical_alignment;
	if (config->overflow != FORMA_TEXT_OVERFLOW_UNSET) label->overflow = config->overflow;

	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_constraints_apply(widget, &constraints);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_label_get(const FormaWidget *widget, FormaLabelConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaLabel *label = forma_label_from_const_widget(widget);
	if (!label || !config) return false;

	*config = (FormaLabelConfig){
		.text = forma_string(label->text),
		.size = label->widget.dimensions,
		.constraints = {
			.min_width = label->widget.min_width,
			.max_width = label->widget.max_width,
			.min_height = label->widget.min_height,
			.max_height = label->widget.max_height
		},
		.background = label->widget.background,
		.text_color = label->text_color,
		.padding = label->padding,
		.rounding = forma_rounding(label->widget.rounding),
		.horizontal_alignment = label->horizontal_alignment,
		.vertical_alignment = label->vertical_alignment,
		.overflow = label->overflow,
		.effects = forma_effect_state_get(&label->effects),
		.name = forma_string(label->widget.name)
	};
	return true;
}

bool forma_label_clear_text_color(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaLabel *label = forma_label_from_widget(widget);
	if (!label) return false;
	label->text_color = (FormaColor){0};
	return true;
}
