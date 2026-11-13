#include <float.h>
#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "platform/platform.h"
#include "core/object/forma_object_internal.h"

/* Bisection-пути (weighted FILL-распределение) сходятся к уровню с точностью
 * float; точные сравнения применяются только к арифметически точным путям. */
static bool close_to(float value, float expected) { return fabsf(value - expected) < 0.01f; }

static bool region_is(const FormaPlatformHitRegion *r, float x, float y, float w, float h) {
	return r->x == x && r->y == y && r->width == w && r->height == h;
}

static bool region_close(const FormaPlatformHitRegion *r, float x, float y, float w, float h) {
	return close_to(r->x, x) && close_to(r->y, y) && close_to(r->width, w) && close_to(r->height, h);
}

/*
 * 0.9.2 justify: распределение положительного остатка главной оси между
 * margin-box'ами детей. Контент — три кнопки по 100, доступно 600, остаток 300.
 * START (default) — прежнее поведение.
 */
static int test_box_justify(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI box justify", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f),
		.justify = forma_box_justify(FORMA_BOX_JUSTIFY_CENTER)));
	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = "A", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)));
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = "C", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)));
	if (!root || !a || !b || !c || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b) || !forma_widget_add(root, c)) {
		forma_window_destroy(window);
		return 11;
	}

	const struct { FormaBoxJustify justify; float y[3]; } cases[] = {
		{FORMA_BOX_JUSTIFY_CENTER, {150.0f, 250.0f, 350.0f}},
		{FORMA_BOX_JUSTIFY_END, {300.0f, 400.0f, 500.0f}},
		{FORMA_BOX_JUSTIFY_SPACE_BETWEEN, {0.0f, 250.0f, 500.0f}},
		{FORMA_BOX_JUSTIFY_SPACE_EVENLY, {75.0f, 250.0f, 425.0f}},
		{FORMA_BOX_JUSTIFY_START, {0.0f, 100.0f, 200.0f}}
	};

	int ok = 1;
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		if (!forma_box_set(root, forma_box_config(.justify = forma_box_justify(cases[i].justify)))) { ok = 0; break; }
		forma_window_render(window);
		if (window->hit_region_count != 4) { ok = 0; break; }
		for (int j = 0; j < 3; j++) {
			const FormaPlatformHitRegion *r = &window->hit_regions[j + 1];
			if (!region_is(r, 0.0f, cases[i].y[j], 800.0f, 100.0f)) {
				fprintf(stderr, "justify %d child %d: (%.2f,%.2f,%.2f,%.2f) expected y=%.2f\n",
					(int)cases[i].justify, j, r->x, r->y, r->width, r->height, cases[i].y[j]);
				ok = 0;
			}
		}
	}

	/* FILL-дети на главной оси потребляют остаток целиком: justify — no-op. */
	if (!forma_widget_set_layout(a, (FormaLayout){.width = forma_size_fill(), .height = forma_size_fill()}) ||
		!forma_widget_set_layout(b, (FormaLayout){.width = forma_size_fill(), .height = forma_size_fill()}) ||
		!forma_widget_set_layout(c, (FormaLayout){.width = forma_size_fill(), .height = forma_size_fill()}) ||
		!forma_box_set(root, forma_box_config(.justify = forma_box_justify(FORMA_BOX_JUSTIFY_CENTER)))) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4) ok = 0;
	else {
		for (int j = 0; j < 3; j++) {
			if (!region_is(&window->hit_regions[j + 1], 0.0f, 200.0f * (float)j, 800.0f, 200.0f)) ok = 0;
		}
	}

	/* Пустой Box с justify CENTER: без детей сдвиг некому применить. */
	if (!forma_widget_detach(a) || !forma_widget_detach(b) || !forma_widget_detach(c)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 1) ok = 0;

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 weighted FILL: остаток делится пропорционально весам,
 * size[i] = clamp(level·weight[i], min[i], max[i]); weight=1 воспроизводит
 * деление поровну. Бисекция сходится с float-точностью — проверки через
 * close_to.
 */
static int test_box_weights(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI box weights", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = "A", .width = forma_size_fill(), .height = forma_size_fill()));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fill(), .height = forma_size_fill()));
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = "C", .width = forma_size_fill(), .height = forma_size_fill()));
	if (!root || !a || !b || !c || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b) || !forma_widget_add(root, c) ||
		!forma_widget_set_weight(a, 1.0f) || !forma_widget_set_weight(b, 2.0f) ||
		!forma_widget_set_weight(c, 1.0f)) {
		forma_window_destroy(window);
		return 11;
	}

	int ok = 1;
	/* level: 1l + 2l + 1l = 600 -> l = 150; высоты 150/300/150. */
	forma_window_render(window);
	if (window->hit_region_count != 4) ok = 0;
	else {
		if (!region_close(&window->hit_regions[1], 0.0f, 0.0f, 800.0f, 150.0f)) ok = 0;
		if (!region_close(&window->hit_regions[2], 0.0f, 150.0f, 800.0f, 300.0f)) ok = 0;
		if (!region_close(&window->hit_regions[3], 0.0f, 450.0f, 800.0f, 150.0f)) ok = 0;
	}

	/* min у тяжёлого child: 1l + clamp(2l,400) + 1l = 600 -> l = 100,
	 * высоты 100/400/100. */
	FormaConstraints b_min = {.min_height = forma_metric(400.0f)};
	if (!forma_widget_set_constraints(b, &b_min)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4) ok = 0;
	else {
		if (!region_close(&window->hit_regions[1], 0.0f, 0.0f, 800.0f, 100.0f)) ok = 0;
		if (!region_close(&window->hit_regions[2], 0.0f, 100.0f, 800.0f, 400.0f)) ok = 0;
		if (!region_close(&window->hit_regions[3], 0.0f, 500.0f, 800.0f, 100.0f)) ok = 0;
	}

	/* Валидация API: вес конечный и > 0; геттер возвращает сохранённое. */
	if (forma_widget_set_weight(a, 0.0f) || forma_widget_set_weight(a, -1.0f) ||
		forma_widget_set_weight(NULL, 1.0f)) ok = 0;
	if (forma_widget_get_weight(b) != 2.0f || forma_widget_get_weight(NULL) != 1.0f) ok = 0;

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 margin: внешние отступы child в Box. Главная ось — курсор начинает
 * margin box, rect смещён на верхний margin; поперечная — область сужается
 * на 2·margin, default-center сохраняет геометрический центр.
 */
static int test_box_margin(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI box margin", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = "A", .width = forma_size_fixed(60.0f), .height = forma_size_fixed(60.0f)));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fixed(60.0f), .height = forma_size_fixed(60.0f)));
	if (!root || !a || !b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b) ||
		!forma_widget_set_margin(a, 10.0f) || !forma_widget_set_margin(b, 10.0f)) {
		forma_window_destroy(window);
		return 11;
	}

	int ok = 1;
	forma_window_render(window);
	if (window->hit_region_count != 3) ok = 0;
	else {
		/* y: 0+10, затем 10+60+10+10; x: центр (800-60)/2 = 370 — центр
		 * суженной области (10..790) плюс margin даёт тот же центр. */
		if (!region_is(&window->hit_regions[1], 370.0f, 10.0f, 60.0f, 60.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 370.0f, 90.0f, 60.0f, 60.0f)) ok = 0;
	}
	forma_window_destroy(window);

	/* Горизонтальный Box: margin по главной оси — отступ слева, поперечная
	 * ось (height) сужается. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI box margin horizontal", .width = 800, .height = 600));
	if (!window) return 12;
	FormaWidget *hroot = forma_box_create(window, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *h = forma_button_create(window, forma_button_config(
		.text = "H", .width = forma_size_fixed(50.0f), .height = forma_size_fixed(50.0f)));
	if (!hroot || !h || !forma_window_set_root(window, hroot) || !forma_widget_add(hroot, h) ||
		!forma_widget_set_margin(h, 15.0f)) {
		forma_window_destroy(window);
		return 13;
	}
	forma_window_render(window);
	/* x: 0+15 (главная ось); y: центр (600-50)/2 = 275. */
	if (window->hit_region_count != 2) ok = 0;
	else if (!region_is(&window->hit_regions[1], 15.0f, 275.0f, 50.0f, 50.0f)) ok = 0;

	/* Валидация API: margin конечный >= 0. */
	if (forma_widget_set_margin(h, -0.5f) || forma_widget_set_margin(h, INFINITY) ||
		forma_widget_set_margin(NULL, 1.0f)) ok = 0;
	if (forma_widget_get_margin(h) != 15.0f || forma_widget_get_margin(NULL) != 0.0f) ok = 0;

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 PERCENT-размеры: доля доступной области родителя по оси. В Box
 * главная ось — доля content-box (не fill-член), поперечная — доля области,
 * суженной margin. В FloatLayout — доля available области.
 */
static int test_percent_sizes(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI percent sizes", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *half = forma_button_create(window, forma_button_config(
		.text = "HALF", .width = forma_size_fixed(100.0f), .height = forma_size_percent(0.5f)));
	FormaWidget *capped = forma_button_create(window, forma_button_config(
		.text = "CAPPED", .width = forma_size_fixed(100.0f), .height = forma_size_percent(0.9f)));
	if (!root || !half || !capped || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, half) || !forma_widget_add(root, capped)) {
		forma_window_destroy(window);
		return 11;
	}
	FormaConstraints cap = {.max_height = forma_metric(400.0f)};
	int ok = 1;
	if (!forma_widget_set_constraints(capped, &cap)) ok = 0;

	forma_window_render(window);
	if (window->hit_region_count != 3) { ok = 0; fprintf(stderr, "percent p1: count %zu\n", window->hit_region_count); }
	else {
		/* Cross default CENTER: x = (800-100)/2 = 350. 0.5·600 = 300;
		 * 0.9·600 = 540 -> max 400, но регион клипится viewport'ом (300..600). */
		const FormaPlatformHitRegion *r1 = &window->hit_regions[1];
		const FormaPlatformHitRegion *r2 = &window->hit_regions[2];
		if (!region_is(r1, 350.0f, 0.0f, 100.0f, 300.0f))
			fprintf(stderr, "percent half: (%.2f,%.2f,%.2f,%.2f)\n", r1->x, r1->y, r1->width, r1->height);
		if (!region_is(r2, 350.0f, 300.0f, 100.0f, 300.0f))
			fprintf(stderr, "percent capped: (%.2f,%.2f,%.2f,%.2f)\n", r2->x, r2->y, r2->width, r2->height);
		if (!region_is(r1, 350.0f, 0.0f, 100.0f, 300.0f) || !region_is(r2, 350.0f, 300.0f, 100.0f, 300.0f)) ok = 0;
		/* Полный slot без клипа: height 400 (max), y 300. */
		FormaRect capped_bounds = {0};
		if (!forma_widget_get_bounds(capped, &capped_bounds) ||
			capped_bounds.x != 350.0f || capped_bounds.y != 300.0f ||
			capped_bounds.width != 100.0f || capped_bounds.height != 400.0f) {
			fprintf(stderr, "percent capped bounds: %.2f,%.2f,%.2f,%.2f\n",
				capped_bounds.x, capped_bounds.y, capped_bounds.width, capped_bounds.height);
			ok = 0;
		}
	}
	forma_window_destroy(window);

	/* PERCENT 0.25 по главной оси горизонтального Box. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI percent horizontal", .width = 800, .height = 600));
	if (!window) return 12;
	FormaWidget *hroot = forma_box_create(window, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *quarter = forma_button_create(window, forma_button_config(
		.text = "Q", .width = forma_size_percent(0.25f), .height = forma_size_fixed(50.0f)));
	if (!hroot || !quarter || !forma_window_set_root(window, hroot) || !forma_widget_add(hroot, quarter)) {
		forma_window_destroy(window);
		return 13;
	}
	forma_window_render(window);
	/* 0.25·800 = 200; y: центр (600-50)/2 = 275. */
	if (window->hit_region_count != 2) { ok = 0; fprintf(stderr, "percent h: count %zu\n", window->hit_region_count); }
	else {
		const FormaPlatformHitRegion *rq = &window->hit_regions[1];
		if (!region_is(rq, 0.0f, 275.0f, 200.0f, 50.0f))
			fprintf(stderr, "percent quarter: (%.2f,%.2f,%.2f,%.2f)\n", rq->x, rq->y, rq->width, rq->height);
		if (!region_is(rq, 0.0f, 275.0f, 200.0f, 50.0f)) ok = 0;
	}
	forma_window_destroy(window);

	/* PERCENT во FloatLayout: доля available области. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI percent float", .width = 800, .height = 600));
	if (!window) return 14;
	FormaWidget *froot = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f)));
	FormaWidget *fchild = forma_button_create(window, forma_button_config(
		.text = "F", .width = forma_size_percent(0.5f), .height = forma_size_percent(0.25f)));
	if (!froot || !fchild || !forma_window_set_root(window, froot) || !forma_widget_add(froot, fchild)) {
		forma_window_destroy(window);
		return 15;
	}
	forma_window_render(window);
	/* Unset-позиция -> (0,0); 0.5·800 = 400, 0.25·600 = 150. */
	if (window->hit_region_count != 2) { ok = 0; fprintf(stderr, "percent f: count %zu\n", window->hit_region_count); }
	else {
		const FormaPlatformHitRegion *rf = &window->hit_regions[1];
		if (!region_is(rf, 0.0f, 0.0f, 400.0f, 150.0f))
			fprintf(stderr, "percent fchild: (%.2f,%.2f,%.2f,%.2f)\n", rf->x, rf->y, rf->width, rf->height);
		if (!region_is(rf, 0.0f, 0.0f, 400.0f, 150.0f)) ok = 0;
	}

	forma_window_destroy(window);
	return ok ? 0 : 16;
}

/*
 * 0.9.2 END-якорь и pivot. END: конец child на расстоянии value от конца
 * области. Pivot переносит точку PX/PERCENT внутрь child; CENTER/END несут
 * фиксированные pivot и заданный игнорируют.
 */
static int test_end_and_pivot(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI end anchor and pivot", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f)));
	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = "A", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = "C", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *d = forma_button_create(window, forma_button_config(
		.text = "D", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *e = forma_button_create(window, forma_button_config(
		.text = "E", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *f = forma_button_create(window, forma_button_config(
		.text = "F", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	if (!root || !a || !b || !c || !d || !e || !f || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b) || !forma_widget_add(root, c) ||
		!forma_widget_add(root, d) || !forma_widget_add(root, e) || !forma_widget_add(root, f) ||
		!forma_widget_set_position(a, forma_pos_end(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(b, forma_pos_end(20.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(c, forma_pos_px(400.0f), forma_pos_px(300.0f)) ||
		!forma_widget_set_position(d, forma_pos_percent(0.5f), forma_pos_px(300.0f)) ||
		!forma_widget_set_position(e, forma_pos_center(0.5f), forma_pos_center(0.5f)) ||
		!forma_widget_set_position(f, forma_pos_end(0.0f), forma_pos_end(0.0f)) ||
		!forma_widget_set_pivot(c, 0.5f, 0.5f) ||
		!forma_widget_set_pivot(d, 0.5f, 0.5f) ||
		!forma_widget_set_pivot(e, 0.9f, 0.9f)) {
		forma_window_destroy(window);
		return 11;
	}

	int ok = 1;
	forma_window_render(window);
	if (window->hit_region_count != 7) ok = 0;
	else {
		/* a: END(0) -> 800-0-100 = 700. b: END(20) -> 680. */
		if (!region_is(&window->hit_regions[1], 700.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 680.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		/* c: PX(400) с pivot 0.5 -> 350; y: PX(300) pivot_y 0.5 -> 275. */
		if (!region_is(&window->hit_regions[3], 350.0f, 275.0f, 100.0f, 50.0f)) ok = 0;
		/* d: PERCENT(0.5)=400, pivot 0.5 -> 350 (как PX). */
		if (!region_is(&window->hit_regions[4], 350.0f, 275.0f, 100.0f, 50.0f)) ok = 0;
		/* e: CENTER — собственный pivot 0.5, заданный 0.9 игнорируется. */
		if (!region_is(&window->hit_regions[5], 350.0f, 275.0f, 100.0f, 50.0f)) ok = 0;
		/* f: правый-нижний угол. */
		if (!region_is(&window->hit_regions[6], 700.0f, 550.0f, 100.0f, 50.0f)) ok = 0;
	}
	forma_window_destroy(window);

	/* END-якорь и pivot по поперечной оси Box. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI box cross pivot", .width = 800, .height = 600));
	if (!window) return 12;
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *p1 = forma_button_create(window, forma_button_config(
		.text = "P1", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *p2 = forma_button_create(window, forma_button_config(
		.text = "P2", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *p3 = forma_button_create(window, forma_button_config(
		.text = "P3", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	if (!box || !p1 || !p2 || !p3 || !forma_window_set_root(window, box) ||
		!forma_widget_add(box, p1) || !forma_widget_add(box, p2) || !forma_widget_add(box, p3) ||
		!forma_widget_set_position(p1, forma_pos_px(400.0f), (FormaPos){0}) ||
		!forma_widget_set_position(p2, forma_pos_percent(0.5f), (FormaPos){0}) ||
		!forma_widget_set_position(p3, forma_pos_end(100.0f), (FormaPos){0}) ||
		!forma_widget_set_pivot(p1, 0.5f, 0.0f) ||
		!forma_widget_set_pivot(p2, 0.5f, 0.0f) ||
		!forma_widget_set_pivot(p3, 0.9f, 0.0f)) {
		forma_window_destroy(window);
		return 13;
	}
	forma_window_render(window);
	/* Поперечная ось vertical Box — width: p1/p2 -> 350, p3: END(100) -> 600;
	 * заданный pivot у END игнорируется. */
	if (window->hit_region_count != 4) ok = 0;
	else {
		if (!region_is(&window->hit_regions[1], 350.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 350.0f, 50.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[3], 600.0f, 100.0f, 100.0f, 50.0f)) ok = 0;
	}

	/* Валидация API: pivot конечный >= 0. */
	if (forma_widget_set_pivot(p1, -0.1f, 0.0f) || forma_widget_set_pivot(p1, 0.0f, NAN) ||
		forma_widget_set_pivot(NULL, 0.0f, 0.0f)) ok = 0;
	float px = 0.0f, py = 0.0f;
	if (!forma_widget_get_pivot(p1, &px, &py) || px != 0.5f || py != 0.0f) ok = 0;
	if (forma_widget_get_pivot(p1, NULL, NULL)) ok = 0;

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 z-order: порядок sibling chain определяет отрисовку и приоритет
 * hit-test (последний рисуется — первый получает ввод); reorder меняет
 * порядок без изменения parent. Крайний reorder — no-op с true.
 */
static int test_reorder_z_order(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI reorder z-order", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f)));
	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = "A", .width = forma_size_fixed(200.0f), .height = forma_size_fixed(200.0f)));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fixed(200.0f), .height = forma_size_fixed(200.0f)));
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = "C", .width = forma_size_fixed(200.0f), .height = forma_size_fixed(200.0f)));
	if (!root || !a || !b || !c || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b) || !forma_widget_add(root, c)) {
		forma_window_destroy(window);
		return 11;
	}

	FormaObjectId id_a = forma_object_id(&a->object);
	FormaObjectId id_b = forma_object_id(&b->object);
	FormaObjectId id_c = forma_object_id(&c->object);

	int ok = 1;
	/* Кадр 1: порядок a,b,c, верхний — c. */
	forma_window_render(window);
	if (window->hit_region_count != 4) { ok = 0; fprintf(stderr, "reorder: count %zu\n", window->hit_region_count); }
	else {
		if (window->hit_regions[1].id != id_a || window->hit_regions[2].id != id_b ||
			window->hit_regions[3].id != id_c) {
			fprintf(stderr, "reorder init order: %llu %llu %llu\n",
				(unsigned long long)window->hit_regions[1].id,
				(unsigned long long)window->hit_regions[2].id,
				(unsigned long long)window->hit_regions[3].id);
			ok = 0;
		}
		FormaHitTestTarget hit = forma_window_hit_test(window, 100.0f, 100.0f);
		if (hit.kind != FORMA_HIT_TEST_WIDGET || hit.id != id_c) {
			fprintf(stderr, "reorder init hit: kind=%d id=%llu\n", (int)hit.kind, (unsigned long long)hit.id);
			ok = 0;
		}
	}

	/* TO_FRONT(b): a,c,b, верхний b. */
	if (!forma_widget_reorder(b, FORMA_WIDGET_REORDER_TO_FRONT)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4) { ok = 0; fprintf(stderr, "reorder tofront: count %zu\n", window->hit_region_count); }
	else {
		if (window->hit_regions[1].id != id_a || window->hit_regions[2].id != id_c ||
			window->hit_regions[3].id != id_b) {
			fprintf(stderr, "reorder tofront order: %llu %llu %llu\n",
				(unsigned long long)window->hit_regions[1].id,
				(unsigned long long)window->hit_regions[2].id,
				(unsigned long long)window->hit_regions[3].id);
			ok = 0;
		}
		FormaHitTestTarget hit = forma_window_hit_test(window, 100.0f, 100.0f);
		if (hit.kind != FORMA_HIT_TEST_WIDGET || hit.id != id_b) {
			fprintf(stderr, "reorder tofront hit: kind=%d id=%llu\n", (int)hit.kind, (unsigned long long)hit.id);
			ok = 0;
		}
	}

	/* TO_BACK(b): b,a,c, верхний c. */
	if (!forma_widget_reorder(b, FORMA_WIDGET_REORDER_TO_BACK)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4) { ok = 0; fprintf(stderr, "reorder toback: count %zu\n", window->hit_region_count); }
	else {
		if (window->hit_regions[1].id != id_b || window->hit_regions[2].id != id_a ||
			window->hit_regions[3].id != id_c) {
			fprintf(stderr, "reorder toback order: %llu %llu %llu\n",
				(unsigned long long)window->hit_regions[1].id,
				(unsigned long long)window->hit_regions[2].id,
				(unsigned long long)window->hit_regions[3].id);
			ok = 0;
		}
		FormaHitTestTarget hit = forma_window_hit_test(window, 100.0f, 100.0f);
		if (hit.kind != FORMA_HIT_TEST_WIDGET || hit.id != id_c) {
			fprintf(stderr, "reorder toback hit: kind=%d id=%llu\n", (int)hit.kind, (unsigned long long)hit.id);
			ok = 0;
		}
	}

	/* FORWARD(c) на последнем — no-op с true: b,a,c. */
	if (!forma_widget_reorder(c, FORMA_WIDGET_REORDER_FORWARD)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4 || window->hit_regions[1].id != id_b) {
		fprintf(stderr, "reorder forward noop: count %zu id1=%llu\n",
			window->hit_region_count, (unsigned long long)window->hit_regions[1].id);
		ok = 0;
	}

	/* BACKWARD(c): b,c,a, верхний a. */
	if (!forma_widget_reorder(c, FORMA_WIDGET_REORDER_BACKWARD)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 4) { ok = 0; fprintf(stderr, "reorder backward: count %zu\n", window->hit_region_count); }
	else {
		if (window->hit_regions[1].id != id_b || window->hit_regions[2].id != id_c ||
			window->hit_regions[3].id != id_a) {
			fprintf(stderr, "reorder backward order: %llu %llu %llu\n",
				(unsigned long long)window->hit_regions[1].id,
				(unsigned long long)window->hit_regions[2].id,
				(unsigned long long)window->hit_regions[3].id);
			ok = 0;
		}
		FormaHitTestTarget hit = forma_window_hit_test(window, 100.0f, 100.0f);
		if (hit.kind != FORMA_HIT_TEST_WIDGET || hit.id != id_a) {
			fprintf(stderr, "reorder backward hit: kind=%d id=%llu\n", (int)hit.kind, (unsigned long long)hit.id);
			ok = 0;
		}
	}

	/* Недопустимые вызовы: NULL, неизвестный порядок. */
	if (forma_widget_reorder(NULL, FORMA_WIDGET_REORDER_TO_FRONT) ||
		forma_widget_reorder(a, (FormaWidgetReorder)99)) ok = 0;
	forma_window_destroy(window);

	/* Box: reorder меняет порядок раскладки главной оси. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI reorder box", .width = 800, .height = 600));
	if (!window) return 12;
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *r1 = forma_button_create(window, forma_button_config(
		.text = "R1", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(100.0f)));
	FormaWidget *r2 = forma_button_create(window, forma_button_config(
		.text = "R2", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(100.0f)));
	FormaWidget *r3 = forma_button_create(window, forma_button_config(
		.text = "R3", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(100.0f)));
	if (!box || !r1 || !r2 || !r3 || !forma_window_set_root(window, box) ||
		!forma_widget_add(box, r1) || !forma_widget_add(box, r2) || !forma_widget_add(box, r3) ||
		!forma_widget_reorder(r2, FORMA_WIDGET_REORDER_TO_FRONT)) {
		forma_window_destroy(window);
		return 13;
	}
	forma_window_render(window);
	/* Порядок r1,r3,r2 -> y: 0,100,200; cross default CENTER: x = 350. */
	if (window->hit_region_count != 4) ok = 0;
	else {
		if (!region_is(&window->hit_regions[1], 350.0f, 0.0f, 100.0f, 100.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 350.0f, 100.0f, 100.0f, 100.0f)) ok = 0;
		if (!region_is(&window->hit_regions[3], 350.0f, 200.0f, 100.0f, 100.0f)) ok = 0;
		if (window->hit_regions[2].id != forma_object_id(&r3->object) ||
			window->hit_regions[3].id != forma_object_id(&r2->object)) ok = 0;
	}

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 края: нехватка пространства с margin (overflow) и нулевой PERCENT
 * (нулевые размеры не регистрируют hit-регион — см. forma_widget.c).
 */
static int test_layout_edges(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI layout edges", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f),
		.scrollable = forma_bool(true)));
	FormaWidget *big = forma_button_create(window, forma_button_config(
		.text = "BIG", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(700.0f)));
	if (!root || !big || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, big) || !forma_widget_set_margin(big, 50.0f)) {
		forma_window_destroy(window);
		return 11;
	}

	int ok = 1;
	/* 700 + 2·50 = 800 > 600: переполнение; rect с верхним margin, нижняя
	 * часть клипится viewport'ом прокручиваемого Box (0..600). */
	forma_window_render(window);
	if (window->hit_region_count != 2) ok = 0;
	else {
		const FormaPlatformHitRegion *r = &window->hit_regions[1];
		if (!region_is(r, 350.0f, 50.0f, 100.0f, 550.0f)) {
			fprintf(stderr, "overflow margin: (%.2f,%.2f,%.2f,%.2f) expected (350,50,100,550)\n",
				r->x, r->y, r->width, r->height);
			ok = 0;
		}
	}

	/* Нулевой PERCENT: валиден, виджет без hit-региона. */
	FormaWidget *zero = forma_button_create(window, forma_button_config(
		.text = "Z", .width = forma_size_percent(0.0f), .height = forma_size_percent(0.0f)));
	if (!zero || !forma_widget_add(root, zero)) ok = 0;
	else {
		forma_window_render(window);
		if (window->hit_region_count != 2) ok = 0;
	}

	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * 0.9.2 resize родителя: layout полностью пересчитывается каждый кадр, поэтому
 * END-якорь и PERCENT-размер следуют за новым размером области без отдельной
 * инвалидации.
 */
static int test_layout_resize(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI layout resize", .width = 800, .height = 600));
	if (!window) return 10;

	FormaWidget *root = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f)));
	FormaWidget *end_child = forma_button_create(window, forma_button_config(
		.text = "E", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	FormaWidget *percent_child = forma_button_create(window, forma_button_config(
		.text = "P", .width = forma_size_percent(0.5f), .height = forma_size_fixed(50.0f)));
	if (!root || !end_child || !percent_child || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, end_child) || !forma_widget_add(root, percent_child) ||
		!forma_widget_set_position(end_child, forma_pos_end(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_set_position(percent_child, forma_pos_px(0.0f), forma_pos_px(100.0f))) {
		forma_window_destroy(window);
		return 11;
	}

	int window_count = 0;
	SDL_Window **windows = SDL_GetWindows(&window_count);
	if (!windows || window_count != 1) {
		forma_window_destroy(window);
		return 12;
	}

	int ok = 1;
	forma_window_render(window);
	forma_window_render(window);
	if (window->hit_region_count != 3) ok = 0;
	else {
		if (!region_is(&window->hit_regions[1], 700.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 0.0f, 100.0f, 400.0f, 50.0f)) ok = 0;
	}

	/* Расширение: END(0) -> 1000-100; PERCENT -> 0.5·1000. */
	SDL_SetWindowSize(windows[0], 1000, 600);
	forma_window_render(window);
	forma_window_render(window);
	if (window->hit_region_count != 3) ok = 0;
	else {
		if (!region_is(&window->hit_regions[1], 900.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 0.0f, 100.0f, 500.0f, 50.0f)) ok = 0;
	}

	/* Сужение: якорь прижимается к новому краю. */
	SDL_SetWindowSize(windows[0], 600, 600);
	forma_window_render(window);
	forma_window_render(window);
	if (window->hit_region_count != 3) ok = 0;
	else {
		if (!region_is(&window->hit_regions[1], 500.0f, 0.0f, 100.0f, 50.0f)) ok = 0;
		if (!region_is(&window->hit_regions[2], 0.0f, 100.0f, 300.0f, 50.0f)) ok = 0;
	}

	SDL_free(windows);
	forma_window_destroy(window);
	return ok ? 0 : 15;
}

/*
 * Шаг 4: взаимодействия новых механизмов. PERCENT/END участвуют в виртуальном
 * содержимом scrollable FloatLayout; margin входит в justify-остаток;
 * weighted FILL при дефиците даёт MIN_FLOOR (веса не применяются).
 */
static int test_layout_interactions(void) {
	int ok = 1;

	/* Float scrollable: PERCENT 1.5 ширины расширяет content extent. */
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI interactions 1", .width = 800, .height = 600));
	if (!window) return 10;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .scrollable = forma_bool(true)));
	FormaWidget *wide = forma_button_create(window, forma_button_config(
		.text = "W", .width = forma_size_percent(1.5f), .height = forma_size_fixed(100.0f)));
	if (!root || !wide || !forma_window_set_root(window, root) || !forma_widget_add(root, wide)) {
		forma_window_destroy(window);
		return 11;
	}
	forma_window_render(window);
	FormaScrollState *state = forma_float_scroll(root);
	if (!state || window->hit_region_count != 2) {
		fprintf(stderr, "sub1: state=%p count=%zu\n", (void *)state, window->hit_region_count);
		ok = 0;
	} else {
		/* content.x = 1.5·800 = 1200 -> max = 400; регион клипится до 800. */
		if (!close_to(state->scroll_max.x, 400.0f)) {
			fprintf(stderr, "sub1: max_x=%.2f\n", state->scroll_max.x);
			ok = 0;
		}
		if (!region_is(&window->hit_regions[1], 0.0f, 0.0f, 800.0f, 100.0f)) {
			fprintf(stderr, "sub1: region (%.2f,%.2f,%.2f,%.2f)\n",
				window->hit_regions[1].x, window->hit_regions[1].y,
				window->hit_regions[1].width, window->hit_regions[1].height);
			ok = 0;
		}
	}
	forma_window_destroy(window);

	/* Float scrollable: END-якорь за нижним краем (отрицательный offset)
	 * расширяет вертикальный extent. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI interactions 2", .width = 800, .height = 600));
	if (!window) return 12;
	root = forma_float_create(window, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .scrollable = forma_bool(true)));
	FormaWidget *below = forma_button_create(window, forma_button_config(
		.text = "B", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(50.0f)));
	if (!root || !below || !forma_window_set_root(window, root) || !forma_widget_add(root, below) ||
		!forma_widget_set_position(below, forma_pos_end(0.0f), forma_pos_end(-25.0f))) {
		forma_window_destroy(window);
		return 13;
	}
	forma_window_render(window);
	state = forma_float_scroll(root);
	if (!state || window->hit_region_count != 2) {
		fprintf(stderr, "sub2: state=%p count=%zu\n", (void *)state, window->hit_region_count);
		ok = 0;
	} else {
		/* y = 600-(-25)-50 = 575, bottom 625 -> max = 25; видимая часть 575..600. */
		if (!close_to(state->scroll_max.y, 25.0f)) {
			fprintf(stderr, "sub2: max_y=%.2f\n", state->scroll_max.y);
			ok = 0;
		}
		if (!region_is(&window->hit_regions[1], 700.0f, 575.0f, 100.0f, 25.0f)) {
			fprintf(stderr, "sub2: region (%.2f,%.2f,%.2f,%.2f)\n",
				window->hit_regions[1].x, window->hit_regions[1].y,
				window->hit_regions[1].width, window->hit_regions[1].height);
			ok = 0;
		}
	}
	forma_window_destroy(window);

	/* margin входит в justify-остаток: CENTER, два child h=100 margin=20:
	 * content 280, leftover 320, shift 160 -> y: 180 и 320. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI interactions 3", .width = 800, .height = 600));
	if (!window) return 14;
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f),
		.justify = forma_box_justify(FORMA_BOX_JUSTIFY_CENTER)));
	FormaWidget *m1 = forma_button_create(window, forma_button_config(
		.text = "M1", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)));
	FormaWidget *m2 = forma_button_create(window, forma_button_config(
		.text = "M2", .width = forma_size_fill(), .height = forma_size_fixed(100.0f)));
	if (!box || !m1 || !m2 || !forma_window_set_root(window, box) ||
		!forma_widget_add(box, m1) || !forma_widget_add(box, m2) ||
		!forma_widget_set_margin(m1, 20.0f) || !forma_widget_set_margin(m2, 20.0f)) {
		forma_window_destroy(window);
		return 15;
	}
	forma_window_render(window);
	if (window->hit_region_count != 3) {
		fprintf(stderr, "sub3: count=%zu\n", window->hit_region_count);
		ok = 0;
	} else {
		/* FILL по поперечной оси занимает inset (800 - 2·20 = 760) с x=20. */
		if (!region_is(&window->hit_regions[1], 20.0f, 180.0f, 760.0f, 100.0f)) {
			fprintf(stderr, "sub3: r1 (%.2f,%.2f,%.2f,%.2f)\n",
				window->hit_regions[1].x, window->hit_regions[1].y,
				window->hit_regions[1].width, window->hit_regions[1].height);
			ok = 0;
		}
		if (!region_is(&window->hit_regions[2], 20.0f, 320.0f, 760.0f, 100.0f)) {
			fprintf(stderr, "sub3: r2 (%.2f,%.2f,%.2f,%.2f)\n",
				window->hit_regions[2].x, window->hit_regions[2].y,
				window->hit_regions[2].width, window->hit_regions[2].height);
			ok = 0;
		}
	}
	forma_window_destroy(window);

	/* Weighted FILL при дефиците: MIN_FLOOR, веса не применяются. */
	window = forma_window_create(forma_window_config(
		.title = "FormaGUI interactions 4", .width = 800, .height = 600));
	if (!window) return 16;
	box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)));
	FormaWidget *d1 = forma_button_create(window, forma_button_config(
		.text = "D1", .width = forma_size_fill(), .height = forma_size_fill()));
	FormaWidget *d2 = forma_button_create(window, forma_button_config(
		.text = "D2", .width = forma_size_fill(), .height = forma_size_fill()));
	if (!box || !d1 || !d2 || !forma_window_set_root(window, box) ||
		!forma_widget_add(box, d1) || !forma_widget_add(box, d2) ||
		!forma_widget_set_weight(d1, 1.0f) || !forma_widget_set_weight(d2, 3.0f)) {
		forma_window_destroy(window);
		return 17;
	}
	FormaConstraints d_mins = {.min_height = forma_metric(500.0f)};
	FormaConstraints d_mins2 = {.min_height = forma_metric(200.0f)};
	if (!forma_widget_set_constraints(d1, &d_mins) || !forma_widget_set_constraints(d2, &d_mins2)) ok = 0;
	forma_window_render(window);
	if (window->hit_region_count != 3) {
		fprintf(stderr, "sub4: count=%zu\n", window->hit_region_count);
		ok = 0;
	} else {
		/* Σmin = 700 > 600 -> MIN_FLOOR: 500 и 200; второй клипится до 100. */
		if (!region_is(&window->hit_regions[1], 0.0f, 0.0f, 800.0f, 500.0f) ||
			!region_is(&window->hit_regions[2], 0.0f, 500.0f, 800.0f, 100.0f)) {
			fprintf(stderr, "sub4: r1 (%.2f,%.2f,%.2f,%.2f) r2 (%.2f,%.2f,%.2f,%.2f)\n",
				window->hit_regions[1].x, window->hit_regions[1].y,
				window->hit_regions[1].width, window->hit_regions[1].height,
				window->hit_regions[2].x, window->hit_regions[2].y,
				window->hit_regions[2].width, window->hit_regions[2].height);
			ok = 0;
		}
	}

	forma_window_destroy(window);
	return ok ? 0 : 18;
}

int main(void) {
	int status = test_box_justify();
	if (status) return status;
	printf("box justify: OK\n");
	status = test_box_weights();
	if (status) return status;
	printf("box weights: OK\n");
	status = test_box_margin();
	if (status) return status;
	printf("box margin: OK\n");
	status = test_percent_sizes();
	if (status) return status;
	printf("percent sizes: OK\n");
	status = test_end_and_pivot();
	if (status) return status;
	printf("end anchor and pivot: OK\n");
	status = test_reorder_z_order();
	if (status) return status;
	printf("reorder z-order: OK\n");
	status = test_layout_edges();
	if (status) return status;
	printf("layout edges: OK\n");
	status = test_layout_resize();
	if (status) return status;
	printf("layout resize: OK\n");
	status = test_layout_interactions();
	if (status) return status;
	printf("layout interactions: OK\n");
	return 0;
}
