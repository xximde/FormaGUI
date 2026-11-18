#ifndef FORMA_SWITCH_H
#define FORMA_SWITCH_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef void (*FormaSwitchChangeFn)(FormaWidget *widget, bool checked, void *userdata);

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
	FormaColor thumb_color;

	FormaMetric radius;
	FormaMetric thumb_padding;

	FormaBool disabled;

	FormaSwitchChangeFn on_change;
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
} FormaSwitchConfig;

#ifdef __cplusplus
#define forma_switch_config(...) (&static_cast<const FormaSwitchConfig&>(FormaSwitchConfig{__VA_ARGS__}))
#else
#define forma_switch_config(...) (&(FormaSwitchConfig){__VA_ARGS__})
#endif

FORMA_API FormaWidget *forma_switch_create(FormaWindow *window, const FormaSwitchConfig *config);
FORMA_API bool forma_switch_set(FormaWidget *widget, const FormaSwitchConfig *config);
FORMA_API bool forma_switch_get(const FormaWidget *widget, FormaSwitchConfig *config);
FORMA_API bool forma_switch_set_on_change(FormaWidget *widget, FormaSwitchChangeFn callback, void *userdata);

FORMA_EXTERN_C_END

#endif
