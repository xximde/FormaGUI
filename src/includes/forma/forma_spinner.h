#ifndef FORMA_SPINNER_H
#define FORMA_SPINNER_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

#define FORMA_SPINNER_NO_SELECTION SIZE_MAX

typedef void (*FormaSpinnerSelectFn)(FormaWidget *widget, size_t index, const char *value, void *userdata);

typedef enum {
	FORMA_SPINNER_ALIGN_UNSET,
	FORMA_SPINNER_ALIGN_LEFT,
	FORMA_SPINNER_ALIGN_CENTER,
	FORMA_SPINNER_ALIGN_RIGHT
} FormaSpinnerAlign;

typedef struct {
	const char *const *items;
	size_t count;
	bool set;
} FormaSpinnerValues;

typedef struct {
	size_t index;
	bool set;
} FormaSpinnerSelection;

static inline FormaSpinnerValues forma_spinner_values(const char *const *items, size_t count) {
	FormaSpinnerValues values;
	values.items = items;
	values.count = count;
	values.set = true;
	return values;
}

static inline FormaSpinnerValues forma_spinner_values_empty(void) {
	FormaSpinnerValues values;
	values.items = NULL;
	values.count = 0;
	values.set = true;
	return values;
}

static inline FormaSpinnerSelection forma_spinner_selection(size_t index) {
	FormaSpinnerSelection selection;
	selection.index = index;
	selection.set = true;
	return selection;
}

static inline FormaSpinnerSelection forma_spinner_no_selection(void) {
	FormaSpinnerSelection selection;
	selection.index = FORMA_SPINNER_NO_SELECTION;
	selection.set = true;
	return selection;
}

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_spinner_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaSpinnerValues values;
	FormaSpinnerSelection selected;
	const char *placeholder;

	FormaSize width;
	FormaSize height;

	/* Ограничения итогового размера (unset — не задано). */
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor open_background;

	FormaColor text_color;
	FormaColor placeholder_color;

	FormaColor border_color;

	FormaMetric border_width;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric radius;

	FormaSpinnerAlign alignment;
	FormaBool disabled;

	FormaColor indicator_color;
	FormaMetric indicator_size;
	FormaMetric indicator_spacing;

	FormaColor popup_background;
	FormaColor popup_border_color;

	FormaMetric popup_border_width;
	FormaMetric popup_padding;
	FormaMetric popup_offset;
	FormaMetric popup_radius;

	FormaColor item_background;
	FormaColor item_hover_background;
	FormaColor item_active_background;
	FormaColor selected_item_background;

	FormaColor item_text_color;
	FormaColor item_hover_text_color;
	FormaColor selected_item_text_color;

	FormaMetric item_height;
	FormaMetric item_padding_x;
	FormaMetric item_spacing;
	FormaMetric item_radius;

	size_t max_visible_items;

	FormaSpinnerSelectFn on_select;
	void *userdata;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * NULL — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	const char *name;
} FormaSpinnerConfig;

#ifdef __cplusplus
#define forma_spinner_config(...) (&static_cast<const FormaSpinnerConfig&>(FormaSpinnerConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaSpinnerConfig.forma_reserved): пустой
 * вызов forma_spinner_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_spinner_config(...) (&(FormaSpinnerConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaWidget *forma_spinner_create(FormaWindow *window, const FormaSpinnerConfig *config);
FORMA_API bool forma_spinner_set(FormaWidget *widget, const FormaSpinnerConfig *config);
FORMA_API bool forma_spinner_get(const FormaWidget *widget, FormaSpinnerConfig *config);

FORMA_API bool forma_spinner_clear_placeholder_color(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_hover_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_active_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_open_background(FormaWidget *widget);

FORMA_API bool forma_spinner_clear_popup_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_item_hover_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_item_active_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_selected_item_background(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_item_hover_text_color(FormaWidget *widget);
FORMA_API bool forma_spinner_clear_selected_item_text_color(FormaWidget *widget);

FORMA_API bool forma_spinner_set_on_select(FormaWidget *widget, FormaSpinnerSelectFn on_select, void *userdata);

FORMA_EXTERN_C_END

#endif
