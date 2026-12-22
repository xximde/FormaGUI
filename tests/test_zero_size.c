#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

static int g_button_clicks;
static int g_checkbox_changes;
static int g_input_changes;
static int g_slider_changes;

static void on_button_click(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_button_clicks++; }
static void on_checkbox_change(FormaWidget *widget, bool checked, void *userdata) { (void)widget; (void)userdata; (void)checked; g_checkbox_changes++; }
static void on_input_change(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_input_changes++; }
static void on_slider_change(FormaWidget *widget, float value, void *userdata) { (void)widget; (void)userdata; (void)value; g_slider_changes++; }

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(.title = forma_string(title), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *forma_test_root(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static int forma_test_regions_finite(const FormaWindow *window) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (!isfinite(region->x) || !isfinite(region->y) || !isfinite(region->width) || !isfinite(region->height)) return 0;
	}
	return 1;
}

/*
 * Исходный дефект: вертикальный AUTO Box с двумя FIXED-кнопками и FILL-надписью
 * без min_height. FILL получает 0, надпись не должна ни рисоваться, ни
 * регистрировать hit-регион, а её layout slot обязан остаться потреблённым —
 * иначе вторая кнопка займёт slot надписи и потеряет геометрию.
 */
static int test_fill_zero_height_in_auto_box(void) {
	FormaWindow *window = forma_test_window("FormaGUI zero FILL label");
	if (!window) return 10;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *column = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *above = forma_button_create(window, forma_button_config(
		.text = forma_string("ABOVE"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.on_click = on_button_click
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("FILL"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *below = forma_button_create(window, forma_button_config(
		.text = forma_string("BELOW"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.on_click = on_button_click
	));
	if (!root || !column || !above || !label || !below ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, column) || !forma_widget_add(column, above) ||
		!forma_widget_add(column, label) || !forma_widget_add(column, below)) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_render(window);
	int ok = window->hit_region_count == 4 &&
		window->hit_regions[2].y == 0.0f && window->hit_regions[2].height == 40.0f &&
		window->hit_regions[3].y == 40.0f && window->hit_regions[3].height == 40.0f &&
		window->hit_regions[3].width == 800.0f &&
		forma_test_regions_finite(window);
	if (!ok) {
		fprintf(stderr, "zero FILL label: count=%zu above=(%.2f,%.2f) below=(%.2f,%.2f %.2fx%.2f)\n",
			window->hit_region_count,
			window->hit_regions[2].y, window->hit_regions[2].height,
			window->hit_region_count > 3 ? window->hit_regions[3].y : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].height : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].width : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].x : -1.0f);
		forma_window_destroy(window);
		return 12;
	}

	/* Повторный кадр не должен смещать геометрию или накапливать состояние. */
	forma_window_render(window);
	ok = window->hit_region_count == 4 &&
		window->hit_regions[2].y == 0.0f && window->hit_regions[3].y == 40.0f;
	forma_window_destroy(window);
	return ok ? 0 : 13;
}

/*
 * Нулевая ширина при ненулевой высоте: FILL-надпись выдавливается из
 * горизонтального бокса двумя FIXED-кнопками. RIGHT-выравнивание — худший
 * случай (nk_widget_text не обрезает label.w вправо при нулевой ширине).
 */
static int test_zero_width_label(void) {
	FormaWindow *window = forma_test_window("FormaGUI zero width label");
	if (!window) return 20;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *row = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *left = forma_button_create(window, forma_button_config(
		.text = forma_string("L"), .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fill()
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("SQUEEZED"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_RIGHT
	));
	FormaWidget *right = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fill()
	));
	if (!root || !row || !left || !label || !right ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, row) || !forma_widget_add(row, left) ||
		!forma_widget_add(row, label) || !forma_widget_add(row, right)) {
		forma_window_destroy(window);
		return 21;
	}

	forma_window_render(window);
	int ok = window->hit_region_count == 4 &&
		window->hit_regions[2].width == 400.0f &&
		window->hit_regions[3].x == 400.0f && window->hit_regions[3].width == 400.0f &&
		forma_test_regions_finite(window);
	if (!ok) {
		fprintf(stderr, "zero width label: count=%zu right=(%.2f,%.2f %.2fx%.2f)\n",
			window->hit_region_count,
			window->hit_region_count > 3 ? window->hit_regions[3].x : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].y : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].width : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].height : -1.0f);
		forma_window_destroy(window);
		return 22;
	}
	forma_window_destroy(window);
	return 0;
}

/*
 * Переход 0 -> positive -> 0: FILL-надпись в боксе с FIXED высотой получает
 * площадь, затем теряет её и возвращает. Геометрия кнопки-соседа должна быть
 * идентичной до и после цикла.
 */
static int test_zero_positive_zero_transition(void) {
	FormaWindow *window = forma_test_window("FormaGUI zero positive zero");
	if (!window) return 30;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *column = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *above = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("T"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *below = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !column || !above || !label || !below ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, column) || !forma_widget_add(column, above) ||
		!forma_widget_add(column, label) || !forma_widget_add(column, below)) {
		forma_window_destroy(window);
		return 31;
	}

	/* 0: AUTO-подобная компоновка — FILL зажат двумя FIXED по 40. */
	forma_window_render(window);
	if (window->hit_region_count != 4) {
		forma_window_destroy(window);
		return 32;
	}

	/* positive: контейнер выше — FILL получает 120. */
	if (!forma_box_set(column, forma_box_config(.size.height = forma_size_fixed(200.0f)))) {
		forma_window_destroy(window);
		return 33;
	}
	forma_window_render(window);
	int ok = window->hit_region_count == 5 &&
		window->hit_regions[3].y == 40.0f && window->hit_regions[3].height == 120.0f &&
		window->hit_regions[4].y == 160.0f;
	if (!ok) {
		fprintf(stderr, "transition positive: count=%zu label=(%.2f,%.2f) below y=%.2f\n",
			window->hit_region_count,
			window->hit_region_count > 3 ? window->hit_regions[3].y : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].height : -1.0f,
			window->hit_region_count > 4 ? window->hit_regions[4].y : -1.0f);
		forma_window_destroy(window);
		return 34;
	}

	/* 0: обратно. */
	if (!forma_box_set(column, forma_box_config(.size.height = forma_size_fixed(80.0f)))) {
		forma_window_destroy(window);
		return 35;
	}
	forma_window_render(window);
	ok = window->hit_region_count == 4 &&
		window->hit_regions[2].y == 0.0f && window->hit_regions[3].y == 40.0f &&
		window->hit_regions[3].height == 40.0f;
	if (!ok) {
		fprintf(stderr, "transition back to zero: count=%zu below=(%.2f,%.2f)\n",
			window->hit_region_count,
			window->hit_region_count > 3 ? window->hit_regions[3].y : -1.0f,
			window->hit_region_count > 3 ? window->hit_regions[3].height : -1.0f);
		forma_window_destroy(window);
		return 36;
	}

	forma_window_destroy(window);
	return 0;
}

/*
 * Нулевые интерактивные виджеты: FIXED height = 0 в вертикальном боксе.
 * Ни один не должен публиковать hit-регион (значит, недоступен мыши) и ни
 * один callback не должен сработать; соседняя кнопка обязана сохранить
 * собственный slot и геометрию.
 */
static int test_zero_interactive_column(void) {
	g_button_clicks = g_checkbox_changes = g_input_changes = g_slider_changes = 0;
	FormaWindow *window = forma_test_window("FormaGUI zero interactive column");
	if (!window) return 40;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *column = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.on_click = on_button_click
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.placeholder = forma_string("PLACEHOLDER"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.on_change = on_input_change
	));
	const char *items[] = {"one", "two"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.checked = forma_bool(true), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.on_change = on_checkbox_change
	));
	FormaWidget *switcher = forma_switch_create(window, forma_switch_config(
		.checked = forma_bool(false), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(10.0f), .value = forma_float(5.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.on_change = on_slider_change
	));
	FormaWidget *progress = forma_progress_create(window, forma_progress_config(
		.value = forma_float(0.5f), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("L"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	FormaWidget *separator = forma_separator_create(window, forma_separator_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)
	));
	FormaWidget *healthy = forma_button_create(window, forma_button_config(
		.text = forma_string("OK"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !column || !button || !input || !spinner || !checkbox || !switcher ||
		!slider || !progress || !label || !separator || !healthy ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, column) ||
		!forma_widget_add(column, button) || !forma_widget_add(column, input) ||
		!forma_widget_add(column, spinner) || !forma_widget_add(column, checkbox) ||
		!forma_widget_add(column, switcher) || !forma_widget_add(column, slider) ||
		!forma_widget_add(column, progress) || !forma_widget_add(column, label) ||
		!forma_widget_add(column, separator) || !forma_widget_add(column, healthy)) {
		forma_window_destroy(window);
		return 41;
	}

	forma_window_render(window);
	int ok = window->hit_region_count == 3 &&
		window->hit_regions[2].y == 0.0f && window->hit_regions[2].height == 40.0f &&
		forma_test_regions_finite(window) &&
		g_button_clicks == 0 && g_checkbox_changes == 0 &&
		g_input_changes == 0 && g_slider_changes == 0;
	if (!ok) {
		fprintf(stderr, "zero interactive column: count=%zu ok=(%.2f,%.2f) clicks=%d changes=%d/%d/%d\n",
			window->hit_region_count,
			window->hit_region_count > 2 ? window->hit_regions[2].y : -1.0f,
			window->hit_region_count > 2 ? window->hit_regions[2].height : -1.0f,
			g_button_clicks, g_checkbox_changes, g_input_changes, g_slider_changes);
		forma_window_destroy(window);
		return 42;
	}

	forma_window_render(window);
	ok = window->hit_region_count == 3 && window->hit_regions[2].y == 0.0f;
	forma_window_destroy(window);
	return ok ? 0 : 43;
}

/*
 * Нулевая ширина интерактивных виджетов в горизонтальном боксе: то же
 * требование по главной оси.
 */
static int test_zero_interactive_row(void) {
	FormaWindow *window = forma_test_window("FormaGUI zero interactive row");
	if (!window) return 50;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *row = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(0.0f), .size.height = forma_size_fill()
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.placeholder = forma_string("PH"), .size.width = forma_size_fixed(0.0f), .size.height = forma_size_fill()
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("L"), .size.width = forma_size_fixed(0.0f), .size.height = forma_size_fill()
	));
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(0.0f), .size.height = forma_size_fill()
	));
	FormaWidget *healthy = forma_button_create(window, forma_button_config(
		.text = forma_string("OK"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fill()
	));
	if (!root || !row || !button || !input || !label || !checkbox || !healthy ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, row) ||
		!forma_widget_add(row, button) || !forma_widget_add(row, input) ||
		!forma_widget_add(row, label) || !forma_widget_add(row, checkbox) ||
		!forma_widget_add(row, healthy)) {
		forma_window_destroy(window);
		return 51;
	}

	forma_window_render(window);
	int ok = window->hit_region_count == 3 &&
		window->hit_regions[2].x == 0.0f && window->hit_regions[2].width == 100.0f &&
		window->hit_regions[2].height == 30.0f &&
		forma_test_regions_finite(window);
	if (!ok) {
		fprintf(stderr, "zero interactive row: count=%zu ok=(%.2f,%.2f %.2fx%.2f)\n",
			window->hit_region_count,
			window->hit_region_count > 2 ? window->hit_regions[2].x : -1.0f,
			window->hit_region_count > 2 ? window->hit_regions[2].y : -1.0f,
			window->hit_region_count > 2 ? window->hit_regions[2].width : -1.0f,
			window->hit_region_count > 2 ? window->hit_regions[2].height : -1.0f);
		forma_window_destroy(window);
		return 52;
	}
	forma_window_destroy(window);
	return 0;
}

/*
 * Вложенные контейнеры: бокс с нулевой высотой внутри бокса с нулевой высотой.
 * Traversal не должен ломаться, ни один вложенный виджет не публикует регион,
 * а следующий sibling нулевого контейнера сохраняет slot.
 */
static int test_nested_zero_containers(void) {
	FormaWindow *window = forma_test_window("FormaGUI nested zero containers");
	if (!window) return 60;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *outer = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *buried = forma_button_create(window, forma_button_config(
		.text = forma_string("X"), .size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(10.0f)
	));
	FormaWidget *after = forma_button_create(window, forma_button_config(
		.text = forma_string("AFTER"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !outer || !inner || !buried || !after ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, outer) || !forma_widget_add(outer, inner) ||
		!forma_widget_add(inner, buried) || !forma_widget_add(root, after)) {
		forma_window_destroy(window);
		return 61;
	}

	forma_window_render(window);
	int ok = window->hit_region_count == 2 &&
		window->hit_regions[1].y == 0.0f && window->hit_regions[1].height == 40.0f &&
		forma_test_regions_finite(window);
	if (!ok) {
		fprintf(stderr, "nested zero containers: count=%zu after=(%.2f,%.2f)\n",
			window->hit_region_count,
			window->hit_region_count > 1 ? window->hit_regions[1].y : -1.0f,
			window->hit_region_count > 1 ? window->hit_regions[1].height : -1.0f);
		forma_window_destroy(window);
		return 62;
	}

	forma_window_render(window);
	ok = window->hit_region_count == 2 && window->hit_regions[1].y == 0.0f;
	forma_window_destroy(window);
	return ok ? 0 : 63;
}

int forma_test_entry_test_zero_size(int argc, char **argv) {
    (void)argc; (void)argv;
	int result = test_fill_zero_height_in_auto_box();
	if (result) return result;
	result = test_zero_width_label();
	if (result) return result;
	result = test_zero_positive_zero_transition();
	if (result) return result;
	result = test_zero_interactive_column();
	if (result) return result;
	result = test_zero_interactive_row();
	if (result) return result;
	result = test_nested_zero_containers();
	if (result) return result;
	puts("OK zero-size: FILL label in AUTO box, zero width label, 0->positive->0, zero interactive column/row, nested zero containers");
	return 0;
}
