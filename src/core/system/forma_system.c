#include <stdbool.h>
#include <stddef.h>

#include "core/forma_internal.h"
#include "platform/platform.h"

/*
 * Публичные обёртки системного окружения и буфера обмена (forma_system.h,
 * forma_clipboard.h). Гейт потока-владельца: SDL требует main thread для
 * clipboard/OpenURL, единая дисциплина распространена на все функции,
 * включая пути (GetBasePath/GetUserFolder any-thread в SDL - ограничение
 * строже контракта платформы, а не наоборот). forma_free() - единственное
 * исключение: SDL_free потокобезопасен, гейт не нужен.
 */

FORMA_API const char *forma_app_dir(void) {
	FORMA_THREAD_REJECT(NULL);
	return forma_platform_app_dir();
}

FORMA_API char *forma_pref_dir(const char *org, const char *app) {
	FORMA_THREAD_REJECT(NULL);
	if (!org || !org[0] || !app || !app[0]) return NULL;
	return forma_platform_pref_dir(org, app);
}

FORMA_API const char *forma_user_dir(FormaUserFolder folder) {
	FORMA_THREAD_REJECT(NULL);
	if (folder < FORMA_USER_FOLDER_HOME || folder > FORMA_USER_FOLDER_VIDEOS) return NULL;
	return forma_platform_user_folder(folder);
}

FORMA_API bool forma_open_url(const char *url) {
	FORMA_THREAD_REJECT(false);
	if (!url || !url[0]) return false;
	return forma_platform_open_url(url);
}

FORMA_API void forma_free(void *memory) { forma_platform_free(memory); }

FORMA_API bool forma_clipboard_set_text(const char *text) {
	FORMA_THREAD_REJECT(false);
	if (!text) return false;
	return forma_platform_clipboard_set_text(text);
}

FORMA_API char *forma_clipboard_get_text(void) {
	FORMA_THREAD_REJECT(NULL);
	return forma_platform_clipboard_get_text();
}

FORMA_API bool forma_clipboard_has_text(void) {
	FORMA_THREAD_REJECT(false);
	return forma_platform_clipboard_has_text();
}

FORMA_API bool forma_clipboard_set_data(FormaClipboardDataCallback callback,
	FormaClipboardCleanupCallback cleanup, void *userdata,
	const char *const *mime_types, size_t mime_type_count) {
	FORMA_THREAD_REJECT(false);
	if (!callback || !cleanup || !mime_types || !mime_type_count) return false;
	for (size_t i = 0; i < mime_type_count; i++)
		if (!mime_types[i] || !mime_types[i][0]) return false;
	return forma_platform_clipboard_set_data(callback, cleanup, userdata, mime_types, mime_type_count);
}

FORMA_API bool forma_clipboard_clear_data(void) {
	FORMA_THREAD_REJECT(false);
	return forma_platform_clipboard_clear_data();
}

FORMA_API void *forma_clipboard_get_data(const char *mime_type, size_t *size) {
	FORMA_THREAD_REJECT(NULL);
	if (!mime_type || !mime_type[0] || !size) return NULL;
	return forma_platform_clipboard_get_data(mime_type, size);
}

FORMA_API bool forma_clipboard_has_data(const char *mime_type) {
	FORMA_THREAD_REJECT(false);
	if (!mime_type || !mime_type[0]) return false;
	return forma_platform_clipboard_has_data(mime_type);
}

FORMA_API char **forma_clipboard_get_mime_types(size_t *count) {
	FORMA_THREAD_REJECT(NULL);
	return forma_platform_clipboard_get_mime_types(count);
}
