#ifndef FORMA_BUTTON_H
#define FORMA_BUTTON_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_effect.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef void (*FormaButtonClickFn)(FormaWidget *widget, void *userdata);

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_button_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/* Подпись кнопки (копируется виджетом). Unset — пустая подпись
	 * (create) / не менять (set). */
	FormaString text;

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

	FormaColor text_color;
	FormaColor hover_text_color;
	FormaColor active_text_color;

	/*
	 * Граница кнопки (FormaBorder: цвет и толщина линии). Поля независимы;
	 * unset-поле не меняет соответствующую часть (set) / отсутствует (create).
	 */
	FormaBorder border;

	/*
	 * Отступы содержимого от краёв виджета по сторонам (px). Фабрики:
	 * forma_padding — все стороны, forma_padding_xy — left/right = x,
	 * top/bottom = y, forma_padding_trbl(top, right, bottom, left).
	 * Unset — не менять (set) / нулевые (create).
	 */
	FormaPadding padding;

	FormaRounding rounding;

	FormaHorizontalAlign horizontal_alignment;
	FormaTextOverflow overflow;
	FormaBool disabled;
	FormaEffects effects;

	FormaButtonClickFn on_click;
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
} FormaButtonConfig;

#ifdef __cplusplus
#define forma_button_config(...) (&static_cast<const FormaButtonConfig&>(FormaButtonConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaButtonConfig.forma_reserved): пустой
 * вызов forma_button_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_button_config(...) (&(FormaButtonConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaWidget *forma_button_create(FormaWindow *window, const FormaButtonConfig *config);
FORMA_API bool forma_button_set(FormaWidget *widget, const FormaButtonConfig *config);
FORMA_API bool forma_button_get(const FormaWidget *widget, FormaButtonConfig *config);

FORMA_API bool forma_button_clear_text_color(FormaWidget *widget);
FORMA_API bool forma_button_clear_hover_background(FormaWidget *widget);
FORMA_API bool forma_button_clear_active_background(FormaWidget *widget);
FORMA_API bool forma_button_clear_hover_text_color(FormaWidget *widget);
FORMA_API bool forma_button_clear_active_text_color(FormaWidget *widget);

FORMA_API bool forma_button_set_on_click(FormaWidget *widget, FormaButtonClickFn on_click, void *userdata);

FORMA_EXTERN_C_END

#endif
