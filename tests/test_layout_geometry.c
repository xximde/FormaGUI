#include <math.h>
#include <float.h>
#include <limits.h>
#include <stdio.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static int is_integer(float value) {
	return isfinite(value) && value == (float)(int)value;
}

/*
 * Offset прокрутки — источник истины в FormaScrollState контейнера; инъекция
 * для тестов выполняется прямой записью логического offset (внутренний
 * тестовый доступ forma_box_scroll/forma_float_scroll). enter() следующего
 * кадра синхронизирует native-представление до открытия group, поэтому
 * смещение видимо в первом же кадре.
 */
static void forma_test_inject_offset(FormaWidget *scroller, bool as_box, float offset_y) {
	FormaScrollState *state = as_box ? forma_box_scroll(scroller) : forma_float_scroll(scroller);
	state->offset.y = offset_y;
}

static void forma_test_row_y(const FormaWindow *window, float *out, int count) {
	for (int i = 0; i < count; i++) out[i] = window->hit_regions[2 + i].y;
}

static int forma_test_rows_at(const FormaWindow *window, const float *expected, int count) {
	if (window->hit_region_count != (size_t)(count + 2)) return 0;
	for (int i = 0; i < count; i++) if (window->hit_regions[2 + i].y != expected[i]) return 0;
	return 1;
}

static int forma_test_regions_finite(const FormaWindow *window) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (!isfinite(region->x) || !isfinite(region->y) || !isfinite(region->width) || !isfinite(region->height)) return 0;
		if (region->x < (float)INT_MIN || region->x > (float)INT_MAX || region->y < (float)INT_MIN || region->y > (float)INT_MAX) return 0;
	}
	return 1;
}

/*
 * B5: прокрученный scrollable-контейнер, переведённый в scrollable = false,
 * не должен сохранять смещение: отключение сбрасывает offset в ноль, а
 * sync_native() в enter() следующего кадра переносит сброс в placement.
 * Сценарий одинаков для Box и FloatLayout.
 */
static int test_scrollable_toggle_clears_group_offset(bool as_box, int code_base) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI B5 group offset reset"), .width = 800, .height = 600
	));
	if (!window) return code_base + 0;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = as_box ?
		forma_box_create(window, forma_box_config(
			.direction = FORMA_DIRECTION_VERTICAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			.scrollable = forma_bool(true)
		)) :
		forma_float_create(window, forma_float_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f),
			.scrollable = forma_bool(true)
		));
	FormaWidget *rows[4] = {0};
	for (int i = 0; i < 4; i++) rows[i] = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!root || !scroller || !rows[0] || !rows[1] || !rows[2] || !rows[3] ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, scroller)) {
		forma_window_destroy(window);
		return code_base + 2;
	}
	for (int i = 0; i < 4; i++) {
		/* Box раскладывает children сам, Float требует явных координат. */
		if (!as_box && !forma_widget_set_position(rows[i], forma_pos_px(0.0f), forma_pos_px(60.0f * (float)i))) {
			forma_window_destroy(window);
			return code_base + 3;
		}
		if (!forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return code_base + 3;
		}
	}

	float base[4] = {0};
	forma_window_render(window);
	if (window->hit_region_count != 6) {
		forma_window_destroy(window);
		return code_base + 4;
	}
	forma_test_row_y(window, base, 4);

	forma_test_inject_offset(scroller, as_box, 20.0f);
	forma_window_render(window);

	/* Смещение должно применяться к content: строки 1..3 сдвигаются ровно на 20. */
	if (window->hit_region_count != 6 ||
		window->hit_regions[3].y != base[1] - 20.0f ||
		window->hit_regions[4].y != base[2] - 20.0f ||
		window->hit_regions[5].y != base[3] - 20.0f) {
		fprintf(stderr, "B5 precondition not observable: offset 20 did not scroll rows (y=%.2f/%.2f/%.2f expected %.2f/%.2f/%.2f)\n",
			window->hit_region_count >= 4 ? window->hit_regions[3].y : 0.0f,
			window->hit_region_count >= 5 ? window->hit_regions[4].y : 0.0f,
			window->hit_region_count >= 6 ? window->hit_regions[5].y : 0.0f,
			base[1] - 20.0f, base[2] - 20.0f, base[3] - 20.0f);
		forma_window_destroy(window);
		return code_base + 5;
	}

	bool applied = as_box ?
		forma_box_set(scroller, forma_box_config(.scrollable = forma_bool(false))) :
		forma_float_set(scroller, forma_float_config(.scrollable = forma_bool(false)));
	if (!applied) {
		forma_window_destroy(window);
		return code_base + 6;
	}
	forma_window_render(window);
	if (!forma_test_rows_at(window, base, 4)) {
		fprintf(stderr, "stale group offset after scrollable=true -> false: rows y=%.2f/%.2f/%.2f/%.2f expected %.2f/%.2f/%.2f/%.2f\n",
			window->hit_region_count >= 3 ? window->hit_regions[2].y : 0.0f,
			window->hit_region_count >= 4 ? window->hit_regions[3].y : 0.0f,
			window->hit_region_count >= 5 ? window->hit_regions[4].y : 0.0f,
			window->hit_region_count >= 6 ? window->hit_regions[5].y : 0.0f,
			base[0], base[1], base[2], base[3]);
		forma_window_destroy(window);
		return code_base + 7;
	}
	/* Offset остаётся сброшенным и в последующих frames. */
	forma_window_render(window);
	if (!forma_test_rows_at(window, base, 4) || !forma_test_regions_finite(window)) {
		forma_window_destroy(window);
		return code_base + 8;
	}

	forma_window_destroy(window);
	return 0;
}

/*
 * B4: виртуальная высота layout space Box ограничена так же, как у Float,
 * чтобы накопленные высоты оставались в int-домене внутренних вычислений
 * Nuklear. Без ограничения overflow искажает placement и портит последующие
 * frames.
 */
static int test_box_huge_extent_keeps_group_offset(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI B4 scroll extent clamp"), .width = 800, .height = 600
	));
	if (!window) return 30;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return 31;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *first = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *second = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(60.0f)
	));
	/* LAY-42: высота вне домена кастов Nuklear — слот небезопасен, контейнер
	 * обнуляет его ДО учёта extent: такой ребёнок не создаёт scroll-ёмкость
	 * (ранее extent строился через UB-cast и курсор уезжал на 3e9). */
	FormaWidget *huge = forma_button_create(window, forma_button_config(
		.text = forma_string("H"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(3000000000.0f)
	));
	if (!root || !scroller || !first || !second || !huge ||
		!forma_window_set_root(window, root) || !forma_widget_add(root, scroller) ||
		!forma_widget_add(scroller, first) || !forma_widget_add(scroller, second) ||
		!forma_widget_add(scroller, huge)) {
		forma_window_destroy(window);
		return 32;
	}

	forma_window_render(window);
	if (window->hit_region_count != 4) {
		forma_window_destroy(window);
		return 33;
	}
	float base_second = window->hit_regions[3].y;

	forma_test_inject_offset(scroller, true, 20.0f);
	forma_window_render(window);
	/* Ёмкости нет (scroll_max = 0): offset клампится в ноль, позиции
	 * стабильны, регион небезопасного ребёнка не публикуется. */
	if (window->hit_region_count != 4 || window->hit_regions[3].y != base_second ||
		!forma_test_regions_finite(window)) {
		fprintf(stderr, "huge Box extent escaped the swallowed slot: count=%zu second y=%.2f expected %.2f\n",
			window->hit_region_count,
			window->hit_region_count >= 4 ? window->hit_regions[3].y : 0.0f,
			base_second);
		forma_window_destroy(window);
		return 34;
	}

	/* Детерминированность последующих frames: extent не накапливает ошибку. */
	forma_window_render(window);
	if (window->hit_region_count != 4 || window->hit_regions[3].y != base_second ||
		!forma_test_regions_finite(window)) {
		fprintf(stderr, "swallowed Box extent drifted the group offset in the next frame: count=%zu second y=%.2f expected %.2f\n",
			window->hit_region_count,
			window->hit_region_count >= 4 ? window->hit_regions[3].y : 0.0f,
			base_second);
		forma_window_destroy(window);
		return 35;
	}

	forma_window_destroy(window);
	return 0;
}

static int test_float_positions_and_auto_measure(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI FormaPos regression"),
		.width = 800,
		.height = 600
	));
	if (!window) return 10;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return 11;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *frame = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(220.0f)
	));
	FormaWidget *percent = forma_button_create(window, forma_button_config(
		.text = forma_string("PERCENT"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *center = forma_button_create(window, forma_button_config(
		.text = forma_string("CENTER"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *end = forma_button_create(window, forma_button_config(
		.text = forma_string("END"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *fill = forma_button_create(window, forma_button_config(
		.text = forma_string("FILL"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *fill_center_end = forma_button_create(window, forma_button_config(
		.text = forma_string("FILL CENTER END"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *center_start = forma_button_create(window, forma_button_config(
		.text = forma_string("CENTER ZERO"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *huge = forma_button_create(window, forma_button_config(
		.text = forma_string("OFFSCREEN"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	/* OUTSET: начало child на value за концевым краем area (этап 7 FloatWin);
	 * child_size не участвует. Положительный outset (вне области) в float-
	 * группе невидим — клип группы режет hit-регион целиком, поэтому формула
	 * area + value проверяется отрицательным значением (внутрь): x = 400-60 =
	 * 340, правый край 440 клипится границей frame → видимая ширина 60.
	 * Позитивный случай проверяется нативно в test_floatwin_geometry. */
	FormaWidget *outset = forma_button_create(window, forma_button_config(
		.text = forma_string("OUTSET"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(32.0f)
	));
	FormaWidget *auto_a = forma_float_create(window, NULL);
	FormaWidget *auto_b = forma_float_create(window, NULL);
	FormaWidget *auto_c = forma_float_create(window, NULL);
	FormaWidget *auto_child_a = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *auto_child_b = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *auto_child_c = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaPos stored_x = {0}, stored_y = {0};
	if (!root || !frame || !percent || !center || !end || !fill || !fill_center_end || !center_start || !huge || !outset ||
		!auto_a || !auto_b || !auto_c || !auto_child_a || !auto_child_b || !auto_child_c ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, frame) || !forma_widget_add(root, auto_a) ||
		!forma_widget_add(root, auto_b) || !forma_widget_add(root, auto_c) ||
		!forma_widget_set_position(percent, forma_pos_percent(0.5f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(center, forma_pos_center(0.5f), forma_pos_px(40.0f)) ||
		!forma_widget_set_position(end, forma_pos_center(1.0f), forma_pos_px(80.0f)) ||
		!forma_widget_set_position(fill, forma_pos_px(-40.0f), forma_pos_px(120.0f)) ||
		!forma_widget_set_position(fill_center_end, forma_pos_center(1.0f), forma_pos_px(200.0f)) ||
		!forma_widget_set_position(center_start, forma_pos_center(0.0f), forma_pos_px(160.0f)) ||
		/* LAY-03: FLT_MAX вне origin-домена Nuklear — сеттер отклоняет,
		 * позиция остаётся unset, widget регистрируется на natural-месте. */
		forma_widget_set_position(huge, forma_pos_px(FLT_MAX), forma_pos_px(FLT_MAX)) ||
		!forma_widget_set_position(outset, forma_pos_outset(-60.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(auto_child_a, forma_pos_px(-1000.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(auto_child_b, forma_pos_px(1000.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(auto_child_c, forma_pos_percent(2.0f), forma_pos_px(0.0f)) ||
		!forma_widget_get_position(percent, &stored_x, &stored_y) ||
		stored_x.mode != FORMA_POS_PERCENT || stored_x.value != 0.5f ||
		!forma_widget_add(frame, percent) || !forma_widget_add(frame, center) ||
		!forma_widget_add(frame, end) || !forma_widget_add(frame, fill) ||
		!forma_widget_add(frame, fill_center_end) || !forma_widget_add(frame, center_start) ||
		!forma_widget_add(frame, huge) || !forma_widget_add(frame, outset) || !forma_widget_add(auto_a, auto_child_a) ||
		!forma_widget_add(auto_b, auto_child_b) || !forma_widget_add(auto_c, auto_child_c)) {
		forma_window_destroy(window);
		return 12;
	}

	forma_window_render(window);
	if (window->hit_region_count != 13) {
		forma_window_destroy(window);
		return 13;
	}
	const FormaPlatformHitRegion *percent_region = &window->hit_regions[2];
	const FormaPlatformHitRegion *center_region = &window->hit_regions[3];
	const FormaPlatformHitRegion *end_region = &window->hit_regions[4];
	const FormaPlatformHitRegion *fill_region = &window->hit_regions[5];
	const FormaPlatformHitRegion *fill_center_end_region = &window->hit_regions[6];
	const FormaPlatformHitRegion *center_start_region = &window->hit_regions[7];
	const FormaPlatformHitRegion *outset_region = &window->hit_regions[9];
	const FormaPlatformHitRegion *auto_region_a = &window->hit_regions[10];
	const FormaPlatformHitRegion *auto_region_b = &window->hit_regions[11];
	const FormaPlatformHitRegion *auto_region_c = &window->hit_regions[12];
	int ok = percent_region->x == 400.0f && center_region->x == 350.0f &&
		end_region->x == 550.0f && fill_region->x == 200.0f &&
		fill_region->width == 360.0f &&
		fill_center_end_region->x == 400.0f && fill_center_end_region->width == 200.0f &&
		center_start_region->x == 200.0f && center_start_region->width == 50.0f &&
		outset_region->x == 540.0f && outset_region->width == 60.0f &&
		auto_region_a->x == auto_region_b->x &&
		auto_region_a->width == auto_region_b->width &&
		auto_region_a->height == auto_region_b->height &&
		auto_region_a->x == auto_region_c->x &&
		auto_region_a->width == auto_region_c->width &&
		auto_region_a->height == auto_region_c->height;
	if (!ok) {
		fprintf(stderr, "unexpected FormaPos geometry: percent x=%.2f center x=%.2f end x=%.2f fill=(%.2f,%.2f) outset=(%.2f,%.2f) auto=(%.2f,%.2f)/(%.2f,%.2f)\n",
			percent_region->x, center_region->x, end_region->x,
			fill_region->x, fill_region->width,
			outset_region->x, outset_region->width,
			auto_region_a->x, auto_region_a->width,
			auto_region_b->x, auto_region_b->width);
	}
	forma_window_destroy(window);
	return ok ? 0 : 14;
}

int forma_test_entry_test_layout_geometry(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI layout geometry regression"),
		.width = 800,
		.height = 600
	));
	if (!window) return 1;

	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return 2;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill(),
		.padding = forma_padding(0.5f),
		.spacing = forma_spacing(0.5f)
	));
	FormaWidget *square = forma_button_create(window, forma_button_config(
		.text = forma_string("A"),
		.size.width = forma_size_fixed(100.0f),
		.size.height = forma_size_auto(),
		.rounding = forma_rounding(0.0f)
	));
	FormaWidget *rounded = forma_button_create(window, forma_button_config(
		.text = forma_string("B"),
		.rounding = forma_rounding(8.0f)
	));
	FormaWidget *fill_a = forma_button_create(window, forma_button_config(
		.text = forma_string("C"),
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill()
	));
	FormaWidget *fill_b = forma_button_create(window, forma_button_config(
		.text = forma_string("D"),
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill()
	));
	FormaWidget *horizontal = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(),
		.size.height = forma_size_fixed(100.0f),
		.spacing = forma_spacing(2.0f)
	));
	FormaWidget *fixed_cross = forma_button_create(window, forma_button_config(
		.text = forma_string("E"),
		.size.width = forma_size_fixed(80.0f),
		.size.height = forma_size_fill()
	));
	FormaWidget *fill_main = forma_button_create(window, forma_button_config(
		.text = forma_string("F"),
		.size.width = forma_size_fill(),
		.size.height = forma_size_auto()
	));
	FormaPos saved_position = {0};
	if (!root || !square || !rounded || !fill_a || !fill_b || !horizontal ||
		!fixed_cross || !fill_main || !forma_window_set_root(window, root) ||
		!forma_widget_set_position(square, forma_pos_percent(0.25f), forma_pos_center(1.0f)) ||
		forma_widget_set_position(square, forma_pos_px(NAN), forma_pos_px(0.0f)) ||
		!forma_widget_get_position(square, &saved_position, NULL) ||
		saved_position.mode != FORMA_POS_PERCENT || saved_position.value != 0.25f ||
		!forma_widget_add(root, square) || !forma_widget_add(root, rounded) ||
		!forma_widget_add(root, fill_a) || !forma_widget_add(root, fill_b) ||
		!forma_widget_add(root, horizontal) ||
		!forma_widget_add(horizontal, fixed_cross) || !forma_widget_add(horizontal, fill_main)) {
		forma_window_destroy(window);
		return 3;
	}
	forma_window_render(window);
	if (window->hit_region_count != 8) {
		forma_window_destroy(window);
		return 4;
	}

	const FormaPlatformHitRegion *plain = &window->hit_regions[1];
	const FormaPlatformHitRegion *round = &window->hit_regions[2];
	const FormaPlatformHitRegion *vertical_fill_a = &window->hit_regions[3];
	const FormaPlatformHitRegion *vertical_fill_b = &window->hit_regions[4];
	const FormaPlatformHitRegion *horizontal_fixed = &window->hit_regions[6];
	const FormaPlatformHitRegion *horizontal_fill = &window->hit_regions[7];
	/* K3 (owner Q1): верхняя граница первой строки = padding 0.5, а не 0 —
	 * edge-snap округляет от нуля (0.5 → 1), как draw-list бэкенда; при
	 * прежнем int-truncate было 0. x = percent 0.25*799 = 199.75 → 200. */
	if ((int)(round->height - plain->height) != 16 || plain->x != 200.0f || plain->y != 1.0f ||
		fabsf((round->x + round->width * 0.5f) - 400.0f) > 1.0f ||
		!is_integer(plain->x) || !is_integer(plain->y) ||
		!is_integer(plain->width) || !is_integer(plain->height) ||
		!is_integer(round->x) || !is_integer(round->y) ||
		!is_integer(round->width) || !is_integer(round->height) ||
		fabsf(vertical_fill_a->height - vertical_fill_b->height) > 1.0f ||
		fabsf(vertical_fill_a->width - vertical_fill_b->width) > 1.0f ||
		horizontal_fixed->width != 80.0f || horizontal_fixed->height != 100.0f ||
		horizontal_fill->width <= horizontal_fixed->width ||
		horizontal_fill->x < horizontal_fixed->x + horizontal_fixed->width + 2.0f) {
		fprintf(stderr, "unexpected button geometry: plain=(%.2f,%.2f %.2fx%.2f) round=(%.2f,%.2f %.2fx%.2f)\n",
			plain->x, plain->y, plain->width, plain->height,
			round->x, round->y, round->width, round->height);
		forma_window_destroy(window);
		return 5;
	}

	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(100.0f),
		.size.height = forma_size_fixed(80.0f)
	));
	FormaWidget *placed = forma_button_create(window, forma_button_config(.text = forma_string("P")));
	FormaPos x = {0}, y = {0};
	if (!floating || !placed || !forma_widget_add(root, floating) ||
		!forma_widget_set_position(placed, forma_pos_px(12.25f), forma_pos_px(7.5f)) ||
		!forma_widget_add(floating, placed) ||
		!forma_widget_get_position(placed, &x, &y) ||
		x.mode != FORMA_POS_PX || x.value != 12.25f || y.mode != FORMA_POS_PX || y.value != 7.5f ||
		!forma_widget_detach(placed) ||
		!forma_widget_get_position(placed, &x, &y) ||
		x.mode != FORMA_POS_PX || x.value != 12.25f || y.mode != FORMA_POS_PX || y.value != 7.5f ||
		!forma_widget_attach(placed) ||
		!forma_widget_get_position(placed, &x, &y) ||
		x.mode != FORMA_POS_PX || x.value != 12.25f || y.mode != FORMA_POS_PX || y.value != 7.5f) {
		forma_window_destroy(window);
		return 6;
	}
	forma_tree_mutation_scope_begin(&window->tree);
	bool deferred_delete_ok = forma_widget_delete(placed) &&
		forma_widget_get_position(placed, &x, &y) &&
		x.mode == FORMA_POS_PX && x.value == 12.25f;
	forma_tree_mutation_scope_end(&window->tree);
	if (!deferred_delete_ok) {
		forma_window_destroy(window);
		return 7;
	}

	forma_window_destroy(window);
	int float_result = test_float_positions_and_auto_measure();
	if (float_result) return float_result;
	int offset_result = test_scrollable_toggle_clears_group_offset(true, 20);
	if (offset_result) return offset_result;
	int float_offset_result = test_scrollable_toggle_clears_group_offset(false, 40);
	if (float_offset_result) return float_offset_result;
	int extent_result = test_box_huge_extent_keeps_group_offset();
	if (extent_result) return extent_result;
	puts("OK FormaPos math, AUTO independence, FILL sizing, safe bounds, widget lifecycle, Box/Float group offset reset, Box scroll extent clamp");
	return 0;
}
