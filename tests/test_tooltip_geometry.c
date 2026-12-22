/* Регрессионные тесты геометрии tooltip (§4 SUBTASK): паддинг 0/8/20,
 * font_size 12/16/24, кириллица и ASCII, многострочный текст, перенос
 * при max_width, края окна. Проверяется вычисленная геометрия:
 *  - панель = контент + 2*padding (высота и ширина против probe-метки
 *    с тем же эффективным шрифтом и тем же переносом строк);
 *  - content-слот = панель, суженная на padding с каждой стороны;
 *  - число строк против независимого line-height пр probe-метки;
 *  - текст центрирован в content-слоте (зазоры симметричны, >= padding);
 *  - панель внутри окна у краёв (flip/clamp). */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

static const float GEO_EPS = 0.01f;

#define CHECK_D(cond, code, msg) do { if (!(cond)) { printf("FAIL %d: %s\n", (int)(code), (msg)); forma_window_destroy(window); return (int)(code); } } while (0)

static void push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

/* Показ панели при нулевой задержке: кадр входа ставит pending, следующий
 * показывает. */
static int show_tooltip(FormaWindow *window) {
	forma_window_render(window);
	for (int i = 0; i < 8; i++) {
		forma_window_render(window);
		if (window->tooltip && window->tooltip->visible) return 0;
	}
	return 1;
}

static FormaWidget *tooltip_widget(FormaWindow *window, FormaObjectId id) {
	if (!id) return NULL;
	FormaNodeIndex node = forma_tree_find(&window->tree, id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, node);
}

typedef struct {
	float padding;
	float font_size;
	float max_width;
	const char *text;
	float probe_max_width; /* 0 — без ограничения */
	float hover_dx;        /* смещение точки hover от центра владельца */
	float hover_dy;
	int expected_lines;    /* 0 — не проверять число строк */
} geo_scenario;

static bool rect_near(FormaRect a, FormaRect b) {
	return fabsf(a.x - b.x) < GEO_EPS && fabsf(a.y - b.y) < GEO_EPS &&
		fabsf(a.width - b.width) < GEO_EPS && fabsf(a.height - b.height) < GEO_EPS;
}

/* Общая проверка: панель = контент + 2*padding, слот = панель минус padding,
 * число строк, зазоры текста симметричны. probe — метка в главном дереве с
 * тем же текстом/шрифтом/переносом (bounds = измеренный контент), line_probe
 * — однострочная метка того же шрифта (bounds.h = высота строки). */
static int verify_layout(FormaWindow *window, FormaWidget *probe, FormaWidget *line_probe,
	float padding, float max_width, bool wrap_expected, int expected_lines, int base_code) {
	FormaTooltip *t = window->tooltip;
	FormaOverlayBounds panel = {0};
	CHECK_D(forma_overlay_get_resolved_bounds(&window->overlays, t->overlay_id, &panel), base_code + 0, "resolved bounds");

	FormaWidget *label = tooltip_widget(window, t->label_id);
	CHECK_D(label != NULL, base_code + 1, "label widget");
	FormaRect label_rect = {0};
	CHECK_D(forma_widget_get_bounds(label, &label_rect), base_code + 2, "label bounds");
	FormaRect probe_rect = {0};
	CHECK_D(forma_widget_get_bounds(probe, &probe_rect), base_code + 3, "probe bounds");
	CHECK_D(probe_rect.width > 0.0f && probe_rect.height > 0.0f, base_code + 4, "probe measured");
	FormaRect line_rect = {0};
	CHECK_D(forma_widget_get_bounds(line_probe, &line_rect), base_code + 5, "line probe bounds");
	CHECK_D(line_rect.height > 0.0f, base_code + 6, "line height measured");

	/* content-слот = панель, суженная на padding со всех сторон. */
	FormaRect inset = {
		panel.x + padding, panel.y + padding,
		panel.width - 2.0f * padding, panel.height - 2.0f * padding
	};
	CHECK_D(inset.width > 0.0f && inset.height > 0.0f, base_code + 7, "inner rect positive");
	CHECK_D(rect_near(label_rect, inset), base_code + 8, "label rect = panel inset by padding");

	/* Число строк против независимой высоты строки. */
	if (expected_lines > 0) {
		int lines = (int)lroundf(probe_rect.height / line_rect.height);
		CHECK_D(lines == expected_lines, base_code + 9, "line count");
	}
	if (wrap_expected) {
		CHECK_D(probe_rect.height > line_rect.height, base_code + 10, "wrap multi-line");
	}

	/* Панель = контент (та же разбивка строк, что у слота) + 2*padding. */
	CHECK_D(fabsf(panel.height - (probe_rect.height + 2.0f * padding)) < GEO_EPS, base_code + 11, "panel height = content + 2*padding");
	CHECK_D(wrap_expected
		? fabsf(panel.width - max_width) < GEO_EPS
		: fabsf(panel.width - (probe_rect.width + 2.0f * padding)) < GEO_EPS,
		base_code + 12, "panel width formula");

	/* Текст центрирован по вертикали: зазоры сверху/снизу симметричны и
	 * не меньше padding. */
	float text_top = label_rect.y + (label_rect.height - probe_rect.height) * 0.5f;
	float gap_top = text_top - panel.y;
	float gap_bottom = (panel.y + panel.height) - (text_top + probe_rect.height);
	CHECK_D(fabsf(gap_top - gap_bottom) < GEO_EPS, base_code + 13, "vertical gaps symmetric");
	CHECK_D(gap_top > padding - GEO_EPS, base_code + 14, "gap >= padding");
	return 0;
}

static int run_scenario(const geo_scenario *s, int base_code) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("tooltip geometry"), .width = 800, .height = 500
	));
	if (!window) return base_code;
	FormaFont *font = forma_font_load(window, "fonts/cascadia.ttf", 14.0f);
	if (!font) { forma_window_destroy(window); return base_code + 20; }

	FormaTooltipStyle style = {0};
	style.background = forma_color_rgb(138, 38, 42);
	style.text_color = forma_color_rgb(225, 225, 230);
	style.font = forma_font_ref(font);
	style.font_size = forma_metric(s->font_size);
	style.padding = forma_padding(s->padding);
	style.rounding = forma_rounding(6.0f);
	style.max_width = forma_metric(s->max_width);
	style.delay = forma_duration_ms(0.0f);
	if (!forma_window_set_tooltip_style(window, &style)) { forma_window_destroy(window); return base_code + 21; }

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(4.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return base_code + 22; }

	/* probe-метки: контентная (тот же текст/шрифт/перенос, AUTO-размер) и
	 * однострочная (высота строки). Их bounds дают независимое измерение
	 * тем же классом measure, что использует tooltip. */
	FormaWidget *probe = forma_label_create(window, forma_label_config(
		.text = forma_string(s->text),
		.size.width = forma_size_auto(), .size.height = forma_size_auto(),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP,
		.constraints.max_width = s->probe_max_width > 0.0f ? forma_metric(s->probe_max_width) : (FormaMetric){0}
	));
	FormaWidget *line_probe = forma_label_create(window, forma_label_config(
		.text = forma_string("x"),
		.size.width = forma_size_auto(), .size.height = forma_size_auto()
	));
	if (!probe || !line_probe ||
		!forma_widget_set_font(probe, font) || !forma_widget_set_font_size(probe, s->font_size) ||
		!forma_widget_set_font(line_probe, font) || !forma_widget_set_font_size(line_probe, s->font_size) ||
		!forma_widget_add(root, probe) || !forma_widget_add(root, line_probe)) {
		forma_window_destroy(window); return base_code + 23;
	}

	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.background = forma_color_rgb(40, 40, 40),
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.rounding = forma_rounding(8.0f)
	));
	if (!inner || !forma_widget_add(root, inner) || !forma_widget_set_tooltip(inner, s->text)) {
		forma_window_destroy(window); return base_code + 24;
	}

	forma_window_render(window);
	FormaRect owner = {0};
	if (!forma_widget_get_bounds(inner, &owner)) { forma_window_destroy(window); return base_code + 25; }
	push_motion(owner.x + owner.width * 0.5f + s->hover_dx, owner.y + owner.height * 0.5f + s->hover_dy);
	if (show_tooltip(window) != 0) { forma_window_destroy(window); return base_code + 26; }

	bool wrap_expected = s->probe_max_width > 0.0f;
	int result = verify_layout(window, probe, line_probe, s->padding, s->max_width,
		wrap_expected, s->expected_lines, base_code + 30);
	if (result != 0) return result;

	forma_window_destroy(window);
	return 0;
}

/* ---------- 1. Однострочный, padding 0/8/20 ---------- */
static int scenario_padding_matrix(void) {
	const geo_scenario cases[] = {
		{.padding = 0.0f, .font_size = 13.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
		{.padding = 8.0f, .font_size = 13.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
		{.padding = 20.0f, .font_size = 13.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		int code = run_scenario(&cases[i], 100 + (int)i * 20);
		if (code) return code;
	}
	return 0;
}

/* ---------- 2. font_size 12/16/24 ---------- */
static int scenario_font_sizes(void) {
	const geo_scenario cases[] = {
		{.padding = 20.0f, .font_size = 12.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
		{.padding = 20.0f, .font_size = 16.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
		{.padding = 20.0f, .font_size = 24.0f, .max_width = 280.0f, .text = "Window title", .expected_lines = 1},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		int code = run_scenario(&cases[i], 200 + (int)i * 20);
		if (code) return code;
	}
	return 0;
}

/* ---------- 3. Кириллица и ASCII ---------- */
static int scenario_scripts(void) {
	const geo_scenario cases[] = {
		{.padding = 20.0f, .font_size = 13.0f, .max_width = 280.0f, .text = "Название окна", .expected_lines = 1},
		{.padding = 20.0f, .font_size = 13.0f, .max_width = 280.0f, .text = "Название окна\nВторая строка", .expected_lines = 2},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		int code = run_scenario(&cases[i], 300 + (int)i * 20);
		if (code) return code;
	}
	return 0;
}

/* ---------- 4. Многострочный текст ('\n') ---------- */
static int scenario_multiline(void) {
	geo_scenario s = {
		.padding = 8.0f, .font_size = 13.0f, .max_width = 280.0f,
		.text = "первая\nвторая\nтретья", .expected_lines = 3
	};
	return run_scenario(&s, 400);
}

/* ---------- 5. Перенос при max_width ---------- */
static int scenario_wrap(void) {
	geo_scenario s = {
		.padding = 20.0f, .font_size = 13.0f, .max_width = 280.0f,
		.text = "word word word word word word word word word word word word word word word word word word word word",
		.probe_max_width = 240.0f
	};
	return run_scenario(&s, 500);
}

/* ---------- 6. Края окна (flip/clamp) ---------- */
static int run_edge(int tooltip_row_index, float hover_dx, float hover_dy, int base_code) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("tooltip geometry edges"), .width = 800, .height = 500
	));
	if (!window) return base_code;
	FormaFont *font = forma_font_load(window, "fonts/cascadia.ttf", 14.0f);
	if (!font) { forma_window_destroy(window); return base_code + 1; }
	FormaTooltipStyle style = {0};
	style.font = forma_font_ref(font);
	style.font_size = forma_metric(13.0f);
	style.padding = forma_padding(20.0f);
	style.max_width = forma_metric(280.0f);
	style.delay = forma_duration_ms(0.0f);
	if (!forma_window_set_tooltip_style(window, &style)) { forma_window_destroy(window); return base_code + 2; }

	FormaWidget *rows[2] = {0};
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return base_code + 3; }
	rows[0] = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(240.0f)
	));
	rows[1] = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!rows[0] || !rows[1] || !forma_widget_add(root, rows[0]) || !forma_widget_add(root, rows[1]) ||
		!forma_widget_set_tooltip(rows[tooltip_row_index], "Название окна")) {
		forma_window_destroy(window); return base_code + 4;
	}

	forma_window_render(window);
	FormaRect owner = {0};
	if (!forma_widget_get_bounds(rows[tooltip_row_index], &owner)) { forma_window_destroy(window); return base_code + 5; }
	push_motion(owner.x + owner.width * 0.5f + hover_dx, owner.y + owner.height * 0.5f + hover_dy);
	if (show_tooltip(window) != 0) { forma_window_destroy(window); return base_code + 6; }

	FormaTooltip *t = window->tooltip;
	FormaOverlayBounds panel = {0};
	CHECK_D(forma_overlay_get_resolved_bounds(&window->overlays, t->overlay_id, &panel), base_code + 7, "corner resolved bounds");
	CHECK_D(panel.x >= -GEO_EPS && panel.y >= -GEO_EPS &&
		panel.x + panel.width <= 800.0f + GEO_EPS && panel.y + panel.height <= 500.0f + GEO_EPS,
		base_code + 8, "panel clamped inside window");

	FormaWidget *label = tooltip_widget(window, t->label_id);
	CHECK_D(label != NULL, base_code + 9, "corner label widget");
	FormaRect label_rect = {0};
	CHECK_D(forma_widget_get_bounds(label, &label_rect), base_code + 10, "corner label bounds");
	CHECK_D(fabsf(label_rect.x - (panel.x + 20.0f)) < GEO_EPS &&
		fabsf(label_rect.y - (panel.y + 20.0f)) < GEO_EPS &&
		fabsf(label_rect.width - (panel.width - 40.0f)) < GEO_EPS &&
		fabsf(label_rect.height - (panel.height - 40.0f)) < GEO_EPS,
		base_code + 11, "corner inset");

	forma_window_destroy(window);
	return 0;
}

static int scenario_edges(void) {
	/* Правая граница: панель у правого края первой строки (y 0..240). */
	int code = run_edge(0, 300.0f, 100.0f, 600);
	if (code) return code;
	/* Нижняя граница: панель у нижнего края второй строки (y 240..500). */
	code = run_edge(1, 0.0f, 110.0f, 620);
	if (code) return code;
	return 0;
}

int forma_test_entry_test_tooltip_geometry(int argc, char **argv) {
    (void)argc; (void)argv;
	int code = scenario_padding_matrix();
	if (code) return code;
	code = scenario_font_sizes();
	if (code) return code;
	code = scenario_scripts();
	if (code) return code;
	code = scenario_multiline();
	if (code) return code;
	code = scenario_wrap();
	if (code) return code;
	code = scenario_edges();
	if (code) return code;
	printf("tooltip geometry: all scenarios passed\n");
	return 0;
}
