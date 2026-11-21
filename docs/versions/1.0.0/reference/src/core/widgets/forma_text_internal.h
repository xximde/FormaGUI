#ifndef FORMA_TEXT_INTERNAL_H
#define FORMA_TEXT_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct nk_user_font;

/* P07: тестовый хук выделения ellipsis-буфера label/button (NULL — realloc). */
extern void *(*forma_text_ellipsis_alloc_hook)(void *ptr, size_t size);

bool forma_text_ellipsize(const struct nk_user_font *font, const char *text, float available_width, char *buffer, size_t capacity);

/* «…» занимает 3 байта в UTF-8, плюс терминирующий NUL. */
#define FORMA_TEXT_ELLIPSIS_EXTRA 4

/* 0 означает «строка слишком длинная», а не «пустой буфер». */
static inline size_t forma_text_ellipsis_capacity(const char *text) {
	size_t length = strlen(text);
	if (length > SIZE_MAX - FORMA_TEXT_ELLIPSIS_EXTRA) return 0;
	return length + FORMA_TEXT_ELLIPSIS_EXTRA;
}

#endif