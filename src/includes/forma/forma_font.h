#ifndef FORMA_FONT_H
#define FORMA_FONT_H

#include <stddef.h>
#include <stdbool.h>
#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaFont FormaFont;

/*
 * Набор глифов, запекаемых в atlas для конкретного font.
 * TEXT-набор не включает icon ranges: текстовый font не платит за них.
 * ICONS включает текстовые диапазоны плюс диапазоны icon-font.
 */
typedef enum FormaFontGlyphs {
	FORMA_FONT_GLYPHS_TEXT = 0,
	FORMA_FONT_GLYPHS_ICONS = 1
} FormaFontGlyphs;

/* Font принадлежит Window. size задаётся в логических GUI pixels. */
/* Эквивалентно forma_font_load_glyphs(..., FORMA_FONT_GLYPHS_TEXT). */
FORMA_API FormaFont *forma_font_load(FormaWindow *window, const char *path, float size);
/* Load с явным выбором glyph-набора. Возвращает NULL при ошибке. */
FORMA_API FormaFont *forma_font_load_glyphs(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs);
/* Удаляет font и пересобирает atlas. При ошибке font остаётся действительным. */
FORMA_API bool forma_font_destroy(FormaFont *font);

/*
 * Описание font для пакетной загрузки. Семантика полей совпадает с
 * forma_font_load_glyphs.
 */
typedef struct FormaFontDesc {
	const char *path;
	float size;
	FormaFontGlyphs glyphs;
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
