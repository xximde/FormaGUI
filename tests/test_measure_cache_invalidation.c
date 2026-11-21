/* OPT-02: mutator-driven invalidation кэша measure.
 *
 * Контракт:
 *   1. Кэш measure переживает enter-колбэки прохода: рендер глубокого
 *      AUTO-дерева даёт O(depth) измерений (число промахов ~ число
 *      различных ключей), а не O(depth^2), как при прежней blanket-
 *      инвалидации вокруг каждого enter.
 *   2. Мутация измеряемого входа из колбэка прохода видна измерениям
 *      после колбэка в том же кадре: label_set внутри on_click кнопки
 *      меняет высоту label в SIBLING-поддереве, измеряемом позже, уже
 *      в кадре клика.
 *
 * usage: test_measure_cache_invalidation
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_measure_cache_internal.h"
#include "platform/platform.h"

#define DEPTH 96

static int step_failed(int code, const char *what) {
	printf("opt02: step FAILED (%d): %s\n", code, what);
	return code;
}

/* ---- 1. Выживание кэша через enter: O(depth) промахов ---- */

static FormaWidget *build_chain(FormaWindow *window, int depth) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root) return NULL;
	if (!forma_window_set_root(window, root)) return NULL;
	FormaWidget *parent = root;
	for (int i = 0; i < depth; i++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		if (!box || !forma_widget_add(parent, box)) return NULL;
		parent = box;
	}
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = "chain leaf"
	));
	if (!label || !forma_widget_add(parent, label)) return NULL;
	return root;
}

static int test_cache_survives_enter(void) {
	int code = 100;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI opt02 cache survival", .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *root = build_chain(window, DEPTH);
	if (!root) { forma_window_destroy(window); return step_failed(code + 3, "build_chain"); }

	/* Прогрев: первый кадр создаёт atlas/первичный layout. */
	for (int i = 0; i < 2; i++) forma_window_render(window);

	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	forma_window_render(window);
	size_t misses = forma_measure_cache_stats.misses;
	size_t hits = forma_measure_cache_stats.hits;

	/* Ровно один кадр: суммарные промахи ~ 2 ключа на узел (AUTO-высота
	 * constrained + intrinsic unconstrained). Прежняя blanket-политика на
	 * этом дереве давала промах порядка depth^2 (~2*DEPTH^2/2 = 9216).
	 * Граница 4*DEPTH допускает реализационные детали, но исключает
	 * квадратичный возврат. */
	if (misses == 0 || misses > (size_t)4 * DEPTH) {
		printf("opt02 cache: FAIL misses=%zu (hits=%zu, bound=%d)\n",
			misses, hits, 4 * DEPTH);
		goto out;
	}
	printf("opt02 cache: ok misses=%zu hits=%zu (depth=%d, old-policy ~%d)\n",
		misses, hits, DEPTH, DEPTH * (DEPTH - 1));
	code = 0;
out:
	forma_window_destroy(window);
	return code;
}

/* ---- 2. Мутация из колбэка видна измерениям после колбэка ---- */

static FormaWidget *g_target_label;
static const char *g_new_text = "expanded label text after click";

static void forma_test_click_expand(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	if (g_target_label) {
		FormaLabelConfig cfg;
		if (forma_label_get(g_target_label, &cfg)) {
			cfg.text = g_new_text;
			(void)forma_label_set(g_target_label, &cfg);
		}
	}
}

static int test_callback_mutation_visible_same_frame(void) {
	int code = 200;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI opt02 callback mutation", .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = "click", .width = forma_size_fill()
	));
	FormaWidget *sibling = forma_box_create(window, forma_box_config(
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = "short"
	));
	if (!root || !button || !sibling || !label) {
		forma_window_destroy(window);
		return step_failed(code + 3, "create widgets");
	}
	if (!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 4, "set_root");
	}
	if (!forma_widget_add(root, button) || !forma_widget_add(root, sibling) ||
		!forma_widget_add(sibling, label)) {
		forma_window_destroy(window);
		return step_failed(code + 5, "add widgets");
	}
	if (!forma_button_set_on_click(button, forma_test_click_expand, NULL)) {
		forma_window_destroy(window);
		return step_failed(code + 6, "set_on_click");
	}
	g_target_label = label;

	/* Кнопка первой строкой root (FILL-ширина, y 0..~высота строки);
	 * клик гарантированно внутри по (400, 15). */
	for (int i = 0; i < 2; i++) forma_window_render(window);

	/* Парковка nk-позиции мыши вне окна: эмуляция xvfb-окружения CI,
	 * где в окно не приходит ни одного motion-события. */
	SDL_Event park; SDL_zero(park);
	park.type = SDL_EVENT_MOUSE_MOTION;
	park.motion.x = 99000.0f;
	park.motion.y = 99000.0f;
	SDL_PushEvent(&park);
	forma_window_render(window);

	FormaRect before;
	if (!forma_widget_get_bounds(label, &before)) {
		forma_window_destroy(window);
		return step_failed(code + 6, "get_bounds before");
	}

	/* Hover-кадра нет: координаты DOWN синхронизируют mouse.pos в
	 * nk_input_button (позиционный фикс форка), поэтому клик срабатывает
	 * без предшествующего MOTION — регрессионный сценарий CI/xvfb, где
	 * в окно не приходит ни одного движения мыши. */
	SDL_Event down, up;
	SDL_zero(down); SDL_zero(up);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = 1;
	down.button.x = 400.0f;
	down.button.y = 15.0f;
	down.button.down = true;
	down.button.clicks = 1;
	up = down;
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.down = false;
	SDL_PushEvent(&down);
	forma_window_render(window);
	SDL_PushEvent(&up);
	forma_window_render(window);

	FormaRect after;
	if (!forma_widget_get_bounds(label, &after)) {
		forma_window_destroy(window);
		return step_failed(code + 7, "get_bounds after");
	}

	/* Label живёт в sibling-поддереве, которое traversal посещает ПОСЛЕ
	 * кнопки: его AUTO-ширина в кадре клика уже по новому тексту. Оба ключа
	 * (label, unconstrained/constrained) закэшированы до клика спуском из
	 * root children_begin; без mutator-инвалидации ширина осталась бы
	 * прежней. */
	if (after.width <= before.width) {
		printf("opt02 mutation: FAIL width %.3f -> %.3f (expected growth)\n",
			before.width, after.width);
		goto out;
	}

	/* Кадр оседания: layout целиком согласован, ширина не дрейфует. */
	forma_window_render(window);
	FormaRect settled;
	if (!forma_widget_get_bounds(label, &settled)) {
		forma_window_destroy(window);
		return step_failed(code + 8, "get_bounds settled");
	}
	if (settled.width != after.width) {
		printf("opt02 mutation: FAIL settle %.3f != %.3f\n",
			after.width, settled.width);
		goto out;
	}
	printf("opt02 mutation: ok width %.3f -> %.3f\n", before.width, after.width);
	code = 0;
out:
	g_target_label = NULL;
	forma_window_destroy(window);
	return code;
}

int main(void) {
	int fails = 0;
	fails += test_cache_survives_enter();
	fails += test_callback_mutation_visible_same_frame();
	if (fails) {
		printf("test_measure_cache_invalidation: FAILED\n");
		return fails;
	}
	printf("test_measure_cache_invalidation: PASS\n");
	return 0;
}
