#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * §6 повторной приёмки блока B: четыре декларативные операции × три контекста
 * вызова, живыми вызовами на ядре.
 *
 * Контексты и предсказание по коду ядра:
 *  - dispatch (колбэк клика: render_depth > 0, factory_depth == 0):
 *    forma_ui_build  -> FORMA_UI_ERR_ROOT_INSTALL (forma_ui.c:1255);
 *    forma_ui_add    -> FORMA_UI_ERR_ADD под active-parent (forma_ui.c:1366-1372);
 *    forma_ui_popup  -> NULL: content-хост панели - linked корень леса, active
 *                       (forma_tree.c:175-182), forma_widget_add в кадре
 *                       отклоняется (forma_widget.c:408-413), вызов откатывается
 *                       forma_popup_destroy (forma_ui.h:875-877);
 *    forma_ui_floatwin -> УСПЕХ: свежий спутник, чья build-сессия пуста
 *                       (forma_ui.c:1578-1581, forma_ui.h:894-895);
 *  - dispatch fill (fill-колбэк Recycler: render_depth > 0,
 *    factory_depth > 0, D02 — forma_recycler.c:988-991 ставит factory_depth
 *    только вокруг fill; в create-колбэке его нет): гейты active-parent
 *    ослаблены исключением factory (forma_ui.c:1369, forma_widget.c:408),
 *    поэтому ui_add/ui_popup проходят; ui_build по-прежнему
 *    ERR_ROOT_INSTALL (gate :1255 без исключений); ui_floatwin — успех;
 *  - posted (задача forma_window_post: drain-фаза, render_depth == 0):
 *    все четыре операции разрешены (forma_window.h:182-190); ui_build/ui_add
 *    из задач покрыты test_post_structural.c, здесь — popup и floatwin.
 *
 * Событийная инъекция: SDL_PushEvent; клик по кнопке срабатывает на кадре
 * MOUSE_DOWN (same-frame DOWN+UP не доставляется — test_ui.c, шапка).
 */

#define CHECK(cond, code, what) do { \
	if (!(cond)) { \
		fprintf(stderr, "FAIL %d: %s\n", (code), (what)); \
		return (code); \
	} \
} while (0)

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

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

/* --- 1. dispatch через колбэк клика --------------------------------------- */

static FormaUIResult g_c_build;
static FormaUIResult g_c_add;
static FormaUIResult g_c_ferr;
static FormaPopup *g_c_popup;
static FormaWindow *g_c_floatwin;

static void forma_test_click_ops(FormaWidget *widget, void *userdata) {
	(void)userdata;
	FormaWindow *window = widget->window;
	FormaWidget *root = forma_window_find_widget(window, "ops_root");
	g_c_add = forma_ui_add(root, FuiLabel(.text = forma_string("late")));
	g_c_build = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	g_c_popup = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)),
		FuiLabel(.text = forma_string("late")), NULL);
	g_c_ferr.error = FORMA_UI_ERR_THREAD;
	g_c_floatwin = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.title = forma_string("sat-click"), .width = 320, .height = 240}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			FuiChildren(FuiLabel(.text = forma_string("sat content")))), &g_c_ferr);
}

static int test_dispatch_click_ops(void) {
	FormaWindow *window = forma_test_window("ops dispatch click");
	CHECK(window != NULL, 10, "create window");

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.name = forma_string("ops_root"),
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiButton(
				.text = forma_string("ops"), .size.height = forma_size_fixed(40.0f),
				.on_click = forma_test_click_ops))));
	CHECK(forma_ui_ok(result), 11, "forma_ui_build");

	g_c_add.error = FORMA_UI_OK;
	g_c_build.error = FORMA_UI_OK;
	g_c_popup = (FormaPopup *)window;
	g_c_floatwin = (FormaWindow *)window;

	forma_window_render(window);
	forma_test_push_motion(400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(1, true, 400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 20.0f);
	forma_window_render(window);

	CHECK(g_c_add.error == FORMA_UI_ERR_ADD, 12, "add: ERR_ADD в кадре");
	CHECK(g_c_build.error == FORMA_UI_ERR_ROOT_INSTALL, 13, "build: ERR_ROOT_INSTALL в кадре");
	CHECK(g_c_popup == NULL, 14, "popup: NULL в кадре");
	CHECK(window->tree.count == 2, 15, "владелец без остатков отклонённых вызовов");
	if (!(g_c_floatwin != NULL && g_c_floatwin != window)) {
		fprintf(stderr, "FAIL 16: floatwin in dispatch err=%s kind=%d depth=%d idx=%d\n",
			forma_ui_error_name(g_c_ferr.error), (int)g_c_ferr.kind,
			(int)g_c_ferr.depth, (int)g_c_ferr.child_index);
		return 16;
	}
	CHECK(forma_floatwin_get_owner(g_c_floatwin) == window, 17, "владелец спутника");
	CHECK(g_c_floatwin->tree.count == 2, 18, "содержимое спутника материализовано");

	/* Спутник из кадра снимается явно; владелец остаётся рабочим. */
	forma_window_destroy(g_c_floatwin);

	/* вне dispatch те же операции работают */
	FormaWidget *root = forma_window_find_widget(window, "ops_root");
	FormaUIResult after = forma_ui_add(root, FuiLabel(.text = forma_string("after")));
	CHECK(forma_ui_ok(after) && window->tree.count == 3, 21, "add вне кадра");
	FormaPopup *p = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)),
		FuiLabel(.text = forma_string("panel")), NULL);
	CHECK(p != NULL && !forma_popup_is_open(p), 22, "popup вне кадра: закрытая панель");
	CHECK(forma_popup_destroy(p), 23, "popup_destroy");
	FormaWindow *sat = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.title = forma_string("sat-after"), .width = 320, .height = 240}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			FuiChildren(FuiLabel(.text = forma_string("sat content")))), NULL);
	CHECK(sat != NULL && forma_floatwin_get_owner(sat) == window, 24, "floatwin вне кадра");
	forma_window_destroy(sat);

	forma_window_destroy(window);
	return 0;
}

/* --- 2. dispatch fill: create-колбэк Recycler ------------------------------ */

static FormaUIResult g_f_build;
static FormaUIResult g_f_add;
static FormaPopup *g_f_popup;
static FormaWindow *g_f_floatwin;
static FormaWindow *g_f_owner;
static unsigned g_f_calls;

static FormaUIResult g_f_perr;

/* fill-фаза: render_depth > 0, factory_depth > 0 — здесь активен D02. */
static void forma_test_fill_ops(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	g_f_calls++;
	/* add под активный корень экземпляра в fill-фазе разрешён (D02). */
	g_f_add = forma_ui_add(root, FuiLabel(.text = forma_string("row"), .out = NULL));
	g_f_build = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	g_f_perr.error = FORMA_UI_OK;
	g_f_popup = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)),
		FuiLabel(.text = forma_string("late")), &g_f_perr);
	g_f_floatwin = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.title = forma_string("sat-fill"), .width = 320, .height = 240}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			FuiChildren(FuiLabel(.text = forma_string("sat content")))), NULL);
	if (g_f_floatwin) g_f_owner = window;
}

static FormaWidget *forma_test_fill_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	/* create-фаза: factory_depth == 0 — корень экземпляра без достройки. */
	return forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(24.0f)));
}

static void forma_test_fill_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static int test_dispatch_fill_ops(void) {
	FormaWindow *window = forma_test_window("ops dispatch fill");
	CHECK(window != NULL, 30, "create window");

	FormaWidget *recycler = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiRecycler(
				.name = forma_string("fill_rc"),
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(300.0f),
				.out = &recycler))));
	CHECK(forma_ui_ok(result) && recycler != NULL, 31, "forma_ui_build recycler");

	FormaRecyclerTemplate template_ = {
		.template_id = 1,
		.create = forma_test_fill_create,
		.fill = forma_test_fill_ops,
		.bind = forma_test_fill_bind,
		.userdata = window
	};
	CHECK(forma_recycler_add_template(recycler, &template_), 32, "add_template");
	CHECK(forma_recycler_set_count(recycler, 3), 33, "set_count");

	g_f_add.error = FORMA_UI_OK;
	g_f_build.error = FORMA_UI_OK;
	g_f_popup = (FormaPopup *)window;
	g_f_floatwin = (FormaWindow *)window;
	g_f_owner = NULL;
	g_f_calls = 0;

	forma_window_render(window);
	CHECK(g_f_calls > 0, 34, "fill-колбэки выполнены");
	CHECK(g_f_add.error == FORMA_UI_OK, 35, "add в fill-фазе разрешён (D02)");
	CHECK(g_f_build.error == FORMA_UI_ERR_ROOT_INSTALL, 36, "build в fill-фазе отклонён");
	if (!(g_f_popup != NULL && !forma_popup_is_open(g_f_popup))) {
		fprintf(stderr, "FAIL 37: popup=%p is_open=%d err=%s kind=%d depth=%d idx=%d\n",
			(void *)g_f_popup, g_f_popup ? (int)forma_popup_is_open(g_f_popup) : -1,
			forma_ui_error_name(g_f_perr.error), (int)g_f_perr.kind,
			(int)g_f_perr.depth, (int)g_f_perr.child_index);
		return 37;
	}
	CHECK(g_f_floatwin != NULL && forma_floatwin_get_owner(g_f_floatwin) == window, 38,
		"floatwin в fill-фазе: спутник владельца");
	CHECK(g_f_floatwin->tree.count == 2, 39, "содержимое спутника материализовано");

	if (g_f_popup) (void)forma_popup_destroy(g_f_popup);
	if (g_f_floatwin) (void)forma_window_destroy(g_f_floatwin);

	forma_window_destroy(window);
	return 0;
}

/* --- 3. posted-задачи: popup и floatwin ------------------------------------ */

static FormaPopup *g_t_popup;
static FormaWindow *g_t_floatwin;
static FormaWindow *g_t_owner;

static void forma_test_task_popup(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_t_popup = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)),
		FuiLabel(.text = forma_string("posted panel")), NULL);
}

static void forma_test_task_floatwin(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_t_floatwin = forma_ui_floatwin(window, forma_floatwin_config(
			.window = {.title = forma_string("sat-posted"), .width = 320, .height = 240}),
		FuiBox(.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			FuiChildren(FuiLabel(.text = forma_string("sat content")))), NULL);
	if (g_t_floatwin) g_t_owner = window;
}

static int test_posted_ops(void) {
	FormaWindow *window = forma_test_window("ops posted");
	CHECK(window != NULL, 40, "create window");

	FormaWidget *root = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.name = forma_string("posted_root"),
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root));
	CHECK(forma_ui_ok(result) && root != NULL, 41, "forma_ui_build");

	CHECK(forma_window_post(window, forma_test_task_popup, NULL), 42, "post popup");
	CHECK(forma_window_post(window, forma_test_task_floatwin, NULL), 43, "post floatwin");

	g_t_popup = (FormaPopup *)window;
	g_t_floatwin = (FormaWindow *)window;
	g_t_owner = NULL;

	/* Задачи исполняются в drain-фазе первого render. */
	forma_window_render(window);

	CHECK(g_t_popup != NULL && g_t_popup != (FormaPopup *)window, 44, "popup из задачи создан");
	CHECK(!forma_popup_is_open(g_t_popup), 45, "панель из задачи закрыта");
	CHECK(g_t_floatwin != NULL && g_t_floatwin != (FormaWindow *)window, 46, "спутник из задачи создан");
	CHECK(forma_floatwin_get_owner(g_t_floatwin) == window, 47, "владелец спутника");
	CHECK(g_t_floatwin->tree.count == 2, 48, "содержимое спутника материализовано");

	if (g_t_popup) (void)forma_popup_destroy(g_t_popup);
	if (g_t_floatwin) (void)forma_window_destroy(g_t_floatwin);

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_ui_dispatch_ops(int argc, char **argv) {
	(void)argc; (void)argv;
	int rc = test_dispatch_click_ops();
	if (rc) return rc;
	rc = test_dispatch_fill_ops();
	if (rc) return rc;
	rc = test_posted_ops();
	return rc;
}
