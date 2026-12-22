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
 * Маршрутизация прокрутки FormaGUI (этап 2): wheel, keyboard, chaining,
 * lifecycle.
 *
 * События инъецируются реальным input pipeline: SDL_PushEvent до
 * forma_window_render, обработка в forma_platform_frame_begin ->
 * nk_sdl3_handle_event (nk_input_scroll / nk_input_key / nk_input_motion).
 * Никакой записи в scroll_delta напрямую: nk_input_begin сбрасывает delta
 * каждый кадр, поэтому инъекция SDL-событиями — единственный путь,
 * отражающий продакшн.
 *
 * Знаки: wheel.y = -1 (кручение вниз) => scroll_delta.y = -1 =>
 * px = step * -delta = +step (offset растёт). wheel.x = -1 => offset.x
 * растёт. PageDown/PageUp => +/- viewport цели; Home/End => 0/max.
 *
 * Routing применяется после traversal, поэтому изменения offset видны
 * в состоянии сразу, а в hit regions — со следующего кадра (sync_native
 * в enter следующего кадра). Проверки пикселей выполняются дополнительным
 * рендером после события.
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define SCROLLER_H 200.0f
#define ROW_H 60.0f
#define EPS 0.02f
/* Толщина собственной полосы FormaGUI (style.window.scrollbar_size.x):
 * при вертикальном переполнении строки FILL сужаются на неё со второго
 * кадра. */
#define SCROLLBAR_THICKNESS 10.0f

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *scroller;
	FormaWidget *rows[12];
	int row_count;
} VerticalScene;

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

/* DOWN+UP в одном кадре: nk_input_is_key_pressed истинно ровно этот кадр
 * (down=0, clicked=2) и ложно в следующем (input_begin сбрасывает clicked). */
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

static void forma_test_push_click(int x, int y) {
	SDL_Event down;
	SDL_zero(down);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = SDL_BUTTON_LEFT;
	down.button.x = (float)x;
	down.button.y = (float)y;
	down.button.clicks = 1;
	down.button.down = true;
	SDL_PushEvent(&down);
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

/* Активация Nuklear edit требует clicked && down в момент traversal
 * (nuklear.h nk_do_edit), поэтому press и release разводятся по кадрам. */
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

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (int)WINDOW_W, .height = (int)WINDOW_H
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
	return fabsf(value - expected) <= EPS;
}

static const FormaPlatformHitRegion *forma_test_find_region(const FormaWindow *window, float x, float y, float width, float height) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (fabsf(region->x - x) <= EPS && fabsf(region->y - y) <= EPS &&
			fabsf(region->width - width) <= EPS && fabsf(region->height - height) <= EPS) return region;
	}
	return NULL;
}

static bool forma_test_regions_finite(const FormaWindow *window) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (!isfinite(region->x) || !isfinite(region->y) ||
			!isfinite(region->width) || !isfinite(region->height)) return false;
	}
	return true;
}

static bool window_count_guard(const FormaWindow *window, size_t min_count) {
	return !window || window->hit_region_count < min_count;
}

static void forma_test_scroll_dump(const char *tag, FormaScrollState *state) {
	fprintf(stderr, "%s: offset=(%.3f,%.3f) max=(%.3f,%.3f) viewport=(%.3f,%.3f) content=(%.3f,%.3f) step=(%.3f,%.3f)\n",
		tag, state->offset.x, state->offset.y, state->scroll_max.x, state->scroll_max.y,
		state->viewport.x, state->viewport.y, state->content.x, state->content.y,
		state->step.x, state->step.y);
}

/*
 * Вертикальный Box scroller высотой 200 на весь верх окна, rows строк
 * по 60 (fill width). scroll_max = rows*60 - 200, step.y = 20.
 */
static bool vertical_scene_init(VerticalScene *scene, int rows, const char *title) {
	*scene = (VerticalScene){0};
	scene->window = forma_test_window(title);
	if (!scene->window) return false;
	scene->root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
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

static void vertical_scene_destroy(VerticalScene *scene) {
	if (scene->window) forma_window_destroy(scene->window);
	*scene = (VerticalScene){0};
}

/* ---------- 1. wheel вертикаль: базовый шаг, отсутствие двойного ---------- */

static int test_wheel_vertical_basic(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 4, "FormaGUI wheel vertical")) return 1;

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	if (!forma_test_near(state->scroll_max.y, 40.0f) || !forma_test_near(state->offset.y, 0.0f) ||
		!forma_test_near(state->step.y, 20.0f)) {
		forma_test_scroll_dump("wheel vertical base", state);
		vertical_scene_destroy(&scene);
		return 2;
	}

	/* Кручение вниз: один тик = step 20. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		forma_test_scroll_dump("wheel vertical after one tick", state);
		vertical_scene_destroy(&scene);
		return 3;
	}

	/* Следующий кадр без событий: offset не меняется (нет двойного
	 * потребления и накопления delta). */
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		forma_test_scroll_dump("wheel vertical next frame", state);
		vertical_scene_destroy(&scene);
		return 4;
	}

	/* Пиксели: строка 1 полностью видима на 40..100. */
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 0.0f, 40.0f, WINDOW_W - SCROLLBAR_THICKNESS, ROW_H)) {
		vertical_scene_destroy(&scene);
		return 5;
	}

	/* Кручение вверх возвращает offset к нулю и клампится там. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, 2.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("wheel vertical back to top", state);
		vertical_scene_destroy(&scene);
		return 6;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 2. wheel горизонтали и независимость осей ---------- */

static int test_wheel_horizontal_axes(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI wheel horizontal")) return 20;
	/* Horizontal scroller: 4 строки по 300 => content 1200, viewport 800,
	 * max 400, step.x = 0.05*1200 = 60. step.y = 0.1*100 = 10, max.y = 0. */
	forma_box_set(scene.scroller, forma_box_config(.direction = FORMA_DIRECTION_HORIZONTAL));
	for (int i = 0; i < 4; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("H"), .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fill()
		));
		if (!scene.rows[i] || !forma_widget_add(scene.scroller, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 21;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	if (!forma_test_near(state->scroll_max.x, 400.0f) || !forma_test_near(state->scroll_max.y, 0.0f) ||
		!forma_test_near(state->step.x, 60.0f)) {
		forma_test_scroll_dump("wheel horizontal base", state);
		vertical_scene_destroy(&scene);
		return 22;
	}

	forma_test_push_motion(400, 50);
	forma_test_push_wheel(-1.0f, 0.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.x, 60.0f) || !forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("wheel horizontal after tick", state);
		vertical_scene_destroy(&scene);
		return 23;
	}

	/* Вертикальный тик при max.y = 0 не двигает ни одну ось. */
	forma_test_push_motion(400, 50);
	forma_test_push_wheel(0.0f, -2.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.x, 60.0f) || !forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("wheel y on x-scroller", state);
		vertical_scene_destroy(&scene);
		return 24;
	}

	forma_test_push_motion(400, 50);
	forma_test_push_wheel(1.0f, 0.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.x, 0.0f)) {
		forma_test_scroll_dump("wheel horizontal back", state);
		vertical_scene_destroy(&scene);
		return 25;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 3. дробный wheel, несколько событий, кламп ---------- */

static int test_wheel_fractional_multiple(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 4, "FormaGUI wheel fractional")) return 40;
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);

	/* Полтика вниз = 10. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -0.5f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 10.0f)) {
		forma_test_scroll_dump("fractional half tick", state);
		vertical_scene_destroy(&scene);
		return 41;
	}

	/* Три тика в одном кадре накапливаются нативно: 10 + 60 -> кламп 40. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 40.0f)) {
		forma_test_scroll_dump("three ticks clamp", state);
		vertical_scene_destroy(&scene);
		return 42;
	}

	/* Два тика вверх из клампа: 40 - 40 = 0. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, 2.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("two ticks up", state);
		vertical_scene_destroy(&scene);
		return 43;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 4. вложенность 2 уровня: цель - внутренний, остаток - outer ---------- */

static int test_nested_two_level(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI nested two level")) return 60;

	/* outer: 400 высоты, inner (150) + 6 строк по 60 => content 510,
	 * viewport 400, max 110. inner: 4 строки по 60 => content 240,
	 * viewport 150, max 90, step 15. */
	FormaWidget *outer = scene.scroller;
	if (!forma_box_set(outer, forma_box_config(.size.height = forma_size_fixed(400.0f)))) {
		vertical_scene_destroy(&scene);
		return 61;
	}
	FormaWidget *inner = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(150.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!inner || !forma_widget_add(outer, inner)) {
		vertical_scene_destroy(&scene);
		return 61;
	}
	for (int i = 0; i < 4; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("I"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(inner, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 62;
		}
	}
	for (int i = 0; i < 6; i++) {
		scene.rows[4 + i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("O"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[4 + i] || !forma_widget_add(outer, scene.rows[4 + i])) {
			vertical_scene_destroy(&scene);
			return 63;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *outer_state = forma_box_scroll(outer);
	FormaScrollState *inner_state = forma_box_scroll(inner);
	if (!forma_test_near(outer_state->scroll_max.y, 110.0f) ||
		!forma_test_near(inner_state->scroll_max.y, 90.0f)) {
		forma_test_scroll_dump("nested base outer", outer_state);
		forma_test_scroll_dump("nested base inner", inner_state);
		vertical_scene_destroy(&scene);
		return 64;
	}

	/* Курсор внутри inner: тик уходит внутреннему (step 15). */
	forma_test_push_motion(400, 75);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(inner_state->offset.y, 15.0f) || !forma_test_near(outer_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("nested first tick inner", inner_state);
		forma_test_scroll_dump("nested first tick outer", outer_state);
		vertical_scene_destroy(&scene);
		return 65;
	}

	/* Inner у границы: непоместившийся остаток цепляется outer. */
	inner_state->offset.y = 85.0f;
	forma_window_render(scene.window);
	forma_test_push_motion(400, 75);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(inner_state->offset.y, 90.0f) || !forma_test_near(outer_state->offset.y, 10.0f)) {
		forma_test_scroll_dump("nested remainder inner", inner_state);
		forma_test_scroll_dump("nested remainder outer", outer_state);
		vertical_scene_destroy(&scene);
		return 66;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 5. вложенность 3 уровня с остатком через два звена ---------- */

static int test_nested_three_level(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI nested three level")) return 90;

	/* A (200, max 20) > B (100, max 10) > C (50, max 40): C 3 строки по 30,
	 * B: C + 2 строки по 30 (content 110), A: B + 4 строки по 30 (content 220). */
	FormaWidget *a = scene.scroller;
	FormaWidget *b = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *c = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!b || !c || !forma_widget_add(a, b) || !forma_widget_add(b, c)) {
		vertical_scene_destroy(&scene);
		return 91;
	}
	for (int i = 0; i < 3; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("C"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f)
		));
		if (!scene.rows[i] || !forma_widget_add(c, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 92;
		}
	}
	for (int i = 0; i < 2; i++) {
		scene.rows[3 + i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f)
		));
		if (!scene.rows[3 + i] || !forma_widget_add(b, scene.rows[3 + i])) {
			vertical_scene_destroy(&scene);
			return 92;
		}
	}
	for (int i = 0; i < 4; i++) {
		scene.rows[5 + i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f)
		));
		if (!scene.rows[5 + i] || !forma_widget_add(a, scene.rows[5 + i])) {
			vertical_scene_destroy(&scene);
			return 92;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *a_state = forma_box_scroll(a);
	FormaScrollState *b_state = forma_box_scroll(b);
	FormaScrollState *c_state = forma_box_scroll(c);
	if (!forma_test_near(a_state->scroll_max.y, 20.0f) ||
		!forma_test_near(b_state->scroll_max.y, 10.0f) ||
		!forma_test_near(c_state->scroll_max.y, 40.0f)) {
		forma_test_scroll_dump("3lvl A", a_state);
		forma_test_scroll_dump("3lvl B", b_state);
		forma_test_scroll_dump("3lvl C", c_state);
		vertical_scene_destroy(&scene);
		return 93;
	}

	forma_test_push_motion(400, 25);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(c_state->offset.y, 5.0f) || !forma_test_near(b_state->offset.y, 0.0f) ||
		!forma_test_near(a_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("3lvl tick target C", c_state);
		vertical_scene_destroy(&scene);
		return 94;
	}

	/* C и B у границы: остаток 5 px проходит B и достигает A. */
	c_state->offset.y = 38.0f;
	b_state->offset.y = 8.0f;
	forma_window_render(scene.window);
	forma_test_push_motion(400, 25);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(c_state->offset.y, 40.0f) || !forma_test_near(b_state->offset.y, 10.0f) ||
		!forma_test_near(a_state->offset.y, 1.0f)) {
		forma_test_scroll_dump("3lvl chain C", c_state);
		forma_test_scroll_dump("3lvl chain B", b_state);
		forma_test_scroll_dump("3lvl chain A", a_state);
		vertical_scene_destroy(&scene);
		return 95;
	}

	/* C и B насыщены: весь тик уходит A. */
	forma_test_push_motion(400, 25);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(c_state->offset.y, 40.0f) || !forma_test_near(b_state->offset.y, 10.0f) ||
		!forma_test_near(a_state->offset.y, 6.0f)) {
		forma_test_scroll_dump("3lvl full chain A", a_state);
		vertical_scene_destroy(&scene);
		return 96;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 6. контейнер без overflow не потребляет wheel ---------- */

static int test_no_overflow_passes_to_parent(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI no overflow pass")) return 120;

	/* parent: 200, exact-child (100, без overflow) + 3 строки по 60 =>
	 * content 280, max 80. child: 1 строка по 100 => max 0, step 10. */
	FormaWidget *parent = scene.scroller;
	FormaWidget *child = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!child || !forma_widget_add(parent, child)) {
		vertical_scene_destroy(&scene);
		return 121;
	}
	scene.rows[0] = forma_button_create(scene.window, forma_button_config(
		.text = forma_string("E"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f)
	));
	if (!scene.rows[0] || !forma_widget_add(child, scene.rows[0])) {
		vertical_scene_destroy(&scene);
		return 122;
	}
	for (int i = 1; i < 4; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("P"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(parent, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 122;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *parent_state = forma_box_scroll(parent);
	FormaScrollState *child_state = forma_box_scroll(child);
	if (!forma_test_near(child_state->scroll_max.y, 0.0f) ||
		!forma_test_near(parent_state->scroll_max.y, 80.0f)) {
		forma_test_scroll_dump("no overflow base parent", parent_state);
		forma_test_scroll_dump("no overflow base child", child_state);
		vertical_scene_destroy(&scene);
		return 123;
	}

	forma_test_push_motion(400, 50);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(child_state->offset.y, 0.0f) || !forma_test_near(parent_state->offset.y, 10.0f)) {
		forma_test_scroll_dump("no overflow child", child_state);
		forma_test_scroll_dump("no overflow parent", parent_state);
		vertical_scene_destroy(&scene);
		return 124;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 7. перекрывающиеся sibling: остаток не уходит соседу ---------- */

static int test_overlapping_siblings(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI overlapping siblings")) return 140;
	vertical_scene_destroy(&scene);

	FormaWindow *window = forma_test_window("FormaGUI overlapping siblings 2");
	if (!window) return 141;
	/* Root Float, два Float 200x200: A в (0,0), B в (100,100) - поздний
	 * sibling рисуется поверх и получает приоритет в пересечении. */
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 144;
	}
	FormaWidget *floats[2] = {0};
	for (int i = 0; i < 2; i++) {
		floats[i] = forma_float_create(window, forma_float_config(
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f), .scrollable = forma_bool(true)
		));
		if (!floats[i] || !forma_widget_add(root, floats[i]) ||
			!forma_widget_set_position(floats[i], forma_pos_px(i ? 100.0f : 0.0f), forma_pos_px(i ? 100.0f : 0.0f))) {
			forma_window_destroy(window);
			return 142;
		}
		for (int r = 0; r < 6; r++) {
			FormaWidget *row = forma_button_create(window, forma_button_config(
				.text = forma_string("F"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
			));
			if (!row || !forma_widget_set_position(row, forma_pos_px(0.0f), forma_pos_px(40.0f * (float)r)) ||
				!forma_widget_add(floats[i], row)) {
				forma_window_destroy(window);
				return 143;
			}
		}
	}

	forma_window_render(window);
	FormaScrollState *a_state = forma_float_scroll(floats[0]);
	FormaScrollState *b_state = forma_float_scroll(floats[1]);
	if (!forma_test_near(a_state->scroll_max.y, 40.0f) || !forma_test_near(b_state->scroll_max.y, 40.0f)) {
		forma_test_scroll_dump("siblings base A", a_state);
		forma_test_scroll_dump("siblings base B", b_state);
		forma_window_destroy(window);
		return 145;
	}

	/* Курсор в пересечении: тик получает только верхний B. */
	forma_test_push_motion(150, 150);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(b_state->offset.y, 20.0f) || !forma_test_near(a_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("siblings tick B", b_state);
		forma_test_scroll_dump("siblings tick A", a_state);
		forma_window_destroy(window);
		return 146;
	}

	/* B у границы: остаток уходит предкам B, а не соседу A. */
	b_state->offset.y = 40.0f;
	forma_window_render(window);
	forma_test_push_motion(150, 150);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(b_state->offset.y, 40.0f) || !forma_test_near(a_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("siblings leak B", b_state);
		forma_test_scroll_dump("siblings leak A", a_state);
		forma_window_destroy(window);
		return 147;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. wheel под открытым overlay Spinner ---------- */

static int test_wheel_under_spinner_overlay(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI wheel under overlay")) return 170;

	/* Spinner (первый child scroller, 60 высоты) + 5 строк => content 360,
	 * viewport 300, max 60. */
	FormaWidget *spinner = forma_spinner_create(scene.window, forma_spinner_config(
		.values = forma_spinner_values(NULL, 0),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!spinner) {
		vertical_scene_destroy(&scene);
		return 171;
	}
	static const char *items[12] = {
		"a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "a8", "a9", "a10", "a11"
	};
	if (!forma_spinner_set(spinner, forma_spinner_config(.values = forma_spinner_values(items, 12)))) {
		vertical_scene_destroy(&scene);
		return 172;
	}
	if (!forma_widget_add(scene.scroller, spinner)) {
		vertical_scene_destroy(&scene);
		return 173;
	}
	for (int i = 0; i < 5; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(scene.scroller, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 173;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	/* Клик по spinner открывает popup. */
	forma_test_push_motion(400, 30);
	forma_test_push_click(400, 30);
	forma_window_render(scene.window);
	if (!forma_overlay_pointer_blocked(scene.window, 400.0f, 100.0f)) {
		/* Popup не открылся либо не перекрывает точку (400,100). */
		vertical_scene_destroy(&scene);
		return 174;
	}

	/* Wheel под popup не прокручивает контейнер. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("wheel under popup", state);
		vertical_scene_destroy(&scene);
		return 175;
	}
	if (!forma_overlay_pointer_blocked(scene.window, 400.0f, 100.0f)) {
		vertical_scene_destroy(&scene);
		return 176;
	}

	/* Повторный клик по spinner закрывает popup (toggle, forma_spinner.c:
	 * open && clicked -> close). */
	forma_test_push_motion(400, 30);
	forma_test_push_click(400, 30);
	forma_window_render(scene.window);
	if (forma_overlay_pointer_blocked(scene.window, 400.0f, 100.0f)) {
		vertical_scene_destroy(&scene);
		return 177;
	}

	/* После закрытия wheel снова прокручивает контейнер. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		forma_test_scroll_dump("wheel after popup closed", state);
		vertical_scene_destroy(&scene);
		return 178;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 9. клавиатура: PageDown/PageUp/Home/End ---------- */

static int test_keyboard_page_home_end(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 8, "FormaGUI keyboard page")) return 220;
	/* 8 строк по 60 => content 480, viewport 200, max 280. */
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_test_push_motion(400, 100);

	/* PageDown: +viewport (200). */
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 200.0f)) {
		forma_test_scroll_dump("pagedown", state);
		vertical_scene_destroy(&scene);
		return 221;
	}

	/* PageDown до клампа: +200 -> 280. */
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 280.0f)) {
		forma_test_scroll_dump("pagedown clamp", state);
		vertical_scene_destroy(&scene);
		return 222;
	}

	/* Home: в начало. */
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_HOME);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("home", state);
		vertical_scene_destroy(&scene);
		return 223;
	}

	/* End: в конец. */
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_END);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 280.0f)) {
		forma_test_scroll_dump("end", state);
		vertical_scene_destroy(&scene);
		return 224;
	}

	/* PageUp: -viewport. */
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_PAGEUP);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 80.0f)) {
		forma_test_scroll_dump("pageup", state);
		vertical_scene_destroy(&scene);
		return 225;
	}

	/* Следующий кадр без событий: клавиша не повторяется. */
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 80.0f)) {
		forma_test_scroll_dump("keyboard repeat frame", state);
		vertical_scene_destroy(&scene);
		return 226;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 10. клавиатурный chaining и абсолютные Home/End ---------- */

static int test_keyboard_nested_chain(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI keyboard chain")) return 260;

	/* Та же сцена, что и в wheel-nested: inner (max 90, viewport 150),
	 * outer (max 110, viewport 400). */
	FormaWidget *outer = scene.scroller;
	if (!forma_box_set(outer, forma_box_config(.size.height = forma_size_fixed(400.0f)))) {
		vertical_scene_destroy(&scene);
		return 261;
	}
	FormaWidget *inner = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(150.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!inner || !forma_widget_add(outer, inner)) {
		vertical_scene_destroy(&scene);
		return 261;
	}
	for (int i = 0; i < 4; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("I"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(inner, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 262;
		}
	}
	for (int i = 0; i < 6; i++) {
		scene.rows[4 + i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("O"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[4 + i] || !forma_widget_add(outer, scene.rows[4 + i])) {
			vertical_scene_destroy(&scene);
			return 262;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *outer_state = forma_box_scroll(outer);
	FormaScrollState *inner_state = forma_box_scroll(inner);

	/* PageDown у границы inner: остаток (145) уходит outer и клампится
	 * его max (110). */
	inner_state->offset.y = 85.0f;
	forma_window_render(scene.window);
	forma_test_push_motion(400, 75);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(inner_state->offset.y, 90.0f) || !forma_test_near(outer_state->offset.y, 110.0f)) {
		forma_test_scroll_dump("kbd chain inner", inner_state);
		forma_test_scroll_dump("kbd chain outer", outer_state);
		vertical_scene_destroy(&scene);
		return 263;
	}

	/* Home/End абсолютны и касаются только цели. */
	inner_state->offset.y = 30.0f;
	outer_state->offset.y = 10.0f;
	forma_window_render(scene.window);
	forma_test_push_motion(400, 75);
	forma_test_push_key(SDLK_END);
	forma_window_render(scene.window);
	if (!forma_test_near(inner_state->offset.y, 90.0f) || !forma_test_near(outer_state->offset.y, 10.0f)) {
		forma_test_scroll_dump("end inner", inner_state);
		forma_test_scroll_dump("end outer", outer_state);
		vertical_scene_destroy(&scene);
		return 264;
	}
	forma_test_push_motion(400, 75);
	forma_test_push_key(SDLK_HOME);
	forma_window_render(scene.window);
	if (!forma_test_near(inner_state->offset.y, 0.0f) || !forma_test_near(outer_state->offset.y, 10.0f)) {
		forma_test_scroll_dump("home inner", inner_state);
		forma_test_scroll_dump("home outer", outer_state);
		vertical_scene_destroy(&scene);
		return 265;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 11. активный текстовый Input гасит клавиатуру ---------- */

static int test_active_input_keyboard_gate(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI active input gate")) return 290;

	/* Input (40) + 6 строк по 60 => content 400, viewport 200, max 200. */
	FormaWidget *input = forma_input_create(scene.window, forma_input_config(
		.text = forma_string("abc"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!input || !forma_widget_add(scene.scroller, input)) {
		vertical_scene_destroy(&scene);
		return 291;
	}
	for (int i = 0; i < 6; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(scene.scroller, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 291;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	/* Зажатие фокусирует Input: text_edit_active выставлен после кадра. */
	forma_test_push_motion(400, 20);
	forma_test_push_button_down(400, 20);
	forma_window_render(scene.window);
	forma_test_push_button_up(400, 20);
	forma_window_render(scene.window);
	if (!scene.window->scroll_routing.text_edit_active) {
		vertical_scene_destroy(&scene);
		return 292;
	}

	/* Клавиши прокрутки не перехватываются при активном Input. */
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("pagedown under active input", state);
		vertical_scene_destroy(&scene);
		return 293;
	}
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_HOME);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_test_scroll_dump("home under active input", state);
		vertical_scene_destroy(&scene);
		return 294;
	}

	/* Wheel под активным Input продолжает прокручивать контейнер. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		forma_test_scroll_dump("wheel under active input", state);
		vertical_scene_destroy(&scene);
		return 295;
	}

	/* Зажатие вне Input снимает фокус, клавиатура снова работает. */
	forma_test_push_motion(400, 550);
	forma_test_push_button_down(400, 550);
	forma_window_render(scene.window);
	forma_test_push_button_up(400, 550);
	forma_window_render(scene.window);
	if (scene.window->scroll_routing.text_edit_active) {
		vertical_scene_destroy(&scene);
		return 296;
	}
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 200.0f)) {
		forma_test_scroll_dump("pagedown after deactivate", state);
		vertical_scene_destroy(&scene);
		return 297;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 12. detach/attach сохраняет offset ---------- */

static int test_detach_attach_preserves_offset(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 4, "FormaGUI detach attach")) return 320;
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	forma_window_render(scene.window);
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		vertical_scene_destroy(&scene);
		return 321;
	}

	if (!forma_widget_detach(scene.scroller)) {
		vertical_scene_destroy(&scene);
		return 322;
	}
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) {
		vertical_scene_destroy(&scene);
		return 323;
	}

	if (!forma_widget_attach(scene.scroller)) {
		vertical_scene_destroy(&scene);
		return 324;
	}
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f) ||
		!forma_test_find_region(scene.window, 0.0f, 40.0f, WINDOW_W - SCROLLBAR_THICKNESS, ROW_H)) {
		vertical_scene_destroy(&scene);
		return 325;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 13. переключение экранов сохраняет offset ---------- */

static int test_screen_switch_preserves_offset(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI screen switch")) return 350;
	vertical_scene_destroy(&scene);

	FormaWindow *window = forma_test_window("FormaGUI screen switch 2");
	if (!window) return 351;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_a = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *screen_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !screen_a || !screen_b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, screen_a) || !forma_widget_add(root, screen_b)) {
		forma_window_destroy(window);
		return 352;
	}
	for (int i = 0; i < 12; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!row || !forma_widget_add(screen_a, row)) {
			forma_window_destroy(window);
			return 353;
		}
	}
	FormaScreenManager *manager = forma_screen_manager_create(window);
	if (!manager ||
		!forma_screen_manager_register(manager, "a", screen_a) ||
		!forma_screen_manager_register(manager, "b", screen_b)) {
		forma_window_destroy(window);
		return 354;
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(screen_a);
	if (!forma_test_near(state->scroll_max.y, 120.0f)) {
		forma_test_scroll_dump("screen base", state);
		forma_window_destroy(window);
		return 355;
	}

	forma_test_push_motion(400, 300);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 60.0f)) {
		forma_test_scroll_dump("screen scrolled", state);
		forma_window_destroy(window);
		return 356;
	}

	if (!forma_screen_manager_switch(manager, "b")) {
		forma_window_destroy(window);
		return 357;
	}
	forma_window_render(window);

	if (!forma_screen_manager_switch(manager, "a")) {
		forma_window_destroy(window);
		return 358;
	}
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 60.0f) ||
		!forma_test_find_region(window, 0.0f, 120.0f, WINDOW_W - SCROLLBAR_THICKNESS, ROW_H)) {
		forma_test_scroll_dump("screen restored", state);
		forma_window_destroy(window);
		return 359;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. удаление цели: dangling state безопасен ---------- */

static int test_deleted_target_no_dangling(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI deleted target")) return 390;

	FormaWidget *first = scene.scroller;
	FormaWidget *second = forma_box_create(scene.window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!second || !forma_widget_add(scene.root, second)) {
		vertical_scene_destroy(&scene);
		return 391;
	}
	for (int i = 0; i < 4; i++) {
		scene.rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene.rows[i] || !forma_widget_add(first, scene.rows[i])) {
			vertical_scene_destroy(&scene);
			return 392;
		}
	}
	FormaWidget *second_rows[4] = {0};
	for (int i = 0; i < 4; i++) {
		second_rows[i] = forma_button_create(scene.window, forma_button_config(
			.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!second_rows[i] || !forma_widget_add(second, second_rows[i])) {
			vertical_scene_destroy(&scene);
			return 392;
		}
	}

	forma_window_render(scene.window);
	FormaScrollState *second_state = forma_box_scroll(second);

	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);

	/* Deferred deletion цели: после следующего рендера указатель невалиден,
	 * но routing хранит только id и валидируется поиском по дереву. */
	if (!forma_widget_delete(first)) {
		vertical_scene_destroy(&scene);
		return 393;
	}
	forma_window_render(scene.window);

	/* Прокрутка оставшегося контейнера: после коммита удаления он занимает
	 * освободившийся slot 0..200. */
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_test_near(second_state->offset.y, 20.0f) || !forma_test_regions_finite(scene.window)) {
		forma_test_scroll_dump("deleted target second", second_state);
		vertical_scene_destroy(&scene);
		return 394;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 15. culled group: неуспешный begin и баланс begin/end ---------- */

static int test_culled_group_balance(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI culled group")) return 420;
	vertical_scene_destroy(&scene);

	FormaWindow *window = forma_test_window("FormaGUI culled group 2");
	if (!window) return 421;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	/* Полностью за пределами окна: begin вернёт 0 (culling). */
	FormaWidget *offscreen = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .scrollable = forma_bool(true)
	));
	/* Видимый scroller. */
	FormaWidget *visible = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !offscreen || !visible || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, offscreen) ||
		!forma_widget_set_position(offscreen, forma_pos_px(2000.0f), forma_pos_px(2000.0f)) ||
		!forma_widget_add(root, visible) ||
		!forma_widget_set_position(visible, forma_pos_px(0.0f), forma_pos_px(0.0f))) {
		forma_window_destroy(window);
		return 422;
	}
	for (int i = 0; i < 4; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("O"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(ROW_H)
		));
		if (!row || !forma_widget_set_position(row, forma_pos_px(0.0f), forma_pos_px(ROW_H * (float)i)) ||
			!forma_widget_add(offscreen, row)) {
			forma_window_destroy(window);
			return 423;
		}
	}
	for (int i = 0; i < 4; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("V"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!row || !forma_widget_add(visible, row)) {
			forma_window_destroy(window);
			return 423;
		}
	}

	forma_window_render(window);
	FormaScrollState *off_state = forma_float_scroll(offscreen);
	FormaScrollState *vis_state = forma_box_scroll(visible);

	/* Курсор и wheel над culled областью: регистрация не случилась,
	 * offset не меняется, begin/end сбалансированы (нет краша). */
	forma_test_push_motion(2100, 2100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(off_state->offset.y, 0.0f) || !forma_test_near(vis_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("culled off", off_state);
		forma_test_scroll_dump("culled vis", vis_state);
		forma_window_destroy(window);
		return 424;
	}
	size_t stable_count = window->hit_region_count;
	for (int i = 0; i < 3; i++) {
		forma_window_render(window);
		if (window->hit_region_count != stable_count || !forma_test_regions_finite(window)) {
			forma_window_destroy(window);
			return 425;
		}
	}

	/* Culled sibling не мешает обычной маршрутизации. */
	forma_test_push_motion(100, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(vis_state->offset.y, 20.0f) || !forma_test_near(off_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("culled after scroll vis", vis_state);
		forma_window_destroy(window);
		return 426;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 16. Float: отрицательные координаты, оси, extent ---------- */

static int test_float_negative_coords(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI float negative")) return 450;
	vertical_scene_destroy(&scene);

	FormaWindow *window = forma_test_window("FormaGUI float negative 2");
	if (!window) return 451;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f),
		.padding = forma_padding(0.0f), .scrollable = forma_bool(true)
	));
	if (!root || !floating || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, floating) ||
		!forma_widget_set_position(floating, forma_pos_px(0.0f), forma_pos_px(0.0f))) {
		forma_window_destroy(window);
		return 452;
	}

	struct { float x, y, w, h; } children[5] = {
		{-50.0f, 0.0f, 50.0f, 40.0f},
		{0.0f, 0.0f, 100.0f, 40.0f},
		{100.0f, 0.0f, 100.0f, 40.0f},
		{0.0f, 100.0f, 100.0f, 40.0f},
		{100.0f, 250.0f, 100.0f, 100.0f}
	};
	for (int i = 0; i < 5; i++) {
		FormaWidget *child = forma_button_create(window, forma_button_config(
			.text = forma_string("N"), .size.width = forma_size_fixed(children[i].w), .size.height = forma_size_fixed(children[i].h)
		));
		if (!child || !forma_widget_set_position(child, forma_pos_px(children[i].x), forma_pos_px(children[i].y)) ||
			!forma_widget_add(floating, child)) {
			forma_window_destroy(window);
			return 453;
		}
	}

	forma_window_render(window);
	FormaScrollState *state = forma_float_scroll(floating);
	/* content.x = 200 (дети с x>=0), x = -50 не расширяет extent;
	 * content.y = 350 => max.y = 50, max.x = 0. */
	if (!forma_test_near(state->scroll_max.x, 0.0f) || !forma_test_near(state->scroll_max.y, 50.0f)) {
		forma_test_scroll_dump("float negative base", state);
		forma_window_destroy(window);
		return 454;
	}
	if (!forma_test_find_region(window, 0.0f, 0.0f, 100.0f, 40.0f)) {
		forma_window_destroy(window);
		return 455;
	}

	forma_test_push_motion(200, 150);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, 30.0f) || !forma_test_near(state->offset.x, 0.0f)) {
		forma_test_scroll_dump("float negative y tick", state);
		forma_window_destroy(window);
		return 456;
	}

	/* Горизонтальный тик при max.x = 0: x остаётся 0, y не трогается. */
	forma_test_push_motion(200, 150);
	forma_test_push_wheel(2.0f, 0.0f);
	forma_window_render(window);
	if (!forma_test_near(state->offset.x, 0.0f) || !forma_test_near(state->offset.y, 30.0f)) {
		forma_test_scroll_dump("float negative x tick", state);
		forma_window_destroy(window);
		return 457;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 17. AUTO/FIXED/FILL с min/max внутри scrollable ---------- */

static int test_min_max_auto_in_scrollable(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 0, "FormaGUI min max in scroller")) return 480;

	/* AUTO (высота по тексту), FIXED 60 с min 150, FILL с min 90:
	 * fill получает остаток (дефицит -> min), extent собирается из
	 * resolved-размеров. */
	FormaWidget *auto_row = forma_button_create(scene.window, forma_button_config(
		.text = forma_string("AUTO"), .size.width = forma_size_fill(), .size.height = forma_size_auto()
	));
	FormaWidget *min_fixed = forma_button_create(scene.window, forma_button_config(
		.text = forma_string("MIN"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.constraints.min_height = forma_metric(150.0f)
	));
	FormaWidget *min_fill = forma_button_create(scene.window, forma_button_config(
		.text = forma_string("FILL"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.constraints.min_height = forma_metric(90.0f)
	));
	if (!auto_row || !min_fixed || !min_fill ||
		!forma_widget_add(scene.scroller, auto_row) ||
		!forma_widget_add(scene.scroller, min_fixed) ||
		!forma_widget_add(scene.scroller, min_fill)) {
		vertical_scene_destroy(&scene);
		return 481;
	}

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	/* Первые два hit region - root и scroller, третий - AUTO-строка. */
	if (window_count_guard(scene.window, 3)) {
		vertical_scene_destroy(&scene);
		return 482;
	}
	const FormaPlatformHitRegion *auto_region = &scene.window->hit_regions[2];
	if (auto_region->x != 0.0f || auto_region->y != 0.0f || auto_region->width != WINDOW_W) {
		vertical_scene_destroy(&scene);
		return 482;
	}
	float auto_h = auto_region->height;
	const FormaPlatformHitRegion *min_region = forma_test_find_region(scene.window, 0.0f, auto_h, WINDOW_W, 150.0f);
	if (!min_region) {
		vertical_scene_destroy(&scene);
		return 483;
	}
	/* FILL-child в layout ровно 90 (низ = auto_h + 240), но в базовом кадре
	 * виден клипом до низа viewport: (0, fill_top, 800, 200 - fill_top). */
	float fill_top = auto_h + 150.0f;
	if (!forma_test_find_region(scene.window, 0.0f, fill_top, WINDOW_W, SCROLLER_H - fill_top)) {
		vertical_scene_destroy(&scene);
		return 484;
	}
	/* content = auto_h + 150 + 90, viewport 200 => max = auto_h + 40. */
	if (!forma_test_near(state->scroll_max.y, auto_h + 40.0f)) {
		forma_test_scroll_dump("min/max base", state);
		fprintf(stderr, "min/max: auto_h=%.2f expected max=%.2f\n", auto_h, auto_h + 40.0f);
		vertical_scene_destroy(&scene);
		return 485;
	}

	/* На максимальной прокрутке FILL-child упирается низом в 200. */
	state->offset.y = state->scroll_max.y;
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 0.0f, 110.0f, WINDOW_W - SCROLLBAR_THICKNESS, 90.0f)) {
		vertical_scene_destroy(&scene);
		return 486;
	}

	vertical_scene_destroy(&scene);
	return 0;
}

/* ---------- 17. R01: wheel/keyboard/scrollbar popup-контента ---------- */

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *scroller;      /* main scroller 400x200 в (0,0), max 100 */
	FormaScrollState *main_state;
	FormaPopup *popup;          /* панель 250x300 в (500,50) */
	FormaWidget *popup_content; /* scrollable-хост popup */
	FormaScrollState *popup_state;
} PopupScene;

static void popup_scene_destroy(PopupScene *scene) {
	if (!scene->window) return;
	if (scene->popup) (void)forma_popup_destroy(scene->popup);
	forma_window_destroy(scene->window);
	*scene = (PopupScene){0};
}

static bool popup_scene_init(PopupScene *scene, const char *title) {
	*scene = (PopupScene){0};
	scene->window = forma_test_window(title);
	if (!scene->window) return false;
	scene->root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!scene->root || !forma_window_set_root(scene->window, scene->root)) return false;

	/* Main scroller: 5 строк по 60 => content 300, viewport 200, max 100. */
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(200.0f),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)));
	if (!scene->scroller || !forma_widget_add(scene->root, scene->scroller)) return false;
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("M"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)));
		if (!row || !forma_widget_add(scene->scroller, row)) return false;
	}
	scene->main_state = forma_box_scroll(scene->scroller);
	if (!scene->main_state) return false;

	/* Popup: хост FILLxFILL, 8 строк по 60 => content 480, viewport 300,
	 * max 180, step 30. */
	scene->popup = forma_popup_create(scene->window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!scene->popup) return false;
	scene->popup_content = forma_popup_get_content(scene->popup);
	if (!scene->popup_content) return false;
	for (int i = 0; i < 8; i++) {
		FormaWidget *row = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("P"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)));
		if (!row || !forma_widget_add(scene->popup_content, row)) return false;
	}
	if (!forma_popup_set_bounds(scene->popup, 500.0f, 50.0f, 250.0f, 300.0f)) return false;
	if (!forma_popup_open(scene->popup)) return false;
	scene->popup_state = forma_box_scroll(scene->popup_content);
	return scene->popup_state != NULL;
}

static int test_popup_content_wheel(void) {
	PopupScene scene;
	if (!popup_scene_init(&scene, "FormaGUI popup wheel")) return 400;

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->scroll_max.y, 180.0f) ||
		!forma_test_near(scene.main_state->scroll_max.y, 100.0f)) {
		forma_test_scroll_dump("popup wheel base", scene.popup_state);
		popup_scene_destroy(&scene);
		return 401;
	}

	/* Wheel над main: main прокручивается, popup не трогается. */
	forma_test_push_motion(200, 100);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.main_state->offset.y, 20.0f) ||
		!forma_test_near(scene.popup_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("popup wheel main", scene.main_state);
		popup_scene_destroy(&scene);
		return 402;
	}

	/* Wheel над popup (R01): popup прокручивается в overlay-фазе, main
	 * не получает событие. */
	forma_test_push_motion(600, 200);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 30.0f) ||
		!forma_test_near(scene.main_state->offset.y, 20.0f)) {
		forma_test_scroll_dump("popup wheel popup", scene.popup_state);
		popup_scene_destroy(&scene);
		return 403;
	}

	/* Кадр без событий: дельта потреблена, дрейфа нет. */
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 30.0f)) {
		popup_scene_destroy(&scene);
		return 404;
	}

	/* Обратный тик возвращает к клампу 0. */
	forma_test_push_motion(600, 200);
	forma_test_push_wheel(0.0f, 1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("popup wheel back", scene.popup_state);
		popup_scene_destroy(&scene);
		return 405;
	}

	popup_scene_destroy(&scene);
	return 0;
}

static int test_popup_keyboard_scroll(void) {
	PopupScene scene;
	if (!popup_scene_init(&scene, "FormaGUI popup keyboard")) return 420;

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	/* PageDown при курсоре над popup: страница уходит popup-контенту
	 * (300 -> кламп 180), main не тронут. */
	forma_test_push_motion(600, 200);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 180.0f) ||
		!forma_test_near(scene.main_state->offset.y, 0.0f)) {
		forma_test_scroll_dump("popup pagedown", scene.popup_state);
		popup_scene_destroy(&scene);
		return 421;
	}

	/* PageDown при курсоре над main: main (кламп 100), popup на месте. */
	forma_test_push_motion(200, 100);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.main_state->offset.y, 100.0f) ||
		!forma_test_near(scene.popup_state->offset.y, 180.0f)) {
		forma_test_scroll_dump("popup pagedown main", scene.main_state);
		popup_scene_destroy(&scene);
		return 422;
	}

	popup_scene_destroy(&scene);
	return 0;
}

/* Полоса popup-контента: hover-регистрация с признаком overlay, клик по
 * пустому track - страница, захват бегунка и отпускание. */
static int test_popup_scrollbar_press(void) {
	PopupScene scene;
	if (!popup_scene_init(&scene, "FormaGUI popup scrollbar")) return 440;

	forma_window_render(scene.window);
	forma_window_render(scene.window);

	/* Hover над полосой popup (x 740..750): scope = хост, overlay-признак
	 * выставлен и перенесён в персистентное состояние кадра. */
	forma_test_push_motion(745, 200);
	forma_window_render(scene.window);
	if (scene.window->scroll_routing.scrollbar_scope != forma_object_id(&scene.popup_content->object) ||
		!scene.window->scroll_routing.scrollbar_scope_overlay ||
		!scene.window->scrollbar_hover_overlay) {
		popup_scene_destroy(&scene);
		return 441;
	}

	/* Клик по пустому track ниже бегунка: страница (+300 -> кламп 180),
	 * захвата нет. */
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 180.0f) ||
		scene.window->scrollbar_drag_scope != 0) {
		forma_test_scroll_dump("popup track click", scene.popup_state);
		popup_scene_destroy(&scene);
		return 442;
	}
	forma_test_push_button_up(745, 330);
	forma_window_render(scene.window);

	/* Захват бегунка: после страницы к максимуму бегунок сместился под
	 * курсор (низ track), повторный клик в той же точке берёт захват.
	 * Освобождение кнопкой. */
	forma_test_push_motion(745, 330);
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (!scene.popup_state->scrollbar_dragging ||
		scene.window->scrollbar_drag_scope != forma_object_id(&scene.popup_content->object) ||
		!scene.window->scrollbar_drag_overlay) {
		popup_scene_destroy(&scene);
		return 443;
	}
	forma_test_push_button_up(745, 60);
	forma_window_render(scene.window);
	if (scene.popup_state->scrollbar_dragging ||
		scene.window->scrollbar_drag_scope != 0) {
		popup_scene_destroy(&scene);
		return 444;
	}

	popup_scene_destroy(&scene);
	return 0;
}

/* ---------- 18. R02: default-prevention в точках применения ---------- */

static bool g_route_prevent_key;
static bool g_route_prevent_down;
static bool g_route_prevent_up;

static void forma_test_prevent_key_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (g_route_prevent_key && event->type == FORMA_EVENT_KEY_DOWN) event->default_prevented = true;
}

static void forma_test_prevent_button_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (g_route_prevent_down && event->type == FORMA_EVENT_MOUSE_DOWN) event->default_prevented = true;
	if (g_route_prevent_up && event->type == FORMA_EVENT_MOUSE_UP) event->default_prevented = true;
}

/* Prevented PAGEDOWN + wheel в одном кадре: keyboard-ветка не применяется,
 * wheel-вклад остаётся (иначе PAGEDOWN увёл бы offset к клампу 100). */
static int test_combined_wheel_prevented_key(void) {
	PopupScene scene;
	if (!popup_scene_init(&scene, "FormaGUI route prevent key")) return 470;

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_window_on(scene.window, FORMA_EVENT_KEY_DOWN, forma_test_prevent_key_cb, NULL)) {
		popup_scene_destroy(&scene);
		return 471;
	}

	g_route_prevent_key = true;
	forma_test_push_motion(200, 100);
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.main_state->offset.y, 20.0f)) {
		forma_test_scroll_dump("prevent key+wheel", scene.main_state);
		popup_scene_destroy(&scene);
		return 472;
	}

	/* Контроль: PAGEDOWN без prevent при том же wheel - обе ветки
	 * применяются (wheel 20, затем PAGEDOWN -> кламп 100). */
	g_route_prevent_key = false;
	forma_test_push_key(SDLK_PAGEDOWN);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.main_state->offset.y, 100.0f)) {
		forma_test_scroll_dump("unprevent key+wheel", scene.main_state);
		popup_scene_destroy(&scene);
		return 473;
	}

	popup_scene_destroy(&scene);
	return 0;
}

/* Prevented MOUSE_DOWN не начинает ни страницу по track, ни захват бегунка;
 * предотвращённый MOUSE_UP не мешает завершению активного захвата. */
static int test_popup_prevent_press(void) {
	PopupScene scene;
	if (!popup_scene_init(&scene, "FormaGUI route prevent press")) return 480;

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (!forma_widget_on(scene.popup_content, FORMA_EVENT_MOUSE_DOWN, forma_test_prevent_button_cb, NULL) ||
		!forma_widget_on(scene.popup_content, FORMA_EVENT_MOUSE_UP, forma_test_prevent_button_cb, NULL)) {
		popup_scene_destroy(&scene);
		return 481;
	}

	/* DOWN с prevent над пустым track: ни страницы, ни захвата. */
	g_route_prevent_down = true;
	forma_test_push_motion(745, 200);
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 0.0f) ||
		scene.window->scrollbar_drag_scope != 0) {
		popup_scene_destroy(&scene);
		return 482;
	}
	forma_test_push_button_up(745, 330);
	g_route_prevent_down = false;
	forma_window_render(scene.window);

	/* Контроль: тот же клик без prevent - страница к максимуму (180). */
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (!forma_test_near(scene.popup_state->offset.y, 180.0f)) {
		forma_test_scroll_dump("popup unprevent page", scene.popup_state);
		popup_scene_destroy(&scene);
		return 483;
	}
	forma_test_push_button_up(745, 330);
	forma_window_render(scene.window);

	/* DOWN с prevent по бегунку (сместился под курсор): захват не начат. */
	g_route_prevent_down = true;
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (scene.popup_state->scrollbar_dragging ||
		scene.window->scrollbar_drag_scope != 0) {
		popup_scene_destroy(&scene);
		return 484;
	}
	forma_test_push_button_up(745, 330);
	g_route_prevent_down = false;
	forma_window_render(scene.window);

	/* Контроль: захват бегунка. */
	forma_test_push_button_down(745, 330);
	forma_window_render(scene.window);
	if (!scene.popup_state->scrollbar_dragging ||
		scene.window->scrollbar_drag_scope != forma_object_id(&scene.popup_content->object) ||
		!scene.window->scrollbar_drag_overlay) {
		popup_scene_destroy(&scene);
		return 485;
	}

	/* MOUSE_UP с prevent: активный захват всё равно завершён (release-
	 * обработка не гейтится предотвращением). */
	g_route_prevent_up = true;
	forma_test_push_button_up(745, 330);
	forma_window_render(scene.window);
	if (scene.popup_state->scrollbar_dragging ||
		scene.window->scrollbar_drag_scope != 0) {
		popup_scene_destroy(&scene);
		return 486;
	}

	popup_scene_destroy(&scene);
	return 0;
}

/* ---------- 19. R6-local EVT-31: non_interactive слои не блокируют ввод ---------- */

static void evt31_noop_overlay(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window; (void)nk; (void)userdata;
}

static void evt31_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

/*
 * Белый ящик: overlay с тем же механизмом, что у tooltip (forma_overlay_add +
 * set_non_interactive + set_open), но с детерминированными границами поверх
 * вертикальной полосы (track x 790..800) и правой кромки строк. Натуральный
 * tooltip у курсора флипается и полосу не накрывает, поэтому геометрия
 * задаётся вручную. rows=8: content 480, viewport 200, max 280, step 20,
 * бегунок при offset 0 занимает y 0..83.
 *
 * Проверяется вариант A: non_interactive не рвёт scrollbar drag, не гасит
 * hover/press/wheel; интерактивный оверлей той же геометрии блокирует всё
 * как раньше (защита контракта popup/modal).
 */
static int test_noninteractive_overlay_no_block(void) {
	VerticalScene scene;
	if (!vertical_scene_init(&scene, 8, "FormaGUI evt31 non-interactive overlay")) return 500;

	forma_window_render(scene.window);
	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	size_t regions_before = scene.window->hit_region_count;

	/* Неинтерактивный слой поверх полосы и правой кромки строк. */
	FormaOverlayId tip = forma_overlay_add(&scene.window->overlays,
		forma_object_id(&scene.rows[0]->object),
		(FormaOverlayBounds){760.0f, 0.0f, 40.0f, 150.0f}, evt31_noop_overlay, NULL);
	if (!tip || !forma_overlay_set_non_interactive(&scene.window->overlays, tip, true) ||
		!forma_overlay_set_open(&scene.window->overlays, tip, true)) {
		vertical_scene_destroy(&scene);
		return 501;
	}
	forma_window_render(scene.window);
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&scene.window->overlays, tip, &resolved) ||
		resolved.x != 760.0f || resolved.width != 40.0f) {
		vertical_scene_destroy(&scene);
		return 502;
	}
	/* Подложка-hit-region у non_interactive не добавляется. */
	if (scene.window->hit_region_count != regions_before) {
		vertical_scene_destroy(&scene);
		return 503;
	}
	/* Гейтинг-предикаты: точка внутри слоя больше не «заблокирована». */
	if (forma_overlay_pointer_blocked(scene.window, 795.0f, 40.0f)) {
		vertical_scene_destroy(&scene);
		return 504;
	}
	if (forma_overlay_input_blocked_for(scene.window, forma_object_id(&scene.rows[1]->object), 770.0f, 40.0f)) {
		vertical_scene_destroy(&scene);
		return 505;
	}

	/* Нажатие на строку под слоем регистрируется как клик. */
	int clicks = 0;
	if (!forma_button_set_on_click(scene.rows[0], evt31_click_cb, &clicks)) {
		vertical_scene_destroy(&scene);
		return 506;
	}
	forma_window_render(scene.window);
	forma_test_push_button_down(770, 30);
	forma_window_render(scene.window);
	forma_test_push_button_up(770, 30);
	forma_window_render(scene.window);
	if (clicks != 1) {
		struct nk_context *nkx = forma_platform_nuklear(scene.window->platform);
		fprintf(stderr, "probe: clicks=%d has_active=%d abox=%.0f,%.0f,%.0f,%.0f pos=%.0f,%.0f press_target=%llu press_blocked=%d\n",
			clicks, (int)(nkx && nkx->active),
			nkx && nkx->active ? nkx->active->bounds.x : -1.0f,
			nkx && nkx->active ? nkx->active->bounds.y : -1.0f,
			nkx && nkx->active ? nkx->active->bounds.w : -1.0f,
			nkx && nkx->active ? nkx->active->bounds.h : -1.0f,
			nkx ? nkx->input.mouse.pos.x : -1.0f, nkx ? nkx->input.mouse.pos.y : -1.0f,
			(unsigned long long)scene.window->event_core.frame_press_target[0],
			(int)scene.window->event_core.frame_press_blocked[0]);
		vertical_scene_destroy(&scene);
		return 507;
	}

	/* Wheel под слоем доходит до скроллера: +step 20. */
	forma_test_push_motion(795, 40);
	forma_window_render(scene.window);
	float offset_before_wheel = state->offset.y;
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, offset_before_wheel + 20.0f)) {
		forma_test_scroll_dump("evt31 wheel under tip", state);
		vertical_scene_destroy(&scene);
		return 508;
	}

	/* Press на бегунок под слоем начинает drag; движение не рвёт его;
	 * release завершает. */
	forma_test_push_button_down(795, 40);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging || scene.window->scrollbar_drag_overlay != 0) {
		vertical_scene_destroy(&scene);
		return 509;
	}
	float offset_before_drag = state->offset.y;
	forma_test_push_motion(795, 100);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging || !(state->offset.y > offset_before_drag)) {
		forma_test_scroll_dump("evt31 drag under tip", state);
		vertical_scene_destroy(&scene);
		return 510;
	}
	forma_test_push_button_up(795, 100);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		vertical_scene_destroy(&scene);
		return 511;
	}

	/* Контроль: интерактивный слой той же полосы блокирует всё по-старому. */
	FormaOverlayId modal = forma_overlay_add(&scene.window->overlays,
		forma_object_id(&scene.rows[1]->object),
		(FormaOverlayBounds){600.0f, 0.0f, 200.0f, 150.0f}, evt31_noop_overlay, NULL);
	if (!modal || !forma_overlay_set_open(&scene.window->overlays, modal, true)) {
		vertical_scene_destroy(&scene);
		return 512;
	}
	forma_window_render(scene.window);
	if (!forma_overlay_pointer_blocked(scene.window, 795.0f, 40.0f) ||
		!forma_overlay_input_blocked_for(scene.window, forma_object_id(&scene.rows[0]->object), 700.0f, 40.0f)) {
		vertical_scene_destroy(&scene);
		return 513;
	}
	forma_test_push_motion(795, 40);
	forma_test_push_button_down(795, 40);
	forma_window_render(scene.window);
	if (state->scrollbar_dragging || scene.window->scrollbar_drag_scope != 0) {
		vertical_scene_destroy(&scene);
		return 514;
	}
	forma_test_push_button_up(795, 40);

	/* Закрытие интерактивного слоя возвращает проходимость (неодноразовость
	 * фикса: блокировка — свойство состояния, а не побочный эффект). */
	if (!forma_overlay_set_open(&scene.window->overlays, modal, false)) {
		vertical_scene_destroy(&scene);
		return 515;
	}
	forma_window_render(scene.window);
	if (forma_overlay_pointer_blocked(scene.window, 795.0f, 40.0f)) {
		vertical_scene_destroy(&scene);
		return 516;
	}
	forma_test_push_button_down(795, 150);
	forma_window_render(scene.window);
	if (!state->scrollbar_dragging) {
		vertical_scene_destroy(&scene);
		return 517;
	}
	forma_test_push_button_up(795, 150);
	forma_window_render(scene.window);

	vertical_scene_destroy(&scene);
	return 0;
}

int forma_test_entry_test_scroll_routing(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_wheel_vertical_basic())) { fprintf(stderr, "test_wheel_vertical_basic: FAIL %d\n", code); return code; }
	printf("OK wheel vertical basic\n");
	if ((code = test_wheel_horizontal_axes())) { fprintf(stderr, "test_wheel_horizontal_axes: FAIL %d\n", code); return code; }
	printf("OK wheel horizontal + axis independence\n");
	if ((code = test_wheel_fractional_multiple())) { fprintf(stderr, "test_wheel_fractional_multiple: FAIL %d\n", code); return code; }
	printf("OK wheel fractional, multiple events, clamp\n");
	if ((code = test_nested_two_level())) { fprintf(stderr, "test_nested_two_level: FAIL %d\n", code); return code; }
	printf("OK nested 2 levels, remainder chaining\n");
	if ((code = test_nested_three_level())) { fprintf(stderr, "test_nested_three_level: FAIL %d\n", code); return code; }
	printf("OK nested 3 levels, chain through two links\n");
	if ((code = test_no_overflow_passes_to_parent())) { fprintf(stderr, "test_no_overflow_passes_to_parent: FAIL %d\n", code); return code; }
	printf("OK no overflow passes to parent\n");
	if ((code = test_overlapping_siblings())) { fprintf(stderr, "test_overlapping_siblings: FAIL %d\n", code); return code; }
	printf("OK overlapping siblings: top wins, no leak\n");
	if ((code = test_wheel_under_spinner_overlay())) { fprintf(stderr, "test_wheel_under_spinner_overlay: FAIL %d\n", code); return code; }
	printf("OK wheel blocked under Spinner overlay, routing restored after close\n");
	if ((code = test_keyboard_page_home_end())) { fprintf(stderr, "test_keyboard_page_home_end: FAIL %d\n", code); return code; }
	printf("OK keyboard PageDown/PageUp/Home/End\n");
	if ((code = test_keyboard_nested_chain())) { fprintf(stderr, "test_keyboard_nested_chain: FAIL %d\n", code); return code; }
	printf("OK keyboard chaining, absolute Home/End\n");
	if ((code = test_active_input_keyboard_gate())) { fprintf(stderr, "test_active_input_keyboard_gate: FAIL %d\n", code); return code; }
	printf("OK active text Input gates keyboard, wheel still routed\n");
	if ((code = test_detach_attach_preserves_offset())) { fprintf(stderr, "test_detach_attach_preserves_offset: FAIL %d\n", code); return code; }
	printf("OK detach/attach preserves offset\n");
	if ((code = test_screen_switch_preserves_offset())) { fprintf(stderr, "test_screen_switch_preserves_offset: FAIL %d\n", code); return code; }
	printf("OK screen switching preserves offset\n");
	if ((code = test_deleted_target_no_dangling())) { fprintf(stderr, "test_deleted_target_no_dangling: FAIL %d\n", code); return code; }
	printf("OK deleted target: no dangling routing state\n");
	if ((code = test_culled_group_balance())) { fprintf(stderr, "test_culled_group_balance: FAIL %d\n", code); return code; }
	printf("OK culled group: begin fail, begin/end balance\n");
	if ((code = test_float_negative_coords())) { fprintf(stderr, "test_float_negative_coords: FAIL %d\n", code); return code; }
	printf("OK Float negative coords, extent, axis clamp\n");
	if ((code = test_min_max_auto_in_scrollable())) { fprintf(stderr, "test_min_max_auto_in_scrollable: FAIL %d\n", code); return code; }
	printf("OK AUTO/min/max children resolved inside scrollable Box\n");
	if ((code = test_popup_content_wheel())) { fprintf(stderr, "test_popup_content_wheel: FAIL %d\n", code); return code; }
	printf("OK popup content wheel routed in overlay phase\n");
	if ((code = test_popup_keyboard_scroll())) { fprintf(stderr, "test_popup_keyboard_scroll: FAIL %d\n", code); return code; }
	printf("OK popup keyboard PageDown routed\n");
	if ((code = test_popup_scrollbar_press())) { fprintf(stderr, "test_popup_scrollbar_press: FAIL %d\n", code); return code; }
	printf("OK popup scrollbar hover/track-click/thumb drag\n");
	if ((code = test_combined_wheel_prevented_key())) { fprintf(stderr, "test_combined_wheel_prevented_key: FAIL %d\n", code); return code; }
	printf("OK combined wheel + prevented PageDown frame\n");
	if ((code = test_popup_prevent_press())) { fprintf(stderr, "test_popup_prevent_press: FAIL %d\n", code); return code; }
	printf("OK prevented scrollbar press, release still ends drag\n");
	if ((code = test_noninteractive_overlay_no_block())) { fprintf(stderr, "test_noninteractive_overlay_no_block: FAIL %d\n", code); return code; }
	printf("OK EVT-31 variant A: non-interactive overlay passes drag/wheel/press, interactive still blocks\n");

	printf("test_scroll_routing: OK\n");
	return 0;
}
