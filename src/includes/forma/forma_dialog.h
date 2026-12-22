#ifndef FORMA_DIALOG_H
#define FORMA_DIALOG_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;

/*
 * Асинхронные нативные диалоги выбора файла/каталога (SDL3).
 *
 * forma_window_show_file_dialog() запускает диалог и немедленно возвращается;
 * результат доставляется callback'ом позже, в UI-потоке (в начале очереди
 * задач следующего forma_window_render, как forma_window_post). Диалог
 * переживает скрытие окна (forma_window_hide).
 *
 * Lifetime: уничтожение окна до завершения диалога безопасно - пользовательский
 * callback после destroy не вызывается, ресурсы освобождаются автоматически.
 * Строки конфигурации копируются при вызове: config может быть разрушен сразу
 * после возврата.
 */

typedef enum {
	FORMA_FILE_DIALOG_OPEN = 0,      /* выбор существующего файла */
	FORMA_FILE_DIALOG_SAVE,          /* выбор имени для сохранения */
	FORMA_FILE_DIALOG_OPEN_FOLDER    /* выбор каталога */
} FormaFileDialogKind;

/* Фильтр типов файлов: name - отображаемое имя, pattern - список расширений
 * через ';' (например "png;jpg"). Для OPEN_FOLDER игнорируется. */
typedef struct FormaFileDialogFilter {
	const char *name;
	const char *pattern;
} FormaFileDialogFilter;

/*
 * Результат диалога. files == NULL - ошибка диалога; files[0] == NULL -
 * пользователь отменил; иначе - выбранные пути (UTF-8, NULL-терминированный
 * массив, один путь на элемент). Указатели валидны только внутри callback -
 * копируйте нужные строки. callback вызывается ровно один раз.
 */
typedef void (*FormaFileDialogCallbackFn)(const char *const *files, void *userdata);

/*
 * Конфигурация диалога. Строки копируются функцией; unset-строки означают
 * значения платформы по умолчанию, forma_string(NULL) — явную пустую строку.
 *
 * filters требует заполненные name и pattern (непустые); filter_count
 * игнорируется при filters == NULL. many — разрешить выбор нескольких
 * элементов (не на всех платформах); unset — false.
 */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_file_dialog_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaFileDialogKind kind;
	FormaString title;
	FormaString accept;
	FormaString cancel;
	FormaString location;
	const FormaFileDialogFilter *filters;
	size_t filter_count;
	FormaBool many;
	FormaFileDialogCallbackFn callback;
	void *userdata;
} FormaFileDialogConfig;

#ifdef __cplusplus
#define forma_file_dialog_config(...) (&static_cast<const FormaFileDialogConfig&>(FormaFileDialogConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaFileDialogConfig.forma_reserved): пустой
 * вызов forma_file_dialog_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_file_dialog_config(...) (&(FormaFileDialogConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Запускает нативный диалог выбора файла/каталога для Window.
 *
 * Возвращает true, если диалог запущен (результат придёт в callback,
 * включая платформенный отказ - files == NULL); false - немедленный отказ:
 * NULL window/config/callback, неизвестный kind, пустые name/pattern
 * фильтров, окно уничтожается, OOM (callback не вызывается).
 *
 * Поток: только поток-владелец runtime. Во время render/callback открытие
 * диалога разрешено (результат придёт в последующем кадре).
 */
FORMA_API bool forma_window_show_file_dialog(FormaWindow *window, const FormaFileDialogConfig *config);

FORMA_EXTERN_C_END

#endif
