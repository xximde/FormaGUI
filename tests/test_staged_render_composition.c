#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * R2/S2: композиция staged-поддеревьев во время render-фазы.
 *
 * Гейты render-фазы должны запрещать только мутации active topology.
 * Добавление под staged-верх (parent не linked) не меняет active topology
 * и не участвует в traversal — разрешено и в кадре, для императивного
 * forma_widget_add и декларативного forma_ui_add. Root-install (ui_build,
 * set_root) и add под активный parent остаются отклонёнными в кадре.
 *
 * Это механика, оживляющая составные шаблоны RecyclerView/Showcase:
 * instance-root создаётся в render-синхронизации как staged-верх, дети
 * добавляются под него в той же фазе.
 *
 * F2: linked ≠ active. Составленное в кадре staged-поддерево произвольной
 * глубины имеет linked-промежуточные узлы, недостижимые из root forest;
 * add под них — по-прежнему staged-композиция, не мутация active topology.
 * Гейт отличает их по forma_tree_node_active.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *g_window;
static FormaWidget *g_staged_box;
static bool g_add_result;
static bool g_add_ran;
static FormaUIResult g_ui_add_result;
static bool g_ui_add_ran;
static bool g_active_add_result;
static bool g_active_add_ran;
static bool g_root_install_result;
static bool g_root_install_ran;

static void counters_reset(void) {
	g_add_result = false;
	g_add_ran = false;
	g_ui_add_result = (FormaUIResult){0};
	g_ui_add_ran = false;
	g_active_add_result = false;
	g_active_add_ran = false;
	g_root_install_result = false;
	g_root_install_ran = false;
}

static void compose_in_frame(FormaWidget *widget, void *userdata);

static FormaWidget *test_scene_with(FormaButtonClickFn on_click) {
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("staged render composition"), .width = 400, .height = 300
	));
	if (!g_window) return NULL;
	FormaFont *font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(g_window, font)) return NULL;
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(g_window, root)) return NULL;
	FormaWidget *button = forma_button_create(g_window, forma_button_config(
		.text = forma_string("go"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.on_click = on_click
	));
	if (!button || !forma_widget_add(root, button)) return NULL;
	return root;
}

static FormaWidget *test_scene(void) {
	return test_scene_with(compose_in_frame);
}

static bool node_linked(const FormaWidget *widget) {
	FormaNodeIndex node = forma_tree_find(&g_window->tree, forma_object_id(&widget->object));
	return node != FORMA_NODE_INVALID && forma_tree_node_linked(&g_window->tree, node);
}

static bool node_active(const FormaWidget *widget) {
	FormaNodeIndex node = forma_tree_find(&g_window->tree, forma_object_id(&widget->object));
	return node != FORMA_NODE_INVALID && forma_tree_node_active(&g_window->tree, node);
}

static void push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button(int button, bool down, float x, float y) {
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

static void run_click(void) {
	push_motion(200.0f, 20.0f);
	forma_window_render(g_window);
	push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 200.0f, 20.0f);
	forma_window_render(g_window);
	push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 200.0f, 20.0f);
	forma_window_render(g_window);
}

/* ---------- колбэк кадра ---------- */

static void compose_in_frame(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;

	/* Императивный путь: label под staged-верх в render-фазе. */
	FormaWidget *label = forma_label_create(g_window, forma_label_config(
		.text = forma_string("imperative"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)
	));
	g_add_ran = true;
	g_add_result = label && forma_widget_add(g_staged_box, label);

	/* Декларативный путь: ui_add на staged-верх в render-фазе. */
	g_ui_add_ran = true;
	g_ui_add_result = forma_ui_add(g_staged_box, FuiLabel(
		.text = forma_string("declarative"), .name = forma_string("staged_child")));

	/* Регрессия: add под АКТИВНЫЙ parent в кадре по-прежнему отклоняется. */
	FormaWidget *active_root = forma_window_get_root(g_window);
	FormaWidget *rejected = forma_label_create(g_window, forma_label_config(
		.text = forma_string("rejected"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)
	));
	g_active_add_ran = true;
	g_active_add_result = rejected && forma_widget_add(active_root, rejected);
	if (rejected && !g_active_add_result) forma_widget_discard_unattached(rejected);

	/* Регрессия: root-install в кадре по-прежнему отклоняется. */
	g_root_install_ran = true;
	g_root_install_result = forma_window_set_root(g_window, g_staged_box);
}

/* ---------- тесты ---------- */

/* Композиция под staged-верх в кадре: императивный add, декларативный ui_add,
 * отклонение active-мутаций, перенос staged-дерева в active после кадра. */
static int test_compose_staged_in_render(void) {
	counters_reset();
	FormaWidget *root = test_scene();
	CHECK(root, 1, "scene");

	g_staged_box = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f)
	));
	CHECK(g_staged_box, 3, "staged box create");
	CHECK(!node_linked(g_staged_box), 4, "box must be staged before frame");

	run_click();
	CHECK(g_add_ran, 5, "callback не выполнен");
	CHECK(g_add_result, 6, "imperative add under staged top rejected in frame");
	CHECK(g_ui_add_ran && forma_ui_ok(g_ui_add_result), 7, "ui_add under staged top rejected in frame");
	CHECK(g_active_add_ran && !g_active_add_result, 8, "add under active parent must stay rejected in frame");
	CHECK(g_root_install_ran && !g_root_install_result, 9, "root install must stay rejected in frame");

	CHECK(!node_linked(g_staged_box), 10, "staged box must stay staged after frame");

	/* Перенос staged-дерева (box + 2 детей) в active topology после кадра. */
	FormaWidget *root_after = forma_window_get_root(g_window);
	CHECK(forma_widget_add(root_after, g_staged_box), 11, "attach composed staged tree");
	CHECK(node_linked(g_staged_box), 12, "box linked after attach");

	forma_window_render(g_window);
	forma_window_render(g_window);
	CHECK(!forma_widget_is_detached(g_staged_box), 13, "composed subtree not detached after attach");
	CHECK(forma_tree_is_visible(&g_window->tree,
		forma_tree_find(&g_window->tree, forma_object_id(&g_staged_box->object))), 14,
		"composed subtree visible after attach");

	forma_window_destroy(g_window);
	printf("OK staged: composition in render frame, deferred activation\n");
	return 0;
}

/* Инвариант цикла: staged-верх с собранным поддеревом нельзя линковать под
 * собственного staged-потомка (forma_tree_attach отсекает цикл подъёмом по
 * parent-цепочке). Отклонение попадает в журнал (ADD_FAILED/TREE_REJECTED),
 * topology остаётся корректной, повторный attach работает. */
static int test_compose_cycle_rejected(void) {
	FormaWidget *root = test_scene();
	CHECK(root, 1, "scene");

	FormaWidget *outer = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(50.0f)
	));
	FormaWidget *inner = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(50.0f)
	));
	CHECK(outer && inner, 2, "staged boxes");
	CHECK(forma_widget_add(outer, inner), 3, "compose staged subtree");
	CHECK(!node_active(outer) && !node_active(inner), 4, "both staged (unreachable)");

	FormaNodeIndex outer_node = forma_tree_find(&g_window->tree, forma_object_id(&outer->object));
	FormaNodeIndex inner_node = forma_tree_find(&g_window->tree, forma_object_id(&inner->object));

	/* Цикл: attach outer под inner (внутренний узел поддерева outer). */
	CHECK(!forma_widget_add(inner, outer), 5, "cycle attach must be rejected");
	CHECK(!node_active(outer), 6, "outer stays staged after rejection");
	CHECK(forma_tree_parent(&g_window->tree, inner_node) == outer_node, 7, "inner parent unchanged");
	CHECK(forma_tree_parent(&g_window->tree, outer_node) == FORMA_NODE_INVALID, 8, "outer still staged top");

	/* Журнал: ERROR-запись последней ошибки вызывающего потока. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 9, "diag error recorded");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 10, "diag reason");
	CHECK(err.record.value == (uint32_t)FORMA_DIAG_CAUSE_TREE_REJECTED, 11, "diag cause");
	CHECK(err.record.object_id == forma_object_id(&outer->object), 12, "diag object id");

	/* Дерево живо: оба staged-верхах линкуются штатно после отказа. */
	FormaWidget *root_after = forma_window_get_root(g_window);
	CHECK(root_after, 13, "root alive");
	CHECK(forma_widget_add(root_after, outer), 14, "outer attach works after rejection");
	CHECK(node_linked(outer), 15, "outer linked");

	forma_window_render(g_window);
	CHECK(forma_tree_is_visible(&g_window->tree, inner_node), 16, "inner visible with outer");

	forma_window_destroy(g_window);
	printf("OK staged: cycle attach rejected, journal records it\n");
	return 0;
}

/* ---------- F2: linked ≠ active, вложенная staged-композиция в кадре ------- */

#define F2_CHAIN_LEVELS 5

static FormaWidget *g_f2_chain[F2_CHAIN_LEVELS];
static bool g_f2_chain_added[F2_CHAIN_LEVELS - 1];
static bool g_f2_ui_compose_ok;
static bool g_f2_ui_active_rejected;
static bool g_f2_cycle_rejected;
static bool g_f2_depth_rejected;
static FormaObjectId g_f2_depth_reject_id;
static bool g_f2_active_attach_rejected;
static bool g_f2_decl_attach_ok;
static FormaWidget *g_f2_decl_top;

/* Кадровый колбэк: пятиуровневая императивная staged-композиция, цикл,
 * эквивалентная декларативная композиция, предел глубины (последний отказ —
 * его запись проверяется в журнале). */
static void compose_deep_in_frame(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;

	for (int i = 0; i < F2_CHAIN_LEVELS; i++) {
		g_f2_chain[i] = forma_box_create(g_window, forma_box_config(
			.size.width = forma_size_fixed(20.0f), .size.height = forma_size_fixed(20.0f)));
		if (!g_f2_chain[i]) return;
	}
	for (int i = 0; i + 1 < F2_CHAIN_LEVELS; i++)
		g_f2_chain_added[i] = forma_widget_add(g_f2_chain[i], g_f2_chain[i + 1]);

	/* Цикл: staged-верх под собственного staged-потомка — отсекается
	 * подъёмом по parent-цепочке и в кадре. */
	g_f2_cycle_rejected = !forma_widget_add(g_f2_chain[1], g_f2_chain[0]);

	/* Декларативный паритет: вложенная композиция под staged-верх в кадре. */
	g_f2_decl_top = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(20.0f), .size.height = forma_size_fixed(20.0f)));
	g_f2_ui_compose_ok = forma_ui_ok(forma_ui_add(g_f2_decl_top, FuiBox(
		.size.width = forma_size_fixed(16.0f), .size.height = forma_size_fixed(16.0f),
		FuiChildren(
			FuiBox(.size.width = forma_size_fixed(12.0f), .size.height = forma_size_fixed(12.0f),
				FuiChildren(
					FuiLabel(.text = forma_string("deep"))))))));

	/* Регрессия: декларативный add под АКТИВНЫЙ parent в кадре отклоняется
	 * (паритет с императивным гейтом). */
	FormaWidget *active_root = forma_window_get_root(g_window);
	g_f2_ui_active_rejected = !forma_ui_ok(forma_ui_add(active_root, FuiLabel(
		.text = forma_string("rejected"))));

	/* Предел глубины: продолжение цепочки до FORMA_TREE_MAX_DEPTH; следующий
	 * add отклоняется, лишний staged-верх уходит через discard (S05). */
	FormaWidget *tail = g_f2_chain[F2_CHAIN_LEVELS - 1];
	uint32_t depth = F2_CHAIN_LEVELS;
	for (;;) {
		FormaWidget *next = forma_box_create(g_window, forma_box_config(
			.size.width = forma_size_fixed(4.0f), .size.height = forma_size_fixed(4.0f)));
		if (!next) break;
		if (!forma_widget_add(tail, next)) {
			g_f2_depth_rejected = true;
			g_f2_depth_reject_id = forma_object_id(&next->object);
			(void)forma_widget_discard_unattached(next);
			break;
		}
		tail = next;
		depth++;
		if (depth > FORMA_TREE_MAX_DEPTH) break;
	}
}

static int test_compose_staged_deep_in_render(void) {
	memset(g_f2_chain, 0, sizeof(g_f2_chain));
	g_f2_ui_compose_ok = false;
	g_f2_ui_active_rejected = false;
	g_f2_cycle_rejected = false;
	g_f2_depth_rejected = false;
	g_f2_active_attach_rejected = false;
	g_f2_decl_attach_ok = false;
	g_f2_decl_top = NULL;

	FormaWidget *root = test_scene_with(compose_deep_in_frame);
	CHECK(root, 1, "scene");

	run_click();
	for (int i = 0; i + 1 < F2_CHAIN_LEVELS; i++)
		CHECK(g_f2_chain_added[i], 2, "nested staged add under linked parent rejected in frame");

	/* linked-цепочка без active-достижимости: верх остаётся staged-top
	 * (unlinked), промежуточные уровни linked, но недостижимы из root forest. */
	CHECK(g_f2_chain[0], 3, "chain top created");
	CHECK(!node_linked(g_f2_chain[0]), 3, "chain top stays staged (unlinked)");
	CHECK(!node_active(g_f2_chain[0]), 4, "chain top must stay unreachable");
	for (int i = 1; i < F2_CHAIN_LEVELS; i++) {
		CHECK(node_linked(g_f2_chain[i]), 3, "chain node linked");
		CHECK(!node_active(g_f2_chain[i]), 4, "chain node must stay unreachable");
	}
	CHECK(g_f2_cycle_rejected, 5, "cycle attach must be rejected in frame");
	CHECK(g_f2_depth_rejected, 6, "depth limit must reject in-frame chain growth");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 7, "diag error recorded");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 8, "diag reason");
	CHECK(err.record.value == (uint32_t)FORMA_DIAG_CAUSE_TREE_REJECTED, 9, "diag cause");
	CHECK(err.record.object_id == g_f2_depth_reject_id, 10, "diag object id (перебор глубины)");

	CHECK(g_f2_ui_compose_ok, 11, "nested declarative composition rejected in frame");
	CHECK(g_f2_ui_active_rejected, 12, "ui_add under active parent must stay rejected");

	/* 512-цепочка не переносится в active topology (глубина корня+512 > лимит),
	 * а трёхуровневое декларативное staged-дерево переносится и видно. */
	FormaWidget *root_after = forma_window_get_root(g_window);
	g_f2_active_attach_rejected = !forma_widget_add(root_after, g_f2_chain[0]);
	CHECK(g_f2_active_attach_rejected, 13, "512-deep staged chain must stay staged");
	CHECK(forma_widget_add(root_after, g_f2_decl_top), 14, "attach composed declarative tree");

	forma_window_render(g_window);
	forma_window_render(g_window);
	FormaNodeIndex decl_node = forma_tree_find(&g_window->tree,
		forma_object_id(&g_f2_decl_top->object));
	CHECK(decl_node != FORMA_NODE_INVALID && forma_tree_is_visible(&g_window->tree, decl_node),
		15, "composed declarative tree visible after attach");

	forma_window_destroy(g_window);
	printf("OK staged: deep composition in render, cycle/depth guards intact\n");
	return 0;
}

/* ---------- F2: составной шаблон RecyclerView в render-синхронизации ------- */

#define F2_TID 1u

static FormaWindow *g_f2_recycler_window;
static bool g_f2_create_level2_ok;
static bool g_f2_fill_ui_ok;
static FormaWidget *g_f2_created_root;
static FormaWidget *g_f2_created_child;
static FormaWidget *g_f2_created_grand;

static unsigned f2_template_for(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	return F2_TID;
}

static void f2_bind_noop(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	(void)userdata;
}

/* create: двухуровневая staged-композиция в render-фазе. Второй add идёт
 * под linked-потомка корня (не active) — воспроизведение F2. */
static FormaWidget *f2_composite_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	FormaWidget *root = forma_box_create(g_f2_recycler_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(2.0f)));
	if (!root) return NULL;
	g_f2_created_root = root;
	FormaWidget *child = forma_box_create(g_f2_recycler_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(10.0f)));
	if (!child || !forma_widget_add(root, child)) return root;
	g_f2_created_child = child;
	FormaWidget *grand = forma_label_create(g_f2_recycler_window, forma_label_config(
		.text = forma_string("grand"), .size.width = forma_size_fill()));
	g_f2_create_level2_ok = grand && forma_widget_add(child, grand);
	if (g_f2_create_level2_ok) g_f2_created_grand = grand;
	return root;
}

/* fill: корень экземпляра уже active — декларативный add разрешён только
 * благодаря factory_depth-паритету с императивным D02-гейтом. */
static void f2_composite_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	g_f2_fill_ui_ok = forma_ui_ok(forma_ui_add(root, FuiLabel(
		.text = forma_string("declarative fill"), .size.width = forma_size_fill())));
}

static int test_recycler_composite_staged(void) {
	g_f2_create_level2_ok = false;
	g_f2_fill_ui_ok = false;
	g_f2_created_root = NULL;
	g_f2_created_child = NULL;
	g_f2_created_grand = NULL;

	g_f2_recycler_window = forma_window_create(forma_window_config(
		.title = forma_string("staged recycler composite"), .width = 400, .height = 300));
	CHECK(g_f2_recycler_window, 1, "window");
	FormaFont *font = forma_font_load(g_f2_recycler_window, "fonts/sharetech.otf", 18.0f);
	CHECK(font && forma_window_set_font(g_f2_recycler_window, font), 2, "font");

	FormaWidget *root = forma_box_create(g_f2_recycler_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(root && forma_window_set_root(g_f2_recycler_window, root), 3, "root");

	FormaWidget *recycler = forma_recycler_create(g_f2_recycler_window, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.template_fn = f2_template_for
	});
	CHECK(recycler && forma_widget_add(root, recycler), 4, "recycler");

	FormaRecyclerTemplate t = {
		.template_id = F2_TID, .create = f2_composite_create, .bind = f2_bind_noop,
		.fill = f2_composite_fill
	};
	CHECK(forma_recycler_add_template(recycler, &t), 5, "add template");
	CHECK(forma_recycler_set_count(recycler, 1), 6, "set count");

	/* Render-синхронизация: create/fill — колбэки кадра. */
	forma_window_render(g_f2_recycler_window);

	CHECK(g_f2_create_level2_ok, 7, "staged add under linked node rejected in create (F2)");
	CHECK(g_f2_fill_ui_ok, 8, "declarative add under active root rejected in fill");

	/* Экземпляр прикреплён к узлу recycler; составное поддерево достижимо.
	 * После rebase на Box внутреннего viewport нет: физические строки — дети
	 * узла recycler; detached pool и zero-size placeholder-строки экземплярами
	 * не считаются — как в recycler_census из test_recycler.c. */
	FormaTree *tree = &g_f2_recycler_window->tree;
	FormaNodeIndex recycler_node = forma_tree_find(tree, forma_object_id(&recycler->object));
	CHECK(recycler_node != FORMA_NODE_INVALID, 9, "recycler node");
	unsigned instance_roots = 0;
	for (FormaNodeIndex item = forma_tree_first_child(tree, recycler_node);
		item != FORMA_NODE_INVALID;
		item = forma_tree_next_sibling(tree, item)) {
		FormaWidget *item_widget = forma_tree_widget(tree, item);
		if (!item_widget) continue;
		if (forma_tree_is_detached(tree, item)) continue;
		if (item_widget->dimensions.width.mode == FORMA_SIZE_FIXED && item_widget->dimensions.width.value == 0.0f) continue;
		instance_roots++;
		CHECK(item_widget == g_f2_created_root, 10, "attached instance is create root");
		FormaNodeIndex sub = forma_tree_first_child(tree, item);
		CHECK(sub != FORMA_NODE_INVALID && forma_tree_widget(tree, sub) == g_f2_created_child,
			11, "composite child under instance root");
		FormaNodeIndex grand = sub != FORMA_NODE_INVALID ? forma_tree_first_child(tree, sub) : FORMA_NODE_INVALID;
		CHECK(grand != FORMA_NODE_INVALID && forma_tree_widget(tree, grand) == g_f2_created_grand,
			12, "composed two-level subtree under instance root");
		CHECK(forma_tree_is_visible(tree, grand), 13, "composite subtree visible");
	}
	CHECK(instance_roots == 1, 14, "one instance attached");

	forma_window_render(g_f2_recycler_window);
	forma_window_destroy(g_f2_recycler_window);
	g_f2_recycler_window = NULL;
	printf("OK staged: recycler composite template in render sync\n");
	return 0;
}

int forma_test_entry_test_staged_render_composition(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_compose_staged_in_render())) return code;
	if ((code = test_compose_cycle_rejected())) return code;
	if ((code = test_compose_staged_deep_in_render())) return code;
	if ((code = test_recycler_composite_staged())) return code;
	printf("test_staged_render_composition: OK\n");
	return 0;
}
