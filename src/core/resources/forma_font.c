#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma_font.h>

#include "core/resources/forma_font_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#include "core/forma_internal.h"

static char *forma_font_copy_path(const char *path) {
	if (!path || !path[0]) return NULL;
	size_t length = strlen(path);
	if (length == SIZE_MAX) return NULL;
	char *copy = malloc(length + 1);
	if (!copy) return NULL;
	memcpy(copy, path, length + 1);
	return copy;
}

static void forma_font_register(FormaFont *font) {
	FormaWindow *window = font->window;
	font->owner_prev = NULL;
	font->owner_next = window->fonts_head;
	if (window->fonts_head) window->fonts_head->owner_prev = font;
	window->fonts_head = font;
}

static void forma_font_unregister(FormaFont *font) {
	FormaWindow *window = font->window;
	if (font->owner_prev) font->owner_prev->owner_next = font->owner_next;
	else window->fonts_head = font->owner_next;
	if (font->owner_next) font->owner_next->owner_prev = font->owner_prev;
	font->owner_prev = NULL;
	font->owner_next = NULL;
}

static size_t forma_font_count(const FormaWindow *window) {
	size_t count = 0;
	for (const FormaFont *font = window->fonts_head; font; font = font->owner_next) count++;
	return count;
}

bool forma_font_rebuild_window(FormaWindow *window) {
	if (!window || !window->platform || window->destroy_pending || forma_window_is_rendering(window)) return false;
	size_t count = forma_font_count(window);
	if (!count) return forma_platform_fonts_rebuild(window->platform, NULL, NULL, 0);
	if (count > SIZE_MAX / sizeof(FormaPlatformFontConfig) || count > SIZE_MAX / sizeof(FormaPlatformFont *)) return false;
	FormaPlatformFontConfig *configs = calloc(count, sizeof(*configs));
	FormaPlatformFont **handles = calloc(count, sizeof(*handles));
	if (!configs || !handles) { free(handles); free(configs); return false; }
	size_t index = 0;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		configs[index].path = font->path;
		configs[index].size = font->size;
		configs[index].glyphs = font->glyphs;
		index++;
	}
	bool result = forma_platform_fonts_rebuild(window->platform, configs, handles, count);
	if (result) {
		index = 0;
		for (FormaFont *font = window->fonts_head; font; font = font->owner_next) font->platform = handles[index++];
	}
	free(handles);
	free(configs);
	return result;
}

/* P11: выделяет и регистрирует logical font без перестроения atlas. */
static FormaFont *forma_font_stage(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs) {
	if (glyphs != FORMA_FONT_GLYPHS_TEXT && glyphs != FORMA_FONT_GLYPHS_ICONS) return NULL;
	if (!window || !window->platform || window->destroy_pending || forma_window_is_rendering(window) || !path || !path[0] || !isfinite(size) || size <= 0.0f) return NULL;
	FormaFont *font = calloc(1, sizeof(*font));
	if (!font) return NULL;
	font->path = forma_font_copy_path(path);
	if (!font->path) { free(font); return NULL; }
	font->window = window;
	font->size = size;
	font->glyphs = glyphs;
	forma_font_register(font);
	return font;
}

/* P11: снимает регистрацию staged font при откате. */
static void forma_font_unstage(FormaFont *font) {
	forma_font_unregister(font);
	free(font->path);
	free(font);
}

FormaFont *forma_font_load_glyphs(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs) {
	FORMA_THREAD_REJECT(NULL);
	FormaFont *font = forma_font_stage(window, path, size, glyphs);
	if (!font) return NULL;
	if (!forma_font_rebuild_window(window)) {
		forma_font_unstage(font);
		return NULL;
	}
	return font;
}

bool forma_font_load_many(FormaWindow *window, const FormaFontDesc *descs, size_t count, FormaFont **out_fonts) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending || forma_window_is_rendering(window)) return false;
	if (!count) return true;
	if (!descs || !out_fonts || count > SIZE_MAX / sizeof(FormaFont *)) return false;
	FormaFont **staged = calloc(count, sizeof(*staged));
	if (!staged) return false;
	size_t done = 0;
	for (; done < count; done++) {
		staged[done] = forma_font_stage(window, descs[done].path, descs[done].size, descs[done].glyphs);
		if (!staged[done]) break;
	}
	if (done < count || !forma_font_rebuild_window(window)) {
		while (done) forma_font_unstage(staged[--done]);
		free(staged);
		return false;
	}
	for (size_t i = 0; i < count; i++) out_fonts[i] = staged[i];
	free(staged);
	return true;
}

FormaFont *forma_font_load(FormaWindow *window, const char *path, float size) {
	FORMA_THREAD_REJECT(NULL);
	return forma_font_load_glyphs(window, path, size, FORMA_FONT_GLYPHS_TEXT);
}

bool forma_font_destroy(FormaFont *font) {
	FORMA_THREAD_REJECT(false);
	if (!font || !font->window) return false;
	FormaWindow *window = font->window;
	if (!window->platform || window->destroy_pending || forma_window_is_rendering(window)) return false;
	FormaFont *prev = font->owner_prev;
	FormaFont *next = font->owner_next;
	forma_font_unregister(font);
	if (!forma_font_rebuild_window(window)) {
		font->owner_prev = prev;
		font->owner_next = next;
		if (prev) prev->owner_next = font;
		else window->fonts_head = font;
		if (next) next->owner_prev = font;
		return false;
	}
	if (window->font == font) window->font = NULL;
	for (FormaWidget *widget = window->widgets_head; widget; widget = widget->owner_next) {
		if (widget->font == font) widget->font = NULL;
	}
	free(font->path);
	free(font);
	return true;
}

void forma_font_destroy_all(FormaWindow *window) {
	if (!window) return;
	FormaFont *font = window->fonts_head;
	while (font) {
		FormaFont *next = font->owner_next;
		free(font->path);
		free(font);
		font = next;
	}
	window->fonts_head = NULL;
	window->font = NULL;
}
