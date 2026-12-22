#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Регрессионные тесты 0.9.0-A (numeric safety & boundary correctness).
 *
 * Домен кастов Nuklear: заголовки команд сужают координаты и размеры к
 * short/unsigned short. forma_widget_nuklear_bounds_safe() отсекает slot
 * вне этого домена (child потребляется как пустой slot), а сатурация
 * rounding в nk_fill_rect/nk_stroke_rect и кламп corner radius в effect
 * bridge убирают UB на очень больших радиусах. Здесь проверяются границы
 * домена (USHRT_MAX/USHRT_MAX+1, SHRT_MAX/SHRT_MAX+1) и живой render с
 * экстремальными радиусами: корректные входы не должны измениться,
 * выходящие за домен — детерминированно не рисуются.
 *
 * Стиль test_widget_bounds.c: реальные окна, числовые коды возврата,
 * CWD = корень репо.
 */

static void forma_test_destroy(FormaWindow *window) {
	if (window) forma_window_destroy(window);
}

/* Единый каркас окна: 800x600, шрифт, root = V Box fill/fill. */
static FormaWindow *forma_test_window(const char *title, FormaWidget **out_root) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	*out_root = root;
	return window;
}

/* 1. Child шире USHRT_MAX потребляется пустым slot; следующий sibling не страдает. */
static int test_oversize_child_consumed(void) {
	const int code_base = 10;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI numeric bounds oversize", &root);
	if (!window) return code_base + 0;

	FormaWidget *wide = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(70000.0f), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *normal = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!wide || !normal || !forma_widget_add(root, wide) || !forma_widget_add(root, normal)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	forma_window_render(window);

	FormaRect rect = {0};
	if (!forma_widget_get_bounds(wide, &rect)) {
		fprintf(stderr, "consumed child must keep valid (empty) bounds\n");
		forma_test_destroy(window);
		return code_base + 2;
	}
	if (rect.width != 0.0f || rect.height != 0.0f) {
		fprintf(stderr, "70000-wide child must be consumed as empty slot, got %gx%g\n",
			rect.width, rect.height);
		forma_test_destroy(window);
		return code_base + 3;
	}
	if (!forma_widget_get_bounds(normal, &rect) ||
		rect.width != 100.0f || rect.height != 50.0f) {
		fprintf(stderr, "sibling after consumed child misaligned: %gx%g\n",
			rect.width, rect.height);
		forma_test_destroy(window);
		return code_base + 4;
	}

	forma_test_destroy(window);
	return 0;
}

/* 2. Граница USHRT_MAX: 65535 рисуется, 65536 потребляется. */
static int test_ushort_boundary(void) {
	const int code_base = 20;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI numeric bounds ushort edge", &root);
	if (!window) return code_base + 0;

	FormaWidget *edge = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(65535.0f), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *over = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(65536.0f), .size.height = forma_size_fixed(50.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!edge || !over || !forma_widget_add(root, edge) || !forma_widget_add(root, over)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	forma_window_render(window);

	FormaRect rect = {0};
	if (!forma_widget_get_bounds(edge, &rect) || rect.width != 65535.0f) {
		fprintf(stderr, "65535-wide child must render intact, got %g\n", rect.width);
		forma_test_destroy(window);
		return code_base + 2;
	}
	if (!forma_widget_get_bounds(over, &rect) || rect.width != 0.0f || rect.height != 0.0f) {
		fprintf(stderr, "65536-wide child must be consumed, got %gx%g\n",
			rect.width, rect.height);
		forma_test_destroy(window);
		return code_base + 3;
	}

	forma_test_destroy(window);
	return 0;
}

/* 3. FloatLayout: position/pivot вне origin-домена Nuklear отклоняются
 *    сеттером, прежнее значение сохраняется; x = 32000 (off-screen) валиден. */
static int test_float_position_domain(void) {
	const int code_base = 30;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI numeric bounds float pos", &root);
	if (!window) return code_base + 0;

	FormaWidget *canvas = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *moved = forma_button_create(window, forma_button_config(
		.text = forma_string("M"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!canvas || !moved || !forma_window_set_root(window, canvas) ||
		!forma_widget_add(canvas, moved)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	/* Значение за origin-доменом ([SHRT_MIN, SHRT_MAX]) — отказ, свойства не тронуты. */
	if (forma_widget_set_position(moved, forma_pos_px(40000.0f), forma_pos_px(0.0f)) ||
		forma_widget_set_position(moved, forma_pos_px(0.0f), forma_pos_px(-40000.0f)) ||
		forma_widget_set_position(moved, forma_pos_percent(1.0e30f), forma_pos_px(0.0f)) ||
		forma_widget_set_pivot(moved, 40000.0f, 0.0f) ||
		forma_widget_set_pivot(moved, 1.0e30f, 0.0f)) {
		forma_test_destroy(window);
		return code_base + 2;
	}
	forma_window_render(window);

	FormaRect rect = {0};
	if (!forma_widget_get_bounds(moved, &rect) || rect.x != 0.0f || rect.width != 100.0f) {
		fprintf(stderr, "rejected setters must keep natural placement, got x=%g w=%g\n",
			rect.x, rect.width);
		forma_test_destroy(window);
		return code_base + 3;
	}

	/* Граница домена симметрична origin-критерию bounds_safe: -32768 валиден. */
	if (!forma_widget_set_position(moved, forma_pos_px(-32768.0f), forma_pos_px(0.0f))) {
		forma_test_destroy(window);
		return code_base + 4;
	}
	forma_window_render(window);
	if (!forma_widget_get_bounds(moved, &rect) || rect.x != -32768.0f || rect.width != 100.0f) {
		fprintf(stderr, "x=-32768 must render intact, got x=%g w=%g\n", rect.x, rect.width);
		forma_test_destroy(window);
		return code_base + 5;
	}

	/* Pivot в домене применяется к placement: x = 10 - 0.5*100 = -40. */
	if (!forma_widget_set_position(moved, forma_pos_px(10.0f), forma_pos_px(10.0f)) ||
		!forma_widget_set_pivot(moved, 0.5f, 0.5f)) {
		forma_test_destroy(window);
		return code_base + 6;
	}
	forma_window_render(window);
	if (!forma_widget_get_bounds(moved, &rect) || rect.x != -40.0f || rect.width != 100.0f) {
		fprintf(stderr, "pivot 0.5 must shift placement, got x=%g w=%g\n", rect.x, rect.width);
		forma_test_destroy(window);
		return code_base + 7;
	}
	if (!forma_widget_set_pivot(moved, 0.0f, 0.0f)) {
		forma_test_destroy(window);
		return code_base + 8;
	}

	if (!forma_widget_set_position(moved, forma_pos_px(32000.0f), forma_pos_px(0.0f))) {
		forma_test_destroy(window);
		return code_base + 9;
	}
	forma_window_render(window);

	if (!forma_widget_get_bounds(moved, &rect) ||
		rect.x != 32000.0f || rect.width != 100.0f) {
		fprintf(stderr, "child at x=32000 must render intact, got x=%g w=%g\n",
			rect.x, rect.width);
		forma_test_destroy(window);
		return code_base + 10;
	}

	forma_test_destroy(window);
	return 0;
}

/* 4. Живой render с экстремальными радиусами: style push, прямая заливка,
 *    effect bridge — ни падения, ни визуальных требований. */
static int test_huge_radius_render(void) {
	const int code_base = 40;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI numeric bounds radius", &root);
	if (!window) return code_base + 0;

	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f),
		.rounding = forma_rounding(1.0e9f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("L"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(30.0f),
		.background = forma_color_rgb(40, 40, 40), .rounding = forma_rounding(1.0e9f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(120.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.rounding = forma_rounding(1.0e9f),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(24.0f)))
	));
	if (!button || !label || !panel ||
		!forma_widget_add(root, button) || !forma_widget_add(root, label) ||
		!forma_widget_add(root, panel)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	forma_window_render(window);

	/* Граничный радиус ровно на границе сатурации Nuklear. */
	if (!forma_button_set(button, forma_button_config(.rounding = forma_rounding(65535.5f)))) {
		forma_test_destroy(window);
		return code_base + 2;
	}
	forma_window_render(window);

	FormaRect rect = {0};
	if (!forma_widget_get_bounds(button, &rect) || rect.width != 100.0f) {
		fprintf(stderr, "huge radius must not disturb layout, got %g\n", rect.width);
		forma_test_destroy(window);
		return code_base + 3;
	}

	forma_test_destroy(window);
	return 0;
}

int forma_test_entry_test_numeric_bounds(int argc, char **argv) {
    (void)argc; (void)argv;
	int status = test_oversize_child_consumed();
	if (status) return status;
	status = test_ushort_boundary();
	if (status) return status;
	status = test_float_position_domain();
	if (status) return status;
	status = test_huge_radius_render();
	if (status) return status;
	printf("numeric bounds: OK\n");
	return 0;
}
