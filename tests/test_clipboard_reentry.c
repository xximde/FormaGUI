#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * API-52: повторный вход в clipboard API из provider-колбэка.
 *
 * Provider вызывается синхронно внутри forma_clipboard_set_data на Windows
 * (SDL WIN_SetClipboardData материализует текстовые MIME прямо в setter,
 * уже внутри OpenClipboard-региона). Повторный вход в clipboard API из
 * колбэка SDL не защищает: SDL_SetClipboardData освобождает mime-массив,
 * итерируемый внешним вызовом (UAF), SDL_GetClipboardData пере-вызывает
 * provider (бесконечная рекурсия). Защита Forma отклоняет все входы
 * clipboard API на время исполнения provider/cleanup колбэков
 * (FORMA_DIAG_REASON_GENERIC_FAILED, CAUSE_LIFECYCLE).
 *
 * Тест: колбэк проверяет отклонение всех восьми входов; вне колбэка API
 * работает штатно, cleanup провайдера вызывается ровно один раз на замену.
 * На бэкендах с ленивым provider (не Windows) синхронного вызова нет -
 * re-entry-проверки пропускаются.
 */

static int g_provider_calls;
static int g_cleanup_calls;

/* Результаты re-entry-проб внутри колбэка: -1 не пробовалось, 1 = вызов
 * отклонён (ожидаемо), 0 = вызов прошёл (дефект). */
static int g_reject_set_data = -1;
static int g_reject_clear_data = -1;
static int g_reject_get_data = -1;
static int g_reject_has_data = -1;
static int g_reject_set_text = -1;
static int g_reject_get_text = -1;
static int g_reject_has_text = -1;
static int g_reject_get_mime_types = -1;

static const char *const g_mimes[] = { "text/plain" };
static const char g_payload[] = "REENTRY";

static const void *forma_test_provider(void *userdata, const char *mime_type, size_t *size) {
	(void)userdata;
	(void)mime_type;
	g_provider_calls++;

	/* Повторный вход: все входы clipboard API отклоняются. */
	static const char *const reentry_mimes[] = { "text/x-reentry" };
	g_reject_set_data = forma_clipboard_set_data(forma_test_provider, NULL, NULL,
		reentry_mimes, 1) ? 0 : 1;
	g_reject_clear_data = forma_clipboard_clear_data() ? 0 : 1;
	size_t probe_size = 0;
	g_reject_get_data = forma_clipboard_get_data("text/plain", &probe_size) ? 0 : 1;
	g_reject_has_data = forma_clipboard_has_data("text/plain") ? 0 : 1;
	g_reject_set_text = forma_clipboard_set_text("nested") ? 0 : 1;
	char *text = forma_clipboard_get_text();
	g_reject_get_text = text ? 0 : 1;
	SDL_free(text);
	g_reject_has_text = forma_clipboard_has_text() ? 0 : 1;
	size_t mime_count = 0;
	g_reject_get_mime_types = forma_clipboard_get_mime_types(&mime_count) ? 0 : 1;

	*size = sizeof(g_payload) - 1;
	return g_payload;
}

static void forma_test_cleanup(void *userdata) {
	(void)userdata;
	g_cleanup_calls++;
}

/* 4. Cleanup-колбэк сам не может войти в clipboard API: cleanup-глубина
 * тоже гейтится (SDL_CancelClipboardData интерирует cleanup до
 * обнуления указателя - повторный вход ломает состояние SDL). */
static bool g_cleanup_probe_done;
static void forma_test_reentry_cleanup(void *userdata) {
	(void)userdata;
	g_cleanup_calls++;
	static const char *const reentry_mimes[] = { "text/x-reentry" };
	g_reject_clear_data = forma_clipboard_clear_data() ? 0 : 1;
	g_reject_set_data = forma_clipboard_set_data(forma_test_provider, forma_test_cleanup, "go",
		reentry_mimes, 1) ? 0 : 1;
	g_reject_set_text = forma_clipboard_set_text("from cleanup") ? 0 : 1;
	g_cleanup_probe_done = g_reject_clear_data == 1 && g_reject_set_data == 1 &&
		g_reject_set_text == 1;
}

static FormaWindow *test_window(void) {
	return forma_window_create(forma_window_config(
		.title = forma_string("clipboard reentry"), .width = 320, .height = 240
	));
}

static int all_rejects_recorded(void) {
	return g_reject_set_data == 1 && g_reject_clear_data == 1 &&
		g_reject_get_data == 1 && g_reject_has_data == 1 &&
		g_reject_set_text == 1 && g_reject_get_text == 1 &&
		g_reject_has_text == 1 && g_reject_get_mime_types == 1;
}

int forma_test_entry_test_clipboard_reentry(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = test_window();
	if (!window) { fprintf(stderr, "main: window create FAIL\n"); return 1; }

	/* 1. Публикация provider: колбэк исполняется синхронно внутри setter'а
	 * (Windows); re-entry-проверки выполнены в момент исполнения. */
	g_provider_calls = 0;
	g_cleanup_calls = 0;
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_cleanup, "go", g_mimes, 1)) {
		fprintf(stderr, "main: provider install FAIL\n");
		forma_window_destroy(window);
		return 1;
	}
	if (g_provider_calls >= 1 && !all_rejects_recorded()) {
		fprintf(stderr, "reentry rejects: set_data=%d clear=%d get_data=%d has_data=%d "
			"set_text=%d get_text=%d has_text=%d mimes=%d\n",
			g_reject_set_data, g_reject_clear_data, g_reject_get_data, g_reject_has_data,
			g_reject_set_text, g_reject_get_text, g_reject_has_text, g_reject_get_mime_types);
		forma_window_destroy(window);
		return 2;
	}

	/* Диагностика отклонения зафиксирована. */
	if (g_provider_calls >= 1) {
		FormaDiagError error;
		if (!forma_diag_error_last(&error)) { forma_window_destroy(window); return 3; }
		if (error.record.reason != FORMA_DIAG_REASON_GENERIC_FAILED ||
			error.record.value != FORMA_DIAG_CAUSE_LIFECYCLE) {
			forma_window_destroy(window);
			return 4;
		}
		forma_diag_error_clear();
	}

	/* 2. Вне колбэка API штатен: данные provider'а в буфере, замена
	 * вызывает cleanup предыдущего ровно один раз (D16-семантика). */
	if (!forma_clipboard_has_data("text/plain")) { forma_window_destroy(window); return 5; }
	size_t size = 0;
	const void *data = forma_clipboard_get_data("text/plain", &size);
	if (!data || size != sizeof(g_payload) - 1 || memcmp(data, g_payload, size) != 0) {
		forma_free((void *)data);
		forma_window_destroy(window);
		return 6;
	}
	forma_free((void *)data);

	if (!forma_clipboard_set_text("plain replacement")) { forma_window_destroy(window); return 7; }
	if (g_cleanup_calls != 1) { forma_window_destroy(window); return 8; }

	/* 3. Повторная публикация и явная очистка: cleanup провайдера ещё раз. */
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_cleanup, "go", g_mimes, 1)) {
		forma_window_destroy(window);
		return 9;
	}
	if (!forma_clipboard_clear_data()) { forma_window_destroy(window); return 10; }
	if (g_cleanup_calls != 2) { forma_window_destroy(window); return 11; }
	if (forma_clipboard_has_data("text/plain")) { forma_window_destroy(window); return 12; }

	/* 4. Cleanup-колбэк сам не может войти в clipboard API. */
	g_cleanup_calls = 0;
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_reentry_cleanup, "go", g_mimes, 1)) {
		forma_window_destroy(window);
		return 13;
	}
	if (!forma_clipboard_set_text("cleanup probe")) { forma_window_destroy(window); return 14; }
	if (!g_cleanup_probe_done) { forma_window_destroy(window); return 15; }
	if (g_cleanup_calls != 1) { forma_window_destroy(window); return 16; }

	forma_window_destroy(window);
	printf("test_clipboard_reentry: OK\n");
	return 0;
}
