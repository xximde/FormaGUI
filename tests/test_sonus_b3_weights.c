#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * SONUS B3: переполнение суммы FILL-весов. children_begin накапливает
 * fill_weight_sum во float: веса 3e38f+3e38f (конечные, положительные,
 * легальны через forma_widget_set_weight) дают inf; fill_main_size =
 * remaining/inf = 0, fill_residual = NaN, все FILL-children получают 0.
 * Веса 1e-45f дают уровень 3e47 = inf во float -> children получают
 * FLT_MAX. Регрессия: конечные положительные размеры, сумма = доступному
 * пространству, доминирование крупного веса.
 */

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

/* Вертикальный корень FILL×FILL (600px высоты) с двумя FILL-children
 * заданных весов; optional max_height обеих детей. Возвращает детей через
 * out-параметры. */
static int forma_test_two_fill(FormaWindow *window, float w1, float w2, float max_h,
	FormaWidget **root_out, FormaWidget **child1, FormaWidget **child2) {
	*root_out = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	*child1 = forma_label_create(window, forma_label_config(
		.text = "a", .width = forma_size_fill(), .height = forma_size_fill(),
		.max_height = max_h > 0.0f ? forma_metric(max_h) : (FormaMetric){0},
		.padding_x = forma_metric(0.0f), .padding_y = forma_metric(0.0f)
	));
	*child2 = forma_label_create(window, forma_label_config(
		.text = "b", .width = forma_size_fill(), .height = forma_size_fill(),
		.max_height = max_h > 0.0f ? forma_metric(max_h) : (FormaMetric){0},
		.padding_x = forma_metric(0.0f), .padding_y = forma_metric(0.0f)
	));
	if (!*root_out || !*child1 || !*child2 || !forma_window_set_root(window, *root_out) ||
		!forma_widget_add(*root_out, *child1) || !forma_widget_add(*root_out, *child2)) return 1;
	forma_widget_set_weight(*child1, w1);
	forma_widget_set_weight(*child2, w2);
	return 0;
}

static int forma_test_heights(FormaWidget *child1, FormaWidget *child2, float *h1, float *h2) {
	FormaRect r1, r2;
	if (!forma_widget_get_bounds(child1, &r1) || !forma_widget_get_bounds(child2, &r2)) return 1;
	*h1 = r1.height;
	*h2 = r2.height;
	/* NaN проваливает любое сравнение — проверяем конечность явно. */
	if (!isfinite(*h1) || !isfinite(*h2) || *h1 < 0.0f || *h2 < 0.0f) return 2;
	return 0;
}

static int test_equal_huge_weights(void) {
	FormaWindow *window = forma_test_window("B3 huge weights");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 3.0e38f, 3.0e38f, 0.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	if (result == 0 && !(fabsf(h1 - 300.0f) <= 1.0f && fabsf(h2 - 300.0f) <= 1.0f &&
		fabsf(h1 + h2 - 600.0f) <= 1.0f)) {
		fprintf(stderr, "huge weights: h1=%.4g h2=%.4g, expected ~300/~300\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

static int test_equal_tiny_weights(void) {
	FormaWindow *window = forma_test_window("B3 tiny weights");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 1.0e-45f, 1.0e-45f, 0.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	if (result == 0 && !(fabsf(h1 - 300.0f) <= 1.0f && fabsf(h2 - 300.0f) <= 1.0f)) {
		fprintf(stderr, "tiny weights: h1=%.4g h2=%.4g, expected ~300/~300\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

static int test_mixed_extreme_weights(void) {
	FormaWindow *window = forma_test_window("B3 mixed weights");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 3.0e38f, 1.0f, 0.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	/* Тяжёлый вес забирает всё пространство; лёгкий получает ~0, но конечен. */
	if (result == 0 && !(h1 > 590.0f && h2 <= 10.0f && h1 + h2 <= 601.0f)) {
		fprintf(stderr, "mixed weights: h1=%.4g h2=%.4g, expected ~600/~0\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

/* Ограничения min/max: MAX_CAP не должен измениться от фикса весов. */
static int test_capped_weights(void) {
	FormaWindow *window = forma_test_window("B3 capped weights");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 3.0e38f, 3.0e38f, 200.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	if (result == 0 && !(fabsf(h1 - 200.0f) <= 1.0f && fabsf(h2 - 200.0f) <= 1.0f)) {
		fprintf(stderr, "capped weights: h1=%.4g h2=%.4g, expected 200/200\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

int main(void) {
	int failures = 0;
	int result;

	if ((result = test_equal_huge_weights()) != 0) { fprintf(stderr, "FAIL test_equal_huge_weights (%d)\n", result); failures++; }
	if ((result = test_equal_tiny_weights()) != 0) { fprintf(stderr, "FAIL test_equal_tiny_weights (%d)\n", result); failures++; }
	if ((result = test_mixed_extreme_weights()) != 0) { fprintf(stderr, "FAIL test_mixed_extreme_weights (%d)\n", result); failures++; }
	if ((result = test_capped_weights()) != 0) { fprintf(stderr, "FAIL test_capped_weights (%d)\n", result); failures++; }

	if (failures == 0) printf("test_sonus_b3_weights: PASS\n");
	return failures == 0 ? 0 : 1;
}
