/* VQ-06: контур spinner рисовался по не-insetted bounds.
 *
 * nk_stroke_rect ведёт stroke по центру пути: внешний полутолщины сегмент
 * выходил за пределы bounds widget'а и упирался в соседнюю ячейку/клип.
 * Исправление: stroke-rect инсеттируется на border_width*0.5 по каждой
 * стороне (радиус клампится к высоте инсеттированного прямоугольника).
 *
 * Проверка: headless-кадр через vtable enter() (паттерн
 * test_switch_geometry); контур опознаётся как NK_COMMAND_RECT с
 * line_thickness == border_width. Короткие int16-поля команд держат
 * x/y только целыми, поэтому различие до/после — в w/h:
 * до инсетта (100,24), после — (99,23) при border_width 1.
 *
 * usage: test_spinner_border_inset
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
	float w, h;
	float rounding;
	int count;
} BorderRect;

static float probe_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 7.0f;
}

static bool draw_frame(struct nk_context *nk, FormaWidget *spinner, float w, float h) {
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
	if (!nk_begin(nk, "probe", nk_rect(0.0f, 0.0f, w + 30.0f, h + 30.0f),
		NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
		nk_free(nk);
		return false;
	}
	nk_layout_space_begin(nk, NK_STATIC, h + 30.0f, 1);
	nk_layout_space_push(nk, nk_rect(10.0f, 10.0f, w, h));
	spinner->klass->enter(spinner, nk);
	nk_layout_space_end(nk);
	nk_end(nk);
	return true;
}

static BorderRect collect_border(struct nk_context *nk, float border_width) {
	BorderRect t = {0.0f, 0.0f, 0, 0};
	const struct nk_command *cmd;
	nk_foreach(cmd, nk) {
		if (cmd->type != NK_COMMAND_RECT) continue;
		const struct nk_command_rect *r = (const struct nk_command_rect *)cmd;
		if (r->line_thickness != border_width) continue;
		t.w = r->w;
		t.h = r->h;
		t.rounding = r->rounding;
		t.count++;
	}
	return t;
}

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI spinner border VQ-06"), .width = 300, .height = 300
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

static int scenario(const char *tag, float w, float h, float border_width,
	float radius, float expect_rounding) {
	FormaWindow *window = test_window();
	if (!window) {
		printf("spinner-border: FAIL %s window create\n", tag);
		return 1;
	}
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h),
		.border.width = forma_metric(border_width), .rounding = forma_rounding(radius)
	));
	if (!spinner || !forma_widget_add(root, spinner)) {
		printf("spinner-border: FAIL %s spinner create/add\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, spinner, w, h)) {
		printf("spinner-border: FAIL %s headless begin\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	BorderRect t = collect_border(&nk, border_width);
	nk_free(&nk);
	forma_window_destroy(window);

	int fails = 0;
	if (t.count != 1) {
		printf("spinner-border: FAIL %s border rects=%d expected 1\n", tag, t.count);
		fails++;
	}
	if (t.count == 1) {
		/* Инсетт на 0.5*border_width с каждой стороны: w/h на border_width
		 * меньше bounds. До исправления контур рисовался (w, h) целиком. */
		float want_w = w - border_width;
		float want_h = h - border_width;
		if (fabsf(t.w - want_w) > 0.01f || fabsf(t.h - want_h) > 0.01f) {
			printf("spinner-border: FAIL %s border %gx%g expected %gx%g (un-insetted bounds: %gx%g)\n",
				tag, t.w, t.h, want_w, want_h, w, h);
			fails++;
		}
		if (expect_rounding >= 0 && fabsf(t.rounding - expect_rounding) > 0.01f) {
			printf("spinner-border: FAIL %s rounding=%g expected %g (un-insetted clamp: %g)\n",
				tag, t.rounding, expect_rounding, h / 2.0f);
			fails++;
		}
	}
	if (fails == 0) printf("spinner-border: OK %s (%gx%g border %g -> stroke %gx%g)\n",
		tag, w, h, border_width, t.w, t.h);
	return fails;
}

int forma_test_entry_test_spinner_border_inset(int argc, char **argv) {
    (void)argc; (void)argv;
	int fails = 0;
	/* Дефолтный border_width 1: контур внутри bounds. */
	fails += scenario("border 1", 100.0f, 24.0f, 1.0f, 7.0f, -1);
	/* Толще контур: инсетт пропорционален толщине. */
	fails += scenario("border 2", 100.0f, 24.0f, 2.0f, 7.0f, -1);
	/* Скруглённый spinner: радиус клампится к инсеттированной высоте
	 * (radius 20 > h/2: 24/2 = 12 не подходит, кламп к инсеттированной
	 * 23/2 = 11.5; float-домен 2.0.0 хранит 11.5 без усечения до 11). */
	fails += scenario("border 1 radius 20", 100.0f, 24.0f, 1.0f, 20.0f, 11.5f);
	if (fails == 0) printf("test_spinner_border_inset: PASS\n");
	else printf("test_spinner_border_inset: %d FAIL(s)\n", fails);
	return fails;
}
