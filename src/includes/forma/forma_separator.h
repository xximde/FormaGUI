#ifndef FORMA_SEPARATOR_H
#define FORMA_SEPARATOR_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef enum {
	FORMA_SEPARATOR_ORIENTATION_UNSET,
	FORMA_SEPARATOR_HORIZONTAL,
	FORMA_SEPARATOR_VERTICAL
} FormaSeparatorOrientation;

typedef enum {
	FORMA_SEPARATOR_STYLE_UNSET,
	FORMA_SEPARATOR_STYLE_SOLID,
	FORMA_SEPARATOR_STYLE_DASHED,
	FORMA_SEPARATOR_STYLE_DOTTED
} FormaSeparatorStyle;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_separator_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO / не менять (set).
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	FormaColor color;

	FormaMetric thickness;
	FormaMetric dash_length;
	FormaMetric gap_length;

	FormaSeparatorStyle style;
	FormaSeparatorOrientation orientation;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaSeparatorConfig;

#ifdef __cplusplus
#define forma_separator_config(...) (&static_cast<const FormaSeparatorConfig&>(FormaSeparatorConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaSeparatorConfig.forma_reserved): пустой
 * вызов forma_separator_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_separator_config(...) (&(FormaSeparatorConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/* LAY-33: AUTO-размер имеет intrinsic минимум = толщина по обеим осям;
 * протяжённость линии задавайте FILL/FIXED/PERCENT. */
FORMA_API FormaWidget *forma_separator_create(FormaWindow *window, const FormaSeparatorConfig *config);
FORMA_API bool forma_separator_set(FormaWidget *widget, const FormaSeparatorConfig *config);
FORMA_API bool forma_separator_get(const FormaWidget *widget, FormaSeparatorConfig *config);

FORMA_EXTERN_C_END

#endif
