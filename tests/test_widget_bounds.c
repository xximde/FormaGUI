#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Профильные регрессионные тесты forma_widget_get_bounds: snapshot-семантика,
 * точность FIXED, AUTO-стабильность, FILL-распределение, порядок Box,
 * padding/spacing, вложенность, scroll (полные bounds, не clip), detach/
 * attach/delete и NULL-аргументы. Стиль test_layout_geometry.c: реальные
 * окна, числовые коды возврата per-сценарий, CWD = корень репо.
 */

static void forma_test_destroy(FormaWindow *window) {
	if (window) forma_window_destroy(window);
}

/* Единый каркас окна: 800x600, шрифт, root = V Box fill/fill. */
static FormaWindow *forma_test_window(const char *title, FormaWidget **out_root) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	*out_root = root;
	return window;
}

/* 1. Getter до первого layout: false для root и child, без мусорных значений. */
static int test_before_first_layout(void) {
	const int code_base = 10;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds pre-layout", &root);
	if (!window) return code_base + 0;

	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!btn || !forma_widget_add(root, btn)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	FormaRect rect = {0};
	if (forma_widget_get_bounds(root, &rect) || forma_widget_get_bounds(btn, &rect)) {
		fprintf(stderr, "pre-layout getter must fail\n");
		forma_test_destroy(window);
		return code_base + 2;
	}

	forma_test_destroy(window);
	return 0;
}

/*
 * 2-7. Базовая раскладка V Box: FIXED точные размеры, AUTO положительные и
 * стабильные, порядок по main axis, padding/spacing offset'ы, H Box с двумя
 * FILL-детьми — равное распределение.
 */
static int test_box_basic(void) {
	const int code_base = 20;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds basic box", &root);
	if (!window) return code_base + 0;

	FormaWidget *fixed = forma_button_create(window, forma_button_config(
		.text = forma_string("F"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *auto_btn = forma_button_create(window, forma_button_config(.text = forma_string("AUTO")));
	FormaWidget *row = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *fill_a = forma_button_create(window, forma_button_config(
		.text = forma_string("1"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	FormaWidget *fill_b = forma_button_create(window, forma_button_config(
		.text = forma_string("2"), .size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!fixed || !auto_btn || !row || !fill_a || !fill_b) {
		forma_test_destroy(window);
		return code_base + 1;
	}
	FormaWidget *inner_root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(5.0f)
	));
	if (!inner_root || !forma_window_set_root(window, inner_root) ||
		!forma_widget_add(inner_root, fixed) || !forma_widget_add(inner_root, auto_btn) ||
		!forma_widget_add(inner_root, row) ||
		!forma_widget_add(row, fill_a) || !forma_widget_add(row, fill_b)) {
		forma_test_destroy(window);
		return code_base + 2;
	}

	forma_window_render(window);

	FormaRect r_fixed = {0}, r_auto = {0}, r_row = {0}, r_a = {0}, r_b = {0};
	if (!forma_widget_get_bounds(fixed, &r_fixed) ||
		!forma_widget_get_bounds(auto_btn, &r_auto) ||
		!forma_widget_get_bounds(row, &r_row) ||
		!forma_widget_get_bounds(fill_a, &r_a) ||
		!forma_widget_get_bounds(fill_b, &r_b)) {
		fprintf(stderr, "getter must succeed after render\n");
		forma_test_destroy(window);
		return code_base + 4;
	}

	/* 2. FIXED: разрешённые размеры совпадают с hint'ами, main-axis начало = padding. */
	if (r_fixed.width != 100.0f || r_fixed.height != 40.0f || r_fixed.y != 10.0f) {
		fprintf(stderr, "scenario FIXED: got %.2fx%.2f at y=%.2f, want 100x40 at y=10\n",
			r_fixed.width, r_fixed.height, r_fixed.y);
		forma_test_destroy(window);
		return code_base + 5;
	}

	/* 3. AUTO: положительные размеры; стабильны между кадрами. */
	if (!(r_auto.width > 0.0f) || !(r_auto.height > 0.0f)) {
		fprintf(stderr, "scenario AUTO: non-positive size %.2fx%.2f\n", r_auto.width, r_auto.height);
		forma_test_destroy(window);
		return code_base + 6;
	}
	forma_window_render(window);
	FormaRect r_auto2 = {0};
	if (!forma_widget_get_bounds(auto_btn, &r_auto2) ||
		r_auto2.x != r_auto.x || r_auto2.y != r_auto.y ||
		r_auto2.width != r_auto.width || r_auto2.height != r_auto.height) {
		fprintf(stderr, "scenario AUTO: unstable between frames\n");
		forma_test_destroy(window);
		return code_base + 7;
	}

	/* 5. V Box: порядок по y с учётом spacing. */
	if (!(r_auto.y > r_fixed.y + r_fixed.height) ||
		!(r_row.y > r_auto.y + r_auto.height)) {
		fprintf(stderr, "scenario V order: y fixed=%.2f auto=%.2f row=%.2f\n",
			r_fixed.y, r_auto.y, r_row.y);
		forma_test_destroy(window);
		return code_base + 8;
	}
	/* 7. padding/spacing: точные offset'ы main axis. */
	if (r_auto.y != r_fixed.y + 40.0f + 5.0f ||
		r_row.y != r_auto.y + r_auto.height + 5.0f) {
		fprintf(stderr, "scenario padding/spacing: auto.y=%.2f row.y=%.2f\n", r_auto.y, r_row.y);
		forma_test_destroy(window);
		return code_base + 9;
	}

	/* 6. H Box: порядок по x, общий y. */
	if (!(r_a.x < r_b.x) || r_a.y != r_b.y || r_a.height != r_b.height) {
		fprintf(stderr, "scenario H order: a=(%.2f,%.2f) b=(%.2f,%.2f)\n", r_a.x, r_a.y, r_b.x, r_b.y);
		forma_test_destroy(window);
		return code_base + 10;
	}
	/* 4. FILL: равное распределение с допуском округления 1px. */
	if (fabsf(r_a.width - r_b.width) > 1.0f) {
		fprintf(stderr, "scenario FILL: %.2f vs %.2f\n", r_a.width, r_b.width);
		forma_test_destroy(window);
		return code_base + 11;
	}
	/* Контейнер строки получил fill-ширину и fixed-высоту. */
	if (r_row.height != 80.0f || r_a.height != 80.0f) {
		fprintf(stderr, "scenario row height: row=%.2f child=%.2f\n", r_row.height, r_a.height);
		forma_test_destroy(window);
		return code_base + 12;
	}

	forma_test_destroy(window);
	return 0;
}

/* 8. Вложенные контейнеры: leaf наследует координаты через padding родителей. */
static int test_nested_containers(void) {
	const int code_base = 30;
	FormaWidget *outer = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds nested", &outer);
	if (!window) return code_base + 0;

	FormaWidget *mid = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.padding = forma_padding(15.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *leaf = forma_button_create(window, forma_button_config(
		.text = forma_string("L"), .size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(30.0f)
	));
	if (!mid || !leaf) {
		forma_test_destroy(window);
		return code_base + 1;
	}
	/* outer с padding 20: перекладываем root. */
	FormaWidget *real_root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(20.0f), .spacing = forma_spacing(0.0f)
	));
	if (!real_root || !forma_window_set_root(window, real_root) ||
		!forma_widget_add(real_root, mid) || !forma_widget_add(mid, leaf)) {
		forma_test_destroy(window);
		return code_base + 2;
	}

	forma_window_render(window);

	FormaRect r_mid = {0}, r_leaf = {0};
	if (!forma_widget_get_bounds(mid, &r_mid) || !forma_widget_get_bounds(leaf, &r_leaf)) {
		forma_test_destroy(window);
		return code_base + 4;
	}
	/* H Box: первый ребёнок x = container.x + padding; y не смещается
	 * (padding по main axis истрачен, cross не сдвинут... padding общий). */
	if (r_leaf.x != r_mid.x + 15.0f || r_leaf.y != r_mid.y + 15.0f ||
		r_mid.y != 20.0f) {
		fprintf(stderr, "scenario nested: mid=(%.2f,%.2f) leaf=(%.2f,%.2f) want mid.y=20\n",
			r_mid.x, r_mid.y, r_leaf.x, r_leaf.y);
		forma_test_destroy(window);
		return code_base + 5;
	}
	if (r_leaf.width != 50.0f || r_leaf.height != 30.0f) {
		fprintf(stderr, "scenario nested: leaf %.2fx%.2f\n", r_leaf.width, r_leaf.height);
		forma_test_destroy(window);
		return code_base + 6;
	}

	forma_test_destroy(window);
	return 0;
}

/*
 * 9-10. Scrollable Box: offset сдвигает content-координаты (отрицательный y
 * возможен), размеры остаются полными; ребёнок за viewport сохраняет полный
 * rect — bounds не являются clip-регионом.
 */
static int test_scroll_full_bounds(void) {
	const int code_base = 40;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds scroll", &root);
	if (!window) return code_base + 0;

	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(100.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *rows[3] = {0};
	for (int i = 0; i < 3; i++) rows[i] = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!scroller || !rows[0] || !rows[1] || !rows[2] ||
		!forma_widget_add(root, scroller) ||
		!forma_widget_add(scroller, rows[0]) ||
		!forma_widget_add(scroller, rows[1]) ||
		!forma_widget_add(scroller, rows[2])) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	FormaRect base[3] = {0}, r_scroller = {0};
	if (!forma_widget_get_bounds(rows[0], &base[0]) ||
		!forma_widget_get_bounds(rows[1], &base[1]) ||
		!forma_widget_get_bounds(rows[2], &base[2]) ||
		!forma_widget_get_bounds(scroller, &r_scroller)) {
		forma_test_destroy(window);
		return code_base + 3;
	}

	/* 10. Третья строка полностью за viewport (y 120..180 при высоте 100). */
	if (base[2].y != base[0].y + 120.0f || base[2].height != 60.0f ||
		base[2].width != 200.0f) {
		fprintf(stderr, "scenario clip: row2=(%.2f %.2fx%.2f)\n",
			base[2].y, base[2].width, base[2].height);
		forma_test_destroy(window);
		return code_base + 4;
	}

	/* 9. Инъекция offset: контент уезжает вверх, размеры не меняются. */
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) {
		forma_test_destroy(window);
		return code_base + 5;
	}
	state->offset.y = 40.0f;
	forma_window_render(window);
	FormaRect scrolled[3] = {0}, r_scroller2 = {0};
	if (!forma_widget_get_bounds(rows[0], &scrolled[0]) ||
		!forma_widget_get_bounds(rows[1], &scrolled[1]) ||
		!forma_widget_get_bounds(rows[2], &scrolled[2]) ||
		!forma_widget_get_bounds(scroller, &r_scroller2)) {
		forma_test_destroy(window);
		return code_base + 7;
	}
	for (int i = 0; i < 3; i++) {
		if (scrolled[i].y != base[i].y - 40.0f ||
			scrolled[i].height != base[i].height || scrolled[i].width != base[i].width) {
			fprintf(stderr, "scenario scroll: row%d y=%.2f (want %.2f) %.2fx%.2f\n",
				i, scrolled[i].y, base[i].y - 40.0f, scrolled[i].width, scrolled[i].height);
			forma_test_destroy(window);
			return code_base + 8;
		}
	}
	if (r_scroller2.x != r_scroller.x || r_scroller2.y != r_scroller.y ||
		r_scroller2.width != r_scroller.width || r_scroller2.height != r_scroller.height) {
		fprintf(stderr, "scenario scroll: scroller rect changed\n");
		forma_test_destroy(window);
		return code_base + 9;
	}
	/* Контент выше viewport: y строки 0 отрицателен и сохраняется полностью. */
	if (!(scrolled[0].y < r_scroller.y)) {
		fprintf(stderr, "scenario scroll: expected negative content y, got %.2f\n", scrolled[0].y);
		forma_test_destroy(window);
		return code_base + 10;
	}

	forma_test_destroy(window);
	return 0;
}

/* 11. Snapshot: set_layout/set_position между кадрами не меняют старый rect. */
static int test_snapshot_semantics(void) {
	const int code_base = 50;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds snapshot", &root);
	if (!window) return code_base + 0;

	FormaWidget *canvas = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("S"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(50.0f)
	));
	if (!canvas || !btn || !forma_window_set_root(window, canvas) ||
		!forma_widget_set_position(btn, forma_pos_px(15.0f), forma_pos_px(25.0f)) ||
		!forma_widget_add(canvas, btn)) {
		forma_test_destroy(window);
		return code_base + 1;
	}

	forma_window_render(window);
	FormaRect before = {0};
	if (!forma_widget_get_bounds(btn, &before) ||
		before.x != 15.0f || before.y != 25.0f ||
		before.width != 100.0f || before.height != 50.0f) {
		fprintf(stderr, "scenario snapshot: unexpected start (%.2f,%.2f %.2fx%.2f)\n",
			before.x, before.y, before.width, before.height);
		forma_test_destroy(window);
		return code_base + 3;
	}

	/* Мутации без render: getter обязан вернуть последний завершённый кадр. */
	if (!forma_widget_set_dimensions(btn, (FormaDimensions){
			.width = forma_size_fixed(200.0f), .height = forma_size_fixed(80.0f)
		}) ||
		!forma_widget_set_position(btn, forma_pos_px(40.0f), forma_pos_px(45.0f))) {
		forma_test_destroy(window);
		return code_base + 4;
	}
	FormaRect stale = {0};
	if (!forma_widget_get_bounds(btn, &stale) ||
		stale.x != 15.0f || stale.y != 25.0f ||
		stale.width != 100.0f || stale.height != 50.0f) {
		fprintf(stderr, "scenario snapshot: stale rect mutated pre-render (%.2f,%.2f %.2fx%.2f)\n",
			stale.x, stale.y, stale.width, stale.height);
		forma_test_destroy(window);
		return code_base + 5;
	}

	forma_window_render(window);
	FormaRect after = {0};
	if (!forma_widget_get_bounds(btn, &after) ||
		after.x != 40.0f || after.y != 45.0f ||
		after.width != 200.0f || after.height != 80.0f) {
		fprintf(stderr, "scenario snapshot: post-render rect (%.2f,%.2f %.2fx%.2f)\n",
			after.x, after.y, after.width, after.height);
		forma_test_destroy(window);
		return code_base + 7;
	}

	forma_test_destroy(window);
	return 0;
}

/* 12. detach -> false; attach -> false до render; render -> true. */
static int test_detach_attach_invalidation(void) {
	const int code_base = 60;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds lifecycle", &root);
	if (!window) return code_base + 0;

	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("D"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!btn || !forma_widget_add(root, btn)) {
		forma_test_destroy(window);
		return code_base + 1;
	}
	forma_window_render(window);
	FormaRect rect = {0};
	if (!forma_widget_get_bounds(btn, &rect)) {
		forma_test_destroy(window);
		return code_base + 3;
	}

	if (!forma_widget_detach(btn)) {
		forma_test_destroy(window);
		return code_base + 4;
	}
	if (forma_widget_get_bounds(btn, &rect)) {
		fprintf(stderr, "scenario detach: getter must fail while detached\n");
		forma_test_destroy(window);
		return code_base + 5;
	}
	if (!forma_widget_attach(btn)) {
		forma_test_destroy(window);
		return code_base + 6;
	}
	if (forma_widget_get_bounds(btn, &rect)) {
		fprintf(stderr, "scenario attach: getter must fail until next render\n");
		forma_test_destroy(window);
		return code_base + 7;
	}
	forma_window_render(window);
	if (!forma_widget_get_bounds(btn, &rect)) {
		fprintf(stderr, "scenario attach: getter must succeed after render\n");
		forma_test_destroy(window);
		return code_base + 9;
	}

	forma_test_destroy(window);
	return 0;
}

/*
 * 13. Удаление sibling: остальные остаются валидными; отложенное удаление
 * (mutation scope) до render ещё возвращает геометрию, после фактического
 * удаления указатель не разыменовывается.
 */
static int test_sibling_delete(void) {
	const int code_base = 70;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds delete", &root);
	if (!window) return code_base + 0;

	FormaWidget *a = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *c = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!a || !b || !c || !forma_widget_add(root, a) ||
		!forma_widget_add(root, b) || !forma_widget_add(root, c)) {
		forma_test_destroy(window);
		return code_base + 1;
	}
	forma_window_render(window);

	forma_tree_mutation_scope_begin(&window->tree);
	bool deferred_ok = forma_widget_delete(b);
	FormaRect rect = {0};
	bool pending_geometry = deferred_ok && forma_widget_get_bounds(b, &rect);
	bool a_ok = forma_widget_get_bounds(a, &rect);
	bool c_ok = forma_widget_get_bounds(c, &rect);
	forma_tree_mutation_scope_end(&window->tree);
	if (!deferred_ok || !pending_geometry || !a_ok || !c_ok) {
		fprintf(stderr, "scenario delete: deferred=%d pending=%d a=%d c=%d\n",
			deferred_ok, pending_geometry, a_ok, c_ok);
		forma_test_destroy(window);
		return code_base + 3;
	}

	forma_window_render(window);
	if (!forma_widget_get_bounds(a, &rect) || !forma_widget_get_bounds(c, &rect)) {
		fprintf(stderr, "scenario delete: siblings invalid after re-layout\n");
		forma_test_destroy(window);
		return code_base + 5;
	}

	forma_test_destroy(window);
	return 0;
}

/* 14. NULL-аргументы: безопасный false без записи. */
static int test_null_arguments(void) {
	const int code_base = 80;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds null", &root);
	if (!window) return code_base + 0;

	FormaWidget *btn = forma_button_create(window, forma_button_config(.text = forma_string("N")));
	if (!btn || !forma_widget_add(root, btn)) {
		forma_test_destroy(window);
		return code_base + 1;
	}
	forma_window_render(window);

	FormaRect rect = {0};
	if (forma_widget_get_bounds(NULL, &rect) ||
		forma_widget_get_bounds(btn, NULL) ||
		forma_widget_get_bounds(NULL, NULL)) {
		fprintf(stderr, "scenario null: getter must fail on NULL arguments\n");
		forma_test_destroy(window);
		return code_base + 3;
	}

	forma_test_destroy(window);
	return 0;
}

/* 15. Координатное пространство: root fill/fill совпадает с клиентской областью. */
static int test_coordinate_space(void) {
	const int code_base = 90;
	FormaWidget *root = NULL;
	FormaWindow *window = forma_test_window("FormaGUI bounds space", &root);
	if (!window) return code_base + 0;

	forma_window_render(window);
	FormaRect rect = {0};
	if (!forma_widget_get_bounds(root, &rect)) {
		forma_test_destroy(window);
		return code_base + 2;
	}
	if (rect.x != 0.0f || rect.y != 0.0f || rect.width != 800.0f || rect.height != 600.0f) {
		fprintf(stderr, "scenario space: root=(%.2f,%.2f %.2fx%.2f), want (0,0 800x600)\n",
			rect.x, rect.y, rect.width, rect.height);
		forma_test_destroy(window);
		return code_base + 3;
	}

	forma_test_destroy(window);
	return 0;
}

int forma_test_entry_test_widget_bounds(int argc, char **argv) {
    (void)argc; (void)argv;
	int result = test_before_first_layout();
	if (result) return result;
	result = test_box_basic();
	if (result) return result;
	result = test_nested_containers();
	if (result) return result;
	result = test_scroll_full_bounds();
	if (result) return result;
	result = test_snapshot_semantics();
	if (result) return result;
	result = test_detach_attach_invalidation();
	if (result) return result;
	result = test_sibling_delete();
	if (result) return result;
	result = test_null_arguments();
	if (result) return result;
	result = test_coordinate_space();
	if (result) return result;
	puts("OK widget bounds: pre-layout, FIXED, AUTO, FILL, box order, padding/spacing, nesting, scroll full-rect, snapshot, detach/attach, sibling delete, NULL args, coordinate space");
	return 0;
}
