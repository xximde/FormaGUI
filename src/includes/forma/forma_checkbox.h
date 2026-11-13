#ifndef FORMA_CHECKBOX_H
#define FORMA_CHECKBOX_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef void (*FormaCheckboxChangeFn)(FormaWidget *widget, bool checked, void *userdata);

typedef struct {
	FormaBool checked;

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
	FormaColor checked_background;
	FormaColor mark_color;

	FormaMetric indicator_size;
	FormaMetric mark_inset;
	FormaMetric radius;

	FormaBool disabled;

	FormaCheckboxChangeFn on_change;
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
} FormaCheckboxConfig;

#ifdef __cplusplus
#define forma_checkbox_config(...) (&static_cast<const FormaCheckboxConfig&>(FormaCheckboxConfig{__VA_ARGS__}))
#else
#define forma_checkbox_config(...) (&(FormaCheckboxConfig){__VA_ARGS__})
#endif

FORMA_API FormaWidget *forma_checkbox_create(FormaWindow *window, const FormaCheckboxConfig *config);
FORMA_API bool forma_checkbox_set(FormaWidget *widget, const FormaCheckboxConfig *config);
FORMA_API bool forma_checkbox_get(const FormaWidget *widget, FormaCheckboxConfig *config);
FORMA_API bool forma_checkbox_set_on_change(FormaWidget *widget, FormaCheckboxChangeFn callback, void *userdata);

FORMA_EXTERN_C_END

#endif
