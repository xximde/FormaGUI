#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "platform/platform.h"

/*
 * SONUS, HBox height-for-width: горизонтальный Box в measure_constrained
 * возвращается к unconstrained measure (forma_box_measure), поэтому
 * AUTO-высота HBox считается как max intrinsic-высот детей, а не как max
 * высот детей при их фактических ширинах. Контрпример: HBox FILL×AUTO
 * [icon FIXED 24×24; VBox FILL×AUTO [label WRAP FILL]] — фактическая высота
 * должна определяться wrapped-высотой label при ширине 800-24, а берётся
 * intrinsic высота VBox. Эталон: тот же label в вертикальном Box шириной
 * 776 — высота обязана совпасть.
 *
 * Measure-vs-arrange согласованность (финальная проверка): общий fill-солвер
 * forma_box_solve_fill_main работает и в measure_hfw, и в arrange-фазе;
 * расхождение означало бы, что AUTO-высота, которой родитель резервирует
 * место, отличается от фактической раскладки. Проверяются FILL с min/max
 * (клампы внутри солвера), PERCENT (resolve_axis) и вложенный Box
 * (рекурсивный hfw): высота forma_widget_measure_constrained обязана
 * совпасть с фактическими bounds и с эталонной wrap-высотой.
 */

static char g_text[600];

static void forma_test_init_text(void) {
	size_t len = 0;
	while (len + 12 < sizeof(g_text) - 1) {
		memcpy(g_text + len, "lorem ipsum ", 12);
		len += 12;
	}
	g_text[len] = '\0';
}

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

static FormaWidget *forma_test_vroot(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static FormaWidget *forma_test_wrap_label(FormaWindow *window) {
	return forma_label_create(window, forma_label_config(
		.text = forma_string(g_text), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
}

/* Эталон: вертикальный Box шириной width AUTO высоты с тем же label. */
static int test_reference_height_at(float width, float *out_height) {
	FormaWindow *window = forma_test_window("HBox hfw reference");
	if (!window) return 1;
	forma_test_init_text();
	FormaWidget *root = forma_test_vroot(window);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(width), .size.height = forma_size_auto()));
	FormaWidget *label = forma_test_wrap_label(window);
	if (!box || !label || !forma_widget_add(root, box) || !forma_widget_add(box, label)) {
		forma_window_destroy(window); return 3;
	}
	forma_window_render(window);
	FormaRect rect;
	if (!forma_widget_get_bounds(label, &rect) || rect.height <= 0.0f) {
		forma_window_destroy(window); return 4;
	}
	*out_height = rect.height;
	forma_window_destroy(window);
	return 0;
}

static int test_reference_height(float *out_height) {
	return test_reference_height_at(776.0f, out_height);
}

/*
 * Measure-vs-arrange: один корень, три HBox'а разной конструкции.
 * measure_constrained вызывается после первого render'а (шрифт уже применён
 * к nk, measure-кэш за пределами прохода неактивен) и сравнивается с
 * фактическими bounds; эталонные wrap-высоты — из отдельных окон.
 */
static int test_measure_arrange_consistency(void) {
	float ref600 = 0.0f, ref400 = 0.0f, ref776 = 0.0f;
	int result = test_reference_height_at(600.0f, &ref600);
	if (result != 0) return 1;
	result = test_reference_height_at(400.0f, &ref400);
	if (result != 0) return 1;
	result = test_reference_height_at(776.0f, &ref776);
	if (result != 0) return 1;

	FormaWindow *window = forma_test_window("HBox measure vs arrange");
	if (!window) return 2;
	forma_test_init_text();
	FormaWidget *root = forma_test_vroot(window);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 3; }

	/* 1) FILL с min/max: уровень 700 клампится в 600 -> wrap@600. */
	FormaWidget *hbox_minmax = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *spacer = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *clamped = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(),
		.constraints.min_width = forma_metric(200.0f), .constraints.max_width = forma_metric(600.0f),
		.size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label_minmax = forma_test_wrap_label(window);

	/* 2) PERCENT: 0.5 от 800 = 400 -> wrap@400. */
	FormaWidget *hbox_percent = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label_percent = forma_label_create(window, forma_label_config(
		.text = forma_string(g_text), .size.width = forma_size_percent(0.5f), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));

	/* 3) Вложенный Box: HBox в HBox — рекурсивный hfw. */
	FormaWidget *hbox_outer = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *hbox_inner = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *icon = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(24.0f), .size.height = forma_size_fixed(24.0f)
	));
	FormaWidget *label_nested = forma_test_wrap_label(window);

	if (!hbox_minmax || !spacer || !clamped || !label_minmax ||
		!hbox_percent || !label_percent ||
		!hbox_outer || !hbox_inner || !icon || !label_nested) {
		forma_window_destroy(window); return 4;
	}
	if (!forma_widget_add(root, hbox_minmax) || !forma_widget_add(hbox_minmax, spacer) ||
		!forma_widget_add(hbox_minmax, clamped) || !forma_widget_add(clamped, label_minmax) ||
		!forma_widget_add(root, hbox_percent) || !forma_widget_add(hbox_percent, label_percent) ||
		!forma_widget_add(root, hbox_outer) || !forma_widget_add(hbox_outer, hbox_inner) ||
		!forma_widget_add(hbox_inner, icon) || !forma_widget_add(hbox_inner, label_nested)) {
		forma_window_destroy(window); return 5;
	}

	forma_window_render(window);

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 6; }
	float m_minmax = forma_widget_measure_constrained(hbox_minmax, nk, 800.0f).height;
	float m_percent = forma_widget_measure_constrained(hbox_percent, nk, 800.0f).height;
	float m_outer = forma_widget_measure_constrained(hbox_outer, nk, 800.0f).height;

	FormaRect b_minmax, b_percent, b_outer, b_inner;
	if (!forma_widget_get_bounds(hbox_minmax, &b_minmax) ||
		!forma_widget_get_bounds(hbox_percent, &b_percent) ||
		!forma_widget_get_bounds(hbox_outer, &b_outer) ||
		!forma_widget_get_bounds(hbox_inner, &b_inner)) {
		forma_window_destroy(window); return 7;
	}

	int ok = 1;
	if (fabsf(m_minmax - b_minmax.height) > 0.5f || fabsf(b_minmax.height - ref600) > 0.5f) {
		fprintf(stderr, "min/max: measure %.2f arrange %.2f ref %.2f\n", m_minmax, b_minmax.height, ref600);
		ok = 0;
	}
	if (fabsf(m_percent - b_percent.height) > 0.5f || fabsf(b_percent.height - ref400) > 0.5f) {
		fprintf(stderr, "percent: measure %.2f arrange %.2f ref %.2f\n", m_percent, b_percent.height, ref400);
		ok = 0;
	}
	if (fabsf(m_outer - b_outer.height) > 0.5f || fabsf(b_outer.height - b_inner.height) > 0.5f ||
		fabsf(b_inner.height - ref776) > 0.5f) {
		fprintf(stderr, "nested: measure %.2f outer %.2f inner %.2f ref %.2f\n",
			m_outer, b_outer.height, b_inner.height, ref776);
		ok = 0;
	}
	forma_window_destroy(window);
	return ok ? 0 : 8;
}

int forma_test_entry_test_sonus_box_hfw(int argc, char **argv) {
    (void)argc; (void)argv;
	float reference = 0.0f;
	int result = test_reference_height(&reference);
	if (result != 0) { fprintf(stderr, "FAIL reference height (%d)\n", result); return 1; }
	if (reference <= 40.0f) {
		fprintf(stderr, "FAIL reference height %.1f too small — текст не завёрнут\n", reference);
		return 1;
	}

	FormaWindow *window = forma_test_window("HBox height-for-width");
	if (!window) return 1;
	forma_test_init_text();
	FormaWidget *root = forma_test_vroot(window);
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 2; }

	FormaWidget *hbox = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *icon = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(24.0f), .size.height = forma_size_fixed(24.0f)
	));
	FormaWidget *vbox = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label = forma_test_wrap_label(window);
	FormaWidget *sibling = forma_label_create(window, forma_label_config(
		.text = forma_string("marker"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!hbox || !icon || !vbox || !label || !sibling ||
		!forma_widget_add(root, hbox) || !forma_widget_add(hbox, icon) ||
		!forma_widget_add(hbox, vbox) || !forma_widget_add(vbox, label) ||
		!forma_widget_add(root, sibling)) {
		forma_window_destroy(window); return 3;
	}
	forma_window_render(window);

	FormaRect hbox_rect, vbox_rect, sibling_rect;
	if (!forma_widget_get_bounds(hbox, &hbox_rect) ||
		!forma_widget_get_bounds(vbox, &vbox_rect) ||
		!forma_widget_get_bounds(sibling, &sibling_rect)) {
		forma_window_destroy(window); return 4;
	}

	/* HBox высотой обязан взять фактическую высоту VBox: max(24, wrapped).
	 * sibling.y = высота HBox (spacing 0) — вторая независимая проверка. */
	int ok = fabsf(hbox_rect.height - reference) <= 0.5f &&
		fabsf(vbox_rect.height - reference) <= 0.5f &&
		fabsf(sibling_rect.y - reference) <= 0.5f;
	if (!ok)
		fprintf(stderr, "HBox hfw: hbox %.2f vbox %.2f sibling y %.2f, expected %.2f\n",
			hbox_rect.height, vbox_rect.height, sibling_rect.y, reference);
	forma_window_destroy(window);
	if (!ok) return 5;

	result = test_measure_arrange_consistency();
	if (result != 0) { fprintf(stderr, "FAIL measure vs arrange (%d)\n", result); return result; }

	printf("test_sonus_box_hfw: PASS\n");
	return 0;
}
