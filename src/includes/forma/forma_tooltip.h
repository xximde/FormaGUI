#ifndef FORMA_TOOLTIP_H
#define FORMA_TOOLTIP_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"
#include "forma_font.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaFont FormaFont;

/*
 * Стиль tooltip уровня Window. Tooltip — универсальное свойство виджета
 * (forma_widget_set_tooltip): при наведении курсора на виджет с текстом
 * tooltip и истечении задержки рядом с курсором показывается плавающая
 * неинтерактивная панель. Панель не участвует в layout, не создаёт
 * hit-регионов, не перехватывает мышь, фокус и клавиатуру и закрывается
 * при смене hover, клике, начале drag или потере фокуса окна.
 *
 * Поля с default (unset) используют значения по умолчанию ниже; set-поле
 * переопределяет его. Один стиль на Window; per-widget переопределений
 * нет.
 *
 *   background  unset → forma_color_rgb(38, 38, 38)
 *   text_color  unset → forma_color_rgb(235, 235, 235)
 *   font        unset → default font Window; forma_font_ref(NULL) — явный
 *               сброс на default font
 *   font_size   unset/0 → собственный размер font
 *   padding     unset → 6
 *   rounding    unset → 3
 *   max_width   unset → 280 (текст шире переносится)
 *   delay       unset → 500 ms
 */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_tooltip_style — вызов без
	 * аргументов раскрывается в непустой initializer и не пересекается с
	 * designated-инициализацией реальных членов (аналог FormaPopupConfig). */
	bool forma_reserved;

	FormaColor background;
	FormaColor text_color;
	FormaFontRef font;
	FormaMetric font_size;
	FormaPadding padding;
	FormaRounding rounding;
	FormaMetric max_width;
	FormaDuration delay;
} FormaTooltipStyle;

#ifdef __cplusplus
#define forma_tooltip_style(...) (&static_cast<const FormaTooltipStyle&>(FormaTooltipStyle{__VA_ARGS__}))
#else
#define forma_tooltip_style(...) (&(FormaTooltipStyle){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Задаёт стиль tooltip Window. Значения копируются в Window; font —
 * существующий handle этого Window или окна той же share-группы (MEM-11;
 * чужая группа — false). Изменение стиля применяется к уже созданной
 * панели tooltip: цвета/скругление читаются панелью каждый кадр, текстовые
 * метрики (padding/font/font_size/max_width) пересчитывают размер панели;
 * delay действует на последующие задержки. NULL style возвращает стиль
 * по умолчанию.
 *
 * false: NULL Window, destroy_pending Window, font чужого Window вне
 * share-группы.
 */
FORMA_API bool forma_window_set_tooltip_style(FormaWindow *window, const FormaTooltipStyle *style);

/*
 * Копирует текущий стиль tooltip Window, включая unresolved поля: set
 * возвращается как заданный, unset — как unset. Для NULL Window/style —
 * false.
 */
FORMA_API bool forma_window_get_tooltip_style(const FormaWindow *window, FormaTooltipStyle *style);

FORMA_EXTERN_C_END

#endif
