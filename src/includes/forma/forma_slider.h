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
	/* D13 (SONUS): служебный член макроса forma_slider_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaFloat step;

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

	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;

	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;

	/*
	 * Граница ползунка (thumb): FormaBorder — цвет и толщина линии. Поля
	 * независимы; unset-поле не меняет соответствующую часть (set) /
	 * отсутствует (create).
	 */
	FormaBorder thumb_border;

	FormaMetric track_height;
	FormaRounding rounding;

	FormaMetric thumb_width;
	FormaMetric thumb_height;
	FormaRounding thumb_rounding;

	FormaBool disabled;

	FormaSliderChangeFn on_change;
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
} FormaSliderConfig;

#ifdef __cplusplus
#define forma_slider_config(...) (&static_cast<const FormaSliderConfig&>(FormaSliderConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaSliderConfig.forma_reserved): пустой
 * вызов forma_slider_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_slider_config(...) (&(FormaSliderConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/* LAY-33: AUTO-размер имеет intrinsic минимум (ширина = ползунок, высота =
 * max(track, thumb)); длину трека задавайте FILL/FIXED/PERCENT. */
FORMA_API FormaWidget *forma_slider_create(FormaWindow *window, const FormaSliderConfig *config);
FORMA_API bool forma_slider_set(FormaWidget *widget, const FormaSliderConfig *config);
FORMA_API bool forma_slider_get(const FormaWidget *widget, FormaSliderConfig *config);
FORMA_API bool forma_slider_set_on_change(FormaWidget *widget, FormaSliderChangeFn callback, void *userdata);

FORMA_EXTERN_C_END

#endif
