/*
 * twin_ex18_scrolling.c — C-двойник примера 18 (прокручиваемые контейнеры).
 *
 * Как и Rust-пример, опирается на наблюдаемые контракты: в ядре НЕТ
 * forma_box_set_scrollable (scrollable — поле config/узла, меняется только
 * forma_box_set) и НЕТ forma_widget_get_scroll (состояние скролла box наружу
 * не читается). Скролл доказывается по recycler: bind помнит индекс каждого
 * экземпляра, после forma_recycler_scroll_to(30) экземпляр записи 0 привязан
 * к записи >= 25, а создавание новых экземпляров не растёт пропорционально.
 * Эхо forma_box_get различает unset / true / false (FormaBool.set).
 *
 * Окно не показывается. Сборка (из корня репозитория):
 *   gcc twin_ex18_scrolling.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex18_scrolling.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

static FormaWindow *g_win;
static unsigned g_created, g_bound;
static FormaWidget *g_first_row;

/* Карта «экземпляр -> последний индекс» (C-аналог HashMap из Rust-примера). */
#define MAXROWS 32
struct row_ref { FormaWidget *row; uint64_t index; };
static struct row_ref g_last[MAXROWS];
static int g_last_n;

static uint64_t last_index_of(FormaWidget *row) {
	for (int i = 0; i < g_last_n; i++)
		if (g_last[i].row == row) return g_last[i].index;
	return (uint64_t)-1;
}

static FormaWidget *create_cb(unsigned tid, void *ud) {
	(void)tid; (void)ud;
	g_created++;
	return forma_box_create(g_win, &(FormaBoxConfig){ .padding = forma_padding(2.0f) });
}

static void bind_cb(FormaWidget *item, uint64_t index, void *ud) {
	(void)ud;
	g_bound++;
	if (!g_first_row && index == 0) g_first_row = item;
	int found = 0;
	for (int i = 0; i < g_last_n; i++)
		if (g_last[i].row == item) { g_last[i].index = index; found = 1; break; }
	if (!found && g_last_n < MAXROWS) g_last[g_last_n++] = (struct row_ref){ item, index };
}

int main(void) {
	g_win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — scrolling (C twin)"),
		.width = 460, .height = 420, .root_color = forma_color_hex("#070b18")));
	CHECK(g_win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf",
		getenv("FORMA_FONTS_DIR") && *getenv("FORMA_FONTS_DIR") ? getenv("FORMA_FONTS_DIR") : "fonts");
	FormaFont *font = forma_font_load(g_win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(g_win, font), "forma_window_set_font");

	FormaWidget *root_slot = NULL, *viewport = NULL, *list = NULL;
	FormaUIResult built = forma_ui_build(g_win, FuiBox(
		.name = forma_string("root"), .direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f),
		.clip = forma_bool(true), .out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("title"), .text = forma_string("HANGAR FEED"),
				.font_size = forma_metric(16.0f)),
			FuiBox(.name = forma_string("viewport"),
				.size = { .width = forma_size_fill(), .height = forma_size_fixed(120.0f) },
				.scrollable = forma_bool(true), .clip = forma_bool(true),
				.out = &viewport,
				FuiChildren(
					FuiBox(.name = forma_string("tall"), .direction = FORMA_DIRECTION_VERTICAL,
						.size = { .width = forma_size_fill(), .height = forma_size_fixed(900.0f) },
						FuiChildren(
							FuiLabel(.name = forma_string("top"), .text = forma_string("line A"),
								.size.width = forma_size_fill()),
							FuiLabel(.name = forma_string("bottom"), .text = forma_string("line B"),
								.size.width = forma_size_fill()))))),
			FuiRecycler(.name = forma_string("list"),
				.size = { .width = forma_size_fill(), .height = forma_size_fill() },
				.direction = FORMA_DIRECTION_VERTICAL, .spacing = forma_spacing(2.0f),
				.default_item_height = forma_metric(24.0f), .max_instances = forma_count(8),
				.overscan = forma_metric(48.0f),
				.scrollable = forma_bool(true), .clip = forma_bool(true),
				.out = &list))));
	CHECK(built.error == FORMA_UI_OK, "forma_ui_build");
	CHECK(root_slot && viewport && list, "out-слоты");

	FormaRecyclerTemplate tpl = { .template_id = 1, .create = create_cb, .bind = bind_cb,
		.userdata = NULL };
	CHECK(forma_recycler_add_template(list, &tpl), "add_template");
	CHECK(forma_recycler_set_count(list, 60), "set_count(60)");

	for (int i = 0; i < 4; i++) {
		forma_window_invalidate(g_win);
		forma_window_render(g_win);
		(void)forma_window_wait_event(g_win, 1);
	}

	/* 1) Эхо флагов: узловой scrollable/clip прочитан, unset у корня — set=false. */
	FormaBoxConfig vc = {0};
	CHECK(forma_box_get(viewport, &vc), "forma_box_get(viewport)");
	CHECK(vc.scrollable.set && vc.scrollable.value, "декларативный scrollable не лёг");
	CHECK(vc.clip.set && vc.clip.value, "декларативный clip не лёг");
	/* `forma_box_get` заполняет scrollable/clip эффективным состоянием
	 * (forma_box.c:913-914), поэтому флаг set истинен всегда, а value —
	 * эффективный флаг. Unset в конфигурации читается как set=true +
	 * value=false, а не как set=false. */
	FormaBoxConfig rc = {0};
	rc.scrollable = forma_bool(true);
	CHECK(forma_box_get(root_slot, &rc) && rc.scrollable.set && !rc.scrollable.value,
		"эффективный box-флаг прочитан иначе");
	printf("[ok] viewport.scrollable=%d clip=%d; root.scrollable={set=%d,value=%d} (effective)\n",
		vc.scrollable.value, vc.clip.value, rc.scrollable.set, rc.scrollable.value);

	/* 2) Переключение тем же forma_box_set (отдельного set_scrollable в ядре нет). */
	CHECK(forma_box_set(viewport, &(FormaBoxConfig){ .scrollable = forma_bool(false) }),
		"forma_box_set(scrollable=false)");
	CHECK(forma_box_get(viewport, &vc) && vc.scrollable.set && !vc.scrollable.value,
		"false обязан читаться set=true,value=false");
	CHECK(forma_box_set(viewport, &(FormaBoxConfig){ .scrollable = forma_bool(true) }),
		"возврат scrollable=true");
	printf("[ok] box scrollable toggle true->false->true через box_set/box_get\n");

	/* 3) Скролл recycler: экземпляр записи 0 уезжает на запись >= 25. */
	CHECK(g_first_row != NULL, "bind(0) не вызывался");
	unsigned b_before = g_bound, c_before = g_created;
	CHECK(forma_recycler_scroll_to(list, 30), "scroll_to(30)");
	for (int i = 0; i < 2; i++) {
		forma_window_invalidate(g_win);
		forma_window_render(g_win);
		(void)forma_window_wait_event(g_win, 1);
	}
	uint64_t moved = last_index_of(g_first_row);
	printf("[ok] row#0 index after scroll_to(30): %llu; binds %u->%u, created %u->%u\n",
		(unsigned long long)moved, b_before, g_bound, c_before, g_created);
	CHECK(moved >= 25, "скролл не переставил записи");
	CHECK(g_bound > b_before, "bind не переписывал строки");
	CHECK((g_created - c_before) * 2 <= (g_bound - b_before), "переиспользования нет");

	/* 4) Viewport геометрия + возврат к началу. */
	FormaRect lb = {0};
	CHECK(forma_widget_get_bounds(list, &lb) && lb.height > 60.0f, "viewport списка схлопнулся");
	printf("[ok] list viewport = %gx%g\n", lb.width, lb.height);
	CHECK(forma_recycler_scroll_to(list, 0), "scroll_to(0)");
	forma_window_render(g_win);
	printf("[ok] after scroll_to(0): index row#0 = %llu\n",
		(unsigned long long)last_index_of(g_first_row));

	CHECK(forma_recycler_destroy(list), "recycler_destroy");
	forma_window_render(g_win);
	forma_window_request_close(g_win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(g_win);
	printf("PASS twin_ex18_scrolling\n");
	return 0;
}
