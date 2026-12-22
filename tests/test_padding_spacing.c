#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Регрессия единого Padding & Spacing API (FormaPadding/FormaSpacing).
 *
 * Геометрия 4-стороннего padding Box/FloatLayout: content area =
 * alloc минус left/top/right/bottom (§4); позиции детей учитывают именно
 * left/top, а не половину суммарного отступа. Horizontal Box использует
 * spacing между детьми по главной оси (§5). Декларативный слой Fui использует те же типы
 * и фабрики (§6). Старый uniform-синтаксис (forma_metric) больше не
 * компилируется; сценарий uniform эквивалентности фиксирует точные
 * прежние значения геометрии (§3, §8).
 *
 * Геометрия проверяется по hit regions: поиск прямоугольника по всем
 * регионам окна (eps 0 — координаты целые в этих сценах). Все сцены
 * без overflow, поэтому резерв полос не искажает ни один кадр.
 */

#define WIN_W 800.0f
#define WIN_H 600.0f

typedef struct {
	float x, y, w, h;
} Rect;

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (int)WIN_W, .height = (int)WIN_H
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static const FormaPlatformHitRegion *forma_test_find_region(const FormaWindow *window, Rect rect) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (region->x == rect.x && region->y == rect.y &&
			region->width == rect.w && region->height == rect.h) return region;
	}
	return NULL;
}

static int forma_test_expect(FormaWindow *window, const Rect *rects, int rect_count, int total_regions, int code, const char *what) {
	if (window->hit_region_count != (size_t)total_regions) {
		fprintf(stderr, "%s: region count=%zu expected %d\n", what, window->hit_region_count, total_regions);
		return code;
	}
	for (int i = 0; i < rect_count; i++) {
		if (!forma_test_find_region(window, rects[i])) {
			fprintf(stderr, "%s: rect (%.2f,%.2f %.2fx%.2f) not registered\n",
				what, rects[i].x, rects[i].y, rects[i].w, rects[i].h);
			return code;
		}
	}
	return 0;
}

static bool forma_test_padding_eq(FormaPadding a, FormaPadding b) {
	return a.set == b.set && a.top == b.top && a.right == b.right && a.bottom == b.bottom && a.left == b.left;
}

static bool forma_test_spacing_eq(FormaSpacing a, FormaSpacing b) {
	return a.set == b.set && a.value == b.value;
}

/* Корневой Box без отступов: дети начинаются с (0,0) на весь клиент окна. */
static FormaWidget *forma_test_plain_root(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static FormaWidget *forma_test_row(FormaWindow *window, float height) {
	return forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(height)
	));
}

/* ---------- T1: фабрики 1/2/4 значений, реальные left/top позиции ---------- */

static int test_padding_factories(void) {
	FormaWindow *window = forma_test_window("padding factories");
	if (!window) return 10;

	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f)
	));
	FormaWidget *rows[3] = {forma_test_row(window, 50.0f), forma_test_row(window, 50.0f), forma_test_row(window, 50.0f)};
	if (!root || !box || !rows[0] || !rows[1] || !rows[2] ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, box) ||
		!forma_widget_add(box, rows[0]) || !forma_widget_add(box, rows[1]) || !forma_widget_add(box, rows[2])) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_render(window);
	Rect trbl[] = {
		{40.0f, 10.0f, 740.0f, 50.0f},
		{40.0f, 60.0f, 740.0f, 50.0f},
		{40.0f, 110.0f, 740.0f, 50.0f}
	};
	int result = forma_test_expect(window, trbl, 3, 5, 12, "trbl(10,20,30,40)");
	if (result) { forma_window_destroy(window); return result; }

	/* Стабильность следующего кадра без ввода. */
	forma_window_render(window);
	result = forma_test_expect(window, trbl, 3, 5, 13, "trbl second frame");
	if (result) { forma_window_destroy(window); return result; }
	forma_window_destroy(window);

	/* forma_padding_xy(x, y): L/R = x, T/B = y. */
	window = forma_test_window("padding xy");
	if (!window) return 14;
	root = forma_test_plain_root(window);
	box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_xy(30.0f, 5.0f)
	));
	rows[0] = forma_test_row(window, 50.0f);
	rows[1] = forma_test_row(window, 50.0f);
	if (!root || !box || !rows[0] || !rows[1] ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, box) ||
		!forma_widget_add(box, rows[0]) || !forma_widget_add(box, rows[1])) {
		forma_window_destroy(window);
		return 15;
	}
	forma_window_render(window);
	Rect xy[] = {
		{30.0f, 5.0f, 740.0f, 50.0f},
		{30.0f, 55.0f, 740.0f, 50.0f}
	};
	result = forma_test_expect(window, xy, 2, 4, 16, "padding_xy(30,5)");
	forma_window_destroy(window);
	return result;
}

/* ---------- T2: Horizontal Box, spacing между детьми ---------- */

static int test_horizontal_spacing(void) {
	FormaWindow *window = forma_test_window("horizontal spacing");
	if (!window) return 20;

	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
		.spacing = forma_spacing(25.0f)
	));
	FormaWidget *cells[3];
	for (int i = 0; i < 3; i++) {
		cells[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("C"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fill()
		));
		if (!cells[i] || !forma_widget_add(box, cells[i])) {
			forma_window_destroy(window);
			return 21;
		}
	}
	if (!root || !box || !forma_window_set_root(window, root) || !forma_widget_add(root, box)) {
		forma_window_destroy(window);
		return 21;
	}

	forma_window_render(window);
	Rect cells_rect[] = {
		{0.0f, 0.0f, 100.0f, 100.0f},
		{125.0f, 0.0f, 100.0f, 100.0f},
		{250.0f, 0.0f, 100.0f, 100.0f}
	};
	int result = forma_test_expect(window, cells_rect, 3, 5, 22, "horizontal spacing 25");
	forma_window_destroy(window);
	return result;
}

/* ---------- T3: Vertical Box, spacing между детьми ---------- */

static int test_vertical_spacing(void) {
	FormaWindow *window = forma_test_window("vertical spacing");
	if (!window) return 30;

	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.spacing = forma_spacing(15.0f)
	));
	FormaWidget *rows[3];
	for (int i = 0; i < 3; i++) {
		rows[i] = forma_test_row(window, 50.0f);
		if (!rows[i] || !forma_widget_add(box, rows[i])) {
			forma_window_destroy(window);
			return 31;
		}
	}
	if (!root || !box || !forma_window_set_root(window, root) || !forma_widget_add(root, box)) {
		forma_window_destroy(window);
		return 31;
	}

	forma_window_render(window);
	Rect rows_rect[] = {
		{0.0f, 0.0f, 800.0f, 50.0f},
		{0.0f, 65.0f, 800.0f, 50.0f},
		{0.0f, 130.0f, 800.0f, 50.0f}
	};
	int result = forma_test_expect(window, rows_rect, 3, 5, 32, "vertical spacing 15");
	forma_window_destroy(window);
	return result;
}

/* ---------- T4: вложенный асимметричный padding ---------- */

static int test_nested_asymmetric_padding(void) {
	FormaWindow *window = forma_test_window("nested asymmetric padding");
	if (!window) return 40;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_trbl(5.0f, 15.0f, 25.0f, 35.0f)
	));
	FormaWidget *child = forma_button_create(window, forma_button_config(
		.text = forma_string("N"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !inner || !child || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, inner) || !forma_widget_add(inner, child)) {
		forma_window_destroy(window);
		return 41;
	}

	forma_window_render(window);
	Rect child_rect[] = {{75.0f, 15.0f, 690.0f, 40.0f}};
	int result = forma_test_expect(window, child_rect, 1, 3, 42, "nested trbl child");
	forma_window_destroy(window);
	return result;
}

/* ---------- T5: декларативный FUI == императивный ---------- */

static int test_declarative_matches_imperative(void) {
	Rect expected[] = {
		{40.0f, 10.0f, 740.0f, 50.0f},
		{40.0f, 66.0f, 740.0f, 50.0f},
		{40.0f, 122.0f, 740.0f, 50.0f}
	};

	/* Декларативная сцена. */
	FormaWindow *declarative = forma_test_window("declarative padding");
	if (!declarative) return 50;
	FormaUIResult built = forma_ui_build(declarative, FuiBox(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f),
		.spacing = forma_spacing(6.0f),
		FuiChildren(
			FuiButton(.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f)),
			FuiButton(.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f)),
			FuiButton(.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(50.0f))
		)
	));
	if (!forma_ui_ok(built)) {
		forma_window_destroy(declarative);
		return 51;
	}
	forma_window_render(declarative);
	int result = forma_test_expect(declarative, expected, 3, 4, 52, "declarative");
	forma_window_destroy(declarative);
	if (result) return result;

	/* Императивная сцена с той же конфигурацией. */
	FormaWindow *imperative = forma_test_window("imperative padding");
	if (!imperative) return 53;
	FormaWidget *root = forma_box_create(imperative, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f),
		.spacing = forma_spacing(6.0f)
	));
	FormaWidget *rows[3];
	for (int i = 0; i < 3; i++) {
		rows[i] = forma_test_row(imperative, 50.0f);
		if (!rows[i] || !forma_widget_add(root, rows[i])) {
			forma_window_destroy(imperative);
			return 54;
		}
	}
	if (!root || !forma_window_set_root(imperative, root)) {
		forma_window_destroy(imperative);
		return 54;
	}
	forma_window_render(imperative);
	result = forma_test_expect(imperative, expected, 3, 4, 55, "imperative");
	forma_window_destroy(imperative);
	return result;
}

/* ---------- T6: нулевые padding/spacing всех фабрик ---------- */

static int test_zero_padding_variants(void) {
	const struct {
		FormaPadding padding;
		const char *what;
	} variants[] = {
		{forma_padding(0.0f), "padding(0)"},
		{forma_padding_xy(0.0f, 0.0f), "padding_xy(0,0)"},
		{forma_padding_trbl(0.0f, 0.0f, 0.0f, 0.0f), "padding_trbl(0,0,0,0)"}
	};

	for (int v = 0; v < 3; v++) {
		FormaWindow *window = forma_test_window("zero padding");
		if (!window) return 60;
		FormaWidget *root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = variants[v].padding, .spacing = forma_spacing(0.0f)
		));
		FormaWidget *rows[2] = {forma_test_row(window, 50.0f), forma_test_row(window, 50.0f)};
		if (!root || !rows[0] || !rows[1] || !forma_window_set_root(window, root) ||
			!forma_widget_add(root, rows[0]) || !forma_widget_add(root, rows[1])) {
			forma_window_destroy(window);
			return 61;
		}
		forma_window_render(window);
		Rect rows_rect[] = {
			{0.0f, 0.0f, 800.0f, 50.0f},
			{0.0f, 50.0f, 800.0f, 50.0f}
		};
		int result = forma_test_expect(window, rows_rect, 2, 3, 62, variants[v].what);
		forma_window_destroy(window);
		if (result) return result;
	}
	return 0;
}

/* ---------- T7: uniform-эквивалент прежней геометрии ---------- */

static int test_uniform_padding_geometry_preserved(void) {
	FormaWindow *window = forma_test_window("uniform padding");
	if (!window) return 70;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)
	));
	FormaWidget *rows[3];
	for (int i = 0; i < 3; i++) {
		rows[i] = forma_test_row(window, 50.0f);
		if (!rows[i] || !forma_widget_add(root, rows[i])) {
			forma_window_destroy(window);
			return 71;
		}
	}
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 71;
	}

	forma_window_render(window);
	/* Прежние значения при forma_metric(12)/forma_metric(8): content area
	 * = bounds минус 2*12 по обеим осям. */
	Rect rows_rect[] = {
		{12.0f, 12.0f, 776.0f, 50.0f},
		{12.0f, 70.0f, 776.0f, 50.0f},
		{12.0f, 128.0f, 776.0f, 50.0f}
	};
	int result = forma_test_expect(window, rows_rect, 3, 4, 72, "uniform vertical");
	if (result) { forma_window_destroy(window); return result; }
	forma_window_destroy(window);

	/* Horizontal: spacing = 8, cross-FILL height = 600 - 24. */
	window = forma_test_window("uniform horizontal");
	if (!window) return 73;
	root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)
	));
	FormaWidget *cells[3];
	for (int i = 0; i < 3; i++) {
		cells[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("C"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fill()
		));
		if (!cells[i] || !forma_widget_add(root, cells[i])) {
			forma_window_destroy(window);
			return 74;
		}
	}
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 74;
	}
	forma_window_render(window);
	Rect cells_rect[] = {
		{12.0f, 12.0f, 100.0f, 576.0f},
		{120.0f, 12.0f, 100.0f, 576.0f},
		{228.0f, 12.0f, 100.0f, 576.0f}
	};
	result = forma_test_expect(window, cells_rect, 3, 4, 75, "uniform horizontal");
	forma_window_destroy(window);
	return result;
}

/* ---------- T8: FloatLayout, асимметричный padding ---------- */

static int test_float_asymmetric_padding(void) {
	FormaWindow *window = forma_test_window("float asymmetric padding");
	if (!window) return 80;

	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(220.0f),
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f)
	));
	FormaWidget *origin = forma_button_create(window, forma_button_config(
		.text = forma_string("O"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(30.0f)
	));
	FormaWidget *corner = forma_button_create(window, forma_button_config(
		.text = forma_string("E"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(30.0f)
	));
	if (!root || !floating || !origin || !corner ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, floating) ||
		/* FIXED-ширина по cross-оси Box центрируется по умолчанию;
		 * фиксируем float в origin root. */
		!forma_widget_set_position(floating, forma_pos_px(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(origin, forma_pos_px(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(corner, forma_pos_end(0.0f), forma_pos_end(0.0f)) ||
		!forma_widget_add(floating, origin) || !forma_widget_add(floating, corner)) {
		forma_window_destroy(window);
		return 81;
	}

	forma_window_render(window);
	/* Content area float: x=40, y=10, w=340, h=180. origin в левом верхнем
	 * углу content area; corner прижат к right/bottom content area
	 * (400-20=380, 220-30=190). */
	Rect rects[] = {
		{40.0f, 10.0f, 100.0f, 30.0f},
		{280.0f, 160.0f, 100.0f, 30.0f}
	};
	int result = forma_test_expect(window, rects, 2, 4, 82, "float trbl(10,20,30,40)");
	forma_window_destroy(window);
	return result;
}

/* ---------- T9: валидация отрицательных/не-finite значений ---------- */

static int test_validation_rejects_invalid(void) {
	FormaWindow *window = forma_test_window("padding validation");
	if (!window) return 90;

	const struct {
		FormaPadding padding;
	} bad_padding[] = {
		{forma_padding_trbl(NAN, 0.0f, 0.0f, 0.0f)},
		{forma_padding_trbl(INFINITY, 0.0f, 0.0f, 0.0f)},
		{forma_padding_trbl(-1.0f, 0.0f, 0.0f, 0.0f)},
		{forma_padding_trbl(0.0f, 0.0f, 0.0f, -0.5f)},
		{forma_padding_xy(-2.0f, 0.0f)},
		{forma_padding_xy(0.0f, -2.0f)},
		{forma_padding(-3.0f)}
	};
	for (size_t i = 0; i < sizeof(bad_padding) / sizeof(bad_padding[0]); i++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f),
			.padding = bad_padding[i].padding
		));
		if (box) {
			fprintf(stderr, "validation: bad padding variant %zu accepted\n", i);
			forma_window_destroy(window);
			return 91;
		}
	}

	const struct {
		FormaSpacing spacing;
	} bad_spacing[] = {
		{forma_spacing(-1.0f)},
		{forma_spacing(INFINITY)},
		{forma_spacing(NAN)}
	};
	for (size_t i = 0; i < sizeof(bad_spacing) / sizeof(bad_spacing[0]); i++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f),
			.spacing = bad_spacing[i].spacing
		));
		if (box) {
			fprintf(stderr, "validation: bad spacing variant %zu accepted\n", i);
			forma_window_destroy(window);
			return 92;
		}
	}

	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f),
		.padding = forma_padding_trbl(0.0f, -1.0f, 0.0f, 0.0f)
	));
	if (floating) {
		fprintf(stderr, "validation: float negative padding accepted\n");
		forma_window_destroy(window);
		return 93;
	}

	/* set() с невалидным padding отклоняется и не меняет геометрию. */
	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f)
	));
	FormaWidget *row = forma_test_row(window, 50.0f);
	if (!root || !box || !row || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, box) || !forma_widget_add(box, row)) {
		forma_window_destroy(window);
		return 94;
	}
	forma_window_render(window);
	if (forma_box_set(box, forma_box_config(.padding = forma_padding(-5.0f)))) {
		fprintf(stderr, "validation: forma_box_set negative padding accepted\n");
		forma_window_destroy(window);
		return 95;
	}
	forma_window_render(window);
	Rect unchanged[] = {{10.0f, 10.0f, 780.0f, 50.0f}};
	int result = forma_test_expect(window, unchanged, 1, 3, 96, "set rejection keeps geometry");
	forma_window_destroy(window);
	return result;
}

/* ---------- T10: runtime set/get без пересборки дерева ---------- */

static int test_runtime_set_and_get(void) {
	FormaWindow *window = forma_test_window("padding runtime set");
	if (!window) return 100;

	FormaWidget *root = forma_test_plain_root(window);
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *rows[2] = {forma_test_row(window, 50.0f), forma_test_row(window, 50.0f)};
	if (!root || !box || !rows[0] || !rows[1] || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, box) || !forma_widget_add(box, rows[0]) || !forma_widget_add(box, rows[1])) {
		forma_window_destroy(window);
		return 101;
	}

	/* Свежий get: unset-политики. */
	FormaBoxConfig read;
	if (!forma_box_get(box, &read) || read.padding.set || read.spacing.set) {
		forma_window_destroy(window);
		return 102;
	}

	forma_window_render(window);
	if (!forma_box_set(box, forma_box_config(
		.padding = forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f),
		.spacing = forma_spacing(5.0f)))) {
		forma_window_destroy(window);
		return 103;
	}
	forma_window_render(window);
	Rect after[] = {
		{40.0f, 10.0f, 740.0f, 50.0f},
		{40.0f, 65.0f, 740.0f, 50.0f}
	};
	int result = forma_test_expect(window, after, 2, 4, 104, "box_set trbl+spacing");
	if (result) { forma_window_destroy(window); return result; }

	if (!forma_box_get(box, &read) ||
		!forma_test_padding_eq(read.padding, forma_padding_trbl(10.0f, 20.0f, 30.0f, 40.0f)) ||
		!forma_test_spacing_eq(read.spacing, forma_spacing(5.0f))) {
		forma_window_destroy(window);
		return 105;
	}
	forma_window_destroy(window);

	/* FloatLayout: set/get. */
	window = forma_test_window("float padding runtime set");
	if (!window) return 106;
	root = forma_test_plain_root(window);
	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(220.0f)
	));
	FormaWidget *placed = forma_button_create(window, forma_button_config(
		.text = forma_string("P"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(30.0f)
	));
	if (!root || !floating || !placed || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, floating) ||
		/* FIXED-ширина по cross-оси Box центрируется по умолчанию. */
		!forma_widget_set_position(floating, forma_pos_px(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_add(floating, placed)) {
		forma_window_destroy(window);
		return 107;
	}
	forma_window_render(window);
	if (!forma_float_set(floating, forma_float_config(.padding = forma_padding_xy(6.0f, 4.0f)))) {
		forma_window_destroy(window);
		return 108;
	}
	forma_window_render(window);
	Rect float_rect[] = {{6.0f, 4.0f, 100.0f, 30.0f}};
	result = forma_test_expect(window, float_rect, 1, 3, 109, "float_set padding_xy");
	if (result) { forma_window_destroy(window); return result; }

	FormaFloatConfig float_read;
	if (!forma_float_get(floating, &float_read) ||
		!forma_test_padding_eq(float_read.padding, forma_padding_xy(6.0f, 4.0f))) {
		forma_window_destroy(window);
		return 110;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- T11: независимое обновление осей частичным set ----------
 * unset-члены конфигурации не сбрасывают состояние: width-only set
 * сохраняет FILL-height, constraints-only set не трогает прочие границы,
 * padding-only set сохраняет spacing. */

static int test_axis_independent_updates(void) {
	FormaWindow *window = forma_test_window("axis independent set");
	if (!window) return 120;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !box || !forma_window_set_root(window, root) || !forma_widget_add(root, box)) {
		forma_window_destroy(window);
		return 121;
	}
	forma_window_render(window);

	/* Width-only set: FILL-height не сбрасывается. */
	if (!forma_box_set(box, forma_box_config(.size.width = forma_size_fixed(300.0f)))) {
		forma_window_destroy(window);
		return 122;
	}
	forma_window_render(window);
	FormaBoxConfig read;
	if (!forma_box_get(box, &read) || !read.size.width.set ||
		read.size.width.mode != FORMA_SIZE_FIXED || read.size.width.value != 300.0f ||
		!read.size.height.set || read.size.height.mode != FORMA_SIZE_FILL) {
		forma_window_destroy(window);
		return 123;
	}
	/* Вертикальный root: FIXED-ширина центрируется (250), высота fill = 600. */
	Rect sized[] = {{250.0f, 0.0f, 300.0f, 600.0f}};
	int result = forma_test_expect(window, sized, 1, 2, 124, "width-only set keeps FILL height");
	if (result) { forma_window_destroy(window); return result; }

	/* Constraints-only set: прочие границы остаются unset. */
	if (!forma_box_set(box, forma_box_config(.constraints.min_width = forma_metric(120.0f)))) {
		forma_window_destroy(window);
		return 125;
	}
	if (!forma_box_get(box, &read) ||
		!read.constraints.min_width.set || read.constraints.min_width.value != 120.0f ||
		read.constraints.min_height.set || read.constraints.max_width.set ||
		read.constraints.max_height.set) {
		forma_window_destroy(window);
		return 126;
	}

	/* Padding-only set: spacing сохраняется. */
	if (!forma_box_set(box, forma_box_config(.padding = forma_padding(8.0f)))) {
		forma_window_destroy(window);
		return 127;
	}
	if (!forma_box_get(box, &read) ||
		!forma_test_padding_eq(read.padding, forma_padding(8.0f)) ||
		!forma_test_spacing_eq(read.spacing, forma_spacing(0.0f))) {
		forma_window_destroy(window);
		return 128;
	}
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_padding_spacing(int argc, char **argv) {
    (void)argc; (void)argv;
	int result = test_padding_factories();
	if (result) return result;
	result = test_horizontal_spacing();
	if (result) return result;
	result = test_vertical_spacing();
	if (result) return result;
	result = test_nested_asymmetric_padding();
	if (result) return result;
	result = test_declarative_matches_imperative();
	if (result) return result;
	result = test_zero_padding_variants();
	if (result) return result;
	result = test_uniform_padding_geometry_preserved();
	if (result) return result;
	result = test_float_asymmetric_padding();
	if (result) return result;
	result = test_validation_rejects_invalid();
	if (result) return result;
	result = test_runtime_set_and_get();
	if (result) return result;
	result = test_axis_independent_updates();
	if (result) return result;
	puts("OK padding 1/2/4 factories, horizontal/vertical spacing, nested asymmetric padding, declarative/imperative parity, zero padding, uniform migration geometry, float TRBL padding, validation, runtime set/get, axis-independent partial sets");
	return 0;
}
