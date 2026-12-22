#ifndef FORMA_PROGRESS_H
#define FORMA_PROGRESS_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_progress_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaFloat min;
	FormaFloat max;
	FormaFloat value;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO / не менять (set).
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	FormaColor background;
	FormaColor fill_color;

	FormaMetric track_height;
	FormaRounding rounding;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaProgressConfig;

#ifdef __cplusplus
#define forma_progress_config(...) (&static_cast<const FormaProgressConfig&>(FormaProgressConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaProgressConfig.forma_reserved): пустой
 * вызов forma_progress_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_progress_config(...) (&(FormaProgressConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/* LAY-33: AUTO-размер имеет intrinsic минимум = высота трека по обеим
 * осям; длину бара задавайте FILL/FIXED/PERCENT. */
FORMA_API FormaWidget *forma_progress_create(FormaWindow *window, const FormaProgressConfig *config);
FORMA_API bool forma_progress_set(FormaWidget *widget, const FormaProgressConfig *config);
FORMA_API bool forma_progress_get(const FormaWidget *widget, FormaProgressConfig *config);

FORMA_EXTERN_C_END

#endif
