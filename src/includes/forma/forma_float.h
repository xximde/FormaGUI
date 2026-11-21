#ifndef FORMA_FLOAT_H
#define FORMA_FLOAT_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_effect.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef struct {
	FormaSize width;
	FormaSize height;

	/* Ограничения итогового размера (unset — не задано). */
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	/*
	 * Отступы контейнера по сторонам (px). Фабрики: forma_padding — все
	 * стороны, forma_padding_xy — left/right = x, top/bottom = y,
	 * forma_padding_trbl(top, right, bottom, left). Unset — не менять (set) /
	 * нулевые (create). Позиции детей отсчитываются от content area после
	 * left/top.
	 */
	FormaPadding padding;

	FormaColor background;
	FormaMetric radius;

	FormaBool scrollable;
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
} FormaFloatConfig;

#ifdef __cplusplus
#define forma_float_config(...) (&static_cast<const FormaFloatConfig&>(FormaFloatConfig{__VA_ARGS__}))
#else
#define forma_float_config(...) (&(FormaFloatConfig){__VA_ARGS__})
#endif

/* Создаёт FloatLayout; child positions задаются через forma_widget_set_position()
 * и отсчитываются от content area после padding. */
FORMA_API FormaWidget *forma_float_create(FormaWindow *window, const FormaFloatConfig *config);
/* Updates only explicitly specified fields. */
FORMA_API bool forma_float_set(FormaWidget *widget, const FormaFloatConfig *config);
/* Returns the current configuration. */
FORMA_API bool forma_float_get(const FormaWidget *widget, FormaFloatConfig *config);

FORMA_EXTERN_C_END

#endif
