#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Собственные scrollbars FormaGUI (этап 3): reserved-space геометрия,
 * hover/захват/drag, постраничный клик, приоритет ввода, lifecycle.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent). Нажатие
 * всегда разводится на отдельный кадр down и отдельный кадр up:
 * nk_input_button выставляет clicked на каждом транзишене, и пара
 * down+up в одном кадре даёт down=0/clicked=2 — fresh-press ветка
 * (down && clicked) не срабатывает.
 *
 * Полоса резервируется со второго кадра после появления overflow
 * (флаги решаются в leave кадра N, применяются в children_begin N+1).
 *
 * Ключевые числа сцены (окно 600x600, scroller 600x350, pad 0):
 * viewport = (590, 350) при вертикальной полосе, track_v = (590,0,10,350),
 * span = track.h — бегунок занимает track вдоль оси целиком (along-axis
 * inset стиля убран: при offset 0 верх бегунка совпадает с верхом области
 * детей), thumb.size = span * viewport/(viewport+scroll_max),
 * pointer_local = y - track.y, drag_grab = pointer_local - thumb.offset.
 * Ожидания drag вычисляются из полей состояния (track/thumb/scroll_max),
 * а не константами, поэтому тест проверяет формулу, а не числа.
 */

#define WINDOW_SIZE 600.0f
#define SCROLLER_H 350.0f
#define ROW_H 50.0f
#define BAR_TX 10.0f   /* style.window.scrollbar_size.x */
#define BAR_TY 10.0f   /* style.window.scrollbar_size.y */
#define MIN_THUMB 16.0f
#define EPS 0.05f

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *scroller;
	FormaWidget *rows[200];
	int row_count;
} Scene;

static void forma_test_push_motion(int x, int y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = (float)x;
	event.motion.y = (float)y;
	event.motion.xrel = 0.0f;
	event.motion.yrel = 0.0f;
	SDL_PushEvent(&event);
}

static void forma_test_push_wheel(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button_down(int x, int y) {
	SDL_Event down;
	SDL_zero(down);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = SDL_BUTTON_LEFT;
	down.button.x = (float)x;
	down.button.y = (float)y;
	down.button.clicks = 1;
	down.button.down = true;
	SDL_PushEvent(&down);
}

static void forma_test_push_button_up(int x, int y) {
	SDL_Event up;
	SDL_zero(up);
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.button = SDL_BUTTON_LEFT;
	up.button.x = (float)x;
	up.button.y = (float)y;
	up.button.clicks = 1;
	up.button.down = false;
	SDL_PushEvent(&up);
}

/* DOWN+UP в одном кадре: nk_input_is_key_pressed истинно ровно этот кадр. */
static void forma_test_push_key(SDL_Keycode code) {
	SDL_Event down;
	SDL_zero(down);
	down.type = SDL_EVENT_KEY_DOWN;
	down.key.key = code;
	down.key.down = true;
	SDL_PushEvent(&down);
	SDL_Event up;
	SDL_zero(up);
	up.type = SDL_EVENT_KEY_UP;
	up.key.key = code;
	up.key.down = false;
	SDL_PushEvent(&up);
}

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 600, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static bool forma_test_near(float value, float expected, float eps) {
	return fabsf(value - expected) <= eps;
}

static const FormaPlatformHitRegion *forma_test_find_region(const FormaWindow *window, float x, float y, float width, float height) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (fabsf(region->x - x) <= EPS && fabsf(region->y - y) <= EPS &&
			fabsf(region->width - width) <= EPS && fabsf(region->height - height) <= EPS) return region;
	}
	return NULL;
}

static bool forma_test_has_track_region(const FormaWindow *window) {
	return forma_test_find_region(window, WINDOW_SIZE - BAR_TX, 0.0f, BAR_TX, SCROLLER_H) != NULL;
}

/* Вертикальный scroller 600x350 на весь верх окна, rows строк FILL x 50. */
static bool scene_build_ex(Scene *scene, int rows, float root_pad, float scroller_pad, float spacing) {
	*scene = (Scene){0};
	scene->window = forma_test_window("FormaGUI scrollbar");
	if (!scene->window) return false;
	scene->root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(root_pad), .spacing = forma_spacing(0.0f)
	));
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(scroller_pad), .spacing = forma_spacing(spacing),
		.scrollable = forma_bool(true)
	));
	if (!scene->root || !scene->scroller ||
		!forma_window_set_root(scene->window, scene->root) ||
		!forma_widget_add(scene->root, scene->scroller)) return false;
	for (int i = 0; i < rows; i++) {
		scene->rows[i] = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene->rows[i] || !forma_widget_add(scene->scroller, scene->rows[i])) return false;
	}
	scene->row_count = rows;
	return true;
}

static bool scene_build(Scene *scene, int rows) {
	return scene_build_ex(scene, rows, 0.0f, 0.0f, 0.0f);
}

static void scene_destroy(Scene *scene) {
	if (scene->window) forma_window_destroy(scene->window);
	*scene = (Scene){0};
}

/* Ожидаемый offset после drag: формула forma_scrollbar_drag по полям
 * состояния (ось Y). Бегунок занимает track целиком — без along-axis
 * inset. */
static float expected_drag_y(const FormaScrollState *state, float pointer_y, float track_origin) {
	float span = state->track_v.h;
	float movable = span - state->thumb_v.size;
	if (movable < 0.01f) return state->offset.y;
	float local = pointer_y - track_origin;
	float position = local - state->drag_grab_offset;
	if (position < 0.0f) position = 0.0f;
	if (position > movable) position = movable;
	return position * state->scroll_max.y / movable;
}

static float expected_drag_x(const FormaScrollState *state, float pointer_x, float track_origin) {
	float span = state->track_h.w;
	float movable = span - state->thumb_h.size;
	if (movable < 0.01f) return state->offset.x;
	float local = pointer_x - track_origin;
	float position = local - state->drag_grab_offset;
	if (position < 0.0f) position = 0.0f;
	if (position > movable) position = movable;
	return position * state->scroll_max.x / movable;
}

static void forma_test_noop_overlay(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window; (void)nk; (void)userdata;
}

/* Синтетический overlay поверх прямоугольника: владелец/якорь — существующий
 * виджет, anchor_bounds нулевой, resolved = bounds. Anchor_seen
 * проставляется capture_anchor'ом после рендера, resolved_bounds валиден
 * со следующего кадра (overlay-фаза идёт после apply). */
static FormaOverlayId forma_test_cover_rect(FormaWindow *window, FormaWidget *owner, float x, float y, float w, float h) {
	FormaObjectId owner_id = forma_object_id(&owner->object);
	FormaOverlayId overlay = forma_overlay_add(&window->overlays, owner_id,
		(FormaOverlayBounds){x, y, w, h}, forma_test_noop_overlay, NULL);
	if (!overlay) return 0;
	if (!forma_overlay_set_anchor(&window->overlays, overlay, owner_id) ||
		!forma_overlay_set_open(&window->overlays, overlay, true)) {
		forma_overlay_remove(&window->overlays, overlay);
		return 0;
	}
	forma_overlay_capture_anchor(&window->overlays, owner_id, (FormaOverlayBounds){0.0f, 0.0f, 0.0f, 0.0f}, true);
	return overlay;
}

/* ---------- 1. Без переполнения: полос нет, резервирования нет ---------- */

static int test_no_overflow(void) {
	Scene scene;
	if (!scene_build(&scene, 5)) { scene_destroy(&scene); return 1; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (state->bar_v || state->bar_h || state->thumb_v.visible || state->thumb_h.visible ||
		state->track_v.w != 0.0f || state->track_h.h != 0.0f) {
		scene_destroy(&scene);
		return 2;
	}
	if (!forma_test_near(state->viewport.x, 600.0f, EPS) || !forma_test_near(state->viewport.y, 350.0f, EPS) ||
		!forma_test_near(state->scroll_max.y, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 3;
	}
	/* Резервирования нет: строки во всю ширину и со второго кадра. */
	if (scene.window->hit_region_count < 3 || scene.window->hit_regions[2].width != 600.0f) {
		scene_destroy(&scene);
		return 4;
	}

	/* Инъекция без overflow стирается, hover на контенте полосу не включает. */
	state->offset.y = 100.0f;
	forma_test_push_motion(300, 100);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f, EPS) || state->scrollbar_hovered ||
		scene.window->scrollbar_hover_scope != 0) {
		scene_destroy(&scene);
		return 5;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 2. Геометрия вертикальной полосы ---------- */

static int test_vertical_geometry(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 10; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	if (!state->bar_v || state->bar_h) { scene_destroy(&scene); return 11; }
	if (!forma_test_near(state->viewport.x, 590.0f, EPS) || !forma_test_near(state->viewport.y, 350.0f, EPS) ||
		!forma_test_near(state->scroll_max.x, 0.0f, EPS) || !forma_test_near(state->scroll_max.y, 650.0f, EPS)) {
		scene_destroy(&scene);
		return 12;
	}
	if (!forma_test_near(state->track_v.x, 590.0f, EPS) || !forma_test_near(state->track_v.y, 0.0f, EPS) ||
		!forma_test_near(state->track_v.w, 10.0f, EPS) || !forma_test_near(state->track_v.h, 350.0f, EPS)) {
		scene_destroy(&scene);
		return 13;
	}
	float ratio = 350.0f / 1000.0f; /* viewport/(viewport+scroll_max) = 350/(350+650) */
	float expected_size = 350.0f * ratio;
	if (!state->thumb_v.visible ||
		!forma_test_near(state->thumb_v.size, expected_size, EPS) ||
		!forma_test_near(state->thumb_v.offset, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 14;
	}
	/* Строки уже на толщину полосы; внешний размер контейнера не изменился. */
	if (scene.window->hit_region_count < 3 ||
		scene.window->hit_regions[2].width != 590.0f ||
		scene.window->hit_regions[0].width != 600.0f || scene.window->hit_regions[0].height != 600.0f) {
		scene_destroy(&scene);
		return 15;
	}
	/* Курсор в (0,0): полоса не в hover, дополнительных регионов нет. */
	if (scene.window->hit_region_count != 9 || forma_test_has_track_region(scene.window)) {
		scene_destroy(&scene);
		return 16;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 3. Минимальный бегунок ---------- */

static int test_min_thumb(void) {
	Scene scene;
	if (!scene_build(&scene, 160)) { scene_destroy(&scene); return 20; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	/* content 8000, viewport 350: натуральный размер 350*350/8350 < 16. */
	if (!state->thumb_v.visible || !forma_test_near(state->thumb_v.size, MIN_THUMB, 0.01f)) {
		scene_destroy(&scene);
		return 21;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 4. Hover: scope, флаг, hit-region (draggable=false) ---------- */

static int test_hover_region(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 30; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	FormaObjectId scroller_id = forma_object_id(&scene.scroller->object);

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	forma_test_push_motion(595, 125);
	forma_window_render(scene.window);
	if (!state->scrollbar_hovered || scene.window->scrollbar_hover_scope != scroller_id) {
		scene_destroy(&scene);
		return 31;
	}
	const FormaPlatformHitRegion *region = forma_test_find_region(scene.window, 590.0f, 0.0f, 10.0f, 350.0f);
	if (!region || region->draggable) {
		scene_destroy(&scene);
		return 32;
	}

	forma_test_push_motion(300, 100);
	forma_window_render(scene.window);
	if (state->scrollbar_hovered || scene.window->scrollbar_hover_scope != 0 || forma_test_has_track_region(scene.window)) {
		scene_destroy(&scene);
		return 33;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 5. Захват бегунка и drag: без прыжка, клампы, логический offset ---------- */

static int test_drag_thumb(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 40; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	FormaObjectId scroller_id = forma_object_id(&scene.scroller->object);

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	/* Hover по бегунку (offset 0: экран 0..122.5), затем захват. */
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging || state->drag_axis != FORMA_SCROLL_Y ||
		scene.window->scrollbar_drag_scope != scroller_id ||
		!forma_test_near(state->drag_grab_offset, 51.0f, EPS)) {
		scene_destroy(&scene);
		return 41;
	}
	/* Захват не прокручивает (это не клик по пустому track). */
	if (!forma_test_near(state->offset.y, 0.0f, EPS)) { scene_destroy(&scene); return 42; }

	/* Микродвижение: offset мал — бегунок не прыгает к курсору. */
	forma_test_push_motion(595, 52);
	forma_window_render(scene.window);
	float small = expected_drag_y(state, 52.0f, 0.0f);
	if (!forma_test_near(state->offset.y, small, EPS) || !(state->offset.y > 0.0f && state->offset.y < 10.0f)) {
		scene_destroy(&scene);
		return 43;
	}

	/* Середина: точная формула по полям состояния. */
	forma_test_push_motion(595, 175);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, expected_drag_y(state, 175.0f, 0.0f), EPS)) {
		scene_destroy(&scene);
		return 44;
	}

	/* Низ track: кламп к scroll_max. Верх: кламп к нулю. */
	forma_test_push_motion(595, 341);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 650.0f, EPS)) { scene_destroy(&scene); return 45; }
	forma_test_push_motion(595, 8);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f, EPS)) { scene_destroy(&scene); return 46; }

	/* Отпускание: захват снят, offset сохранён; layout следует за offset. */
	forma_test_push_motion(595, 341);
	forma_window_render(scene.window); /* вернуться к max */
	forma_test_push_button_up(595, 341);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.y, 650.0f, EPS)) {
		scene_destroy(&scene);
		return 47;
	}
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 0.0f, 300.0f, 590.0f, 50.0f)) {
		scene_destroy(&scene);
		return 48;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 6. Клик по пустому track = страница; захват не страница ---------- */

static int test_click_track_page(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 50; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	/* Ниже бегунка (экран 0..122.5): страница вниз = viewport 350. */
	forma_test_push_motion(595, 200);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 200);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 350.0f, EPS) ||
		state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		scene_destroy(&scene);
		return 51;
	}
	forma_test_push_button_up(595, 200);
	forma_window_render(scene.window);

	/* Выше бегунка (теперь 122.5..245): страница вверх = 350 - 350 = 0. */
	forma_test_push_motion(595, 50);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 50);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f, EPS) || state->scrollbar_dragging) {
		scene_destroy(&scene);
		return 52;
	}
	forma_test_push_button_up(595, 50);
	forma_window_render(scene.window);
	scene_destroy(&scene);
	return 0;
}

/* ---------- 7. Две полосы: геометрия, угол, страницы, горизонтальный drag ---------- */

static int test_both_bars(void) {
	FormaWindow *window = forma_test_window("FormaGUI scrollbar both");
	if (!window) return 60;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *wide = forma_button_create(window, forma_button_config(
		.text = forma_string("W"), .size.width = forma_size_fixed(700.0f), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *rows[20] = {0};
	if (!root || !scroller || !wide || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, wide)) {
		forma_window_destroy(window);
		return 61;
	}
	for (int i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 61;
		}
	}

	FormaScrollState *state = forma_box_scroll(scroller);
	forma_window_render(window);
	forma_window_render(window);

	/* viewport (590, 340), max (110, 710); угол не принадлежит ни одному track. */
	if (!state->bar_v || !state->bar_h ||
		!forma_test_near(state->viewport.x, 590.0f, EPS) || !forma_test_near(state->viewport.y, 340.0f, EPS) ||
		!forma_test_near(state->scroll_max.x, 110.0f, EPS) || !forma_test_near(state->scroll_max.y, 710.0f, EPS)) {
		forma_window_destroy(window);
		return 62;
	}
	if (!forma_test_near(state->track_v.h, 340.0f, EPS) || !forma_test_near(state->track_h.w, 590.0f, EPS) ||
		!forma_test_near(state->track_h.y, 340.0f, EPS) || !forma_test_near(state->track_v.w, 10.0f, EPS)) {
		forma_window_destroy(window);
		return 63;
	}

	/* Клик в угол (595,345): не в track_v (y >= 340), не в track_h (x >= 590). */
	forma_test_push_motion(595, 345);
	forma_window_render(window);
	if (state->scrollbar_hovered || window->scrollbar_hover_scope != 0) {
		forma_window_destroy(window);
		return 64;
	}
	forma_test_push_button_down(595, 345);
	forma_window_render(window);
	if (!forma_test_near(state->offset.x, 0.0f, EPS) || !forma_test_near(state->offset.y, 0.0f, EPS) ||
		state->scrollbar_dragging) {
		forma_window_destroy(window);
		return 65;
	}
	forma_test_push_button_up(595, 345);
	forma_window_render(window);

	/* Клик по горизонтальному track правее бегунка: страница X = 590 -> 110. */
	forma_test_push_motion(550, 345);
	forma_window_render(window);
	forma_test_push_button_down(550, 345);
	forma_window_render(window);
	if (!forma_test_near(state->offset.x, 110.0f, EPS) || state->scrollbar_dragging) {
		forma_window_destroy(window);
		return 66;
	}
	forma_test_push_button_up(550, 345);
	forma_window_render(window);

	/* Горизонтальный drag до правого края: кламп к max.x. */
	forma_test_push_motion(250, 345);
	forma_window_render(window);
	forma_test_push_button_down(250, 345);
	forma_window_render(window);
	if (!state->scrollbar_dragging || state->drag_axis != FORMA_SCROLL_X ||
		window->scrollbar_drag_scope != forma_object_id(&scroller->object)) {
		forma_window_destroy(window);
		return 67;
	}
	forma_test_push_motion(595, 345);
	forma_window_render(window);
	if (!forma_test_near(state->offset.x, expected_drag_x(state, 595.0f, 0.0f), EPS) ||
		!forma_test_near(state->offset.x, 110.0f, EPS)) {
		forma_window_destroy(window);
		return 68;
	}
	forma_test_push_button_up(595, 345);
	forma_window_render(window);

	/* Вертикальная страница в той же сцене: клик по track_v ниже бегунка. */
	forma_test_push_motion(595, 300);
	forma_window_render(window);
	forma_test_push_button_down(595, 300);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 340.0f, EPS)) {
		forma_window_destroy(window);
		return 69;
	}
	forma_test_push_button_up(595, 300);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. Drag не передаётся соседнему контейнеру ---------- */

static int test_side_by_side_sticky(void) {
	FormaWindow *window = forma_test_window("FormaGUI scrollbar sticky");
	if (!window) return 70;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *left = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *right = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *rows[40] = {0};
	if (!root || !left || !right || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, left) || !forma_widget_add(root, right)) {
		forma_window_destroy(window);
		return 71;
	}
	for (int i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("L"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(left, rows[i])) {
			forma_window_destroy(window);
			return 71;
		}
		rows[20 + i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[20 + i] || !forma_widget_add(right, rows[20 + i])) {
			forma_window_destroy(window);
			return 71;
		}
	}

	FormaScrollState *left_state = forma_box_scroll(left);
	FormaScrollState *right_state = forma_box_scroll(right);
	forma_window_render(window);
	forma_window_render(window);

	/* Захват левого бегунка (track 290..300), drag вправо на контент right. */
	forma_test_push_motion(295, 51);
	forma_window_render(window);
	forma_test_push_button_down(295, 51);
	forma_window_render(window);
	if (!left_state->scrollbar_dragging || right_state->scrollbar_dragging) {
		forma_window_destroy(window);
		return 72;
	}
	forma_test_push_motion(450, 100);
	forma_window_render(window);
	if (window->scrollbar_drag_scope != forma_object_id(&left->object) ||
		!left_state->scrollbar_dragging || right_state->scrollbar_dragging ||
		!forma_test_near(right_state->offset.y, 0.0f, EPS) ||
		!forma_test_near(left_state->offset.y, expected_drag_y(left_state, 100.0f, 0.0f), EPS)) {
		forma_window_destroy(window);
		return 73;
	}
	forma_test_push_button_up(450, 100);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. Перекрывающиеся контейнеры: верхняя полоса получает ввод ---------- */

static int test_topmost_floats(void) {
	FormaWindow *window = forma_test_window("FormaGUI scrollbar topmost");
	if (!window) return 80;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *lower = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(600.0f), .size.height = forma_size_fixed(350.0f),
		.padding = forma_padding(0.0f), .scrollable = forma_bool(true)
	));
	FormaWidget *upper = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(300.0f),
		.padding = forma_padding(0.0f), .scrollable = forma_bool(true)
	));
	FormaWidget *rows[30] = {0};
	if (!root || !lower || !upper || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, lower) || !forma_widget_add(root, upper) ||
		!forma_widget_set_position(lower, forma_pos_px(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(upper, forma_pos_px(500.0f), forma_pos_px(100.0f))) {
		forma_window_destroy(window);
		return 81;
	}
	for (int i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_set_position(rows[i], forma_pos_px(0.0f), forma_pos_px((float)i * ROW_H)) ||
			!forma_widget_add(lower, rows[i])) {
			forma_window_destroy(window);
			return 81;
		}
	}
	for (int i = 0; i < 10; i++) {
		rows[20 + i] = forma_button_create(window, forma_button_config(
			.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[20 + i] || !forma_widget_set_position(rows[20 + i], forma_pos_px(0.0f), forma_pos_px((float)i * ROW_H)) ||
			!forma_widget_add(upper, rows[20 + i])) {
			forma_window_destroy(window);
			return 81;
		}
	}

	FormaScrollState *lower_state = forma_float_scroll(lower);
	FormaScrollState *upper_state = forma_float_scroll(upper);
	forma_window_render(window);
	forma_window_render(window);

	/* Точка (595,200) в track обоих: ввод получает верхний (upper). */
	forma_test_push_motion(595, 200);
	forma_window_render(window);
	if (window->scrollbar_hover_scope != forma_object_id(&upper->object)) {
		forma_window_destroy(window);
		return 82;
	}
	forma_test_push_button_down(595, 200);
	forma_window_render(window);
	if (!upper_state->scrollbar_dragging || lower_state->scrollbar_dragging ||
		window->scrollbar_drag_scope != forma_object_id(&upper->object) ||
		!forma_test_near(lower_state->offset.y, 0.0f, EPS)) {
		forma_window_destroy(window);
		return 83;
	}
	/* Drag вниз до края track upper: кламп к его scroll_max 200; lower не тронут. */
	forma_test_push_motion(595, 390);
	forma_window_render(window);
	if (!forma_test_near(upper_state->offset.y, 200.0f, EPS) ||
		!forma_test_near(lower_state->offset.y, 0.0f, EPS)) {
		forma_window_destroy(window);
		return 84;
	}
	forma_test_push_button_up(595, 390);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. Клик по полосе не активирует виджет под ней ---------- */

static int test_click_through_suppressed(void) {
	FormaWindow *window = forma_test_window("FormaGUI scrollbar click-through");
	if (!window) return 90;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	/* Checkbox FIXED 600 - заходит под вертикальную полосу (590..600). */
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(600.0f), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *rows[19] = {0};
	if (!root || !scroller || !checkbox || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, checkbox)) {
		forma_window_destroy(window);
		return 91;
	}
	for (int i = 0; i < 19; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 91;
		}
	}

	FormaScrollState *state = forma_box_scroll(scroller);
	forma_window_render(window);
	forma_window_render(window);

	/* Точка (595,20) внутри checkbox (0..600, 0..50) и внутри бегунка
	 * (8..94.6): свежий клик перехватывается, виджеты окна подавлены —
	 * checkbox остаётся неотмеченным и на кадре down, и после release. */
	forma_test_push_motion(595, 20);
	forma_window_render(window);
	forma_test_push_button_down(595, 20);
	forma_window_render(window);
	FormaCheckboxConfig cfg;
	if (!state->scrollbar_dragging) {
		forma_window_destroy(window);
		return 92;
	}
	if (!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 93;
	}
	forma_test_push_button_up(595, 20);
	forma_window_render(window);
	if (!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 94;
	}

	/* Контроль интерактивности: прямой клик по checkbox (300,20) — вне
	 * полосы — отмечает его. Исключает «мёртвый виджет» как ложный
	 * положительный результат первой части. */
	forma_test_push_motion(300, 20);
	forma_window_render(window);
	forma_test_push_button_down(300, 20);
	forma_window_render(window);
	forma_test_push_button_up(300, 20);
	forma_window_render(window);
	if (!forma_checkbox_get(checkbox, &cfg) || !cfg.checked.value) {
		forma_window_destroy(window);
		return 95;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. Клик/удержание на контенте: случайного drag нет ---------- */

static int test_press_content_no_capture(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 100; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	forma_test_push_motion(300, 100);
	forma_window_render(scene.window);
	forma_test_push_button_down(300, 100);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.y, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 101;
	}
	forma_test_push_motion(300, 300);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || !forma_test_near(state->offset.y, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 102;
	}
	forma_test_push_button_up(300, 300);
	forma_window_render(scene.window);
	scene_destroy(&scene);
	return 0;
}

/* ---------- 12. Overlay поверх точки: press не захватывает ---------- */

static int test_overlay_blocks_press(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 110; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 100);
	forma_window_render(scene.window);

	FormaOverlayId overlay = forma_test_cover_rect(scene.window, scene.scroller, 590.0f, 0.0f, 10.0f, 350.0f);
	if (!overlay) { scene_destroy(&scene); return 111; }
	forma_window_render(scene.window); /* resolved_bounds валиден с этого кадра */
	if (!forma_overlay_pointer_blocked(scene.window, 595.0f, 100.0f)) {
		scene_destroy(&scene);
		return 112;
	}

	/* (595,100) внутри бегунка: без overlay был бы захват; overlay блокирует. */
	forma_test_push_button_down(595, 100);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.y, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 113;
	}
	forma_test_push_button_up(595, 100);
	forma_window_render(scene.window);
	forma_overlay_set_open(&scene.window->overlays, overlay, false);
	scene_destroy(&scene);
	return 0;
}

/* ---------- 13. Overlay поверх курсора посреди drag: захват снимается ---------- */

static int test_overlay_releases_drag(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 120; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging) { scene_destroy(&scene); return 121; }

	FormaOverlayId overlay = forma_test_cover_rect(scene.window, scene.scroller, 590.0f, 0.0f, 10.0f, 350.0f);
	if (!overlay) { scene_destroy(&scene); return 122; }
	/* Кадр 1: overlay открывается (apply ещё не видит blocked); кадр 2:
	 * apply видит blocked и снимает захват. */
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.y, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 123;
	}
	forma_test_push_button_up(595, 51);
	forma_window_render(scene.window);
	forma_overlay_set_open(&scene.window->overlays, overlay, false);
	scene_destroy(&scene);
	return 0;
}

/* ---------- 14. Потеря фокуса окна: кнопка отпущена платформой ---------- */

static int test_focus_lost_releases(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 130; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging) { scene_destroy(&scene); return 131; }

	/* nk_sdl3_release_input на FOCUS_LOST отпускает кнопку: apply кадра
	 * видит !down и снимает захват. */
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		scene_destroy(&scene);
		return 132;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 15. Удаление контейнера во время drag ---------- */

static int test_delete_during_drag(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 140; }

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!forma_box_scroll(scene.scroller)->scrollbar_dragging) { scene_destroy(&scene); return 141; }

	/* Deferred deletion (forma_widget_delete): attach'енный контейнер
	 * удаляется немедленно вне рендера; висячий drag_scope снимается
	 * валидацией по дереву в apply следующего кадра. */
	if (!forma_widget_delete(scene.scroller)) { scene_destroy(&scene); return 142; }
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (scene.window->scrollbar_drag_scope != 0 || scene.window->hit_region_count == 0) {
		scene_destroy(&scene);
		return 143;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 16. Detach во время drag: захват снят, флаг dragging сброшен ---------- */

static int test_detach_during_drag(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 150; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging) { scene_destroy(&scene); return 151; }

	if (!forma_widget_detach(scene.scroller)) { scene_destroy(&scene); return 152; }
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		scene_destroy(&scene);
		return 153;
	}
	/* Re-attach: прокрутка (и полоса) работают дальше. */
	if (!forma_widget_attach(scene.scroller)) { scene_destroy(&scene); return 154; }
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!state->bar_v || !state->thumb_v.visible) { scene_destroy(&scene); return 155; }
	scene_destroy(&scene);
	return 0;
}

/* ---------- 17. Исчезновение overflow во время drag ---------- */

static int test_overflow_gone_during_drag(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 160; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	forma_test_push_motion(595, 51);
	forma_window_render(scene.window);
	forma_test_push_button_down(595, 51);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging) { scene_destroy(&scene); return 161; }

	/* Контейнер стал вместительным: полоса исчезает, offset клампится в 0,
	 * захват держится до отпускания кнопки. */
	if (!forma_box_set(scene.scroller, forma_box_config(.size.height = forma_size_fixed(1200.0f)))) {
		scene_destroy(&scene);
		return 162;
	}
	forma_test_push_motion(595, 200);
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f, EPS) || state->bar_v || state->thumb_v.visible) {
		scene_destroy(&scene);
		return 163;
	}
	forma_test_push_button_up(595, 200);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		scene_destroy(&scene);
		return 164;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 18. Resize: track и пределы пересчитываются ---------- */

static int test_resize_recompute(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 170; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_test_near(state->track_v.h, 350.0f, EPS)) { scene_destroy(&scene); return 171; }

	if (!forma_box_set(scene.scroller, forma_box_config(.size.height = forma_size_fixed(700.0f)))) {
		scene_destroy(&scene);
		return 172;
	}
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!state->bar_v || !forma_test_near(state->track_v.h, 700.0f, EPS) ||
		!forma_test_near(state->scroll_max.y, 300.0f, EPS) ||
		!state->thumb_v.visible ||
		!forma_test_near(state->thumb_v.size, 700.0f * (700.0f / 1000.0f), EPS)) {
		scene_destroy(&scene);
		return 173;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 19. Wheel/keyboard работают с тем же состоянием ---------- */

static int test_wheel_keyboard_same_state(void) {
	Scene scene;
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 180; }
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	state->offset.y = 300.0f;

	/* Wheel поверх контента (не полосы): +step = 0.1*350 = 35. */
	forma_test_push_motion(300, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 335.0f, EPS)) { scene_destroy(&scene); return 181; }

	/* End/Home — абсолютные пределы того же offset. */
	forma_test_push_motion(300, 100);
	forma_test_push_key(SDLK_END);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 650.0f, EPS)) { scene_destroy(&scene); return 182; }
	forma_test_push_motion(300, 100);
	forma_test_push_key(SDLK_HOME);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f, EPS)) { scene_destroy(&scene); return 183; }
	scene_destroy(&scene);
	return 0;
}

/* ---------- 20. Track вдоль оси выровнен по padding контейнера ---------- */

/*
 * Координатные пространства: nk_panel_begin инсетит group bounds только
 * по горизонтали (bounds.x += pad, w -= 2*pad), вертикальный padding
 * расходуется ведущей строкой layout (at_y = bounds.y + pad). Дети в
 * screen: x = bounds.x + layout.x, y = bounds.y + pad + layout.y.
 * Ожидаемая геометрия:
 *   track_v = (bounds.right - tx, bounds.y + pad, tx, H - 2*pad - ty_if_bar_h)
 *   track_h = (bounds.x, bounds.bottom - ty, bounds.w - tx_if_bar_v, ty)
 * Нулевой padding сводит формулу к прежней геометрии.
 */
#define PAD 15.0f

static int test_padding_track_alignment(void) {
	FormaWindow *window;
	FormaWidget *root, *scroller, *wide;
	FormaWidget *rows[20] = {0};
	FormaScrollState *state;
	Scene scene;
	int i;

	/* Ненулевой padding, только вертикальная полоса. */
	window = forma_test_window("FormaGUI scrollbar padding v");
	if (!window) return 190;
	root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(PAD), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 191; }
	for (i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 191;
		}
	}
	state = forma_box_scroll(scroller);
	forma_window_render(window);
	forma_window_render(window);

	/* bounds = (15, 0, 570, 350): горизонтальный padding запечён в bounds
	 * самим Nuklear, вертикальный — нет. */
	if (!state->bar_v || state->bar_h ||
		!forma_test_near(state->group_bounds.x, PAD, EPS) ||
		!forma_test_near(state->group_bounds.y, 0.0f, EPS) ||
		!forma_test_near(state->group_bounds.w, WINDOW_SIZE - 2.0f * PAD, EPS) ||
		!forma_test_near(state->group_bounds.h, SCROLLER_H, EPS)) {
		forma_window_destroy(window);
		return 192;
	}
	/* track_v: верх = padding.top, низ за padding.bottom. */
	if (!forma_test_near(state->track_v.x, WINDOW_SIZE - PAD - BAR_TX, EPS) ||
		!forma_test_near(state->track_v.y, PAD, EPS) ||
		!forma_test_near(state->track_v.w, BAR_TX, EPS) ||
		!forma_test_near(state->track_v.h, SCROLLER_H - 2.0f * PAD, EPS)) {
		forma_window_destroy(window);
		return 193;
	}
	/* Выравнивание: первая строка начинается ровно на верхней кромке track
	 * (row0.y == PAD == track_v.y). */
	if (!forma_test_find_region(window, PAD, PAD, WINDOW_SIZE - 2.0f * PAD - BAR_TX, ROW_H)) {
		forma_window_destroy(window);
		return 194;
	}
	if (!state->thumb_v.visible ||
		!forma_test_near(state->viewport.y, SCROLLER_H - 2.0f * PAD, EPS) ||
		/* LAY-12: extent включает trailing padding → content = 1000 + PAD. */
		!forma_test_near(state->scroll_max.y, 1000.0f + PAD - (SCROLLER_H - 2.0f * PAD), EPS) ||
		!forma_test_near(state->thumb_v.size,
			(SCROLLER_H - 2.0f * PAD) *
			((SCROLLER_H - 2.0f * PAD) / (1000.0f + PAD)), EPS)) {
		forma_window_destroy(window);
		return 195;
	}

	/* Страница по пустому track ниже бегунка: +viewport.y = 320. */
	forma_test_push_motion(580, 200);
	forma_window_render(window);
	forma_test_push_button_down(580, 200);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, SCROLLER_H - 2.0f * PAD, EPS) ||
		state->scrollbar_dragging || window->scrollbar_drag_scope != 0) {
		forma_window_destroy(window);
		return 196;
	}
	forma_test_push_button_up(580, 200);
	forma_window_render(window);

	/* Клик в padding-полосе ВЫШЕ track (y < padding.top) инертен. */
	forma_test_push_motion(580, 8);
	forma_window_render(window);
	forma_test_push_button_down(580, 8);
	forma_window_render(window);
	if (state->scrollbar_dragging || window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.y, SCROLLER_H - 2.0f * PAD, EPS)) {
		forma_window_destroy(window);
		return 197;
	}
	forma_test_push_button_up(580, 8);
	forma_window_render(window);
	forma_window_destroy(window);

	/* Ненулевой padding, обе полосы одновременно. */
	window = forma_test_window("FormaGUI scrollbar padding both");
	if (!window) return 200;
	root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(PAD), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	wide = forma_button_create(window, forma_button_config(
		.text = forma_string("W"), .size.width = forma_size_fixed(700.0f), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !scroller || !wide || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, wide)) {
		forma_window_destroy(window);
		return 201;
	}
	for (i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 201;
		}
	}
	state = forma_box_scroll(scroller);
	forma_window_render(window);
	forma_window_render(window);

	/* content (700+15, 1050+15): LAY-12 добавляет trailing padding в extent.
	 * viewport (560, 310), max (155, 765).
	 * track_v не заходит в strip горизонтальной полосы; угол (правый
	 * нижний tx x ty) не принадлежит ни одному track. */
	if (!state->bar_v || !state->bar_h ||
		!forma_test_near(state->viewport.x, WINDOW_SIZE - 2.0f * PAD - BAR_TX, EPS) ||
		!forma_test_near(state->viewport.y, SCROLLER_H - 2.0f * PAD - BAR_TY, EPS) ||
		!forma_test_near(state->scroll_max.x, 700.0f + PAD - (WINDOW_SIZE - 2.0f * PAD - BAR_TX), EPS) ||
		!forma_test_near(state->scroll_max.y, 1050.0f + PAD - (SCROLLER_H - 2.0f * PAD - BAR_TY), EPS) ||
		!forma_test_near(state->track_v.x, WINDOW_SIZE - PAD - BAR_TX, EPS) ||
		!forma_test_near(state->track_v.y, PAD, EPS) ||
		!forma_test_near(state->track_v.h, SCROLLER_H - 2.0f * PAD - BAR_TY, EPS) ||
		!forma_test_near(state->track_h.x, PAD, EPS) ||
		!forma_test_near(state->track_h.y, SCROLLER_H - BAR_TY, EPS) ||
		!forma_test_near(state->track_h.w, WINDOW_SIZE - 2.0f * PAD - BAR_TX, EPS) ||
		!forma_test_near(state->track_h.h, BAR_TY, EPS)) {
		forma_window_destroy(window);
		return 202;
	}
	if (!state->thumb_v.visible || !state->thumb_h.visible ||
		!forma_test_near(state->thumb_v.size,
			(SCROLLER_H - 2.0f * PAD - BAR_TY) *
			((SCROLLER_H - 2.0f * PAD - BAR_TY) / (1050.0f + PAD)), EPS) ||
		!forma_test_near(state->thumb_h.size,
			(WINDOW_SIZE - 2.0f * PAD - BAR_TX) *
			((WINDOW_SIZE - 2.0f * PAD - BAR_TX) / (700.0f + PAD)), EPS)) {
		forma_window_destroy(window);
		return 203;
	}

	/* Страница по горизонтальному track вправо: +viewport.x, clamp 155
	 * (LAY-12: content.x = 700 + trailing pad). */
	forma_test_push_motion(550, 345);
	forma_window_render(window);
	forma_test_push_button_down(550, 345);
	forma_window_render(window);
	if (!forma_test_near(state->offset.x, 700.0f + PAD - (WINDOW_SIZE - 2.0f * PAD - BAR_TX), EPS) ||
		state->scrollbar_dragging || window->scrollbar_drag_scope != 0) {
		forma_window_destroy(window);
		return 204;
	}
	forma_test_push_button_up(550, 345);
	forma_window_render(window);

	/* Угол (580, 345) не принадлежит ни одному track: клик инертен. */
	forma_test_push_motion(580, 345);
	forma_window_render(window);
	forma_test_push_button_down(580, 345);
	forma_window_render(window);
	if (state->scrollbar_dragging || window->scrollbar_drag_scope != 0 ||
		!forma_test_near(state->offset.x, 700.0f + PAD - (WINDOW_SIZE - 2.0f * PAD - BAR_TX), EPS) ||
		!forma_test_near(state->offset.y, 0.0f, EPS)) {
		forma_window_destroy(window);
		return 205;
	}
	forma_test_push_button_up(580, 345);
	forma_window_render(window);

	/* Drag вертикального thumb: формула по полям состояния, кламп к max. */
	forma_test_push_motion(580, 51);
	forma_window_render(window);
	forma_test_push_button_down(580, 51);
	forma_window_render(window);
	if (!state->scrollbar_dragging ||
		window->scrollbar_drag_scope != forma_object_id(&scroller->object)) {
		forma_window_destroy(window);
		return 206;
	}
	forma_test_push_motion(580, 151);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, expected_drag_y(state, 151.0f, state->track_v.y), EPS)) {
		forma_window_destroy(window);
		return 207;
	}
	forma_test_push_motion(580, 341);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 1050.0f + PAD - (SCROLLER_H - 2.0f * PAD - BAR_TY), EPS)) {
		forma_window_destroy(window);
		return 208;
	}
	forma_test_push_button_up(580, 341);
	forma_window_render(window);
	forma_window_destroy(window);

	/* Нулевой padding: формула сводится к прежней геометрии. */
	if (!scene_build(&scene, 20)) { scene_destroy(&scene); return 215; }
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	state = forma_box_scroll(scene.scroller);
	if (!forma_test_near(state->track_v.x, WINDOW_SIZE - BAR_TX, EPS) ||
		!forma_test_near(state->track_v.y, 0.0f, EPS) ||
		!forma_test_near(state->track_v.h, SCROLLER_H, EPS)) {
		scene_destroy(&scene);
		return 216;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 21. Track и бегунок выровнены с первым элементом ---------- */

/*
 * Регрессия остаточного смещения: верх вертикального track и верх видимого
 * бегунка при offset 0 должны совпадать с фактическим верхом первого
 * дочернего элемента. Координаты первого элемента берутся из runtime
 * (hit region верхней строки), а не из формул. Свип padding scroller
 * 0/12/15/24 плюс точная структура демо src/main.c (root pad 20,
 * scroller pad 20, spacing 10, 10 строк).
 */
static bool forma_test_first_row_aligned(const FormaWindow *window, const FormaScrollState *state) {
	float top = -1.0f;
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *r = &window->hit_regions[i];
		if (forma_test_near(r->height, ROW_H, EPS) && (top < 0.0f || r->y < top)) top = r->y;
	}
	return top >= 0.0f && forma_test_near(top, state->track_v.y, EPS);
}

static int test_track_first_child_alignment(void) {
	static const float pads[] = {0.0f, 12.0f, 15.0f, 24.0f};
	Scene scene;
	FormaScrollState *state;
	size_t p;

	for (p = 0; p < sizeof(pads) / sizeof(pads[0]); p++) {
		float pad = pads[p];
		if (!scene_build_ex(&scene, 10, 0.0f, pad, 0.0f)) { scene_destroy(&scene); return 220; }
		forma_window_render(scene.window);
		forma_window_render(scene.window);
		state = forma_box_scroll(scene.scroller);
		if (!state->bar_v || !state->thumb_v.visible) { scene_destroy(&scene); return 221; }
		/* Бегунок живёт в полной длине track: span без along-axis inset. */
		if (!forma_test_near(state->thumb_v.offset, 0.0f, EPS) ||
			!forma_test_near(state->thumb_v.size,
				state->track_v.h * (state->viewport.y / (state->viewport.y + state->scroll_max.y)), EPS)) {
			scene_destroy(&scene);
			return 222;
		}
		if (!forma_test_first_row_aligned(scene.window, state)) { scene_destroy(&scene); return 223; }
		scene_destroy(&scene);
	}

	/* Демо-структура src/main.c: конкретные координаты до/после фикса.
	 * track_v = (550, 40, 10, 310), первая строка (40, 40, 510, 50),
	 * viewport.y = 310, scroll_max.y = 280 + 20 (LAY-12: content 590 +
	 * trailing pad 20 = 610), thumb = 310*310/610. */
	if (!scene_build_ex(&scene, 10, 20.0f, 20.0f, 10.0f)) { scene_destroy(&scene); return 224; }
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	state = forma_box_scroll(scene.scroller);
	if (!state->bar_v || !state->thumb_v.visible ||
		!forma_test_near(state->track_v.x, WINDOW_SIZE - 20.0f - 20.0f - BAR_TX, EPS) ||
		!forma_test_near(state->track_v.y, 40.0f, EPS) ||
		!forma_test_near(state->track_v.h, SCROLLER_H - 40.0f, EPS) ||
		!forma_test_near(state->viewport.y, SCROLLER_H - 40.0f, EPS) ||
		!forma_test_near(state->scroll_max.y, 300.0f, EPS) ||
		!forma_test_near(state->thumb_v.size, (SCROLLER_H - 40.0f) * ((SCROLLER_H - 40.0f) / 610.0f), EPS) ||
		!forma_test_near(state->thumb_v.offset, 0.0f, EPS)) {
		scene_destroy(&scene);
		return 225;
	}
	if (!forma_test_find_region(scene.window, 40.0f, 40.0f, WINDOW_SIZE - 80.0f - BAR_TX, ROW_H) ||
		!forma_test_first_row_aligned(scene.window, state)) {
		scene_destroy(&scene);
		return 226;
	}
	scene_destroy(&scene);
	return 0;
}

/* ---------- 22. LAY-35: полоса сдвинулась между кадрами — клик по
 * last-presented strip не теряется, полоса отвечает ---------- */

/*
 * Подтверждение находки (до фикса кадр DOWN давал мёртвый кадр:
 * press_intercept заявлял клик по track прошлого кадра и подавлял виджеты
 * окна, а overlay-фаза проверяла захват по геометрии ТЕКУЩЕГО кадра —
 * точка уже вне полосы, ни полоса, ни виджет под ней не реагируют).
 *
 * Сцена: scroller H=350 (20 строк, bar_v, track_v y∈[0,350)), ниже —
 * checkbox-строка. Уменьшение высоты до 320 уводит нижние 30 px полосы;
 * DOWN в (595,340): точка внутри прежней (представленной) полосы, внутри
 * нового rect checkbox'а, вне новой полосы. Ожидание: полоса потребляет
 * клик постраничной прокруткой (viewport=320), checkbox не нажат, sticky
 * захвата нет. Рост обратно до 350: DOWN в той же точке — полоса текущего
 * кадра на месте (заявка прошлого кадра её не накрывала, fresh-клик
 * overlay-фазы), прокрутка ещё на страницу с клампом к scroll_max=650.
 */
static int test_moved_strip_press(void) {
	FormaWindow *window = forma_test_window("FormaGUI scrollbar moved strip");
	if (!window) return 230;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *rows[20] = {0};
	if (!root || !scroller || !checkbox || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(root, checkbox)) {
		forma_window_destroy(window);
		return 231;
	}
	for (int i = 0; i < 20; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 231;
		}
	}

	FormaScrollState *state = forma_box_scroll(scroller);
	forma_window_render(window);
	forma_window_render(window);
	if (!state->bar_v || !forma_test_near(state->track_v.y + state->track_v.h, SCROLLER_H, EPS)) {
		forma_window_destroy(window);
		return 232;
	}

	/* Hover по полосе прошлого кадра, затем полоса уезжает вверх на 30 px. */
	forma_test_push_motion(595, 100);
	forma_window_render(window);
	if (window->scrollbar_hover_scope == 0) {
		forma_window_destroy(window);
		return 233;
	}
	if (!forma_box_set(scroller, forma_box_config(.size.height = forma_size_fixed(320.0f)))) {
		forma_window_destroy(window);
		return 234;
	}

	/* DOWN в (595,340): прежняя полоса / новый rect checkbox'а / вне новой. */
	forma_test_push_button_down(595, 340);
	forma_window_render(window);
	/* Полоса потребляет клик: страница вниз по viewport текущего кадра. */
	if (!forma_test_near(state->offset.y, 320.0f, EPS)) {
		forma_window_destroy(window);
		return 235;
	}
	FormaCheckboxConfig cfg;
	if (!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 236;
	}
	forma_test_push_button_up(595, 340);
	forma_window_render(window);
	if (state->scrollbar_dragging || window->scrollbar_drag_scope != 0) {
		forma_window_destroy(window);
		return 237;
	}
	if (!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 238;
	}

	/* Контроль интерактивности checkbox вне столбца полосы. */
	forma_test_push_motion(400, 330);
	forma_window_render(window);
	forma_test_push_button_down(400, 330);
	forma_window_render(window);
	forma_test_push_button_up(400, 330);
	forma_window_render(window);
	if (!forma_checkbox_get(checkbox, &cfg) || !cfg.checked.value) {
		forma_window_destroy(window);
		return 239;
	}

	/* Рост до 350: полоса текущего кадра накрывает (595,340), прежняя — нет;
	 * fresh-клик overlay-фазы прокручивает ещё на страницу с клампом
	 * (320 + 350 -> 650 = scroll_max). */
	if (!forma_box_set(scroller, forma_box_config(.size.height = forma_size_fixed(SCROLLER_H)))) {
		forma_window_destroy(window);
		return 240;
	}
	forma_test_push_motion(595, 100);
	forma_window_render(window);
	forma_test_push_button_down(595, 340);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 650.0f, EPS)) {
		forma_window_destroy(window);
		return 241;
	}
	forma_test_push_button_up(595, 340);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_scrollbar(int argc, char **argv) {
    (void)argc; (void)argv;
	int result = 0;
	if ((result = test_no_overflow()) != 0) { fprintf(stderr, "test_no_overflow failed: %d\n", result); return result; }
	if ((result = test_vertical_geometry()) != 0) { fprintf(stderr, "test_vertical_geometry failed: %d\n", result); return result; }
	if ((result = test_min_thumb()) != 0) { fprintf(stderr, "test_min_thumb failed: %d\n", result); return result; }
	if ((result = test_hover_region()) != 0) { fprintf(stderr, "test_hover_region failed: %d\n", result); return result; }
	if ((result = test_drag_thumb()) != 0) { fprintf(stderr, "test_drag_thumb failed: %d\n", result); return result; }
	if ((result = test_click_track_page()) != 0) { fprintf(stderr, "test_click_track_page failed: %d\n", result); return result; }
	if ((result = test_both_bars()) != 0) { fprintf(stderr, "test_both_bars failed: %d\n", result); return result; }
	if ((result = test_side_by_side_sticky()) != 0) { fprintf(stderr, "test_side_by_side_sticky failed: %d\n", result); return result; }
	if ((result = test_topmost_floats()) != 0) { fprintf(stderr, "test_topmost_floats failed: %d\n", result); return result; }
	if ((result = test_click_through_suppressed()) != 0) { fprintf(stderr, "test_click_through_suppressed failed: %d\n", result); return result; }
	if ((result = test_press_content_no_capture()) != 0) { fprintf(stderr, "test_press_content_no_capture failed: %d\n", result); return result; }
	if ((result = test_overlay_blocks_press()) != 0) { fprintf(stderr, "test_overlay_blocks_press failed: %d\n", result); return result; }
	if ((result = test_overlay_releases_drag()) != 0) { fprintf(stderr, "test_overlay_releases_drag failed: %d\n", result); return result; }
	if ((result = test_focus_lost_releases()) != 0) { fprintf(stderr, "test_focus_lost_releases failed: %d\n", result); return result; }
	if ((result = test_delete_during_drag()) != 0) { fprintf(stderr, "test_delete_during_drag failed: %d\n", result); return result; }
	if ((result = test_detach_during_drag()) != 0) { fprintf(stderr, "test_detach_during_drag failed: %d\n", result); return result; }
	if ((result = test_overflow_gone_during_drag()) != 0) { fprintf(stderr, "test_overflow_gone_during_drag failed: %d\n", result); return result; }
	if ((result = test_resize_recompute()) != 0) { fprintf(stderr, "test_resize_recompute failed: %d\n", result); return result; }
	if ((result = test_wheel_keyboard_same_state()) != 0) { fprintf(stderr, "test_wheel_keyboard_same_state failed: %d\n", result); return result; }
	if ((result = test_padding_track_alignment()) != 0) { fprintf(stderr, "test_padding_track_alignment failed: %d\n", result); return result; }
	if ((result = test_track_first_child_alignment()) != 0) { fprintf(stderr, "test_track_first_child_alignment failed: %d\n", result); return result; }
	if ((result = test_moved_strip_press()) != 0) { fprintf(stderr, "test_moved_strip_press failed: %d\n", result); return result; }
	printf("test_scrollbar: OK\n");
	return 0;
}
