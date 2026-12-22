#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * RecyclerView (0.9.3): виртуализация, префиксные суммы, переиспользование
 * шаблонов, insert/remove/changed, лимит экземпляров, подписки, scroll_to,
 * resize, уничтожение.
 *
 * Физический census читается из instance-массива RecyclerView: physical — все
 * экземпляры (attached + pool), attached — привязанные к видимой области.
 * Привязки отслеживаются в тестовом реестре: bind пишет "t<tid>#<index>" в
 * кнопку-корень экземпляра, что позволяет проверять и индекс, и фактическое
 * содержимое через forma_button_get. Геометрия — forma_widget_get_bounds в
 * координатах окна: y = prefix[index] - offset (STATIC_FREE применяет offset
 * внутри placement).
 *
 * Ожидаемый видимый диапазон вычисляется тестом по тем же формулам бинарного
 * поиска, что и реализация, — расхождение caught как пропуск/дубль записи.
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define EPS 1.5f
#define SCROLLBAR_THICKNESS 10.0f
#define UNBOUND UINT64_MAX
#define MAX_TRACKED 96

#define TID_A 1u
#define TID_B 2u

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *recycler;
} Scene;

typedef struct {
	FormaWidget *root;
	uint64_t index;
	unsigned template_id;
} Tracked;

static Scene g_scene;
static Tracked g_tracked[MAX_TRACKED];
static size_t g_tracked_count;
static long g_bind_calls;
static long g_unbind_calls;
static long g_create_calls_a;
static long g_create_calls_b;
static long g_height_calls;
static long g_enter_events;
static uint64_t g_unbind_indices[MAX_TRACKED];
static size_t g_unbind_index_count;

/* ---------- tracking ---------- */

static void tracking_reset(void) {
	g_tracked_count = 0;
	g_bind_calls = 0;
	g_unbind_calls = 0;
	g_create_calls_a = 0;
	g_create_calls_b = 0;
	g_height_calls = 0;
	g_enter_events = 0;
	g_unbind_index_count = 0;
	memset(g_tracked, 0, sizeof(g_tracked));
	memset(g_unbind_indices, 0, sizeof(g_unbind_indices));
}

static Tracked *track_of(FormaWidget *root) {
	for (size_t i = 0; i < g_tracked_count; i++)
		if (g_tracked[i].root == root) return &g_tracked[i];
	return NULL;
}

static Tracked *track_add(FormaWidget *root, unsigned template_id) {
	if (g_tracked_count >= MAX_TRACKED) return NULL;
	Tracked *t = &g_tracked[g_tracked_count++];
	t->root = root;
	t->index = UNBOUND;
	t->template_id = template_id;
	return t;
}

/* Привязанный tracked по индексу; записи с исчезнувшим из дерева корнем
 * (пользователь удалил экземпляр) пропускаются. */
static Tracked *track_bound(uint64_t index) {
	for (size_t i = 0; i < g_tracked_count; i++) {
		Tracked *t = &g_tracked[i];
		if (t->index != index) continue;
		if (!t->root->window) continue;
		FormaTree *tree = &t->root->window->tree;
		if (forma_tree_find(tree, forma_object_id(&t->root->object)) == FORMA_NODE_INVALID) continue;
		return t;
	}
	return NULL;
}

/* ---------- шаблоны ---------- */

static FormaWidget *tpl_create(unsigned template_id, void *userdata) {
	(void)userdata;
	if (template_id == TID_A) g_create_calls_a++;
	else g_create_calls_b++;
	FormaWidget *button = forma_button_create(g_scene.window, forma_button_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	if (button) track_add(button, template_id);
	return button;
}

static void tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	unsigned template_id = (unsigned)(uintptr_t)userdata;
	char text[32];
	snprintf(text, sizeof(text), "t%u#%llu", template_id, (unsigned long long)index);
	forma_button_set(item, forma_button_config(.text = forma_string(text)));
	Tracked *t = track_of(item);
	if (t) {
		t->index = index;
		t->template_id = template_id;
	}
	g_bind_calls++;
}

static void tpl_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	Tracked *t = track_of(item);
	if (t) t->index = UNBOUND;
	if (g_unbind_index_count < MAX_TRACKED) g_unbind_indices[g_unbind_index_count++] = index;
	g_unbind_calls++;
}

static void enter_event_cb(FormaEvent *event, void *userdata);

static void tpl_sub_bind(FormaWidget *item, uint64_t index, void *userdata) {
	tpl_bind(item, index, userdata);
	forma_widget_on(item, FORMA_EVENT_MOUSE_ENTER, enter_event_cb, &g_enter_events);
}

static void enter_event_cb(FormaEvent *event, void *userdata) {
	(void)event;
	(*(long *)userdata)++;
}

/* Контракт пула: detached-корень не связан с записью и не держит подписок;
 * привязанный корень имеет ровно одну подписку bind-шаблона. */
static int check_pool_hygiene(void) {
	for (size_t i = 0; i < g_tracked_count; i++) {
		Tracked *t = &g_tracked[i];
		if (!t->root->window) continue;
		FormaTree *tree = &t->root->window->tree;
		FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&t->root->object));
		if (node == FORMA_NODE_INVALID) continue;
		if (forma_tree_is_detached(tree, node)) {
			if (t->index != UNBOUND) return 1;
			if (t->root->subscription_count != 0) return 2;
		} else if (t->index != UNBOUND && t->root->subscription_count != 1) {
			return 3;
		}
	}
	return 0;
}

/* ---------- высоты ---------- */

static float height_uniform(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	g_height_calls++;
	return 60.0f;
}

static float height_varying(uint64_t index, void *userdata) {
	(void)userdata;
	g_height_calls++;
	return 20.0f + (float)(index % 5u) * 10.0f;
}

static float height_small_varying(uint64_t index, void *userdata) {
	(void)userdata;
	g_height_calls++;
	return 10.0f + (float)(index % 5u) * 2.0f;
}

/* Те же формулы без счётчика: build_prefix зеркалит математику высот,
 * но не должен влиять на g_height_calls. */
static float raw_height_uniform(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	return 60.0f;
}

static float raw_height_varying(uint64_t index, void *userdata) {
	(void)userdata;
	return 20.0f + (float)(index % 5u) * 10.0f;
}

static float raw_height_small_varying(uint64_t index, void *userdata) {
	(void)userdata;
	return 10.0f + (float)(index % 5u) * 2.0f;
}

static unsigned template_parity(uint64_t index, void *userdata) {
	(void)userdata;
	return (index & 1u) ? TID_B : TID_A;
}

static unsigned template_of(uint64_t index) {
	return template_parity(index, NULL);
}

/* ---------- инфраструктура сцены ---------- */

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

/* Два кадра: второй кадр отрисовывается со scrollbar-reserve прошлого кадра,
 * поэтому ширины FILL-экземпляров стабилизированы для verify_state. */
static void render_warmup(Scene *s) {
	forma_window_render(s->window);
	forma_window_render(s->window);
}

static bool scene_init(Scene *s, const char *title) {
	memset(s, 0, sizeof(*s));
	tracking_reset();

	s->window = forma_test_window(title);
	if (!s->window) return false;
	g_scene = *s;

	s->root = forma_box_create(s->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!s->root || !forma_window_set_root(s->window, s->root)) return false;
	return true;
}

static bool scene_add_recycler(Scene *s, const FormaRecyclerConfig *config) {
	s->recycler = forma_recycler_create(s->window, config);
	if (!s->recycler || !forma_widget_add(s->root, s->recycler)) return false;
	g_scene = *s;
	return true;
}

static bool add_standard_templates(FormaWidget *recycler) {
	FormaRecyclerTemplate a = {
		.template_id = TID_A, .create = tpl_create, .bind = tpl_bind,
		.unbind = tpl_unbind, .userdata = (void *)(uintptr_t)TID_A
	};
	FormaRecyclerTemplate b = {
		.template_id = TID_B, .create = tpl_create, .bind = tpl_bind,
		.unbind = tpl_unbind, .userdata = (void *)(uintptr_t)TID_B
	};
	return forma_recycler_add_template(recycler, &a) && forma_recycler_add_template(recycler, &b);
}

static void scene_destroy(Scene *s) {
	if (s->window) forma_window_destroy(s->window);
	memset(s, 0, sizeof(*s));
	g_scene = (Scene){0};
}

static FormaScrollState *recycler_scroll(Scene *s) {
	FormaRecycler *rc = (FormaRecycler *)(s->recycler);
	return rc ? &rc->box.scroll : NULL;
}

typedef struct {
	int physical;
	int attached;
} Census;

/* physical — все экземпляры пула (attached + detached pool), attached —
 * привязанные к записям. */
static Census recycler_census(FormaWindow *window, FormaWidget *recycler) {
	(void)window;
	Census census = {0, 0};
	FormaRecycler *rc = (FormaRecycler *)recycler;
	if (!rc) return census;
	for (uint32_t i = 0; i < rc->instance_count; i++) {
		census.physical++;
		if (rc->instances[i].attached) census.attached++;
	}
	return census;
}

/* Префиксные суммы, вычисленные тестом независимо от реализации. */
static double *build_prefix(float (*height_fn)(uint64_t, void *), uint64_t count) {
	double *prefix = malloc((size_t)(count + 1) * sizeof(double));
	if (!prefix) return NULL;
	prefix[0] = 0.0;
	for (uint64_t i = 0; i < count; i++)
		prefix[i + 1] = prefix[i] + (double)height_fn(i, NULL);
	return prefix;
}

/* Зеркало бинарных поисков реализации: [first, last) для [offset-overscan,
 * offset+viewport+overscan). */
static void expected_range(const double *prefix, uint64_t count, double offset, double viewport_height, double overscan, uint64_t *out_first, uint64_t *out_last) {
	double start = offset - overscan;
	if (start < 0.0) start = 0.0;
	double end = offset + viewport_height + overscan;

	uint64_t low = 0, high = count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (prefix[mid + 1] > start) high = mid;
		else low = mid + 1;
	}
	*out_first = low;

	low = 0;
	high = count;
	while (low < high) {
		uint64_t mid = low + (high - low) / 2;
		if (prefix[mid] >= end) high = mid;
		else low = mid + 1;
	}
	*out_last = low;
	if (*out_last > count) *out_last = count;
	if (*out_first > *out_last) *out_first = *out_last;
}

/*
 * Полная сверка состояния после кадра: census == размер диапазона, каждая
 * запись диапазона привязана ровно один раз к экземпляру правильного шаблона
 * с корректным содержимым и геометрией, привязанных записей вне диапазона нет.
 * offset и viewport высота читаются из фактического scroll state.
 */
static int verify_state(Scene *s, const double *prefix, uint64_t count, double overscan, int check_templates) {
	FormaScrollState *scroll = recycler_scroll(s);
	if (!scroll) return 1;

	double offset = (double)scroll->offset.y;
	double viewport_height = (double)scroll->viewport.y;
	if (viewport_height <= 0.0) return 1;
	double total = prefix[count];

	uint64_t first, last;
	expected_range(prefix, count, offset, viewport_height, overscan, &first, &last);

	Census census = recycler_census(s->window, s->recycler);
	if (census.attached != (int)(last - first)) return 2;

	for (size_t i = 0; i < g_tracked_count; i++) {
		Tracked *t = &g_tracked[i];
		if (t->index == UNBOUND) continue;
		if (!t->root->window) return 3;
		FormaTree *tree = &t->root->window->tree;
		FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&t->root->object));
		if (node == FORMA_NODE_INVALID) return 3;
		if (forma_tree_is_detached(tree, node)) return 4;
		if (t->index < first || t->index >= last) return 5;
	}

	for (uint64_t index = first; index < last; index++) {
		Tracked *t = track_bound(index);
		if (!t) return 6;
		if (check_templates && t->template_id != template_of(index)) return 7;

		FormaButtonConfig config;
		if (!forma_button_get(t->root, &config)) return 8;
		char expected[32];
		snprintf(expected, sizeof(expected), "t%u#%llu", t->template_id, (unsigned long long)index);
		if (!config.text.value || strcmp(config.text.value, expected) != 0) return 9;

		double expected_y = prefix[index] - offset;
		if (expected_y >= -1.0 && expected_y <= 30000.0) {
			FormaRect rect;
			if (!forma_widget_get_bounds(t->root, &rect)) return 10;
			if (fabs((double)rect.y - expected_y) > (double)EPS || fabs((double)rect.x) > (double)EPS) {
				FormaRecycler *rc = (FormaRecycler *)s->recycler;
				fprintf(stderr, "verify: idx=%llu rect=(%.2f,%.2f,%.2f,%.2f) exp_y=%.2f exp_x=0 off=%.2f vh=%.2f"
					" smax=%.2f cont=%.2f vp=%.2f native=%u scrollable=%d"
					" stamp=%llu lf=%llu lfd=%llu ptr=%p\n",
					(unsigned long long)index, rect.x, rect.y, rect.width, rect.height,
					expected_y, offset, viewport_height,
					scroll->scroll_max.y, scroll->content.y, scroll->viewport.y,
					rc->box.scroll.native_offset_y, (int)rc->box.scrollable,
					(unsigned long long)t->root->bounds_frame,
					(unsigned long long)s->window->layout_frame,
					(unsigned long long)s->window->layout_frame_done,
					(void *)t->root);
				return 11;
			}
			double expected_width = total > viewport_height ? (double)(WINDOW_W - SCROLLBAR_THICKNESS) : (double)WINDOW_W;
			if (fabs((double)rect.width - expected_width) > (double)EPS) return 12;
			double expected_height = prefix[index + 1] - prefix[index];
			if (fabs((double)rect.height - expected_height) > (double)EPS) {
				fprintf(stderr, "verify: idx=%llu rect=(%.2f,%.2f,%.2f,%.2f) exp_y=%.2f exp_h=%.2f off=%.2f vh=%.2f\n",
					(unsigned long long)index, rect.x, rect.y, rect.width, rect.height,
					expected_y, expected_height, offset, viewport_height);
				return 13;
			}
		}
	}
	return 0;
}

/* ---------- 1. 0 и 1 запись ---------- */

static int test_zero_and_one_record(void) {
	Scene s;
	if (!scene_init(&s, "recycler zero one")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 0)) return 4;

	forma_window_render(s.window);

	Census census = recycler_census(s.window, s.recycler);
	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll || census.physical != 0 || census.attached != 0 || g_bind_calls != 0) return 5;
	if (!forma_test_near(scroll->scroll_max.y, 0.0f) || !forma_test_near(scroll->offset.y, 0.0f)) return 6;

	if (!forma_recycler_set_count(s.recycler, 1)) return 7;
	forma_window_render(s.window);

	census = recycler_census(s.window, s.recycler);
	if (census.attached != 1 || g_bind_calls != 1) {
		fprintf(stderr, "zero/one: physical=%d attached=%d bind=%ld unbind=%ld create_a=%ld count=%llu\n",
			census.physical, census.attached, g_bind_calls, g_unbind_calls, g_create_calls_a,
			(unsigned long long)forma_recycler_get_count(s.recycler));
		return 8;
	}
	Tracked *t = track_bound(0);
	if (!t || t->template_id != TID_A) return 9;

	/* без height_fn записи имеют default_item_height (24) */
	double prefix1[2] = {0.0, 24.0};
	/* одна запись 24 <= viewport: overflow нет, ширина полная */
	int result = verify_state(&s, prefix1, 1, 0.25 * (double)WINDOW_H, 0);
	if (result) return 20 + result;

	/* возврат к 0: экземпляр уходит в pool */
	if (!forma_recycler_set_count(s.recycler, 0)) return 14;
	forma_window_render(s.window);
	census = recycler_census(s.window, s.recycler);
	if (census.attached != 0 || census.physical != 1 || g_unbind_calls != 1) return 15;

	scene_destroy(&s);
	return 0;
}

/* ---------- 2. 100 записей uniform + wheel ---------- */

static int test_uniform_100_wheel(void) {
	Scene s;
	if (!scene_init(&s, "recycler uniform 100")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 5;
	if (!forma_test_near(scroll->scroll_max.y, 100.0f * 60.0f - WINDOW_H)) {
		fprintf(stderr, "uniform100: scroll_max=%.2f expected=%.2f content=%.2f viewport=%.2f\n",
			scroll->scroll_max.y, 100.0f * 60.0f - WINDOW_H, scroll->content.y, scroll->viewport.y);
		return 6;
	}
	if (!forma_test_near(scroll->step.y, 60.0f)) return 7;

	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 8;
	int result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 20 + result;
	}

	/* wheel над recycler: тик = step 60 */
	SDL_Event motion;
	SDL_zero(motion);
	motion.type = SDL_EVENT_MOUSE_MOTION;
	motion.motion.x = 400.0f;
	motion.motion.y = 300.0f;
	SDL_PushEvent(&motion);
	SDL_Event wheel;
	SDL_zero(wheel);
	wheel.type = SDL_EVENT_MOUSE_WHEEL;
	wheel.wheel.y = -1.0f;
	SDL_PushEvent(&wheel);
	forma_window_render(s.window);

	if (!forma_test_near(scroll->offset.y, 60.0f)) {
		free(prefix);
		return 40;
	}
	/* routing применяет offset после traversal: экземпляры нового диапазона
	 * появляются следующим кадром */
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 50 + result;
	}

	/* прямой скачок в середину */
	scroll->offset.y = 3000.0f;
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 60 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 3. разные высоты: префикс и геометрия ---------- */

static int test_varying_heights(void) {
	Scene s;
	if (!scene_init(&s, "recycler varying")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_varying
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 5;
	/* total = 100 * 40 = 4000 */
	if (!forma_test_near(scroll->scroll_max.y, 4000.0f - WINDOW_H)) return 6;

	double *prefix = build_prefix(raw_height_varying, 100);
	if (!prefix) return 7;

	int result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 20 + result;
	}

	/* дробный offset: диапазон частично накрывает записи */
	scroll->offset.y = 1234.0f;
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 40 + result;
	}

	/* кламп внизу: 5678 -> max 3400 */
	scroll->offset.y = 5678.0f;
	forma_window_render(s.window);
	if (!forma_test_near(scroll->offset.y, 3400.0f)) {
		free(prefix);
		return 60;
	}
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 70 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 4. большие counts: 10k и 100k ---------- */

static int test_large_counts(void) {
	Scene s;
	if (!scene_init(&s, "recycler large counts")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 10000)) return 4;

	render_warmup(&s);

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 5;
	if (!forma_test_near(scroll->scroll_max.y, 10000.0f * 60.0f - WINDOW_H)) return 6;
	if (g_height_calls != 10000) return 7;

	long height_before = g_height_calls;
	forma_window_render(s.window);
	forma_window_render(s.window);
	/* высоты перечитываются только при перестроении префикса, не на кадр */
	if (g_height_calls != height_before) return 8;

	double *prefix = build_prefix(raw_height_uniform, 10000);
	if (!prefix) return 9;
	int result = verify_state(&s, prefix, 10000, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 20 + result;
	}

	/* scroll_to в самый конец */
	if (!forma_recycler_scroll_to(s.recycler, 9999)) return 30;
	forma_window_render(s.window);
	if (!forma_test_near(scroll->offset.y, 10000.0f * 60.0f - WINDOW_H)) return 31;
	result = verify_state(&s, prefix, 10000, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 32 + result;
	}
	Tracked *last = track_bound(9999);
	if (!last) {
		free(prefix);
		return 50;
	}
	free(prefix);

	/* 100k записей с разными высотами (total 1.4M в пределах extent) */
	if (!forma_recycler_set(s.recycler, &(FormaRecyclerConfig){.height_fn = height_small_varying})) return 51;
	if (!forma_recycler_set_count(s.recycler, 100000)) return 52;
	forma_window_render(s.window);

	scroll = recycler_scroll(&s);
	if (!scroll) return 53;
	double total_100k = 100000.0 * 14.0;
	if (fabs((double)scroll->scroll_max.y - (total_100k - (double)WINDOW_H)) > 2.0) {
		fprintf(stderr, "large: scroll_max=%.2f expected=%.2f\n", scroll->scroll_max.y, total_100k - (double)WINDOW_H);
		return 54;
	}
	if (g_height_calls != 10000 + 100000) {
		fprintf(stderr, "large: height_calls=%ld expected=%ld\n", g_height_calls, 10000L + 100000L);
		return 55;
	}

	prefix = build_prefix(raw_height_small_varying, 100000);
	if (!prefix) return 56;
	result = verify_state(&s, prefix, 100000, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 60 + result;
	}

	if (!forma_recycler_scroll_to(s.recycler, 99999)) return 70;
	forma_window_render(s.window);
	if (fabs((double)scroll->offset.y - (total_100k - (double)WINDOW_H)) > 2.0) return 71;
	result = verify_state(&s, prefix, 100000, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 72 + result;
	}
	Tracked *very_last = track_bound(99999);
	if (!very_last) {
		free(prefix);
		return 80;
	}

	/* обратный прыжок в начало */
	if (!forma_recycler_scroll_to(s.recycler, 0)) return 81;
	forma_window_render(s.window);
	if (!forma_test_near(scroll->offset.y, 0.0f)) {
		free(prefix);
		return 82;
	}
	result = verify_state(&s, prefix, 100000, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 90 + result;

	Census census = recycler_census(s.window, s.recycler);
	/* физика ограничена видимой областью + pool по умолчанию 200 */
	if (census.physical > 200 + 40) return 83;

	scene_destroy(&s);
	return 0;
}

/* ---------- 4b. R05: высоты строк при офсетах порядка 2^28 ---------- */

static float height_24(uint64_t index, void *userdata) {
	(void)index;
	(void)userdata;
	g_height_calls++;
	return 24.0f;
}

/* 24px-строки: prefix > 2^28 требует ~11.2M записей (float-шаг там 32px).
 * Дефект: раздельные (float)-преобразования top/bottom давали нулевые
 * либо искажённые высоты; исправно - высота вычитается в double и
 * остаётся ровно 24. */
static int test_large_offset_height_precision(void) {
	Scene s;
	if (!scene_init(&s, "recycler large offset")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_24
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;

	const uint64_t count = 11258999;
	if (!forma_recycler_set_count(s.recycler, count)) return 4;
	render_warmup(&s);

	/* prefix(idx) = 268960928 > 2^28: соседние 24px-границы скругляются
	 * в float вместе (32px-шаг). */
	const uint64_t idx = 11223372;
	if (!forma_recycler_scroll_to(s.recycler, idx)) return 5;
	forma_window_render(s.window);

	Tracked *t = track_bound(idx);
	if (!t) return 6;
	if (t->root->dimensions.height.mode != FORMA_SIZE_FIXED ||
		t->root->dimensions.height.value != 24.0f) return 7;

	/* Повторный кадр через reposition-путь (refresh после префикса). */
	forma_window_render(s.window);
	t = track_bound(idx);
	if (!t || t->root->dimensions.height.mode != FORMA_SIZE_FIXED ||
		t->root->dimensions.height.value != 24.0f) return 8;

	/* Позиция в viewport: строка видима (bounds в пределах окна). */
	FormaRect bounds;
	if (!forma_widget_get_bounds(t->root, &bounds) ||
		bounds.y > WINDOW_H || bounds.y + bounds.height < 0.0f) return 9;

	scene_destroy(&s);
	return 0;
}

/* ---------- 5. быстрая прокрутка: reuse, без создания на каждый прыжок ---------- */

static int test_fast_scroll_reuse(void) {
	Scene s;
	if (!scene_init(&s, "recycler fast scroll")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 5;
	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 6;

	static const float jumps[] = {0.0f, 3000.0f, 0.0f, 5400.0f, 1200.0f};
	int result = 0;
	for (size_t i = 0; i < sizeof(jumps) / sizeof(jumps[0]); i++) {
		scroll->offset.y = jumps[i];
		forma_window_render(s.window);
		result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
		if (result) {
			result = 100 + 10 * (int)i + result;
			break;
		}
	}
	if (!result) {
		/* pool покрывает все прыжки: создания только на первом кадре и
		 * втором диапазоне (13 + 3), дальше переиспользование */
		if (g_create_calls_a != 16) result = 200;
	}
	free(prefix);
	if (result) return result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 6. два шаблона: переиспользование по template_id ---------- */

static int test_template_reuse(void) {
	Scene s;
	if (!scene_init(&s, "recycler templates")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform,
		.template_fn = template_parity
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 50)) return 4;

	render_warmup(&s);

	double *prefix = build_prefix(raw_height_uniform, 50);
	if (!prefix) return 5;
	int result = verify_state(&s, prefix, 50, 0.25 * (double)WINDOW_H, 1);
	if (result) {
		free(prefix);
		return 20 + result;
	}

	/* начальный кадр: [0,13) -> 7 четных (A), 6 нечетных (B) */
	if (g_create_calls_a != 7 || g_create_calls_b != 6) {
		free(prefix);
		return 40;
	}

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) {
		free(prefix);
		return 41;
	}
	scroll->offset.y = 1500.0f;
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 50, 0.25 * (double)WINDOW_H, 1);
	if (result) {
		free(prefix);
		return 50 + result;
	}

	scroll->offset.y = 0.0f;
	forma_window_render(s.window);
	result = verify_state(&s, prefix, 50, 0.25 * (double)WINDOW_H, 1);
	free(prefix);
	if (result) return 70 + result;

	/* создания ограничены: pool обслуживает возвраты */
	Census census = recycler_census(s.window, s.recycler);
	if (census.physical > 40) return 80;
	if (g_create_calls_a > 16 || g_create_calls_b > 16) return 81;

	scene_destroy(&s);
	return 0;
}

/* ---------- 7. insert/removed/changed ---------- */

static int test_insert_remove(void) {
	Scene s;
	if (!scene_init(&s, "recycler insert remove")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 20)) return 4;

	render_warmup(&s);
	/* [0,13) привязаны */
	if (g_bind_calls != 13 || g_unbind_calls != 0) return 5;

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 6;

	/* вставка в середину видимого диапазона: 11 экземпляров (2..12)
	 * перепривязываются вверх, index 2 добирается из pool на кадре */
	long bind_before = g_bind_calls;
	long unbind_before = g_unbind_calls;
	if (!forma_recycler_notify_inserted(s.recycler, 2, 1)) return 7;
	if (g_unbind_calls - unbind_before != 11) return 8;
	if (g_bind_calls - bind_before != 11) return 9;
	if (forma_recycler_get_count(s.recycler) != 21) return 10;

	forma_window_render(s.window);
	if (g_bind_calls - bind_before != 12) return 11;

	double *prefix = build_prefix(raw_height_uniform, 21);
	if (!prefix) return 12;
	int result = verify_state(&s, prefix, 21, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 30 + result;
	}
	if (!forma_test_near(scroll->scroll_max.y, 21.0f * 60.0f - WINDOW_H)) {
		free(prefix);
		return 40;
	}
	Tracked *at_two = track_bound(2);
	if (!at_two) {
		free(prefix);
		return 41;
	}
	FormaButtonConfig config;
	if (!forma_button_get(at_two->root, &config) || !config.text.value || strcmp(config.text.value, "t1#2") != 0) {
		free(prefix);
		return 42;
	}
	free(prefix);

	/* удаление из видимого диапазона */
	bind_before = g_bind_calls;
	unbind_before = g_unbind_calls;
	if (!forma_recycler_notify_removed(s.recycler, 2, 1)) return 43;
	if (g_unbind_calls - unbind_before != 11) return 44;
	if (g_bind_calls - bind_before != 10) return 45;

	forma_window_render(s.window);
	if (g_bind_calls - bind_before != 11) return 46;

	prefix = build_prefix(raw_height_uniform, 20);
	if (!prefix) return 47;
	result = verify_state(&s, prefix, 20, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 50 + result;
	}
	free(prefix);

	/* вставка за пределами видимого диапазона: без rebind видимых */
	bind_before = g_bind_calls;
	unbind_before = g_unbind_calls;
	if (!forma_recycler_notify_inserted(s.recycler, 20, 5)) return 60;
	if (g_bind_calls != bind_before || g_unbind_calls != unbind_before) return 61;
	forma_window_render(s.window);
	if (g_bind_calls != bind_before) return 62;
	if (!forma_test_near(scroll->scroll_max.y, 25.0f * 60.0f - WINDOW_H)) return 63;

	/* удаление за пределами видимого диапазона */
	if (!forma_recycler_notify_removed(s.recycler, 22, 3)) return 64;
	forma_window_render(s.window);
	if (!forma_test_near(scroll->scroll_max.y, 22.0f * 60.0f - WINDOW_H)) return 65;

	/* changed: перепривязка видимого диапазона (unbind+bind) */
	bind_before = g_bind_calls;
	unbind_before = g_unbind_calls;
	if (!forma_recycler_notify_changed(s.recycler, 1, 3)) return 66;
	/* экземпляры 1,2,3 перепривязаны in place */
	if (g_unbind_calls - unbind_before != 3 || g_bind_calls - bind_before != 3) return 67;
	forma_window_render(s.window);
	result = 0;

	prefix = build_prefix(raw_height_uniform, 22);
	if (!prefix) return 68;
	result = verify_state(&s, prefix, 22, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 70 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 8. лимит экземпляров ---------- */

static int test_instance_limit(void) {
	Scene s;
	if (!scene_init(&s, "recycler instance limit")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform,
		.max_instances = forma_count(8)
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	/* мягкий предел: necessity выше лимита; offset 0 -> [0,750) = 13 записей */
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 13 || census.physical != 13) {
		fprintf(stderr, "limit: attached=%d physical=%d expected 13\n", census.attached, census.physical);
		return 5;
	}

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 6;
	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 7;
	int result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 10 + result;
	}

	/* прыжки: pool усекается до 8; размер диапазона зависит от offset */
	static const float jumps[] = {3000.0f, 0.0f, 4200.0f, 600.0f};
	static const int expected_attached[] = {16, 13, 16, 16};
	for (size_t i = 0; i < sizeof(jumps) / sizeof(jumps[0]); i++) {
		scroll->offset.y = jumps[i];
		forma_window_render(s.window);
		result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
		if (result) {
			free(prefix);
			return 20 + 10 * (int)i + result;
		}
		census = recycler_census(s.window, s.recycler);
		if (census.attached != expected_attached[i]) {
			free(prefix);
			return 30 + (int)i;
		}
		if (census.physical - census.attached > 8) {
			free(prefix);
			return 40 + (int)i;
		}
	}

	/* усечение pool: сокращение count оставляет pool > лимита -> trim */
	if (!forma_recycler_set_count(s.recycler, 5)) {
		free(prefix);
		return 50;
	}
	forma_window_render(s.window);
	forma_window_render(s.window); /* сброс scrollbar-флагов прошлого кадра */
	census = recycler_census(s.window, s.recycler);
	if (census.attached != 5) {
		free(prefix);
		return 51;
	}
	if (census.physical - census.attached > 8) {
		free(prefix);
		return 52;
	}
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	/* count уже 5: verify по 100 некорректен, проверяем по 5 */
	double *prefix5 = build_prefix(raw_height_uniform, 5);
	if (!prefix5) {
		free(prefix);
		return 53;
	}
	result = verify_state(&s, prefix5, 5, 0.25 * (double)WINDOW_H, 0);
	free(prefix5);
	free(prefix);
	if (result) return 60 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 9. очистка подписок и focus при rebind ---------- */

static int test_subscription_cleanup(void) {
	Scene s;
	if (!scene_init(&s, "recycler subscriptions")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;

	/* шаблон A с подпиской в bind */
	FormaRecyclerTemplate a = {
		.template_id = TID_A, .create = tpl_create, .bind = tpl_sub_bind,
		.unbind = tpl_unbind, .userdata = (void *)(uintptr_t)TID_A
	};
	if (!forma_recycler_add_template(s.recycler, &a)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	Tracked *first = track_bound(0);
	if (!first) return 5;
	if (first->root->subscription_count != 1) return 6;
	Tracked *last = track_bound(12);
	if (!last || last->root->subscription_count != 1) return 7;

	/* focus на экземпляре, затем увод списка: focus очищается */
	if (!forma_widget_set_focus(first->root)) return 8;
	if (!forma_focus_is_focused(s.window, forma_object_id(&first->root->object))) return 9;

	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) return 10;
	scroll->offset.y = 3000.0f;
	forma_window_render(s.window);

	/* Старые подписки не доживают: корни переиспользованы диапазоном [47,63),
	 * у каждого ровно одна новая подписка; фокус снят при unbind. */
	if (first->root->subscription_count != 1) return 11;
	if (forma_focus_is_focused(s.window, forma_object_id(&first->root->object))) return 12;
	/* unbind вызвался с исходными индексами 0..12 */
	if (g_unbind_index_count != 13) return 13;
	for (size_t i = 0; i < 13; i++) {
		bool seen = false;
		for (size_t j = 0; j < g_unbind_index_count; j++)
			if (g_unbind_indices[j] == i) seen = true;
		if (!seen) return 14;
	}
	int hygiene = check_pool_hygiene();
	if (hygiene) return 60 + hygiene;

	/* возврат: диапазон сжимается до 13, лишние корни уходят в pool без подписок */
	scroll->offset.y = 0.0f;
	forma_window_render(s.window);
	first = track_bound(0);
	if (!first || first->root->subscription_count != 1) return 15;
	hygiene = check_pool_hygiene();
	if (hygiene) return 70 + hygiene;

	/* событие доходит до перепривязанного экземпляра */
	SDL_Event motion;
	SDL_zero(motion);
	motion.type = SDL_EVENT_MOUSE_MOTION;
	motion.motion.x = 400.0f;
	motion.motion.y = 30.0f;
	SDL_PushEvent(&motion);
	forma_window_render(s.window);
	if (g_enter_events == 0) return 16;

	scene_destroy(&s);
	return 0;
}

/* ---------- 10. scroll_to ---------- */

static int test_scroll_to(void) {
	Scene s;
	if (!scene_init(&s, "recycler scroll to")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	forma_window_render(s.window);

	/* запись 50 у верхней границы: offset = prefix[50] = 3000 */
	if (!forma_recycler_scroll_to(s.recycler, 50)) return 5;
	forma_window_render(s.window);
	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll || !forma_test_near(scroll->offset.y, 3000.0f)) return 6;

	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 7;
	int result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	if (result) {
		free(prefix);
		return 10 + result;
	}
	Tracked *fifty = track_bound(50);
	if (!fifty) {
		free(prefix);
		return 20;
	}
	FormaRect rect;
	if (!forma_widget_get_bounds(fifty->root, &rect) || !forma_test_near(rect.y, 0.0f)) {
		free(prefix);
		return 21;
	}

	/* кламп за концом: index == count -> низ списка */
	if (!forma_recycler_scroll_to(s.recycler, 100)) {
		free(prefix);
		return 22;
	}
	forma_window_render(s.window);
	if (!forma_test_near(scroll->offset.y, 5400.0f)) {
		free(prefix);
		return 23;
	}
	result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 30 + result;

	scene_destroy(&s);

	/* pending до присоединения к дереву: применяется при первом traversal */
	if (!scene_init(&s, "recycler scroll to pending")) return 40;
	s.recycler = forma_recycler_create(s.window, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	});
	if (!s.recycler) return 41;
	if (!add_standard_templates(s.recycler)) return 42;
	if (!forma_recycler_set_count(s.recycler, 100)) return 43;
	if (!forma_recycler_scroll_to(s.recycler, 10)) return 44;
	if (!forma_widget_add(s.root, s.recycler)) return 45;
	g_scene = s;
	forma_window_render(s.window);
	scroll = recycler_scroll(&s);
	if (!scroll || !forma_test_near(scroll->offset.y, 600.0f)) return 46;

	scene_destroy(&s);
	return 0;
}

/* ---------- 11. resize окна ---------- */

static int test_window_resize(void) {
	Scene s;
	if (!scene_init(&s, "recycler resize")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	forma_window_render(s.window);

	int window_count = 0;
	SDL_Window **windows = SDL_GetWindows(&window_count);
	/* SDL выделяет массив на каждый вызов: забираем хендл и освобождаем до
	 * ранних выходов (return 5/6/7/8/20+result). */
	SDL_Window *sdl_win = (window_count >= 1) ? windows[0] : NULL;
	SDL_free(windows);
	if (!sdl_win) return 5;

	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 6;

	/* сжатие: vh 300, overscan 75 */
	SDL_SetWindowSize(sdl_win, 800, 300);
	forma_window_render(s.window);
	FormaScrollState *scroll = recycler_scroll(&s);
	if (!scroll) {
		free(prefix);
		return 7;
	}
	if (!forma_test_near(scroll->viewport.y, 300.0f) ||
		!forma_test_near(scroll->scroll_max.y, 6000.0f - 300.0f)) {
		free(prefix);
		return 8;
	}
	int result = verify_state(&s, prefix, 100, 0.25 * 300.0, 0);
	if (result) {
		free(prefix);
		return 20 + result;
	}

	/* рост: vh 900 */
	SDL_SetWindowSize(sdl_win, 800, 900);
	forma_window_render(s.window);
	if (!forma_test_near(scroll->viewport.y, 900.0f) ||
		!forma_test_near(scroll->scroll_max.y, 6000.0f - 900.0f)) {
		free(prefix);
		return 9;
	}
	result = verify_state(&s, prefix, 100, 0.25 * 900.0, 0);
	free(prefix);
	if (result) return 40 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 12. уничтожение ---------- */

static int test_destroy_lifecycle(void) {
	Scene s;
	if (!scene_init(&s, "recycler destroy")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	forma_window_render(s.window);
	if (g_bind_calls == 0) return 5;

	/* unbind при destroy НЕ вызывается (контракт forma_recycler_destroy) */
	long unbind_before = g_unbind_calls;
	if (!forma_recycler_destroy(s.recycler)) return 6;
	if (g_unbind_calls != unbind_before) return 7;

	forma_window_render(s.window);
	scene_destroy(&s);

	/* unattached recycler уничтожается без traversal */
	if (!scene_init(&s, "recycler destroy unattached")) return 10;
	s.recycler = forma_recycler_create(s.window, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	});
	if (!s.recycler) return 11;
	if (!forma_recycler_destroy(s.recycler)) return 12;
	scene_destroy(&s);

	/* recycler как root окна */
	if (!scene_init(&s, "recycler destroy root")) return 20;
	s.recycler = forma_recycler_create(s.window, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	});
	if (!s.recycler || !add_standard_templates(s.recycler)) return 21;
	if (!forma_window_set_root(s.window, s.recycler)) return 22;
	g_scene = s;
	if (!forma_recycler_set_count(s.recycler, 50)) return 23;
	forma_window_render(s.window);
	if (g_bind_calls == 0) return 24;
	if (!forma_recycler_destroy(s.recycler)) return 25;
	forma_window_render(s.window);
	scene_destroy(&s);
	return 0;
}

/* ---------- 13. пользователь удалил экземпляр ---------- */

static int test_user_delete_instance(void) {
	Scene s;
	if (!scene_init(&s, "recycler user delete")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	forma_window_render(s.window);

	Tracked *victim = track_bound(3);
	if (!victim) return 5;
	long create_before = g_create_calls_a;
	if (!forma_widget_delete(victim->root)) return 6;
	victim->index = UNBOUND;

	forma_window_render(s.window);

	/* запись 3 восстановлена новым экземпляром */
	if (g_create_calls_a != create_before + 1) return 7;
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 13) return 8;

	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 9;
	int result = verify_state(&s, prefix, 100, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 20 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 14. overscan ---------- */

static int test_overscan(void) {
	Scene s;
	if (!scene_init(&s, "recycler overscan")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform,
		.overscan = forma_metric(0.0f)
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 100)) return 4;

	render_warmup(&s);

	/* overscan 0: ровно видимая область 600/60 = 10 записей */
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 10) return 5;
	double *prefix = build_prefix(raw_height_uniform, 100);
	if (!prefix) return 6;
	int result = verify_state(&s, prefix, 100, 0.0, 0);
	if (result) {
		free(prefix);
		return 10 + result;
	}

	/* overscan 500: диапазон расширяется вниз на 500 */
	if (!forma_recycler_set(s.recycler, &(FormaRecyclerConfig){.overscan = forma_metric(500.0f)})) {
		free(prefix);
		return 20;
	}
	forma_window_render(s.window);
	/* [0, 1100) -> 19 записей */
	census = recycler_census(s.window, s.recycler);
	if (census.attached != 19) {
		free(prefix);
		return 21;
	}
	result = verify_state(&s, prefix, 100, 500.0, 0);
	free(prefix);
	if (result) return 30 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 15. S02: unbind-колбэк удаляет корень экземпляра ---------- */

static bool g_unbind_deletes;

static void tpl_unbind_delete(FormaWidget *item, uint64_t index, void *userdata) {
	tpl_unbind(item, index, userdata);
	if (g_unbind_deletes) {
		/* Только первый unbind удаляет корень: остальная итерация проходит
		 * по живым записям (drop + rebind в одной операции). */
		g_unbind_deletes = false;
		(void)forma_widget_delete(item);
	}
}

static int test_unbind_deletes_root(void) {
	Scene s;
	if (!scene_init(&s, "recycler unbind delete")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;

	FormaRecyclerTemplate a = {
		.template_id = TID_A, .create = tpl_create, .bind = tpl_bind,
		.unbind = tpl_unbind_delete, .userdata = (void *)(uintptr_t)TID_A
	};
	if (!forma_recycler_add_template(s.recycler, &a)) return 3;
	if (!forma_recycler_set_count(s.recycler, 20)) return 4;

	render_warmup(&s);
	if (g_bind_calls != 13) return 5;

	/* Первый unbind удаляет свой корень (pending-delete до commit): операция
	 * обязана завершиться, мёртвая запись покинуть пул, остальные 12
	 * перепривязаться без разыменования протухшего указателя. */
	g_unbind_deletes = true;
	long unbind_before = g_unbind_calls;
	long bind_before = g_bind_calls;
	if (!forma_recycler_notify_inserted(s.recycler, 0, 1)) return 6;
	if (g_unbind_calls - unbind_before != 13) return 7;
	if (g_bind_calls - bind_before != 12) return 8;

	forma_window_render(&*s.window);
	/* commit освободил удалённый корень; его слот переехал на индекс 1, так
	 * что sync перевоссоздаёт записи 0 и 1 (+2 привязки к 12 rebind). */
	if (g_bind_calls - bind_before != 14) return 10;
	if (g_unbind_deletes) g_unbind_deletes = false;

	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 13) return 11;

	double *prefix = build_prefix(raw_height_uniform, 21);
	if (!prefix) return 12;
	int result = verify_state(&s, prefix, 21, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 20 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 16. S03: реентерабельные мутации отклоняются ---------- */

static FormaWidget *g_reentry_recycler;
static int g_reentry_violation;

static void tpl_bind_reentry(FormaWidget *item, uint64_t index, void *userdata) {
	tpl_bind(item, index, userdata);
	if (index == 0 && g_reentry_recycler && !g_reentry_violation) {
		/* Все мутации из bind-колбэка (внутри внешней области мутации)
		 * обязаны получить отказ. */
		if (forma_recycler_set_count(g_reentry_recycler, 5)) g_reentry_violation = 1;
		if (forma_recycler_notify_inserted(g_reentry_recycler, 0, 1)) g_reentry_violation = 2;
		if (forma_recycler_notify_removed(g_reentry_recycler, 0, 1)) g_reentry_violation = 3;
		if (forma_recycler_notify_changed(g_reentry_recycler, 0, 1)) g_reentry_violation = 4;
		if (forma_recycler_refresh(g_reentry_recycler)) g_reentry_violation = 5;
		FormaRecyclerTemplate extra = {
			.template_id = 99u, .create = tpl_create, .bind = tpl_bind
		};
		if (forma_recycler_add_template(g_reentry_recycler, &extra)) g_reentry_violation = 6;
	}
}

static int test_reentrant_mutation_rejected(void) {
	Scene s;
	if (!scene_init(&s, "recycler reentry")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;

	FormaRecyclerTemplate a = {
		.template_id = TID_A, .create = tpl_create, .bind = tpl_bind_reentry,
		.unbind = tpl_unbind, .userdata = (void *)(uintptr_t)TID_A
	};
	if (!forma_recycler_add_template(s.recycler, &a)) return 3;

	g_reentry_recycler = s.recycler;
	if (!forma_recycler_set_count(s.recycler, 20)) return 4;
	if (g_reentry_violation) { g_reentry_recycler = NULL; return 5; }

	render_warmup(&s);
	if (g_reentry_violation) { g_reentry_recycler = NULL; return 6; }
	if (g_bind_calls != 13) { g_reentry_recycler = NULL; return 7; }

	/* состояние не искажено попытками count=5: verify по 20 */
	double *prefix = build_prefix(raw_height_uniform, 20);
	if (!prefix) { g_reentry_recycler = NULL; return 8; }
	int result = verify_state(&s, prefix, 20, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	g_reentry_recycler = NULL;
	if (result) return 20 + result;

	scene_destroy(&s);
	return 0;
}

/* ---------- 17. S05: неудача attach не удерживает созданный виджет ---------- */

static long g_tree_alloc_calls;
static long g_tree_alloc_fail_at;   /* 0 — хук не активен */

static void *tree_alloc_fail_at(void *ptr, size_t size) {
	if (g_tree_alloc_fail_at && ++g_tree_alloc_calls == g_tree_alloc_fail_at) return NULL;
	return realloc(ptr, size);
}

static int test_attach_failure_discards(void) {
	Scene s;
	if (!scene_init(&s, "recycler attach fail")) return 1;
	if (!scene_add_recycler(&s, &(FormaRecyclerConfig){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = height_uniform
	})) return 2;
	if (!add_standard_templates(s.recycler)) return 3;
	if (!forma_recycler_set_count(s.recycler, 20)) return 4;

	/* Ёмкость дерева 8: attach узла 9 (пятый экземпляр) вызывает рост 8->16 —
	 * первая alloc-точка кадра. Отказ там должен discard'нуть корень этого
	 * экземпляра (S05: forma_widget_destroy отказывает во время render-фазы,
	 * cleanup идёт через discard_unattached); повторная попытка роста на
	 * следующем attach успешна, остальные 12 экземпляров встают на место. */
	forma_tree_alloc_hook = tree_alloc_fail_at;
	g_tree_alloc_calls = 0;
	g_tree_alloc_fail_at = 1;
	forma_window_render(s.window);
	g_tree_alloc_fail_at = 0;
	forma_tree_alloc_hook = NULL;

	/* 12 привязаны; 1 создан, но его attach не удался — корень освобождён,
	 * запись не удержана. */
	Census census = recycler_census(s.window, s.recycler);
	if (census.attached != 12 || census.physical != 12) return 5;
	if (g_create_calls_a != 13) return 6;
	if (g_bind_calls != 12) return 7;

	/* Восстановление: sync перевоссоздаёт недостающую запись. */
	forma_window_render(s.window);
	census = recycler_census(s.window, s.recycler);
	if (census.attached != 13) return 8;
	if (g_create_calls_a != 14) return 9;
	if (g_bind_calls != 13) return 10;

	double *prefix = build_prefix(raw_height_uniform, 20);
	if (!prefix) return 10;
	int result = verify_state(&s, prefix, 20, 0.25 * (double)WINDOW_H, 0);
	free(prefix);
	if (result) return 20 + result;

	scene_destroy(&s);
	return 0;
}

int forma_test_entry_test_recycler(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_zero_and_one_record())) { fprintf(stderr, "test_zero_and_one_record: FAIL %d\n", code); return code; }
	printf("OK zero and one record\n");
	if ((code = test_uniform_100_wheel())) { fprintf(stderr, "test_uniform_100_wheel: FAIL %d\n", code); return code; }
	printf("OK uniform 100 records, prefix math, wheel\n");
	if ((code = test_varying_heights())) { fprintf(stderr, "test_varying_heights: FAIL %d\n", code); return code; }
	printf("OK varying heights, fractional offset, clamp\n");
	if ((code = test_large_counts())) { fprintf(stderr, "test_large_counts: FAIL %d\n", code); return code; }
	printf("OK 10k/100k records, height reads only on rebuild, scroll_to ends\n");
	if ((code = test_large_offset_height_precision())) { fprintf(stderr, "test_large_offset_height_precision: FAIL %d\n", code); return code; }
	printf("OK 24px rows exact heights at 2^28 offsets (R05)\n");
	if ((code = test_fast_scroll_reuse())) { fprintf(stderr, "test_fast_scroll_reuse: FAIL %d\n", code); return code; }
	printf("OK fast scroll: reuse, no gaps, bounded creation\n");
	if ((code = test_template_reuse())) { fprintf(stderr, "test_template_reuse: FAIL %d\n", code); return code; }
	printf("OK two templates reuse by template_id\n");
	if ((code = test_insert_remove())) { fprintf(stderr, "test_insert_remove: FAIL %d\n", code); return code; }
	printf("OK insert/removed/changed: shift rebind, prefix, spacer\n");
	if ((code = test_instance_limit())) { fprintf(stderr, "test_instance_limit: FAIL %d\n", code); return code; }
	printf("OK soft instance limit, necessity override, pool trim\n");
	if ((code = test_subscription_cleanup())) { fprintf(stderr, "test_subscription_cleanup: FAIL %d\n", code); return code; }
	printf("OK subscriptions cleared on unbind, restored on rebind, focus cleared\n");
	if ((code = test_scroll_to())) { fprintf(stderr, "test_scroll_to: FAIL %d\n", code); return code; }
	printf("OK scroll_to clamp and pending before attach\n");
	if ((code = test_window_resize())) { fprintf(stderr, "test_window_resize: FAIL %d\n", code); return code; }
	printf("OK window resize recalculates range\n");
	if ((code = test_destroy_lifecycle())) { fprintf(stderr, "test_destroy_lifecycle: FAIL %d\n", code); return code; }
	printf("OK destroy: attached/unattached/root, unbind not called\n");
	if ((code = test_user_delete_instance())) { fprintf(stderr, "test_user_delete_instance: FAIL %d\n", code); return code; }
	printf("OK user-deleted instance recreated, no dangling\n");
	if ((code = test_overscan())) { fprintf(stderr, "test_overscan: FAIL %d\n", code); return code; }
	printf("OK overscan 0 and 500\n");
	if ((code = test_unbind_deletes_root())) { fprintf(stderr, "test_unbind_deletes_root: FAIL %d\n", code); return code; }
	printf("OK S02: unbind deleting root handled, record dropped, no dangling\n");
	if ((code = test_reentrant_mutation_rejected())) { fprintf(stderr, "test_reentrant_mutation_rejected: FAIL %d\n", code); return code; }
	printf("OK S03: reentrant set_count/notify/refresh/add_template rejected\n");
	if ((code = test_attach_failure_discards())) { fprintf(stderr, "test_attach_failure_discards: FAIL %d\n", code); return code; }
	printf("OK S05: attach failure discards created root, no retained record\n");

	printf("test_recycler: OK\n");
	return 0;
}
