#ifndef FORMA_BOX_H
#define FORMA_BOX_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_effect.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef enum {
	FORMA_BOX_VERTICAL,
	FORMA_BOX_HORIZONTAL
} FormaBoxDirection;

typedef struct {
	FormaBoxDirection value;
	bool set;
} FormaBoxDirectionValue;

static inline bool forma_box_direction_is_set(FormaBoxDirectionValue direction) { return direction.set; }
static inline FormaBoxDirectionValue forma_box_direction(FormaBoxDirection value) { FormaBoxDirectionValue result = {.value = value, .set = true}; return result; }

/*
 * Распределение свободного места Box по главной оси (0.9.2).
 *
 * Свободное место — доступная главная ось минус суммарный размер children
 * и spacing. Действует, только когда остаток положителен: FILL-children
 * с уровнем распределения потребляют остаток целиком, и justify в этом случае
 * no-op. START воспроизводит прежнее поведение.
 */
typedef enum {
	FORMA_BOX_JUSTIFY_START,
	FORMA_BOX_JUSTIFY_CENTER,
	FORMA_BOX_JUSTIFY_END,
	FORMA_BOX_JUSTIFY_SPACE_BETWEEN,
	FORMA_BOX_JUSTIFY_SPACE_EVENLY
} FormaBoxJustify;

typedef struct {
	FormaBoxJustify value;
	bool set;
} FormaBoxJustifyValue;

static inline bool forma_box_justify_is_set(FormaBoxJustifyValue justify) { return justify.set; }
static inline FormaBoxJustifyValue forma_box_justify(FormaBoxJustify value) { FormaBoxJustifyValue result = {.value = value, .set = true}; return result; }

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_box_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaBoxDirectionValue direction;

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
	 * нулевые (create).
	 */
	FormaPadding padding;

	/*
	 * Расстояние между соседними детьми по главной оси (px, не margin):
	 * horizontal Box использует x, vertical — y. Cross-axis spacing не
	 * применяется. Unset — не менять (set) / нулевые (create).
	 */
	FormaSpacing spacing;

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

	/* Распределение положительного остатка главной оси (unset — START). */
	FormaBoxJustifyValue justify;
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
