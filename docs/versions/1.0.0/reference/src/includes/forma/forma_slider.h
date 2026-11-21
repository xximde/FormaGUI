#ifndef FORMA_SLIDER_H
#define FORMA_SLIDER_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef void (*FormaSliderChangeFn)(FormaWidget *widget, float value, void *userdata);

typedef struct {
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaFloat step;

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

	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;

	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;
	FormaColor thumb_border_color;

	FormaMetric track_height;
	FormaMetric radius;

	FormaMetric thumb_width;
	FormaMetric thumb_height;
	FormaMetric thumb_radius;
	FormaMetric thumb_border_width;

	FormaBool disabled;

	FormaSliderChangeFn on_change;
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
} FormaSliderConfig;

#ifdef __cplusplus
#define forma_slider_config(...) (&static_cast<const FormaSliderConfig&>(FormaSliderConfig{__VA_ARGS__}))
#else
#define forma_slider_config(...) (&(FormaSliderConfig){__VA_ARGS__})
#endif

FORMA_API FormaWidget *forma_slider_create(FormaWindow *window, const FormaSliderConfig *config);
FORMA_API bool forma_slider_set(FormaWidget *widget, const FormaSliderConfig *config);
FORMA_API bool forma_slider_get(const FormaWidget *widget, FormaSliderConfig *config);
FORMA_API bool forma_slider_set_on_change(FormaWidget *widget, FormaSliderChangeFn callback, void *userdata);

FORMA_EXTERN_C_END

#endif
