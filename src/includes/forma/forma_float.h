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
	/* D13 (SONUS): служебный член макроса forma_float_config. Макрос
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

	/*
	 * Отступы контейнера по сторонам (px). Фабрики: forma_padding — все
	 * стороны, forma_padding_xy — left/right = x, top/bottom = y,
	 * forma_padding_trbl(top, right, bottom, left). Unset — не менять (set) /
	 * нулевые (create). Позиции детей отсчитываются от content area после
	 * left/top.
	 */
	FormaPadding padding;

	FormaColor background;
	FormaRounding rounding;

	FormaBool scrollable;

	/*
	 * Обрезка содержимого формой контейнера — семантика Box: дети
	 * рисуются только внутри собственной rounded-области FloatLayout с
	 * учётом clip предков; hit-test учитывает ту же область. Unset —
	 * false (create) / не менять (set).
	 */
	FormaBool clip;

	FormaEffects effects;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaFloatConfig;

#ifdef __cplusplus
#define forma_float_config(...) (&static_cast<const FormaFloatConfig&>(FormaFloatConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaFloatConfig.forma_reserved): пустой
 * вызов forma_float_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_float_config(...) (&(FormaFloatConfig){ .forma_reserved = false, __VA_ARGS__ })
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
