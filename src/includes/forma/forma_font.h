#ifndef FORMA_FONT_H
#define FORMA_FONT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaFont FormaFont;

/*
 * Каноническая ссылка на font для optional-свойств (tooltip, декларативные
 * узлы). Unset — не менять / использовать default font Window;
 * forma_font_ref(NULL) — явный сброс на default font.
 */
typedef struct FormaFontRef {
	FormaFont *value;
	bool set;
} FormaFontRef;

static inline FormaFontRef forma_font_ref(FormaFont *font) {
	FormaFontRef ref;
	ref.value = font;
	ref.set = true;
	return ref;
}

static inline bool forma_font_ref_is_set(FormaFontRef ref) {
	return ref.set;
}

/*
 * Набор глифов, запекаемых в atlas для конкретного font.
 * TEXT-набор не включает icon ranges: текстовый font не платит за них.
 * ICONS включает текстовые диапазоны плюс диапазоны icon-font.
 *
 * Форма загрузки forma_font_load/forma_font_load_glyphs остаётся прежней;
 * выбор покрытия также доступен через диапазоны FormaFontRange (см. ниже) —
 * FormaFontGlyphs отображается на предустановку FormaFontRange:
 * TEXT -> FORMA_FONT_RANGE_TEXT, ICONS -> FORMA_FONT_RANGE_ICONS_FULL.
 */
typedef enum FormaFontGlyphs {
	FORMA_FONT_GLYPHS_TEXT = 0,
	FORMA_FONT_GLYPHS_ICONS = 1
} FormaFontGlyphs;

/*
 * Span Unicode-кодовых точек [first, last], запекаемых в atlas.
 * Валидность: 0x20 <= first <= last <= 0x10FFFF. Диапазоны за пределами
 * покрытия font не являются ошибкой: отсутствующие глифы не запекаются
 * (нулевая цена атласа), текст из них рисуется fallback-глифом '?'.
 */
typedef struct FormaFontRangeSpan {
	uint32_t first;
	uint32_t last;
} FormaFontRangeSpan;

/*
 * Битовая маска предустановленных диапазонов Unicode. Значения комбинируются
 * побитовым OR; формы загрузки с маской — forma_font_load_ranges и поле
 * ranges в FormaFontDesc. Комбинированные пресеты определены как маски.
 */
typedef enum FormaFontRange {
	/* 0x20-0xFF: Basic Latin (печати) + Latin-1 Supplement. */
	FORMA_FONT_RANGE_LATIN = 1u << 0,
	/* 0x100-0x24F (Ext-A/B), 0x1E00-0x1EFF (Additional: вьетнамский и пр.). */
	FORMA_FONT_RANGE_LATIN_EXTENDED = 1u << 1,
	/* 0x370-0x3FF (греческий и коптский), 0x1F00-0x1FFF (политонический). */
	FORMA_FONT_RANGE_GREEK = 1u << 2,
	/* 0x400-0x52F: кириллица + Cyrillic Supplement. */
	FORMA_FONT_RANGE_CYRILLIC = 1u << 3,
	/* 0x590-0x5FF. Направление письма (BiDi) не реализовано. */
	FORMA_FONT_RANGE_HEBREW = 1u << 4,
	/* 0x600-0x6FF, 0x750-0x77F. Shaping (соединение букв) не реализован:
	 * текст рисуется изолированными формами. */
	FORMA_FONT_RANGE_ARABIC = 1u << 5,
	/* 0x2000-0x206F General Punctuation (тире, кавычки, многоточие). */
	FORMA_FONT_RANGE_PUNCTUATION = 1u << 6,
	/* 0x20A0-0x20CF (валюты), 0x2100-0x214F (letterlike), 0x2190-0x21FF
	 * (стрелки), 0x2200-0x22FF (математика), 0x25A0-0x25FF (геометрия),
	 * 0x2600-0x26FF (символы). */
	FORMA_FONT_RANGE_SYMBOLS = 1u << 7,
	/* CJK: 0x3000-0x303F, 0x3040-0x312F, 0x3130-0x318F, 0x31F0-0x31FF,
	 * 0x3400-0x4DBF (Ext-A), 0x4E00-0x9FFF, 0xAC00-0xD7AF (хангыль),
	 * 0xF900-0xFAFF, 0xFF00-0xFFEF. Требует font с покрытием (например,
	 * системные CJK-шрифты); атлас и bake заметно дороже (см. bench). */
	FORMA_FONT_RANGE_CJK = 1u << 8,
	/* 0x2DE0-0x2DFF (Cyrillic Extended-A), 0xA640-0xA69F (Extended-B). */
	FORMA_FONT_RANGE_CYRILLIC_EXTENDED = 1u << 9,
	/* Диапазоны icon-fonts: Seti-UI, Devicons, Codicons, Font Awesome,
	 * Octicons, Weather, Material Design. */
	FORMA_FONT_RANGE_ICONS = 1u << 10,

	/* Комбинированные пресеты. */
	FORMA_FONT_RANGE_TEXT = FORMA_FONT_RANGE_LATIN | FORMA_FONT_RANGE_PUNCTUATION | FORMA_FONT_RANGE_CYRILLIC,
	FORMA_FONT_RANGE_ICONS_FULL = FORMA_FONT_RANGE_TEXT | FORMA_FONT_RANGE_ICONS,
	FORMA_FONT_RANGE_EUROPEAN = FORMA_FONT_RANGE_TEXT | FORMA_FONT_RANGE_LATIN_EXTENDED | FORMA_FONT_RANGE_GREEK | FORMA_FONT_RANGE_SYMBOLS,
	FORMA_FONT_RANGE_MULTILINGUAL = FORMA_FONT_RANGE_EUROPEAN | FORMA_FONT_RANGE_CYRILLIC_EXTENDED | FORMA_FONT_RANGE_HEBREW | FORMA_FONT_RANGE_ARABIC | FORMA_FONT_RANGE_CJK
} FormaFontRange;

/*
 * Битовая маска покрытия в forma_font_load_ranges/forma_font_set_ranges и
 * FormaFontDesc.ranges; элементы — FormaFontRange.
 */
typedef unsigned FormaFontRangeMask;

/* Font принадлежит Window. size задаётся в логических GUI pixels. */
/* Эквивалентно forma_font_load_glyphs(..., FORMA_FONT_GLYPHS_TEXT). */
FORMA_API FormaFont *forma_font_load(FormaWindow *window, const char *path, float size);
/* Load с явным выбором glyph-набора. Возвращает NULL при ошибке. */
FORMA_API FormaFont *forma_font_load_glyphs(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs);
/* Load с покрытием по маске FormaFontRangeMask. Возвращает NULL при ошибке. */
FORMA_API FormaFont *forma_font_load_ranges(FormaWindow *window, const char *path, float size, FormaFontRangeMask ranges);
/* Load с пользовательским набором span'ов (копируется). Возвращает NULL при ошибке. */
FORMA_API FormaFont *forma_font_load_spans(FormaWindow *window, const char *path, float size, const FormaFontRangeSpan *spans, size_t count);
/* Удаляет font: ссылки (окно, виджеты, кэш вариантов) снимаются немедленно,
 * перестроение atlas откладывается до ближайшего кадра либо следующей
 * шрифтовой операции окна — одно перестроение на партию удалений, а не одно
 * на удаление. До перестроения текущее поколение atlas живо: глифы удалённого
 * font остаются в атласе, рендер идентичен. Отказ будущего перестроения
 * (например, файл font'а недоступен) не удерживает font: он уже удалён
 * логически, попытка повторится со следующим кадром. */
FORMA_API bool forma_font_destroy(FormaFont *font);

/*
 * Меняет размер font без пересоздания: FormaFont* сохраняет идентичность,
 * atlas перестраивается транзакционно (при отказе прежнее поколение
 * остаётся действительным, размер откатывается), измерения виджетов
 * пересчитываются начиная со следующего кадра.
 *
 * Вызов вне render-прохода применяет изменения синхронно. Вызов из
 * колбэка кадра (event/настроека виджетов во время render) откладывает
 * перестроение атласа до начала следующего кадра и возвращает true;
 * до применения виджеты метрики прежнего размера.
 *
 * Повторный вызов с тем же размером — no-op с true. Атлас перестраивается
 * только по явному вызову (никогда — по кадру).
 */
FORMA_API bool forma_font_set_size(FormaFont *font, float size);
/* Смена покрытия по маске FormaFontRangeMask с теми же гарантиями, что forma_font_set_size. */
FORMA_API bool forma_font_set_ranges(FormaFont *font, FormaFontRangeMask ranges);
/* Смена покрытия пользовательскими span'ами (копируются) с теми же гарантиями. */
FORMA_API bool forma_font_set_spans(FormaFont *font, const FormaFontRangeSpan *spans, size_t count);

/*
 * Описание font для пакетной загрузки. Покрытие выбирается первым
 * непустым полем: spans (span_count > 0), затем ranges ( != 0), затем
 * glyphs. Остальные поля формы forma_font_load_* не задействуются.
 */
typedef struct FormaFontDesc {
	const char *path;
	float size;
	FormaFontGlyphs glyphs;
	FormaFontRangeMask ranges;
	const FormaFontRangeSpan *spans;
	size_t span_count;
} FormaFontDesc;

/*
 * Пакетная загрузка: полный набор регистрируется и atlas перестраивается
 * один раз на весь пакет, а не на каждый font.
 *
 * Транзакционность: при ошибке (невалидный дескриптор, отказ build или
 * нехватка памяти) ни один font пакета не остаётся зарегистрированным,
 * previously загруженные fonts Window сохраняют действительные handles,
 * out_fonts не записывается. count == 0 - успешный no-op.
 */
FORMA_API bool forma_font_load_many(FormaWindow *window, const FormaFontDesc *descs, size_t count, FormaFont **out_fonts);

FORMA_EXTERN_C_END

#endif
