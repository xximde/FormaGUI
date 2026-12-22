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
 * LAY-41: точность усилена — uncapped/MAX_CAP ветки проверяются до 0.01px с
 * законом сохранения суммы; добавлены дробные веса, weight+MIN_FLOOR на
 * границе, мёртвость веса в поперечной оси и инвалидация measure-кэша после
 * set_weight (LAY-04-шов). Допуск сохранён только переполненной ветке.
 */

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

/* Вертикальный корень FILL×FILL (600px высоты) с двумя FILL-children
 * заданных весов; optional max_height обеих детей. Возвращает детей через
 * out-параметры. */
static int forma_test_two_fill(FormaWindow *window, float w1, float w2, float max_h,
	FormaWidget **root_out, FormaWidget **child1, FormaWidget **child2) {
	*root_out = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	*child1 = forma_label_create(window, forma_label_config(
		.text = forma_string("a"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.constraints.max_height = max_h > 0.0f ? forma_metric(max_h) : (FormaMetric){0},
		.padding = forma_padding_xy(0.0f, 0.0f)));
	*child2 = forma_label_create(window, forma_label_config(
		.text = forma_string("b"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.constraints.max_height = max_h > 0.0f ? forma_metric(max_h) : (FormaMetric){0},
		.padding = forma_padding_xy(0.0f, 0.0f)));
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
	if (result == 0 && !(fabsf(h1 - 300.0f) <= 0.01f && fabsf(h2 - 300.0f) <= 0.01f &&
		fabsf(h1 + h2 - 600.0f) <= 0.01f)) {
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
	if (result == 0 && !(fabsf(h1 - 300.0f) <= 0.01f && fabsf(h2 - 300.0f) <= 0.01f &&
		fabsf(h1 + h2 - 600.0f) <= 0.01f)) {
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
	if (result == 0 && !(fabsf(h1 - 200.0f) <= 0.01f && fabsf(h2 - 200.0f) <= 0.01f)) {
		fprintf(stderr, "capped weights: h1=%.4g h2=%.4g, expected 200/200\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

/* LAY-41: дробные веса 0.3/0.7 — level без констрейнтов точен до float-ulp;
 * закон сохранения: сумма детей = доступное пространство точно. */
static int test_fractional_weights(void) {
	FormaWindow *window = forma_test_window("B3 fractional weights");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 0.3f, 0.7f, 0.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	if (result == 0 && !(fabsf(h1 - 180.0f) <= 0.01f && fabsf(h2 - 420.0f) <= 0.01f &&
		fabsf(h1 + h2 - 600.0f) <= 0.01f)) {
		fprintf(stderr, "fractional weights: h1=%.6g h2=%.6g, expected 180/420, sum 600\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

/* LAY-41: вес + min на границе — floor побеждает вес, остаток второму
 * ребёнку точно (MAX_CAP/MIN_FLOOR ветки заявленны точными). */
static int test_weight_min_floor(void) {
	FormaWindow *window = forma_test_window("B3 weight floor");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *child1 = forma_label_create(window, forma_label_config(
		.text = forma_string("a"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.constraints.min_height = forma_metric(100.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	FormaWidget *child2 = forma_label_create(window, forma_label_config(
		.text = forma_string("b"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!root || !child1 || !child2 || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, child1) || !forma_widget_add(root, child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_widget_set_weight(child1, 0.1f);
	forma_widget_set_weight(child2, 0.9f);
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	/* Наивный level: 60/540; floor 100 съедает ровно 40 из второго. */
	if (result == 0 && !(fabsf(h1 - 100.0f) <= 0.01f && fabsf(h2 - 500.0f) <= 0.01f &&
		fabsf(h1 + h2 - 600.0f) <= 0.01f)) {
		fprintf(stderr, "weight floor: h1=%.6g h2=%.6g, expected 100/500\n", h1, h2);
		result = 3;
	}
	forma_window_destroy(window);
	return result;
}

/* LAY-41: weight в поперечной оси мёртв (forma_box.c: cross решается
 * resolve_axis без веса). Закрепляем как намеренное: фиксированные высоты
 * не масштабируются весами horizontal-контейнера. */
static int test_weight_dead_on_cross_axis(void) {
	FormaWindow *window = forma_test_window("B3 cross-axis weight");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	FormaWidget *child1 = forma_label_create(window, forma_label_config(
		.text = forma_string("a"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	FormaWidget *child2 = forma_label_create(window, forma_label_config(
		.text = forma_string("b"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!child1 || !child2 || !forma_widget_add(root, child1) || !forma_widget_add(root, child2)) {
		forma_window_destroy(window); return 3;
	}
	forma_widget_set_weight(child1, 1.0f);
	forma_widget_set_weight(child2, 3.0f);
	forma_window_render(window);
	FormaRect r1, r2;
	if (!forma_widget_get_bounds(child1, &r1) || !forma_widget_get_bounds(child2, &r2)) {
		forma_window_destroy(window); return 4;
	}
	/* Cross (высота) — фикс, вес не трогает; main (ширина) — вес живой. */
	if (!(fabsf(r1.height - 40.0f) <= 0.01f && fabsf(r2.height - 40.0f) <= 0.01f &&
		fabsf(r1.width - 200.0f) <= 0.01f && fabsf(r2.width - 600.0f) <= 0.01f &&
		fabsf(r1.width + r2.width - 800.0f) <= 0.01f)) {
		fprintf(stderr, "cross-axis: h1=%.6g h2=%.6g w1=%.6g w2=%.6g, expected 40/40 200/600\n",
			r1.height, r2.height, r1.width, r2.width);
		forma_window_destroy(window); return 5;
	}
	forma_window_destroy(window);
	return 0;
}

/* LAY-41 (LAY-04-шов): set_weight между кадрами обязан инвалидировать
 * measure-кэш — второй кадр перераспределяет пространство. */
static int test_set_weight_invalidates_cache(void) {
	FormaWindow *window = forma_test_window("B3 weight cache");
	if (!window) return 1;
	FormaWidget *root, *child1, *child2;
	if (forma_test_two_fill(window, 1.0f, 1.0f, 0.0f, &root, &child1, &child2)) {
		forma_window_destroy(window); return 2;
	}
	forma_window_render(window);
	float h1, h2;
	int result = forma_test_heights(child1, child2, &h1, &h2);
	if (result != 0) { forma_window_destroy(window); return result; }
	if (!(fabsf(h1 - 300.0f) <= 0.01f && fabsf(h2 - 300.0f) <= 0.01f)) {
		forma_window_destroy(window); return 3;
	}
	if (!forma_widget_set_weight(child1, 3.0f)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);
	result = forma_test_heights(child1, child2, &h1, &h2);
	/* Кэш не протух — классическая красная ветка LAY-04. */
	if (result == 0 && !(fabsf(h1 - 450.0f) <= 0.01f && fabsf(h2 - 150.0f) <= 0.01f &&
		fabsf(h1 + h2 - 600.0f) <= 0.01f)) {
		fprintf(stderr, "weight cache: h1=%.6g h2=%.6g after set_weight(3), expected 450/150\n", h1, h2);
		result = 5;
	}
	forma_window_destroy(window);
	return result;
}

int forma_test_entry_test_sonus_b3_weights(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int result;

	if ((result = test_equal_huge_weights()) != 0) { fprintf(stderr, "FAIL test_equal_huge_weights (%d)\n", result); failures++; }
	if ((result = test_equal_tiny_weights()) != 0) { fprintf(stderr, "FAIL test_equal_tiny_weights (%d)\n", result); failures++; }
	if ((result = test_mixed_extreme_weights()) != 0) { fprintf(stderr, "FAIL test_mixed_extreme_weights (%d)\n", result); failures++; }
	if ((result = test_capped_weights()) != 0) { fprintf(stderr, "FAIL test_capped_weights (%d)\n", result); failures++; }
	if ((result = test_fractional_weights()) != 0) { fprintf(stderr, "FAIL test_fractional_weights (%d)\n", result); failures++; }
	if ((result = test_weight_min_floor()) != 0) { fprintf(stderr, "FAIL test_weight_min_floor (%d)\n", result); failures++; }
	if ((result = test_weight_dead_on_cross_axis()) != 0) { fprintf(stderr, "FAIL test_weight_dead_on_cross_axis (%d)\n", result); failures++; }
	if ((result = test_set_weight_invalidates_cache()) != 0) { fprintf(stderr, "FAIL test_set_weight_invalidates_cache (%d)\n", result); failures++; }

	if (failures == 0) printf("test_sonus_b3_weights: PASS\n");
	return failures == 0 ? 0 : 1;
}
