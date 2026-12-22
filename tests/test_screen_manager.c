/* Покрытие ScreenManager API (A6): create/destroy, register-отказы,
 * detach/attach семантика, immediate- и deferred-switch (в кадре),
 * unregister с восстановлением видимости и заменой активного экрана,
 * ownership между несколькими менеджерами.
 *
 * usage: test_screen_manager
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/screen/forma_screen_internal.h"

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)
#define TRACE(msg) fprintf(stderr, "[trace] %s: %s\n", __func__, (msg))

static FormaWindow *test_window(const char *title) {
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

/* fill-Box (владелец LAYOUT_ROOT-возможности), к которому крепятся
 * screen-корни как siblings; сам НЕ является window root. */
static FormaWidget *test_container(FormaWindow *window) {
	FormaWidget *container = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!container || !forma_widget_add(forma_window_get_root(window), container)) return NULL;
	return container;
}

static FormaWidget *test_screen(FormaWindow *window, FormaWidget *container, const char *text) {
	FormaWidget *screen = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string(text)));
	if (!screen || !label || !forma_widget_add(container, screen) ||
		!forma_widget_add(screen, label)) return NULL;
	return screen;
}

/* --- 1. create/destroy, аргументы ------------------------------------------ */

static int test_lifecycle(void) {
	FormaWindow *window = test_window("screen lifecycle");
	CHECK(window != NULL, 11, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 12, "root");

	/* NULL-аргумент отклоняется уже после thread-guard: guard фиксирует
	 * owner-thread на первом forma_*-вызове, поэтому любые вызовы API —
	 * только после создания окна. */
	CHECK(forma_screen_manager_create(NULL) == NULL, 10, "create(NULL)");

	FormaScreenManager *manager = forma_screen_manager_create(window);
	CHECK(manager != NULL, 13, "create");
	CHECK(forma_screen_manager_get_active(manager) == NULL, 14, "active без экранов");
	CHECK(forma_screen_manager_get_active(NULL) == NULL, 15, "active(NULL)");

	/* Второй менеджер на том же окне допустим. */
	FormaScreenManager *second = forma_screen_manager_create(window);
	CHECK(second != NULL, 16, "second manager");
	CHECK(forma_screen_manager_destroy(manager), 17, "destroy manager");
	/* Повторный destroy по освобождённому указателю — вне контракта
	 * (разыменование в предусловии), не тестируется. */

	forma_screen_manager_destroy(second);
	forma_window_destroy(window);
	return 0;
}

/* --- 2. register: контракт и отказы ---------------------------------------- */

static int test_register_contract(void) {
	FormaWindow *window = test_window("screen register");
	CHECK(window != NULL, 20, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 21, "root");
	FormaWidget *container = test_container(window);
	CHECK(container != NULL, 22, "container");
	FormaScreenManager *manager = forma_screen_manager_create(window);
	CHECK(manager != NULL, 23, "manager");

	FormaWidget *screen_a = test_screen(window, container, "a");
	CHECK(screen_a != NULL, 24, "screen a");

	CHECK(forma_screen_manager_register(NULL, "a", screen_a) == false, 25, "register(NULL manager)");
	CHECK(forma_screen_manager_register(manager, NULL, screen_a) == false, 26, "register(NULL name)");
	CHECK(forma_screen_manager_register(manager, "", screen_a) == false, 27, "register(empty name)");
	CHECK(forma_screen_manager_register(manager, "a", NULL) == false, 28, "register(NULL root)");

	/* Label не имеет LAYOUT_ROOT (живёт внутри screen_a, чтобы не ломать
	 * contiguous-контракт siblings контейнера). */
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("no cap")));
	CHECK(label && forma_widget_add(screen_a, label), 29, "label in tree");
	CHECK(forma_screen_manager_register(manager, "a", label) == false, 30, "не layout-root отклонён");

	/* Window root отклоняется. */
	CHECK(forma_screen_manager_register(manager, "a", forma_window_get_root(window)) == false,
		31, "window root отклонён");

	/* Дубликат имени отклоняется. */
	CHECK(forma_screen_manager_register(manager, "a", screen_a), 32, "register a");
	FormaWidget *screen_b = test_screen(window, container, "b");
	CHECK(screen_b != NULL, 33, "screen b");
	CHECK(forma_screen_manager_register(manager, "b", screen_b), 34, "register b");
	CHECK(forma_screen_manager_register(manager, "a", screen_b) == false, 341, "duplicate name");

	/* Тот же корень вторым именем отклоняется (find по root_id). */
	CHECK(forma_screen_manager_register(manager, "a2", screen_a) == false, 35, "same root twice");

	/* Второй менеджер не может владеть корнем первого. */
	FormaScreenManager *other = forma_screen_manager_create(window);
	CHECK(other != NULL, 36, "other manager");
	CHECK(forma_screen_manager_register(other, "bb", screen_b) == false, 37, "owns_root cross-manager");

	/* Staged (не в дереве) корень отклоняется. */
	FormaWidget *staged = forma_box_create(window, forma_box_config());
	CHECK(forma_screen_manager_register(manager, "staged", staged) == false, 38, "staged отклонён");
	forma_widget_destroy(staged);

	CHECK(forma_screen_manager_get_active(manager) != NULL &&
		strcmp(forma_screen_manager_get_active(manager), "a") == 0, 39, "первый экран активен");
	CHECK(forma_screen_manager_get_active(other) == NULL, 40, "other manager без экранов");

	forma_screen_manager_destroy(other);
	forma_screen_manager_destroy(manager);
	forma_window_destroy(window);
	return 0;
}

/* --- 3. detach/attach: видимость экранов ----------------------------------- */

static bool test_bounds_zero(FormaWindow *window, FormaWidget *widget) {
	(void)window;
	FormaRect rect;
	if (forma_widget_get_bounds(widget, &rect)) return rect.width == 0.0f && rect.height == 0.0f;
	return true; /* get_bounds false = виджет невидим для traversal */
}

static int test_visibility_switch(void) {
	FormaWindow *window = test_window("screen visibility");
	CHECK(window != NULL, 50, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 51, "root");
	FormaWidget *container = test_container(window);
	CHECK(container != NULL, 52, "container");
	FormaScreenManager *manager = forma_screen_manager_create(window);
	CHECK(manager != NULL, 53, "manager");

	FormaWidget *screen_a = test_screen(window, container, "a");
	FormaWidget *screen_b = test_screen(window, container, "b");
	CHECK(screen_a && screen_b, 54, "screens");
	CHECK(forma_screen_manager_register(manager, "a", screen_a), 55, "register a");
	CHECK(forma_screen_manager_register(manager, "b", screen_b), 56, "register b");

	forma_window_render(window);
	FormaRect rect;
	CHECK(forma_widget_get_bounds(screen_a, &rect) && rect.width > 0.0f, 57, "a видим");
	CHECK(test_bounds_zero(window, screen_b), 58, "b скрыт");

	/* Immediate-switch вне кадра. */
	CHECK(forma_screen_manager_switch(manager, "b"), 59, "switch b");
	CHECK(strcmp(forma_screen_manager_get_active(manager), "b") == 0, 60, "active b");
	forma_window_render(window);
	CHECK(forma_widget_get_bounds(screen_b, &rect) && rect.width > 0.0f, 61, "b видим");
	CHECK(test_bounds_zero(window, screen_a), 62, "a скрыт");

	/* Неизвестное имя. */
	CHECK(forma_screen_manager_switch(manager, "zzz") == false, 63, "unknown switch");
	CHECK(forma_screen_manager_switch(NULL, "b") == false, 64, "switch(NULL)");

	forma_screen_manager_destroy(manager);
	forma_window_destroy(window);
	return 0;
}

/* --- 4. deferred-switch: switch из колбэка применяется после кадра --------- */

static FormaScreenManager *g_manager;
static const char *g_deferred_target;
static const char *g_active_during_callback;
static bool g_switch_accepted;

static void forma_test_switch_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_switch_accepted = forma_screen_manager_switch(g_manager, g_deferred_target);
	g_active_during_callback = forma_screen_manager_get_active(g_manager);
}

static int test_deferred_switch_in_frame(void) {
	FormaWindow *window = test_window("screen deferred");
	CHECK(window != NULL, 70, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 71, "root");
	FormaWidget *container = test_container(window);
	CHECK(container != NULL, 72, "container");
	g_manager = forma_screen_manager_create(window);
	CHECK(g_manager != NULL, 73, "manager");

	FormaWidget *screen_a = test_screen(window, container, "a");
	FormaWidget *screen_b = test_screen(window, container, "b");
	FormaWidget *button = forma_button_create(window, forma_button_config(.text = forma_string("go")));
	CHECK(screen_a && screen_b && button, 74, "widgets");
	CHECK(forma_widget_add(screen_a, button), 75, "button in a");
	CHECK(forma_button_set_on_click(button, forma_test_switch_cb, NULL), 76, "set_on_click");
	CHECK(forma_screen_manager_register(g_manager, "a", screen_a), 77, "register a");
	CHECK(forma_screen_manager_register(g_manager, "b", screen_b), 78, "register b");
	forma_window_render(window);
	CHECK(strcmp(forma_screen_manager_get_active(g_manager), "a") == 0, 79, "active a");

	/* Парковка позиции мыши вне окна (детерминизм xvfb/CI), затем клик. */
	SDL_Event park; SDL_zero(park);
	park.type = SDL_EVENT_MOUSE_MOTION;
	park.motion.x = 99000.0f; park.motion.y = 99000.0f;
	SDL_PushEvent(&park);
	forma_window_render(window);

	FormaRect rect;
	CHECK(forma_widget_get_bounds(button, &rect), 80, "button bounds");
	float cx = rect.x + rect.width * 0.5f;
	float cy = rect.y + rect.height * 0.5f;

	g_deferred_target = "b";
	g_active_during_callback = NULL;
	g_switch_accepted = false;
	SDL_Event down, up;
	SDL_zero(down); SDL_zero(up);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = 1;
	down.button.x = cx; down.button.y = cy;
	down.button.down = true; down.button.clicks = 1;
	up = down;
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.down = false;
	SDL_PushEvent(&down);
	forma_window_render(window);
	SDL_PushEvent(&up);
	forma_window_render(window);

	CHECK(g_switch_accepted, 81, "switch из колбэка принят");
	CHECK(g_active_during_callback != NULL &&
		strcmp(g_active_during_callback, "a") == 0, 82, "в кадре ещё активен a");
	CHECK(strcmp(forma_screen_manager_get_active(g_manager), "b") == 0, 83, "после кадра b активен");
	forma_window_render(window);
	CHECK(forma_widget_get_bounds(screen_b, &rect) && rect.width > 0.0f, 84, "b видим");
	CHECK(test_bounds_zero(window, screen_a), 85, "a скрыт");

	forma_screen_manager_destroy(g_manager);
	g_manager = NULL;
	forma_window_destroy(window);
	return 0;
}

/* --- 5. unregister: восстановление видимости и смена активного -------------- */

static int test_unregister(void) {
	FormaWindow *window = test_window("screen unregister");
	CHECK(window != NULL, 90, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 91, "root");
	FormaWidget *container = test_container(window);
	CHECK(container != NULL, 92, "container");
	FormaScreenManager *manager = forma_screen_manager_create(window);
	CHECK(manager != NULL, 93, "manager");

	FormaWidget *screen_a = test_screen(window, container, "a");
	FormaWidget *screen_b = test_screen(window, container, "b");
	FormaWidget *screen_c = test_screen(window, container, "c");
	CHECK(screen_a && screen_b && screen_c, 94, "screens");
	CHECK(forma_screen_manager_register(manager, "a", screen_a), 95, "register a");
	CHECK(forma_screen_manager_register(manager, "b", screen_b), 96, "register b");
	CHECK(forma_screen_manager_register(manager, "c", screen_c), 97, "register c");
	CHECK(strcmp(forma_screen_manager_get_active(manager), "a") == 0, 98, "active a");

	/* Неактивный: unregister восстанавливает видимость. */
	CHECK(forma_screen_manager_unregister(manager, "b"), 99, "unregister b");
	forma_window_render(window);
	FormaRect rect;
	CHECK(forma_widget_get_bounds(screen_b, &rect) && rect.width > 0.0f, 100, "b виден снова");
	CHECK(strcmp(forma_screen_manager_get_active(manager), "a") == 0, 101, "active не менялся");

	/* Неизвестное имя и NULL. */
	CHECK(forma_screen_manager_unregister(manager, "zzz") == false, 102, "unknown unregister");
	CHECK(forma_screen_manager_unregister(manager, NULL) == false, 103, "NULL unregister");

	/* Активный: активность переходит к следующему в списке. После
	 * unregister b список [a, c], поэтому a -> c. */
	CHECK(forma_screen_manager_unregister(manager, "a"), 104, "unregister a");
	CHECK(strcmp(forma_screen_manager_get_active(manager), "c") == 0, 105, "замена на соседа c");
	forma_window_render(window);
	CHECK(forma_widget_get_bounds(screen_a, &rect) && rect.width > 0.0f, 106, "a виден (не member)");
	CHECK(forma_widget_get_bounds(screen_c, &rect) && rect.width > 0.0f, 107, "c активен и виден");

	/* Удаление активного screen-виджета вычищает entry (on_widget_destroy).
	 * screen_c attached -> forma_widget_delete. */
	CHECK(forma_widget_delete(screen_c), 108, "delete c");
	forma_window_render(window);
	CHECK(forma_screen_manager_get_active(manager) == NULL, 109, "entries пусты, active NULL");

	/* Entry удалённого виджета уже не существует. */
	CHECK(forma_screen_manager_unregister(manager, "c") == false, 110, "entry c вычищена");
	CHECK(forma_screen_manager_get_active(manager) == NULL, 111, "active NULL");

	forma_screen_manager_destroy(manager);
	forma_window_destroy(window);
	return 0;
}

/* --- 6. manager destroy: все экраны снова видны ----------------------------- */

static int test_destroy_restores(void) {
	FormaWindow *window = test_window("screen destroy restores");
	CHECK(window != NULL, 120, "window");
	CHECK(forma_window_set_root(window, forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()))), 121, "root");
	FormaWidget *container = test_container(window);
	CHECK(container != NULL, 122, "container");
	FormaScreenManager *manager = forma_screen_manager_create(window);
	CHECK(manager != NULL, 123, "manager");

	FormaWidget *screen_a = test_screen(window, container, "a");
	FormaWidget *screen_b = test_screen(window, container, "b");
	CHECK(screen_a && screen_b, 124, "screens");
	CHECK(forma_screen_manager_register(manager, "a", screen_a), 125, "register a");
	CHECK(forma_screen_manager_register(manager, "b", screen_b), 126, "register b");
	CHECK(strcmp(forma_screen_manager_get_active(manager), "a") == 0, 127, "active a");

	CHECK(forma_screen_manager_destroy(manager), 128, "destroy");
	forma_window_render(window);
	FormaRect rect;
	CHECK(forma_widget_get_bounds(screen_a, &rect) && rect.width > 0.0f, 129, "a виден");
	CHECK(forma_widget_get_bounds(screen_b, &rect) && rect.width > 0.0f, 130, "b виден");

	/* Корень удалённого менеджера можно зарегистрировать в новый. */
	FormaScreenManager *again = forma_screen_manager_create(window);
	CHECK(again != NULL, 131, "new manager");
	CHECK(forma_screen_manager_register(again, "b", screen_b), 132, "re-register b");
	CHECK(strcmp(forma_screen_manager_get_active(again), "b") == 0, 133, "b активен");
	forma_screen_manager_destroy(again);

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_screen_manager(int argc, char **argv) {
    (void)argc; (void)argv;
	static const struct {
		const char *name;
		int (*fn)(void);
	} tests[] = {
		{"lifecycle", test_lifecycle},
		{"register_contract", test_register_contract},
		{"visibility_switch", test_visibility_switch},
		{"deferred_switch_in_frame", test_deferred_switch_in_frame},
		{"unregister", test_unregister},
		{"destroy_restores", test_destroy_restores}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		if (code != 0) {
			fprintf(stderr, "FAIL %s -> %d\n", tests[i].name, code);
			return code;
		}
		printf("OK %s\n", tests[i].name);
	}
	printf("test_screen_manager: %zu passed\n", sizeof(tests) / sizeof(tests[0]));
	return 0;
}
