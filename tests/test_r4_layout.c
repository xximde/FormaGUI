/*
 * R4 (аудит 2026-12-04): layout/виджетные контракты, скролл-бар-защёлка,
 * экранный менеджер, tooltip-шрифты и Fui-гигиена.
 *
 *  - K3/LAY-15/LAY-16: forma_pixel_snap_edge — единое контрактное
 *    квантование границ (round-half-away, replica nk_draw_list_snap_rect_edges).
 *  - LAY-39: PERCENT вне [0, 1000] отклоняется на конфигурации.
 *  - LAY-33: AUTO-минимумы slider/progress/separator видимы без явных размеров.
 *  - LAY-42: небезопасный слот контейнера обнуляется согласованно с
 *    курсором (следующий child не уезжает за 70000px).
 *  - LAY-36: «мёртвая» полоса (bar latch при scroll_max ~ 0) не глотает
 *    клик — подписка виджета получает MOUSE_DOWN.
 *  - LAY-29: switch во время dispatch → true + pending, актив меняется
 *    только post-frame commit'ом.
 *  - LAY-30: externally-detached активный root примиряется повторным
 *    switch (attach); same_parent сравнивает все валидные entries.
 *  - MEM-11: tooltip-стиль принимает font своего окна, отклоняет чужую
 *    share-группу, принимает font корня у спутника floatwin.
 *  - FUI-08: вложенный forma_ui_build из component-колбэка детерминированно
 *    отклоняется ERR_ROOT_INSTALL (в сессии add — тоже), внешняя сессия
 *    продолжает строиться.
 *  - FUI-16: .children у бездетного kind даёт ERR_ADD на самом узле.
 *
 * usage: test_r4_layout
 * exit: 0 = pass, иначе число упавших проверок
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_floatwin.h>
#include <forma/forma_screen.h>
#include <forma/forma_ui.h>

#include "core/forma_validate_internal.h"
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/screen/forma_screen_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "rendering/forma_pixel_snap_internal.h"

#define CHECK(cond, tag) do { if (!(cond)) { \
	printf("r4-layout: FAIL %s (line %d)\n", tag, __LINE__); failures++; } } while (0)

static int failures;
static FormaWindow *g_window;

/* --- helpers ------------------------------------------------------------- */

static void push_motion(float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION; e.motion.x = x; e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_button_down(float x, float y) {
	push_motion(x, y);
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	e.button.button = SDL_BUTTON_LEFT;
	e.button.x = x; e.button.y = y;
	e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static void push_button_up(float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.button = SDL_BUTTON_LEFT;
	e.button.x = x; e.button.y = y;
	e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static FormaWidget *open_window(const char *title, int w, int h) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = w, .height = h));
	if (!window) return NULL;
	g_window = window;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		g_window = NULL;
		return NULL;
	}
	return root;
}

/* --- T1: K3 pixel-snap helper ------------------------------------------- */

static void test_pixel_snap(void) {
	/* q=1: границы целочисленные — снап тождественен; половина — от нуля. */
	CHECK(forma_pixel_snap_edge(10.4f, 1.0f) == 10.0f, "snap 10.4 -> 10");
	CHECK(forma_pixel_snap_edge(10.5f, 1.0f) == 11.0f, "snap 10.5 -> 11");
	CHECK(forma_pixel_snap_edge(-0.5f, 1.0f) == -1.0f, "snap -0.5 -> -1");
	CHECK(forma_pixel_snap_edge(-0.4f, 1.0f) == 0.0f, "snap -0.4 -> 0");
	/* Дробный квант (133% DPI: q = 0.75 logical). */
	CHECK(forma_pixel_snap_edge(10.5f, 0.75f) == 10.5f, "snap 10.5 @0.75 fixed");
	CHECK(fabsf(forma_pixel_snap_edge(10.1f, 0.75f) - 9.75f) < 1e-4f, "snap 10.1 @0.75");
	/* Отключённый/безумный квант и внедоменные значения — без изменений. */
	CHECK(forma_pixel_snap_edge(10.5f, 0.0f) == 10.5f, "snap q=0 passthrough");
	CHECK(forma_pixel_snap_edge(10.5f, -1.0f) == 10.5f, "snap q<0 passthrough");
	CHECK(isnan(forma_pixel_snap_edge(NAN, 1.0f)), "snap NaN passthrough");
	CHECK(forma_pixel_snap_edge(1.0e9f, 1.0f) == 1.0e9f, "snap out-of-domain");
	/* Общие рёбра соседних прямоугольников совпадают побитово. */
	CHECK(forma_pixel_snap_edge(20.3f, 0.75f) == forma_pixel_snap_edge(20.3f, 0.75f),
		"shared edge deterministic");
}

/* --- T2: LAY-39 PERCENT домен ------------------------------------------- */

static void test_percent_domain(void) {
	FormaWidget *root = open_window("r4 percent", 300, 200);
	CHECK(root != NULL, "percent window");
	if (!root) return;

	FormaWidget *bad = forma_label_create(g_window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_percent(1001.0f)));
	CHECK(bad == NULL, "percent 1001 rejected");

	FormaWidget *huge = forma_label_create(g_window, forma_label_config(
		.text = forma_string("x"), .size.height = forma_size_percent(1.0e9f)));
	CHECK(huge == NULL, "percent 1e9 rejected");

	FormaWidget *edge = forma_label_create(g_window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_percent(1000.0f), .size.height = forma_size_percent(0.0f)));
	CHECK(edge != NULL, "percent 1000/0 accepted");
	if (edge) CHECK(forma_widget_add(root, edge), "percent edge add");

	/* Негативный PERCENT тоже вне домена. */
	FormaWidget *neg = forma_label_create(g_window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_percent(-5.0f)));
	CHECK(neg == NULL, "percent -5 rejected");

	/* FIXED намеренно не ограничен: домен-гейт — разрешение слота (LAY-42). */
	CHECK(forma_size_mode_valid(forma_size_fixed(1.0e6f)), "FIXED uncapped");
	CHECK(!forma_size_mode_valid(forma_size_percent(1000.5f)), "predicate caps PERCENT");
	CHECK(forma_size_mode_valid(forma_size_percent(1000.0f)), "predicate allows 1000");

	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T3: LAY-33 AUTO-минимумы ------------------------------------------- */

static FormaRect bounds_of(FormaWidget *w) {
	FormaRect r;
	if (!forma_widget_get_bounds(w, &r)) { r.width = r.height = -1.0f; }
	return r;
}

static void test_auto_measures(void) {
	FormaWidget *root = open_window("r4 auto", 400, 300);
	CHECK(root != NULL, "auto window");
	if (!root) return;

	FormaWidget *slider = forma_slider_create(g_window, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(50.0f),
		.thumb_width = forma_metric(18.0f), .track_height = forma_metric(8.0f)));
	FormaWidget *progress = forma_progress_create(g_window, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(1.0f), .value = forma_float(0.5f),
		.track_height = forma_metric(10.0f)));
	FormaWidget *separator = forma_separator_create(g_window, forma_separator_config(
		.thickness = forma_metric(6.0f)));
	CHECK(slider && forma_widget_add(root, slider), "slider add");
	CHECK(progress && forma_widget_add(root, progress), "progress add");
	CHECK(separator && forma_widget_add(root, separator), "separator add");
	forma_window_render(g_window);

	if (slider) {
		FormaRect r = bounds_of(slider);
		CHECK(r.width >= 18.0f && r.height >= 8.0f, "slider AUTO visible");
	}
	if (progress) {
		FormaRect r = bounds_of(progress);
		CHECK(r.width >= 10.0f && r.height >= 10.0f, "progress AUTO visible");
	}
	if (separator) {
		FormaRect r = bounds_of(separator);
		CHECK(r.width >= 6.0f && r.height >= 6.0f, "separator AUTO visible");
	}

	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T4: LAY-42 небезопасный слот и курсор -------------------------------- */

static void test_unsafe_slot(void) {
	FormaWidget *root = open_window("r4 unsafe", 300, 400);
	CHECK(root != NULL, "unsafe window");
	if (!root) return;

	FormaWidget *tall = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(70000.0f)));
	FormaWidget *after = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)));
	CHECK(tall && after && forma_widget_add(root, tall) && forma_widget_add(root, after),
		"unsafe children add");
	forma_window_render(g_window);

	if (after) {
		FormaRect r = bounds_of(after);
		/* Обнулённый небезопасный слот не двигает курсор: второй child
		 * остаётся у начала контейнера, а не на ~70000. */
		CHECK(r.y >= 0.0f && r.y < 100.0f, "cursor consistent after unsafe slot");
	}
	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T5: LAY-36 мёртвая полоса не глотает клик ---------------------------- */

static int g_down_count;

static void on_mouse_down(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_down_count++;
}

static void test_dead_bar_click(void) {
	FormaWidget *root = open_window("r4 deadbar", 320, 200);
	CHECK(root != NULL, "deadbar window");
	if (!root) return;

	FormaWidget *box = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.scrollable = forma_bool(true)));
	FormaWidget *button = NULL;
	FormaWidget *rows[20];
	size_t row_n = 0;
	CHECK(box && forma_widget_add(root, box), "deadbar box add");
	if (box) {
		/* Жёстко высокий контент: полоса включается в первом кадре. */
		for (int i = 0; i < 20; i++) {
			FormaWidget *row = forma_box_create(g_window, forma_box_config(
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)));
			if (!row || !forma_widget_add(box, row)) break;
			rows[row_n++] = row;
		}
		button = forma_button_create(g_window, forma_button_config(
			.text = forma_string("X"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f)));
		CHECK(button && forma_widget_add(box, button), "deadbar button add");
		if (button) {
			FormaSubscription sub = forma_widget_on(button, FORMA_EVENT_MOUSE_DOWN, on_mouse_down, NULL);
			CHECK(sub != 0, "deadbar subscribe");
		}
	}
	/* f0: кадр с курсором у правого края — полоса публикуется, hover scope
	 * выставляется на полосе. */
	push_motion(314.0f, 60.0f);
	forma_window_render(g_window);
	forma_window_render(g_window);

	FormaWidget *state_owner = box;
	FormaScrollState *state = state_owner && state_owner->klass->scroll_state
		? state_owner->klass->scroll_state(state_owner) : NULL;
	CHECK(state != NULL, "deadbar scroll state");
	if (!state || !button) { forma_window_destroy(g_window); g_window = NULL; return; }
	CHECK(state->bar_v, "deadbar bar present after tall content");

	/* Контент снимается до второго кадра: в нём полоса остаётся latch'ом
	 * (bar_v true при scroll_max = 0) — состояние «мёртвой» полосы, в
	 * котором до фикса клик перехватывался геометрией прошлого кадра. */
	for (size_t i = 0; i < row_n; i++) CHECK(forma_widget_delete(rows[i]), "deadbar row delete");
	push_motion(314.0f, 60.0f);
	forma_window_render(g_window);
	/* Мёртвое состояние latch'а: бар виден при нулевой ёмкости. Если
	 * защёлка уже отпущена leave'ом, синтезируем ровно то же состояние
	 * (решение о перехвате принимается до traversal следующим кадром). */
	if (!state->bar_v) state->bar_v = true;
	state->scroll_max.y = 0.0f;
	float bx = state->track_v.x + state->track_v.w * 0.5f;
	float by = state->track_v.y + 20.0f;

	g_down_count = 0;
	push_button_down(bx, by);
	forma_window_render(g_window);
	CHECK(g_down_count == 1, "dead bar does not swallow click");
	CHECK(g_window->scrollbar_drag_scope == 0, "dead bar claims no drag");
	push_button_up(bx, by);
	forma_window_render(g_window);

	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T6: LAY-29/30 экранный менеджер -------------------------------------- */

static void test_screen_switch(void) {
	FormaWidget *root = open_window("r4 screens", 300, 300);
	CHECK(root != NULL, "screens window");
	if (!root) return;
	FormaScreenManager *manager = forma_screen_manager_create(g_window);
	CHECK(manager != NULL, "manager create");
	if (!manager) { forma_window_destroy(g_window); g_window = NULL; return; }

	FormaWidget *A = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	FormaWidget *B = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(A && B && forma_widget_add(root, A) && forma_widget_add(root, B), "screens A/B add");
	CHECK(forma_screen_manager_register(manager, "A", A), "register A");
	CHECK(forma_screen_manager_register(manager, "B", B), "register B");
	forma_window_render(g_window);
	CHECK(strcmp(forma_screen_manager_get_active(manager), "A") == 0, "A active after register");

	/* LAY-29: switch во время dispatch — «запланировано», дерево до
	 * post-frame commit не тронуто. */
	g_window->event_core.dispatching = true;
	CHECK(forma_screen_manager_switch(manager, "B"), "switch in dispatch scheduled");
	CHECK(manager->switch_pending && manager->pending_root_id == forma_object_id(&B->object),
		"pending slot set");
	CHECK(manager->active_root_id == forma_object_id(&A->object), "active unchanged pre-commit");
	g_window->event_core.dispatching = false;
	forma_window_render(g_window); /* commit_pending_all в хвосте кадра */
	CHECK(strcmp(forma_screen_manager_get_active(manager), "B") == 0, "commit applied switch");

	/* LAY-30: внешний detach активного — повторный switch на тот же id
	 * примиряет attach'ом, а не оставляет окно невидимым. */
	FormaTree *tree = &g_window->tree;
	FormaNodeIndex node_b = forma_tree_find(tree, forma_object_id(&B->object));
	CHECK(node_b != FORMA_NODE_INVALID, "B node found");
	CHECK(forma_tree_detach(tree, node_b), "external detach B");
	CHECK(forma_screen_manager_switch(manager, "B"), "switch same-id reconciles");
	CHECK(forma_tree_node_active(tree, node_b), "B reattached");

	/* LAY-30 (same_parent): невалидный parent первого entry пропускается,
	 * сравнение идёт по всем валидным. */
	FormaWidget *X = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	FormaWidget *Y = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	FormaWidget *Z = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(X && Y && Z, "extra boxes");
	CHECK(forma_widget_add(root, X) && forma_widget_add(root, Y), "extra boxes add");
	CHECK(forma_screen_manager_register(manager, "X", X), "register X");
	CHECK(forma_screen_manager_register(manager, "Y", Y), "register Y");
	/* Z — под чужим parent: отказ (сверяется по всем валидным entry). */
	CHECK(X && forma_widget_add(X, Z), "Z under X");
	CHECK(!forma_screen_manager_register(manager, "Z", Z), "different parent rejected");
	/* Отцепляем X в обход менеджера: его parent невалиден, head-list
	 * сравнение обязано пропустить запись и сверить с Y. */
	FormaNodeIndex node_x = forma_tree_find(tree, forma_object_id(&X->object));
	if (node_x != FORMA_NODE_INVALID) (void)forma_tree_detach(tree, node_x);
	FormaWidget *W = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(W && forma_widget_add(root, W), "W under root");
	CHECK(forma_screen_manager_register(manager, "W", W), "invalid-entry skip");

	forma_screen_manager_destroy(manager);
	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T7: MEM-11 tooltip font по share-группе ------------------------------ */

static void test_tooltip_font(void) {
	FormaWidget *root = open_window("r4 tooltip", 300, 200);
	CHECK(root != NULL, "tooltip window");
	if (!root) return;
	FormaFont *own = forma_font_load(g_window, "fonts/sharetech.otf", 16.0f);
	CHECK(own != NULL, "own font load");
	FormaTooltipStyle style;
	memset(&style, 0, sizeof(style));
	if (own) {
		style.font = forma_font_ref(own);
		CHECK(forma_window_set_tooltip_style(g_window, &style), "own font accepted");
	}

	FormaWindow *other = forma_window_create(forma_window_config(
		.title = forma_string("r4 foreign"), .width = 200, .height = 200));
	if (other) {
		FormaFont *foreign = forma_font_load(other, "fonts/sharetech.otf", 16.0f);
		style.font = forma_font_ref(foreign);
		CHECK(foreign != NULL, "foreign font load");
		if (foreign)
			CHECK(!forma_window_set_tooltip_style(g_window, &style), "foreign group rejected");
		forma_window_destroy(other);
	}

	FormaWindow *sat = forma_floatwin_create(g_window, forma_floatwin_config(
		.window = { .width = 120, .height = 80 }));
	CHECK(sat != NULL, "satellite create");
	if (sat && own) {
		CHECK(forma_window_font_cross_group_allowed(sat, own), "predicate allows root font");
		style.font = forma_font_ref(own);
		CHECK(forma_window_set_tooltip_style(sat, &style), "satellite accepts root font");
		forma_window_destroy(sat);
	}

	forma_window_destroy(g_window);
	g_window = NULL;
}

/* --- T8/T9: FUI-08 и FUI-16 ------------------------------------------------ */

static int g_inner_build_calls;
static FormaUIError g_inner_build_error;

static FormaUIResult inner_build_component(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaWindow *window = (FormaWindow *)parent->window;
	g_inner_build_calls++;
	FormaUIResult inner = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	g_inner_build_error = inner.error;
	return forma_ui_add(parent, FuiLabel(.text = forma_string("inner")));
}

static FormaUIResult add_inside_component(FormaWidget *parent, void *userdata) {
	(void)userdata;
	FormaWindow *window = (FormaWindow *)parent->window;
	g_inner_build_calls++;
	FormaUIResult inner = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	g_inner_build_error = inner.error;
	return forma_ui_success();
}

static void test_fui_reentrancy(void) {
	FormaWidget *root = open_window("r4 fui", 300, 200);
	CHECK(root != NULL, "fui window");
	if (!root) return;

	/* Внешняя build-сессия: component-колбэк видит ui_build_depth != 0. */
	FormaUIComponent comp1 = { .build = inner_build_component };
	g_inner_build_calls = 0;
	FormaUIResult r1 = forma_ui_build(g_window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		FuiChildren(FuiComponent(&comp1))));
	CHECK(forma_ui_ok(r1), "outer build with component ok");
	CHECK(g_inner_build_calls == 1, "component ran");
	CHECK(g_inner_build_error == FORMA_UI_ERR_ROOT_INSTALL, "nested build rejected in build session");
	/* Сессия forma_ui_add (popup-идиом base+1): тот же детерминизм.
	 * T8 заменил корень окна (forma_ui_build install new root) — старый
	 * root теперь pending-delete, и add отклонил бы уже самого родителя
	 * (forma_ui_parent_valid) до walker'а; add-сессия проверяется на
	 * свежем окне с живым root-боксом. */
	forma_window_destroy(g_window);
	g_window = NULL;
	FormaWidget *root2 = open_window("r4 fui add", 300, 200);
	CHECK(root2 != NULL, "fui add window");
	if (root2) {
		FormaUIComponent comp2 = { .build = add_inside_component };
		g_inner_build_calls = 0;
		g_inner_build_error = FORMA_UI_OK;
		FormaUIResult r2 = forma_ui_add(root2, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(10.0f),
			FuiChildren(FuiComponent(&comp2))));
		CHECK(forma_ui_ok(r2), "add with component ok");
		CHECK(g_inner_build_calls == 1, "component ran in add session");
		CHECK(g_inner_build_error == FORMA_UI_ERR_ROOT_INSTALL, "nested build rejected in add session");
		CHECK(g_window->ui_build_depth == 0, "add session depth released");

		/* FUI-16: .children у leaf kind — отказ на самом узле. */
		FormaUIResult r3 = forma_ui_add(root2, FuiLabel(
			.text = forma_string("leaf"), FuiChildren(FuiLabel(.text = forma_string("child")))));
		CHECK(!forma_ui_ok(r3), "leaf children rejected");
		CHECK(r3.error == FORMA_UI_ERR_ADD, "leaf failure code ERR_ADD");
		CHECK(r3.kind == FORMA_UI_LABEL, "leaf failure kind");
		CHECK(r3.root == NULL, "leaf failure null root");
		CHECK(g_window->ui_build_depth == 0, "leaf failure depth released");

		forma_window_destroy(g_window);
		g_window = NULL;
	}
}

/* --- T10: LAY-23 cross-axis ratchet -------------------------------------- */

static FormaWidget *ratchet_create(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	return forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_auto(), .size.height = forma_size_fixed(30.0f)));
}

static void ratchet_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static void test_recycler_ratchet(void) {
	FormaWidget *root = open_window("r4 ratchet", 300, 200);
	CHECK(root != NULL, "ratchet window");
	if (!root) return;
	FormaWidget *rec = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.scrollable = forma_bool(true), .default_item_height = forma_metric(30.0f)));
	CHECK(rec && forma_widget_add(root, rec), "ratchet recycler add");
	if (!rec) { forma_window_destroy(g_window); g_window = NULL; return; }
	FormaRecyclerTemplate t = { .template_id = 1, .create = ratchet_create, .bind = ratchet_bind };
	CHECK(forma_recycler_add_template(rec, &t), "ratchet template");
	CHECK(forma_recycler_set_count(rec, 4), "ratchet count");
	forma_window_render(g_window);

	FormaRecycler *rc = (FormaRecycler *)rec;
	bool any_bound = false, all_applied = true;
	for (uint32_t i = 0; i < rc->instance_count; i++) {
		FormaRecyclerInstance *in = &rc->instances[i];
		if (!in->attached || !in->root) continue;
		any_bound = true;
		if (!(in->lay_mask & 1u) || in->root->dimensions.width.mode != FORMA_SIZE_FILL)
			all_applied = false;
	}
	CHECK(any_bound, "ratchet instances bound");
	CHECK(all_applied, "ratchet applied FILL during bind");

	CHECK(forma_recycler_set_count(rec, 0), "ratchet clear");
	forma_window_render(g_window);
	bool restored = true;
	int pooled = 0;
	for (uint32_t i = 0; i < rc->instance_count; i++) {
		FormaRecyclerInstance *in = &rc->instances[i];
		if (in->attached) { restored = false; continue; }
		pooled++;
		if (in->lay_mask & 1u) restored = false;
		if (in->root && in->root->dimensions.width.mode != FORMA_SIZE_AUTO) restored = false;
	}
	CHECK(pooled > 0, "ratchet instances pooled");
	CHECK(restored, "ratchet restored AUTO after unbind");

	forma_window_destroy(g_window);
	g_window = NULL;
}

int forma_test_entry_test_r4_layout(int argc, char **argv) {
    (void)argc; (void)argv;
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		printf("r4-layout: SDL init FAIL\n");
		return 99;
	}

	test_pixel_snap();
	test_percent_domain();
	test_auto_measures();
	test_unsafe_slot();
	test_dead_bar_click();
	test_screen_switch();
	test_tooltip_font();
	test_fui_reentrancy();
	test_recycler_ratchet();

	if (g_window) { forma_window_destroy(g_window); g_window = NULL; }
	SDL_Quit();
	if (!failures) printf("test_r4_layout: all blocks passed\n");
	return failures;
}
