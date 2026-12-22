#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

/*
 * Phase 4: thread affinity публичного API.
 *
 * Все UI-only входы проверяют владельца runtime ДО первого доступа к
 * GUI-объектам: указатель окна/виджета не разыменовывается, конфигурации и
 * out-параметры не читаются, аллокаций нет. Формы отказа — по типу возврата:
 * bool -> false, указатель -> NULL, subscription -> 0, числовой getter ->
 * задокументированный fallback, FormaUIResult -> FORMA_UI_ERR_THREAD.
 *
 * Явно межпоточный forma_window_post из чужого потока разрешён и при этом
 * реально доходит до owner-потока (таск исполняется на render).
 * Чистые функции (forma_version, forma_version_string,
 * forma_ui_error_name) из чужого потока работают.
 *
 * Тест blackbox: guards проверяются через экспорт раздельной библиотеки.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)
#define CHECKW(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "worker: %s [%d]\n", (msg), (code)); return (code); } } while (0)

static FormaWindow *g_window;
static FormaWidget *g_root;
static FormaWidget *g_label;
static FormaPopup *g_popup;
static FormaFont *g_font;
static FormaSubscription g_label_sub;
static atomic_int g_post_ran;
static uint32_t g_version_owner;

static void noop_event_cb(FormaEvent *event, void *userdata) { (void)event; (void)userdata; }

static void post_task(FormaWindow *window, void *userdata) { (void)window; atomic_store((atomic_int *)userdata, 1); }

/* Все проверки wrong-thread отклонения. Возвращаемый код — номер упавшей
 * проверки; 0 — все отклонены корректно. */
static int worker_reject_active(void) {
	FormaLabelConfig cfg = {.text = forma_string((const char *)0x1)};

	CHECKW(forma_window_is_open(g_window) == false, 1, "is_open wrong thread");
	CHECKW(forma_window_get_root(g_window) == NULL, 2, "get_root wrong thread");
	CHECKW(forma_window_find_widget(g_window, "guarded_label") == NULL, 3, "find_widget wrong thread");
	CHECKW(forma_window_get_font(g_window) == NULL, 4, "get_font wrong thread");
	CHECKW(forma_window_wait_event(g_window, 0) == false, 5, "wait_event wrong thread");
	CHECKW(forma_window_on(g_window, FORMA_EVENT_WINDOW_RESIZED, noop_event_cb, NULL) == 0, 6, "window_on wrong thread");
	CHECKW(forma_window_off(g_window, g_label_sub) == false, 7, "window_off wrong thread");
	CHECKW(forma_window_get_focused(g_window) == NULL, 8, "get_focused wrong thread");

	CHECKW(forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)
	)) == NULL, 9, "box_create wrong thread");

	CHECKW(forma_label_set(g_label, forma_label_config(.text = forma_string("hijacked"))) == false, 10, "label_set wrong thread");
	CHECKW(forma_label_get(g_label, &cfg) == false, 11, "label_get wrong thread");
	CHECKW(cfg.text.value == (const char *)0x1 && cfg.text.set, 12, "out config modified on wrong thread");

	CHECKW(forma_widget_get_name(g_label) == NULL, 13, "get_name wrong thread");
	FormaDimensions layout = forma_widget_get_dimensions(g_label);
	/* Задокументированный default — auto/auto, как у NULL-widget. */
	CHECKW(forma_size_is_set(layout.width) == true && layout.width.mode == FORMA_SIZE_AUTO &&
		forma_size_is_set(layout.height) == true && layout.height.mode == FORMA_SIZE_AUTO,
		14, "get_layout wrong thread");
	FormaRect rect;
	CHECKW(forma_widget_get_bounds(g_label, &rect) == false, 15, "get_bounds wrong thread");
	CHECKW(forma_widget_delete(g_label) == false, 16, "widget_delete wrong thread");
	CHECKW(forma_widget_on(g_label, FORMA_EVENT_MOUSE_MOVE, noop_event_cb, NULL) == 0, 17, "widget_on wrong thread");
	CHECKW(forma_widget_off(g_label, g_label_sub) == false, 18, "widget_off wrong thread");
	CHECKW(forma_widget_set_focus(g_label) == false, 19, "set_focus wrong thread");
	CHECKW(forma_widget_is_focused(g_label) == false, 20, "is_focused wrong thread");

	CHECKW(forma_font_load(g_window, "fonts/sharetech.otf", 18.0f) == NULL, 21, "font_load wrong thread");
	CHECKW(forma_font_destroy(g_font) == false, 22, "font_destroy wrong thread");
	CHECKW(forma_image_load(g_window, "demos/assets/studio_image.png") == NULL, 23, "image_load wrong thread");

	CHECKW(forma_popup_create(g_window, NULL) == NULL, 24, "popup_create wrong thread");
	CHECKW(forma_popup_is_open(g_popup) == false, 25, "popup_is_open wrong thread");
	CHECKW(forma_popup_destroy(g_popup) == false, 26, "popup_destroy wrong thread");

	CHECKW(forma_screen_manager_create(g_window) == NULL, 27, "screen_manager_create wrong thread");

	FormaUIResult built = forma_ui_build(g_window, FuiBox(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)
	));
	CHECKW(built.error == FORMA_UI_ERR_THREAD, 28, "ui_build wrong thread error code");
	FormaUIResult added = forma_ui_add(g_root, FuiLabel(.text = forma_string("x")));
	CHECKW(added.error == FORMA_UI_ERR_THREAD, 29, "ui_add wrong thread error code");
	FormaUIResult popup_err = {0};
	CHECKW(forma_ui_popup(g_window, NULL, FuiLabel(.text = forma_string("x")), &popup_err) == NULL,
		30, "ui_popup wrong thread");
	/* Чужой поток не разыменовывает пользовательские указатели: out_error
	 * остаётся нетронутым (Astra finding 6). */
	CHECKW(popup_err.error == FORMA_UI_OK, 31, "ui_popup wrong thread wrote out_error");

	CHECKW(forma_widget_set_tooltip(g_label, "hijacked") == false, 36, "set_tooltip wrong thread");
	CHECKW(forma_widget_get_tooltip(g_label) == NULL, 37, "get_tooltip wrong thread");
	CHECKW(forma_window_set_tooltip_style(g_window, NULL) == false, 38, "set_tooltip_style wrong thread");
	FormaTooltipStyle guard_style;
	CHECKW(forma_window_get_tooltip_style(g_window, &guard_style) == false, 39, "get_tooltip_style wrong thread");

	/* Явно межпоточный вход: разрешён, таск исполнится на owner-render. */
	CHECKW(forma_window_post(g_window, post_task, &g_post_ran) == true, 32, "post rejected on worker thread");

	/* Чистые функции работают из любого потока. */
	CHECKW(forma_version() == g_version_owner, 33, "version mismatch");
	CHECKW(forma_version_string() != NULL, 34, "version_string wrong thread");
	CHECKW(strcmp(forma_ui_error_name(FORMA_UI_ERR_THREAD), "FORMA_UI_ERR_THREAD") == 0, 35, "error_name wrong thread");

	/* Destructor-window: no-op, окно не разрушается. */
	forma_window_destroy(g_window);

	/* Void no-op: invalidate не меняет owner-состояние (проверяет main). */
	forma_window_invalidate(g_window);

	return 0;
}

static int worker_reject_idle(void *unused) {
	(void)unused;
	/* Runtime idle: guard срабатывает до разыменования висячего указателя. */
	CHECKW(forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)
	)) == NULL, 1, "box_create on idle runtime");
	CHECKW(forma_window_is_open(g_window) == false, 2, "is_open on idle runtime");
	CHECKW(forma_version() == g_version_owner, 3, "version on idle runtime");
	return 0;
}

static int worker_entry_active(void *unused) {
	(void)unused;
	return worker_reject_active();
}

static int scene(void) {
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("guards"), .width = 320, .height = 240
	));
	CHECK(g_window != NULL, 1, "window create");
	CHECK(forma_version() != 0, 2, "version");
	g_version_owner = forma_version();

	g_root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	CHECK(g_root != NULL, 3, "root box");
	CHECK(forma_window_set_root(g_window, g_root), 4, "set root");

	g_label = forma_label_create(g_window, forma_label_config(.text = forma_string("original")));
	CHECK(g_label != NULL, 5, "label create");
	CHECK(forma_widget_add(g_root, g_label), 6, "attach label");
	CHECK(forma_widget_set_name(g_label, "guarded_label"), 7, "set name");
	CHECK(forma_widget_set_tooltip(g_label, "original hint"), 8, "set tooltip");

	g_label_sub = forma_widget_on(g_label, FORMA_EVENT_MOUSE_MOVE, noop_event_cb, NULL);
	CHECK(g_label_sub != 0, 9, "subscribe");

	g_popup = forma_popup_create(g_window, NULL);
	CHECK(g_popup != NULL, 10, "popup create");

	g_font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	CHECK(g_font != NULL, 11, "font load on owner thread");
	CHECK(forma_window_set_font(g_window, g_font), 12, "window_set_font on owner");

	return 0;
}

int forma_test_entry_test_api_thread_guards(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = scene())) return code;

	atomic_store(&g_post_ran, 0);
	SDL_Thread *worker = SDL_CreateThread(worker_entry_active, "guard-probe", NULL);
	CHECK(worker != NULL, 1, "worker thread create");
	int worker_fail = 0;
	SDL_WaitThread(worker, &worker_fail);
	if (worker_fail) return worker_fail;

	CHECK(atomic_load(&g_post_ran) == 0, 2, "post task ran before render");
	forma_window_render(g_window);
	CHECK(atomic_load(&g_post_ran) == 1, 3, "cross-thread post task did not run on owner");
	CHECK(forma_window_is_open(g_window) == true, 4, "window destroyed by worker");

	/* Состояние owner-объектов не тронуто wrong-thread вызовами. */
	const char *name = forma_widget_get_name(g_label);
	CHECK(name != NULL && strcmp(name, "guarded_label") == 0, 5, "label name changed");
	FormaLabelConfig cfg = {0};
	CHECK(forma_label_get(g_label, &cfg), 6, "label_get on owner");
	CHECK(cfg.text.value != NULL && strcmp(cfg.text.value, "original") == 0, 7, "label text changed");
	CHECK(forma_widget_off(g_label, g_label_sub), 8, "subscription missing on owner");
	CHECK(forma_popup_is_open(g_popup) == false, 9, "popup state changed");
	CHECK(forma_window_get_font(g_window) == g_font, 10, "window font changed");
	CHECK(forma_font_destroy(g_font), 11, "font_destroy on owner");
	CHECK(forma_popup_destroy(g_popup), 12, "popup_destroy on owner");

	/* Состояние tooltip не тронуто wrong-thread вызовами — проверять до
	 * destroy окна: после него runtime IDLE и геттер возвращает NULL. */
	const char *hint = forma_widget_get_tooltip(g_label);
	CHECK(hint != NULL && strcmp(hint, "original hint") == 0, 13, "tooltip changed");

	forma_window_destroy(g_window);
	CHECK(forma_window_is_open(g_window) == false, 14, "window still open");

	/* Runtime idle: guard срабатывает до разыменования g_window. */
	SDL_Thread *idle_probe = SDL_CreateThread(worker_reject_idle, "guard-idle", NULL);
	CHECK(idle_probe != NULL, 15, "idle probe create");
	SDL_WaitThread(idle_probe, &worker_fail);
	if (worker_fail) return worker_fail;

	printf("OK api thread guards: wrong-thread rejected before first GUI access\n");
	return 0;
}
