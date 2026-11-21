#ifndef FORMA_LABEL_H
#define FORMA_LABEL_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_effect.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef enum {
	FORMA_TEXT_ALIGN_UNSET,
	FORMA_TEXT_ALIGN_LEFT,
	FORMA_TEXT_ALIGN_CENTER,
	FORMA_TEXT_ALIGN_RIGHT
} FormaTextAlign;

typedef enum {
	FORMA_TEXT_VERTICAL_ALIGN_UNSET,
	FORMA_TEXT_VERTICAL_ALIGN_TOP,
	FORMA_TEXT_VERTICAL_ALIGN_MIDDLE,
	FORMA_TEXT_VERTICAL_ALIGN_BOTTOM
} FormaTextVerticalAlign;

typedef struct {
	const char *text;

	FormaSize width;
	FormaSize height;

	/* Ограничения итогового размера (unset — не задано). */
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	FormaColor background;
	FormaColor text_color;

	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric radius;

	FormaTextAlign alignment;
	FormaTextVerticalAlign vertical_alignment;
	FormaTextOverflow overflow;
	FormaEffects effects;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * NULL — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	const char *name;
} FormaLabelConfig;

#ifdef __cplusplus
#define forma_label_config(...) (&static_cast<const FormaLabelConfig&>(FormaLabelConfig{__VA_ARGS__}))
#else
#define forma_label_config(...) (&(FormaLabelConfig){__VA_ARGS__})
#endif

FORMA_API FormaWidget *forma_label_create(FormaWindow *window, const FormaLabelConfig *config);
FORMA_API bool forma_label_set(FormaWidget *widget, const FormaLabelConfig *config);
FORMA_API bool forma_label_get(const FormaWidget *widget, FormaLabelConfig *config);

FORMA_API bool forma_label_clear_text_color(FormaWidget *widget);

FORMA_EXTERN_C_END

#endif
