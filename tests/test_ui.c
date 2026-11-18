#include <math.h>
#include <stdio.h>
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
 * геометрия pos/weight/margin после render, подписки .events через реальный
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
		.title = title, .width = 800, .height = 600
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
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Hello"), .out = &label))));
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_BUTTON(
				.button = forma_button_config(
					.text = "Click me", .height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_cb),
				.events = &(const FormaUIEvents){
					.on_down = forma_test_record_cb, .userdata = (void *)1},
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_BUTTON(
				.button = forma_button_config(
					.text = "A", .height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_a_cb)),
			FUI_BUTTON(
				.button = forma_button_config(
					.text = "B", .height = forma_size_fixed(60.0f),
					.on_click = forma_test_click_b_cb)))));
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

/* --- 3. Геометрия узлов: weight в Box, margin, pos во FloatLayout --------- */

static int test_layout_properties(void) {
	FormaWindow *window = forma_test_window("ui layout");
	CHECK(window != NULL, 40, "create window");

	FormaWidget *first = NULL;
	FormaWidget *second = NULL;
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fixed(100.0f),
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
					.text = "A", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)),
				.weight = 1.0f, .out = &first),
			FUI_LABEL(.label = forma_label_config(
					.text = "B", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)),
				.weight = 3.0f, .out = &second))));
	CHECK(forma_ui_ok(result), 41, "build weight");

	forma_window_render(window);
	FormaRect a, b;
	CHECK(forma_widget_get_bounds(first, &a) && forma_widget_get_bounds(second, &b), 42, "bounds");
	CHECK(forma_test_check_float(a.width, 200.0f, "weight 1 width") == 0, 43, "width 200");
	CHECK(forma_test_check_float(b.width, 600.0f, "weight 3 width") == 0, 44, "width 600");

	/* margin: отступ обеих сторон главной оси -> child сдвинут на 10 */
	FormaWidget *margined = NULL;
	result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "M", .height = forma_size_fixed(40.0f)),
				.margin = 10.0f, .out = &margined))));
	CHECK(forma_ui_ok(result), 45, "build margin");
	forma_window_render(window);
	FormaRect m;
	CHECK(forma_widget_get_bounds(margined, &m), 46, "bounds margin");
	CHECK(forma_test_check_float(m.y, 10.0f, "margin y") == 0, 47, "margin y 10");
	CHECK(forma_test_check_float(m.height, 40.0f, "margin height") == 0, 48, "height 40");

	/* pos во FloatLayout */
	FormaWidget *placed = NULL;
	result = forma_ui_build(window, FUI_FLOAT(
		.fbox = forma_float_config(.width = forma_size_fill(), .height = forma_size_fill()),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "P"),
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

	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(4.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "L"), .out = &w_label),
			FUI_BUTTON(.button = forma_button_config(.text = "B"), .out = &w_button),
			FUI_INPUT(.input = forma_input_config(.placeholder = "P"), .out = &w_input),
			FUI_CHECKBOX(.checkbox = forma_checkbox_config(.checked = forma_bool(true)), .out = &w_checkbox),
			FUI_SWITCH(.switch_cfg = forma_switch_config(.checked = forma_bool(false)), .out = &w_switch),
			FUI_SLIDER(.slider = forma_slider_config(
				.min = forma_float(0.0f), .max = forma_float(10.0f), .value = forma_float(5.0f)),
				.out = &w_slider),
			FUI_SPINNER(.spinner = forma_spinner_config(.values = forma_spinner_values(spin_items, 3)),
				.out = &w_spinner),
			FUI_PROGRESS(.progress = forma_progress_config(.value = forma_float(0.5f)), .out = &w_progress),
			FUI_IMAGE(.image = forma_image_config(
				.source = image, .width = forma_size_fixed(64.0f), .height = forma_size_fixed(64.0f)),
				.out = &w_image),
			FUI_SEPARATOR(.separator = forma_separator_config(.height = forma_size_fixed(2.0f)), .out = &w_separator))));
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Hover", .height = forma_size_fixed(40.0f)),
				.events = &(const FormaUIEvents){
					.on_enter = forma_test_record_cb,
					.on_wheel = forma_test_record_cb,
					.on_leave = forma_test_record_cb,
					.userdata = (void *)7},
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
	FormaUIResult result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "Added", .height = forma_size_fixed(30.0f)),
		.out = &added));
	CHECK(forma_ui_ok(result) && added != NULL, 83, "forma_ui_add");
	CHECK(window->tree.count == 2, 84, "tree.count 2");
	CHECK(result.root == added, 85, "result.root");

	/* обратное направление: императивный виджет в декларативно построенное
	 * поддерево (label детей не принимает, добавляем под декларативный Box) */
	FormaWidget *sub = NULL;
	result = forma_ui_add(root, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fixed(30.0f),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &sub));
	CHECK(forma_ui_ok(result) && sub != NULL, 86, "декларативный box");
	FormaWidget *btn = forma_button_create(window, forma_button_config(.text = "Imperative"));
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
	FormaUIResult r = forma_ui_add(parent, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fixed(80.0f),
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(8.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Card title")),
			FUI_LABEL(.label = forma_label_config(.text = "Card body")))));
	if (!forma_ui_ok(r)) return r;
	state->captured = r.root;
	return forma_ui_success();
}

static int test_components(void) {
	FormaWindow *window = forma_test_window("ui components");
	CHECK(window != NULL, 90, "create window");

	static CardState card_state;
	card_state.captured = NULL;

	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Header", .height = forma_size_fixed(30.0f))),
			FUI_COMPONENT(&(const FormaUIComponent){
				.build = forma_test_card_build, .userdata = &card_state}),
			FUI_LABEL(.label = forma_label_config(.text = "Footer", .height = forma_size_fixed(30.0f))))));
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
	FormaUIResult first = forma_ui_add(parent, FUI_LABEL(
		.label = forma_label_config(.text = "first"), .out = &state->captured));
	if (!forma_ui_ok(first)) return first;
	FormaUIResult second = forma_ui_add(parent, FUI_BUTTON(
		.button = forma_button_config(.text = "x", .name = "Bad Name")));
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_COMPONENT(&(const FormaUIComponent){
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

/* --- 8a. S07: колбэки компонент не подрывают активную сборку --------------- */

/* Компонент удаляет собственного родителя: delete откладывается scope'ом
 * сессии, walker обязан заметить потерю родителя и откатить сборку. */
static FormaUIResult forma_test_parent_deleter_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	forma_widget_delete(parent);
	return forma_ui_success();
}

static int test_component_deletes_parent(void) {
	FormaWindow *window = forma_test_window("ui component deletes parent");
	CHECK(window != NULL, 300, "create window");

	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_COMPONENT(&(const FormaUIComponent){
				.build = forma_test_parent_deleter_build}))));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 301, "ERR_COMPONENT");
	CHECK(result.root == NULL, 302, "result.root NULL");
	CHECK(forma_window_get_root(window) == NULL, 303, "окно без корня");
	CHECK(window->tree.count == 0, 304, "отложенное удаление закоммичено");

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
	return forma_ui_add(parent, FUI_COMPONENT(&forma_test_self_recursive));
}

static int test_component_recursion_bounded(void) {
	FormaWindow *window = forma_test_window("ui component recursion");
	CHECK(window != NULL, 310, "create window");

	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_COMPONENT(&forma_test_self_recursive))));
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
	FormaUIResult result = forma_ui_build(parent->window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fixed(10.0f), .height = forma_size_fixed(10.0f),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f))));
	*inner = result.error;
	return forma_ui_success();
}

static int test_build_inside_build_rejected(void) {
	FormaWindow *window = forma_test_window("ui nested build");
	CHECK(window != NULL, 320, "create window");

	FormaUIError inner = FORMA_UI_OK;
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_COMPONENT(&(const FormaUIComponent){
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

	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_COMPONENT(&(const FormaUIComponent){
				.build = forma_test_destroy_inside_build}))));
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 331, "сборка провалена");
	CHECK(window->destroy_pending, 332, "уничтожение отложено");
	CHECK(!forma_window_is_open(window), 333, "окно закрыто");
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
		forma_popup_config(.modal = false),
		FUI_COMPONENT(&forma_test_popup_recurse), &err);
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
		forma_popup_config(.close_on_outside_click = false),
		FUI_COMPONENT(&forma_test_popup_recurse), &err);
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &first_root));
	CHECK(forma_ui_ok(result) && first_root != NULL, 111, "первый build");
	CHECK(window->tree.count == 1, 112, "tree.count 1");

	FormaWidget *second_root = NULL;
	result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &second_root,
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "second")))));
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "a"),
				.events = &(const FormaUIEvents){.on_move = forma_test_record_cb}),
			FUI_LABEL(.label = forma_label_config(.text = "b"),
				.events = &(const FormaUIEvents){.on_move = forma_test_record_cb},
				.out = &child1))));
	forma_widget_subscription_alloc_hook = NULL;

	CHECK(result.error == FORMA_UI_ERR_EVENT, 121, "ERR_EVENT");
	CHECK(result.kind == FORMA_UI_LABEL && result.depth == 1 && result.child_index == 0,
		122, "диагностика: первый child с подпиской");
	CHECK(root == NULL && child1 == NULL, 123, ".out очищены");
	CHECK(forma_window_get_root(window) == NULL, 124, "окно без корня");
	CHECK(window->tree.count == 0, 125, "без остатков");

	/* повтор после восстановления памяти */
	result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "ok")))));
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
		FormaWidget *label = forma_label_create(window, forma_label_config(.text = "f"));
		CHECK(label != NULL, 133, "filler create");
		CHECK(forma_widget_add(root, label), 134, "filler add");
		filler[filler_count++] = label;
	}
	CHECK(window->tree.nodes_count == window->tree.nodes_capacity, 135, "граница ёмкости");

	forma_tree_alloc_hook = forma_test_fail_alloc;
	FormaWidget *out = (FormaWidget *)&window->tree;
	FormaUIResult result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "oom"), .out = &out));
	forma_tree_alloc_hook = NULL;

	CHECK(result.error == FORMA_UI_ERR_ADD, 136, "ERR_ADD");
	CHECK(out == NULL, 137, ".out очищен");
	CHECK(window->tree.count == 1 + filler_count, 138, "без остатков");

	/* чистим fillers и повторяем */
	for (size_t i = 0; i < filler_count; i++)
		CHECK(forma_widget_delete(filler[i]), 139, "filler delete");
	CHECK(window->tree.count == 1, 140, "tree.count 1");

	result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "ok"), .out = &out));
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
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "ok")),
			FUI_BUTTON(.button = forma_button_config(.text = "x", .name = "Bad Name")))));
	CHECK(result.error == FORMA_UI_ERR_CREATE, 151, "ERR_CREATE");
	CHECK(result.kind == FORMA_UI_BUTTON && result.depth == 1 && result.child_index == 1,
		152, "диагностика: второй child");
	CHECK(root == NULL, 153, ".out очищен");
	CHECK(forma_window_get_root(window) == NULL, 154, "окно без корня");
	CHECK(window->tree.count == 0, 155, "без остатков");

	result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "ok")),
			FUI_BUTTON(.button = forma_button_config(.text = "ok now")))));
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
	FormaUIResult result = forma_ui_build(NULL, FUI_BOX(.box = forma_box_config(.width = forma_size_fill())));
	CHECK(result.error == FORMA_UI_ERR_NULL, 162, "NULL window");
	result = forma_ui_build(window, NULL);
	CHECK(result.error == FORMA_UI_ERR_NULL, 163, "NULL node");

	/* build: корень не Box/Float */
	result = forma_ui_build(window, FUI_LABEL(.label = forma_label_config(.text = "x")));
	CHECK(result.error == FORMA_UI_ERR_ROOT_KIND && result.kind == FORMA_UI_LABEL,
		164, "ROOT_KIND");

	/* add: NULL */
	result = forma_ui_add(NULL, FUI_LABEL(.label = forma_label_config(.text = "x")));
	CHECK(result.error == FORMA_UI_ERR_NULL, 165, "NULL parent");
	result = forma_ui_add(root, NULL);
	CHECK(result.error == FORMA_UI_ERR_NULL, 166, "NULL node");

	/* add: неизвестный kind */
	static const FormaUINode bad_kind = {.kind = (FormaUIKind)99};
	result = forma_ui_add(root, &bad_kind);
	CHECK(result.error == FORMA_UI_ERR_KIND && result.kind == (FormaUIKind)99,
		167, "ERR_KIND");

	/* add: конфигурация не задана */
	result = forma_ui_add(root, FUI_LABEL());
	CHECK(result.error == FORMA_UI_ERR_CONFIG_MISSING && result.kind == FORMA_UI_LABEL,
		168, "CONFIG_MISSING");

	/* add: компонент без build */
	static const FormaUIComponent missing_build = {.build = NULL};
	result = forma_ui_add(root, FUI_COMPONENT(&missing_build));
	CHECK(result.error == FORMA_UI_ERR_CONFIG_MISSING && result.kind == FORMA_UI_COMPONENT,
		169, "CONFIG_MISSING component");

	/* add: weight <= 0 отклонён setter'ом */
	result = forma_ui_add(root, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fixed(50.0f), .height = forma_size_fixed(50.0f)),
		.weight = -1.0f));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY && result.kind == FORMA_UI_BOX,
		170, "ERR_PROPERTY weight");

	/* add: NaN-позиция отклонена setter'ом */
	volatile float zero = 0.0f;
	float nan_value = (1.0f / (float)zero) - (1.0f / (float)zero);
	result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "x"),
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
static const FormaUINode *g_deep_items[FORMA_UI_MAX_DEPTH + 1][1];
static FormaUIChildren g_deep_children[FORMA_UI_MAX_DEPTH + 1];

static void forma_test_deep_init(void) {
	static FormaBoxConfig cfg;
	static bool ready;
	if (ready) return;
	ready = true;
	cfg = *forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f));
	for (size_t i = 0; i <= FORMA_UI_MAX_DEPTH; i++) {
		g_deep_nodes[i].kind = FORMA_UI_BOX;
		g_deep_nodes[i].box = &cfg;
		if (i < FORMA_UI_MAX_DEPTH) {
			g_deep_items[i][0] = &g_deep_nodes[i + 1];
			g_deep_children[i].items = g_deep_items[i];
			g_deep_children[i].count = 1;
			g_deep_nodes[i].children = &g_deep_children[i];
		}
	}
}

static int test_deep_nesting(void) {
	forma_test_deep_init();
	FormaWindow *window = forma_test_window("ui deep");
	CHECK(window != NULL, 180, "create window");

	/* ровно MAX_DEPTH узлов (глубины 0..63) — допустимо */
	g_deep_nodes[FORMA_UI_MAX_DEPTH - 1].children = NULL;
	FormaUIResult result = forma_ui_build(window, &g_deep_nodes[0]);
	CHECK(forma_ui_ok(result), 181, "глубина 64 допустима");
	CHECK(window->tree.count == FORMA_UI_MAX_DEPTH, 182, "tree.count 64");

	/* 65 узлов (глубины 0..64) — ERR_DEPTH на глубине 64 */
	g_deep_nodes[FORMA_UI_MAX_DEPTH - 1].children = &g_deep_children[FORMA_UI_MAX_DEPTH - 1];
	result = forma_ui_build(window, &g_deep_nodes[0]);
	CHECK(result.error == FORMA_UI_ERR_DEPTH, 183, "ERR_DEPTH");
	CHECK(result.depth == FORMA_UI_MAX_DEPTH && result.child_index == 0, 184, "глубина отказа 64");
	CHECK(forma_window_get_root(window) == NULL, 185, "окно без корня");
	CHECK(window->tree.count == 0, 186, "без остатков");

	/* окно пригодно для дальнейшей работы */
	g_deep_nodes[FORMA_UI_MAX_DEPTH - 1].children = NULL;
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
	FormaPopup *popup = forma_ui_popup(window, forma_popup_config(.close_on_escape = true),
		FUI_BOX(
			.box = forma_box_config(
				.width = forma_size_fixed(300.0f), .height = forma_size_fixed(200.0f),
				.direction = forma_box_direction(FORMA_BOX_VERTICAL),
				.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
			.children = FUI_CHILDREN(
				FUI_LABEL(.label = forma_label_config(.text = "Popup"), .out = &label))),
		&err);
	CHECK(popup != NULL && forma_ui_ok(err), 191, "forma_ui_popup");
	CHECK(label != NULL, 192, ".out содержимого");
	CHECK(forma_popup_set_bounds(popup, 100.0f, 100.0f, 300.0f, 200.0f), 193, "set_bounds");
	forma_window_render(window);
	CHECK(forma_popup_destroy(popup), 194, "popup_destroy");

	/* неудача: невалидное имя кнопки -> ERR_CREATE, popup уничтожен, .out очищен */
	FormaWidget *out = (FormaWidget *)&window->tree;
	popup = forma_ui_popup(window, forma_popup_config(.close_on_outside_click = false),
		FUI_BUTTON(.button = forma_button_config(.text = "x", .name = "Bad Name"), .out = &out),
		&err);
	CHECK(popup == NULL, 195, "NULL при отказе");
	CHECK(err.error == FORMA_UI_ERR_CREATE && err.kind == FORMA_UI_BUTTON, 196, "диагностика");
	CHECK(out == NULL, 197, ".out очищен");
	CHECK(window->tree.count == 0, 198, "без остатков popup-дерева");

	/* NULL-аргументы */
	popup = forma_ui_popup(window, forma_popup_config(.modal = false), NULL, &err);
	CHECK(popup == NULL && err.error == FORMA_UI_ERR_NULL, 199, "NULL content");
	popup = forma_ui_popup(window, NULL, FUI_LABEL(.label = forma_label_config(.text = "x")), &err);
	CHECK(popup == NULL && err.error == FORMA_UI_ERR_NULL, 200, "NULL config");

	forma_window_destroy(window);
	return 0;
}

/* --- 16. RecyclerView из декларативного описания --------------------------- */

static FormaWidget *forma_test_recycler_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(.text = ""));
}

static void forma_test_recycler_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	static char buf[32];
	snprintf(buf, sizeof buf, "row %llu", (unsigned long long)index);
	forma_label_set(item, forma_label_config(.text = buf));
}

static int test_recycler(void) {
	FormaWindow *window = forma_test_window("ui recycler");
	CHECK(window != NULL, 210, "create window");

	FormaWidget *recycler = NULL;
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.children = FUI_CHILDREN(
			FUI_RECYCLER(.recycler = forma_recycler_config(
				.width = forma_size_fill(), .height = forma_size_fixed(300.0f)),
				.out = &recycler))));
	CHECK(forma_ui_ok(result) && recycler != NULL, 211, "forma_ui_build recycler");
	CHECK(window->tree.count == 2, 212, "tree.count 2");

	static const FormaRecyclerTemplate template_ = {
		.template_id = 1,
		.create = forma_test_recycler_create,
		.bind = forma_test_recycler_bind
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
	g_dispatch_add = forma_ui_add(root, FUI_LABEL(.label = forma_label_config(.text = "late")));
	g_dispatch_build = forma_ui_build(window, FUI_BOX(.box = forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill())));
	g_dispatch_popup = forma_ui_popup(window, forma_popup_config(.modal = false),
		FUI_LABEL(.label = forma_label_config(.text = "late")), NULL);
}

static int test_dispatch_rejected(void) {
	FormaWindow *window = forma_test_window("ui dispatch");
	CHECK(window != NULL, 230, "create window");

	FormaWidget *root = NULL;
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.name = "dispatch_root",
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_BUTTON(.button = forma_button_config(
				.text = "dispatch", .height = forma_size_fixed(40.0f),
				.on_click = forma_test_dispatch_click)))));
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
	FormaUIResult after = forma_ui_add(root, FUI_LABEL(.label = forma_label_config(.text = "after")));
	CHECK(forma_ui_ok(after) && window->tree.count == 3, 239, "add вне кадра");

	forma_window_destroy(window);
	return 0;
}

/* --- 18. Узловое поле .font ------------------------------------------------ */

static FormaUIResult forma_test_plain_label_build(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, FUI_LABEL(
		.label = forma_label_config(.text = "inner", .name = "font_inner")));
}

static int test_font_property(void) {
	FormaWindow *window = forma_test_window("ui font");
	CHECK(window != NULL, 240, "create window");

	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 24.0f);
	CHECK(font != NULL, 241, "load font");

	/* Назначение: .font -> forma_widget_set_font, виден через forma_widget_get_font. */
	FormaWidget *root = NULL;
	FormaWidget *label = NULL;
	FormaUIResult result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)),
		.font = font,
		.out = &root,
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Sized"),
				.font = font, .out = &label))));
	CHECK(forma_ui_ok(result), 242, "build с .font");
	CHECK(root != NULL && forma_widget_get_font(root) == font, 243, "font на Box");
	CHECK(label != NULL && forma_widget_get_font(label) == font, 244, "font на Label");

	/* Без .font: собственного шрифта нет, fallback остаётся на шрифт окна. */
	FormaWidget *plain = NULL;
	result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "Plain"), .out = &plain));
	CHECK(forma_ui_ok(result), 245, "build без .font");
	CHECK(plain != NULL && forma_widget_get_font(plain) == NULL, 246, "fallback окна");

	/* COMPONENT: узловые свойства узла не применяются; содержимое компонента
	 * собирается своими дескрипторами, наследования .font нет. */
	const FormaUINode component_node = {
		.kind = FORMA_UI_COMPONENT,
		.component = &(const FormaUIComponent){.build = forma_test_plain_label_build},
		.font = font};
	result = forma_ui_add(root, &component_node);
	CHECK(forma_ui_ok(result), 247, "component с .font игнорируется");
	FormaWidget *inner = forma_window_find_widget(window, "font_inner");
	CHECK(inner != NULL && forma_widget_get_font(inner) == NULL, 248, "нет наследования font");

	/* Font чужого Window отклоняется: ERR_PROPERTY, откат, parent не тронут.
	 * Runtime допускает единственное живое окно, поэтому чужой font
	 * смоделирован whitebox-структурой с window != owning Window; указатель
	 * нигде не регистрируется и до setter'а не применяется. */
	FormaFont forged;
	memset(&forged, 0, sizeof(forged));

	FormaWidget *bad = NULL;
	result = forma_ui_add(root, FUI_LABEL(
		.label = forma_label_config(.text = "Bad"), .font = &forged, .out = &bad));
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
	result = forma_ui_build(window, FUI_BOX(
		.box = forma_box_config(.width = forma_size_fill(), .height = forma_size_fill()),
		.font = &forged, .out = &bad));
	CHECK(result.error == FORMA_UI_ERR_PROPERTY, 258, "build: ERR_PROPERTY");
	CHECK(bad == NULL && forma_window_get_root(window) == NULL, 259, "без корня, .out очищен");
	CHECK(window->tree.count == 0, 260, "tree пуст");

	forma_window_destroy(window);
	return 0;
}

/* --- 19. forma_ui_error_name ----------------------------------------------- */

static int test_error_name(void) {
	static const FormaUIError codes[] = {
		FORMA_UI_OK, FORMA_UI_ERR_NULL, FORMA_UI_ERR_KIND, FORMA_UI_ERR_CONFIG_MISSING,
		FORMA_UI_ERR_PROPERTY, FORMA_UI_ERR_CREATE, FORMA_UI_ERR_ADD, FORMA_UI_ERR_EVENT,
		FORMA_UI_ERR_DEPTH, FORMA_UI_ERR_ROOT_KIND, FORMA_UI_ERR_ROOT_INSTALL,
		FORMA_UI_ERR_COMPONENT
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
		const char *name = forma_ui_error_name(codes[i]);
		CHECK(name != NULL, 220, "имя не NULL");
		CHECK(strncmp(name, "FORMA_UI_", 9) == 0, 221, "префикс FORMA_UI_");
	}
	CHECK(strcmp(forma_ui_error_name(FORMA_UI_ERR_DEPTH), "FORMA_UI_ERR_DEPTH") == 0,
		222, "точное имя ERR_DEPTH");
	return 0;
}

int main(void) {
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
		{"component_deletes_parent", test_component_deletes_parent},
		{"component_recursion_bounded", test_component_recursion_bounded},
		{"build_inside_build_rejected", test_build_inside_build_rejected},
		{"destroy_inside_build_deferred", test_destroy_inside_build_deferred},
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
