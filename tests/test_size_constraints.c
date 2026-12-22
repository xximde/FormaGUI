/*
 * Семантические тесты ограничений размера min/max и ограниченного FILL.
 *
 * Каждая числовая строка обязательной таблицы распределения воспроизводится
 * реальным окном: root → inner Box фиксированной ширины R → N FILL-кнопок,
 * затем проверяются ширины hit-регионов (hit bounds обрезаются Nuklear до int,
 * поэтому допуск 1.0px). Отдельно покрываются: дефицит (минимумы не помещаются),
 * клампинг FIXED/AUTO, вклад min FILL-ребёнка в intrinsic parent (M2),
 * FloatLayout, вложенность, частичные обновления и валидация API.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static FormaWindow *test_make_window(const char *title) {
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

/*
 * root (vertical fill/fill, padding/spacing 0) -> inner (horizontal,
 * width = R, height = 100) -> count FILL-кнопок с main-axis min/max.
 * Отрицательное значение означает "ограничение не задано".
 */
static int test_build_fill_scenario(FormaWindow **out_window, float r, const float *mins, const float *maxs, int count) {
	FormaWindow *window = test_make_window("FormaGUI FILL split");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(r), .size.height = forma_size_fixed(100.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !inner || !forma_window_set_root(window, root) || !forma_widget_add(root, inner)) {
		forma_window_destroy(window);
		return 2;
	}

	for (int i = 0; i < count; i++) {
		FormaWidget *button = forma_button_create(window, forma_button_config(
			.text = forma_string("F"),
			.size.width = forma_size_fill(),
			.size.height = forma_size_fixed(40.0f),
			.constraints.min_width = mins[i] >= 0.0f ? forma_metric(mins[i]) : (FormaMetric){0},
			.constraints.max_width = maxs[i] >= 0.0f ? forma_metric(maxs[i]) : (FormaMetric){0},
			.rounding = forma_rounding(0.0f)
		));
		if (!button || !forma_widget_add(inner, button)) {
			forma_window_destroy(window);
			return 3;
		}
	}

	*out_window = window;
	return 0;
}

static int test_fill_split(int code_base, float r, const float *mins, const float *maxs, const float *expected, int count) {
	FormaWindow *window = NULL;
	int build = test_build_fill_scenario(&window, r, mins, maxs, count);
	if (build) return code_base + build - 1;

	forma_window_render(window);
	if (window->hit_region_count != (size_t)(count + 2)) {
		forma_window_destroy(window);
		return code_base + 4;
	}
	for (int i = 0; i < count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[2 + i];
		if (fabsf(region->width - expected[i]) > 1.0f) {
			fprintf(stderr, "FILL split r=%.1f child %d: expected width %.3f, got %.3f\n",
				r, i, expected[i], region->width);
			forma_window_destroy(window);
			return code_base + 5;
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* Дефицит: R=150, min 100 + min 100 -> каждый держит свой min, второй child
 * начинается с x=100 (cursor дошёл до 100), а не со 150/2. */
static int test_fill_deficit_keeps_mins(int code_base) {
	FormaWindow *window = NULL;
	float mins[2] = {100.0f, 100.0f};
	float maxs[2] = {-1.0f, -1.0f};
	int build = test_build_fill_scenario(&window, 150.0f, mins, maxs, 2);
	if (build) return code_base + build - 1;

	forma_window_render(window);
	if (window->hit_region_count != 4) {
		forma_window_destroy(window);
		return code_base + 4;
	}
	const FormaPlatformHitRegion *first = &window->hit_regions[2];
	const FormaPlatformHitRegion *second = &window->hit_regions[3];
	/* inner центрируется в root по cross axis, поэтому advance относительный:
	 * второй child начинается ровно через 100 после первого (min сохранён). */
	if (first->width != 100.0f || second->x - first->x != 100.0f || second->height != 40.0f) {
		fprintf(stderr, "deficit: first=(%.2f,%.2f %.2fx%.2f) second.x=%.2f\n",
			first->x, first->y, first->width, first->height, second->x);
		forma_window_destroy(window);
		return code_base + 5;
	}

	forma_window_destroy(window);
	return 0;
}

/* M2: AUTO-Box поднимает высоту до min FILL-ребёнка, иначе parent не смог бы
 * гарантировать минимум. inner: vertical box width fill, height AUTO, внутри
 * кнопка FILL height c min_height 150 -> высота inner и кнопки = 150. */
static int test_fill_min_in_parent_measure(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI FILL min measure");
	if (!window) return code_base + 0;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("M"),
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill(),
		.constraints.min_height = forma_metric(150.0f),
		.rounding = forma_rounding(0.0f)
	));
	if (!root || !inner || !button || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, inner) || !forma_widget_add(inner, button)) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	if (window->hit_region_count != 3) {
		forma_window_destroy(window);
		return code_base + 2;
	}
	const FormaPlatformHitRegion *inner_region = &window->hit_regions[1];
	const FormaPlatformHitRegion *button_region = &window->hit_regions[2];
	if (inner_region->height != 150.0f || button_region->height != 150.0f) {
		fprintf(stderr, "M2: inner.h=%.2f button.h=%.2f\n", inner_region->height, button_region->height);
		forma_window_destroy(window);
		return code_base + 3;
	}

	forma_window_destroy(window);
	return 0;
}

/* FIXED и AUTO клампятся ограничениями после разрешения размера. */
static int test_fixed_and_auto_clamp(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI fixed/auto clamp");
	if (!window) return code_base + 0;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *fixed_min = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(40.0f),
		.constraints.min_width = forma_metric(100.0f), .rounding = forma_rounding(0.0f)
	));
	FormaWidget *fixed_max = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f),
		.constraints.max_width = forma_metric(120.0f), .rounding = forma_rounding(0.0f)
	));
	FormaWidget *auto_min = forma_label_create(window, forma_label_config(
		.text = forma_string("A"), .constraints.min_width = forma_metric(200.0f)
	));
	FormaWidget *auto_max = forma_label_create(window, forma_label_config(
		.text = forma_string("AAAAAAAAAAAAAAAA"), .constraints.max_width = forma_metric(10.0f)
	));
	if (!root || !fixed_min || !fixed_max || !auto_min || !auto_max ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, fixed_min) || !forma_widget_add(root, fixed_max) ||
		!forma_widget_add(root, auto_min) || !forma_widget_add(root, auto_max)) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	if (window->hit_region_count != 5) {
		forma_window_destroy(window);
		return code_base + 2;
	}
	const FormaPlatformHitRegion *fixed_min_region = &window->hit_regions[1];
	const FormaPlatformHitRegion *fixed_max_region = &window->hit_regions[2];
	const FormaPlatformHitRegion *auto_min_region = &window->hit_regions[3];
	const FormaPlatformHitRegion *auto_max_region = &window->hit_regions[4];
	if (fixed_min_region->width != 100.0f || fixed_max_region->width != 120.0f ||
		auto_min_region->width != 200.0f || auto_max_region->width != 10.0f) {
		fprintf(stderr, "clamp: fixed_min.w=%.2f fixed_max.w=%.2f auto_min.w=%.2f auto_max.w=%.2f\n",
			fixed_min_region->width, fixed_max_region->width, auto_min_region->width, auto_max_region->width);
		forma_window_destroy(window);
		return code_base + 3;
	}

	forma_window_destroy(window);
	return 0;
}

/* FloatLayout: FILL-child получает доступную область, клампится min/max,
 * позиция (в т.ч. CENTER) разрешается уже по клампнутому размеру. */
static int test_float_constraints(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI float constraints");
	if (!window) return code_base + 0;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *clamped = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.constraints.max_width = forma_metric(500.0f), .rounding = forma_rounding(0.0f)
	));
	FormaWidget *pinned = forma_button_create(window, forma_button_config(
		.text = forma_string("P"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.constraints.min_width = forma_metric(300.0f), .constraints.max_width = forma_metric(300.0f),
		.rounding = forma_rounding(0.0f)
	));
	if (!root || !floating || !clamped || !pinned || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, floating) || !forma_widget_add(floating, clamped) ||
		!forma_widget_set_position(pinned, forma_pos_center(0.5f), forma_pos_px(50.0f)) ||
		!forma_widget_add(floating, pinned)) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	if (window->hit_region_count != 4) {
		forma_window_destroy(window);
		return code_base + 2;
	}
	const FormaPlatformHitRegion *clamped_region = &window->hit_regions[2];
	const FormaPlatformHitRegion *pinned_region = &window->hit_regions[3];
	/* CENTER(0.5) от 800 для ширины 300: x = 400 - 150 = 250. */
	if (clamped_region->width != 500.0f || clamped_region->x != 0.0f ||
		pinned_region->width != 300.0f || fabsf(pinned_region->x - 250.0f) > 1.0f) {
		fprintf(stderr, "float: clamped=(%.2f %.2f) pinned=(%.2f %.2f)\n",
			clamped_region->x, clamped_region->width, pinned_region->x, pinned_region->width);
		forma_window_destroy(window);
		return code_base + 3;
	}

	forma_window_destroy(window);
	return 0;
}

/* Вложенность: FILL-Box'ы распределяются с учётом min внешнего уровня. */
static int test_nested_fill(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI nested fill");
	if (!window) return code_base + 0;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *first = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.constraints.min_width = forma_metric(500.0f)
	));
	FormaWidget *second = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !first || !second || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, first) || !forma_widget_add(root, second)) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	if (window->hit_region_count != 3) {
		forma_window_destroy(window);
		return code_base + 2;
	}
	const FormaPlatformHitRegion *first_region = &window->hit_regions[1];
	const FormaPlatformHitRegion *second_region = &window->hit_regions[2];
	if (first_region->width != 500.0f || second_region->width != 300.0f || second_region->x != 500.0f) {
		fprintf(stderr, "nested: first.w=%.2f second=(%.2f %.2f)\n",
			first_region->width, second_region->x, second_region->width);
		forma_window_destroy(window);
		return code_base + 3;
	}

	forma_window_destroy(window);
	return 0;
}

/* API: частичное обновление, валидация против сохранённого состояния, clear. */
static int test_constraints_api(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI constraints api");
	if (!window) return code_base + 0;

	FormaWidget *button = forma_button_create(window, forma_button_config(.text = forma_string("C")));
	if (!button) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	FormaConstraints c = {0};
	if (!forma_widget_get_constraints(button, &c) || c.min_width.set || c.max_width.set ||
		c.min_height.set || c.max_height.set) {
		forma_window_destroy(window);
		return code_base + 2;
	}

	/* NULL-аргументы. */
	if (forma_widget_set_constraints(NULL, forma_constraints(.min_width = forma_metric(10.0f))) ||
		forma_widget_set_constraints(button, NULL) ||
		forma_widget_get_constraints(NULL, &c) ||
		forma_widget_get_constraints(button, NULL) ||
		forma_widget_clear_constraints(NULL)) {
		forma_window_destroy(window);
		return code_base + 3;
	}

	/* Недопустимые значения: отрицательные, NaN, бесконечность, min > max. */
	if (forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(-1.0f))) ||
		forma_widget_set_constraints(button, forma_constraints(.max_width = forma_metric(-1.0f))) ||
		forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(NAN))) ||
		forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(INFINITY))) ||
		forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f))) ||
		forma_widget_set_constraints(button, forma_constraints(.min_height = forma_metric(5.0f), .max_height = forma_metric(1.0f)))) {
		forma_window_destroy(window);
		return code_base + 4;
	}

	/* Неудачные вызовы не изменяют состояние. */
	if (!forma_widget_get_constraints(button, &c) || c.min_width.set || c.max_width.set ||
		c.min_height.set || c.max_height.set) {
		forma_window_destroy(window);
		return code_base + 5;
	}

	/* min == max и max == 0 допустимы. */
	if (!forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(120.0f), .max_width = forma_metric(120.0f))) ||
		!forma_widget_set_constraints(button, forma_constraints(.min_height = forma_metric(0.0f), .max_height = forma_metric(0.0f)))) {
		forma_window_destroy(window);
		return code_base + 6;
	}

	/* Частичное обновление: unset сохраняет прежнее. */
	if (!forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(30.0f)))) {
		forma_window_destroy(window);
		return code_base + 7;
	}
	if (!forma_widget_get_constraints(button, &c) || !c.min_width.set || c.min_width.value != 30.0f ||
		!c.max_width.set || c.max_width.value != 120.0f ||
		!c.min_height.set || c.min_height.value != 0.0f ||
		!c.max_height.set || c.max_height.value != 0.0f) {
		forma_window_destroy(window);
		return code_base + 8;
	}

	/* Частичное обновление против сохранённого: min 200 > max 120 -> отказ. */
	if (forma_widget_set_constraints(button, forma_constraints(.min_width = forma_metric(200.0f))) ||
		!forma_widget_get_constraints(button, &c) || c.min_width.value != 30.0f) {
		forma_window_destroy(window);
		return code_base + 9;
	}

	if (!forma_widget_clear_constraints(button) ||
		!forma_widget_get_constraints(button, &c) || c.min_width.set || c.max_width.set ||
		c.min_height.set || c.max_height.set) {
		forma_window_destroy(window);
		return code_base + 10;
	}

	forma_window_destroy(window);
	return 0;
}

/* Конфиги: невалидные ограничения отклоняют create; неудачный set не меняет
 * ни текст, ни ограничения (атомарность). */
static int test_config_validation(int code_base) {
	FormaWindow *window = test_make_window("FormaGUI constraints config");
	if (!window) return code_base + 0;

	if (forma_button_create(window, forma_button_config(.text = forma_string("X"), .constraints.min_width = forma_metric(-5.0f))) ||
		forma_button_create(window, forma_button_config(.text = forma_string("X"), .constraints.min_width = forma_metric(100.0f), .constraints.max_width = forma_metric(50.0f))) ||
		forma_label_create(window, forma_label_config(.text = forma_string("X"), .constraints.max_height = forma_metric(NAN))) ||
		forma_box_create(window, forma_box_config(.constraints.min_height = forma_metric(INFINITY)))) {
		forma_window_destroy(window);
		return code_base + 1;
	}

	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("K"), .size.width = forma_size_fixed(100.0f),
		.constraints.min_width = forma_metric(100.0f), .constraints.max_width = forma_metric(100.0f)
	));
	if (!button) {
		forma_window_destroy(window);
		return code_base + 2;
	}

	/* Частичный set без constraints сохраняет ограничения. */
	if (!forma_button_set(button, forma_button_config(.text = forma_string("K2")))) {
		forma_window_destroy(window);
		return code_base + 3;
	}

	/* set с невалидным min_width отклоняется целиком: текст остаётся "K2". */
	if (forma_button_set(button, forma_button_config(.text = forma_string("BAD"), .constraints.min_width = forma_metric(-1.0f)))) {
		forma_window_destroy(window);
		return code_base + 4;
	}
	/* set с min_width 500 > сохранённого max 100 отклоняется. */
	if (forma_button_set(button, forma_button_config(.constraints.min_width = forma_metric(500.0f)))) {
		forma_window_destroy(window);
		return code_base + 5;
	}

	FormaButtonConfig snapshot = {0};
	if (!forma_button_get(button, &snapshot) || !snapshot.constraints.min_width.set || snapshot.constraints.min_width.value != 100.0f ||
		!snapshot.constraints.max_width.set || snapshot.constraints.max_width.value != 100.0f ||
		!snapshot.text.value || strcmp(snapshot.text.value, "K2") != 0) {
		forma_window_destroy(window);
		return code_base + 6;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_size_constraints(int argc, char **argv) {
    (void)argc; (void)argv;
	/* Обязательная числовая таблица: R, mins, maxs -> widths. */
	{
		float mins[2] = {200.0f, -1.0f};
		float maxs[2] = {-1.0f, -1.0f};
		float expected[2] = {200.0f, 100.0f};
		int result = test_fill_split(10, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}
	{
		float mins[2] = {-1.0f, -1.0f};
		float maxs[2] = {80.0f, 100.0f};
		float expected[2] = {80.0f, 100.0f};
		int result = test_fill_split(20, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}
	{
		float mins[3] = {100.0f, 100.0f, -1.0f};
		float maxs[3] = {-1.0f, -1.0f, -1.0f};
		float expected[3] = {100.0f, 100.0f, 100.0f};
		int result = test_fill_split(30, 300.0f, mins, maxs, expected, 3);
		if (result) return result;
	}
	{
		int result = test_fill_deficit_keeps_mins(40);
		if (result) return result;
	}
	{
		float mins[2] = {200.0f, -1.0f};
		float maxs[2] = {250.0f, 80.0f};
		float expected[2] = {220.0f, 80.0f};
		int result = test_fill_split(50, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}
	{
		float mins[3] = {100.0f, -1.0f, -1.0f};
		float maxs[3] = {150.0f, -1.0f, -1.0f};
		float expected[3] = {400.0f / 3.0f, 400.0f / 3.0f, 400.0f / 3.0f};
		int result = test_fill_split(60, 400.0f, mins, maxs, expected, 3);
		if (result) return result;
	}
	{
		float mins[3] = {-1.0f, -1.0f, -1.0f};
		float maxs[3] = {100.0f, 200.0f, -1.0f};
		float expected[3] = {100.0f, 200.0f, 200.0f};
		int result = test_fill_split(70, 500.0f, mins, maxs, expected, 3);
		if (result) return result;
	}
	{
		float mins[2] = {250.0f, -1.0f};
		float maxs[2] = {-1.0f, 80.0f};
		float expected[2] = {250.0f, 50.0f};
		int result = test_fill_split(80, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}

	/* Перестановка: порядок children не меняет распределение по ролям. */
	{
		float mins[2] = {-1.0f, 200.0f};
		float maxs[2] = {-1.0f, -1.0f};
		float expected[2] = {100.0f, 200.0f};
		int result = test_fill_split(90, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}

	/* Нулевой остаток точности не требует: 300 на троих без ограничений. */
	{
		float mins[3] = {-1.0f, -1.0f, -1.0f};
		float maxs[3] = {-1.0f, -1.0f, -1.0f};
		float expected[3] = {100.0f, 100.0f, 100.0f};
		int result = test_fill_split(100, 300.0f, mins, maxs, expected, 3);
		if (result) return result;
	}

	/* min == max у одного FILL-child: он прибит, остаток уходит соседу. */
	{
		float mins[2] = {120.0f, -1.0f};
		float maxs[2] = {120.0f, -1.0f};
		float expected[2] = {120.0f, 180.0f};
		int result = test_fill_split(110, 300.0f, mins, maxs, expected, 2);
		if (result) return result;
	}

	/* Большой max не связывает распределение, пока уровень его не достиг. */
	{
		float mins[2] = {-1.0f, -1.0f};
		float maxs[2] = {10000.0f, -1.0f};
		float expected[2] = {400.0f, 400.0f};
		int result = test_fill_split(120, 800.0f, mins, maxs, expected, 2);
		if (result) return result;
	}

	int result = test_fill_min_in_parent_measure(130);
	if (result) return result;
	result = test_fixed_and_auto_clamp(140);
	if (result) return result;
	result = test_float_constraints(150);
	if (result) return result;
	result = test_nested_fill(160);
	if (result) return result;
	result = test_constraints_api(170);
	if (result) return result;
	result = test_config_validation(180);
	if (result) return result;

	puts("OK size constraints: water-filling table, deficit mins, M2 parent measure, FIXED/AUTO clamp, FloatLayout, nesting, API partial/validation, config atomicity");
	return 0;
}
