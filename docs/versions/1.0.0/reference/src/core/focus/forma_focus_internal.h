#ifndef FORMA_FOCUS_INTERNAL_H
#define FORMA_FOCUS_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "core/object/forma_object_internal.h"

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

/*
 * Focus manager окна (0.9.1 §4). Единственный keyboard-фокус на окно.
 *
 * Никаких указателей на виджеты между кадрами: только identity
 * (FormaObjectId) и порядок Tab-обхода, собранный на traversal текущего
 * кадра. Каждая операция (validate, advance, get) валидирует id поиском по
 * дереву в момент вызова - detached/hidden/pending-delete/удалённый виджет
 * молча перестаёт быть фокусом, указателей на освобождённую память нет.
 *
 * focus_id - текущий фокус (0 = нет). edit_focus_id - виджет Input, чей
 * native edit был NK_EDIT_ACTIVE в traversal кадра (записывает forma_input);
 * edit_focus_prev - значение прошлого кадра: расхождение с текущим означает
 * клик в Input -> click-to-focus adoption в начале dispatch. Отдельный
 * adoption на MOUSE_DOWN не делается сознательно: клик по кнопке не должен
 * перехватывать фокус у Input и спорить с programmatic set_focus.
 *
 * order - pre-order порядок focusable+enabled виджетов traversal кадра N-1;
 * копится в forma_widget_visit_enter без второго обхода дерева. Кадр
 * навигации (Tab) валидирует каждый шаг по дереву. order_oom - рост массива
 * упал: порядок неполный, Tab-навигация отключается до успешного кадра.
 */
typedef struct FormaFocusManager {
	FormaObjectId focus_id;
	FormaObjectId edit_focus_id;
	FormaObjectId edit_focus_prev;
	FormaObjectId *order;
	size_t order_count;
	size_t order_capacity;
	bool order_oom;
} FormaFocusManager;

void forma_focus_init(FormaFocusManager *focus);
void forma_focus_cleanup(FormaFocusManager *focus);

/* Сброс порядка кадра: после dispatch, до traversal. */
void forma_focus_reset_frame(FormaWindow *window);

/* Начало dispatch: click-to-focus adoption по edit-активности прошлого
 * кадра, затем валидация текущего фокуса (жив, видим, focusable, enabled). */
void forma_focus_begin_dispatch(FormaWindow *window);

/* Append в pre-order focus-порядок traversal; OOM роста включает order_oom. */
void forma_focus_order_append(FormaWindow *window, FormaObjectId id);

bool forma_focus_is_focused(const FormaWindow *window, FormaObjectId id);
void forma_focus_set(FormaWindow *window, FormaObjectId id);
void forma_focus_clear(FormaWindow *window, FormaObjectId id);
/* Tab-навигация по порядку кадра: вперёд/назад с wrap, шаги валидируются
 * по дереву (неживые кандидаты пропускаются). */
void forma_focus_advance(FormaWindow *window, bool backward);

/* Interplay с forma_input: запись edit-активности traversal кадра. */
void forma_focus_edit_record(FormaWindow *window, FormaObjectId id);
void forma_focus_edit_release(FormaWindow *window, FormaObjectId id);

void forma_focus_on_widget_destroy(FormaWindow *window, FormaObjectId id);

/* Focused виджет, разрешённый по дереву в момент вызова; NULL - фокуса нет. */
FormaWidget *forma_focus_get_widget(FormaWindow *window);

/* Focused виджет с полной валидацией кандидата (жив, видим, focusable,
 * enabled); NULL - активировать некого. */
FormaWidget *forma_focus_get_active_candidate(FormaWindow *window);

/* Тестовый хук аллокатора роста массива порядка (инъекция OOM); NULL - realloc. */
extern void *(*forma_focus_order_alloc_hook)(void *ptr, size_t size);

#endif
