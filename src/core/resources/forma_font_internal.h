#ifndef FORMA_FONT_INTERNAL_H
#define FORMA_FONT_INTERNAL_H

#include <stdbool.h>

#include <forma/forma_font.h>

typedef struct FormaWindow FormaWindow;
typedef struct FormaFont FormaFont;
typedef struct FormaPlatformFont FormaPlatformFont;

/*
 * Logical font resource FormaGUI.
 *
 * path, size и glyphs являются стабильным backend-independent описанием font.
 * platform указывает на handle текущего поколения platform font atlas.
 *
 * owner_prev/owner_next образуют intrusive ownership list Window.
 */
struct FormaFont {
	FormaWindow *window;

	char *path;
	float size;
	FormaFontGlyphs glyphs;

	FormaPlatformFont *platform;

	FormaFont *owner_prev;
	FormaFont *owner_next;
};

/*
 * Перестраивает platform font atlas из полного набора fonts Window и
 * обновляет platform handles каждого FormaFont.
 *
 * Во время render rebuild запрещён: текущий command buffer может содержать
 * ссылки на handles активного поколения atlas.
 */
bool forma_font_rebuild_window(FormaWindow *window);

/*
 * Уничтожает все logical fonts Window.
 *
 * Вызывается только из Window destruction после уничтожения widgets и до
 * destruction platform Window.
 */
void forma_font_destroy_all(FormaWindow *window);

#endif