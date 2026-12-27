/*
 * twin_ex19_clipping.c — C-двойник примера 19 (геометрический клип).
 *
 * Контракт forma_widget.h:165: forma_widget_get_bounds возвращает ПОЛНЫЙ
 * прямоугольник до обрезки родителем; clip влияет только на растеризацию.
 * Двойник повторяет Rust-последовательность: FuiBox(clip=true) с ребёнком
 * 400x300 -> 3 кадра -> forma_box_get (эхо clip / unset) -> сравнение rect'ов
 * и точки за краем -> forma_box_set(clip=false/true) -> повторное чтение
 * bounds (не изменились: клип геометрически layout не трогает).
 *
 * Окно не показывается. Сборка (из корня репозитория):
 *   gcc twin_ex19_clipping.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex19_clipping.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

static int rect_contains(FormaRect r, float px, float py) {
	return px >= r.x && py >= r.y && px < r.x + r.width && py < r.y + r.height;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — clipping (C twin)"),
		.width = 480, .height = 360, .root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf",
		getenv("FORMA_FONTS_DIR") && *getenv("FORMA_FONTS_DIR") ? getenv("FORMA_FONTS_DIR") : "fonts");
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");

	FormaWidget *clipper = NULL, *escapee = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"), .direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f),
		FuiChildren(
			FuiBox(.name = forma_string("clipper"),
				.size = { .width = forma_size_fixed(160.0f), .height = forma_size_fixed(120.0f) },
				.clip = forma_bool(true), .direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(4.0f), .out = &clipper,
				FuiChildren(
					FuiLabel(.name = forma_string("inside"), .text = forma_string("visible"),
						.size.width = forma_size_fill()),
					FuiBox(.name = forma_string("escapee"),
						.size = { .width = forma_size_fixed(400.0f), .height = forma_size_fixed(300.0f) },
						.out = &escapee))))));
	CHECK(built.error == FORMA_UI_OK, "forma_ui_build");
	CHECK(clipper && escapee, "out-слоты");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* Эхо флага clip. Unset читается ЭФФЕКТИВНЫМ состоянием: forma_box_get
	 * заполняет clip через forma_bool(...) (forma_box.c:913-914), поэтому
	 * set=1 при value=0, а не set=0. */
	FormaBoxConfig cc = {0};
	CHECK(forma_box_get(clipper, &cc) && cc.clip.set && cc.clip.value, "clip эхо");
	FormaBoxConfig ec = {0};
	ec.clip = forma_bool(true);
	CHECK(forma_box_get(escapee, &ec) && ec.clip.set && !ec.clip.value,
		"эффективный clip прочитан иначе");
	printf("[ok] clipper.clip=%d (set=%d); escapee.clip={set=%d,value=%d} (effective)\n",
		cc.clip.value, cc.clip.set, ec.clip.set, ec.clip.value);

	/* Полные rect'ы до клипа. */
	FormaRect cb = {0}, eb = {0};
	CHECK(forma_widget_get_bounds(clipper, &cb), "bounds(clipper)");
	CHECK(forma_widget_get_bounds(escapee, &eb), "bounds(escapee)");
	printf("[ok] clipper = %gx%g @ %g,%g; escapee = %gx%g @ %g,%g (full, pre-clip)\n",
		cb.width, cb.height, cb.x, cb.y, eb.width, eb.height, eb.x, eb.y);
	CHECK(cb.width > 158.5f && cb.width < 161.5f, "контейнер не 160px");
	CHECK(eb.width > 398.5f && eb.width < 401.5f, "bounds уже обрезаны ядром — контракт нарушен");
	CHECK(eb.width > cb.width && eb.height > cb.height, "переполнения нет");

	/* Точка в перекрывающей клип зоне: внутри полного rect ребёнка, снаружи
	 * контейнера — именно её режет render-time clip. */
	float px = cb.x + cb.width + 40.0f, py = cb.y + 20.0f;
	CHECK(rect_contains(eb, px, py), "точка вне полного rect ребёнка — тест невалиден");
	CHECK(!rect_contains(cb, px, py), "точка внутри контейнера — переполнение не покрыто");
	printf("[ok] hidden by clip: %gx%g overhang\n", eb.width - cb.width, eb.height - cb.height);
	CHECK(eb.width - cb.width > 200.0f && eb.height - cb.height > 150.0f, "запас переполнения мал");

	/* Переключение клипа: эхо false -> true; геометрия не двигается. */
	CHECK(forma_box_set(clipper, &(FormaBoxConfig){ .clip = forma_bool(false) }), "box_set(clip=false)");
	CHECK(forma_box_get(clipper, &cc) && cc.clip.set && !cc.clip.value, "false ≠ unset");
	CHECK(forma_box_set(clipper, &(FormaBoxConfig){ .clip = forma_bool(true) }), "box_set(clip=true)");
	CHECK(forma_box_get(clipper, &cc) && cc.clip.value, "возврат clip=true не эхом");
	forma_window_invalidate(win);
	forma_window_render(win);
	FormaRect eb2 = {0};
	CHECK(forma_widget_get_bounds(escapee, &eb2), "bounds повторно");
	CHECK(eb2.width == eb.width, "bounds зависят от флага клипа");
	printf("[ok] escapee width stable = %g после toggle\n", eb2.width);

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex19_clipping\n");
	return 0;
}
