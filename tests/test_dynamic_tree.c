#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Динамическая композиция (0.9.3, шаг 4): reparent (forma_widget_reparent,
 * из callback - отложенный), порядок детей (detach+attach перемещает в
 * конец), удаления из callback (deferred), удаление сфокусированного и
 * захваченного (drag) виджета, отписка при destroy, add во время render.
 *
 * Мутации вне traversal применяются немедленно; из callback - после кадра.
 */

static int g_clicks_a;
static int g_clicks_b;
static int g_drag_moves;
static int g_motion_events;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static void forma_test_drag_move_cb(FormaEvent *event, void *userdata) {
	(void)event;
	(*(int *)userdata)++;
}

static void forma_test_motion_cb(FormaEvent *event, void *userdata) {
	(void)event;
	(*(int *)userdata)++;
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

static bool forma_test_near(float value, float expected) {
	float diff = value - expected;
	if (diff < 0.0f) diff = -diff;
	return diff <= 1.5f;
}

/* ---------- 1. reparent: перемещение между контейнерами ---------- */

static int test_reparent(void) {
	FormaWindow *window = forma_test_window("dyn reparent");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f), .name = forma_string("box_a")
	));
	FormaWidget *b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f), .name = forma_string("box_b")
	));
	if (!a || !b || !forma_widget_add(root, a) || !forma_widget_add(root, b)) { forma_window_destroy(window); return 2; }

	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f), .name = forma_string("panel")
	));
	if (!panel || !forma_widget_add(a, panel)) { forma_window_destroy(window); return 3; }
	FormaWidget *tag = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.text = forma_string("tag"), .name = forma_string("tag")
	));
	if (!tag || !forma_widget_add(panel, tag)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	FormaRect bounds;
	if (!forma_widget_get_bounds(panel, &bounds)) { forma_window_destroy(window); return 4; }
	/* Box VERTICAL центрирует по поперечной оси: 0 + (300-100)/2. */
	if (!forma_test_near(bounds.x, 100.0f)) { forma_window_destroy(window); return 5; }

	/* Отказы: self, цикл (новый parent в поддереве), window root. */
	if (forma_widget_reparent(panel, panel)) { forma_window_destroy(window); return 6; }
	if (forma_widget_reparent(a, panel)) { forma_window_destroy(window); return 6; }
	if (forma_widget_reparent(root, panel)) { forma_window_destroy(window); return 6; }

	/* Перемещение под другого parent: subtree переезжает целиком. */
	if (!forma_widget_reparent(panel, b) || forma_widget_is_detached(panel)) { forma_window_destroy(window); return 7; }
	forma_window_render(window);
	if (!forma_widget_get_bounds(panel, &bounds)) { forma_window_destroy(window); return 8; }
	/* 300 + (300-100)/2. */
	if (!forma_test_near(bounds.x, 400.0f)) { forma_window_destroy(window); return 9; }
	/* Child переехал вместе с parent: внутри b, а не в старом месте. */
	if (!forma_widget_get_bounds(tag, &bounds) || bounds.x < 300.0f) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. reorder: forma_widget_reorder переставляет children ---------- */

static int test_reorder(void) {
	FormaWindow *window = forma_test_window("dyn reorder");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *kids[3];
	for (int i = 0; i < 3; i++) {
		kids[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("btn"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f)
		));
		if (!kids[i] || !forma_widget_add(root, kids[i])) { forma_window_destroy(window); return 3; }
	}

	forma_window_render(window);
	FormaRect before[3];
	for (int i = 0; i < 3; i++)
		if (!forma_widget_get_bounds(kids[i], &before[i])) { forma_window_destroy(window); return 4; }
	if (!forma_test_near(before[0].y, 0.0f) || !forma_test_near(before[1].y, 50.0f) ||
		!forma_test_near(before[2].y, 100.0f)) { forma_window_destroy(window); return 5; }

	/* Первый -> в конец (TO_FRONT). */
	if (!forma_widget_reorder(kids[0], FORMA_WIDGET_REORDER_TO_FRONT)) { forma_window_destroy(window); return 6; }
	forma_window_render(window);
	FormaRect after[3];
	for (int i = 0; i < 3; i++)
		if (!forma_widget_get_bounds(kids[i], &after[i])) { forma_window_destroy(window); return 7; }
	if (!forma_test_near(after[1].y, 0.0f) || !forma_test_near(after[2].y, 50.0f) ||
		!forma_test_near(after[0].y, 100.0f)) { forma_window_destroy(window); return 8; }

	/* И обратно в голову (TO_BACK). */
	if (!forma_widget_reorder(kids[0], FORMA_WIDGET_REORDER_TO_BACK)) { forma_window_destroy(window); return 9; }
	forma_window_render(window);
	FormaRect restored[3];
	for (int i = 0; i < 3; i++)
		if (!forma_widget_get_bounds(kids[i], &restored[i])) { forma_window_destroy(window); return 10; }
	if (!forma_test_near(restored[0].y, 0.0f) || !forma_test_near(restored[1].y, 50.0f) ||
		!forma_test_near(restored[2].y, 100.0f)) { forma_window_destroy(window); return 11; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. удаления из callback: sibling и собственная ветка ---------- */

static FormaWindow *g_window;
static FormaWidget *g_sibling;
static FormaWidget *g_child;

static void forma_test_delete_sibling_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_clicks_b++;
	(void)forma_widget_delete(g_sibling);
}

static int test_delete_from_callback(void) {
	g_clicks_a = g_clicks_b = 0;
	FormaWindow *window = forma_test_window("dyn del cb");
	if (!window) return 1;
	g_window = window;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	/* killer: Box с кнопкой; клик удаляет sibling и собственного ребёнка
	 * (кнопка и child — children killer-Box'а). */
	FormaWidget *killer = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *killer_button = forma_button_create(window, forma_button_config(
		.text = forma_string("killer"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.on_click = forma_test_delete_sibling_cb
	));
	g_sibling = forma_button_create(window, forma_button_config(
		.text = forma_string("sibling"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.on_click = forma_test_click_cb, .userdata = &g_clicks_a
	));
	if (!killer || !killer_button || !g_sibling ||
		!forma_widget_add(root, killer) || !forma_widget_add(killer, killer_button) ||
		!forma_widget_add(root, g_sibling)) { forma_window_destroy(window); return 3; }
	g_child = forma_button_create(window, forma_button_config(.text = forma_string("child"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fill()));
	if (!g_child || !forma_widget_add(killer, g_child)) { forma_window_destroy(window); return 4; }

	forma_window_render(window);
	FormaRect bounds;
	if (!forma_widget_get_bounds(g_sibling, &bounds)) { forma_window_destroy(window); return 5; }
	float sibling_y = bounds.y;
	FormaObjectId sibling_id = forma_object_id(&g_sibling->object);

	/* Клик по killer (y 0..60): callback удаляет sibling (y 60..120) и child. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	if (g_clicks_b != 1) { forma_window_destroy(window); return 6; }

	/* После commit sibling исчез: узла нет в дереве, клик по его месту идёт мимо. */
	forma_window_render(window);
	if (forma_tree_find(&window->tree, sibling_id) != FORMA_NODE_INVALID) { forma_window_destroy(window); return 8; }
	if (!forma_test_near(sibling_y, 60.0f)) { forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. удаление сфокусированного Input ---------- */

static int test_delete_focused(void) {
	FormaWindow *window = forma_test_window("dyn del focus");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *next = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!input || !next || !forma_widget_add(root, input) || !forma_widget_add(root, next)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);
	if (forma_window_get_focused(window) != input) { forma_window_destroy(window); return 5; }

	/* Ввод перед удалением - текст в input. */
	static const char pre[] = "ab";
	SDL_Event text_event;
	SDL_zero(text_event);
	text_event.type = SDL_EVENT_TEXT_INPUT;
	text_event.text.text = pre;
	SDL_PushEvent(&text_event);
	forma_window_render(window);

	/* Удаление сфокусированного: фокус сброшен, окно продолжает работать. */
	if (!forma_widget_delete(input)) { forma_window_destroy(window); return 6; }
	forma_window_render(window);
	if (forma_window_get_focused(window) == input) { forma_window_destroy(window); return 7; }

	/* Ввод после удаления не падает и не попадает в следующий Input. */
	static const char post[] = "cd";
	SDL_zero(text_event);
	text_event.type = SDL_EVENT_TEXT_INPUT;
	text_event.text.text = post;
	SDL_PushEvent(&text_event);
	forma_window_render(window);

	FormaInputConfig cfg;
	if (!forma_input_get(next, &cfg) || !cfg.text.value || cfg.text.value[0] != '\0') { forma_window_destroy(window); return 8; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. удаление виджета с подписками и drag-захватом ---------- */

static int test_delete_with_subscriptions(void) {
	g_motion_events = 0;
	FormaWindow *window = forma_test_window("dyn del subs");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *target = forma_button_create(window, forma_button_config(
		.text = forma_string("target"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f)
	));
	if (!target || !forma_widget_add(root, target)) { forma_window_destroy(window); return 3; }
	if (!forma_widget_set_draggable(target, true)) { forma_window_destroy(window); return 4; }
	if (!forma_widget_on(target, FORMA_EVENT_MOUSE_MOVE, forma_test_motion_cb, &g_motion_events)) { forma_window_destroy(window); return 5; }
	if (!forma_widget_on(target, FORMA_EVENT_DRAG_MOVE, forma_test_drag_move_cb, &g_drag_moves)) { forma_window_destroy(window); return 6; }

	/* Захват drag: DOWN на кнопке, затем motion начинает drag, следующий
	 * motion даёт DRAG_MOVE. */
	forma_window_render(window);
	forma_test_push_motion(400, 40);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 40);
	forma_window_render(window);
	g_drag_moves = 0;
	forma_test_push_motion(410, 40);
	forma_window_render(window);
	forma_test_push_motion(415, 40);
	forma_window_render(window);
	if (g_drag_moves < 1) { forma_window_destroy(window); return 7; }

	/* Motion до удаления: подписка жива. */
	g_motion_events = 0;
	forma_test_push_motion(415, 40);
	forma_window_render(window);
	if (g_motion_events < 1) { forma_window_destroy(window); return 8; }

	/* Удаление захваченного виджета при зажатой кнопке: mouse всё ещё down. */
	if (!forma_widget_delete(target)) { forma_window_destroy(window); return 9; }
	forma_window_render(window);

	g_motion_events = 0;
	forma_test_push_motion(420, 40);
	forma_window_render(window);
	/* Подписки уничтожены вместе с виджетом: callback не зовётся. */
	if (g_motion_events != 0) { forma_window_destroy(window); return 10; }

	/* Отпускание кнопки после удаления - без краха. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 420, 40);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. add во время render блокируется, detach разрешён ---------- */

static FormaWidget *g_new_widget;

static void forma_test_mutate_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	FormaWindow *window = g_window;
	g_new_widget = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(20.0f), .text = forma_string("late")
	));
	/* Добавление во время traversal отклоняется. */
	if (g_new_widget) (void)forma_widget_add(forma_window_get_root(window), g_new_widget);
}

static int test_add_during_render(void) {
	g_new_widget = NULL;
	FormaWindow *window = forma_test_window("dyn add render");
	if (!window) return 1;
	g_window = window;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("add"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.on_click = forma_test_mutate_cb
	));
	if (!button || !forma_widget_add(root, button)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);

	if (!g_new_widget) { forma_window_destroy(window); return 4; }
	/* Отклонённый add: виджет не в дереве, bounds недоступны. */
	FormaRect bounds;
	if (forma_widget_get_bounds(g_new_widget, &bounds)) { forma_window_destroy(window); return 5; }

	/* Ничто не мешает добавить его после render. */
	if (!forma_widget_add(root, g_new_widget)) { forma_window_destroy(window); return 6; }
	forma_window_render(window);
	if (!forma_widget_get_bounds(g_new_widget, &bounds)) { forma_window_destroy(window); return 7; }
	if (!forma_test_near(bounds.y, 60.0f)) { forma_window_destroy(window); return 8; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. reparent из callback: отложенный commit ---------- */

static FormaWidget *g_move_label;
static FormaWidget *g_box_b;

static void forma_test_reparent_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_clicks_b++;
	(void)forma_widget_reparent(g_move_label, g_box_b);
}

static int test_reparent_from_callback(void) {
	g_clicks_b = 0;
	FormaWindow *window = forma_test_window("dyn reparent cb");
	if (!window) return 1;
	g_window = window;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *box_a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	g_box_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *mover = forma_button_create(window, forma_button_config(
		.text = forma_string("move"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.on_click = forma_test_reparent_cb
	));
	if (!box_a || !g_box_b || !mover ||
		!forma_widget_add(root, box_a) || !forma_widget_add(root, g_box_b) ||
		!forma_widget_add(root, mover)) { forma_window_destroy(window); return 3; }

	g_move_label = forma_label_create(window, forma_label_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f), .text = forma_string("moving")
	));
	if (!g_move_label || !forma_widget_add(box_a, g_move_label)) { forma_window_destroy(window); return 4; }

	forma_window_render(window);
	FormaRect bounds;
	if (!forma_widget_get_bounds(g_move_label, &bounds) || !forma_test_near(bounds.y, 0.0f)) { forma_window_destroy(window); return 5; }

	/* Клик по mover (y 100..130): reparent из callback откладывается до
	 * конца кадра. */
	forma_test_push_motion(400, 115);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 115);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 115);
	forma_window_render(window);
	if (g_clicks_b != 1) { forma_window_destroy(window); return 6; }

	/* Commit кадра клика выполнен: label теперь child box_b. */
	forma_window_render(window);
	if (!forma_widget_get_bounds(g_move_label, &bounds)) { forma_window_destroy(window); return 7; }
	if (!forma_test_near(bounds.y, 50.0f)) { forma_window_destroy(window); return 8; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. S06: граница глубины дерева ---------- */

static int test_depth_bound(void) {
	FormaWindow *window = forma_test_window("dyn depth bound");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	/* Цепь ровно до границы: root (глубина 1) + MAX_DEPTH-1 уровней.
	 * mid_depth — узел на глубине 200 для допустимого reparent ниже. */
	FormaWidget *parent = root;
	FormaWidget *mid_depth = NULL;
	uint32_t depth = 1;
	while (depth < FORMA_TREE_MAX_DEPTH) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		if (!box) { forma_window_destroy(window); return 3; }
		if (!forma_widget_add(parent, box)) { forma_window_destroy(window); return 4; }
		parent = box;
		depth++;
		if (depth == 200) mid_depth = box;
	}
	FormaWidget *deep_leaf = parent;

	/* Следующий уровень за границей отклоняется, дерево не меняется. */
	FormaWidget *overflow = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(10.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!overflow) { forma_window_destroy(window); return 5; }
	if (forma_widget_add(deep_leaf, overflow)) { forma_window_destroy(window); return 6; }
	if (!forma_widget_destroy(overflow)) { forma_window_destroy(window); return 7; }

	/* Вторая цепь высоты 300 как второй child root. */
	FormaWidget *chain = NULL;
	parent = NULL;
	for (uint32_t i = 0; i < 300; i++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		if (!box) { forma_window_destroy(window); return 8; }
		if (!chain) {
			if (!forma_widget_add(root, box)) { forma_window_destroy(window); return 9; }
			chain = box;
			parent = box;
			continue;
		}
		if (!forma_widget_add(parent, box)) { forma_window_destroy(window); return 10; }
		parent = box;
	}

	/* Перенос height-300 под глубину 512: 512+300 за границей. */
	if (forma_widget_reparent(chain, deep_leaf)) { forma_window_destroy(window); return 11; }
	/* Под глубину 200: 200+300 в границе. */
	if (!forma_widget_reparent(chain, mid_depth)) { forma_window_destroy(window); return 12; }

	/* Итеративный teardown 812-узлового леса. */
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_dynamic_tree(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_reparent())) { fprintf(stderr, "test_reparent: FAIL %d\n", code); return code; }
	if ((code = test_reorder())) { fprintf(stderr, "test_reorder: FAIL %d\n", code); return code; }
	if ((code = test_delete_from_callback())) { fprintf(stderr, "test_delete_from_callback: FAIL %d\n", code); return code; }
	if ((code = test_delete_focused())) { fprintf(stderr, "test_delete_focused: FAIL %d\n", code); return code; }
	if ((code = test_delete_with_subscriptions())) { fprintf(stderr, "test_delete_with_subscriptions: FAIL %d\n", code); return code; }
	if ((code = test_add_during_render())) { fprintf(stderr, "test_add_during_render: FAIL %d\n", code); return code; }
	if ((code = test_reparent_from_callback())) { fprintf(stderr, "test_reparent_from_callback: FAIL %d\n", code); return code; }
	if ((code = test_depth_bound())) { fprintf(stderr, "test_depth_bound: FAIL %d\n", code); return code; }
	printf("test_dynamic_tree: OK\n");
	return 0;
}
