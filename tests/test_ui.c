#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/resources/forma_font_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Тесты декларативного слоя forma_ui_build / forma_ui_add / forma_ui_popup.
 *
 * Материализация: все 13 видов узлов, топология дерева (whitebox forma_tree),
 * геометрия pos/weight/вложенный Box после render, подписки .events через реальный
 * input pipeline (SDL_PushEvent), заполнение и очистка .out.
 *
 * Откат: неудача в глубине дерева оставляет окно без корня, без остатков
 * в tree.count и с очищенными .out; OOM инъецируется хуками аллокаторов
 * подписок (forma_widget_subscription_alloc_hook) и дерева (forma_tree_alloc_hook).
 *
 * События: клик по кнопке из декларативного дерева срабатывает на кадре
 * MOUSE_DOWN (same-frame DOWN+UP не доставляется), поэтому DOWN и UP
 * разносятся по кадрам.
 *
 * S07: колбэки компонент, подрывающие активную сборку (удаление родителя,
 * саморекурсия, вложенный forma_ui_build, forma_window_destroy, рекурсивные
 * popup), отлавливаются сессией сборки (ui_build_depth + tree mutation scope).
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

#define FORMA_TEST_CALLS_MAX 64

typedef struct {
	FormaEvent event;
	void *userdata;
} CallRecord;

static CallRecord g_calls[FORMA_TEST_CALLS_MAX];
static size_t g_call_count;

static void forma_test_record_cb(FormaEvent *event, void *userdata) {
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static void forma_test_calls_reset(void) { g_call_count = 0; }

/* Число вызовов (widget, type) с конкретным userdata-маркером. */
static size_t forma_test_calls_marked(const FormaWidget *widget, FormaEventType type, void *userdata) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == type && g_calls[i].event.target == widget && g_calls[i].userdata == userdata) count++;
	return count;
}

static int forma_test_check_float(float actual, float expected, const char *what) {
	if (fabsf(actual - expected) >= 0.5f) {
		fprintf(stderr, "check_float: %s = %.3f, ожидалось %.3f\n", what, (double)actual, (double)expected);
		return 1;
	}
	return 0;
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

static void forma_test_push_wheel(float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.y = y;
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

/* Императивный fill/fill Box-корень для тестов forma_ui_add. */
static FormaWidget *forma_test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static void *forma_test_fail_alloc(void *ptr, size_t size) {
	(void)ptr;
	(void)size;
	return NULL;
}

/* --- 1. Базовая сборка: корень Box, label, .out, топология ---------------- */

static int test_build_label(void) {
	FormaWindow *window = forma_test_window("ui build");
	CHECK(window != NULL, 10, "create window");

	FormaWidget *root = NULL;
	FormaWidget *label = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiLabel(.text = forma_string("Hello"), .out = &label))));
	CHECK(forma_ui_ok(result), 11, "forma_ui_build");
	CHECK(result.root == root, 12, "result.root");
	CHECK(root != NULL && label != NULL, 13, ".out заполнены");
	CHECK(forma_window_get_root(window) == root, 14, "get_root");

	/* Топология whitebox: label - единственный child корня. */
	FormaNodeIndex root_idx = forma_tree_find(&window->tree, root->object.id);
	FormaNodeIndex label_idx = forma_tree_find(&window->tree, label->object.id);
	CHECK(root_idx != FORMA_NODE_INVALID && label_idx != FORMA_NODE_INVALID, 15, "find");
	CHECK(forma_tree_parent(&window->tree, label_idx) == root_idx, 16, "parent");
	CHECK(forma_tree_first_child(&window->tree, root_idx) == label_idx, 17, "first_child");
	CHECK(forma_tree_widget(&window->tree, label_idx) == label, 18, "widget identity");
	CHECK(window->tree.count == 2, 19, "tree.count");

	forma_window_render(window);
	FormaRect bounds;
	CHECK(forma_widget_get_bounds(root, &bounds), 20, "get_bounds root");
	CHECK(forma_test_check_float(bounds.width, 800.0f, "root width") == 0, 21, "root width 800");
	CHECK(forma_test_check_float(bounds.height, 600.0f, "root height") == 0, 22, "root height 600");

	forma_window_destroy(window);
	return 0;
}

/* --- 2. Кнопка: on_click конфигурации + .events.on_down, один вызов каждый */

static int g_click_count;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_click_count++;
}

static int test_button_click(void) {
	FormaWindow *window = forma_test_window("ui click");
	CHECK(window != NULL, 30, "create window");

	g_click_count = 0;
	FormaWidget *button = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiButton(
					.text = forma_string("Click me"), .size.height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_cb,
					FuiEvents(.on_down = forma_test_record_cb, .userdata = (void *)1),
				.out = &button))));
	CHECK(forma_ui_ok(result), 31, "forma_ui_build");
	CHECK(button != NULL, 32, ".out кнопки");

	forma_window_render(window);
	forma_test_calls_reset();

	/* hover + press: клик срабатывает на кадре DOWN */
	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	forma_test_calls_reset();
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_click_count == 1, 33, "on_click на кадре DOWN");
	CHECK(forma_test_calls_marked(button, FORMA_EVENT_MOUSE_DOWN, (void *)1) == 1, 34, ".events.on_down");
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_click_count == 1, 35, "повторного on_click нет");

	forma_window_destroy(window);
	return 0;
}

/* --- 2b. Позиция курсора: клик без MOVE, переход между кнопками,
 *         release вне кнопки, отсутствие двойного вызова ------------------- */

static int g_pos_click_a;
static int g_pos_click_b;

static void forma_test_click_a_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_pos_click_a++;
}

static void forma_test_click_b_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_pos_click_b++;
}

static int test_button_click_positioning(void) {
	FormaWindow *window = forma_test_window("ui click positioning");
	CHECK(window != NULL, 40, "create window");

	g_pos_click_a = 0;
	g_pos_click_b = 0;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiButton(
					.text = forma_string("A"), .size.height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_a_cb),
			FuiButton(
					.text = forma_string("B"), .size.height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_b_cb))));
	CHECK(forma_ui_ok(result), 41, "forma_ui_build");

	forma_window_render(window);
	forma_window_render(window);

	/* Парковка позиции мыши вне окна: эмуляция курсора, ни разу не
	 * пошевелившегося над окном (CI/xvfb, окно открыто под курсором). */
	forma_test_push_motion(99000.0f, 99000.0f);
	forma_window_render(window);

	/* Клик по A (y 0..60) без предшествующего hover-кадра: координаты
	 * DOWN синхронизируют mouse.pos в nk_input_button. */
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_pos_click_a == 1, 42, "on_click A без MOVE");
	CHECK(g_pos_click_b == 0, 43, "B не сработал от чужого клика");
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_pos_click_a == 1, 44, "двойного on_click A нет");

	/* Переход между кнопками: MOVE к B (y 60..120), клик B — ровно
	 * один вызов B, A не задет. */
	forma_test_push_motion(400.0f, 90.0f);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 90.0f);
	forma_window_render(window);
	CHECK(g_pos_click_a == 1, 45, "A не сработал повторно");
	CHECK(g_pos_click_b == 1, 46, "on_click B после MOVE");
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 90.0f);
	forma_window_render(window);

	/* Release за пределами кнопки: DOWN на A, увод на B, UP над B.
	 * Чужой release не активирует B; счётчики стабильны на лишнем кадре. */
	forma_test_push_motion(400.0f, 30.0f);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 400.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_pos_click_a == 2, 47, "on_click A (второй клик)");
	forma_test_push_motion(400.0f, 90.0f);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 400.0f, 90.0f);
	forma_window_render(window);
	CHECK(g_pos_click_b == 1, 48, "B не активируется чужим release");
	forma_window_render(window);
	CHECK(g_pos_click_b == 1, 49, "B стабилен после релиза");
	CHECK(g_pos_click_a == 2, 50, "A стабилен после релиза");

	forma_window_destroy(window);
	return 0;
}

/* --- 3. Геометрия узлов: weight в Box, вложенный Box, pos во FloatLayout --- */

static int test_layout_properties(void) {
	FormaWindow *window = forma_test_window("ui layout");
	CHECK(window != NULL, 40, "create window");

	FormaWidget *first = NULL;
	FormaWidget *second = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(
					.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
				.weight = forma_float(1.0f), .out = &first),
			FuiLabel(
					.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
				.weight = forma_float(3.0f), .out = &second))));
	CHECK(forma_ui_ok(result), 41, "build weight");

	forma_window_render(window);
	FormaRect a, b;
	CHECK(forma_widget_get_bounds(first, &a) && forma_widget_get_bounds(second, &b), 42, "bounds");
	CHECK(forma_test_check_float(a.width, 200.0f, "weight 1 width") == 0, 43, "width 200");
	CHECK(forma_test_check_float(b.width, 600.0f, "weight 3 width") == 0, 44, "width 600");

	/* Внешние отступы — вложенный Box с padding: обёртка во всю область
	 * родителя, child сдвинут на 10, высота 40. */
	FormaWidget *wrapped = NULL;
	result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiBox(.padding = forma_padding(10.0f),
				FuiChildren(
					FuiLabel(.text = forma_string("M"), .size.height = forma_size_fixed(40.0f),
						.out = &wrapped))))));
	CHECK(forma_ui_ok(result), 45, "build padded wrapper");
	forma_window_render(window);
	FormaRect m;
	CHECK(forma_widget_get_bounds(wrapped, &m), 46, "bounds wrapper");
	CHECK(forma_test_check_float(m.y, 10.0f, "wrapper padding y") == 0, 47, "padding y 10");
	CHECK(forma_test_check_float(m.height, 40.0f, "wrapper height") == 0, 48, "height 40");

	/* pos во FloatLayout */
	FormaWidget *placed = NULL;
	result = forma_ui_build(window, FuiFloat(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		FuiChildren(
			FuiLabel(.text = forma_string("P"),
				.pos_x = forma_pos_px(40.0f), .pos_y = forma_pos_px(30.0f),
				.out = &placed))));
	CHECK(forma_ui_ok(result), 49, "build float");
	forma_window_render(window);
	FormaRect p;
	CHECK(forma_widget_get_bounds(placed, &p), 50, "bounds pos");
	CHECK(forma_test_check_float(p.x, 40.0f, "pos x") == 0, 51, "pos x 40");
	CHECK(forma_test_check_float(p.y, 30.0f, "pos y") == 0, 52, "pos y 30");

	forma_window_destroy(window);
	return 0;
}

/* --- 4. Все виды узлов, кроме Recycler и Component ------------------------ */

static int test_all_widgets(void) {
	FormaWindow *window = forma_test_window("ui widgets");
	CHECK(window != NULL, 60, "create window");

	FormaImage *image = forma_image_load(window, "demos/assets/studio_image.png");
	CHECK(image != NULL, 61, "image load");

	static const char *const spin_items[] = {"one", "two", "three"};

	FormaWidget *w_label = NULL, *w_button = NULL, *w_input = NULL, *w_checkbox = NULL;
	FormaWidget *w_switch = NULL, *w_slider = NULL, *w_spinner = NULL, *w_progress = NULL;
	FormaWidget *w_image = NULL, *w_separator = NULL;

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(4.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("L"), .out = &w_label),
			FuiButton(.text = forma_string("B"), .out = &w_button),
			FuiInput(.placeholder = forma_string("P"), .out = &w_input),
			FuiCheckbox(.checked = forma_bool(true), .out = &w_checkbox),
			FuiSwitch(.checked = forma_bool(false), .out = &w_switch),
			FuiSlider(
				.min = forma_float(0.0f), .max = forma_float(10.0f), .value = forma_float(5.0f),
				.out = &w_slider),
			FuiSpinner(.values = forma_spinner_values(spin_items, 3),
				.out = &w_spinner),
			FuiProgress(.value = forma_float(0.5f), .out = &w_progress),
			FuiImage(
				.source = image, .size.width = forma_size_fixed(64.0f), .size.height = forma_size_fixed(64.0f),
				.out = &w_image),
			FuiSeparator(.size.height = forma_size_fixed(2.0f), .out = &w_separator))));
	CHECK(forma_ui_ok(result), 62, "forma_ui_build");
	CHECK(w_label && w_button && w_input && w_checkbox && w_switch &&
		w_slider && w_spinner && w_progress && w_image && w_separator, 63, ".out всех виджетов");
	CHECK(window->tree.count == 11, 64, "tree.count 11");

	forma_window_render(window);
	CHECK(window->tree.count == 11, 65, "tree.count после render");

	forma_image_destroy(image);
	forma_window_destroy(window);
	return 0;
}

/* --- 5. .events: enter/wheel/leave с userdata набора ---------------------- */

static int test_events_userdata(void) {
	FormaWindow *window = forma_test_window("ui events");
	CHECK(window != NULL, 70, "create window");

	FormaWidget *label = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("Hover"), .size.height = forma_size_fixed(40.0f),
				FuiEvents(
					.on_enter = forma_test_record_cb,
					.on_wheel = forma_test_record_cb,
					.on_leave = forma_test_record_cb,
					.userdata = (void *)7),
				.out = &label))));
	CHECK(forma_ui_ok(result), 71, "forma_ui_build");

	forma_window_render(window);
	forma_test_calls_reset();

	forma_test_push_motion(400.0f, 20.0f);
	forma_window_render(window);
	CHECK(forma_test_calls_marked(label, FORMA_EVENT_MOUSE_ENTER, (void *)7) == 1, 72, "enter");

	forma_test_push_wheel(1.0f);
	forma_window_render(window);
	CHECK(forma_test_calls_marked(label, FORMA_EVENT_MOUSE_WHEEL, (void *)7) == 1, 73, "wheel");

	forma_test_push_motion(400.0f, 590.0f);
	forma_window_render(window);
	CHECK(forma_test_calls_marked(label, FORMA_EVENT_MOUSE_LEAVE, (void *)7) == 1, 74, "leave");

	forma_window_destroy(window);
	return 0;
}

/* --- 6. Смешение с императивным API --------------------------------------- */

static int test_mixing_imperative(void) {
	FormaWindow *window = forma_test_window("ui mixing");
	CHECK(window != NULL, 80, "create window");

	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 81, "imperative root");
	CHECK(window->tree.count == 1, 82, "tree.count 1");

	FormaWidget *added = NULL;
	FormaUIResult result = forma_ui_add(root, FuiLabel(
		.text = forma_string("Added"), .size.height = forma_size_fixed(30.0f),
		.out = &added));
	CHECK(forma_ui_ok(result) && added != NULL, 83, "forma_ui_add");
	CHECK(window->tree.count == 2, 84, "tree.count 2");
	CHECK(result.root == added, 85, "result.root");

	/* обратное направление: императивный виджет в декларативно построенное
	 * поддерево (label детей не принимает, добавляем под декларативный Box) */
	FormaWidget *sub = NULL;
	result = forma_ui_add(root, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &sub));
	CHECK(forma_ui_ok(result) && sub != NULL, 86, "декларативный box");
	FormaWidget *btn = forma_button_create(window, forma_button_config(.text = forma_string("Imperative")));
	CHECK(btn != NULL && forma_widget_add(sub, btn), 87, "imperative add");
	CHECK(window->tree.count == 4, 88, "tree.count 4");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7. Компоненты-функции ------------------------------------------------ */

typedef struct {
	FormaWidget *captured;
} CardState;

static FormaUIResult forma_test_card_build(FormaWidget *parent, void *userdata) {
	CardState *state = userdata;
	FormaUIResult r = forma_ui_add(parent, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(8.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("Card title")),
			FuiLabel(.text = forma_string("Card body")))));
	if (!forma_ui_ok(r)) return r;
	state->captured = r.root;
	return forma_ui_success();
}

static int test_components(void) {
	FormaWindow *window = forma_test_window("ui components");
	CHECK(window != NULL, 90, "create window");

	static CardState card_state;
	card_state.captured = NULL;

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("Header"), .size.height = forma_size_fixed(30.0f)),
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_card_build, .userdata = &card_state}),
			FuiLabel(.text = forma_string("Footer"), .size.height = forma_size_fixed(30.0f)))));
	CHECK(forma_ui_ok(result), 91, "forma_ui_build");
	CHECK(card_state.captured != NULL, 92, "component собрал содержимое");
	/* root + header + card box + 2 label + footer */
	CHECK(window->tree.count == 6, 93, "tree.count 6");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 8. Неудача компонента: контракт самостоятельной очистки -------------- */

static FormaUIResult forma_test_bad_card_build(FormaWidget *parent, void *userdata) {
	CardState *state = userdata;
	FormaUIResult first = forma_ui_add(parent, FuiLabel(
		.text = forma_string("first"), .out = &state->captured));
	if (!forma_ui_ok(first)) return first;
	FormaUIResult second = forma_ui_add(parent, FuiButton(
		.text = forma_string("x"), .name = forma_string("Bad Name")));
	if (!forma_ui_ok(second)) {
		forma_widget_delete(state->captured);
		state->captured = NULL;
		return second;
	}
	return forma_ui_success();
}

static int test_component_failure(void) {
	FormaWindow *window = forma_test_window("ui component fail");
	CHECK(window != NULL, 100, "create window");

	static CardState state;
	state.captured = NULL;

	FormaWidget *root = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_bad_card_build, .userdata = &state}))));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 101, "ERR_COMPONENT");
	CHECK(result.kind == FORMA_UI_COMPONENT && result.depth == 1 && result.child_index == 0,
		102, "диагностика отказа");
	CHECK(result.root == NULL && root == NULL, 103, ".out очищен");
	CHECK(state.captured == NULL, 104, "компонент убрал своё содержимое");
	CHECK(forma_window_get_root(window) == NULL, 105, "окно без корня");
	CHECK(window->tree.count == 0, 106, "без остатков");

	forma_window_destroy(window);
	return 0;
}

/* --- 7a. FUI-04: отказ компонента — walker убивает неочищенное содержимое --- */

static FormaUIResult forma_test_dirty_card_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaUIResult r = forma_ui_add(parent, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.name = forma_string("dirty_card"),
		FuiChildren(FuiLabel(.text = forma_string("inner"), .name = forma_string("dirty_inner")))));
	if (!forma_ui_ok(r)) return r;
	/* Отказ без самостоятельной очистки — раньше это содержимое пережило add. */
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

static FormaUIResult forma_test_clean_card_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, FuiLabel(.text = forma_string("clean"), .name = forma_string("clean_inner")));
}

/* Грязный внос не прямо под parent, а в pre-existing child (родительский
 * снапшот должен покрыть всё поддерево parent). */
static FormaUIResult forma_test_deep_dirty_build(FormaWidget *parent, void *userdata) {
	FormaWidget *sibling = userdata;
	(void)parent;
	FormaUIResult r = forma_ui_add(sibling, FuiLabel(.text = forma_string("deep"), .name = forma_string("deep_added")));
	if (!forma_ui_ok(r)) return r;
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

static int test_component_fail_rollback(void) {
	FormaWindow *window = forma_test_window("ui component rollback");
	CHECK(window != NULL, 400, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 401, "root");

	FormaUIResult r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_dirty_card_build}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 402, "ERR_COMPONENT");
	CHECK(window->tree.count == 1, 403, "содержимое колбэка уничтожено");
	CHECK(forma_window_find_widget(window, "dirty_card") == NULL, 404, "имя выпущено");
	CHECK(forma_window_find_widget(window, "dirty_inner") == NULL, 405, "subtree выпущен");

	/* успех не затронут: содержимое остаётся */
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_clean_card_build}));
	CHECK(forma_ui_ok(r) && window->tree.count == 2, 406, "успешный компонент жив");

	/* мутация в глубине parent (не в children самого parent) тоже откатана */
	FormaWidget *sibling = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.name = forma_string("old_child"), .padding = forma_padding(0.0f),
		.spacing = forma_spacing(0.0f), .direction = FORMA_DIRECTION_VERTICAL));
	CHECK(sibling != NULL && forma_widget_add(root, sibling), 407, "sibling");
	CHECK(window->tree.count == 3, 408, "root+clean+sibling");
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_deep_dirty_build, .userdata = sibling}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 409, "ERR_COMPONENT deep");
	CHECK(window->tree.count == 3, 410, "deep-внос откатан");
	CHECK(forma_window_find_widget(window, "deep_added") == NULL, 411, "имя deep выпущено");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7b. FUI-05 (V-A): .out внутри компонента — сессионный журнал ---------
 * Запись синхронная; слот регистрируется в журнале окна, отказ компонента
 * обнуляет записи по курсору входа, отказ внешней сессии — весь журнал,
 * успешное завершение внешней сессии освобождает журнал (адреса слотов
 * после сессии не хранятся). OOM при регистрации = узел отвергается,
 * слот не пишется. */

extern void *(*forma_ui_alloc_hook)(void *ptr, size_t size);

static FormaWidget *g_slot_a;
static FormaWidget *g_slot_b;
static FormaWidget *g_slot_c;
static FormaWidget *g_slots[33];
static bool g_journal_oom;

static void *forma_test_journal_oom(void *ptr, size_t size) {
	/* Третья граница журнала (cap 32 -> 64): 512B аллоцирует только
	 * журнал — снапшот-записи по 16B и здесь растут лишь до 256B. */
	if (g_journal_oom && size == 64 * sizeof(void *)) return NULL;
	return realloc(ptr, size);
}

static FormaUIResult forma_test_out_ok_build(FormaWidget *parent, void *userdata) {
	FormaWidget **slot = userdata;
	return forma_ui_add(parent, FuiLabel(.text = forma_string("o"), .out = slot));
}

static FormaUIResult forma_test_out_then_fail_build(FormaWidget *parent, void *userdata) {
	FormaWidget **slot = userdata;
	FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("x"), .out = slot));
	if (!forma_ui_ok(r)) return r;
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

/* Вложенный компонент пишет слот b и падает; внешний пишет слот c и успевает. */
static FormaUIResult forma_test_nested_out_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaUIResult inner = forma_ui_add(parent, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_then_fail_build, .userdata = &g_slot_b}));
	(void)inner; /* отказ вложенного узла изолирован — внешний продолжает */
	return forma_ui_add(parent, FuiLabel(.text = forma_string("c"), .out = &g_slot_c));
}

/* Один слот дважды: успех — побеждает последняя запись. */
static FormaUIResult forma_test_out_twice_build(FormaWidget *parent, void *userdata) {
	FormaWidget **slot = userdata;
	FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("1"), .name = forma_string("j_1"), .out = slot));
	if (!forma_ui_ok(r)) return r;
	return forma_ui_add(parent, FuiLabel(.text = forma_string("2"), .name = forma_string("j_2"), .out = slot));
}

/* Тот же слот дважды, затем отказ — обе записи журнала обнуляются. */
static FormaUIResult forma_test_out_twice_fail_build(FormaWidget *parent, void *userdata) {
	FormaWidget **slot = userdata;
	FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("1"), .out = slot));
	if (!forma_ui_ok(r)) return r;
	r = forma_ui_add(parent, FuiLabel(.text = forma_string("2"), .out = slot));
	if (!forma_ui_ok(r)) return r;
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

/* 33-я регистрация превышает ёмкость 32 и падает на расширении журнала. */
static FormaUIResult forma_test_out_fill_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	for (size_t i = 0; i < 33; i++) {
		FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("f"), .out = &g_slots[i]));
		if (!forma_ui_ok(r)) return r;
	}
	return forma_ui_success();
}

static int test_component_out_journal(void) {
	FormaWindow *window = forma_test_window("ui out journal");
	CHECK(window != NULL, 420, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 421, "root");

	/* C1: успех — слот заполнен, журнал освобождён по окончании сессии. */
	g_slot_a = NULL;
	FormaUIResult r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_ok_build, .userdata = &g_slot_a}));
	CHECK(forma_ui_ok(r) && g_slot_a != NULL, 422, "слот заполнен (V-A)");
	CHECK(window->tree.count == 2, 423, "содержимое живо");
	CHECK(window->ui_out_slots == NULL && window->ui_out_count == 0,
		424, "журнал не переживает сессию");

	/* C2: отказ компонента — слот обнулён по курсору, содержимое откатано. */
	size_t before = window->tree.count;
	g_slot_a = (FormaWidget *)(uintptr_t)1;
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_then_fail_build, .userdata = &g_slot_a}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 425, "ERR_COMPONENT");
	CHECK(g_slot_a == NULL, 426, "отказ компонента обнулил журнал");
	CHECK(window->tree.count == before, 427, "содержимое откатано");

	/* C3: компонент успел, внешняя сессия упала — журнал обнулён целиком. */
	g_slot_a = (FormaWidget *)(uintptr_t)1;
	r = forma_ui_add(root, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiComponent(&(const FormaUIComponent){
					.build = forma_test_out_ok_build, .userdata = &g_slot_a}),
				(&(const FormaUINode){.kind = (FormaUIKind)9999, .box = NULL}))));
	CHECK(r.error == FORMA_UI_ERR_KIND, 428, "отказ внешней сессии");
	CHECK(g_slot_a == NULL, 429, "отказ сессии обнулил журнал");
	CHECK(window->tree.count == before, 412, "box целиком откатан");

	/* C4: вложенный компонент упал (слот b), внешний записал c и succeeded. */
	g_slot_b = (FormaWidget *)(uintptr_t)2;
	g_slot_c = NULL;
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_nested_out_build}));
	CHECK(forma_ui_ok(r), 413, "внешний компонент успешен");
	CHECK(g_slot_b == NULL, 414, "откат вложенного обнулил его слот");
	CHECK(g_slot_c != NULL && window->tree.count == before + 1, 415,
		"слот внешнего заполнен, содержимое вложенного удалён");

	/* C5: повторное использование одного слота — финал = последняя запись. */
	g_slot_a = NULL;
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_twice_build, .userdata = &g_slot_a}));
	CHECK(forma_ui_ok(r), 416, "двойная запись успешна");
	CHECK(g_slot_a == forma_window_find_widget(window, "j_2"), 417,
		"финальное значение — последний виджет");
	/* Тот же слот дважды и отказ — обе журнальные записи обнуляют слот. */
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_twice_fail_build, .userdata = &g_slot_a}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT && g_slot_a == NULL, 418,
		"отказ обнулил переиспользованный слот");

	/* C6: OOM при расширении журнала — 33-й слот не пишется, узел отвергнут. */
	before = window->tree.count;
	for (size_t i = 0; i < 33; i++) g_slots[i] = (FormaWidget *)(uintptr_t)(i + 1);
	g_journal_oom = true;
	forma_ui_alloc_hook = forma_test_journal_oom;
	r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_out_fill_build}));
	forma_ui_alloc_hook = NULL;
	g_journal_oom = false;
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 457, "ERR_COMPONENT на OOM");
	/* Адрес виджета не остаётся ни в одном слоте: зарегистрированные
	 * обнулены журналом, отказный — защитным clear_out на пути отказа
	 * самого add (запись *out до регистрации не происходит). */
	bool all_null = true;
	for (size_t i = 0; i < 33; i++) if (g_slots[i] != NULL) all_null = false;
	CHECK(all_null, 458, "зарегистрированные обнулены, нерегистрированный не тронут");
	CHECK(window->tree.count == before && window->ui_out_slots == NULL, 459,
		"откатанное содержимое уничтожено, журнал освобождён");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7b2. FUI-04 (R1): откат отменяется, если в хвосте предсуществующий --- */

/* Колбэк пристёгивает предсуществующий (до-снапшотный) detached-виджет в
 * хвост детей parent и падает: хвостовой кандидат с ObjectId ниже
 * watermark — уничтожение отменено, дерево остаётся как после колбэка,
 * diag value=4. */
static FormaUIResult forma_test_reparent_fail_build(FormaWidget *parent, void *userdata) {
	FormaWidget *old = userdata;
	if (!forma_widget_add(parent, old))
		return (FormaUIResult){.error = FORMA_UI_ERR_ADD, .kind = FORMA_UI_COMPONENT,
			.depth = 0, .child_index = 0, .root = NULL};
	FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("cb"), .name = forma_string("r1_cb")));
	if (!forma_ui_ok(r)) return r;
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

/* Колбэк явно удаляет предсуществующего ребёнка (отложенно) и падает:
 * обход baseline расходится со снапшотом — откат содержимого отменён
 * (diag value=2), но собственное удаление колбэка исполняется на commit:
 * границы декларативного отката и побочных эффектов колбэка разделены. */
static FormaUIResult forma_test_delete_then_fail_build(FormaWidget *parent, void *userdata) {
	(void)parent;
	FormaWidget *old = userdata;
	if (!forma_widget_delete(old))
		return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
			.depth = 0, .child_index = 0, .root = NULL};
	return (FormaUIResult){.error = FORMA_UI_ERR_CREATE, .kind = FORMA_UI_LABEL,
		.depth = 0, .child_index = 0, .root = NULL};
}

static uint32_t forma_test_rollback_diag_value(void) {
	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	uint32_t value = 0;
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_UI_BUILD_ROLLBACK)
			value = recs[i].value;
	return value;
}

static int test_component_reparent_abort(void) {
	FormaWindow *window = forma_test_window("ui r1 abort");
	CHECK(window != NULL, 480, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 481, "root");

	FormaWidget *old = forma_label_create(window, forma_label_config(.text = forma_string("old"), .name = forma_string("r1_old")));
	CHECK(old != NULL, 482, "предсуществующий создан detached (id < watermark)");
	size_t before = window->tree.count;

	FormaUIResult r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_reparent_fail_build, .userdata = old}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 483, "ERR_COMPONENT");
	CHECK(forma_window_find_widget(window, "r1_old") == old, 484,
		"предсуществующий виджет выжил (откат отменён)");
	CHECK(forma_window_find_widget(window, "r1_cb") != NULL &&
		window->tree.count == before + 1, 485,
		"содержимое колбэка живо: дерево как после колбэка");
	CHECK(forma_test_rollback_diag_value() == 4, 486, "diag value=4");

	forma_window_destroy(window);
	return 0;
}

static int test_component_mismatch_abort(void) {
	FormaWindow *window = forma_test_window("ui r1 mismatch");
	CHECK(window != NULL, 487, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 488, "root");

	FormaWidget *old = forma_label_create(window, forma_label_config(.text = forma_string("old"), .name = forma_string("r1_del")));
	CHECK(old != NULL && forma_widget_add(root, old), 489, "предсуществующий пристёгнут");

	FormaUIResult r = forma_ui_add(root, FuiComponent(&(const FormaUIComponent){
		.build = forma_test_delete_then_fail_build, .userdata = old}));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 490, "ERR_COMPONENT");
	/* Собственный effect колбэка исполняется: удаление — отложенное, но
	 * штатное (commit scope), откат содержимого здесь не при чём. */
	CHECK(forma_window_find_widget(window, "r1_del") == NULL, 491,
		"явное удаление колбэка исполнено");
	CHECK(forma_test_rollback_diag_value() == 2, 492, "diag value=2: рассогласование обхода");

	forma_window_destroy(window);
	return 0;
}

/* --- 7c. FUI-06: find_widget не возвращает pending-delete виджеты ---------- */

static bool g_find_live_hit;
static bool g_find_pending_visible;

static FormaUIResult forma_test_find_pending_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaWindow *window = parent->window;
	FormaUIResult r = forma_ui_add(parent, FuiLabel(.text = forma_string("p"), .name = forma_string("pend")));
	if (!forma_ui_ok(r)) return r;
	FormaWidget *w = forma_window_find_widget(window, "pend");
	g_find_live_hit = w == r.root;
	if (!forma_widget_delete(w)) return r;
	/* delete отложен scope'ом сессии: имя занято, но виджет уже невалиден. */
	g_find_pending_visible = forma_window_find_widget(window, "pend") != NULL;
	return forma_ui_success();
}

static int test_find_widget_pending(void) {
	FormaWindow *window = forma_test_window("ui find pending");
	CHECK(window != NULL, 430, "create window");

	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(FuiComponent(&(const FormaUIComponent){
			.build = forma_test_find_pending_build}))));
	CHECK(forma_ui_ok(r), 431, "build ok");
	CHECK(g_find_live_hit, 432, "живой виджет находится");
	CHECK(!g_find_pending_visible, 433, "pending-delete не возвращается");
	CHECK(forma_window_find_widget(window, "pend") == NULL, 434, "после коммита нет");

	/* имя освободилось на коммите — уникальность позволяет повтор */
	FormaWidget *root = forma_window_get_root(window);
	CHECK(root != NULL, 435, "root");
	r = forma_ui_add(root, FuiLabel(.text = forma_string("again"), .name = forma_string("pend")));
	CHECK(forma_ui_ok(r), 436, "имя выпущено на commit");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7d. FUI-27: повторный захват titlebar через границу компонента ------- */

static FormaUIResult forma_test_titlebar_card_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.meta_titlebar_self = forma_bool(true)));
}

static int test_titlebar_component_claim(void) {
	FormaWindow *window = forma_test_window("ui titlebar claim");
	CHECK(window != NULL, 440, "create window");

	/* outer сессия уже объявила titlebar (root) — повтор из колбэка rejected */
	FormaWidget *root_out = NULL;
	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.meta_titlebar_self = forma_bool(true), .out = &root_out,
		FuiChildren(FuiComponent(&(const FormaUIComponent){
			.build = forma_test_titlebar_card_build}))));
	CHECK(r.error == FORMA_UI_ERR_COMPONENT, 441, "повторный захват отклонён");
	CHECK(root_out == NULL, 442, ".out очищен");
	CHECK(forma_window_get_root(window) == NULL, 443, "окно без корня (откат)");
	CHECK(forma_window_get_custom_titlebar(window) == NULL, 444, "titlebar сброшен откатом");
	CHECK(window->tree.count == 0, 445, "без остатков");

	/* сборка, где объявление ровно одно, проходит */
	r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.meta_titlebar_self = forma_bool(true),
		FuiChildren(FuiLabel(.text = forma_string("content")))));
	CHECK(forma_ui_ok(r), 446, "единичное объявление живо");
	FormaWidget *first = forma_window_get_custom_titlebar(window);
	CHECK(first != NULL, 447, "titlebar назначен");

	/* отдельный вызов перекрывает прежний — replace-семантика сохранена */
	r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.meta_titlebar_self = forma_bool(true)));
	CHECK(forma_ui_ok(r), 448, "replace в другом вызове");
	CHECK(forma_window_get_custom_titlebar(window) != NULL &&
		forma_window_get_custom_titlebar(window) != first, 449, "новый titlebar");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7e. FUI-07: depth отказа forma_ui_add — относительно корня вызова ---- */

static FormaUIResult g_probe_result;

static FormaUIResult forma_test_depth_probe_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	/* Без .out: зонду достаточно геометрии отказа (ERR_KIND); journal-слоты
	 * (FUI-05/V-A) здесь не нужны и только замусорили бы проверку. */
	g_probe_result = forma_ui_add(parent, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("a")),
			(&(const FormaUINode){.kind = (FormaUIKind)9999, .box = NULL}))));
	/* Зонд не валит сессию: результат сохранён, колбэк успешен. */
	return forma_ui_success();
}

static int test_add_depth_relative(void) {
	FormaWindow *window = forma_test_window("ui depth relative");
	CHECK(window != NULL, 450, "create window");

	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(FuiComponent(&(const FormaUIComponent){
			.build = forma_test_depth_probe_build}))));
	CHECK(forma_ui_ok(r), 451, "build ок (зонд изолирован)");
	CHECK(g_probe_result.error == FORMA_UI_ERR_KIND, 452, "ERR_KIND из вложенного add");
	/* От корня вызова вложенного add: node=0, bad child=1 (абсолют сессии дал бы 3). */
	CHECK(g_probe_result.depth == 1, 453, "depth относителен корня вызова");
	CHECK(g_probe_result.child_index == 1, 454, "child_index");

	/* верхний add (base=0) уже был относителен — sanity */
	FormaWidget *root = forma_window_get_root(window);
	CHECK(root != NULL, 455, "root");
	r = forma_ui_add(root, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(FuiLabel(.text = forma_string("b")),
			(&(const FormaUINode){.kind = (FormaUIKind)9999, .box = NULL}))));
	CHECK(r.error == FORMA_UI_ERR_KIND && r.depth == 1, 456, "base=0 без изменений");

	forma_window_destroy(window);
	return 0;
}

/* --- 7f. FUI-06/FUI-33: отказ popup в сессии — приведение в согласованное
 * состояние: ghost-содержимое недоступно по имени ещё до коммита --------- */

static bool g_popup_ghost_visible;

static FormaUIResult forma_test_popup_fail_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaWindow *window = parent->window;
	FormaWidget *slot = NULL;
	FormaUIResult err;
	/* bad button валит содержимое popup после материала label-ребёнка. */
	FormaPopup *p = forma_ui_popup(window, forma_popup_config(.close_on_escape = forma_bool(true)),
		FuiBox(
				.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(120.0f),
				.direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
				.out = &slot,
			FuiChildren(
				FuiLabel(.text = forma_string("ghost"), .name = forma_string("pghost")),
				FuiButton(.text = forma_string("x"), .name = forma_string("Bad Name")))),
		&err);
	g_popup_ghost_visible = p == NULL && err.error == FORMA_UI_ERR_CREATE &&
		forma_window_find_widget(window, "pghost") != NULL;
	return forma_ui_success();
}

static int test_popup_fail_consistency(void) {
	FormaWindow *window = forma_test_window("ui popup fail");
	CHECK(window != NULL, 460, "create window");
	const uint32_t base_count = window->tree.count;

	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(FuiComponent(&(const FormaUIComponent){
			.build = forma_test_popup_fail_build}))));
	CHECK(forma_ui_ok(r), 461, "сессия успешна (отказ изолирован в колбэке)");
	CHECK(!g_popup_ghost_visible, 462, "отказавший popup не оставляет призраков");
	CHECK(forma_window_find_widget(window, "pghost") == NULL, 463, "имя выпущено");
	/* FUI-33 доказательство уничтожения (не маскировки): ghost-метка была
	 * ребёнком хоста, хост ушёл в deferred-очередь (forma_popup_destroy →
	 * forma_tree_remove в активной сессии), коммит внешнего scope обязан
	 * освободить subtree физически — счётчик дерева возвращается к базе
	 * +1 (единственный переживший узел — root-box этой секции), а узел-слот
	 * и имя переиспользуются. */
	CHECK(window->tree.count == base_count + 1, 464, "subtree освобождён коммитом");
	FormaWidget *root_w = forma_window_get_root(window);
	CHECK(root_w != NULL, 465, "root жив");
	FormaWidget *reborn = forma_label_create(window, forma_label_config(.text = forma_string("reborn")));
	CHECK(reborn != NULL, 466, "label для переиспользования имени");
	CHECK(forma_widget_set_name(reborn, "pghost"), 467, "имя снова свободно");
	CHECK(forma_widget_add(root_w, reborn), 468, "attach переименованного");
	CHECK(forma_window_find_widget(window, "pghost") == reborn, 469, "новая привязка имени");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 7g. FUI-37: отказ создания root/установки в build очищает .out,
 * прежнее дерево сохраняет --------------------------------------------- */

static int test_build_create_fail_out_cleared(void) {
	FormaWindow *window = forma_test_window("ui create fail out");
	CHECK(window != NULL, 470, "create window");

	FormaWidget *root_out = NULL;
	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.out = &root_out,
		FuiChildren(FuiLabel(.text = forma_string("keep")))));
	CHECK(forma_ui_ok(r) && root_out != NULL, 471, "первый build");
	FormaWidget *old_root = root_out;

	/* OOM корня при create: заполняем nodes до ёмкости (иначе рост не
	 * произойдёт и хук не сработает — паттерн test_oom_add), затем
	 * forma_tree_alloc_hook валит регистрацию первого узла второго build. */
	static FormaWidget *filler[128];
	size_t filler_count = 0;
	while (window->tree.nodes_count < window->tree.nodes_capacity && filler_count < 128) {
		FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("f")));
		CHECK(label != NULL && forma_widget_add(old_root, label), 477, "filler");
		filler[filler_count++] = label;
	}
	(void)filler;
	CHECK(window->tree.nodes_count == window->tree.nodes_capacity, 478, "граница ёмкости");
	const uint32_t old_count = window->tree.count;
	forma_tree_alloc_hook = forma_test_fail_alloc;
	FormaUIResult r2 = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(10.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.out = &root_out,
		FuiChildren(FuiLabel(.text = forma_string("second"), .out = &root_out))));
	forma_tree_alloc_hook = NULL;
	CHECK(r2.error == FORMA_UI_ERR_CREATE, 472, "ERR_CREATE при OOM");
	CHECK(root_out == NULL, 473, "FUI-37: .out очищен при отказе build");
	CHECK(forma_window_get_root(window) == old_root, 474, "отказ до установки корня прежнее дерево не трогает");
	CHECK(window->tree.count == old_count, 475, "без остатков");

	/* восстановление: повторный build проходит */
	r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.out = &root_out,
		FuiChildren(FuiLabel(.text = forma_string("third")))));
	CHECK(forma_ui_ok(r) && root_out != NULL && root_out != old_root, 476, "восстановление");

	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* --- 8a. S07: колбэки компонент не подрывают активную сборку --------------- */
/* Компонент удаляет собственного родителя: delete откладывается scope'ом
 * сессии, walker обязан заметить потерю родителя и откатить сборку.
 * FUI-17: колбэк вернул успех — код не ERR_COMPONENT, а «установка корня
 * не удержана» (потерян корень окна). */
static FormaUIResult forma_test_parent_deleter_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	forma_widget_delete(parent);
	return forma_ui_success();
}

static int test_component_deletes_parent(void) {
	FormaWindow *window = forma_test_window("ui component deletes parent");
	CHECK(window != NULL, 300, "create window");

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_parent_deleter_build}))));
	CHECK(result.error == FORMA_UI_ERR_ROOT_INSTALL, 301, "ERR_ROOT_INSTALL (FUI-17)");
	CHECK(result.root == NULL, 302, "result.root NULL");
	CHECK(forma_window_get_root(window) == NULL, 303, "окно без корня");
	CHECK(window->tree.count == 0, 304, "отложенное удаление закоммичено");

	forma_window_destroy(window);
	return 0;
}

/* --- 8a2. FUI-17: колбэк вернул успех, но жертва потеряна ------------------ */
static FormaWidget *g_fui17_victim;
static FormaWidget **g_fui17_slot;

static FormaUIResult forma_test_fui17_victim_deleter(FormaWidget *parent, void *userdata) {
	(void)parent; (void)userdata;
	forma_widget_delete(g_fui17_victim);
	return forma_ui_success();
}

/* Удаление корня через .out-слот: build присваивает .out до обхода детей,
 * поэтому к моменту колбэка указатель на корень уже жив. */
static FormaUIResult forma_test_fui17_root_deleter(FormaWidget *parent, void *userdata) {
	(void)parent; (void)userdata;
	forma_widget_delete(*g_fui17_slot);
	return forma_ui_success();
}

/* Последняя UI_BUILD_ROLLBACK-запись с value==5 (потеря victim успешным
 * колбэком) присутствует в журнале. */
static int forma_test_fui17_has_loss_record(void) {
	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_UI_BUILD_ROLLBACK && recs[i].value == 5)
			return 1;
	return 0;
}

/* Глубокий компонент удаляет корень (не своего parent): обход отвержает
 * цепочку generic ERR_ADD, терминал сборки эскалирует до ROOT_INSTALL. */
static int test_fui17_deep_root_loss(void) {
	FormaWindow *window = forma_test_window("fui17 deep root loss");
	CHECK(window != NULL, 500, "create window");
	FormaWidget *root_out = NULL;
	g_fui17_slot = &root_out;

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.out = &root_out,
		FuiChildren(FuiBox(
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
				.direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiComponent(&(const FormaUIComponent){
					.build = forma_test_fui17_root_deleter}))))));
	CHECK(result.error == FORMA_UI_ERR_ROOT_INSTALL, 501, "ROOT_INSTALL при глубокой потере корня");
	CHECK(result.root == NULL, 502, "result.root NULL");
	CHECK(window->tree.count == 0, 503, "поддерево закоммичено в удаление");
	CHECK(forma_test_fui17_has_loss_record(), 504, "diag: rollback value=5");

	forma_window_destroy(window);
	return 0;
}

/* add: колбэк под промежуточным боксом удаляет аргумент parent — код
 * ERR_ADD (родитель недоступен), не ERR_COMPONENT. */
static int test_fui17_add_parent_loss(void) {
	FormaWindow *window = forma_test_window("fui17 add parent loss");
	CHECK(window != NULL, 505, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 506, "root");
	FormaWidget *container = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.name = forma_string("fui17_container"), .padding = forma_padding(0.0f),
		.spacing = forma_spacing(0.0f), .direction = FORMA_DIRECTION_VERTICAL));
	CHECK(container != NULL && forma_widget_add(root, container), 507, "container");

	g_fui17_victim = container;
	FormaUIResult r = forma_ui_add(container, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_fui17_victim_deleter}))));
	CHECK(r.error == FORMA_UI_ERR_ADD, 508, "ERR_ADD при потере родителя");
	CHECK(forma_window_find_widget(window, "fui17_container") == NULL, 509, "container удалён");
	CHECK(window->tree.count == 1, 510, "subtree контейнера вычищена");
	CHECK(forma_test_fui17_has_loss_record(), 511, "diag: rollback value=5");

	forma_window_destroy(window);
	return 0;
}

/* popup: контент-компонент удаляет хоста — NULL и out_error ERR_ADD. */
static int test_fui17_popup_host_loss(void) {
	FormaWindow *window = forma_test_window("fui17 popup host loss");
	CHECK(window != NULL, 512, "create window");

	FormaUIResult err;
	FormaPopup *popup = forma_ui_popup(window, forma_popup_config(.close_on_escape = forma_bool(true)),
		FuiComponent(&(const FormaUIComponent){
			.build = forma_test_parent_deleter_build}), &err);
	CHECK(popup == NULL, 513, "popup отклонён");
	CHECK(err.error == FORMA_UI_ERR_ADD, 514, "ERR_ADD при потере хоста");
	CHECK(forma_test_fui17_has_loss_record(), 515, "diag: rollback value=5");

	forma_window_destroy(window);
	return 0;
}

/* Саморекурсивная компонента: каждый уровень продолжает общий бюджет
 * сессии; на FORMA_UI_MAX_DEPTH рекурсия разворачивается ERR_COMPONENT
 * без переполнения стека. */
static FormaUIResult forma_test_self_recursive_build(FormaWidget *parent, void *userdata);

static const FormaUIComponent forma_test_self_recursive = {
	.build = forma_test_self_recursive_build};

static FormaUIResult forma_test_self_recursive_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, FuiComponent(&forma_test_self_recursive));
}

static int test_component_recursion_bounded(void) {
	FormaWindow *window = forma_test_window("ui component recursion");
	CHECK(window != NULL, 310, "create window");

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiComponent(&forma_test_self_recursive))));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 311, "рекурсия упёрлась в бюджет");
	CHECK(forma_window_get_root(window) == NULL, 312, "окно без корня");
	CHECK(window->tree.count == 0, 313, "без остатков");
	CHECK(window->ui_build_depth == 0, 314, "бюджет сессии обнулён");

	forma_window_destroy(window);
	return 0;
}

/* Вложенный forma_ui_build подменой корня отклоняется (ERR_ROOT_INSTALL),
 * внешняя сборка продолжается. */
static FormaUIResult forma_test_nested_build(FormaWidget *parent, void *userdata) {
	(void)parent;
	FormaUIError *inner = userdata;
	FormaUIResult result = forma_ui_build(parent->window, FuiBox(
			.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	*inner = result.error;
	return forma_ui_success();
}

static int test_build_inside_build_rejected(void) {
	FormaWindow *window = forma_test_window("ui nested build");
	CHECK(window != NULL, 320, "create window");

	FormaUIError inner = FORMA_UI_OK;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_nested_build, .userdata = &inner}))));
	CHECK(forma_ui_ok(result), 321, "внешняя сборка прошла");
	CHECK(inner == FORMA_UI_ERR_ROOT_INSTALL, 322, "внутренний build отклонён");
	CHECK(window->tree.count == 1, 323, "только корень");
	CHECK(window->ui_build_depth == 0, 324, "бюджет сессии обнулён");

	forma_window_destroy(window);
	return 0;
}

/* forma_window_destroy из колбэка откладывается до конца сессии; сборка
 * после этого проваливается, повторный destroy доразрушает окно. */
static FormaUIResult forma_test_destroy_inside_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	forma_window_destroy(parent->window);
	return forma_ui_success();
}

static int test_destroy_inside_build_deferred(void) {
	FormaWindow *window = forma_test_window("ui destroy inside build");
	CHECK(window != NULL, 330, "create window");

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiComponent(&(const FormaUIComponent){
				.build = forma_test_destroy_inside_build}))));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 331, "сборка провалена");
	CHECK(window->destroy_pending, 332, "уничтожение отложено");
	CHECK(!forma_window_is_open(window), 333, "окно закрыто");
	forma_window_destroy(window);
	return 0;
}

/* --- 8b. F1: уничтожение staged-виджета под активной сессией --------------- */

/* F1: forma_widget_destroy staged-родителя из component-колбэка обязан
 * отклоняться, пока сессия сборки удерживает его указатель (фреймы walker'а
 * и колбэков). Немедленное освобождение рвало ссылки walker'а — UAF в
 * forma_ui_parent_valid. */

static FormaWidget *g_f1_staged;
static FormaWidget *g_f1_scratch;
static bool g_f1_destroy_ret;

/* Компонент уничтожает своего staged-родителя и возвращает успех. */
static FormaUIResult forma_test_staged_destroyer_ok(FormaWidget *parent, void *userdata) {
	(void)userdata;
	g_f1_destroy_ret = forma_widget_destroy(parent);
	/* F1, blanket-контракт: любой staged-виджет уничтожается в сессии
	 * одинаково — отклонением, независимо от того, удерживает ли его
	 * walker. */
	(void)forma_widget_destroy(g_f1_scratch);
	return forma_ui_success();
}

/* Тот же сценарий с возвращением неудачи. */
static FormaUIResult forma_test_staged_destroyer_fail(FormaWidget *parent, void *userdata) {
	(void)userdata;
	g_f1_destroy_ret = forma_widget_destroy(parent);
	return (FormaUIResult){.error = FORMA_UI_ERR_COMPONENT};
}

/* Вложенные компоненты: внутренняя уничтожает staged-предка, удерживаемого
 * фреймами обоих уровней walker'а. */
static FormaUIResult forma_test_staged_destroyer_nested_inner(FormaWidget *parent, void *userdata) {
	(void)parent;
	(void)userdata;
	g_f1_destroy_ret = forma_widget_destroy(g_f1_staged);
	return forma_ui_success();
}

static FormaUIResult forma_test_staged_destroyer_nested_outer(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaUIResult inner = forma_ui_add(parent, FuiComponent(
		&(const FormaUIComponent){.build = forma_test_staged_destroyer_nested_inner}));
	if (!forma_ui_ok(inner)) return inner;
	/* Родитель внутреннего ui_add — тот же staged-верх: жив после колбэка. */
	return parent->window ? forma_ui_success() : (FormaUIResult){.error = FORMA_UI_ERR_COMPONENT};
}

static int test_staged_destroy_in_session_ok(void) {
	FormaWindow *window = forma_test_window("ui staged destroy ok");
	CHECK(window != NULL, 350, "create window");

	g_f1_staged = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)));
	g_f1_scratch = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(5.0f), .size.height = forma_size_fixed(5.0f)));
	CHECK(g_f1_staged && g_f1_scratch, 351, "staged tops");

	FormaUIResult result = forma_ui_add(g_f1_staged, FuiComponent(
		&(const FormaUIComponent){.build = forma_test_staged_destroyer_ok}));
	CHECK(forma_ui_ok(result), 352, "сессия прошла: walker не потерял родителя");
	CHECK(!g_f1_destroy_ret, 353, "destroy staged-родителя отклонён в сессии");
	CHECK(g_f1_staged->window == window, 354, "родитель жив после колбэка");
	CHECK(g_f1_scratch->window == window, 355, "второй staged-верх жив (blanket-отказ)");

	/* Отказ в журнале: WIDGET_DESTROY_FAILED/LIFECYCLE по id цели. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 356, "diag error recorded");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED, 357, "diag reason");
	CHECK(err.record.value == (uint32_t)FORMA_DIAG_CAUSE_LIFECYCLE, 358, "diag cause");
	CHECK(err.record.object_id == forma_object_id(&g_f1_scratch->object), 359, "diag object id (последний отказ)");

	/* Дерево: оба узла живы, staged-верх не изменился. */
	CHECK(forma_tree_find(&window->tree, forma_object_id(&g_f1_staged->object)) != FORMA_NODE_INVALID,
		360, "node родителя жив");
	CHECK(window->tree.count == 2, 361, "без остатков сессии");

	/* После завершения сессии уничтожение обоих штатно. */
	CHECK(forma_widget_destroy(g_f1_scratch), 362, "destroy после сессии");
	CHECK(forma_widget_destroy(g_f1_staged), 363, "destroy родителя после сессии");
	CHECK(window->tree.count == 0, 364, "дерево чисто");

	forma_window_destroy(window);
	return 0;
}

static int test_staged_destroy_in_session_failure(void) {
	FormaWindow *window = forma_test_window("ui staged destroy fail");
	CHECK(window != NULL, 370, "create window");

	g_f1_staged = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)));
	CHECK(g_f1_staged != NULL, 371, "staged top");

	FormaUIResult result = forma_ui_add(g_f1_staged, FuiComponent(
		&(const FormaUIComponent){.build = forma_test_staged_destroyer_fail}));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 372, "ERR_COMPONENT проброшен");
	CHECK(!g_f1_destroy_ret, 373, "destroy отклонён и при неудачном колбэке");
	CHECK(g_f1_staged->window == window, 374, "родитель жив: откат без UAF");
	CHECK(window->tree.count == 1, 375, "staged-верх остался");

	CHECK(forma_widget_destroy(g_f1_staged), 376, "destroy после сессии");
	forma_window_destroy(window);
	return 0;
}

static int test_nested_component_staged_destroy(void) {
	FormaWindow *window = forma_test_window("ui nested staged destroy");
	CHECK(window != NULL, 380, "create window");

	g_f1_staged = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)));
	CHECK(g_f1_staged != NULL, 381, "staged top");

	FormaUIResult result = forma_ui_add(g_f1_staged, FuiComponent(
		&(const FormaUIComponent){.build = forma_test_staged_destroyer_nested_outer}));
	CHECK(forma_ui_ok(result), 382, "оба уровня walker'а прошли без UAF");
	CHECK(!g_f1_destroy_ret, 383, "destroy staged-предка отклонён на внутреннем уровне");
	CHECK(g_f1_staged->window == window, 384, "staged-предок жив для обоих фреймов");
	CHECK(window->tree.count == 1, 385, "вложенная сессия без остатков");

	CHECK(forma_widget_destroy(g_f1_staged), 386, "destroy после сессии");
	forma_window_destroy(window);
	return 0;
}

/* Существующее поведение вне сессий: destroy staged-верха нерекурсивен,
 * дети становятся самостоятельными staged-верхами. */
static int test_staged_destroy_promotes_children(void) {
	FormaWindow *window = forma_test_window("ui staged destroy promote");
	CHECK(window != NULL, 390, "create window");

	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 391, "root");

	FormaWidget *parent = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f)));
	FormaWidget *child_a = forma_label_create(window, forma_label_config(.text = forma_string("a")));
	FormaWidget *child_b = forma_label_create(window, forma_label_config(.text = forma_string("b")));
	CHECK(parent && child_a && child_b, 392, "staged subtree");
	CHECK(forma_widget_add(parent, child_a) && forma_widget_add(parent, child_b),
		393, "compose staged subtree");

	FormaNodeIndex parent_node = forma_tree_find(&window->tree, forma_object_id(&parent->object));
	FormaNodeIndex a_node = forma_tree_find(&window->tree, forma_object_id(&child_a->object));
	/* ObjectId захватывается до destroy: после free widget'а читать
	 * forma_object_id(&parent->object) нельзя (UAF). */
	FormaObjectId parent_id = forma_object_id(&parent->object);
	CHECK(forma_tree_parent(&window->tree, a_node) == parent_node, 394, "children linked under staged parent");

	CHECK(forma_widget_destroy(parent), 395, "staged destroy вне сессии");
	CHECK(forma_tree_find(&window->tree, parent_id) == FORMA_NODE_INVALID,
		396, "parent node released");
	CHECK(forma_tree_find(&window->tree, forma_object_id(&child_a->object)) != FORMA_NODE_INVALID &&
		forma_tree_find(&window->tree, forma_object_id(&child_b->object)) != FORMA_NODE_INVALID,
		397, "promoted children alive");
	CHECK(forma_tree_parent(&window->tree, a_node) == FORMA_NODE_INVALID, 398, "child_a — новый staged-верх");

	/* Продвиженные дети работоспособны: child_a линкуется в active topology
	 * и виден после render, child_b уничтожается как staged-верх. */
	CHECK(forma_widget_add(root, child_a), 399, "attach promoted child");
	forma_window_render(window);
	CHECK(forma_tree_is_visible(&window->tree, a_node), 400, "promoted child visible");
	CHECK(forma_widget_destroy(child_b), 401, "second promoted child destroyable");

	forma_window_destroy(window);
	return 0;
}

/* Рекурсивная цепь popup->component->popup ограничена тем же бюджетом;
 * popup'ы неудавшихся уровней уничтожаются, дерево и бюджет чисты. */
static const FormaUIComponent forma_test_popup_recurse;

static FormaUIResult forma_test_popup_recurse_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaUIResult err;
	FormaPopup *nested = forma_ui_popup(parent->window,
		forma_popup_config(.modal = forma_bool(false)),
		FuiComponent(&forma_test_popup_recurse), &err);
	if (nested) (void)forma_popup_destroy(nested);
	return err;
}

static const FormaUIComponent forma_test_popup_recurse = {
	.build = forma_test_popup_recurse_build};

static int test_popup_recursion_bounded(void) {
	FormaWindow *window = forma_test_window("ui popup recursion");
	CHECK(window != NULL, 340, "create window");

	FormaUIResult err;
	FormaPopup *popup = forma_ui_popup(window,
		forma_popup_config(.close_on_outside_click = forma_bool(false)),
		FuiComponent(&forma_test_popup_recurse), &err);
	CHECK(popup == NULL, 341, "рекурсивный popup отклонён");
	CHECK(err.error == FORMA_UI_ERR_COMPONENT, 342, "ERR_COMPONENT после размотки");
	CHECK(window->tree.count == 0, 343, "popup-деревья вычищены");
	CHECK(window->ui_build_depth == 0, 344, "бюджет сессии восстановлен");

	forma_window_destroy(window);
	return 0;
}

/* --- 9. Повторный build заменяет корень ----------------------------------- */

static int test_repeat_build(void) {
	FormaWindow *window = forma_test_window("ui repeat");
	CHECK(window != NULL, 110, "create window");

	FormaWidget *first_root = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &first_root));
	CHECK(forma_ui_ok(result) && first_root != NULL, 111, "первый build");
	CHECK(window->tree.count == 1, 112, "tree.count 1");

	FormaWidget *second_root = NULL;
	result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &second_root,
		FuiChildren(
			FuiLabel(.text = forma_string("second")))));
	CHECK(forma_ui_ok(result), 113, "второй build");
	CHECK(second_root != NULL && second_root != first_root, 114, "новый корень");
	CHECK(forma_window_get_root(window) == second_root, 115, "get_root");
	CHECK(window->tree.count == 2, 116, "старое дерево уничтожено");

	forma_window_destroy(window);
	return 0;
}

/* --- 10. OOM подписок при build: ERR_EVENT и полный откат ----------------- */

static int test_oom_build_rollback(void) {
	FormaWindow *window = forma_test_window("ui oom build");
	CHECK(window != NULL, 120, "create window");

	FormaWidget *root = NULL;
	FormaWidget *child1 = NULL;

	forma_widget_subscription_alloc_hook = forma_test_fail_alloc;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiLabel(.text = forma_string("a"),
				FuiEvents(.on_move = forma_test_record_cb)),
			FuiLabel(.text = forma_string("b"),
				FuiEvents(.on_move = forma_test_record_cb),
				.out = &child1))));
	forma_widget_subscription_alloc_hook = NULL;

	CHECK(result.error == FORMA_UI_ERR_EVENT, 121, "ERR_EVENT");
	CHECK(result.kind == FORMA_UI_LABEL && result.depth == 1 && result.child_index == 0,
		122, "диагностика: первый child с подпиской");
	CHECK(root == NULL && child1 == NULL, 123, ".out очищены");
	CHECK(forma_window_get_root(window) == NULL, 124, "окно без корня");
	CHECK(window->tree.count == 0, 125, "без остатков");

	/* повтор после восстановления памяти */
	result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("ok")))));
	CHECK(forma_ui_ok(result), 126, "повторный build");
	CHECK(window->tree.count == 2, 127, "tree.count 2");

	forma_window_destroy(window);
	return 0;
}

/* --- 11. OOM дерева при forma_ui_add: ERR_ADD без остатков ---------------- */

static int test_oom_add(void) {
	FormaWindow *window = forma_test_window("ui oom add");
	CHECK(window != NULL, 130, "create window");

	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 131, "root");
	const uint32_t baseline = 1 + window->tree.count - window->tree.count;
	(void)baseline;
	CHECK(window->tree.count == 1, 132, "tree.count 1");

	/* Заполняем nodes до ёмкости, чтобы следующий attach обязан был расти:
	 * без этого хук может не сработать из-за свободных слотов. */
	static FormaWidget *filler[128];
	size_t filler_count = 0;
	while (window->tree.nodes_count < window->tree.nodes_capacity && filler_count < 128) {
		FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("f")));
		CHECK(label != NULL, 133, "filler create");
		CHECK(forma_widget_add(root, label), 134, "filler add");
		filler[filler_count++] = label;
	}
	CHECK(window->tree.nodes_count == window->tree.nodes_capacity, 135, "граница ёмкости");

	forma_tree_alloc_hook = forma_test_fail_alloc;
	FormaWidget *out = (FormaWidget *)&window->tree;
	FormaUIResult result = forma_ui_add(root, FuiLabel(
		.text = forma_string("oom"), .out = &out));
	forma_tree_alloc_hook = NULL;

	/* A1: рост nodes аллоцирует регистрация узла при forma_widget_init —
	 * отказ OOM возникает в forma_ui_create (ERR_CREATE), а не в add. */
	CHECK(result.error == FORMA_UI_ERR_CREATE, 136, "ERR_CREATE");
	CHECK(out == NULL, 137, ".out очищен");
	CHECK(window->tree.count == 1 + filler_count, 138, "без остатков");

	/* чистим fillers и повторяем */
	for (size_t i = 0; i < filler_count; i++)
		CHECK(forma_widget_delete(filler[i]), 139, "filler delete");
	CHECK(window->tree.count == 1, 140, "tree.count 1");

	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("ok"), .out = &out));
	CHECK(forma_ui_ok(result) && out != NULL, 141, "повторный add");
	CHECK(window->tree.count == 2, 142, "tree.count 2");

	forma_window_destroy(window);
	return 0;
}

/* --- 12. Невалидная конфигурация в глубине: ERR_CREATE и откат ------------ */

static int test_rollback_bad_config(void) {
	FormaWindow *window = forma_test_window("ui bad config");
	CHECK(window != NULL, 150, "create window");

	FormaWidget *root = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiLabel(.text = forma_string("ok")),
			FuiButton(.text = forma_string("x"), .name = forma_string("Bad Name")))));
	CHECK(result.error == FORMA_UI_ERR_CREATE, 151, "ERR_CREATE");
	CHECK(result.kind == FORMA_UI_BUTTON && result.depth == 1 && result.child_index == 1,
		152, "диагностика: второй child");
	CHECK(root == NULL, 153, ".out очищен");
	CHECK(forma_window_get_root(window) == NULL, 154, "окно без корня");
	CHECK(window->tree.count == 0, 155, "без остатков");

	result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("ok")),
			FuiButton(.text = forma_string("ok now")))));
	CHECK(forma_ui_ok(result), 156, "повторный build");
	CHECK(window->tree.count == 3, 157, "tree.count 3");

	forma_window_destroy(window);
	return 0;
}

/* --- 13. Невалидные аргументы и свойства ---------------------------------- */

static int test_invalid_arguments(void) {
	FormaWindow *window = forma_test_window("ui invalid");
	CHECK(window != NULL, 160, "create window");
	FormaWidget *root = forma_test_root(window);
	CHECK(root != NULL, 161, "root");

	/* build: NULL */
	FormaUIResult result = forma_ui_build(NULL, FuiBox(.size.width = forma_size_fill()));
	CHECK(result.error == FORMA_UI_ERR_NULL, 162, "NULL window");
	result = forma_ui_build(window, NULL);
	CHECK(result.error == FORMA_UI_ERR_NULL, 163, "NULL node");

	/* build: корень не Box/Float */
	result = forma_ui_build(window, FuiLabel(.text = forma_string("x")));
	CHECK(result.error == FORMA_UI_ERR_ROOT_KIND && result.kind == FORMA_UI_LABEL,
		164, "ROOT_KIND");

	/* add: NULL */
	result = forma_ui_add(NULL, FuiLabel(.text = forma_string("x")));
	CHECK(result.error == FORMA_UI_ERR_NULL, 165, "NULL parent");
	result = forma_ui_add(root, NULL);
	CHECK(result.error == FORMA_UI_ERR_NULL, 166, "NULL node");

	/* add: неизвестный kind */
	static const FormaUINode bad_kind = {.kind = (FormaUIKind)99};
	result = forma_ui_add(root, &bad_kind);
	CHECK(result.error == FORMA_UI_ERR_KIND && result.kind == (FormaUIKind)99,
		167, "ERR_KIND");

	/* add: конфигурация не задана — макросы всегда дают описание, промах
	 * CONFIG_MISSING достижим только ручным построением узла. */
	static const FormaUINode missing_cfg = {.kind = FORMA_UI_LABEL};
	result = forma_ui_add(root, &missing_cfg);
	CHECK(result.error == FORMA_UI_ERR_CONFIG_MISSING && result.kind == FORMA_UI_LABEL,
		168, "CONFIG_MISSING");

	/* add: компонент без build */
	static const FormaUIComponent missing_build = {.build = NULL};
	result = forma_ui_add(root, FuiComponent(&missing_build));
	CHECK(result.error == FORMA_UI_ERR_CONFIG_MISSING && result.kind == FORMA_UI_COMPONENT,
		169, "CONFIG_MISSING component");

	/* add: weight <= 0 отклонён setter'ом */
	result = forma_ui_add(root, FuiBox(
			.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(50.0f),
		.weight = forma_float(-1.0f)));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY && result.kind == FORMA_UI_BOX,
		170, "ERR_PROPERTY weight");

	/* add: NaN-позиция отклонена setter'ом */
	volatile float zero = 0.0f;
	float nan_value = (1.0f / (float)zero) - (1.0f / (float)zero);
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("x"),
		.pos_x = forma_pos_px(nan_value)));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY && result.kind == FORMA_UI_LABEL,
		171, "ERR_PROPERTY NaN pos");

	/* ни один отказ не оставил виджетов */
	CHECK(window->tree.count == 1, 172, "без остатков");
	CHECK(forma_window_get_root(window) == root, 173, "root жив");

	forma_window_destroy(window);
	return 0;
}

/* --- 14. Глубина: граница FORMA_UI_MAX_DEPTH ------------------------------ */

static FormaUINode g_deep_nodes[FORMA_UI_MAX_DEPTH + 1];
static FormaUIBoxNode g_deep_cfgs[FORMA_UI_MAX_DEPTH + 1];
static const FormaUINode *g_deep_items[FORMA_UI_MAX_DEPTH + 1][1];
static FormaUIChildren g_deep_children[FORMA_UI_MAX_DEPTH + 1];

static void forma_test_deep_init(void) {
	static bool ready;
	if (ready) return;
	ready = true;
	for (size_t i = 0; i <= FORMA_UI_MAX_DEPTH; i++) {
		g_deep_cfgs[i] = (FormaUIBoxNode){
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)};
		g_deep_nodes[i].kind = FORMA_UI_BOX;
		g_deep_nodes[i].box = &g_deep_cfgs[i];
		if (i < FORMA_UI_MAX_DEPTH) {
			g_deep_items[i][0] = &g_deep_nodes[i + 1];
			g_deep_children[i].items = g_deep_items[i];
			g_deep_children[i].count = 1;
			g_deep_cfgs[i].children = &g_deep_children[i];
		}
	}
}

static int test_deep_nesting(void) {
	forma_test_deep_init();
	FormaWindow *window = forma_test_window("ui deep");
	CHECK(window != NULL, 180, "create window");

	/* ровно MAX_DEPTH узлов (глубины 0..63) — допустимо */
	g_deep_cfgs[FORMA_UI_MAX_DEPTH - 1].children = NULL;
	FormaUIResult result = forma_ui_build(window, &g_deep_nodes[0]);
	CHECK(forma_ui_ok(result), 181, "глубина 64 допустима");
	CHECK(window->tree.count == FORMA_UI_MAX_DEPTH, 182, "tree.count 64");

	/* 65 узлов (глубины 0..64) — ERR_DEPTH на глубине 64 */
	g_deep_cfgs[FORMA_UI_MAX_DEPTH - 1].children = &g_deep_children[FORMA_UI_MAX_DEPTH - 1];
	result = forma_ui_build(window, &g_deep_nodes[0]);
	CHECK(result.error == FORMA_UI_ERR_DEPTH, 183, "ERR_DEPTH");
	CHECK(result.depth == FORMA_UI_MAX_DEPTH && result.child_index == 0, 184, "глубина отказа 64");
	CHECK(forma_window_get_root(window) == NULL, 185, "окно без корня");
	CHECK(window->tree.count == 0, 186, "без остатков");

	/* окно пригодно для дальнейшей работы */
	g_deep_cfgs[FORMA_UI_MAX_DEPTH - 1].children = NULL;
	result = forma_ui_build(window, &g_deep_nodes[0]);
	CHECK(forma_ui_ok(result), 187, "повторный build");

	forma_window_destroy(window);
	return 0;
}

/* --- 15. forma_ui_popup ---------------------------------------------------- */

static int test_popup(void) {
	FormaWindow *window = forma_test_window("ui popup");
	CHECK(window != NULL, 190, "create window");

	FormaWidget *label = NULL;
	FormaUIResult err;
	FormaPopup *popup = forma_ui_popup(window, forma_popup_config(.close_on_escape = forma_bool(true)),
		FuiBox(
				.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(200.0f),
				.direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("Popup"), .out = &label))),
		&err);
	CHECK(popup != NULL && forma_ui_ok(err), 191, "forma_ui_popup");
	CHECK(label != NULL, 192, ".out содержимого");
	CHECK(forma_popup_set_bounds(popup, 100.0f, 100.0f, 300.0f, 200.0f), 193, "set_bounds");
	forma_window_render(window);
	CHECK(forma_popup_destroy(popup), 194, "popup_destroy");

	/* неудача: невалидное имя кнопки -> ERR_CREATE, popup уничтожен, .out очищен */
	FormaWidget *out = (FormaWidget *)&window->tree;
	popup = forma_ui_popup(window, forma_popup_config(.close_on_outside_click = forma_bool(false)),
		FuiButton(.text = forma_string("x"), .name = forma_string("Bad Name"), .out = &out),
		&err);
	CHECK(popup == NULL, 195, "NULL при отказе");
	CHECK(err.error == FORMA_UI_ERR_CREATE && err.kind == FORMA_UI_BUTTON, 196, "диагностика");
	CHECK(out == NULL, 197, ".out очищен");
	CHECK(window->tree.count == 0, 198, "без остатков popup-дерева");

	/* NULL-аргументы */
	popup = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)), NULL, &err);
	CHECK(popup == NULL && err.error == FORMA_UI_ERR_NULL, 199, "NULL content");
	popup = forma_ui_popup(window, NULL, FuiLabel(.text = forma_string("x")), &err);
	CHECK(popup == NULL && err.error == FORMA_UI_ERR_NULL, 200, "NULL config");

	forma_window_destroy(window);
	return 0;
}

/* --- 16. RecyclerView из декларативного описания --------------------------- */

static FormaWidget *forma_test_recycler_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(.text = forma_string("")));
}

static void forma_test_recycler_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	static char buf[32];
	snprintf(buf, sizeof buf, "row %llu", (unsigned long long)index);
	forma_label_set(item, forma_label_config(.text = forma_string(buf)));
}

static int test_recycler(void) {
	FormaWindow *window = forma_test_window("ui recycler");
	CHECK(window != NULL, 210, "create window");

	FormaWidget *recycler = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiRecycler(
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(300.0f),
				.out = &recycler))));
	CHECK(forma_ui_ok(result) && recycler != NULL, 211, "forma_ui_build recycler");
	CHECK(window->tree.count == 2, 212, "tree.count 2");

	/* userdata = window: create-колбэк строит label в окне recycler. До rebase
	 * на Box проверка «tree.count > 2» выполнялась служебными viewport+spacer
	 * старого recycler; без них она честно требует материализованных записей. */
	FormaRecyclerTemplate template_ = {
		.template_id = 1,
		.create = forma_test_recycler_create,
		.bind = forma_test_recycler_bind,
		.userdata = window
	};
	CHECK(forma_recycler_add_template(recycler, &template_), 213, "add_template");
	CHECK(forma_recycler_set_count(recycler, 20), 214, "set_count");

	forma_window_render(window);
	/* экземпляры записей материализованы traversal'ом */
	CHECK(window->tree.count > 2, 215, "экземпляры созданы");

	forma_window_destroy(window);
	return 0;
}

/* --- 17. Структурные операции отклоняются во время dispatch ---------------- */

static FormaUIResult g_dispatch_add;
static FormaUIResult g_dispatch_build;
static FormaPopup *g_dispatch_popup;

static void forma_test_dispatch_click(FormaWidget *widget, void *userdata) {
	(void)userdata;
	FormaWindow *window = widget->window;
	FormaWidget *root = forma_window_find_widget(window, "dispatch_root");
	g_dispatch_add = forma_ui_add(root, FuiLabel(.text = forma_string("late")));
	g_dispatch_build = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	g_dispatch_popup = forma_ui_popup(window, forma_popup_config(.modal = forma_bool(false)),
		FuiLabel(.text = forma_string("late")), NULL);
}

static int test_dispatch_rejected(void) {
	FormaWindow *window = forma_test_window("ui dispatch");
	CHECK(window != NULL, 230, "create window");

	FormaWidget *root = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.name = forma_string("dispatch_root"),
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiButton(
				.text = forma_string("dispatch"), .size.height = forma_size_fixed(40.0f),
				.on_click = forma_test_dispatch_click))));
	CHECK(forma_ui_ok(result) && root != NULL, 231, "forma_ui_build");
	CHECK(window->tree.count == 2, 232, "tree.count 2");

	g_dispatch_add.error = FORMA_UI_OK;
	g_dispatch_build.error = FORMA_UI_OK;
	g_dispatch_popup = (FormaPopup *)window;

	forma_window_render(window);
	forma_test_push_motion(400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(1, true, 400.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 20.0f);
	forma_window_render(window);
	CHECK(g_dispatch_add.error != FORMA_UI_OK && g_dispatch_build.error != FORMA_UI_OK,
		233, "callback-и выполнены");

	CHECK(g_dispatch_add.error == FORMA_UI_ERR_ADD, 234, "add: ERR_ADD в кадре");
	CHECK(g_dispatch_add.kind == FORMA_UI_LABEL && g_dispatch_add.depth == 0 &&
		g_dispatch_add.child_index == 0, 235, "add: диагностика");
	CHECK(g_dispatch_build.error == FORMA_UI_ERR_ROOT_INSTALL, 236, "build: ERR_ROOT_INSTALL в кадре");
	CHECK(g_dispatch_popup == NULL, 237, "popup: NULL в кадре");
	CHECK(window->tree.count == 2, 238, "без остатков от отклонённых вызовов");

	/* вне dispatch те же операции работают */
	FormaUIResult after = forma_ui_add(root, FuiLabel(.text = forma_string("after")));
	CHECK(forma_ui_ok(after) && window->tree.count == 3, 239, "add вне кадра");

	forma_window_destroy(window);
	return 0;
}

/* --- 18. Узловое поле .font ------------------------------------------------ */

static FormaUIResult forma_test_plain_label_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, FuiLabel(
		.text = forma_string("inner"), .name = forma_string("font_inner")));
}

static int test_font_property(void) {
	FormaWindow *window = forma_test_window("ui font");
	CHECK(window != NULL, 240, "create window");

	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 24.0f);
	CHECK(font != NULL, 241, "load font");

	/* Назначение: .font -> forma_widget_set_font, виден через forma_widget_get_font. */
	FormaWidget *root = NULL;
	FormaWidget *label = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.font = forma_font_ref(font),
		.out = &root,
		FuiChildren(
			FuiLabel(.text = forma_string("Sized"),
				.font = forma_font_ref(font), .out = &label))));
	CHECK(forma_ui_ok(result), 242, "build с .font");
	CHECK(root != NULL && forma_widget_get_font(root) == font, 243, "font на Box");
	CHECK(label != NULL && forma_widget_get_font(label) == font, 244, "font на Label");

	/* Без .font: собственного шрифта нет, fallback остаётся на шрифт окна. */
	FormaWidget *plain = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("Plain"), .out = &plain));
	CHECK(forma_ui_ok(result), 245, "build без .font");
	CHECK(plain != NULL && forma_widget_get_font(plain) == NULL, 246, "fallback окна");

	/* COMPONENT: узловых полей у компонент-узла нет структурно (в
	 * FormaUIComponentNode нечего задавать), наследования .font нет:
	 * содержимое компонента собирается своими дескрипторами. */
	const FormaUINode component_node = {
		.kind = FORMA_UI_COMPONENT,
		.component = &(const FormaUIComponentNode){
			.component = &(const FormaUIComponent){.build = forma_test_plain_label_build}}};
	result = forma_ui_add(root, &component_node);
	CHECK(forma_ui_ok(result), 247, "component без наследования font");
	FormaWidget *inner = forma_window_find_widget(window, "font_inner");
	CHECK(inner != NULL && forma_widget_get_font(inner) == NULL, 248, "нет наследования font");

	/* Font чужого Window отклоняется: ERR_PROPERTY, откат, parent не тронут.
	 * Runtime допускает единственное живое окно, поэтому чужой font
	 * смоделирован whitebox-структурой с window != owning Window; указатель
	 * нигде не регистрируется и до setter'а не применяется. */
	FormaFont forged;
	memset(&forged, 0, sizeof(forged));

	FormaWidget *bad = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("Bad"), .font = forma_font_ref(&forged), .out = &bad));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY, 251, "ERR_PROPERTY");
	CHECK(result.kind == FORMA_UI_LABEL && result.depth == 0 && result.child_index == 0,
		252, "диагностика узла");
	CHECK(bad == NULL, 253, ".out очищен");
	CHECK(forma_window_get_root(window) == root, 254, "root не тронут");

	/* Жизненный цикл: destroy шрифта обнуляет ссылки виджетов, UI рендерится. */
	CHECK(forma_font_destroy(font), 255, "forma_font_destroy");
	CHECK(forma_widget_get_font(label) == NULL && forma_widget_get_font(root) == NULL,
		256, "ссылки обнулены");
	forma_window_render(window);
	CHECK(forma_window_is_open(window), 257, "render после destroy font");

	/* ERR_PROPERTY на forma_ui_build: прежний корень заменён, окно без корня. */
	result = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.font = forma_font_ref(&forged), .out = &bad));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY, 258, "build: ERR_PROPERTY");
	CHECK(bad == NULL && forma_window_get_root(window) == NULL, 259, "без корня, .out очищен");
	CHECK(window->tree.count == 0, 260, "tree пуст");

	forma_window_destroy(window);
	return 0;
}

/* --- 18a. Нулевая инициализация = нулевой config; явные нули сохраняются --- */

static int test_defaults_and_explicit_zeros(void) {
	FormaWindow *window = forma_test_window("ui zeros");
	CHECK(window != NULL, 270, "create window");

	/* Пустой дескриптор FuiLabel() = нулевой FormaLabelConfig: те же
	 * значения по умолчанию, что у императивного нулевого config. */
	FormaWidget *root = NULL;
	FormaWidget *declarative_zero = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiLabel(.out = &declarative_zero))));
	CHECK(forma_ui_ok(result) && declarative_zero != NULL, 271, "пустой дескриптор");

	FormaWidget *imperative_zero = forma_label_create(window, forma_label_config());
	CHECK(imperative_zero != NULL && forma_widget_add(root, imperative_zero), 272, "нулевой config");

	forma_window_render(window);
	FormaRect dz, iz;
	CHECK(forma_widget_get_bounds(declarative_zero, &dz) && forma_widget_get_bounds(imperative_zero, &iz),
		273, "bounds нулей");
	CHECK(dz.width == iz.width && dz.height == iz.height, 274, "дефолты совпали с нулевым config");

	/* Явные нули не заменяются дефолтами: forma_size_fixed(0) остаётся нулевой
	 * высотой, а не авто-высотой; forma_metric(0) — нулевым отступом. */
	FormaWidget *explicit_zero = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("explicit"), .size.height = forma_size_fixed(0.0f),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.out = &explicit_zero));
	CHECK(forma_ui_ok(result) && explicit_zero != NULL, 275, "явные нули");
	forma_window_render(window);
	FormaRect ez;
	CHECK(forma_widget_get_bounds(explicit_zero, &ez), 276, "bounds явного нуля");
	CHECK(ez.height == 0.0f, 277, "explicit zero height сохранён");

	/* Для контраста: фиксированная ненулевая высота проходит тем же путём. */
	FormaWidget *fixed = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("fixed"), .size.height = forma_size_fixed(40.0f), .out = &fixed));
	CHECK(forma_ui_ok(result) && fixed != NULL, 278, "фиксированная высота");
	forma_window_render(window);
	FormaRect fr;
	CHECK(forma_widget_get_bounds(fixed, &fr), 279, "bounds fixed");
	CHECK(fr.height == 40.0f, 280, "height 40");

	forma_window_destroy(window);
	return 0;
}

/* --- 18b. Узловое поле .font_size и imperative forma_widget_set_font_size -- */

static size_t forma_test_variant_count(const FormaWindow *window) {
	size_t count = 0;
	for (const FormaFontVariantEntry *entry = window->font_variants; entry; entry = entry->next)
		count++;
	return count;
}

static int test_font_size_property(void) {
	FormaWindow *window = forma_test_window("ui font size");
	CHECK(window != NULL, 290, "create window");
	FormaFont *base = window->font;
	CHECK(base != NULL, 291, "window base font");

	/* Декларативно: .font_size — локальное переопределение конкретного узла;
	 * сосед без .font_size наследует базовый шрифт окна. */
	FormaWidget *root = NULL;
	FormaWidget *big = NULL;
	FormaWidget *small = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			FuiLabel(.text = forma_string("Big"), .font_size = forma_metric(24.0f), .out = &big),
			FuiLabel(.text = forma_string("Neighbor"), .out = &small))));
	CHECK(forma_ui_ok(result) && root != NULL, 292, "build с .font_size");
	CHECK(big != NULL && forma_widget_get_font_size(big) == 24.0f, 293, "font_size применён");
	CHECK(forma_widget_get_font_size(small) == 0.0f, 294, "сосед без переопределения");
	CHECK(forma_widget_get_font(big) == NULL, 295, "собственного font нет");
	/* Вариант создан синхронно (вне render) и закэширован по (base, size). */
	CHECK(forma_test_variant_count(window) == 1, 296, "одна запись кэша");
	CHECK(window->font_variants->base == base && window->font_variants->size == 24.0f,
		297, "ключ кэша");
	CHECK(window->font_variants->font != base, 298, "вариант != базовый шрифт");

	forma_window_render(window);
	CHECK(forma_window_is_open(window), 299, "render с вариантом");

	/* Второй виджет того же (base, size) переиспользует кэш — без дублей
	 * и без повторного bake атласа. */
	FormaWidget *big2 = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("Big2"), .font_size = forma_metric(24.0f), .out = &big2));
	CHECK(forma_ui_ok(result) && big2 != NULL, 300, "второй узел с тем же size");
	CHECK(forma_test_variant_count(window) == 1, 301, "кэш не разросся");

	/* Декларативный отказ: font_size <= 0 (кроме 0) отклоняется setter'ом. */
	result = forma_ui_add(root, FuiLabel(.text = forma_string("bad"), .font_size = forma_metric(-1.0f)));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY && result.kind == FORMA_UI_LABEL,
		302, "ERR_PROPERTY font_size");
	volatile float zero = 0.0f;
	float nan_value = (1.0f / (float)zero) - (1.0f / (float)zero);
	result = forma_ui_add(root, FuiLabel(.text = forma_string("bad"), .font_size = forma_metric(nan_value)));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY, 303, "ERR_PROPERTY NaN font_size");
	/* 4 = box + big + small + big2; оба отказавших узла откатились. */
	CHECK(window->tree.count == 4, 304, "отказы не оставили виджетов");

	/* Императивный путь того же свойства: set_font_size -> get_font_size,
	 * .font_size = 0 сбрасывает переопределение. */
	CHECK(forma_widget_set_font_size(small, 32.0f), 305, "imperative set");
	CHECK(forma_widget_get_font_size(small) == 32.0f, 306, "get 32");
	CHECK(forma_test_variant_count(window) == 2, 307, "новый размер — новая запись");
	CHECK(forma_widget_set_font_size(small, 0.0f), 308, "reset 0");
	CHECK(forma_widget_get_font_size(small) == 0.0f, 309, "get 0 после reset");
	CHECK(forma_widget_set_font_size(small, -5.0f) == false, 310, "отрицательный отклонён");
	CHECK(forma_widget_set_font_size(NULL, 10.0f) == false, 311, "NULL отклонён");
	CHECK(forma_widget_get_font_size(NULL) == 0.0f, 312, "get NULL");

	/* forma_widget_set_font сбрасывает локальный размер: переопределение
	 * было привязано к прежней базе. */
	CHECK(forma_widget_set_font_size(big, 20.0f), 313, "set 20");
	CHECK(forma_widget_set_font(big, base), 314, "set_font");
	CHECK(forma_widget_get_font_size(big) == 0.0f, 315, "set_font сбросил font_size");
	CHECK(forma_widget_get_font(big) == base, 316, "font установлен");

	/* Порядок в декларативном узле: .font применяется до .font_size —
	 * узел с обоими полями получает variant от своего font. */
	FormaFont *other = forma_font_load(window, "fonts/sharetech.otf", 40.0f);
	CHECK(other != NULL, 317, "load второй font");
	FormaWidget *both = NULL;
	result = forma_ui_add(root, FuiLabel(
		.text = forma_string("Both"), .font = forma_font_ref(other), .font_size = forma_metric(12.0f), .out = &both));
	CHECK(forma_ui_ok(result) && both != NULL, 318, "font + font_size");
	CHECK(forma_widget_get_font(both) == other, 319, "font узла");
	CHECK(forma_widget_get_font_size(both) == 12.0f, 320, "font_size узла");
	/* 4 записи: (base,24), (base,32) — reset-0 сбрасывает только override,
	 * запись остаётся до destroy шрифта, (base,20), (other,12). */
	CHECK(forma_test_variant_count(window) == 4, 321, "вариант от другого base");

	/* Чистка кэша при удалении шрифта: записи с участием base удаляются. */
	CHECK(forma_font_destroy(other), 322, "destroy другого font");
	CHECK(forma_test_variant_count(window) == 3, 323, "записи с base=other вычищены");

	forma_window_destroy(window);
	return 0;
}

/* --- 19. FuiChildren: аргументы вычисляются ровно один раз ---------------- */

/* A5: sizeof-операнд в FuiChildren не вычисляется — массив не VLA (размер
 * задан числом инициализаторов), поэтому материализация {__VA_ARGS__}
 * единственная (в .items), а второй повтор в sizeof определяет только тип
 * (C17 6.5.3.4). Side-effect-хелперы возвращают static-узлы (валидны всю
 * сессию сборки — compound literal в FuiLabel жил бы только до выхода из
 * хелпера) и считают вызовы; двойное вычисление аргументов дало бы 2. */
static const FormaUILabelNode forma_test_eval_label = {.text = {.value = "probe", .set = true}};
static const FormaUINode forma_test_eval_node = {.kind = FORMA_UI_LABEL, .label = &forma_test_eval_label};
static int g_eval_calls;

static const FormaUINode *forma_test_eval_probe(void) {
	g_eval_calls++;
	return &forma_test_eval_node;
}

static int test_children_single_evaluation(void) {
	FormaWindow *window = forma_test_window("ui children eval");
	CHECK(window != NULL, 300, "create window");

	FormaWidget *root = NULL;
	FormaWidget *label = NULL;
	g_eval_calls = 0;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.out = &root,
		FuiChildren(
			forma_test_eval_probe(),
			forma_test_eval_probe(),
			FuiLabel(.text = forma_string("real"), .out = &label))));
	CHECK(forma_ui_ok(result), 301, "forma_ui_build");
	CHECK(root != NULL && label != NULL, 302, ".out заполнены");
	CHECK(g_eval_calls == 2, 303, "каждый аргумент вычислен ровно один раз");

	/* Проба-узлы материализовались как настоящие children root (2 probe + label). */
	FormaNodeIndex root_idx = forma_tree_find(&window->tree, root->object.id);
	CHECK(root_idx != FORMA_NODE_INVALID, 304, "find root");
	size_t child_count = 0;
	for (FormaNodeIndex child = forma_tree_first_child(&window->tree, root_idx);
		child != FORMA_NODE_INVALID;
		child = forma_tree_next_sibling(&window->tree, child)) child_count++;
	CHECK(child_count == 3, 305, "3 materialized children");

	forma_window_destroy(window);
	return 0;
}

/* --- 20. forma_ui_error_name ----------------------------------------------- */

static int test_error_name(void) {
	/* FUI-30 (аудит 2026-12-03): полный матричный охват — каждый код enum
	 * проверяется на точное строковое имя, а не только на префикс. */
	static const struct { FormaUIError code; const char *name; } codes[] = {
		{ FORMA_UI_OK, "FORMA_UI_OK" },
		{ FORMA_UI_ERR_NULL, "FORMA_UI_ERR_NULL" },
		{ FORMA_UI_ERR_KIND, "FORMA_UI_ERR_KIND" },
		{ FORMA_UI_ERR_CONFIG_MISSING, "FORMA_UI_ERR_CONFIG_MISSING" },
		{ FORMA_UI_ERR_PROPERTY, "FORMA_UI_ERR_PROPERTY" },
		{ FORMA_UI_ERR_CREATE, "FORMA_UI_ERR_CREATE" },
		{ FORMA_UI_ERR_ADD, "FORMA_UI_ERR_ADD" },
		{ FORMA_UI_ERR_EVENT, "FORMA_UI_ERR_EVENT" },
		{ FORMA_UI_ERR_DEPTH, "FORMA_UI_ERR_DEPTH" },
		{ FORMA_UI_ERR_ROOT_KIND, "FORMA_UI_ERR_ROOT_KIND" },
		{ FORMA_UI_ERR_ROOT_INSTALL, "FORMA_UI_ERR_ROOT_INSTALL" },
		{ FORMA_UI_ERR_COMPONENT, "FORMA_UI_ERR_COMPONENT" },
		{ FORMA_UI_ERR_THREAD, "FORMA_UI_ERR_THREAD" },
		{ FORMA_UI_ERR_META, "FORMA_UI_ERR_META" }
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
		const char *name = forma_ui_error_name(codes[i].code);
		CHECK(name != NULL, 220, "имя не NULL");
		CHECK(strncmp(name, "FORMA_UI_", 9) == 0, 221, "префикс FORMA_UI_");
		CHECK(strcmp(name, codes[i].name) == 0, 222, "точное имя");
	}
	/* Вне диапазона — детерминированный fallback, не UB и не NULL. */
	const char *unknown = forma_ui_error_name((FormaUIError)9999);
	CHECK(unknown != NULL, 223, "вне диапазона не NULL");
	CHECK(strncmp(unknown, "FORMA_UI_", 9) == 0, 224, "вне диапазона с префиксом");
	return 0;
}

int forma_test_entry_test_ui(int argc, char **argv) {
    (void)argc; (void)argv;
	static const struct {
		const char *name;
		int (*fn)(void);
	} tests[] = {
		{"build_label", test_build_label},
		{"button_click", test_button_click},
		{"button_click_positioning", test_button_click_positioning},
		{"layout_properties", test_layout_properties},
		{"all_widgets", test_all_widgets},
		{"events_userdata", test_events_userdata},
		{"mixing_imperative", test_mixing_imperative},
		{"components", test_components},
		{"component_failure", test_component_failure},
		{"component_fail_rollback", test_component_fail_rollback},
		{"component_out_journal", test_component_out_journal},
		{"component_reparent_abort", test_component_reparent_abort},
		{"component_mismatch_abort", test_component_mismatch_abort},
		{"find_widget_pending", test_find_widget_pending},
		{"titlebar_component_claim", test_titlebar_component_claim},
		{"add_depth_relative", test_add_depth_relative},
		{"popup_fail_consistency", test_popup_fail_consistency},
		{"build_create_fail_out_cleared", test_build_create_fail_out_cleared},
		{"component_deletes_parent", test_component_deletes_parent},
		{"fui17_deep_root_loss", test_fui17_deep_root_loss},
		{"fui17_add_parent_loss", test_fui17_add_parent_loss},
		{"fui17_popup_host_loss", test_fui17_popup_host_loss},
		{"component_recursion_bounded", test_component_recursion_bounded},
		{"build_inside_build_rejected", test_build_inside_build_rejected},
		{"destroy_inside_build_deferred", test_destroy_inside_build_deferred},
		{"staged_destroy_in_session_ok", test_staged_destroy_in_session_ok},
		{"staged_destroy_in_session_failure", test_staged_destroy_in_session_failure},
		{"nested_component_staged_destroy", test_nested_component_staged_destroy},
		{"staged_destroy_promotes_children", test_staged_destroy_promotes_children},
		{"popup_recursion_bounded", test_popup_recursion_bounded},
		{"repeat_build", test_repeat_build},
		{"oom_build_rollback", test_oom_build_rollback},
		{"oom_add", test_oom_add},
		{"rollback_bad_config", test_rollback_bad_config},
		{"invalid_arguments", test_invalid_arguments},
		{"deep_nesting", test_deep_nesting},
		{"popup", test_popup},
		{"recycler", test_recycler},
		{"dispatch_rejected", test_dispatch_rejected},
		{"font_property", test_font_property},
		{"defaults_and_explicit_zeros", test_defaults_and_explicit_zeros},
		{"font_size_property", test_font_size_property},
		{"children_single_evaluation", test_children_single_evaluation},
		{"error_name", test_error_name}
	};

	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		if (code != 0) {
			fprintf(stderr, "FAIL %s -> %d\n", tests[i].name, code);
			return code;
		}
		printf("OK %s\n", tests[i].name);
	}
	printf("test_ui: %zu passed\n", sizeof(tests) / sizeof(tests[0]));
	return 0;
}
