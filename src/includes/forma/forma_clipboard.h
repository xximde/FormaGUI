#ifndef FORMA_CLIPBOARD_H
#define FORMA_CLIPBOARD_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

/*
 * Системный буфер обмена (SDL3): текст UTF-8 и данные произвольного типа
 * по MIME-типу.
 *
 * Потоковая модель: SDL требует main thread; все функции требуют активного
 * runtime FormaGUI и вызываются из потока-владельца.
 *
 * Буферы, возвращённые функций чтения, освобождаются forma_free()
 * (forma/system.h).
 */

/* Записывает UTF-8 текст в буфер обмена; NULL - отказ, пустая строка
 * эквивалентна очистке текста. */
FORMA_API bool forma_clipboard_set_text(const char *text);

/*
 * Читает UTF-8 текст из буфера обмена. Пустая строка - буфер пуст либо
 * отказ (различить можно через forma_clipboard_has_text()).
 * Результат освобождается forma_free().
 */
FORMA_API char *forma_clipboard_get_text(void);

/* true - буфер обмена содержит непустой текст. */
FORMA_API bool forma_clipboard_has_text(void);

/*
 * Отдаёт данные произвольного MIME-типа по запросу получателя (SDL-модель):
 * сами данные не копируются платформой при записи. Callback вызывается в
 * потоке-владельце; момент вызова контрактом не фиксирован. Платформа может
 * вызвать callback лениво в произвольный момент pump'а событий (в том числе
 * внутри forma_window_render) либо синхронно во время подготовки данных -
 * до возврата forma_clipboard_set_data()/forma_clipboard_clear_data()
 * (Windows backend SDL вызывает callback прямо из setter для текстовых
 * MIME-типов). Callback возвращает указатель на данные и записывает размер
 * в *size. Возвращённый буфер должен оставаться действительным до вызова
 * cleanup - читателю данные копирует SDL, освобождать буфер в callback
 * нельзя.
 *
 * Callback не должен уничтожать Window или runtime: вызов возможен вне
 * render/task scope FormaGUI, и SDL продолжает работу с платформенным
 * состоянием после возврата callback.
 *
 * callback с mime_type == NULL означает очистку буфера обмена (по ней
 * буфер можно освободить); cleanup вызывается при очистке или замене данных,
 * включая завершение runtime.
 *
 * Активен один набор данных: повторный forma_clipboard_set_data или
 * forma_clipboard_clear_data заменяет предыдущий (cleanup предыдущего
 * вызывается). callback/cleanup/mime_types не копируются - набор должен
 * оставаться действительным до cleanup.
 *
 * Возвращает true при успешной публикации; false - отказ (NULL callback,
 * пустой список mime_types, платформа не поддерживает).
 */
typedef const void *(*FormaClipboardDataCallback)(void *userdata, const char *mime_type, size_t *size);
typedef void (*FormaClipboardCleanupCallback)(void *userdata);
FORMA_API bool forma_clipboard_set_data(FormaClipboardDataCallback callback,
	FormaClipboardCleanupCallback cleanup, void *userdata,
	const char *const *mime_types, size_t mime_type_count);

/* Снимает публикацию данных собственного приложения с буфера обмена.
 * Текст, записанный forma_clipboard_set_text, снимается той же функцией. */
FORMA_API bool forma_clipboard_clear_data(void);

/*
 * Читает данные mime-типа; размер записывается в *size (для текстовых
 * данных терминатор не включён в size, но данные завершены NUL).
 * Результат освобождается forma_free(). NULL - mime-типа нет либо отказ.
 */
FORMA_API void *forma_clipboard_get_data(const char *mime_type, size_t *size);

/* true - буфер обмена содержит данные mime-типа. */
FORMA_API bool forma_clipboard_has_data(const char *mime_type);

/*
 * Список MIME-типов, доступных в буфере обмена, завершается NULL-элементом;
 * число без терминатора записывается в *count (count может быть NULL).
 * Результат - одна аллокация (массив и строки в одном блоке), освобождается
 * одним forma_free(). NULL - буфер пуст либо отказ.
 */
FORMA_API char **forma_clipboard_get_mime_types(size_t *count);

FORMA_EXTERN_C_END

#endif
