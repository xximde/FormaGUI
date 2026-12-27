/*
 * twin_ex16_table_multi.c — C-двойник примера 16 (recycler с двумя шаблонами).
 *
 * Повторяет Rust-пример с одним существенным отличием: ядро выбирает шаблон
 * через template_fn, а высота записей может идти из height_fn — оба крючка
 * существуют в C (forma_recycler.h) но НЕ открыты в safe-слое Rust. Поэтому
 * в двойнике ЖИВЫ ОБА шаблона (чётные строки — template 1, нечётные — 2) и
 * работает height_fn; приоритетная матрица «item_set_height override >
 * height_fn > default_item_height» проверяется переопределением на части
 * строк. Это и есть доказательство гэпа, который Rust-пример фиксирует
 * assert-ом «второй шаблон не инстанцируется».
 *
 * Окно не показывается. Сборка (из корня репозитория):
 *   gcc twin_ex16_table_multi.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex16_table_multi.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)
#define CHECK_FORMA(x) do { if (!(x)) { fprintf(stderr, "FAIL: %s\n", #x); exit(1); } } while (0)

static FormaWindow *g_win;
static unsigned g_created[3];   /* [1]=tpl1, [2]=tpl2 */
static unsigned g_bound[3];
static unsigned g_height_over;  /* строки с item_set_height override */
static float g_even_h = -1.0f, g_odd_h = -1.0f; /* эхо heights на кадр-снимке */

static FormaWidget *create_cb(unsigned tid, void *ud) {
	(void)ud;
	g_created[tid]++;
	return forma_box_create(g_win, &(FormaBoxConfig){
		.direction = FORMA_DIRECTION_HORIZONTAL, .padding = forma_padding(4.0f)});
}

static unsigned template_cb(uint64_t index, void *ud) {
	(void)ud;
	return (index % 2 == 0) ? 1u : 2u; /* оба шаблона инстанцируются */
}

static float height_cb(uint64_t index, void *ud) {
	(void)ud;
	return (index % 2 == 0) ? 40.0f : 20.0f; /* height_fn: чередование */
}

static void bind_cb(FormaWidget *item, uint64_t index, void *ud) {
	unsigned tid = (unsigned)(uintptr_t)ud;
	g_bound[tid]++;
	/* Приоритетная матрица: на чётных записях шаблона 1 ставим override 50 —
	 * он обязан победить height_fn(40). */
	if (tid == 1 && index % 4 == 0) {
		CHECK_FORMA(forma_recycler_item_set_height(item, forma_metric(50.0f)));
		g_height_over++;
	}
	float h = 0.0f;
	if (forma_recycler_item_get_height(item, &h)) {
		if (tid == 1 && g_even_h < 0.0f) g_even_h = h;
		if (tid == 2 && g_odd_h < 0.0f) g_odd_h = h;
	}
}


int main(void) {
	g_win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — multi-template table (C twin)"),
		.width = 520, .height = 420, .root_color = forma_color_hex("#070b18")));
	CHECK(g_win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf",
		getenv("FORMA_FONTS_DIR") && *getenv("FORMA_FONTS_DIR") ? getenv("FORMA_FONTS_DIR") : "fonts");
	FormaFont *font = forma_font_load(g_win, fontpath, 16.0f);
	if (font) forma_window_set_font(g_win, font);

	FormaWidget *grid_slot = NULL;
	FormaUIResult built = forma_ui_build(g_win, FuiBox(
		.name = forma_string("root"), .direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		FuiChildren(
			FuiLabel(.name = forma_string("title"), .text = forma_string("CARGO MANIFEST"),
				.font_size = forma_metric(18.0f)),
			FuiRecycler(.name = forma_string("grid"),
				.size = { .width = forma_size_fill(), .height = forma_size_fill() },
				.direction = FORMA_DIRECTION_VERTICAL, .spacing = forma_spacing(2.0f),
				.default_item_height = forma_metric(26.0f),
				.max_instances = forma_count(10), .overscan = forma_metric(40.0f),
				.scrollable = forma_bool(true), .clip = forma_bool(true),
				.template_fn = template_cb, .template_userdata = NULL,
				.height_fn = height_cb, .height_userdata = NULL,
				.out = &grid_slot))));
	CHECK(built.error == FORMA_UI_OK, "forma_ui_build");
	CHECK(grid_slot, "out слот recycler");

	FormaRecyclerTemplate t1 = { .template_id = 1, .create = create_cb, .bind = bind_cb,
		.unbind = NULL, .userdata = (void *)(uintptr_t)1, .fill = NULL };
	FormaRecyclerTemplate t2 = { .template_id = 2, .create = create_cb, .bind = bind_cb,
		.unbind = NULL, .userdata = (void *)(uintptr_t)2, .fill = NULL };
	CHECK(forma_recycler_add_template(grid_slot, &t1), "add_template(1)");
	CHECK(forma_recycler_add_template(grid_slot, &t2), "add_template(2)");
	CHECK(forma_recycler_set_count(grid_slot, 30), "set_count(30)");
	CHECK(forma_recycler_get_count(grid_slot) == 30, "get_count эхо");

	for (int i = 0; i < 4; i++) {
		forma_window_invalidate(g_win);
		forma_window_render(g_win);
		(void)forma_window_wait_event(g_win, 1);
	}

	printf("[ok] created: tpl1=%u tpl2=%u; binds: tpl1=%u tpl2=%u\n",
		g_created[1], g_created[2], g_bound[1], g_bound[2]);
	CHECK(g_created[1] > 0 && g_created[2] > 0, "template_fn не вызвал оба шаблона");
	CHECK(g_height_over > 0, "ни одна строка не получила override");
	/* Эхо приоритетов: чётная строка tpl1 с override → 50 (не 40 из height_fn);
	 * строка tpl2 (нечёт) без override → height_fn = 20. */
	printf("[ok] item_get_height: tpl1 override-строка = %g (height_fn дал бы 40), tpl2 = %g\n",
		g_even_h, g_odd_h);
	CHECK(g_even_h > 49.9f && g_even_h < 50.1f, "override не победил height_fn");
	CHECK(g_odd_h > 19.9f && g_odd_h < 20.1f, "height_fn не применяется без override");

	/* Мутация модели: сжать, вернуть, точечно обновить — rebind переиспользует. */
	unsigned c_before = g_created[1] + g_created[2], b_before = g_bound[1] + g_bound[2];
	CHECK(forma_recycler_set_count(grid_slot, 6), "set_count(6)");
	for (int i = 0; i < 2; i++) { forma_window_invalidate(g_win); forma_window_render(g_win); }
	CHECK(forma_recycler_set_count(grid_slot, 30), "set_count(30)");
	CHECK(forma_recycler_notify_changed(grid_slot, 0, 30), "notify_changed");
	CHECK(forma_recycler_refresh(grid_slot), "refresh");
	for (int i = 0; i < 2; i++) { forma_window_invalidate(g_win); forma_window_render(g_win); }
	unsigned c_after = g_created[1] + g_created[2], b_after = g_bound[1] + g_bound[2];
	printf("[ok] rebind: created %u->%u, binds %u->%u\n", c_before, c_after, b_before, b_after);
	CHECK(b_after > b_before, "rebind не произошёл");
	CHECK((c_after - c_before) <= (b_after - b_before), "экземпляры плодятся вместо переиспользования");

	CHECK(forma_recycler_scroll_to(grid_slot, 24), "scroll_to(24)");
	forma_window_render(g_win);
	FormaRect gb;
	CHECK(forma_widget_get_bounds(grid_slot, &gb) && gb.height > 100.0f, "viewport схлопнулся");
	printf("[ok] viewport = %gx%g @ %g,%g\n", gb.width, gb.height, gb.x, gb.y);

	CHECK(forma_recycler_destroy(grid_slot), "forma_recycler_destroy");
	forma_window_render(g_win); /* отсроченное уничтожение — после render */

	forma_window_request_close(g_win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(g_win);
	printf("PASS twin_ex16_table_multi\n");
	return 0;
}
