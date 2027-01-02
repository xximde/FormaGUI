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
#include "platform/platform.h"

#include "core/forma_internal.h"

#define FORMA_INPUT_UNLIMITED_MAX_LENGTH ((size_t)0)
/* Буфер unlimited-поля: редактор форка пишет в фиксированный буфер и не
 * умеет расширять его посреди кадра, поэтому «без ограничения» означает
 * отсутствие forma-лимита: программные обновления растят буфер под текст,
 * а стартовый запас даёт место для ввода. */
#define FORMA_INPUT_UNLIMITED_MIN_CAPACITY 4096u
#define FORMA_INPUT_UNLIMITED_HEADROOM 1024u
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
static bool forma_input_string_valid(FormaString text) { return !forma_string_is_set(text) || !text.value || strlen(text.value) <= INT_MAX - 1; }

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

static FormaColor forma_input_default_background(void) { return forma_color_rgb(38, 38, 38); }
static FormaColor forma_input_default_hover_background(void) { return forma_color_rgb(38, 38, 38); }
static FormaColor forma_input_default_focus_background(void) { return forma_color_rgb(38, 38, 38); }
static FormaColor forma_input_default_text_color(void) { return forma_color_rgb(175, 175, 175); }
static FormaColor forma_input_default_placeholder_color(void) { return forma_color_rgb(128, 128, 128); }
static FormaColor forma_input_default_border_color(void) { return forma_color_rgb(65, 65, 65); }
static FormaColor forma_input_default_cursor_color(void) { return forma_color_rgb(175, 175, 175); }
static FormaColor forma_input_default_selection_color(void) { return forma_color_rgb(175, 175, 175); }
static FormaColor forma_input_default_selected_text_color(void) { return forma_color_rgb(38, 38, 38); }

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
			.width = width + (input->padding.left + input->padding.right) + input->border_width * 2.0f,
			.height = (float)lines * row_height + (input->padding.top + input->padding.bottom) + input->border_width * 2.0f
		};
	}

	float width = font->width(font->userdata, font->height, text, (int)strlen(text));
	return (FormaWidgetSize){.width = width + (input->padding.left + input->padding.right) + input->border_width * 2.0f, .height = font->height + (input->padding.top + input->padding.bottom) + input->border_width * 2.0f};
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
	if (nk_style_push_float(nk, &nk->style.edit.rounding, widget->rounding)) floats++;
	if (nk_style_push_vec2(nk, &nk->style.edit.padding,
		nk_vec2((input->padding.left + input->padding.right) * 0.5f, (input->padding.top + input->padding.bottom) * 0.5f))) vec2s++;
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
	struct nk_edit_state *edit = forma_scope_edit(widget->window);
	if (edit) {
		if (focused) {
			if (!edit->active || edit->name != edit_key)
				nk_edit_focus_keyed(nk, 0, edit_key);
		} else if (edit->active && edit->name == edit_key) {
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
		const FormaPlatformWindow *pf = widget->window->platform;
		const FormaEventCore *core = &widget->window->event_core;
		float cursor_x = core->mouse_x, cursor_y = core->mouse_y;
		float left_x, left_y;
		forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &left_x, &left_y);
		bool left_clicked = forma_platform_input_button_clicked(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
		bool left_down = forma_platform_input_button_down(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
		bool right_clicked = forma_platform_input_button_clicked(pf, FORMA_EVENT_MOUSE_BUTTON_RIGHT);
		if (left_clicked) {
			bool press_in_bounds = NK_INBOX(left_x, left_y, bounds.x, bounds.y, bounds.w, bounds.h);
			FormaObjectId press_target = core->frame_press_target[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1];
			if (core->frame_press_blocked[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1] ||
				forma_overlay_input_blocked_for(widget->window, self_id, left_x, left_y) ||
				(press_in_bounds && press_target && press_target != self_id))
				editor_mouse_visible = false;
		} else if (left_down) {
			if (forma_overlay_input_blocked_for(widget->window, self_id, left_x, left_y) ||
				forma_overlay_input_blocked_for(widget->window, self_id, cursor_x, cursor_y))
				editor_mouse_visible = false;
		}
		if (right_clicked &&
			forma_overlay_input_blocked_for(widget->window, self_id, cursor_x, cursor_y))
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
	/* K1/WP2: ROM-оверрайд — решение скоупа, а не правка чужих флагов.
	 * Окно-панель открытого popup держит панель в read-only: форк отдаёт
	 * редактору in=NULL и молча теряет клавиатурный ввод активного Input за
	 * панелью. Клавиатурная модель Forma фокусная, а не позиционная (0.9.1 §4):
	 * у Input под forma_focus панель клавиатуру не глушит — модальный popup
	 * очищает фокус (Stage II) и попадает сюда уже неактивным. Override
	 * возвращается после вызова; mouse-путь по-прежнему режется гейтом выше
	 * и не даёт caret/selection сквозь панель.
	 *
	 * Override следует за решением Forma о *точке*, а не только за фокусом:
	 * read-only корня — решение кадра (z-порядок), и без этой ветки свежий
	 * клик по Input вне области открытой панели не активирует edit вообще —
	 * форк возвращает not-ACTIVE, adoption (ниже по функции) не происходит,
	 * и фокус появляется только программно. Там, где гейт выше скрыл точку
	 * (клик под панелью), ROM остаётся: блокировка сквозного клика не
	 * ослаблена. */
	forma_scope_set_editor_override(widget->window, focused || editor_mouse_visible);
	/* K6: резидуум делегированного редактора. Многострочный edit при hover
	 * сам прокручивает содержимое и обнуляет nk_input.scroll_delta.y
	 * (nuklear.h:21426-21428). Forma-маршрутизация дельту не читает, поэтому
	 * факт «ось Y уже потреблена нативным потребителем» фиксируется флагом
	 * кадра; вместе с nk_edit путь уходит на K3. */
	float wheel_y_before = nk->input.mouse.scroll_delta.y;
	nk_flags result = nk_edit_string_keyed_hint(nk, flags, input->text, &input->length,
		input->max_length ? (int)input->max_length + 1 : (int)input->capacity,
		forma_input_nuklear_filter(input->filter), edit_key,
		editor_may_mutate ? -1 : input->rune_count);
	if (wheel_y_before != 0.0f && nk->input.mouse.scroll_delta.y == 0.0f)
		widget->window->scroll_routing.wheel_eaten_y = true;
	forma_scope_set_editor_override(widget->window, false);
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
		float inset_left = input->border_width + input->padding.left;
		float inset_right = input->border_width + input->padding.right;
		float text_y = input->multiline ? bounds.y + input->border_width + input->padding.top
			: bounds.y + (bounds.h - nk->style.font->height) * 0.5f;
		float text_width = bounds.w - inset_left - inset_right;
		struct nk_rect placeholder_bounds = nk_rect(bounds.x + inset_left, text_y, text_width > 0.0f ? text_width : 0.0f, nk->style.font->height);
		nk_draw_text(forma_scope_canvas(widget->window), placeholder_bounds, input->placeholder, (int)strlen(input->placeholder), nk->style.font, nk_rgba(0, 0, 0, 0), placeholder_color);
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
	if (config && config->name.set && config->name.value && !forma_widget_name_valid(config->name.value)) return NULL;

	FormaInputConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.size.width) || !forma_optional_size_valid(initial.size.height)) return NULL;
	if (!forma_metric_nonnegative_valid(initial.border.width) || !forma_padding_nonnegative_valid(initial.padding) || !forma_metric_nonnegative_valid(initial.cursor_width) || !forma_rounding_nonnegative_valid(initial.rounding)) return NULL;
	if (initial.filter != FORMA_INPUT_FILTER_UNSET && !forma_input_filter_valid(initial.filter)) return NULL;
	if (initial.caret != FORMA_INPUT_CARET_UNSET && !forma_input_caret_valid(initial.caret)) return NULL;
	if (!forma_input_string_valid(initial.text) || !forma_input_string_valid(initial.placeholder)) return NULL;
	if (forma_count_is_set(initial.max_length) && initial.max_length.value > INT_MAX - 2) return NULL;

	/* Unset и forma_count(0) — без ограничения (max_length 0 внутри). */
	size_t max_length = forma_count_is_set(initial.max_length) ? initial.max_length.value : FORMA_INPUT_UNLIMITED_MAX_LENGTH;

	const char *text = initial.text.set && initial.text.value ? initial.text.value : "";
	size_t length = strlen(text);
	if (length > INT_MAX - 1 || (max_length && length > max_length)) return NULL;

	FormaConstraints constraints = initial.constraints;
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaInput *input = calloc(1, sizeof(*input));
	if (!input) return NULL;

	if (!forma_widget_init(&input->widget, window, &forma_input_class)) {
		free(input);
		return NULL;
	}

	input->max_length = max_length;
	if (max_length) {
		input->capacity = max_length + 1;
	} else {
		input->capacity = length + 1 > FORMA_INPUT_UNLIMITED_MIN_CAPACITY
			? length + 1 + FORMA_INPUT_UNLIMITED_HEADROOM
			: FORMA_INPUT_UNLIMITED_MIN_CAPACITY;
	}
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

	input->placeholder = forma_input_copy_text(initial.placeholder.set ? initial.placeholder.value : NULL);
	if (!input->placeholder) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}

	input->hover_background = forma_color_is_set(initial.hover_background) ? initial.hover_background : forma_input_default_hover_background();
	input->focus_background = forma_color_is_set(initial.focus_background) ? initial.focus_background : forma_input_default_focus_background();
	input->text_color = forma_color_is_set(initial.text_color) ? initial.text_color : forma_input_default_text_color();
	input->placeholder_color = forma_color_is_set(initial.placeholder_color) ? initial.placeholder_color : forma_input_default_placeholder_color();
	input->border_color = forma_color_is_set(initial.border.color) ? initial.border.color : forma_input_default_border_color();
	input->cursor_color = forma_color_is_set(initial.cursor_color) ? initial.cursor_color : forma_input_default_cursor_color();
	input->selection_color = forma_color_is_set(initial.selection_color) ? initial.selection_color : forma_input_default_selection_color();
	input->selected_text_color = forma_color_is_set(initial.selected_text_color) ? initial.selected_text_color : forma_input_default_selected_text_color();
	input->border_width = forma_metric_is_set(initial.border.width) ? initial.border.width.value : FORMA_INPUT_DEFAULT_BORDER_WIDTH;
	input->padding = forma_padding_is_set(initial.padding) ? initial.padding : forma_padding_xy(FORMA_INPUT_DEFAULT_PADDING_X, FORMA_INPUT_DEFAULT_PADDING_Y);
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

	FormaDimensions dimensions = {.width = forma_widget_resolve_size(initial.size.width), .height = forma_widget_resolve_size(initial.size.height)};
	FormaColor background = forma_color_is_set(initial.background) ? initial.background : forma_input_default_background();
	float rounding = forma_rounding_is_set(initial.rounding) ? initial.rounding.value : FORMA_INPUT_DEFAULT_RADIUS;

	if (!forma_widget_set_dimensions(&input->widget, dimensions) || !forma_widget_set_background(&input->widget, background) || !forma_widget_set_rounding(&input->widget, rounding)) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&input->widget, &constraints);

	if (config && config->name.set && config->name.value && !forma_widget_name_register(&input->widget, config->name.value)) {
		forma_widget_destroy_unchecked(&input->widget);
		return NULL;
	}
	return &input->widget;
}

bool forma_input_set(FormaWidget *widget, const FormaInputConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaInput *input = forma_input_from_widget(widget);
	if (!input || !config) return false;

	if (!forma_optional_size_valid(config->size.width) || !forma_optional_size_valid(config->size.height)) return false;
	if (!forma_metric_nonnegative_valid(config->border.width) || !forma_padding_nonnegative_valid(config->padding) || !forma_metric_nonnegative_valid(config->cursor_width) || !forma_rounding_nonnegative_valid(config->rounding)) return false;
	if (config->filter != FORMA_INPUT_FILTER_UNSET && !forma_input_filter_valid(config->filter)) return false;
	if (config->caret != FORMA_INPUT_CARET_UNSET && !forma_input_caret_valid(config->caret)) return false;
	if (forma_count_is_set(config->max_length) && config->max_length.value > INT_MAX - 2) return false;
	if (!forma_input_string_valid(config->text) || !forma_input_string_valid(config->placeholder)) return false;

	/* forma_count(0) — явное снятие ограничения (max_length 0 внутри). */
	size_t max_length = forma_count_is_set(config->max_length) ? config->max_length.value : input->max_length;
	const char *text = config->text.set ? (config->text.value ? config->text.value : "") : input->text;
	size_t length = strlen(text);
	if (length > INT_MAX - 1 || (max_length && length > max_length)) return false;

	FormaConstraints constraints = config->constraints;
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	FormaDimensions dimensions = input->widget.dimensions;
	if (forma_size_is_set(config->size.width)) dimensions.width = config->size.width;
	if (forma_size_is_set(config->size.height)) dimensions.height = config->size.height;

	char *staged_name = NULL;
	if (config->name.set && config->name.value && !forma_widget_name_stage(widget, config->name.value, &staged_name)) return false;

	char *new_text = NULL;
	char *new_snapshot = NULL;
	char *new_placeholder = NULL;
	bool text_in_place = false;
	size_t needed_capacity = input->capacity;

	/* D08: транзакционность setter - отказ (OOM) до первой мутации.
	 * In-place путь текста не отказывает, поэтому копия placeholder
	 * (последний способный отказать шаг) выполняется до блока текста:
	 * после неё мутации безотказны, и false не оставляет частичного
	 * применения. */
	if (config->placeholder.set) {
		new_placeholder = forma_input_copy_text(config->placeholder.value);
		if (!new_placeholder) {
			free(staged_name);
			return false;
		}
	}

	if (config->text.set || max_length != input->max_length) {
		/* P08: тот же текст при той же ёмкости не трогает буферы; изменившийся
		 * max_length переиспользует буферы при достаточной capacity (ёмкость
		 * сохраняется при уменьшении) и растит транзакционно при росте. */
		bool text_same = max_length == input->max_length && strcmp(text, input->text) == 0;
		if (!text_same) {
			needed_capacity = max_length ? max_length + 1
				: (length + 1 > input->capacity ? length + 1 + FORMA_INPUT_UNLIMITED_HEADROOM : input->capacity);
			if (needed_capacity <= input->capacity) {
				/* memmove: text может псевдонимить input->text (из forma_input_get). */
				memmove(input->text, text, length + 1);
				memcpy(input->snapshot, input->text, length + 1);
				input->length = (int)length;
				input->max_length = max_length;
				needed_capacity = input->capacity;
				text_in_place = true;
			} else {
				new_text = forma_input_alloc_hook ? forma_input_alloc_hook(needed_capacity) : malloc(needed_capacity);
				new_snapshot = forma_input_alloc_hook ? forma_input_alloc_hook(needed_capacity) : malloc(needed_capacity);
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
		} else {
			needed_capacity = input->capacity;
		}
	}

	if (new_text) {
		free(input->text);
		free(input->snapshot);
		input->text = new_text;
		input->snapshot = new_snapshot;
		input->length = (int)length;
		input->capacity = needed_capacity;
		input->max_length = max_length;
	}
	if ((new_text || text_in_place) && input->length >= 0)
		input->rune_count = nk_utf_len(input->text, input->length);

	if (new_placeholder) {
		free(input->placeholder);
		input->placeholder = new_placeholder;
	}

	input->widget.dimensions = dimensions;
	if (forma_color_is_set(config->background)) input->widget.background = config->background;
	if (forma_rounding_is_set(config->rounding)) input->widget.rounding = config->rounding.value;
	if (forma_color_is_set(config->hover_background)) input->hover_background = config->hover_background;
	if (forma_color_is_set(config->focus_background)) input->focus_background = config->focus_background;
	if (forma_color_is_set(config->text_color)) input->text_color = config->text_color;
	if (forma_color_is_set(config->placeholder_color)) input->placeholder_color = config->placeholder_color;
	if (forma_color_is_set(config->border.color)) input->border_color = config->border.color;
	if (forma_color_is_set(config->cursor_color)) input->cursor_color = config->cursor_color;
	if (forma_color_is_set(config->selection_color)) input->selection_color = config->selection_color;
	if (forma_color_is_set(config->selected_text_color)) input->selected_text_color = config->selected_text_color;
	if (forma_metric_is_set(config->border.width)) input->border_width = config->border.width.value;
	if (forma_padding_is_set(config->padding)) input->padding = config->padding;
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
		.text = forma_string(input->text),
		.placeholder = forma_string(input->placeholder),
		.size = input->widget.dimensions,
		.constraints = forma_widget_stored_constraints(&input->widget),
		.background = input->widget.background,
		.hover_background = input->hover_background,
		.focus_background = input->focus_background,
		.text_color = input->text_color,
		.placeholder_color = input->placeholder_color,
		.border = forma_border(input->border_color, forma_metric(input->border_width)),
		.cursor_color = input->cursor_color,
		.selection_color = input->selection_color,
		.selected_text_color = input->selected_text_color,
		.padding = input->padding,
		.cursor_width = forma_metric(input->cursor_width),
		.caret = input->caret,
		.rounding = forma_rounding(input->widget.rounding),
		.max_length = forma_count(input->max_length),
		.read_only = forma_bool(input->read_only),
		.select_all_on_focus = forma_bool(input->select_all_on_focus),
		.multiline = forma_bool(input->multiline),
		.filter = input->filter,
		.name = forma_string(input->widget.name)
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