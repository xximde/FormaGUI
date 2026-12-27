/*
 * twin_ex17_constraints.c — C-двойник примера 17 (FormaConstraints).
 *
 * Та же последовательность, что в ex17_constraints.rs: декларативные
 * constraints в узлах FuiBox -> forma_ui_build -> 3 кадра ->
 * forma_widget_get_constraints (unset читается set=false, не нулём) ->
 * forma_widget_get_dimensions (настройка) против forma_widget_get_bounds
 * (факт после клампинга) -> forma_widget_set_constraints / _clear_constraints
 * на «loose» с повторной проверкой bounds.
 *
 * Окно не показывается. Сборка (из корня репозитория):
 *   gcc twin_ex17_constraints.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex17_constraints.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — size constraints (C twin)"),
		.width = 480, .height = 360, .root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf",
		getenv("FORMA_FONTS_DIR") && *getenv("FORMA_FONTS_DIR") ? getenv("FORMA_FONTS_DIR") : "fonts");
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");

	FormaWidget *panel = NULL, *stubborn = NULL, *loose = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"), .direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(20.0f), .spacing = forma_spacing(6.0f),
		FuiChildren(
			FuiBox(.name = forma_string("panel"),
				.size = { .width = forma_size_percent(60.0f), .height = forma_size_fixed(24.0f) },
				.constraints = { .min_width = forma_metric(120.0f), .max_width = forma_metric(260.0f) },
				.out = &panel),
			FuiBox(.name = forma_string("stubborn"),
				.size = { .width = forma_size_fixed(10.0f), .height = forma_size_fixed(400.0f) },
				.constraints = { .min_width = forma_metric(48.0f), .max_height = forma_metric(12.0f) },
				.out = &stubborn),
			FuiBox(.name = forma_string("loose"),
				.size = { .width = forma_size_fixed(200.0f), .height = forma_size_fixed(60.0f) },
				.out = &loose))));
	CHECK(built.error == FORMA_UI_OK, "forma_ui_build");
	CHECK(panel && stubborn && loose, "out-слоты не заполнены");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* 1) Эхо: заданное читается числом, незаданное — set=false (unset ≠ 0). */
	FormaConstraints pc = {0};
	CHECK(forma_widget_get_constraints(panel, &pc), "forma_widget_get_constraints(panel)");
	CHECK(pc.min_width.set && pc.min_width.value == 120.0f, "min_width эхо");
	CHECK(pc.max_width.set && pc.max_width.value == 260.0f, "max_width эхо");
	CHECK(!pc.min_height.set && !pc.max_height.set, "unset constraint читается заданным");
	printf("[ok] panel constraints echo: min_w=%g max_w=%g (min_h unset=%d max_h unset=%d)\n",
		pc.min_width.value, pc.max_width.value, !pc.min_height.set, !pc.max_height.set);

	/* 2) Настройка против факта: Percent(60) из 440 = 264, кламп max = 260. */
	FormaDimensions pd = forma_widget_get_dimensions(panel);
	CHECK(pd.width.set && pd.width.mode == FORMA_SIZE_PERCENT && pd.width.value > 59.99f
		&& pd.width.value < 60.01f, "get_dimensions не эхо настройки");
	FormaRect pb = {0};
	CHECK(forma_widget_get_bounds(panel, &pb), "bounds(panel)");
	printf("[ok] panel: setting Percent(%g) -> bounds %gx%g\n", pd.width.value, pb.width, pb.height);
	CHECK(pb.width > 258.5f && pb.width < 261.5f, "max_width не клампит");

	/* 3) min_width поднимает Fixed(10); max_height режет Fixed(400). */
	FormaRect sb = {0};
	CHECK(forma_widget_get_bounds(stubborn, &sb), "bounds(stubborn)");
	printf("[ok] stubborn: Fixed(10)xFixed(400) -> %gx%g\n", sb.width, sb.height);
	CHECK(sb.width >= 47.0f, "min_width не поднят");
	CHECK(sb.height <= 12.5f, "max_height не срезан");

	/* 4) Императивный цикл на loose: пусто -> set -> эхо -> clear -> пусто. */
	FormaConstraints lc0 = {0};
	lc0.min_width = forma_metric(999.0f); /* мусор: get обязан сбросить в unset */
	CHECK(forma_widget_get_constraints(loose, &lc0), "get(loose) до set");
	CHECK(!lc0.min_width.set, "чистый виджет отдаёт set=true");
	FormaConstraints c = {0};
	c.min_width = forma_metric(220.0f);
	c.max_height = forma_metric(40.0f);
	CHECK(forma_widget_set_constraints(loose, &c), "forma_widget_set_constraints");
	FormaConstraints ce = {0};
	CHECK(forma_widget_get_constraints(loose, &ce) && ce.min_width.value == 220.0f
		&& ce.max_height.value == 40.0f && !ce.max_width.set, "эхо set не совпал");
	forma_window_invalidate(win);
	forma_window_render(win);
	FormaRect lb = {0};
	CHECK(forma_widget_get_bounds(loose, &lb), "bounds(loose)");
	printf("[ok] loose after constraints: bounds %gx%g (min_w=220 max_h=40)\n", lb.width, lb.height);
	CHECK(lb.width >= 219.0f && lb.height <= 40.5f, "layout игнорирует constraints");

	CHECK(forma_widget_clear_constraints(loose), "forma_widget_clear_constraints");
	FormaConstraints la = {0};
	la.min_width = forma_metric(777.0f);
	la.max_height = forma_metric(777.0f);
	CHECK(forma_widget_get_constraints(loose, &la), "get после clear");
	CHECK(!la.min_width.set && !la.max_height.set, "constraints пережили clear");
	printf("[ok] clear_constraints -> все set=false\n");

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex17_constraints\n");
	return 0;
}
