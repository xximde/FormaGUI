#ifndef FORMA_IMAGE_H
#define FORMA_IMAGE_H

#include <stdbool.h>
#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
typedef struct FormaImage FormaImage;

typedef enum { FORMA_IMAGE_FIT_UNSET, FORMA_IMAGE_FIT_FILL, FORMA_IMAGE_FIT_CONTAIN, FORMA_IMAGE_FIT_COVER, FORMA_IMAGE_FIT_NONE, FORMA_IMAGE_FIT_SCALE_DOWN } FormaImageFit;

typedef struct { float x, y, width, height; bool set; } FormaImageRegion;

/*
 * Прямоугольник исходного изображения в пикселях источника.
 * Отрицательные/нецелые координаты и размеры отклоняются валидацией;
 * выход за границы источника обрезается.
 */
static inline FormaImageRegion forma_image_region(float x, float y, float width, float height) {
	FormaImageRegion region;
	region.x = x;
	region.y = y;
	region.width = width;
	region.height = height;
	region.set = true;
	return region;
}

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_image_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaImage *source;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO / не менять (set).
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	FormaImageFit fit;
	FormaHorizontalAlign horizontal_alignment;
	FormaVerticalAlign vertical_alignment;
	FormaImageRegion region;
	FormaColor tint;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaImageConfig;

#ifdef __cplusplus
#define forma_image_config(...) (&static_cast<const FormaImageConfig&>(FormaImageConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaImageConfig.forma_reserved): пустой
 * вызов forma_image_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_image_config(...) (&(FormaImageConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaImage *forma_image_load(FormaWindow *window, const char *path);
FORMA_API bool forma_image_destroy(FormaImage *image);
FORMA_API int forma_image_get_width(const FormaImage *image);
FORMA_API int forma_image_get_height(const FormaImage *image);
FORMA_API FormaWidget *forma_image_create(FormaWindow *window, const FormaImageConfig *config);
FORMA_API bool forma_image_set(FormaWidget *widget, const FormaImageConfig *config);
FORMA_API bool forma_image_get(const FormaWidget *widget, FormaImageConfig *config);
FORMA_API bool forma_image_clear_source(FormaWidget *widget);

FORMA_EXTERN_C_END

#endif
