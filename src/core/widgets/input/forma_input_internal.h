#ifndef FORMA_INPUT_INTERNAL_H
#define FORMA_INPUT_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <forma/forma_input.h>
#include <forma/forma_widget.h>

#include "core/widgets/forma_widget_internal.h"

typedef struct {
	FormaWidget widget;
	char *text;
	char *placeholder;
	char *snapshot;
	int length;
	int rune_count;      /* P08: кэш руна-длины для hint редактора (валиден вне активного кадра) */
	size_t capacity;
	size_t max_length;   /* 0 = unlimited (FORMA_INPUT_UNLIMITED_MAX_LENGTH) */
	FormaColor hover_background;
	FormaColor focus_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor border_color;
	FormaColor cursor_color;
	FormaColor selection_color;
	FormaColor selected_text_color;
	float border_width;
	FormaPadding padding;
	float cursor_width;
	FormaInputCaret caret;
	bool read_only;
	bool select_all_on_focus;
	bool multiline;
	FormaInputFilter filter;
	FormaInputChangeFn on_change;
	void *on_change_userdata;
	FormaInputSubmitFn on_submit;
	void *on_submit_userdata;
} FormaInput;

/* Хук fault-injection тестов: подменяет malloc аллокаций Input
 * (forma_input_copy_text и рост буферов text/snapshot в forma_input_set).
 * NULL означает штатный malloc. */
extern void *(*forma_input_alloc_hook)(size_t size);

#endif
