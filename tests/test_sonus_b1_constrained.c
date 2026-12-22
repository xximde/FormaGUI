#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * SONUS B1: forma_box_measure_constrained/forma_float_measure_constrained
 * при ограниченной ширине выбирают width из declared режима (FIXED —
 * объявленное значение, AUTO/PERCENT — unclamped intrinsic) вместо
 * финальной ширины, переданной родителем (available_width). При ширине
 * FIXED(400) с max_width 200 фактическая ширина — 200, а измерение идёт
 * при 400: WRAP-label даёт заниженную высоту, AUTO-высота контейнера
 * обрезает контент. Эталон — тот же сценарий с шириной, совпадающей с
 * финальной (FIXED без max): раскладка идентична, высоты обязаны совпасть.
 * Родитель отдаёт measure_constrained уже разрешённую ширину (resolve_axis
 * применяет FIXED-кламп/PERCENT-долю до вызова), поэтому корректное
 * измерение всегда использует available_width.
 */

static char g_text[600];
static FormaWidget *g_last_inner;

static void forma_test_init_text(void) {
	size_t len = 0;
	while (len + 12 < sizeof(g_text) - 1) {
		memcpy(g_text + len, "lorem ipsum ", 12);
		len += 12;
	}
	g_text[len] = '\0';
}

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

/* Корень: вертикальный FILL×FILL Box, spacing/padding = 0. */
static FormaWidget *forma_test_vroot(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

/*
 * Сценарий: root -> [inner(width_mode, max_width, AUTO height)
 * [donor FIXED 300x10, label WRAP FILL]], root -> sibling (маркер 30).
 * Донор даёт inner ненулевой intrinsic width (у чисто FILL-наполнения он
 * нулевой, и max-кламп не срабатывает) — final width AUTO+max200 = 200.
 * Возвращает sibling; его y равен финальной высоте inner. При fail
 * внутренние виджеты уничтожаются окном.
 */
static FormaWidget *forma_test_scenario(FormaWindow *window, FormaWidget *root, FormaSize width_mode, float max_width) {
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.size.width = width_mode, .size.height = forma_size_auto(),
		.constraints.max_width = max_width > 0.0f ? forma_metric(max_width) : (FormaMetric){0}));
	g_last_inner = inner;
	FormaWidget *donor = forma_label_create(window, forma_label_config(
		.text = forma_string("donor"), .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(10.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(g_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *sibling = forma_label_create(window, forma_label_config(
		.text = forma_string("marker"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!inner || !donor || !label || !sibling || !forma_widget_add(root, inner) ||
		!forma_widget_add(inner, donor) || !forma_widget_add(inner, label) ||
		!forma_widget_add(root, sibling))
		return NULL;
	return sibling;
}

/* Перестраивает root окна под новый сценарий (set_root заменяет дерево). */
static void forma_test_reset(FormaWindow *window) {
	(void)forma_window_set_root(window, NULL);
}

/* Совпадение y sibling двух сценариев с одинаковой финальной шириной inner. */
static int forma_test_compare(const char *title, FormaSize wide_mode, float wide_max, FormaSize reference_mode, float reference_max) {
	FormaWindow *window = forma_test_window(title);
	if (!window) return 1;
	forma_test_init_text();

	/* Эталон: финальная ширина inner = reference, измерение честное. */
	FormaWidget *root_a = forma_test_vroot(window);
	if (!root_a || !forma_window_set_root(window, root_a)) { forma_window_destroy(window); return 2; }
	FormaWidget *sibling_a = forma_test_scenario(window, root_a, reference_mode, reference_max);
	if (!sibling_a) { forma_window_destroy(window); return 3; }
	forma_window_render(window);
	FormaRect ra;
	if (!forma_widget_get_bounds(sibling_a, &ra)) { forma_window_destroy(window); return 4; }

	/* Проверяемый сценарий: финальная ширина та же, но declared шире. */
	forma_test_reset(window);
	FormaWidget *root_b = forma_test_vroot(window);
	if (!root_b || !forma_window_set_root(window, root_b)) { forma_window_destroy(window); return 5; }
	FormaWidget *sibling_b = forma_test_scenario(window, root_b, wide_mode, wide_max);
	if (!sibling_b) { forma_window_destroy(window); return 6; }
	forma_window_render(window);
	FormaRect rb;
	if (!forma_widget_get_bounds(sibling_b, &rb)) { forma_window_destroy(window); return 7; }

	float diff = ra.y - rb.y;
	if (diff < 0.0f) diff = -diff;
	int ok = diff <= 0.5f && rb.y > 0.0f;
	if (!ok) {
		FormaRect ib = {0};
		if (g_last_inner) forma_widget_get_bounds(g_last_inner, &ib);
		fprintf(stderr, "%s: sibling y %.2f (reference) vs %.2f (constrained); inner b rect %.2fx%.2f\n",
			title, ra.y, rb.y, ib.width, ib.height);
	}
	forma_window_destroy(window);
	return ok ? 0 : 8;
}

/* Box FIXED(400)+max 200: финальная ширина 200, эталон FIXED(200). */
static int test_box_fixed_max(void) {
	return forma_test_compare("B1 box fixed max",
		forma_size_fixed(400.0f), 200.0f, forma_size_fixed(200.0f), 0.0f);
}

/* Box PERCENT(0.5): финальная ширина 400, эталон FIXED(400). */
static int test_box_percent(void) {
	return forma_test_compare("B1 box percent",
		forma_size_percent(0.5f), 0.0f, forma_size_fixed(400.0f), 0.0f);
}

/* Box AUTO+max 200: intrinsic шире 200 клампится, эталон FIXED(200). */
static int test_box_auto_max(void) {
	return forma_test_compare("B1 box auto max",
		forma_size_auto(), 200.0f, forma_size_fixed(200.0f), 0.0f);
}

/* FloatLayout FIXED(400)+max 200, AUTO высота, эталон FIXED(200). */
static int test_float_fixed_max(void) {
	FormaWindow *window = forma_test_window("B1 float fixed max");
	if (!window) return 1;
	forma_test_init_text();

	FormaWidget *root_a = forma_test_vroot(window);
	if (!root_a || !forma_window_set_root(window, root_a)) { forma_window_destroy(window); return 2; }
	FormaWidget *float_a = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_auto()));
	FormaWidget *label_a = forma_label_create(window, forma_label_config(
		.text = forma_string(g_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *sibling_a = forma_label_create(window, forma_label_config(
		.text = forma_string("marker"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!float_a || !label_a || !sibling_a || !forma_widget_add(root_a, float_a) ||
		!forma_widget_add(float_a, label_a) || !forma_widget_add(root_a, sibling_a)) {
		forma_window_destroy(window); return 3;
	}
	forma_window_render(window);
	FormaRect ra;
	if (!forma_widget_get_bounds(sibling_a, &ra)) { forma_window_destroy(window); return 4; }

	(void)forma_window_set_root(window, NULL);
	FormaWidget *root_b = forma_test_vroot(window);
	if (!root_b || !forma_window_set_root(window, root_b)) { forma_window_destroy(window); return 5; }
	FormaWidget *float_b = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_auto(),
		.constraints.max_width = forma_metric(200.0f)));
	FormaWidget *label_b = forma_label_create(window, forma_label_config(
		.text = forma_string(g_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *sibling_b = forma_label_create(window, forma_label_config(
		.text = forma_string("marker"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!float_b || !label_b || !sibling_b || !forma_widget_add(root_b, float_b) ||
		!forma_widget_add(float_b, label_b) || !forma_widget_add(root_b, sibling_b)) {
		forma_window_destroy(window); return 6;
	}
	forma_window_render(window);
	FormaRect rb;
	if (!forma_widget_get_bounds(sibling_b, &rb)) { forma_window_destroy(window); return 7; }

	float diff = ra.y - rb.y;
	if (diff < 0.0f) diff = -diff;
	int ok = diff <= 0.5f && rb.y > 0.0f;
	if (!ok)
		fprintf(stderr, "B1 float: sibling y %.2f (reference) vs %.2f (constrained)\n", ra.y, rb.y);
	forma_window_destroy(window);
	return ok ? 0 : 8;
}

int forma_test_entry_test_sonus_b1_constrained(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int result;

	if ((result = test_box_fixed_max()) != 0) { fprintf(stderr, "FAIL test_box_fixed_max (%d)\n", result); failures++; }
	if ((result = test_box_percent()) != 0) { fprintf(stderr, "FAIL test_box_percent (%d)\n", result); failures++; }
	if ((result = test_box_auto_max()) != 0) { fprintf(stderr, "FAIL test_box_auto_max (%d)\n", result); failures++; }
	if ((result = test_float_fixed_max()) != 0) { fprintf(stderr, "FAIL test_float_fixed_max (%d)\n", result); failures++; }

	if (failures == 0) printf("test_sonus_b1_constrained: PASS\n");
	return failures == 0 ? 0 : 1;
}
