/* VQ-05: thumb slider вертикально смещён на ≤1 px (floorf).
 *
 * Центрирование thumb по Y использовало floorf(bounds.y + (bounds.h -
 * thumb_height) * 0.5f): при дробном delta >= x.5 ползунок уходил на
 * пиксель ниже геометрического центра. Исправление — roundf (ближайший
 * пиксель); X-геометрия не снапится вовсе и не изменена.
 *
 * Проверка: headless-кадр через vtable enter() (паттерн
 * test_switch_geometry); thumb опознаётся как RECT_FILLED размером
 * thumb_width x thumb_height (16x16 по умолчанию).
 *
 * usage: test_slider_thumb_round
 * exit: 0 = pass, >0 = число упавших проверок
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

typedef struct {
	float x, y, w, h;
	int count;      /* всего 16x16-rect'ов */
} ThumbRect;

static float probe_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 7.0f;
}

static bool draw_frame(struct nk_context *nk, FormaWidget *slider, float cell_x, float cell_y, float w, float h) {
	static struct nk_user_font font;
	memset(nk, 0, sizeof(*nk));
	nk_init_default(nk, 0);
	font.height = 13.0f;
	font.width = probe_font_width;
	nk->style.font = &font;
	nk->style.window.background = nk_rgba(0, 0, 0, 0);
	nk->style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	nk->style.window.padding = nk_vec2(0.0f, 0.0f);
	nk->style.window.group_padding = nk_vec2(0.0f, 0.0f);
	if (!nk_begin(nk, "probe", nk_rect(0.0f, 0.0f, w + cell_x + 20.0f, h + cell_y + 20.0f),
		NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
		nk_free(nk);
		return false;
	}
	nk_layout_space_begin(nk, NK_STATIC, h + cell_y + 20.0f, 1);
	nk_layout_space_push(nk, nk_rect(cell_x, cell_y, w, h));
	slider->klass->enter(slider, nk);
	nk_layout_space_end(nk);
	nk_end(nk);
	return true;
}

static ThumbRect collect_thumb(struct nk_context *nk, float tw, float th) {
	ThumbRect t = {0.0f, 0.0f, 0.0f, 0.0f, 0};
	const struct nk_command *cmd;
	nk_foreach(cmd, nk) {
		if (cmd->type != NK_COMMAND_RECT_FILLED) continue;
		const struct nk_command_rect_filled *r = (const struct nk_command_rect_filled *)cmd;
		if (fabsf(r->w - tw) > 0.01f || fabsf(r->h - th) > 0.01f) continue;
		if (t.count == 0) {
			t.x = r->x;
			t.y = r->y;
			t.w = r->w;
			t.h = r->h;
		}
		t.count++;
	}
	return t;
}

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI slider thumb VQ-05"), .width = 300, .height = 300
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* value 0.0 -> ratio 0 -> thumb у левого края: x = cell_x (не снапится). */
static int scenario(const char *tag, float cell_x, float cell_y, float w, float h,
	float expect_y) {
	FormaWindow *window = test_window();
	if (!window) {
		printf("slider-thumb: FAIL %s window create\n", tag);
		return 1;
	}
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h)
	));
	if (!slider || !forma_widget_add(root, slider)) {
		printf("slider-thumb: FAIL %s slider create/add\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, slider, cell_x, cell_y, w, h)) {
		printf("slider-thumb: FAIL %s headless begin\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	ThumbRect t = collect_thumb(&nk, 16.0f, 16.0f);
	nk_free(&nk);
	forma_window_destroy(window);

	int fails = 0;
	if (t.count != 1) {
		printf("slider-thumb: FAIL %s thumb 16x16 rects=%d expected 1\n", tag, t.count);
		fails++;
	}
	if (t.count == 1) {
		float want_y = roundf(cell_y + (h - 16.0f) * 0.5f);
		if (fabsf(want_y - expect_y) > 0.01f) {
			printf("slider-thumb: FAIL %s scenario expect_y=%g inconsistent with roundf=%g\n",
				tag, expect_y, want_y);
			fails++;
		}
		if (fabsf(t.y - expect_y) > 0.01f) {
			printf("slider-thumb: FAIL %s thumb y=%g expected %g (floorf gave %g)\n",
				tag, t.y, expect_y, floorf(cell_y + (h - 16.0f) * 0.5f));
			fails++;
		}
		if (fabsf(t.x - cell_x) > 0.01f) {
			printf("slider-thumb: FAIL %s thumb x=%g expected %g (ratio 0, unsnapped)\n",
				tag, t.x, cell_x);
			fails++;
		}
	}
	if (fails == 0) printf("slider-thumb: OK %s (cell %g,%g %gx%g -> y=%g)\n", tag, cell_x, cell_y, w, h, t.y);
	return fails;
}

int forma_test_entry_test_slider_thumb_round(int argc, char **argv) {
    (void)argc; (void)argv;
	int fails = 0;
	/* delta = 7.5: floorf давал y=17 (−1 px от центра), roundf даёт 18. */
	fails += scenario("half-delta 100x31", 10.0f, 10.0f, 100.0f, 31.0f, 18.0f);
	/* Дробный cell_y: 10.5 + 7.25 = 17.75 -> 18 (floorf давал 17).
	 * cell_y дробный, cell_x целые: short-поля draw-команд хранят только
	 * целые X (формат команд не меняется в P1). */
	fails += scenario("fractional cell_y 100x30.5", 10.0f, 10.5f, 100.0f, 30.5f, 18.0f);
	/* Целое центрирование: поведение не меняется (18 == 18). */
	fails += scenario("integer center 100x32", 10.0f, 10.0f, 100.0f, 32.0f, 18.0f);
	if (fails == 0) printf("test_slider_thumb_round: PASS\n");
	else printf("test_slider_thumb_round: %d FAIL(s)\n", fails);
	return fails;
}
