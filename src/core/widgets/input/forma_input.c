#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_input.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/input/forma_input_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

#include "core/forma_internal.h"

#define FORMA_INPUT_DEFAULT_MAX_LENGTH 1024u
#define FORMA_INPUT_DEFAULT_BORDER_WIDTH 1.0f
#define FORMA_INPUT_DEFAULT_PADDING_X 10.0f
#define FORMA_INPUT_DEFAULT_PADDING_Y 4.0f
/* LINE caret (стиль по умолчанию) — тонкая вертикальная линия 1-2 px. */
#define FORMA_INPUT_DEFAULT_CURSOR_WIDTH 2.0f
#define FORMA_INPUT_DEFAULT_RADIUS 0.0f

static const FormaWidgetClass forma_input_class;

void *(*forma_input_alloc_hook)(size_t size) = NULL;

static char *forma_input_copy_text(const char *text) {
	if (!text) text = "";
	size_t size = strlen(text) + 1;
	char *copy = forma_input_alloc_hook ? forma_input_alloc_hook(size) : malloc(size);
	if (!copy) return NULL;
	memcpy(copy, text, size);
	return copy;
}

static FormaInput *forma_input_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_input_class ? (FormaInput *)widget : NULL; }
static const FormaInput *forma_input_from_const_widget(const FormaWidget *widget) { return widget && widget->klass == &forma_input_class ? (const FormaInput *)widget : NULL; }
static bool forma_input_filter_valid(FormaInputFilter filter) { return filter >= FORMA_INPUT_FILTER_TEXT && filter <= FORMA_INPUT_FILTER_HEXADECIMAL; }
static bool forma_input_caret_valid(FormaInputCaret caret) { return caret >= FORMA_INPUT_CARET_LINE && caret <= FORMA_INPUT_CARET_BLOCK; }
static bool forma_input_string_valid(const char *text) { return !text || strlen(text) <= INT_MAX - 1; }

static nk_plugin_filter forma_input_nuklear_filter(FormaInputFilter filter) {
	switch (filter) {
		case FORMA_INPUT_FILTER_ASCII: return nk_filter_ascii;
		case FORMA_INPUT_FILTER_INTEGER: return nk_filter_decimal;
		case FORMA_INPUT_FILTER_DECIMAL: return nk_filter_float;
		case FORMA_INPUT_FILTER_HEXADECIMAL: return nk_filter_hex;
		case FORMA_INPUT_FILTER_TEXT:
		default: return nk_filter_default;
	}
}

static FormaColor forma_input_default_background(void) { return forma_rgb(38, 38, 38); }
static FormaColor forma_input_default_hover_background(void) { return forma_rgb(38, 38, 38); }
static FormaColor forma_input_default_focus_background(void) { return forma_rgb(38, 38, 38); }
static FormaColor forma_input_default_text_color(void) { return forma_rgb(175, 175, 175); }
static FormaColor forma_input_default_placeholder_color(void) { return forma_rgb(128, 128, 128); }
static FormaColor forma_input_default_border_color(void) { return forma_rgb(65, 65, 65); }
static FormaColor forma_input_default_cursor_color(void) { return forma_rgb(175, 175, 175); }
static FormaColor forma_input_default_selection_color(void) { return forma_rgb(175, 175, 175); }
static FormaColor forma_input_default_selected_text_color(void) { return forma_rgb(38, 38, 38); }

static FormaWidgetSize forma_input_measure(FormaWidget *widget, void *context) {
	FormaInput *input = (FormaInput *)widget;
	struct nk_context *nk = context;
	if (!nk || !nk->style.font || !nk->style.font->width) return (FormaWidgetSize){0};

	const struct nk_user_font *font = nk->style.font;
	const char *text = input->text[0] ? input->text : input->placeholder;

	/* '\n' не встречается внутри UTF-8 последовательностей (продолжения >= 0x80),
	 * поэтому построчный разбор по байтам корректен. Высота строки — та же,
	 * которой fork рисует строки в MULTILINE. */
	if (input->multiline) {
		float row_height = font->height + nk->style.edit.row_padding;
		float width = 0.0f;
		int lines = 1;
		const char *line = text;
		while (*line) {
			const char *nl = strchr(line, '\n');
			size_t length = nl ? (size_t)(nl - line) : strlen(line);
			float line_width = font->width(font->userdata, font->height, line, (int)length);
			if (line_width > width) width = line_width;
			if (!nl) break;
			lines++;
			line = nl + 1;
		}
		return (FormaWidgetSize){
			.width = width + input->padding_x * 2.0f + input->border_width * 2.0f,
			.height = (float)lines * row_height + input->padding_y * 2.0f + input->border_width * 2.0f
		};
	}

	float width = font->width(font->userdata, font->height, text, (int)strlen(text));
	return (FormaWidgetSize){.width = width + input->padding_x * 2.0f + input->border_width * 2.0f, .height = font->height + input->padding_y * 2.0f + input->border_width * 2.0f};
}

static void forma_input_destroy(FormaWidget *widget) {
	FormaInput *input = (FormaInput *)widget;
	free(input->text);
	free(input->placeholder);
	free(input->snapshot);
	free(input);
}

static FormaVisitResult forma_input_enter(FormaWidget *widget, void *context) {
	FormaInput *input = (FormaInput *)widget;
	struct nk_context *nk = context;

	int old_length = input->length;

	struct nk_color background = forma_nuklear_color(widget->background);
	struct nk_color hover_background = forma_nuklear_color(input->hover_background);
	struct nk_color focus_background = forma_nuklear_color(input->focus_background);
	struct nk_color text_color = forma_nuklear_color(input->text_color);
	struct nk_color placeholder_color = forma_nuklear_color(input->placeholder_color);
	struct nk_color border_color = forma_nuklear_color(input->border_color);
	struct nk_color cursor_color = forma_nuklear_color(input->cursor_color);
	struct nk_color selection_color = forma_nuklear_color(input->selection_color);
	struct nk_color selected_text_color = forma_nuklear_color(input->selected_text_color);

	int items = 0, colors = 0, floats = 0, vec2s = 0;

	if (nk_style_push_style_item(nk, &nk->style.edit.normal, nk_style_item_color(background))) items++;
	if (nk_style_push_style_item(nk, &nk->style.edit.hover, nk_style_item_color(hover_background))) items++;
	if (nk_style_push_style_item(nk, &nk->style.edit.active, nk_style_item_color(focus_background))) items++;
	if (nk_style_push_color(nk, &nk->style.edit.border_color, border_color)) colors++;
	if (nk_style_push_float(nk, &nk->style.edit.border, input->border_width)) floats++;
	if (nk_style_push_float(nk, &nk->style.edit.rounding, widget->radius)) floats++;
	if (nk_style_push_vec2(nk, &nk->style.edit.padding, nk_vec2(input->padding_x, input->padding_y))) vec2s++;
	if (nk_style_push_color(nk, &nk->style.edit.cursor_normal, cursor_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.cursor_hover, cursor_color)) colors++;
	if (nk_style_push_float(nk, &nk->style.edit.cursor_size, input->cursor_width)) floats++;
	if (nk_style_push_color(nk, &nk->style.edit.selected_normal, selection_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.selected_hover, selection_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.selected_text_normal, selected_text_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.selected_text_hover, selected_text_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.text_normal, text_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.text_hover, text_color)) colors++;
	if (nk_style_push_color(nk, &nk->style.edit.text_active, text_color)) colors++;

	struct nk_rect bounds = nk_widget_bounds(nk);
	/* Многострочный: Enter вставляет '\n' (без SIG_ENTER), Tab вставляет '\t';
	 * NK_EDIT_BOX несёт MULTILINE/SELECTABLE/CLIPBOARD/ALWAYS_INSERT. */
	nk_flags flags = input->multiline ? NK_EDIT_BOX : (NK_EDIT_FIELD | NK_EDIT_SIG_ENTER);
	if (input->read_only) flags |= NK_EDIT_READ_ONLY;
	if (input->select_all_on_focus) flags |= NK_EDIT_AUTO_SELECT;

	/*
	 * Focus/edit reconcile (0.9.1 §4-§5). Identity edit - низкие 32 бита
	 * FormaObjectId: стабильный ключ вместо ordinal win->edit.seq, который
	 * сдвигается при вставке/удалении sibling edit-виджетов. key == 0
	 * эквивалентен ordinal-режиму форка; коллизия возможна только после
	 * 2^32 виджетов одного окна (недостижимо по памяти).
	 *
	 * focused - edit claim (programmatic focus активирует caret до
	 * nk_edit_string_keyed, как click-активация); уход фокуса - nk_edit_unfocus,
	 * иначе reconcile вернул бы caret в следующем кадре.
	 */
	FormaObjectId self_id = forma_object_id(&widget->object);
	nk_hash edit_key = (nk_hash)self_id;
	bool focused = widget->window && forma_focus_is_focused(widget->window, self_id);
	if (nk->current) {
		if (focused) {
			if (!nk->current->edit.active || nk->current->edit.name != edit_key)
				nk_edit_focus_keyed(nk, 0, edit_key);
		} else if (nk->current->edit.active && nk->current->edit.name == edit_key) {
			nk_edit_unfocus(nk);
		}
	}

	/* Стиль caret: push/pop-механики для caret_line у форка нет — save/restore
	 * вокруг вызова. На логику редактирования стиль не влияет. */
	nk_bool caret_line_prev = nk->style.edit.caret_line;
	nk->style.edit.caret_line = input->caret == FORMA_INPUT_CARET_LINE;

	/* P08: редактор форка мутирует буфер только при активном edit-claim,
	 * а claim существует только под forma_focus (reconcile выше активирует
	 * claim до вызова редактора, уход фокуса — деактивирует). Неактивные
	 * Input не копируют snapshot и не сравнивают текст: setter синхронизирует
	 * snapshot сам, changed у них всегда false. */
	bool editor_may_mutate = focused;
	if (editor_may_mutate) memcpy(input->snapshot, input->text, (size_t)input->length + 1);

	/* P08: rune-длина из кэша вместо полного UTF-скана на каждый кадр; на
	 * активных кадрах (-1) редактор считает сам. Максимум редактора —
	 * max_length+1, а не capacity: ёмкость сохраняется при уменьшении
	 * max_length. */
	/* Нативный редактор форка не знает об overlay: nk_do_edit активирует
	 * edit по NK_INBOX клика и двигает caret/selection сквозь перекрывающие
	 * панели. Точки, заблокированные для этого Input (popup/modal поверх),
	 * скрыты от редактора: клик не активирует edit и не двигает caret,
	 * drag selection не идёт. Валидный клик по другому виджету остаётся
	 * видимым — деактивация кликом вне Input работает как раньше. */
	bool editor_mouse_visible = true;
	{
		const struct nk_mouse_button *left = &nk->input.mouse.buttons[NK_BUTTON_LEFT];
		const struct nk_mouse_button *right = &nk->input.mouse.buttons[NK_BUTTON_RIGHT];
		if (left->clicked) {
			bool press_in_bounds = NK_INBOX(left->clicked_pos.x, left->clicked_pos.y, bounds.x, bounds.y, bounds.w, bounds.h);
			FormaObjectId press_target = widget->window->event_core.frame_press_target[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1];
			if (widget->window->event_core.frame_press_blocked[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1] ||
				forma_overlay_input_blocked_for(widget->window, self_id, left->clicked_pos.x, left->clicked_pos.y) ||
				(press_in_bounds && press_target && press_target != self_id))
				editor_mouse_visible = false;
		} else if (left->down) {
			if (forma_overlay_input_blocked_for(widget->window, self_id, left->clicked_pos.x, left->clicked_pos.y) ||
				forma_overlay_input_blocked_for(widget->window, self_id, nk->input.mouse.pos.x, nk->input.mouse.pos.y))
				editor_mouse_visible = false;
		}
		if (right->clicked &&
			forma_overlay_input_blocked_for(widget->window, self_id, nk->input.mouse.pos.x, nk->input.mouse.pos.y))
			editor_mouse_visible = false;
	}
	struct nk_mouse_button left_save = nk->input.mouse.buttons[NK_BUTTON_LEFT];
	struct nk_mouse_button right_save = nk->input.mouse.buttons[NK_BUTTON_RIGHT];
	if (!editor_mouse_visible) {
		nk->input.mouse.buttons[NK_BUTTON_LEFT].clicked = 0;
		nk->input.mouse.buttons[NK_BUTTON_LEFT].down = 0;
		nk->input.mouse.buttons[NK_BUTTON_RIGHT].clicked = 0;
		nk->input.mouse.buttons[NK_BUTTON_RIGHT].down = 0;
	}
	/* Окно-панель открытого popup в стеке Nuklear держит NK_WINDOW_ROM на
	 * главном окне (nk_insert_window/nk_begin_titled): форк отдаёт редактору
	 * in=NULL и молча теряет клавиатурный ввод активного Input за панелью.
	 * Клавиатурная модель Forma фокусная, а не позиционная (0.9.1 §4): у
	 * Input под forma_focus панель клавиатуру не глушит — модальный popup
	 * очищает фокус (Stage II) и попадает сюда уже неактивным. ROM
	 * возвращается после вызова; mouse-путь по-прежнему режется гейтом выше
	 * и не даёт caret/selection сквозь панель. */
	bool editor_rom_cleared = false;
	if (focused && nk->current && (nk->current->layout->flags & NK_WINDOW_ROM)) {
		nk->current->layout->flags &= ~(nk_flags)NK_WINDOW_ROM;
		editor_rom_cleared = true;
	}
	nk_flags result = nk_edit_string_keyed_hint(nk, flags, input->text, &input->length,
		(int)input->max_length + 1, forma_input_nuklear_filter(input->filter), edit_key,
		editor_may_mutate ? -1 : input->rune_count);
	if (editor_rom_cleared)
		nk->current->layout->flags |= (nk_flags)NK_WINDOW_ROM;
	if (!editor_mouse_visible) {
		nk->input.mouse.buttons[NK_BUTTON_LEFT] = left_save;
		nk->input.mouse.buttons[NK_BUTTON_RIGHT] = right_save;
	}
	/* Текст — measure-вход, редактируемый внутри traversal (edit-буфер);
	 * активный редактор может изменить буфер после кэширования measure
	 * этого кадра. Touch повышает revision widget и ancestors
	 * (persistent-вариант measure cache); pass-варианты игнорируют
	 * per-widget хук. */
	if (result & NK_EDIT_ACTIVE)
		forma_widget_measure_cache_touch(widget);

	nk->style.edit.caret_line = caret_line_prev;

	/* Interplay фокуса и edit (только OR: сброс - в начале кадра, чтобы
	 * неактивный Input не стирал признак активного). NK_EDIT_DEACTIVATED -
	 * edit деактивировался при моём фокусе (клик вне Input): фокус покидает
	 * Input вместе с caret, иначе reconcile вернул бы его в следующем кадре.
	 * Нулевой результат (невалидный slot) фокус не трогает. */
	if (widget->window) {
		if (result & NK_EDIT_ACTIVE) {
			forma_focus_edit_record(widget->window, self_id);
			widget->window->scroll_routing.text_edit_active = true;
			widget->window->scroll_routing.text_edit_multiline = input->multiline;
		} else {
			forma_focus_edit_release(widget->window, self_id);
			if (focused && (result & NK_EDIT_DEACTIVATED))
				forma_focus_clear(widget->window, self_id);
		}
	}

	if (input->length < 0) input->length = 0;
	else if ((size_t)input->length >= input->capacity) input->length = (int)input->capacity - 1;
	input->text[input->length] = '\0';

	bool changed = false;
	if (editor_may_mutate) {
		/* Активный кадр: буфер мог мутировать — снимок против текста, кэш
		 * руна-длины перечитывается (работа пропорциональна правкам). */
		changed = input->length != old_length || memcmp(input->snapshot, input->text, (size_t)input->length + 1) != 0;
		input->rune_count = nk_utf_len(input->text, input->length);
	}
	bool empty = input->length == 0;

	while (colors--) nk_style_pop_color(nk);
	while (vec2s--) nk_style_pop_vec2(nk);
	while (floats--) nk_style_pop_float(nk);
	while (items--) nk_style_pop_style_item(nk);

	/* nk_widget int-truncates bounds; a sub-1.0 slot has no drawable area and
	 * the placeholder glyphs would render outside it. */
	if (empty && input->placeholder[0] && !(result & NK_EDIT_ACTIVE) && (int)bounds.w > 0 && (int)bounds.h > 0) {
		float inset_x = input->border_width + input->padding_x;
		float text_y = input->multiline ? bounds.y + input->border_width + input->padding_y
			: bounds.y + (bounds.h - nk->style.font->height) * 0.5f;
		struct nk_rect placeholder_bounds = nk_rect(bounds.x + inset_x, text_y, bounds.w > inset_x * 2.0f ? bounds.w - inset_x * 2.0f : 0.0f, nk->style.font->height);
		nk_draw_text(nk_window_get_canvas(nk), placeholder_bounds, input->placeholder, (int)strlen(input->placeholder), nk->style.font, nk_rgba(0, 0, 0, 0), placeholder_color);
	}

	if (changed && input->on_change) input->on_change(widget, input->on_change_userdata);
	if ((result & NK_EDIT_COMMITED) && input->on_submit) input->on_submit(widget, input->on_submit_userdata);
	return FORMA_VISIT_CHILDREN;
}

static const FormaWidgetClass forma_input_class = {
	.accepts_children = false,
	.enter = forma_input_enter,
	.measure = forma_input_measure,
	.destroy = forma_input_destroy,
	.focusable = true
};

FormaWidget *forma_input_create(FormaWindow *window, const FormaInputConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name && !forma_widget_name_valid(config->name)) return NULL;

	FormaInputConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.width) || !forma_optional_size_valid(initial.height)) return NULL;
	if (!forma_metric_nonnegative_valid(initial.border_width) || !forma_metric_nonnegative_valid(initial.padding_x) || !forma_metric_nonnegative_valid(initial.padding_y) || !forma_metric_nonnegative_valid(initial.cursor_width) || !forma_metric_nonnegative_valid(initial.radius)) return NULL;
	if (initial.filter != FORMA_INPUT_FILTER_UNSET && !forma_input_filter_valid(initial.filter)) return NULL;
	if (initial.caret != FORMA_INPUT_CARET_UNSET && !forma_input_caret_valid(initial.caret)) return NULL;
	if (!forma_input_string_valid(initial.text) || !forma_input_string_valid(initial.placeholder)) return NULL;

	size_t max_length = initial.max_length ? initial.max_length : FORMA_INPUT_DEFAULT_MAX_LENGTH;
	if (!max_length || max_length > INT_MAX - 1) return NULL;

	const char *text = initial.text ? initial.text : "";
	size_t length = strlen(text);
	if (length > max_length) return NULL;

	FormaConstraints constraints = {
		.min_width = initial.min_width,
		.max_width = initial.max_width,
		.min_height = initial.min_height,
		.max_height = initial.max_height
	};
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaInput *input = calloc(1, sizeof(*input));
	if (!input) return NULL;

	if (!forma_widget_init(&input->widget, window, &forma_input_class)) {
		free(input);
		return NULL;
	}

	input->capacity = max_length + 1;
	input->max_length = max_length;
	input->text = calloc(input->capacity, sizeof(char));
	input->snapshot = calloc(input->capacity, sizeof(char));
	if (!input->text || !input->snapshot) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}

	memcpy(input->text, text, length);
	input->text[length] = '\0';
	input->length = (int)length;
	input->rune_count = nk_utf_len(input->text, input->length);

	input->placeholder = forma_input_copy_text(initial.placeholder);
	if (!input->placeholder) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}

	input->hover_background = forma_color_is_set(initial.hover_background) ? initial.hover_background : forma_input_default_hover_background();
	input->focus_background = forma_color_is_set(initial.focus_background) ? initial.focus_background : forma_input_default_focus_background();
	input->text_color = forma_color_is_set(initial.text_color) ? initial.text_color : forma_input_default_text_color();
	input->placeholder_color = forma_color_is_set(initial.placeholder_color) ? initial.placeholder_color : forma_input_default_placeholder_color();
	input->border_color = forma_color_is_set(initial.border_color) ? initial.border_color : forma_input_default_border_color();
	input->cursor_color = forma_color_is_set(initial.cursor_color) ? initial.cursor_color : forma_input_default_cursor_color();
	input->selection_color = forma_color_is_set(initial.selection_color) ? initial.selection_color : forma_input_default_selection_color();
	input->selected_text_color = forma_color_is_set(initial.selected_text_color) ? initial.selected_text_color : forma_input_default_selected_text_color();
	input->border_width = forma_metric_is_set(initial.border_width) ? initial.border_width.value : FORMA_INPUT_DEFAULT_BORDER_WIDTH;
	input->padding_x = forma_metric_is_set(initial.padding_x) ? initial.padding_x.value : FORMA_INPUT_DEFAULT_PADDING_X;
	input->padding_y = forma_metric_is_set(initial.padding_y) ? initial.padding_y.value : FORMA_INPUT_DEFAULT_PADDING_Y;
	input->cursor_width = forma_metric_is_set(initial.cursor_width) ? initial.cursor_width.value : FORMA_INPUT_DEFAULT_CURSOR_WIDTH;
	input->read_only = forma_bool_is_set(initial.read_only) ? initial.read_only.value : false;
	input->select_all_on_focus = forma_bool_is_set(initial.select_all_on_focus) ? initial.select_all_on_focus.value : false;
	input->multiline = forma_bool_is_set(initial.multiline) ? initial.multiline.value : false;
	input->filter = initial.filter != FORMA_INPUT_FILTER_UNSET ? initial.filter : FORMA_INPUT_FILTER_TEXT;
	input->caret = initial.caret != FORMA_INPUT_CARET_UNSET ? initial.caret : FORMA_INPUT_CARET_LINE;
	input->on_change = initial.on_change;
	input->on_change_userdata = initial.userdata;
	input->on_submit = initial.on_submit;
	input->on_submit_userdata = initial.userdata;

	FormaLayout layout = {.width = forma_widget_resolve_size(initial.width), .height = forma_widget_resolve_size(initial.height)};
	FormaColor background = forma_color_is_set(initial.background) ? initial.background : forma_input_default_background();
	float radius = forma_metric_is_set(initial.radius) ? initial.radius.value : FORMA_INPUT_DEFAULT_RADIUS;

	if (!forma_widget_set_layout(&input->widget, layout) || !forma_widget_set_background(&input->widget, background) || !forma_widget_set_radius(&input->widget, radius)) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&input->widget, &constraints);

	if (config && !forma_widget_name_register(&input->widget, config->name)) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}
	return &input->widget;
}

bool forma_input_set(FormaWidget *widget, const FormaInputConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaInput *input = forma_input_from_widget(widget);
	if (!input || !config) return false;

	if (!forma_optional_size_valid(config->width) || !forma_optional_size_valid(config->height)) return false;
	if (!forma_metric_nonnegative_valid(config->border_width) || !forma_metric_nonnegative_valid(config->padding_x) || !forma_metric_nonnegative_valid(config->padding_y) || !forma_metric_nonnegative_valid(config->cursor_width) || !forma_metric_nonnegative_valid(config->radius)) return false;
	if (config->filter != FORMA_INPUT_FILTER_UNSET && !forma_input_filter_valid(config->filter)) return false;
	if (config->caret != FORMA_INPUT_CARET_UNSET && !forma_input_caret_valid(config->caret)) return false;
	if (config->max_length > INT_MAX - 1 || !forma_input_string_valid(config->text) || !forma_input_string_valid(config->placeholder)) return false;

	size_t max_length = config->max_length ? config->max_length : input->max_length;
	const char *text = config->text ? config->text : input->text;
	size_t length = strlen(text);
	if (!max_length || length > max_length) return false;

	FormaConstraints constraints = {
		.min_width = config->min_width,
		.max_width = config->max_width,
		.min_height = config->min_height,
		.max_height = config->max_height
	};
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	FormaLayout layout = input->widget.layout;
	if (forma_size_is_set(config->width)) layout.width = config->width;
	if (forma_size_is_set(config->height)) layout.height = config->height;

	char *staged_name = NULL;
	if (config->name && !forma_widget_name_stage(widget, config->name, &staged_name)) return false;

	char *new_text = NULL;
	char *new_snapshot = NULL;
	char *new_placeholder = NULL;
	bool text_in_place = false;

	/* D08: транзакционность setter - отказ (OOM) до первой мутации.
	 * In-place путь текста не отказывает, поэтому копия placeholder
	 * (последний способный отказать шаг) выполняется до блока текста:
	 * после неё мутации безотказны, и false не оставляет частичного
	 * применения. */
	if (config->placeholder) {
		new_placeholder = forma_input_copy_text(config->placeholder);
		if (!new_placeholder) {
			free(staged_name);
			return false;
		}
	}

	if (config->text || max_length != input->max_length) {
		/* P08: тот же текст при той же ёмкости не трогает буферы; изменившийся
		 * max_length переиспользует буферы при достаточной capacity (ёмкость
		 * сохраняется при уменьшении) и растит транзакционно при росте. */
		bool text_same = max_length == input->max_length && strcmp(text, input->text) == 0;
		if (!text_same) {
			if (max_length + 1 <= input->capacity) {
				/* memmove: text может псевдонимить input->text (из forma_input_get). */
				memmove(input->text, text, length + 1);
				memcpy(input->snapshot, input->text, length + 1);
				input->length = (int)length;
				input->max_length = max_length;
				text_in_place = true;
			} else {
				new_text = forma_input_alloc_hook ? forma_input_alloc_hook(max_length + 1) : malloc(max_length + 1);
				new_snapshot = forma_input_alloc_hook ? forma_input_alloc_hook(max_length + 1) : malloc(max_length + 1);
				if (!new_text || !new_snapshot) {
					free(new_text);
					free(new_snapshot);
					free(new_placeholder);
					free(staged_name);
					return false;
				}
				memcpy(new_text, text, length + 1);
				memcpy(new_snapshot, text, length + 1);
			}
		}
	}

	if (new_text) {
		free(input->text);
		free(input->snapshot);
		input->text = new_text;
		input->snapshot = new_snapshot;
		input->length = (int)length;
		input->capacity = max_length + 1;
		input->max_length = max_length;
	}
	if ((new_text || text_in_place) && input->length >= 0)
		input->rune_count = nk_utf_len(input->text, input->length);

	if (new_placeholder) {
		free(input->placeholder);
		input->placeholder = new_placeholder;
	}

	input->widget.layout = layout;
	if (forma_color_is_set(config->background)) input->widget.background = config->background;
	if (forma_metric_is_set(config->radius)) input->widget.radius = config->radius.value;
	if (forma_color_is_set(config->hover_background)) input->hover_background = config->hover_background;
	if (forma_color_is_set(config->focus_background)) input->focus_background = config->focus_background;
	if (forma_color_is_set(config->text_color)) input->text_color = config->text_color;
	if (forma_color_is_set(config->placeholder_color)) input->placeholder_color = config->placeholder_color;
	if (forma_color_is_set(config->border_color)) input->border_color = config->border_color;
	if (forma_color_is_set(config->cursor_color)) input->cursor_color = config->cursor_color;
	if (forma_color_is_set(config->selection_color)) input->selection_color = config->selection_color;
	if (forma_color_is_set(config->selected_text_color)) input->selected_text_color = config->selected_text_color;
	if (forma_metric_is_set(config->border_width)) input->border_width = config->border_width.value;
	if (forma_metric_is_set(config->padding_x)) input->padding_x = config->padding_x.value;
	if (forma_metric_is_set(config->padding_y)) input->padding_y = config->padding_y.value;
	if (forma_metric_is_set(config->cursor_width)) input->cursor_width = config->cursor_width.value;
	if (forma_bool_is_set(config->read_only)) input->read_only = config->read_only.value;
	if (forma_bool_is_set(config->select_all_on_focus)) input->select_all_on_focus = config->select_all_on_focus.value;
	if (forma_bool_is_set(config->multiline)) input->multiline = config->multiline.value;
	if (config->filter != FORMA_INPUT_FILTER_UNSET) input->filter = config->filter;
	if (config->caret != FORMA_INPUT_CARET_UNSET) input->caret = config->caret;

	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_constraints_apply(widget, &constraints);
	forma_widget_measure_cache_touch(widget);

	return true;
}

bool forma_input_get(const FormaWidget *widget, FormaInputConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaInput *input = forma_input_from_const_widget(widget);
	if (!input || !config) return false;

	*config = (FormaInputConfig){
		.text = input->text,
		.placeholder = input->placeholder,
		.width = input->widget.layout.width,
		.height = input->widget.layout.height,
		.min_width = input->widget.min_width,
		.max_width = input->widget.max_width,
		.min_height = input->widget.min_height,
		.max_height = input->widget.max_height,
		.background = input->widget.background,
		.hover_background = input->hover_background,
		.focus_background = input->focus_background,
		.text_color = input->text_color,
		.placeholder_color = input->placeholder_color,
		.border_color = input->border_color,
		.cursor_color = input->cursor_color,
		.selection_color = input->selection_color,
		.selected_text_color = input->selected_text_color,
		.border_width = forma_metric(input->border_width),
		.padding_x = forma_metric(input->padding_x),
		.padding_y = forma_metric(input->padding_y),
		.cursor_width = forma_metric(input->cursor_width),
		.radius = forma_metric(input->widget.radius),
		.max_length = input->max_length,
		.read_only = forma_bool(input->read_only),
		.select_all_on_focus = forma_bool(input->select_all_on_focus),
		.multiline = forma_bool(input->multiline),
		.filter = input->filter,
		.caret = input->caret,
		.name = input->widget.name
	};
	return true;
}

bool forma_input_set_on_change(FormaWidget *widget, FormaInputChangeFn callback, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaInput *input = forma_input_from_widget(widget);
	if (!input) return false;
	input->on_change = callback;
	input->on_change_userdata = userdata;
	return true;
}

bool forma_input_set_on_submit(FormaWidget *widget, FormaInputSubmitFn callback, void *userdata) {
	FORMA_THREAD_REJECT(false);
	FormaInput *input = forma_input_from_widget(widget);
	if (!input) return false;
	input->on_submit = callback;
	input->on_submit_userdata = userdata;
	return true;
}