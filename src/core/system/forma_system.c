#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "core/forma_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "platform/platform.h"

/*
 * Публичные обёртки системного окружения и буфера обмена (forma_system.h,
 * forma_clipboard.h). Гейт потока-владельца: SDL требует main thread для
 * clipboard/OpenURL. Исключения (API-53): forma_app_dir и forma_user_dir -
 * чистые env-запросы, SDL кэширует base path и user folders под внутренней
 * блокировкой (any-thread); forma_pref_dir остаётся под гейтом как
 * выделяющая память API с owner-дисциплиной остального UI, forma_free() -
 * SDL_free потокобезопасен, гейт не нужен.
 */

FORMA_API const char *forma_app_dir(void) {
	return forma_platform_app_dir();
}

FORMA_API char *forma_pref_dir(const char *org, const char *app) {
	FORMA_THREAD_REJECT(NULL);
	if (!org || !org[0] || !app || !app[0]) return NULL;
	return forma_platform_pref_dir(org, app);
}

FORMA_API const char *forma_user_dir(FormaUserFolder folder) {
	if (folder < FORMA_USER_FOLDER_HOME || folder > FORMA_USER_FOLDER_VIDEOS) return NULL;
	return forma_platform_user_folder(folder);
}

FORMA_API bool forma_open_url(const char *url) {
	FORMA_THREAD_REJECT(false);
	if (!url || !url[0]) return false;
	return forma_platform_open_url(url);
}

FORMA_API void forma_free(void *memory) { forma_platform_free(memory); }

/*
 * API-52: provider-колбэк данных исполняется синхронно внутри setter'а
 * (Windows, текстовые MIME) либо лениво из pump'а; cleanup - при замене,
 * очистке и shutdown'е видео-подсистемы SDL. Повторный вход в clipboard
 * API из этих колбэков SDL не защищает: SDL_SetClipboardData освобождает
 * mime-массив, итерируемый внешним вызовом (UAF), SDL_GetClipboardData
 * пере-вызывает provider (бесконечная рекурсия), SDL_CancelClipboardData
 * интерирует cleanup до обнуления указателя (повторный вход в cleanup).
 * Фреймворк оборачивает provider в trampoline: на время пользовательского
 * колбэка поднимается глубина, и входы clipboard API отклоняются с
 * диагностикой. Публичные сигнатуры и синхронная семантика колбэков не
 * меняются: колбэк по-прежнему вызывается тем же способом и в том же
 * потоке, cleanup получает исходный userdata.
 */
typedef struct {
	FormaClipboardDataCallback callback;
	FormaClipboardCleanupCallback cleanup;
	void *userdata;
} FormaClipboardProviderCtx;

static int g_clipboard_provider_depth;
static int g_clipboard_cleanup_depth;

static bool forma_clipboard_reentry_reject(void) {
	if (!g_clipboard_provider_depth && !g_clipboard_cleanup_depth) return false;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RESOURCE,
		FORMA_DIAG_REASON_GENERIC_FAILED, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
	return true;
}

static const void *forma_clipboard_provider_trampoline(void *userdata, const char *mime_type, size_t *size) {
	FormaClipboardProviderCtx *ctx = userdata;
	g_clipboard_provider_depth++;
	const void *data = ctx->callback(ctx->userdata, mime_type, size);
	g_clipboard_provider_depth--;
	return data;
}

static void forma_clipboard_cleanup_trampoline(void *userdata) {
	FormaClipboardProviderCtx *ctx = userdata;
	FormaClipboardCleanupCallback cleanup = ctx->cleanup;
	void *user = ctx->userdata;
	ctx->cleanup = NULL;
	if (cleanup) {
		g_clipboard_cleanup_depth++;
		cleanup(user);
		g_clipboard_cleanup_depth--;
	}
	free(ctx);
}

FORMA_API bool forma_clipboard_set_text(const char *text) {
	FORMA_THREAD_REJECT(false);
	if (forma_clipboard_reentry_reject()) return false;
	if (!text) return false;
	return forma_platform_clipboard_set_text(text);
}

FORMA_API char *forma_clipboard_get_text(void) {
	FORMA_THREAD_REJECT(NULL);
	if (forma_clipboard_reentry_reject()) return NULL;
	return forma_platform_clipboard_get_text();
}

FORMA_API bool forma_clipboard_has_text(void) {
	FORMA_THREAD_REJECT(false);
	if (forma_clipboard_reentry_reject()) return false;
	return forma_platform_clipboard_has_text();
}

FORMA_API bool forma_clipboard_set_data(FormaClipboardDataCallback callback,
	FormaClipboardCleanupCallback cleanup, void *userdata,
	const char *const *mime_types, size_t mime_type_count) {
	FORMA_THREAD_REJECT(false);
	if (forma_clipboard_reentry_reject()) return false;
	if (!callback || !cleanup || !mime_types || !mime_type_count) return false;
	for (size_t i = 0; i < mime_type_count; i++)
		if (!mime_types[i] || !mime_types[i][0]) return false;
	FormaClipboardProviderCtx *ctx = malloc(sizeof(*ctx));
	if (!ctx) return false;
	ctx->callback = callback;
	ctx->cleanup = cleanup;
	ctx->userdata = userdata;
	if (!forma_platform_clipboard_set_data(forma_clipboard_provider_trampoline,
		forma_clipboard_cleanup_trampoline, ctx, mime_types, mime_type_count)) {
		free(ctx);
		return false;
	}
	return true;
}

FORMA_API bool forma_clipboard_clear_data(void) {
	FORMA_THREAD_REJECT(false);
	if (forma_clipboard_reentry_reject()) return false;
	return forma_platform_clipboard_clear_data();
}

FORMA_API void *forma_clipboard_get_data(const char *mime_type, size_t *size) {
	FORMA_THREAD_REJECT(NULL);
	if (forma_clipboard_reentry_reject()) return NULL;
	if (!mime_type || !mime_type[0] || !size) return NULL;
	return forma_platform_clipboard_get_data(mime_type, size);
}

FORMA_API bool forma_clipboard_has_data(const char *mime_type) {
	FORMA_THREAD_REJECT(false);
	if (forma_clipboard_reentry_reject()) return false;
	if (!mime_type || !mime_type[0]) return false;
	return forma_platform_clipboard_has_data(mime_type);
}

FORMA_API char **forma_clipboard_get_mime_types(size_t *count) {
	FORMA_THREAD_REJECT(NULL);
	if (forma_clipboard_reentry_reject()) return NULL;
	return forma_platform_clipboard_get_mime_types(count);
}
