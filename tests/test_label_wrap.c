#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * L1 (этап II): constrained-измерение.
 *
 * - Label WRAP с AUTO-высотой измеряется при итоговой ширине: высота =
 *   число строк * высота шрифта + padding (раньше измерялся одной строкой
 *   без ограничения и в вертикальном Box получал слишком тесный слот).
 * - '\n' в WRAP — жёсткий разрыв: measure и draw используют одну разбивку.
 * - Вложенный вертикальный Box AUTO-высоты учитывает wrapped-высоту детей;
 *   FloatLayout AUTO-высоты — тоже.
 * - CLIP/ELLIPSIS остаются однострочными.
 *
 * Проверка через фактические bounds arranged-кадра (forma_widget_get_bounds).
 */

static FormaWindow *forma_test_window(const char *title) {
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

static bool forma_test_near(float value, float expected) {
	float diff = value - expected;
	if (diff < 0.0f) diff = -diff;
	return diff <= 1.5f;
}

static bool forma_test_bounds(FormaWidget *widget, FormaRect *out) {
	return forma_widget_get_bounds(widget, out);
}

/* Корневой вертикальный Box без padding/spacing. */
static FormaWidget *forma_test_vroot(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static const char g_long_text[] =
	"word word word word word word word word word word word word "
	"word word word word word word word word word word word word "
	"word word word word word word word word word word word word";

/* ---------- 1. WRAP+AUTO высота растёт с числом строк ---------- */

static int test_wrap_auto_height(void) {
	FormaWindow *window = forma_test_window("wrap auto");
	if (!window) return 1;
	FormaWidget *root = forma_test_vroot(window);
	if (!root) return 2;

	FormaWidget *single = forma_label_create(window, forma_label_config(
		.text = forma_string("one"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	FormaWidget *wrapped = forma_label_create(window, forma_label_config(
		.text = forma_string(g_long_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	if (!single || !wrapped || !forma_widget_add(root, single) ||
		!forma_widget_add(root, wrapped)) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	FormaRect rs, rw;
	if (!forma_test_bounds(single, &rs) || !forma_test_bounds(wrapped, &rw)) {
		forma_window_destroy(window);
		return 4;
	}
	/* Однострочная метка: высота строки шрифта. */
	if (!forma_test_near(rs.height, 18.0f) || rs.width < 790.0f) {
		forma_window_destroy(window);
		return 5;
	}
	/* WRAP: длинный текст занимает несколько строк — минимум вдвое выше
	 * однострочной; FILL-ширина сжимает до slot'а. */
	if (rw.height < rs.height * 2.0f) { forma_window_destroy(window); return 6; }
	if (rw.width < 790.0f) { forma_window_destroy(window); return 7; }

	/* Тот же текст при широком явном окне даёт меньше строк, чем в узком:
	 * измерение зависит от доступной ширины. Сравниваем с меткой в узком
	 * FIXED-слоте: высота больше, чем у FILL-метки на 800px. */
	FormaWidget *narrow = forma_label_create(window, forma_label_config(
		.text = forma_string(g_long_text), .size.width = forma_size_fixed(150.0f), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	if (!narrow || !forma_widget_add(root, narrow)) { forma_window_destroy(window); return 8; }
	forma_window_render(window);
	FormaRect rn;
	if (!forma_test_bounds(narrow, &rn)) { forma_window_destroy(window); return 9; }
	if (rn.height <= rw.height) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. '\n' — жёсткий разрыв, measure == draw ---------- */

static int test_wrap_newlines(void) {
	FormaWindow *window = forma_test_window("wrap newlines");
	if (!window) return 20;
	FormaWidget *root = forma_test_vroot(window);
	if (!root) return 21;

	FormaWidget *single = forma_label_create(window, forma_label_config(
		.text = forma_string("a"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	/* "a\nb\nc": три строки, включая пустой сегмент между \n\n. */
	FormaWidget *multi = forma_label_create(window, forma_label_config(
		.text = forma_string("a\nb\nc"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	/* "a\n\nb": a, пустая строка, b — тоже три. */
	FormaWidget *blank = forma_label_create(window, forma_label_config(
		.text = forma_string("a\n\nb"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	if (!single || !multi || !blank || !forma_widget_add(root, single) ||
		!forma_widget_add(root, multi) || !forma_widget_add(root, blank)) {
		forma_window_destroy(window);
		return 22;
	}

	forma_window_render(window);
	FormaRect rs, rm, rb;
	if (!forma_test_bounds(single, &rs) || !forma_test_bounds(multi, &rm) ||
		!forma_test_bounds(blank, &rb)) { forma_window_destroy(window); return 23; }

	/* Три строки в обоих multi-случаях. */
	if (!forma_test_near(rm.height, rs.height * 3.0f)) { forma_window_destroy(window); return 24; }
	if (!forma_test_near(rb.height, rs.height * 3.0f)) { forma_window_destroy(window); return 25; }

	/* CLIP-метка с тем же '\n'-текстом остаётся однострочной. */
	FormaWidget *clip = forma_label_create(window, forma_label_config(
		.text = forma_string("a\nb\nc"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!clip || !forma_widget_add(root, clip)) { forma_window_destroy(window); return 26; }
	forma_window_render(window);
	FormaRect rc;
	if (!forma_test_bounds(clip, &rc)) { forma_window_destroy(window); return 27; }
	if (!forma_test_near(rc.height, rs.height)) { forma_window_destroy(window); return 28; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. вложенный вертикальный Box AUTO-высоты ---------- */

static int test_nested_box_auto_height(void) {
	FormaWindow *window = forma_test_window("wrap nested box");
	if (!window) return 40;
	FormaWidget *root = forma_test_vroot(window);
	if (!root) return 41;

	/* Вложенный Box: FIXED ширина 200, AUTO высота; WRAP-метка внутри. */
	FormaWidget *nested = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(g_long_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *tail = forma_label_create(window, forma_label_config(
		.text = forma_string("tail"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!nested || !label || !tail || !forma_widget_add(root, nested) ||
		!forma_widget_add(nested, label) || !forma_widget_add(root, tail)) {
		forma_window_destroy(window);
		return 42;
	}

	forma_window_render(window);
	FormaRect rbox, rlabel, rtail;
	if (!forma_test_bounds(nested, &rbox) || !forma_test_bounds(label, &rlabel) ||
		!forma_test_bounds(tail, &rtail)) { forma_window_destroy(window); return 43; }

	/* Вложенный Box высотой в wrapped-метку; tail начинается сразу после
	 * него — раньше Box-высота была однострочной и tail наезжал. */
	if (!forma_test_near(rbox.height, rlabel.height)) { forma_window_destroy(window); return 44; }
	if (rlabel.height < 54.0f) { forma_window_destroy(window); return 45; }
	if (!forma_test_near(rtail.y, rbox.y + rbox.height)) { forma_window_destroy(window); return 46; }
	if (!forma_test_near(rbox.width, 200.0f)) { forma_window_destroy(window); return 47; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. FloatLayout AUTO-высоты ---------- */

static int test_float_auto_height(void) {
	FormaWindow *window = forma_test_window("wrap float");
	if (!window) return 60;
	FormaWidget *root = forma_test_vroot(window);
	if (!root) return 61;

	FormaWidget *floating = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(250.0f), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(g_long_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *tail = forma_label_create(window, forma_label_config(
		.text = forma_string("tail"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!floating || !label || !tail || !forma_widget_add(root, floating) ||
		!forma_widget_add(floating, label) || !forma_widget_add(root, tail)) {
		forma_window_destroy(window);
		return 62;
	}

	forma_window_render(window);
	FormaRect rf, rlabel, rtail;
	if (!forma_test_bounds(floating, &rf) || !forma_test_bounds(label, &rlabel) ||
		!forma_test_bounds(tail, &rtail)) { forma_window_destroy(window); return 63; }

	/* Float высотой в wrapped-метку; tail после него. */
	if (!forma_test_near(rf.height, rlabel.height)) { forma_window_destroy(window); return 64; }
	if (!forma_test_near(rtail.y, rf.y + rf.height)) { forma_window_destroy(window); return 65; }
	if (!forma_test_near(rf.width, 250.0f)) { forma_window_destroy(window); return 66; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. min/max-ограничения применяются к wrapped-высоте ---------- */

static int test_wrap_constraints(void) {
	FormaWindow *window = forma_test_window("wrap constraints");
	if (!window) return 80;
	FormaWidget *root = forma_test_vroot(window);
	if (!root) return 81;

	FormaWidget *capped = forma_label_create(window, forma_label_config(
		.text = forma_string(g_long_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.constraints.min_height = forma_metric(0.0f), .constraints.max_height = forma_metric(20.0f),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	FormaWidget *floored = forma_label_create(window, forma_label_config(
		.text = forma_string("tiny"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.constraints.min_height = forma_metric(90.0f),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	if (!capped || !floored || !forma_widget_add(root, capped) ||
		!forma_widget_add(root, floored)) { forma_window_destroy(window); return 82; }

	forma_window_render(window);
	FormaRect rc, rf;
	if (!forma_test_bounds(capped, &rc) || !forma_test_bounds(floored, &rf)) {
		forma_window_destroy(window);
		return 83;
	}
	/* clamp [min, max] на разрешённой wrapped-высоте. */
	if (rc.height > 20.5f) { forma_window_destroy(window); return 84; }
	if (rf.height < 89.5f) { forma_window_destroy(window); return 85; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_label_wrap(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_wrap_auto_height())) { fprintf(stderr, "test_wrap_auto_height: FAIL %d\n", code); return code; }
	if ((code = test_wrap_newlines())) { fprintf(stderr, "test_wrap_newlines: FAIL %d\n", code); return code; }
	if ((code = test_nested_box_auto_height())) { fprintf(stderr, "test_nested_box_auto_height: FAIL %d\n", code); return code; }
	if ((code = test_float_auto_height())) { fprintf(stderr, "test_float_auto_height: FAIL %d\n", code); return code; }
	if ((code = test_wrap_constraints())) { fprintf(stderr, "test_wrap_constraints: FAIL %d\n", code); return code; }
	printf("test_label_wrap: OK\n");
	return 0;
}
