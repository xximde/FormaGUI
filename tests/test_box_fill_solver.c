#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * P03: точные пути FILL-solver Box. Каждый случай сверяется с аналитическим
 * решением уравнения Σ clamp(level·w, min, max) = remaining; дополнительно
 * unconstrained-сценарий прогоняется в двух вариантах — чистом (точный путь)
 * и с фиктивным min, заставляющим бисекцию — размеры обязаны совпасть.
 * Root FILL×FILL, padding/spacing = 0: remaining = ширина/высота root.
 */

static FormaWindow *solver_window(const char *title) {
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

static FormaWidget *solver_root(FormaWindow *window, FormaDirection direction) {
	return forma_box_create(window, forma_box_config(
		.direction = direction,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static FormaWidget *solver_label(FormaWindow *window, FormaSize main_size, float min_metric, float max_metric, bool constrained) {
	return forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = main_size, .size.height = forma_size_fixed(20.0f),
		.constraints.min_width = constrained ? forma_metric(min_metric) : (FormaMetric){0},
		.constraints.max_width = constrained ? forma_metric(max_metric) : (FormaMetric){0}
	));
}

static const FormaPlatformHitRegion *solver_region(const FormaWindow *window, size_t index) {
	if (window->hit_region_count <= index) return NULL;
	return &window->hit_regions[index];
}

/* Ожидание: ширина child i (начиная с first_index в pre-order регионов)
 * == expected[i] с допуском tol. */
static int solver_widths_match(const FormaWindow *window, size_t first_index, size_t count, const float *expected, float tol) {
	for (size_t i = 0; i < count; i++) {
		const FormaPlatformHitRegion *region = solver_region(window, first_index + i);
		if (!region) return 0;
		if (fabsf(region->width - expected[i]) > tol) {
			fprintf(stderr, "child %zu width %.4f expected %.4f\n", i, region->width, expected[i]);
			return 0;
		}
	}
	return 1;
}

static float solver_root_width(const FormaWindow *window) {
	const FormaPlatformHitRegion *root = solver_region(window, 0);
	return root ? root->width : 0.0f;
}

static float solver_root_height(const FormaWindow *window) {
	const FormaPlatformHitRegion *root = solver_region(window, 0);
	return root ? root->height : 0.0f;
}

/* Единственный FILL: забирает весь остаток (точный путь SINGLE). */
static int test_single_fill_exact(void) {
	FormaWindow *window = solver_window("P03 single fill");
	if (!window) return 1;
	FormaWidget *root = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	FormaWidget *fixed = forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(20.0f)));
	FormaWidget *fill = solver_label(window, forma_size_fill(), 0.0f, 0.0f, false);
	if (!root || !fixed || !fill || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, fixed) || !forma_widget_add(root, fill)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	float w = solver_root_width(window);
	const FormaPlatformHitRegion *fixed_region = solver_region(window, 1);
	float expected[1] = { w - 100.0f };
	int ok = fixed_region && fabsf(fixed_region->width - 100.0f) <= 0.05f &&
		solver_widths_match(window, 2, 1, expected, 0.05f);
	forma_window_destroy(window);
	if (!ok) return 3;
	return 0;
}

/* Границы единственного FILL: max < remaining -> MAX_CAP, min > remaining ->
 * MIN_FLOOR, min == remaining -> MIN_FLOOR. */
static int test_single_fill_boundaries(void) {
	FormaWindow *window = solver_window("P03 single fill bounds");
	if (!window) return 1;
	FormaWidget *root = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	FormaWidget *capped = solver_label(window, forma_size_fill(), 0.0f, 300.0f, true);
	if (!capped) { forma_window_destroy(window); return 2; }
	if (!forma_window_set_root(window, root) || !forma_widget_add(root, capped)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	float w = solver_root_width(window);
	float expected[1] = { 300.0f };
	if (!solver_widths_match(window, 1, 1, expected, 0.05f)) {
		forma_window_destroy(window);
		return 3;
	}

	(void)forma_window_set_root(window, NULL);
	/* Переполнение MIN_FLOOR не видно в region-ширине (clip), но
	 * scrollable-Box записывает полный rect в content extent. */
	FormaWidget *floored = forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.constraints.min_width = forma_metric(w + 50.0f)));
	FormaWidget *root2 = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)));
	if (!floored || !root2 || !forma_window_set_root(window, root2) || !forma_widget_add(root2, floored)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	FormaScrollState *floored_scroll = forma_box_scroll(root2);
	if (!floored_scroll || fabsf(floored_scroll->content.x - (w + 50.0f)) > 0.05f) {
		fprintf(stderr, "MIN_FLOOR extent %.4f expected %.4f\n",
			floored_scroll ? floored_scroll->content.x : 0.0f, w + 50.0f);
		forma_window_destroy(window);
		return 4;
	}

	(void)forma_window_set_root(window, NULL);
	FormaWidget *equal = forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.constraints.min_width = forma_metric(w)));
	FormaWidget *root3 = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	if (!equal || !root3 || !forma_window_set_root(window, root3) || !forma_widget_add(root3, equal)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	float expected_equal[1] = { w };
	if (!solver_widths_match(window, 1, 1, expected_equal, 0.05f)) {
		forma_window_destroy(window);
		return 5;
	}

	forma_window_destroy(window);
	return 0;
}

/* Веса {1,2,3,0.5}: точный путь и принудительная бисекция обязаны дать
 * одинаковые доли remaining·w/6.5. */
static int test_weighted_unconstrained_vs_bisection(void) {
	static const float weights[] = {1.0f, 2.0f, 3.0f, 0.5f};
	float expected[4];
	FormaWindow *window = solver_window("P03 weighted fill");
	if (!window) return 1;
	FormaWidget *root = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	for (size_t i = 0; i < 4; i++) {
		FormaWidget *child = solver_label(window, forma_size_fill(), 0.0f, 0.0f, false);
		if (!child || !forma_widget_set_weight(child, weights[i]) || !forma_widget_add(root, child)) {
			forma_window_destroy(window);
			return 2;
		}
	}
	forma_window_render(window);
	float w = solver_root_width(window);
	if (w <= 0.0f) { forma_window_destroy(window); return 3; }
	float total = 6.5f;
	/* Region-rects снапятся к пикселям: аналитическое ожидание с допуском 1,
	 * дифференциальное сравнение с бисекцией — по измеренным ширинам точного
	 * пути (одинаковые push-rects). */
	float measured[4] = {0};
	for (size_t i = 0; i < 4; i++) {
		const FormaPlatformHitRegion *region = solver_region(window, 1 + i);
		if (!region) { forma_window_destroy(window); return 3; }
		measured[i] = region->width;
	}
	for (size_t i = 0; i < 4; i++) expected[i] = w * weights[i] / total;
	if (!solver_widths_match(window, 1, 4, expected, 1.0f)) {
		forma_window_destroy(window);
		return 4;
	}
	forma_window_destroy(window);

	/* Тот же сценарий с min=0.001 у всех: fill_constrained -> бисекция. */
	window = solver_window("P03 weighted bisected");
	if (!window) return 1;
	root = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	for (size_t i = 0; i < 4; i++) {
		/* min=0.001 заставляет fill_constrained -> бисекция; большой конечный
		 * max не влияет на уровень (level* ≈ 123 внутри границ). */
		FormaWidget *child = solver_label(window, forma_size_fill(), 0.001f, 1000000.0f, true);
		if (!child || !forma_widget_set_weight(child, weights[i]) || !forma_widget_add(root, child)) {
			forma_window_destroy(window);
			return 2;
		}
	}
	forma_window_render(window);
	/* Дифференциал: бисекция обязана воспроизвести ширину точного пути. */
	if (!solver_widths_match(window, 1, 4, measured, 0.05f)) {
		forma_window_destroy(window);
		return 5;
	}
	forma_window_destroy(window);
	return 0;
}

/* Смешанный constrained: min=400 у первого из трёх FILL w=1 — уровень из
 * бисекции зажимает первый на min: {400, 200, 200} при remaining=800. */
static int test_mixed_constrained_level(void) {
	FormaWindow *window = solver_window("P03 mixed constrained");
	if (!window) return 1;
	FormaWidget *root = solver_root(window, FORMA_DIRECTION_HORIZONTAL);
	FormaWidget *pinned = forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.constraints.min_width = forma_metric(400.0f)));
	FormaWidget *free_a = solver_label(window, forma_size_fill(), 0.0f, 0.0f, false);
	FormaWidget *free_b = solver_label(window, forma_size_fill(), 0.0f, 0.0f, false);
	if (!root || !pinned || !free_a || !free_b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, pinned) || !forma_widget_add(root, free_a) || !forma_widget_add(root, free_b)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	float w = solver_root_width(window);
	float level = (w - 400.0f) * 0.5f;
	float expected[3] = { 400.0f, level, level };
	if (!solver_widths_match(window, 1, 3, expected, 1.0f)) {
		forma_window_destroy(window);
		return 3;
	}
	forma_window_destroy(window);
	return 0;
}

/* Вертикальная ориентация: главная ось = высота, веса {1,3}. */
static int test_vertical_weighted(void) {
	FormaWindow *window = solver_window("P03 vertical weighted");
	if (!window) return 1;
	FormaWidget *root = solver_root(window, FORMA_DIRECTION_VERTICAL);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	for (size_t i = 0; i < 2; i++) {
		FormaWidget *child = forma_label_create(window, forma_label_config(
			.text = forma_string("x"), .size.width = forma_size_fixed(20.0f), .size.height = forma_size_fill()));
		if (!child || !forma_widget_set_weight(child, i == 0 ? 1.0f : 3.0f) || !forma_widget_add(root, child)) {
			forma_window_destroy(window);
			return 2;
		}
	}
	forma_window_render(window);
	float h = solver_root_height(window);
	if (h <= 0.0f) { forma_window_destroy(window); return 3; }
	const FormaPlatformHitRegion *a = solver_region(window, 1);
	const FormaPlatformHitRegion *b = solver_region(window, 2);
	if (!a || !b || fabsf(a->height - h * 0.25f) > 1.0f || fabsf(b->height - h * 0.75f) > 1.0f) {
		fprintf(stderr, "vertical fill heights %.4f/%.4f expected %.4f/%.4f\n",
			a ? a->height : 0.0f, b ? b->height : 0.0f, h * 0.25f, h * 0.75f);
		forma_window_destroy(window);
		return 4;
	}
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_box_fill_solver(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc = test_single_fill_exact();
	if (rc) { fprintf(stderr, "test_single_fill_exact FAIL %d\n", rc); return rc; }
	rc = test_single_fill_boundaries();
	if (rc) { fprintf(stderr, "test_single_fill_boundaries FAIL %d\n", rc); return rc; }
	rc = test_weighted_unconstrained_vs_bisection();
	if (rc) { fprintf(stderr, "test_weighted_unconstrained_vs_bisection FAIL %d\n", rc); return rc; }
	rc = test_mixed_constrained_level();
	if (rc) { fprintf(stderr, "test_mixed_constrained_level FAIL %d\n", rc); return rc; }
	rc = test_vertical_weighted();
	if (rc) { fprintf(stderr, "test_vertical_weighted FAIL %d\n", rc); return rc; }
	puts("OK Box FILL solver exact paths: single-fill, boundaries, weighted vs bisection, mixed constrained, vertical");
	return 0;
}
