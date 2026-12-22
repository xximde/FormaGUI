#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

/*
 * forma_system (app/pref/user dir, open URL) и forma_clipboard (текст,
 * произвольные MIME-данные, провайдер-модель).
 *
 * Все функции требуют активного runtime (поток-владелец): окно создаётся
 * в main. Чужой поток получает безопасный отказ (thread guard).
 *
 * Буфер обмена - системный ресурс: тест возвращает исходное состояние
 * (clear в конце), чтение чужого буфера не выполняется.
 */

static FormaWindow *g_window;

static int test_system_dirs(void) {
	const char *app = forma_app_dir();
	if (!app || !app[0]) return 1;

	char *pref = forma_pref_dir("FormaGUI", "tests");
	if (!pref || !pref[0]) return 2;
	forma_free(pref);

	if (forma_pref_dir(NULL, "app") != NULL) return 3;
	if (forma_pref_dir("org", "") != NULL) return 4;
	if (forma_pref_dir("", "app") != NULL) return 5;

	const char *home = forma_user_dir(FORMA_USER_FOLDER_HOME);
	if (!home || !home[0]) return 6;
	const char *documents = forma_user_dir(FORMA_USER_FOLDER_DOCUMENTS);
	if (!documents || !documents[0]) return 7;
	if (forma_user_dir((FormaUserFolder)99) != NULL) return 8;

	forma_free(NULL);
	return 0;
}

static int test_open_url_invalid(void) {
	/* Реальные URL не открываются (тест не должен запускать браузер). */
	if (forma_open_url(NULL)) return 1;
	if (forma_open_url("")) return 2;
	return 0;
}

static int test_clipboard_text(void) {
	if (forma_clipboard_set_text(NULL)) return 1;
	if (!forma_clipboard_set_text("hello clipboard")) return 2;
	if (!forma_clipboard_has_text()) return 3;
	char *text = forma_clipboard_get_text();
	if (!text || strcmp(text, "hello clipboard") != 0) { forma_free(text); return 4; }
	forma_free(text);

	/* Пустая строка эквивалентна очистке текста. */
	if (!forma_clipboard_set_text("")) return 5;
	if (forma_clipboard_has_text()) return 6;
	return 0;
}

static int test_clipboard_mime_data(void) {
	if (!forma_clipboard_set_text("mime-data")) return 1;

	size_t count = 0;
	char **mimes = forma_clipboard_get_mime_types(&count);
	if (!mimes || count < 1) { forma_free(mimes); return 2; }
	bool text_plain = false;
	for (size_t i = 0; i < count; i++)
		if (strcmp(mimes[i], "text/plain;charset=utf-8") == 0) text_plain = true;
	forma_free(mimes);
	if (!text_plain) return 3;

	/* count == NULL допустим. */
	mimes = forma_clipboard_get_mime_types(NULL);
	if (!mimes) return 4;
	forma_free(mimes);

	size_t size = 0;
	void *data = forma_clipboard_get_data("text/plain;charset=utf-8", &size);
	if (!data || size != 9 || memcmp(data, "mime-data", 9) != 0) { forma_free(data); return 5; }
	forma_free(data);
	if (!forma_clipboard_has_data("text/plain;charset=utf-8")) return 6;

	if (forma_clipboard_get_data(NULL, &size) != NULL) return 7;
	if (forma_clipboard_get_data("no/such-mime", &size) != NULL) return 8;

	if (!forma_clipboard_clear_data()) return 9;
	if (forma_clipboard_has_data("text/plain;charset=utf-8")) return 10;
	return 0;
}

static const void *forma_test_provider(void *userdata, const char *mime_type, size_t *size) {
	(void)mime_type;
	if (strcmp((const char *)userdata, "go") != 0) return NULL;
	/* D16/H01: callback может вызываться синхронно из setter; owner-thread
	 * API FormaGUI внутри него остаётся работоспособен. */
	if (!forma_app_dir()) return NULL;
	static const char payload[] = "FORMA";
	*size = 5;
	return payload;
}

static int g_cleanup_calls;
static void forma_test_provider_cleanup(void *userdata) {
	(void)userdata;
	g_cleanup_calls++;
}

static int test_clipboard_provider(void) {
	static const char *const mimes[] = { "text/plain" };
	if (!g_window) return 100;

	if (forma_clipboard_set_data(NULL, forma_test_provider_cleanup, "go", mimes, 1)) return 1;
	if (forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", NULL, 1)) return 2;
	if (forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", mimes, 0)) return 3;
	static const char *const empty_mime[] = { "" };
	if (forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", empty_mime, 1)) return 4;

	g_cleanup_calls = 0;
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", mimes, 1)) return 5;

	size_t size = 0;
	const void *data = forma_clipboard_get_data("text/plain", &size);
	if (!data || size != 5 || memcmp(data, "FORMA", 5) != 0) return 6;
	if (!forma_clipboard_has_data("text/plain")) return 7;
	forma_free((void *)data);

	/* Очистка снимает публикацию и вызывает cleanup (SDL: clear освобождает
	 * провайдеров). */
	if (!forma_clipboard_clear_data()) return 8;
	if (g_cleanup_calls < 1) return 9;
	if (forma_clipboard_has_data("text/plain")) return 10;

	/* D16: замена активного провайдера вызывает cleanup предыдущего
	 * синхронно, до возврата setter (SDL core отменяет предыдущих
	 * провайдеров перед установкой новых). */
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", mimes, 1)) return 11;
	g_cleanup_calls = 0;
	if (!forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", mimes, 1)) return 12;
	if (g_cleanup_calls < 1) return 13;
	if (!forma_clipboard_clear_data()) return 14;
	return 0;
}

static int SDLCALL forma_test_foreign_thread_app_dir(void *userdata) {
	(void)userdata;
	/* API-53: чистые env-запросы сняты с owner-гейта и работают из чужого
	 * потока; выделяющая/API с дисциплиной UI (pref_dir) остаётся под
	 * гейтом и отклоняется без краха. */
	if (forma_app_dir() == NULL) return 1;
	if (forma_user_dir(FORMA_USER_FOLDER_HOME) == NULL) return 2;
	return forma_pref_dir("a", "b") == NULL ? 0 : 3;
}

static int test_thread_guard(void) {
	SDL_Thread *thread = SDL_CreateThread(forma_test_foreign_thread_app_dir, "forma-test-foreign", NULL);
	if (!thread) return 1;
	int result = 1;
	SDL_WaitThread(thread, &result);
	return result;
}

int forma_test_entry_test_platform_system(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;

	g_window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI system/clipboard"), .width = 320, .height = 240
	));
	if (!g_window) { fprintf(stderr, "main: window create FAIL\n"); return 1; }

	if ((code = test_system_dirs())) { fprintf(stderr, "test_system_dirs: FAIL %d\n", code); return code; }
	if ((code = test_open_url_invalid())) { fprintf(stderr, "test_open_url_invalid: FAIL %d\n", code); return code; }
	if ((code = test_clipboard_text())) { fprintf(stderr, "test_clipboard_text: FAIL %d\n", code); return code; }
	if ((code = test_clipboard_mime_data())) { fprintf(stderr, "test_clipboard_mime_data: FAIL %d\n", code); return code; }
	if ((code = test_clipboard_provider())) { fprintf(stderr, "test_clipboard_provider: FAIL %d\n", code); return code; }
	if ((code = test_thread_guard())) { fprintf(stderr, "test_thread_guard: FAIL %d\n", code); return code; }

	/* D16/H01: cleanup провайдера при завершении runtime. Уничтожение
	 * последнего окна останавливает runtime (SDL_QuitSubSystem(VIDEO) →
	 * SDL_VideoQuit → SDL_CancelClipboardData) — cleanup обязан вызваться
	 * до возврата forma_window_destroy. Провайдер остаётся в системном
	 * буфере: runtime-end очистка заменяет ручную гигиену. */
	{
		static const char *const mimes[] = { "text/plain" };
		g_cleanup_calls = 0;
		if (!forma_clipboard_set_data(forma_test_provider, forma_test_provider_cleanup, "go", mimes, 1)) {
			fprintf(stderr, "main: clipboard provider install FAIL\n");
			return 1;
		}
	}

	forma_window_destroy(g_window);
	if (g_cleanup_calls != 1) { fprintf(stderr, "main: runtime-end clipboard cleanup FAIL\n"); return 1; }
	printf("test_platform_system: OK\n");
	return 0;
}
