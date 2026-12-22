/*
 * Этап 6 (FloatWin): декларативное содержимое спутника forma_ui_floatwin.
 * Проверяется: создание скрытого спутника с содержимым (root-install,
 * .out, паритет дерева, get_owner); невалидные аргументы (NULL owner/
 * config/content — ERR_NULL, предзаполнение out_error); preflight до
 * создания поверхности (ROOT_KIND для не-Box/Float корня, ERR_META для
 * двойного claims титлбара — спутник не создаётся); rollback частичного
 * построения (невалидный name кнопки — ERR_CREATE, спутник уничтожен,
 * .out очищен, дерево владельца без остатков); повторное построение теми
 * же дескрипторами; show() после сборки (created-hidden контракт);
 * создание из component-колбэка в dispatch-фазе (паритет forma_ui_popup);
 * destroy root со спутниками из декларативной сборки.
 */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_ui_floatwin: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y) {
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

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* --- 1. Создание, root-install, .out, get_owner ---------------------------- */

static int test_ui_floatwin_create(void) {
	FormaWindow *window = forma_test_window("ui floatwin");
	CHECK(window != NULL);

	FormaWidget *label = NULL;
	FormaUIResult err;
	err.error = FORMA_UI_ERR_THREAD;
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 240, .height = 120}),
		FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("Sat"), .name = forma_string("sat_label"), .out = &label))),
		&err);
	CHECK(sat != NULL && forma_ui_ok(err));
	CHECK(label != NULL);
	CHECK(forma_floatwin_get_owner(sat) == window);
	CHECK(forma_floatwin_get_owner(window) == NULL);
	CHECK(forma_window_is_hidden(sat));
	CHECK(window->floatwins_head == sat && sat->floatwin_next == NULL);
	/* root-install: корень Box + label */
	CHECK(sat->tree.count == 2);
	CHECK(forma_window_find_widget(sat, "sat_label") == label);

	forma_window_destroy(sat);
	forma_window_destroy(window);
	return 0;
}

/* --- 2. Невалидные аргументы: ERR_NULL, спутник не создаётся --------------- */

static int test_ui_floatwin_null_args(void) {
	FormaWindow *window = forma_test_window("ui floatwin null");
	CHECK(window != NULL);

	FormaUIResult err;
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 100, .height = 100}),
		NULL, &err);
	CHECK(sat == NULL && err.error == FORMA_UI_ERR_NULL);
	sat = forma_ui_floatwin(window, NULL, FuiLabel(.text = forma_string("x")), &err);
	CHECK(sat == NULL && err.error == FORMA_UI_ERR_NULL);
	sat = forma_ui_floatwin(NULL, forma_floatwin_config(
			.window = {.width = 100, .height = 100}),
		FuiLabel(.text = forma_string("x")), &err);
	CHECK(sat == NULL && err.error == FORMA_UI_ERR_NULL);
	CHECK(window->floatwins_head == NULL);
	CHECK(window->tree.count == 0);

	forma_window_destroy(window);
	return 0;
}

/* --- 3. Preflight ROOT_KIND: не-Box/Float корень отклоняется до создания --- */

static int test_ui_floatwin_root_kind(void) {
	FormaWindow *window = forma_test_window("ui floatwin kind");
	CHECK(window != NULL);

	FormaUIResult err;
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 100, .height = 100}),
		FuiLabel(.text = forma_string("x")), &err);
	CHECK(sat == NULL);
	CHECK(err.error == FORMA_UI_ERR_ROOT_KIND && err.kind == FORMA_UI_LABEL);
	CHECK(window->floatwins_head == NULL);
	CHECK(window->tree.count == 0);

	forma_window_destroy(window);
	return 0;
}

/* --- 4. Preflight titlebar: двойной claims — ERR_META ---------------------- */

static int test_ui_floatwin_titlebar(void) {
	FormaWindow *window = forma_test_window("ui floatwin titlebar");
	CHECK(window != NULL);

	FormaUIResult err;
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 100, .height = 100}),
		FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.meta_titlebar_self = forma_bool(true),
			FuiChildren(
				FuiBox(.meta_titlebar_self = forma_bool(true)))),
		&err);
	CHECK(sat == NULL);
	CHECK(err.error == FORMA_UI_ERR_META);
	CHECK(window->floatwins_head == NULL);
	CHECK(window->tree.count == 0);

	forma_window_destroy(window);
	return 0;
}

/* --- 5. Rollback частичного построения ------------------------------------- */

static int test_ui_floatwin_rollback(void) {
	FormaWindow *window = forma_test_window("ui floatwin rollback");
	CHECK(window != NULL);

	FormaWidget *out = (FormaWidget *)&window->tree;
	FormaUIResult err;
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 240, .height = 120}),
		FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("ok")),
				FuiButton(.text = forma_string("x"), .name = forma_string("Bad Name"), .out = &out))),
		&err);
	CHECK(sat == NULL);
	CHECK(err.error == FORMA_UI_ERR_CREATE && err.kind == FORMA_UI_BUTTON);
	CHECK(out == NULL);
	/* Спутник уничтожен вместе с частичным содержимым; владелец без остатков */
	CHECK(window->floatwins_head == NULL);
	CHECK(window->tree.count == 0);

	/* Повторное построение теми же дескрипторами (дескриптор read-only вход) */
	FormaWidget *label = NULL;
	sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 240, .height = 120}),
		FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("ok"), .out = &label),
				FuiButton(.text = forma_string("x"), .name = forma_string("ok_button")))),
		&err);
	CHECK(sat != NULL && forma_ui_ok(err) && label != NULL);
	CHECK(sat->tree.count == 3);
	CHECK(window->floatwins_head == sat && sat->floatwin_next == NULL);

	/* created-hidden контракт: show() выполняет реальный переход */
	CHECK(forma_window_is_hidden(sat));
	forma_window_show(sat);
	CHECK(!forma_window_is_hidden(sat));

	forma_window_destroy(sat);
	forma_window_destroy(window);
	return 0;
}

/* --- 6. Создание из component-колбэка (dispatch-фаза) ---------------------- */

static FormaWindow *g_cb_floatwin;
static FormaUIResult g_cb_err;

static void forma_test_floatwin_click(FormaWidget *widget, void *userdata) {
	(void)userdata;
	g_cb_floatwin = forma_ui_floatwin(widget->window, forma_floatwin_config(
			.window = {.width = 160, .height = 80}),
		FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("late")))),
		&g_cb_err);
}

static int test_ui_floatwin_dispatch(void) {
	FormaWindow *window = forma_test_window("ui floatwin dispatch");
	CHECK(window != NULL);

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiButton(
					.text = forma_string("make"), .size.height = forma_size_fixed(40.0f),
					.name = forma_string("make_button"),
					.on_click = forma_test_floatwin_click))));
	CHECK(forma_ui_ok(result));

	g_cb_floatwin = NULL;
	g_cb_err.error = FORMA_UI_ERR_THREAD;
	forma_window_render(window);
	forma_test_push_motion(400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 20.0f);
	forma_window_render(window);
	CHECK(g_cb_floatwin != NULL && forma_ui_ok(g_cb_err));
	CHECK(forma_floatwin_get_owner(g_cb_floatwin) == window);
	CHECK(forma_window_is_hidden(g_cb_floatwin));
	CHECK(window->floatwins_head == g_cb_floatwin);
	CHECK(g_cb_floatwin->tree.count == 2);

	forma_window_destroy(window);
	return 0;
}

/* --- 7. Destroy root со спутниками из декларативной сборки ----------------- */

static int test_ui_floatwin_destroy_root(void) {
	FormaWindow *window = forma_test_window("ui floatwin destroy root");
	CHECK(window != NULL);

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiButton(.text = forma_string("x"), .size.height = forma_size_fixed(40.0f)))));
	CHECK(forma_ui_ok(result));

	FormaUIResult err;
	FormaWindow *sat1 = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 120, .height = 60}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)),
		&err);
	CHECK(sat1 != NULL && forma_ui_ok(err));
	FormaWindow *sat2 = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.width = 120, .height = 60}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)),
		&err);
	CHECK(sat2 != NULL && forma_ui_ok(err));
	CHECK(window->floatwins_head == sat1 && sat1->floatwin_next == sat2);

	forma_window_show(sat1);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_ui_floatwin(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc = test_ui_floatwin_create();
	if (!rc) rc = test_ui_floatwin_null_args();
	if (!rc) rc = test_ui_floatwin_root_kind();
	if (!rc) rc = test_ui_floatwin_titlebar();
	if (!rc) rc = test_ui_floatwin_rollback();
	if (!rc) rc = test_ui_floatwin_dispatch();
	if (!rc) rc = test_ui_floatwin_destroy_root();
	if (rc == 0) printf("test_ui_floatwin: PASS\n");
	return rc;
}
