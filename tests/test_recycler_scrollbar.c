#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * RecyclerView: единый scrollbar FormaGUI при переполнении (регрессия
 * смещения viewport slot).
 *
 * Первопричина регрессии: forma_recycler_before_child выталкивал viewport
 * slot в координатах окна вместо layout space родителя, из-за чего origin
 * родителя учитывался дважды. В сцене с padding'ом (showcase: screen Box
 * padding 12) viewport смещался на padding, track_v уходил за clip и
 * scrollbar никогда не рисовался и не ловил hover. Минимальная сцена
 * (padding 0) артефакт не воспроизводила - тест использует padded-родителя.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent).
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define SCREEN_PAD 12.0f
#define SCREEN_SPACING 10.0f
#define LABEL_H 24.0f
#define ITEM_H 24.0f
#define BAR_SIZE 10.0f
#define MIN_THUMB 16.0f
#define EPS 0.5f

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *screen;
	FormaWidget *recycler;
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

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = title, .width = (int)WINDOW_W, .height = (int)WINDOW_H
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

/* Два кадра: scrollbar-reserve стабилизируется со второго кадра
 * (флаги решаются в leave N, применяются в children_begin N+1). */
static void render_warmup(Scene *s) {
	forma_window_render(s->window);
	forma_window_render(s->window);
}

static bool scene_init(Scene *s, const char *title) {
	memset(s, 0, sizeof(*s));
	s->window = forma_test_window(title);
	if (!s->window) return false;

	s->root = forma_box_create(s->window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	s->screen = forma_box_create(s->window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(SCREEN_PAD), .spacing = forma_spacing(SCREEN_SPACING)
	));
	if (!s->root || !s->screen || !forma_window_set_root(s->window, s->root) ||
		!forma_widget_add(s->root, s->screen)) return false;

	FormaWidget *label = forma_label_create(s->window, forma_label_config(
		.width = forma_size_fill(), .height = forma_size_fixed(LABEL_H),
		.text = "recycler scrollbar"
	));
	if (!label || !forma_widget_add(s->screen, label)) return false;

	s->recycler = forma_recycler_create(s->window, &(FormaRecyclerConfig){
		.width = forma_size_fill(), .height = forma_size_fill(),
		.default_item_height = forma_metric(ITEM_H),
		.max_instances = 64
	});
	if (!s->recycler || !forma_widget_add(s->screen, s->recycler)) return false;
	return true;
}

static void scene_destroy(Scene *s) {
	if (s->window) forma_window_destroy(s->window);
	memset(s, 0, sizeof(*s));
}

static FormaWidget *recycler_viewport(Scene *s) {
	FormaTree *tree = &s->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&s->recycler->object));
	if (node == FORMA_NODE_INVALID) return NULL;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (widget && forma_float_scroll(widget)) return widget;
	}
	return NULL;
}

/* Число физических экземпляров viewport: все его дети, кроме spacer
 * (у spacer'а ширина и высота 0). */
static int instance_count(Scene *s) {
	FormaWidget *viewport = recycler_viewport(s);
	if (!viewport) return -1;
	FormaTree *tree = &s->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&viewport->object));
	if (node == FORMA_NODE_INVALID) return -1;
	int count = 0;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (!widget) continue;
		FormaRect bounds;
		if (forma_widget_get_bounds(widget, &bounds) && bounds.width == 0.0f && bounds.height == 0.0f) continue;
		count++;
	}
	return count;
}

/* ---------- 1. Регрессия смещения: slot совпадает с recycler, track в clip ---------- */

static int test_track_inside_clip(void) {
	Scene s;
	if (!scene_init(&s, "FormaGUI recycler bar clip")) return 1;
	if (!forma_recycler_set_count(s.recycler, 1000)) { scene_destroy(&s); return 2; }
	render_warmup(&s);

	struct nk_context *nk = forma_platform_nuklear(s.window->platform);
	if (!nk) { scene_destroy(&s); return 3; }

	FormaRect rec;
	if (!forma_widget_get_bounds(s.recycler, &rec)) { scene_destroy(&s); return 4; }
	if (rec.width <= 0.0f || rec.height <= 0.0f) { scene_destroy(&s); return 5; }

	FormaWidget *viewport = recycler_viewport(&s);
	if (!viewport) { scene_destroy(&s); return 6; }
	FormaScrollState *st = forma_float_scroll(viewport);
	if (!st) { scene_destroy(&s); return 7; }

	/* Без регрессии viewport slot = slot recycler точно (group padding
	 * forma_nuklear_group_begin сдвигает внутренний layout, не panel
	 * bounds). С регрессией origin родителя удваивался: смещение на
	 * SCREEN_PAD + SPACING + ... выпадает за EPS. */
	if (!forma_test_near(st->group_bounds.x, rec.x) ||
		!forma_test_near(st->group_bounds.y, rec.y) ||
		!forma_test_near(st->group_bounds.w, rec.width) ||
		!forma_test_near(st->group_bounds.h, rec.height)) {
		fprintf(stderr, "group=(%.1f,%.1f,%.1f,%.1f) rec=(%.1f,%.1f,%.1f,%.1f)\n",
			st->group_bounds.x, st->group_bounds.y, st->group_bounds.w, st->group_bounds.h,
			rec.x, rec.y, rec.width, rec.height);
		scene_destroy(&s);
		return 8;
	}

	/* Переполнение: 1000 * 24 >> viewport. Полоса есть, thumb видим. */
	if (!st->bar_v || !st->thumb_v.visible) { scene_destroy(&s); return 9; }
	if (st->scroll_max.y <= 0.0f) { scene_destroy(&s); return 10; }

	/* Track внутри clip (регрессия: track целиком правее visible_rect). */
	if (st->track_v.x < st->visible_rect.x - EPS ||
		st->track_v.x + st->track_v.w > st->visible_rect.x + st->visible_rect.w + EPS ||
		st->track_v.y < st->visible_rect.y - EPS ||
		st->track_v.y + st->track_v.h > st->visible_rect.y + st->visible_rect.h + EPS) {
		fprintf(stderr, "track=(%.1f,%.1f,%.1f,%.1f) clip=(%.1f,%.1f,%.1f,%.1f)\n",
			st->track_v.x, st->track_v.y, st->track_v.w, st->track_v.h,
			st->visible_rect.x, st->visible_rect.y, st->visible_rect.w, st->visible_rect.h);
		scene_destroy(&s);
		return 11;
	}

	/* Track прижат к правому краю group, ширина = scrollbar_size. */
	if (!forma_test_near(st->track_v.w, BAR_SIZE) ||
		!forma_test_near(st->track_v.x + st->track_v.w, st->group_bounds.x + st->group_bounds.w)) {
		scene_destroy(&s);
		return 12;
	}

	/* Геометрия thumb = чистая математика scroll core. */
	FormaScrollbarThumb expected = forma_scroll_thumb(st->offset.y, st->viewport.y, st->scroll_max.y, st->track_v.h, MIN_THUMB);
	if (!forma_test_near(expected.size, st->thumb_v.size) ||
		!forma_test_near(expected.offset, st->thumb_v.offset)) {
		scene_destroy(&s);
		return 13;
	}

	/* Логический размер контента - виртуальная высота записей. */
	if (!forma_test_near(st->content.y, 1000.0f * ITEM_H)) { scene_destroy(&s); return 14; }

	scene_destroy(&s);
	return 0;
}

/* ---------- 2. Нет переполнения - нет полосы ---------- */

static int test_no_overflow_no_bar(void) {
	Scene s;
	if (!scene_init(&s, "FormaGUI recycler bar off")) return 1;
	if (!forma_recycler_set_count(s.recycler, 3)) { scene_destroy(&s); return 2; }
	render_warmup(&s);

	FormaWidget *viewport = recycler_viewport(&s);
	if (!viewport) { scene_destroy(&s); return 3; }
	FormaScrollState *st = forma_float_scroll(viewport);
	if (!st) { scene_destroy(&s); return 4; }

	if (st->bar_v || st->thumb_v.visible || st->scroll_max.y != 0.0f) {
		scene_destroy(&s);
		return 5;
	}

	scene_destroy(&s);
	return 0;
}

/* ---------- 3. Wheel и scroll_to двигают offset и thumb ---------- */

static int test_wheel_and_scroll_to(void) {
	Scene s;
	if (!scene_init(&s, "FormaGUI recycler bar scroll")) return 1;
	if (!forma_recycler_set_count(s.recycler, 1000)) { scene_destroy(&s); return 2; }
	render_warmup(&s);

	FormaWidget *viewport = recycler_viewport(&s);
	if (!viewport) { scene_destroy(&s); return 3; }
	FormaScrollState *st = forma_float_scroll(viewport);
	if (!st) { scene_destroy(&s); return 4; }

	FormaRect rec;
	if (!forma_widget_get_bounds(s.recycler, &rec)) { scene_destroy(&s); return 5; }

	forma_test_push_motion((int)(rec.x + rec.width / 2.0f), (int)(rec.y + rec.height / 2.0f));
	forma_window_render(&*s.window);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(s.window);
	render_warmup(&s);

	if (st->offset.y <= 0.0f) { scene_destroy(&s); return 6; }
	float after_wheel = st->offset.y;

	/* scroll_to: offset = prefix[900] = 900 * 24, в пределах scroll_max. */
	float scroll_max = st->scroll_max.y;
	if (!forma_recycler_scroll_to(s.recycler, 900)) { scene_destroy(&s); return 7; }
	render_warmup(&s);
	float target = 900.0f * ITEM_H;
	if (target > scroll_max) target = scroll_max;
	if (!forma_test_near(st->offset.y, target)) {
		fprintf(stderr, "scroll_to offset=%.1f expected=%.1f\n", st->offset.y, target);
		scene_destroy(&s);
		return 8;
	}

	/* Thumb следует за offset. */
	FormaScrollbarThumb expected = forma_scroll_thumb(st->offset.y, st->viewport.y, st->scroll_max.y, st->track_v.h, MIN_THUMB);
	if (!forma_test_near(expected.offset, st->thumb_v.offset)) { scene_destroy(&s); return 9; }
	if (st->offset.y <= after_wheel) { scene_destroy(&s); return 10; }

	scene_destroy(&s);
	return 0;
}

/* ---------- 4. 100k записей: scrollbar по виртуальной высоте, физика ограничена ---------- */

static int test_logical_content_100k(void) {
	Scene s;
	if (!scene_init(&s, "FormaGUI recycler bar 100k")) return 1;
	if (!forma_recycler_set_count(s.recycler, 100000)) { scene_destroy(&s); return 2; }
	render_warmup(&s);

	FormaWidget *viewport = recycler_viewport(&s);
	if (!viewport) { scene_destroy(&s); return 3; }
	FormaScrollState *st = forma_float_scroll(viewport);
	if (!st) { scene_destroy(&s); return 4; }

	/* Scrollbar от полной виртуальной высоты, не от физических виджетов. */
	if (!forma_test_near(st->content.y, 100000.0f * ITEM_H)) {
		fprintf(stderr, "content.y=%.1f expected=%.1f\n", st->content.y, 100000.0f * ITEM_H);
		scene_destroy(&s);
		return 5;
	}
	if (!forma_test_near(st->scroll_max.y, 100000.0f * ITEM_H - st->viewport.y)) { scene_destroy(&s); return 6; }
	if (!st->bar_v || !st->thumb_v.visible) { scene_destroy(&s); return 7; }

	/* Минимальный thumb на 100k. */
	if (st->thumb_v.size < MIN_THUMB - EPS) { scene_destroy(&s); return 8; }

	/* Физических экземпляров не больше max_instances + spacer. */
	int instances = instance_count(&s);
	if (instances < 0) { scene_destroy(&s); return 9; }
	if (instances > 64) {
		fprintf(stderr, "instances=%d\n", instances);
		scene_destroy(&s);
		return 10;
	}

	scene_destroy(&s);
	return 0;
}

/* ---------- 5. Insert/remove пересчитывают геометрию полосы ---------- */

static int test_notify_updates_geometry(void) {
	Scene s;
	if (!scene_init(&s, "FormaGUI recycler bar notify")) return 1;
	if (!forma_recycler_set_count(s.recycler, 1000)) { scene_destroy(&s); return 2; }
	render_warmup(&s);

	FormaWidget *viewport = recycler_viewport(&s);
	if (!viewport) { scene_destroy(&s); return 3; }
	FormaScrollState *st = forma_float_scroll(viewport);
	if (!st) { scene_destroy(&s); return 4; }

	float base_max = st->scroll_max.y;
	if (!forma_test_near(base_max, 1000.0f * ITEM_H - st->viewport.y)) { scene_destroy(&s); return 5; }

	if (!forma_recycler_notify_inserted(s.recycler, 0, 100)) { scene_destroy(&s); return 6; }
	render_warmup(&s);
	if (!forma_test_near(st->scroll_max.y, 1100.0f * ITEM_H - st->viewport.y)) { scene_destroy(&s); return 7; }

	if (!forma_recycler_notify_removed(s.recycler, 0, 100)) { scene_destroy(&s); return 8; }
	render_warmup(&s);
	if (!forma_test_near(st->scroll_max.y, base_max)) { scene_destroy(&s); return 9; }

	scene_destroy(&s);
	return 0;
}

int main(void) {
	int code;
	if ((code = test_track_inside_clip())) { fprintf(stderr, "test_track_inside_clip: FAIL %d\n", code); return code; }
	if ((code = test_no_overflow_no_bar())) { fprintf(stderr, "test_no_overflow_no_bar: FAIL %d\n", code); return code; }
	if ((code = test_wheel_and_scroll_to())) { fprintf(stderr, "test_wheel_and_scroll_to: FAIL %d\n", code); return code; }
	if ((code = test_logical_content_100k())) { fprintf(stderr, "test_logical_content_100k: FAIL %d\n", code); return code; }
	if ((code = test_notify_updates_geometry())) { fprintf(stderr, "test_notify_updates_geometry: FAIL %d\n", code); return code; }
	printf("test_recycler_scrollbar: OK\n");
	return 0;
}
