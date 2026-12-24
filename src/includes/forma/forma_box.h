#ifndef FORMA_BOX_H
#define FORMA_BOX_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_effect.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_box_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/*
	 * Направление главной оси (FormaDirection). Unset — VERTICAL.
	 */
	FormaDirection direction;

	/*
	 * Размеры по осям (FormaSize, агрегатная designated-инициализация:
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
	 * нулевые (create).
	 */
	FormaPadding padding;

	/*
	 * Расстояние между соседними детьми по главной оси (px, не margin).
	 * Одно значение обслуживает оба направления и сохраняется при смене
	 * направления. Unset — не менять (set) / нулевые (create).
	 */
	FormaSpacing spacing;

	FormaColor background;
	FormaRounding rounding;

	FormaBool scrollable;

	/*
	 * Обрезка содержимого формой контейнера. true — дети рисуются только
	 * внутри собственной rounded-области Box с учётом clip всех
	 * предков-контейнеров по цепочке; внутренний и системный hit-test
	 * учитывают ту же область. Фон и границы самого контейнера не
	 * обрезаются. Unset — false (create) / не менять (set).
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

	/* Распределение положительного остатка главной оси (unset — START). */
	FormaJustify justify;
} FormaBoxConfig;

#ifdef __cplusplus
#define forma_box_config(...) (&static_cast<const FormaBoxConfig&>(FormaBoxConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaBoxConfig.forma_reserved): пустой
 * вызов forma_box_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_box_config(...) (&(FormaBoxConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaWidget *forma_box_create(FormaWindow *window, const FormaBoxConfig *config);
FORMA_API bool forma_box_set(FormaWidget *widget, const FormaBoxConfig *config);
/* effects.items указывает на память Box: не освобождать; invalidated by set/destroy. */
FORMA_API bool forma_box_get(const FormaWidget *widget, FormaBoxConfig *config);

FORMA_EXTERN_C_END

#endif
