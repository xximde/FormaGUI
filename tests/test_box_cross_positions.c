#include <float.h>
#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Позиционные hint'ы детей Box по поперечной оси: явные PX/PERCENT/CENTER,
 * default CENTER для unset, игнорирование позиции у FILL-ребёнка и
 * игнорирование main-axis hint'а (main раскладывает курсор Box).
 * Горизонтальный Box проверяет тот же путь с cross = height.
 */
static int test_box_cross_positions(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI Box cross-axis positions"),
		.width = 800,
		.height = 600
	));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *unset = forma_button_create(window, forma_button_config(
		.text = forma_string("UNSET"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *px = forma_button_create(window, forma_button_config(
		.text = forma_string("PX"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *percent = forma_button_create(window, forma_button_config(
		.text = forma_string("PERCENT"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *center = forma_button_create(window, forma_button_config(
		.text = forma_string("CENTER"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *fill = forma_button_create(window, forma_button_config(
		.text = forma_string("FILL"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *hbox = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *hbox_child = forma_button_create(window, forma_button_config(
		.text = forma_string("H"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(30.0f)
	));
	if (!root || !unset || !px || !percent || !center || !fill || !hbox || !hbox_child ||
		!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 11;
	}
	/* Main-axis hint px(999) обязан игнорироваться: vertical Box кладёт детей курсором. */
	if (!forma_widget_set_position(px, forma_pos_px(0.0f), forma_pos_px(999.0f)) ||
		!forma_widget_set_position(percent, forma_pos_percent(0.5f), forma_pos_px(999.0f)) ||
		!forma_widget_set_position(center, forma_pos_center(0.25f), forma_pos_px(999.0f)) ||
		!forma_widget_set_position(fill, forma_pos_px(123.0f), forma_pos_px(999.0f)) ||
		!forma_widget_set_position(hbox_child, forma_pos_px(0.0f), forma_pos_center(0.5f))) {
		forma_window_destroy(window);
		return 12;
	}
	if (!forma_widget_add(root, unset) || !forma_widget_add(root, px) ||
		!forma_widget_add(root, percent) || !forma_widget_add(root, center) ||
		!forma_widget_add(root, fill) || !forma_widget_add(root, hbox) ||
		!forma_widget_add(hbox, hbox_child)) {
		forma_window_destroy(window);
		return 13;
	}

	forma_window_render(window);
	if (window->hit_region_count != 8) {
		fprintf(stderr, "region count %zu != 8\n", window->hit_region_count);
		forma_window_destroy(window);
		return 14;
	}
	const FormaPlatformHitRegion *r_unset = &window->hit_regions[1];
	const FormaPlatformHitRegion *r_px = &window->hit_regions[2];
	const FormaPlatformHitRegion *r_percent = &window->hit_regions[3];
	const FormaPlatformHitRegion *r_center = &window->hit_regions[4];
	const FormaPlatformHitRegion *r_fill = &window->hit_regions[5];
	const FormaPlatformHitRegion *r_hbox = &window->hit_regions[6];
	const FormaPlatformHitRegion *r_hbox_child = &window->hit_regions[7];

	int ok = 1;
	if (r_unset->x != 350.0f || r_unset->width != 100.0f) { ok = 0; }
	if (r_px->x != 0.0f || r_px->width != 100.0f) { ok = 0; }
	if (r_percent->x != 400.0f || r_percent->width != 100.0f) { ok = 0; }
	if (r_center->x != 150.0f || r_center->width != 100.0f) { ok = 0; }
	/*
	 * FILL-ребёнок с явной позицией px(123): slot остаётся полной шириной
	 * области (800) и сдвигается, а hit-region публикует только видимую
	 * часть (клип по группе): 800 - 123 = 677. Форма slot не урезает.
	 */
	if (r_fill->x != 123.0f || r_fill->width != 677.0f) { ok = 0; }
	FormaRect fill_bounds = {0};
	if (!forma_widget_get_bounds(fill, &fill_bounds) ||
		fill_bounds.x != 123.0f || fill_bounds.y != 240.0f ||
		fill_bounds.width != 800.0f || fill_bounds.height != 60.0f) {
		ok = 0;
		fprintf(stderr, "fill bounds: valid=%d (%.2f,%.2f,%.2f,%.2f)\n",
			forma_widget_get_bounds(fill, &fill_bounds),
			fill_bounds.x, fill_bounds.y, fill_bounds.width, fill_bounds.height);
	}
	FormaRect percent_bounds = {0};
	if (!forma_widget_get_bounds(percent, &percent_bounds) ||
		percent_bounds.x != 400.0f || percent_bounds.y != 120.0f ||
		percent_bounds.width != 100.0f || percent_bounds.height != 60.0f) { ok = 0; }
	if (r_hbox->y != 300.0f || r_hbox->height != 60.0f || r_hbox->width != 800.0f) { ok = 0; }
	if (r_hbox_child->x != 0.0f || r_hbox_child->y != 315.0f ||
		r_hbox_child->width != 100.0f || r_hbox_child->height != 30.0f) { ok = 0; }
	/* Main-axis cursor: строки идут 0, 60, 120, 180, 240 независимо от hint'ов. */
	float ys[5] = {
		r_unset->y, r_px->y, r_percent->y, r_center->y, r_fill->y
	};
	for (int i = 0; i < 5; i++) {
		if (ys[i] != 60.0f * (float)i) ok = 0;
	}
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (!isfinite(region->x) || !isfinite(region->y) ||
			!isfinite(region->width) || !isfinite(region->height)) ok = 0;
	}
	if (!ok) {
		fprintf(stderr,
			"cross positions: unset=(%.2f,%.2f,%.2f) px=(%.2f,%.2f) percent=(%.2f,%.2f) "
			"center=(%.2f,%.2f) fill=(%.2f,%.2f) hbox=(%.2f,%.2f,%.2f) hchild=(%.2f,%.2f,%.2f,%.2f)\n",
			r_unset->x, r_unset->y, r_unset->width,
			r_px->x, r_px->width, r_percent->x, r_percent->width,
			r_center->x, r_center->width, r_fill->x, r_fill->width,
			r_hbox->y, r_hbox->height, r_hbox->width,
			r_hbox_child->x, r_hbox_child->y, r_hbox_child->width, r_hbox_child->height);
	}
	forma_window_destroy(window);
	return ok ? 0 : 15;
}

int forma_test_entry_test_box_cross_positions(int argc, char **argv) {
    (void)argc; (void)argv;
	int status = test_box_cross_positions();
	if (status) return status;
	printf("box cross-axis positions: OK\n");
	return 0;
}
