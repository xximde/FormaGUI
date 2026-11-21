#ifndef FORMA_PROGRESS_H
#define FORMA_PROGRESS_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef struct {
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;

	FormaSize width;
	FormaSize height;

	/* Ограничения итогового размера (unset — не задано). */
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	FormaColor background;
	FormaColor fill_color;

	FormaMetric track_height;
	FormaMetric radius;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * NULL — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	const char *name;
} FormaProgressConfig;

#ifdef __cplusplus
#define forma_progress_config(...) (&static_cast<const FormaProgressConfig&>(FormaProgressConfig{__VA_ARGS__}))
#else
#define forma_progress_config(...) (&(FormaProgressConfig){__VA_ARGS__})
#endif

FORMA_API FormaWidget *forma_progress_create(FormaWindow *window, const FormaProgressConfig *config);
FORMA_API bool forma_progress_set(FormaWidget *widget, const FormaProgressConfig *config);
FORMA_API bool forma_progress_get(const FormaWidget *widget, FormaProgressConfig *config);

FORMA_EXTERN_C_END

#endif
