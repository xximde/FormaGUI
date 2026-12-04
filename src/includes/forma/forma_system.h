#ifndef FORMA_SYSTEM_H
#define FORMA_SYSTEM_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

/*
 * Платформенные обёртки системного окружения (SDL3). Строки путей - UTF-8.
 *
 * Потоковая модель: функции требуют активного runtime FormaGUI и
 * вызываются из потока-владельца (тот же гейт, что у остального UI API),
 * кроме forma_app_dir/forma_user_dir (чистые env-запросы: безопасны из
 * любого потока, кэш путей в SDL защищён) и forma_free() (потокобезопасна
 * и вызывается из любого потока).
 */

/*
 * Каталог, из которого запущено приложение (абсолютный путь, UTF-8,
 * заканчивается разделителем каталогов). На macOS - каталог Resources
 * внутри .app bundle.
 *
 * Указатель принадлежит платформе, освобождать не требуется и запрещено;
 * действителен всё время работы процесса. NULL - платформа не смогла
 * определить путь. Потокобезопасен: вызывается из любого потока (API-53).
 */
FORMA_API const char *forma_app_dir(void);

/*
 * Каталог настроек приложения: уникальный для пользователя и пары
 * (org, app), создаётся при необходимости. Windows: %APPDATA%\<org>\<app>;
 * Linux: ~/.local/share/<app> (XDG).
 *
 * Возвращает строку, освобождаемую forma_free(); NULL - отказ (NULL/пустые
 * org или app, нехватка памяти, платформа не поддерживает).
 */
FORMA_API char *forma_pref_dir(const char *org, const char *app);

/*
 * Стандартные каталоги пользователя. Не на каждой платформе есть все
 * каталоги: неподдерживаемый - NULL.
 */
typedef enum {
	FORMA_USER_FOLDER_HOME = 0,
	FORMA_USER_FOLDER_DESKTOP,
	FORMA_USER_FOLDER_DOCUMENTS,
	FORMA_USER_FOLDER_DOWNLOADS,
	FORMA_USER_FOLDER_MUSIC,
	FORMA_USER_FOLDER_PICTURES,
	FORMA_USER_FOLDER_PUBLIC_SHARE,
	FORMA_USER_FOLDER_SCREENSHOTS,
	FORMA_USER_FOLDER_TEMPLATES,
	FORMA_USER_FOLDER_VIDEOS
} FormaUserFolder;

/*
 * Абсолютный путь к стандартному каталогу пользователя (UTF-8, заканчивается
 * разделителем каталогов). Указатель принадлежит платформе, освобождать не
 * требуется и запрещено; действителен всё время работы процесса.
 * NULL - каталог недоступен на платформе либо отказ. Потокобезопасен:
 * вызывается из любого потока (API-53).
 */
FORMA_API const char *forma_user_dir(FormaUserFolder folder);

/*
 * Открывает URL/URI системным обработчиком (браузер для http(s), файловый
 * менеджер для file:// и каталогов). Успех означает запуск обработчика,
 * но не факт загрузки. URL передаётся платформе как есть; формат - UTF-8.
 *
 * Возвращает true при запуске; false - NULL/пустой URL либо платформа не
 * поддерживает.
 */
FORMA_API bool forma_open_url(const char *url);

/*
 * Освобождает буферы, возвращённые FormaGUI как caller-owned
 * (forma_pref_dir, forma_clipboard_get_text, forma_clipboard_get_data,
 * forma_clipboard_get_mime_types). Потокобезопасна.
 *
 * Передача указателя, который не был возвращён FormaGUI для освобождения,
 * не определена. NULL безопасен (no-op).
 */
FORMA_API void forma_free(void *memory);

FORMA_EXTERN_C_END

#endif
