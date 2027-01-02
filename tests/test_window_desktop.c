#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/window/forma_tray_internal.h"
#include "core/window/forma_dialog_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "forma_test_scope_pin.h"

/*
 * Window desktop-функции Phase 3: title/progress/icon/flash, hide/show,
 * file dialog lifetime, system tray.
 *
 * Диалог в тестах не открывает реального окна: SDL_HINT_FILE_DIALOG_DRIVER
 * (непустой) заставляет SDL backend вызвать callback синхронно с ошибкой
 * (src/dialog/windows/SDL_windowsdialog.c), что покрывает полный lifetime
 * протокол (постановка доставки -> flush -> callback -> освобождение).
 *
 * Tray delivery: forma_tray_platform_callback - внутренняя точка входа SDL
 * callback; вызывается напрямую, доставка проверяется через flush очереди.
 * Создание tray показывает реальную иконку на время теста (SDL-контракт,
 * самоуничтожается в forma_tray_destroy/destroy окна).
 */

#define FORMA_TEST_CALLS_MAX 64

typedef struct {
	int calls;
	uint32_t entry_id;
	bool checked;
	void *userdata;
} TrayCall;

static TrayCall g_tray_calls[FORMA_TEST_CALLS_MAX];
static int g_tray_call_count;
static bool g_tray_reentrant_destroy;
static bool g_dialog_flag;
static int g_dialog_calls;

static FormaWindow *forma_test_window(const char *title) {
	return forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 320, .height = 240
	));
}

/* ---------- 1. title / progress / icon / flash ---------- */

static int test_window_title(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop title");
	if (!window) return 1;

	forma_window_set_title(window, "Renamed");
	forma_window_set_title(window, NULL); /* очистка заголовка */
	forma_window_set_title(NULL, "ignored");

	forma_window_destroy(window);
	return 0;
}

static int test_window_progress(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop progress");
	if (!window) return 1;

	if (!forma_window_set_progress_state(window, FORMA_PROGRESS_NORMAL)) { forma_window_destroy(window); return 2; }
	if (!forma_window_set_progress_value(window, 0.5f)) { forma_window_destroy(window); return 3; }
	if (!forma_window_set_progress_state(window, FORMA_PROGRESS_INDETERMINATE)) { forma_window_destroy(window); return 4; }

	if (forma_window_set_progress_state(window, (FormaProgressState)99)) { forma_window_destroy(window); return 5; }
	if (forma_window_set_progress_value(window, -0.1f)) { forma_window_destroy(window); return 6; }
	if (forma_window_set_progress_value(window, 1.1f)) { forma_window_destroy(window); return 7; }
	if (forma_window_set_progress_value(window, (float)NAN)) { forma_window_destroy(window); return 8; }
	if (forma_window_set_progress_value(window, (float)INFINITY)) { forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

static int test_window_icon_flash(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop icon");
	if (!window) return 1;

	if (forma_window_set_icon(window, NULL)) { forma_window_destroy(window); return 2; }
	if (forma_window_set_icon(window, "")) { forma_window_destroy(window); return 3; }
	if (forma_window_set_icon(window, "fonts/no-such-file.png")) { forma_window_destroy(window); return 4; }

	SDL_Surface *surface = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_RGBA32);
	if (!surface) { forma_window_destroy(window); return 5; }
	if (!SDL_SaveBMP(surface, "test_icon_tmp.bmp")) { SDL_DestroySurface(surface); forma_window_destroy(window); return 6; }
	SDL_DestroySurface(surface);

	if (!forma_window_set_icon(window, "test_icon_tmp.bmp")) { forma_window_destroy(window); return 7; }
	remove("test_icon_tmp.bmp");

	if (forma_window_flash(window, (FormaFlashOperation)99)) { forma_window_destroy(window); return 8; }
	if (!forma_window_flash(window, FORMA_FLASH_CANCEL)) { forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. hide / show ---------- */

static bool g_task_ran;
static void forma_test_task_flag(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	g_task_ran = true;
}

static void *forma_test_alloc_fail(size_t size) {
	(void)size;
	return NULL;
}

static void forma_test_task_hide(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_hide(window); /* T3: до открытия кадра - применяется */
}

static void forma_test_task_show(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_show(window); /* T3: до открытия кадра - применяется */
}

static bool g_dispatch_hide_done;
static void forma_test_dispatch_hide_cb(FormaEvent *event, void *userdata) {
	(void)event;
	forma_window_hide((FormaWindow *)userdata); /* render_depth > 0: отклоняется */
	g_dispatch_hide_done = true;
}

static bool g_hidden_key_seen;
static void forma_test_hidden_key_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_hidden_key_seen = true;
}

static bool g_close_prevented;
static FormaSubscription g_close_subscription;
static void forma_test_close_prevent_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->type == FORMA_EVENT_WINDOW_CLOSE_REQUESTED) {
		event->default_prevented = true;
		g_close_prevented = true;
	}
}

static int test_hide_show_lifecycle(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop hide");
	if (!window) return 1;

	if (forma_window_is_hidden(window)) { forma_window_destroy(window); return 2; }
	forma_window_hide(window);
	if (!forma_window_is_hidden(window)) { forma_window_destroy(window); return 3; }
	forma_window_hide(window); /* повторное скрытие - no-op */
	if (!forma_window_is_hidden(window)) { forma_window_destroy(window); return 4; }

	/* Скрытое окно живо: задачи и dispatch доставляются. */
	g_task_ran = false;
	if (!forma_window_post(window, forma_test_task_flag, NULL)) { forma_window_destroy(window); return 5; }
	g_hidden_key_seen = false;
	forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_hidden_key_cb, NULL);
	SDL_Event key;
	SDL_zero(key);
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.key = SDLK_A;
	key.key.down = true;
	SDL_PushEvent(&key);
	forma_window_render(window);
	if (!g_task_ran) { forma_window_destroy(window); return 6; }
	if (!g_hidden_key_seen) { forma_window_destroy(window); return 7; }
	if (!forma_window_is_open(window)) { forma_window_destroy(window); return 8; }

	/* show возвращает окно, рендер помечен нужным. */
	forma_window_show(window);
	if (forma_window_is_hidden(window)) { forma_window_destroy(window); return 9; }
	forma_window_destroy(window);
	return 0;
}

static int test_hide_show_render_guard(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop hide guard");
	if (!window) return 1;

	/* T3: задача исполняется до открытия кадра (render_depth == 0) -
	 * hide/show применяются как обычные между-кадровые вызовы. */
	if (!forma_window_post(window, forma_test_task_hide, NULL)) { forma_window_destroy(window); return 2; }
	forma_window_render(window);
	if (!forma_window_is_hidden(window)) { forma_window_destroy(window); return 3; }
	if (!forma_window_post(window, forma_test_task_show, NULL)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);
	if (forma_window_is_hidden(window)) { forma_window_destroy(window); return 5; }

	/* Guard render-фазы сохранён: hide из колбэка dispatch отклоняется. */
	g_dispatch_hide_done = false;
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_dispatch_hide_cb, window)) { forma_window_destroy(window); return 6; }
	SDL_Event key;
	SDL_zero(key);
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.key = SDLK_A;
	key.key.down = true;
	SDL_PushEvent(&key);
	forma_window_render(window);
	if (!g_dispatch_hide_done) { forma_window_destroy(window); return 7; }
	if (forma_window_is_hidden(window)) { forma_window_destroy(window); return 8; }

	forma_window_destroy(window);
	return 0;
}

static int test_hidden_close_interception(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop hide close");
	if (!window) return 1;

	forma_window_hide(window);
	g_close_prevented = false;
	g_close_subscription = forma_window_on(window, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, forma_test_close_prevent_cb, NULL);
	if (!g_close_subscription) { forma_window_destroy(window); return 2; }

	SDL_Event close;
	SDL_zero(close);
	close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
	SDL_PushEvent(&close);
	forma_window_render(window);
	if (!g_close_prevented) { forma_window_destroy(window); return 3; }
	if (!forma_window_is_open(window)) { forma_window_destroy(window); return 4; }

	/* Отмена перехвата: повторный запрос закрывает окно штатно. */
	if (!forma_window_off(window, g_close_subscription)) { forma_window_destroy(window); return 5; }
	SDL_zero(close);
	close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
	SDL_PushEvent(&close);
	forma_window_render(window);
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 6; }
	forma_window_destroy(window);
	return 0;
}

static int test_hidden_quit(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop hide quit");
	if (!window) return 1;

	forma_window_hide(window);
	SDL_Event quit;
	SDL_zero(quit);
	quit.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&quit);
	forma_window_render(window);
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 2; }
	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. file dialog ---------- */

static void forma_test_dialog_cb(const char *const *files, void *userdata) {
	(void)files; /* sync-error path: files == NULL */
	g_dialog_calls++;
	g_dialog_flag = files == NULL && (size_t)userdata == 7;
}

static int test_dialog_rejections(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog reject");
	if (!window) return 1;

	if (forma_window_show_file_dialog(window, NULL)) { forma_window_destroy(window); return 2; }
	if (forma_window_show_file_dialog(NULL, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb))) { forma_window_destroy(window); return 3; }

	static const FormaFileDialogFilter filters[] = {
		{ .name = "Images", .pattern = "png;jpg" }
	};
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = (FormaFileDialogKind)99, .callback = forma_test_dialog_cb))) { forma_window_destroy(window); return 4; }
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = NULL))) { forma_window_destroy(window); return 5; }
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb,
			.filters = filters, .filter_count = 0))) { forma_window_destroy(window); return 6; }
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb,
			.filters = NULL, .filter_count = 1))) { forma_window_destroy(window); return 7; }
	static const FormaFileDialogFilter empty_name[] = {
		{ .name = NULL, .pattern = "png" }
	};
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb,
			.filters = empty_name, .filter_count = 1))) { forma_window_destroy(window); return 8; }
	static const FormaFileDialogFilter empty_pattern[] = {
		{ .name = "Images", .pattern = "" }
	};
	if (forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb,
			.filters = empty_pattern, .filter_count = 1))) { forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

static int test_dialog_sync_error_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog delivery");
	if (!window) return 1;

	g_dialog_calls = 0;
	g_dialog_flag = false;
	if (!forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN,
			.title = forma_string("FormaGUI test"),
			.callback = forma_test_dialog_cb, .userdata = (void *)7))) { forma_window_destroy(window); return 2; }

	/* SDL callback (sync-error) постит доставку; flush - в render. */
	forma_window_render(window);
	if (g_dialog_calls != 1 || !g_dialog_flag) { forma_window_destroy(window); return 3; }
	forma_window_render(window);
	if (g_dialog_calls != 1) { forma_window_destroy(window); return 4; }

	/* Повторный запуск разрешён после завершённого цикла. */
	g_dialog_calls = 0;
	if (!forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_SAVE, .callback = forma_test_dialog_cb))) { forma_window_destroy(window); return 5; }
	forma_window_render(window);
	if (g_dialog_calls != 1) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

static int test_dialog_destroy_pending_no_callback(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog destroy");
	if (!window) return 1;

	g_dialog_calls = 0;
	if (!forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN_FOLDER, .callback = forma_test_dialog_cb))) { forma_window_destroy(window); return 2; }

	/* Уничтожение до flush: доставочная задача отбрасывается - callback
	 * не вызывается никогда; контекст освобождается cleanup'ом. */
	forma_window_destroy(window);
	if (g_dialog_calls != 0) return 3;

	/* Окна нет - создавать нечего; новый цикл открывается чистым runtime. */
	return 0;
}

static int test_dialog_hidden_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog hidden");
	if (!window) return 1;

	g_dialog_calls = 0;
	forma_window_hide(window);
	if (!forma_window_show_file_dialog(window, forma_file_dialog_config(
			.kind = FORMA_FILE_DIALOG_OPEN, .callback = forma_test_dialog_cb))) { forma_window_destroy(window); return 2; }

	/* Диалог переживает скрытие: доставка выполняется в скрытом кадре. */
	forma_window_render(window);
	if (g_dialog_calls != 1) { forma_window_destroy(window); return 3; }
	forma_window_show(window);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. system tray ---------- */

static void forma_test_tray_cb(FormaTray *tray, uint32_t entry_id, bool checked, void *userdata) {
	if (g_tray_call_count < FORMA_TEST_CALLS_MAX) {
		g_tray_calls[g_tray_call_count].calls = 1;
		g_tray_calls[g_tray_call_count].entry_id = entry_id;
		g_tray_calls[g_tray_call_count].checked = checked;
		g_tray_calls[g_tray_call_count].userdata = userdata;
		g_tray_call_count++;
	}
	if (g_tray_reentrant_destroy) {
		g_tray_reentrant_destroy = false;
		forma_tray_destroy(tray);
	}
}

static int test_tray_rejections(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray reject");
	if (!window) return 1;

	if (forma_window_tray_create(window, NULL)) { forma_window_destroy(window); return 2; }
	if (forma_window_tray_create(NULL, forma_tray_config())) { forma_window_destroy(window); return 3; }
	if (forma_window_tray_create(window, forma_tray_config(.entry_count = 1))) { forma_window_destroy(window); return 4; }
	static const FormaTrayEntryConfig bad_type[] = {
		{ .type = (FormaTrayEntryType)99, .label = { .value = "A", .set = true } }
	};
	if (forma_window_tray_create(window, forma_tray_config(.entries = bad_type, .entry_count = 1))) { forma_window_destroy(window); return 5; }
	static const FormaTrayEntryConfig null_label[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = NULL, .set = true } }
	};
	if (forma_window_tray_create(window, forma_tray_config(.entries = null_label, .entry_count = 1))) { forma_window_destroy(window); return 6; }
	static const FormaTrayEntryConfig empty_label[] = {
		{ .type = FORMA_TRAY_CHECKBOX, .label = { .value = "", .set = true } }
	};
	if (forma_window_tray_create(window, forma_tray_config(.entries = empty_label, .entry_count = 1))) { forma_window_destroy(window); return 7; }

	forma_window_destroy(window);
	return 0;
}

static int test_tray_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray delivery");
	if (!window) return 1;

	static const FormaTrayEntryConfig entries[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = "Open", .set = true }, .callback = forma_test_tray_cb, .userdata = (void *)1 },
		{ .type = FORMA_TRAY_CHECKBOX, .label = { .value = "Autostart", .set = true }, .checked = { .value = true, .set = true }, .callback = forma_test_tray_cb, .userdata = (void *)2 },
		{ .type = FORMA_TRAY_SEPARATOR }
	};
	FormaTray *tray = forma_window_tray_create(window, forma_tray_config(
		.tooltip = forma_string("FormaGUI tests"), .entries = entries, .entry_count = 3));
	if (!tray) { forma_window_destroy(window); return 2; }

	g_tray_call_count = 0;
	forma_tray_platform_callback(tray, 1, true);
	forma_tray_platform_callback(tray, 0, false);
	forma_window_render(window);
	if (g_tray_call_count != 2) { forma_tray_destroy(tray); forma_window_destroy(window); return 3; }
	if (g_tray_calls[0].entry_id != 1 || !g_tray_calls[0].checked || g_tray_calls[0].userdata != (void *)2) { forma_tray_destroy(tray); forma_window_destroy(window); return 4; }
	if (g_tray_calls[1].entry_id != 0 || g_tray_calls[1].checked || g_tray_calls[1].userdata != (void *)1) { forma_tray_destroy(tray); forma_window_destroy(window); return 5; }

	/* separator и чужой id: платформенный callback инвариантен. */
	forma_tray_platform_callback(tray, 2, false);
	forma_tray_platform_callback(tray, 3, false);
	forma_window_render(window);
	if (g_tray_call_count != 2) { forma_tray_destroy(tray); forma_window_destroy(window); return 6; }

	if (!forma_tray_entry_set_checked(tray, 1, false)) { forma_tray_destroy(tray); forma_window_destroy(window); return 7; }
	if (forma_tray_entry_set_checked(tray, 0, true)) { forma_tray_destroy(tray); forma_window_destroy(window); return 8; }
	if (!forma_tray_entry_set_enabled(tray, 0, false)) { forma_tray_destroy(tray); forma_window_destroy(window); return 9; }
	if (forma_tray_entry_set_enabled(tray, 2, true)) { forma_tray_destroy(tray); forma_window_destroy(window); return 10; }
	if (forma_tray_entry_set_checked(tray, 3, true)) { forma_tray_destroy(tray); forma_window_destroy(window); return 11; }

	forma_tray_destroy(tray); /* указатель невалиден далее (контракт free) */
	forma_tray_destroy(NULL);

	forma_window_destroy(window);
	return 0;
}

/* Уничтожение при ожидающей доставке: SDL-объект снимается немедленно,
 * задача доставки выполняется с живым FormaTray (refs), после чего память
 * освобождается. Повторных callback после SDL_DestroyTray не бывает. */
static int test_tray_destroy_pending_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray destroy pending");
	if (!window) return 1;

	static const FormaTrayEntryConfig entries[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = "Pending", .set = true }, .callback = forma_test_tray_cb, .userdata = (void *)5 }
	};
	FormaTray *tray = forma_window_tray_create(window, forma_tray_config(.entries = entries, .entry_count = 1));
	if (!tray) { forma_window_destroy(window); return 2; }

	g_tray_call_count = 0;
	forma_tray_platform_callback(tray, 0, false);
	forma_tray_destroy(tray);
	forma_window_render(window);
	if (g_tray_call_count != 1) { forma_window_destroy(window); return 3; }
	if (g_tray_calls[0].entry_id != 0 || g_tray_calls[0].userdata != (void *)5) { forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

static int test_tray_reentrant_destroy(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray reentrant");
	if (!window) return 1;

	static const FormaTrayEntryConfig entries[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = "Quit", .set = true }, .callback = forma_test_tray_cb }
	};
	FormaTray *tray = forma_window_tray_create(window, forma_tray_config(.entries = entries, .entry_count = 1));
	if (!tray) { forma_window_destroy(window); return 2; }

	g_tray_call_count = 0;
	g_tray_reentrant_destroy = true;
	forma_tray_platform_callback(tray, 0, false);
	forma_window_render(window);
	if (g_tray_call_count != 1) { forma_window_destroy(window); return 3; }
	/* Память освобождена задачей доставки после callback; указатель далее
	 * невалиден (контракт free). */

	forma_window_destroy(window);
	return 0;
}

static int test_tray_window_cleanup(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray cleanup");
	if (!window) return 1;

	static const FormaTrayEntryConfig entries[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = "Late", .set = true }, .callback = forma_test_tray_cb }
	};
	FormaTray *tray = forma_window_tray_create(window, forma_tray_config(.entries = entries, .entry_count = 1));
	if (!tray) { forma_window_destroy(window); return 2; }

	g_tray_call_count = 0;
	/* Доставка поставлена, но render не был: destroy отбрасывает задачу и
	 * уничтожает tray принудительно (порядок cleanup после drop очереди). */
	forma_tray_platform_callback(tray, 0, false);
	forma_window_destroy(window);
	if (g_tray_call_count != 0) return 3;

	/* OOM узла доставки: refs откатываются, tray остаётся работоспособен. */
	window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI tray oom"), .width = 320, .height = 240));
	if (!window) return 4;
	tray = forma_window_tray_create(window, forma_tray_config(.entries = entries, .entry_count = 1));
	if (!tray) { forma_window_destroy(window); return 5; }

	g_tray_call_count = 0;
	forma_window_task_alloc_hook = forma_test_alloc_fail;
	forma_tray_platform_callback(tray, 0, false);
	forma_window_task_alloc_hook = NULL;
	forma_window_render(window);
	if (g_tray_call_count != 0) { forma_tray_destroy(tray); forma_window_destroy(window); return 6; }

	/* После отката refs доставка продолжает работать. */
	forma_tray_platform_callback(tray, 0, false);
	forma_window_render(window);
	if (g_tray_call_count != 1) { forma_tray_destroy(tray); forma_window_destroy(window); return 7; }

	forma_tray_destroy(tray);
	forma_window_destroy(window);
	return 0;
}

/* Tray с реальным изображением: полный путь stbi_load -> SDL_Surface ->
 * SDL_CreateTray; поверхность обязана владеть пикселями (SONUS D01 - под
 * ASan старый вариант читал освобождённый stbi-буфер). */
static int test_tray_icon_image(void) {
	FormaWindow *window = forma_test_window("FormaGUI tray icon");
	if (!window) return 1;

	SDL_Surface *src = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_RGBA32);
	if (!src) { forma_window_destroy(window); return 2; }
	SDL_memset4(src->pixels, 0xFF3366AAu, 16 * 16);
	if (!SDL_SaveBMP(src, "test_tray_icon_tmp.bmp")) { SDL_DestroySurface(src); forma_window_destroy(window); return 3; }
	SDL_DestroySurface(src);

	static const FormaTrayEntryConfig entries[] = {
		{ .type = FORMA_TRAY_BUTTON, .label = { .value = "Icon", .set = true } }
	};
	FormaTray *tray = forma_window_tray_create(window, forma_tray_config(
		.icon_path = forma_string("test_tray_icon_tmp.bmp"), .tooltip = forma_string("FormaGUI"),
		.entries = entries, .entry_count = 1));
	remove("test_tray_icon_tmp.bmp");
	if (!tray) { forma_window_destroy(window); return 4; }

	forma_window_render(window);
	forma_tray_destroy(tray);
	forma_window_destroy(window);
	return 0;
}

/* OOM этапов show file-dialog: cleanup обязан корректно освобождать
 * частично инициализированный контекст (SONUS D03: filter_count уже
 * записан, массив фильтров не выделен). Порядок hooked-аллокаций:
 * title, массив фильтров, name1, pattern1, name2, pattern2 - всего 6. */
static int g_dialog_oom_fail_at;
static size_t g_dialog_oom_filter_bytes;
static int g_dialog_oom_calls;

static void *forma_test_dialog_oom_alloc(size_t size) {
	g_dialog_oom_calls++;
	if ((int)g_dialog_oom_calls == g_dialog_oom_fail_at) return NULL;
	if (g_dialog_oom_calls == 2 && size == g_dialog_oom_filter_bytes) return NULL;
	void *ptr = malloc(size);
	if (ptr) memset(ptr, 0, size);
	return ptr;
}

static int test_dialog_show_oom(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog oom");
	if (!window) return 1;

	static const FormaFileDialogFilter filters[] = {
		{ .name = "Images", .pattern = "*.png;*.jpg" },
		{ .name = "Text", .pattern = "*.txt" }
	};
	const FormaFileDialogConfig base = {
		.kind = FORMA_FILE_DIALOG_OPEN,
		.title = forma_string("FormaGUI dialog oom"),
		.filters = filters,
		.filter_count = 2,
		.callback = forma_test_dialog_cb,
		.userdata = (void *)7
	};

	/* Отказ на каждом hooked-этапе: show возвращает false, cleanup не
	 * падает на частично инициализированном контексте (массив фильтров
	 * отсутствует либо заполнен частично). */
	for (int fail_at = 1; fail_at <= 6; fail_at++) {
		g_dialog_oom_calls = 0;
		g_dialog_oom_fail_at = fail_at;
		g_dialog_oom_filter_bytes = 0;
		forma_dialog_alloc_hook = forma_test_dialog_oom_alloc;
		bool ok = forma_window_show_file_dialog(window, &base);
		forma_dialog_alloc_hook = NULL;
		if (ok) { forma_window_destroy(window); return 2; }
	}

	/* Точечный отказ именно массива фильтров (2-я hooked-аллокация),
	 * остальные этапы успешны. */
	g_dialog_oom_calls = 0;
	g_dialog_oom_fail_at = 0;
	g_dialog_oom_filter_bytes = 2 * sizeof(FormaFileDialogFilter);
	forma_dialog_alloc_hook = forma_test_dialog_oom_alloc;
	if (forma_window_show_file_dialog(window, &base)) {
		forma_dialog_alloc_hook = NULL;
		forma_window_destroy(window);
		return 3;
	}
	forma_dialog_alloc_hook = NULL;

	/* Успешный проход после отказов: lifetime-протокол не повреждён. */
	g_dialog_calls = 0;
	g_dialog_flag = false;
	if (!forma_window_show_file_dialog(window, &base)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);
	forma_window_destroy(window);
	if (g_dialog_calls != 1 || !g_dialog_flag) return 5;
	return 0;
}

/* MEM-08: жёсткий предел списка фильтров. filter_count > FORMA_DIALOG_FILTER_MAX
 * отклоняет диалог целиком (ни одной hooked-аллокации) с journal-записью
 * DIALOG_FILTER_LIMIT и значением filter_count; граничное 64 лимит-гейт
 * проходит — проверяется отказом на первой же аллокации массива фильтров,
 * реальный диалог не открывается. */
static int test_dialog_filter_limit(void) {
	FormaWindow *window = forma_test_window("FormaGUI dialog limit");
	if (!window) return 1;
	forma_diag_runtime_init();
	forma_diag_set_level(FORMA_DIAG_FULL);

	static FormaFileDialogFilter filters[FORMA_DIALOG_FILTER_MAX + 1];
	for (size_t i = 0; i < FORMA_DIALOG_FILTER_MAX + 1; i++) {
		filters[i].name = "All";
		filters[i].pattern = "*";
	}
	FormaFileDialogConfig cfg = {
		.kind = FORMA_FILE_DIALOG_OPEN,
		.filters = filters,
		.callback = forma_test_dialog_cb,
	};
	/* title=NULL: первая hooked-аллокация — массив фильтров. */

	FormaDiagRecord recs[256];
	size_t n0 = forma_diag_journal_snapshot(recs, 256);
	size_t limit_before = 0;
	for (size_t i = 0; i < n0; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT) limit_before++;

	cfg.filter_count = FORMA_DIALOG_FILTER_MAX + 1;
	g_dialog_oom_calls = 0;
	g_dialog_oom_fail_at = 1;
	g_dialog_oom_filter_bytes = 0;
	forma_dialog_alloc_hook = forma_test_dialog_oom_alloc;
	bool over = forma_window_show_file_dialog(window, &cfg);
	size_t calls_over = (size_t)g_dialog_oom_calls;
	if (over || calls_over != 0) { forma_dialog_alloc_hook = NULL; forma_window_destroy(window); return 2; }

	cfg.filter_count = FORMA_DIALOG_FILTER_MAX;
	g_dialog_oom_calls = 0;
	bool at = forma_window_show_file_dialog(window, &cfg);
	size_t calls_at = (size_t)g_dialog_oom_calls;
	forma_dialog_alloc_hook = NULL;
	if (at || calls_at == 0) { forma_window_destroy(window); return 3; }

	size_t n = forma_diag_journal_snapshot(recs, 256);
	size_t limit_after = 0;
	FormaDiagRecord last = {0};
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT) { limit_after++; last = recs[i]; }
	if (limit_after != limit_before + 1) { forma_window_destroy(window); return 4; }
	if (last.value != FORMA_DIALOG_FILTER_MAX + 1) { forma_window_destroy(window); return 5; }
	if (last.kind != FORMA_DIAG_KIND_ERROR || last.category != FORMA_DIAG_CAT_LIFECYCLE) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- window state (2.0): детерминированные API-проверки ----------
 * Реальные переходы WM асинхронны и здесь не проверяются (manual-верификация):
 * только контракты, не зависящие от выполнения WM-запросов. */

static int test_window_state_api_guards(void) {
	FormaWindow *window = forma_test_window("FormaGUI desktop state");
	if (!window) return 1;

	/* forma_test_window без resizable: guard maximize - отказ без SDL. */
	if (forma_window_get_state(NULL) != FORMA_WINDOW_STATE_NORMAL) { forma_window_destroy(window); return 2; }
	if (forma_window_get_state(window) != FORMA_WINDOW_STATE_NORMAL) { forma_window_destroy(window); return 3; }
	if (forma_window_maximize(window)) { forma_window_destroy(window); return 4; }

	/* NULL window: операции отказывают. */
	if (forma_window_minimize(NULL) || forma_window_maximize(NULL) ||
		forma_window_restore(NULL)) { forma_window_destroy(window); return 5; }
	if (forma_window_get_state(NULL) != FORMA_WINDOW_STATE_NORMAL) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

static int test_window_state_requests(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI desktop state req"), .width = 320, .height = 240, .resizable = forma_bool(true)
	));
	if (!window) return 1;

	forma_window_show(window);
	forma_window_render(window);

	/* До WM-операций состояние детерминированно NORMAL. */
	if (forma_window_get_state(window) != FORMA_WINDOW_STATE_NORMAL) { forma_window_destroy(window); return 2; }

	/* request/ack: true = запрос принят, выполнение WM не проверяется.
	 * Повторные запросы также принимаются. */
	if (!forma_window_minimize(window)) { forma_window_destroy(window); return 3; }
	if (!forma_window_maximize(window)) { forma_window_destroy(window); return 4; }
	if (!forma_window_restore(window)) { forma_window_destroy(window); return 5; }
	if (!forma_window_minimize(window)) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

static bool g_state_cb_done;
static void forma_test_state_ops_cb(FormaEvent *event, void *userdata) {
	(void)event;
	FormaWindow *window = (FormaWindow *)userdata;
	/* render_depth > 0: новые операции разрешены (гейт - только
	 * destroy_pending), в отличие от forma_window_hide/show. */
	bool min_ok = forma_window_minimize(window);
	bool max_ok = forma_window_maximize(window);
	bool rest_ok = forma_window_restore(window);
	(void)forma_window_get_state(window); /* чтение из callback допустимо */
	forma_window_request_close(window);   /* доставка в следующем кадре */
	g_state_cb_done = min_ok && max_ok && rest_ok;
}

static int test_window_state_callback_safety(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI desktop state cb"), .width = 320, .height = 240, .resizable = forma_bool(true)
	));
	if (!window) return 1;

	forma_window_show(window);
	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_state_ops_cb, window)) {
		forma_window_destroy(window);
		return 2;
	}

	SDL_Event key;
	SDL_zero(key);
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.key = SDLK_A;
	key.key.down = true;
	SDL_PushEvent(&key);

	/* Все операции применяются из callback без отклонения. */
	g_state_cb_done = false;
	forma_window_render(window);
	if (!g_state_cb_done) { forma_window_destroy(window); return 3; }

	/* request_close из callback: доставка в следующем кадре, окно закрыто. */
	forma_window_render(window);
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 4; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- main ---------- */

/* ---------- 24. K1 (Stage 3): скрытое окно с открытой панелью ----------
 *
 * Кадр скрытого окна (forma_window.c:1103-1114): pump/dispatch живы,
 * hit_region_count обнуляется, set_hit_regions(NULL,0), traversal,
 * forma_overlay_render и forma_platform_frame_end ПРОПУСКАЮТСЯ. layout_frame
 * при этом инкрементируется до скрытой ветки, layout_frame_done - нет.
 *
 * Пинов пре-K1 состояния (carrier list / resolved bounds / состояние popup)
 * без изменения src/. Строки [K1PIN] - сырое наблюдение до/после K1.
 */

static int g_k1w_popup_clicks;
static int g_k1w_main_clicks;

static void k1w_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static void k1w_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void k1w_push_button(int button, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
}

/* Окно с font и корневым деревом: без атласа открытие скоупа не поднимает traversal,
 * а popup-контенту нужен шрифт для measure. Паттерн создания - как у
 * popup-тестов (hidden + not-focusable задаётся раннером). */
static FormaWindow *k1w_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("main"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.on_click = k1w_click_cb, .userdata = &g_k1w_main_clicks
	));
	if (!button || !forma_widget_add(root, button)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Список носителей кадрового обхода: метки по владению (K1 — имя больше не
 * идентификатор) в порядке nk->begin -> next. */
static int k1w_carriers(const FormaWindow *window, struct nk_context *nk, char *names, size_t cap) {
	size_t len = 0;
	int count = 0;
	char label[FORMA_TEST_SCOPE_BUFSIZE];
	if (names && cap) names[0] = '\0';
	for (const struct nk_window *w = nk ? nk->begin : NULL; w; w = w->next) {
		const char *name = forma_test_scope_label(label, sizeof(label), window, w);
		if (len && len + 1 < cap) names[len++] = ',';
		if (len + 1 < cap) {
			int n = snprintf(names + len, cap - len, "%s", name);
			if (n > 0) len += (size_t)n;
		}
		count++;
	}
	if (len >= cap) names[cap - 1] = '\0';
	return count;
}

static int k1w_count_prefix(const FormaWindow *window, struct nk_context *nk, const char *prefix) {
	int n = 0;
	char label[FORMA_TEST_SCOPE_BUFSIZE];
	for (const struct nk_window *w = nk ? nk->begin : NULL; w; w = w->next)
		if (strncmp(forma_test_scope_label(label, sizeof(label), window, w),
				prefix, strlen(prefix)) == 0) n++;
	return n;
}

static void k1w_log(const char *phase, int frame, struct nk_context *nk, const FormaWindow *window) {
	char names[192];
	char current[FORMA_TEST_SCOPE_BUFSIZE];
	int count = k1w_carriers(window, nk, names, sizeof(names));
	fprintf(stderr, "[K1PIN] case=hiddenwin phase=%s frame=%d carriers=%s count=%d hits=%zu "
		"layout_frame=%llu layout_done=%llu nkseq=%u hidden=%d current=%s\n",
		phase, frame, names[0] ? names : "none", count, window->hit_region_count,
		(unsigned long long)window->layout_frame, (unsigned long long)window->layout_frame_done,
		nk ? nk->seq : 0, window->hidden ? 1 : 0,
		forma_test_scope_label(current, sizeof(current), window,
			nk ? (const struct nk_window *)nk->current : NULL));
}

static int test_hidden_window_overlay_pin(void) {
	g_k1w_popup_clicks = 0;
	g_k1w_main_clicks = 0;
	FormaWindow *window = k1w_window("K1 hidden overlay");
	if (!window) return 900;
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 901; }
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) { forma_window_destroy(window); return 902; }
	FormaWidget *host = forma_popup_get_content(popup);
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.on_click = k1w_click_cb, .userdata = &g_k1w_popup_clicks
	));
	if (!host || !item || !forma_widget_add(host, item)) { forma_window_destroy(window); return 903; }
	if (!forma_popup_set_bounds(popup, 60.0f, 60.0f, 240.0f, 160.0f)) { forma_window_destroy(window); return 904; }
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 905; }
	forma_window_render(window);
	k1w_log("visible", 0, nk, window);

	/* Базовый кадр: два носителя (корень + панель), панель интерактивна. */
	char base[192];
	k1w_carriers(window, nk, base, sizeof(base));
	if (k1w_count_prefix(window, nk, "FormaOverlay:") != 1) { forma_window_destroy(window); return 906; }
	if (window->hit_region_count < 2) { forma_window_destroy(window); return 907; }
	FormaOverlayBounds rb;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &rb)) { forma_window_destroy(window); return 908; }
	unsigned frame_visible = (unsigned)window->layout_frame;
	unsigned done_visible = (unsigned)window->layout_frame_done;
	unsigned seq_visible = nk->seq;

	/* Скрытие: несколько кадров. Обход не публикуется, seq заморожен
	 * (frame_end/nk_clear не вызываются), состояние панели выживает. */
	if (!forma_window_is_hidden(window)) forma_window_hide(window);
	for (int i = 1; i <= 4; i++) {
		forma_window_render(window);
		k1w_log("hidden", i, nk, window);
		if (window->hit_region_count != 0) { forma_window_destroy(window); return 909; }
		if (nk->seq != seq_visible) { forma_window_destroy(window); return 910; }
		if (window->layout_frame != frame_visible + (unsigned)i) { forma_window_destroy(window); return 911; }
		if (window->layout_frame_done != done_visible) { forma_window_destroy(window); return 912; }
		if (!forma_popup_is_open(popup)) { forma_window_destroy(window); return 913; }
		/* Новый носитель скрытым кадром не добавляется: количество
		 * overlay-носителей не растёт от пропускаемых кадров. */
		if (k1w_count_prefix(window, nk, "FormaOverlay:") != 1) { forma_window_destroy(window); return 914; }
	}
	/* Пока окно скрыто, клик по позиции панели не обрабатывается:
	 * hit-регионов кадра нет, счётчик не двигается. */
	k1w_push_motion(180.0f, 140.0f);
	k1w_push_button(1, true, 180.0f, 140.0f);
	forma_window_render(window);
	k1w_push_button(1, false, 180.0f, 140.0f);
	forma_window_render(window);
	if (g_k1w_popup_clicks != 0) { forma_window_destroy(window); return 915; }

	/* Показ: панель снова публикуется и остаётся ровно одной (без дублей
	 * после четырёх скрытых кадров), регионы и resolved bounds восстанавливаются. */
	forma_window_show(window);
	if (forma_window_is_hidden(window)) { forma_window_destroy(window); return 916; }
	forma_window_render(window);
	k1w_log("shown", 1, nk, window);
	char shown[192];
	k1w_carriers(window, nk, shown, sizeof(shown));
	if (strcmp(shown, base) != 0) { forma_window_destroy(window); return 917; }
	if (k1w_count_prefix(window, nk, "FormaOverlay:") != 1) { forma_window_destroy(window); return 918; }
	if (window->hit_region_count < 2) { forma_window_destroy(window); return 919; }
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &rb)) { forma_window_destroy(window); return 920; }
	/* Геометрия панели восстановилась прежней (не сместилась за скрытые кадры). */
	if (fabsf(rb.x - 60.0f) > 1.5f || fabsf(rb.y - 60.0f) > 1.5f ||
		fabsf(rb.width - 240.0f) > 1.5f || fabsf(rb.height - 160.0f) > 1.5f) {
		fprintf(stderr, "K1 hidden resolved bounds %.1f %.1f %.1f %.1f\n", rb.x, rb.y, rb.width, rb.height);
		forma_window_destroy(window);
		return 921;
	}

	/* Контент панели кликабелен после show - оверлей пережил hide/show. */
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) { forma_window_destroy(window); return 922; }
	float cx = rect.x + rect.width * 0.5f;
	float cy = rect.y + rect.height * 0.5f;
	k1w_push_motion(cx, cy);
	k1w_push_button(1, true, cx, cy);
	forma_window_render(window);
	k1w_push_button(1, false, cx, cy);
	forma_window_render(window);
	k1w_log("shown", 2, nk, window);
	if (g_k1w_popup_clicks != 1 || g_k1w_main_clicks != 0) {
		fprintf(stderr, "K1 hidden click: popup=%d main=%d\n", g_k1w_popup_clicks, g_k1w_main_clicks);
		forma_window_destroy(window);
		return 923;
	}

	/* Закрытие панели штатно после show. */
	if (!forma_popup_close(popup)) { forma_window_destroy(window); return 924; }
	forma_window_render(window);
	k1w_log("closed", 1, nk, window);
	if (k1w_count_prefix(window, nk, "FormaOverlay:") != 0) { forma_window_destroy(window); return 925; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_window_desktop(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;

	/* Sync-error seam для dialog-тестов: непустой hint заставляет SDL
	 * dialog backend вызвать callback синхронно с ошибкой без реального
	 * диалога (весь lifetime-протокол детерминирован). */
	if (!SDL_SetHint(SDL_HINT_FILE_DIALOG_DRIVER, "dummy")) {
		fprintf(stderr, "main: SDL_SetHint FAIL\n");
		return 1;
	}

	if ((code = test_window_title())) { fprintf(stderr, "test_window_title: FAIL %d\n", code); return code; }
	if ((code = test_window_progress())) { fprintf(stderr, "test_window_progress: FAIL %d\n", code); return code; }
	if ((code = test_window_icon_flash())) { fprintf(stderr, "test_window_icon_flash: FAIL %d\n", code); return code; }
	if ((code = test_hide_show_lifecycle())) { fprintf(stderr, "test_hide_show_lifecycle: FAIL %d\n", code); return code; }
	if ((code = test_hide_show_render_guard())) { fprintf(stderr, "test_hide_show_render_guard: FAIL %d\n", code); return code; }
	if ((code = test_hidden_close_interception())) { fprintf(stderr, "test_hidden_close_interception: FAIL %d\n", code); return code; }
	if ((code = test_hidden_quit())) { fprintf(stderr, "test_hidden_quit: FAIL %d\n", code); return code; }
	if ((code = test_window_state_api_guards())) { fprintf(stderr, "test_window_state_api_guards: FAIL %d\n", code); return code; }
	if ((code = test_window_state_requests())) { fprintf(stderr, "test_window_state_requests: FAIL %d\n", code); return code; }
	if ((code = test_window_state_callback_safety())) { fprintf(stderr, "test_window_state_callback_safety: FAIL %d\n", code); return code; }
	if ((code = test_dialog_rejections())) { fprintf(stderr, "test_dialog_rejections: FAIL %d\n", code); return code; }
	if ((code = test_dialog_sync_error_delivery())) { fprintf(stderr, "test_dialog_sync_error_delivery: FAIL %d\n", code); return code; }
	if ((code = test_dialog_destroy_pending_no_callback())) { fprintf(stderr, "test_dialog_destroy_pending_no_callback: FAIL %d\n", code); return code; }
	if ((code = test_dialog_hidden_delivery())) { fprintf(stderr, "test_dialog_hidden_delivery: FAIL %d\n", code); return code; }
	if ((code = test_tray_rejections())) { fprintf(stderr, "test_tray_rejections: FAIL %d\n", code); return code; }
	if ((code = test_tray_icon_image())) { fprintf(stderr, "test_tray_icon_image: FAIL %d\n", code); return code; }
	if ((code = test_tray_delivery())) { fprintf(stderr, "test_tray_delivery: FAIL %d\n", code); return code; }
	if ((code = test_tray_destroy_pending_delivery())) { fprintf(stderr, "test_tray_destroy_pending_delivery: FAIL %d\n", code); return code; }
	if ((code = test_tray_reentrant_destroy())) { fprintf(stderr, "test_tray_reentrant_destroy: FAIL %d\n", code); return code; }
	if ((code = test_tray_window_cleanup())) { fprintf(stderr, "test_tray_window_cleanup: FAIL %d\n", code); return code; }
	if ((code = test_dialog_show_oom())) { fprintf(stderr, "test_dialog_show_oom: FAIL %d\n", code); return code; }
	if ((code = test_dialog_filter_limit())) { fprintf(stderr, "test_dialog_filter_limit: FAIL %d\n", code); return code; }
	if ((code = test_hidden_window_overlay_pin())) { fprintf(stderr, "test_hidden_window_overlay_pin: FAIL %d\n", code); return code; }
	printf("test_window_desktop: OK\n");
	return 0;
}
