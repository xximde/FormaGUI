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
	/* D13 (SONUS): служебный член макроса forma_switch_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaBool checked;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO / не менять (set).
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor thumb_color;

	FormaRounding rounding;

	/*
	 * Отступы ползунка (thumb) от краёв трека по сторонам (px). Фабрики:
	 * forma_padding — все стороны, forma_padding_xy — left/right = x,
	 * top/bottom = y, forma_padding_trbl(top, right, bottom, left).
	 * Unset — не менять (set) / нулевые (create).
	 */
	FormaPadding thumb_padding;

	FormaBool disabled;

	FormaSwitchChangeFn on_change;
	void *userdata;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaSwitchConfig;

#ifdef __cplusplus
#define forma_switch_config(...) (&static_cast<const FormaSwitchConfig&>(FormaSwitchConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaSwitchConfig.forma_reserved): пустой
 * вызов forma_switch_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_switch_config(...) (&(FormaSwitchConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaWidget *forma_switch_create(FormaWindow *window, const FormaSwitchConfig *config);
FORMA_API bool forma_switch_set(FormaWidget *widget, const FormaSwitchConfig *config);
FORMA_API bool forma_switch_get(const FormaWidget *widget, FormaSwitchConfig *config);
FORMA_API bool forma_switch_set_on_change(FormaWidget *widget, FormaSwitchChangeFn callback, void *userdata);

FORMA_EXTERN_C_END

#endif
