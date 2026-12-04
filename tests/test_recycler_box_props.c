#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/scroll/forma_scroll_internal.h"

/*
 * Box-свойства RecyclerView (миграция на базу Box): padding/spacing с
 * идентичной Box семантикой — равные отступы (padding=5, spacing=5: от краёв
 * и между записями ровно 5), обе ориентации, позиции первого/последнего
 * элемента, отсутствие trailing spacing, прокрутка в обоих направлениях,
 * выравнивание по правилам Box; justify главной оси — только START (LAY-24),
 * отклонение с неизменной раскладкой, смена direction и layout-свойств
 * на лету, вложение Box + RecyclerView. Позиции главной оси материализуются
 * курсором Box при рендере — проверяются через bounds экземпляров. Все
 * ожидания отсчитываются от фактических bounds Recycler (сам Recycler может
 * быть отцентрован внешним Box по правилам cross-axis).
 */

#define PAD 5.0f
#define SPACING 5.0f
#define ROW 40.0f
#define STEP (ROW + SPACING)
#define REC_W 300.0f
#define REC_H 200.0f
#define EPS 0.01

#define TID_FILL 1u   /* поперечная ось unset -> FILL */
#define TID_FIXED 2u  /* поперечная ось 100px */

static FormaWindow *g_window;
static FormaWidget *g_root;
static FormaWidget *g_recycler;
static FormaRect g_rec;
static FormaWidget *g_rows[64];
static size_t g_row_count;
static long g_binds;
static long g_creates;

static void reset_tracking(void) {
	memset(g_rows, 0, sizeof(g_rows));
	g_row_count = 0;
	g_binds = 0;
	g_creates = 0;
}

static FormaWidget *row_create(unsigned template_id, void *userdata) {
	(void)userdata;
	g_creates++;
	if (template_id == TID_FIXED)
		return forma_box_create(g_window, forma_box_config(
			.width = forma_size_fixed(100.0f), .height = forma_size_fixed(100.0f)));
	return forma_box_create(g_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
}

static void row_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	g_binds++;
	if (index < 64) {
		g_rows[index] = item;
		if (index + 1 > g_row_count) g_row_count = (size_t)index + 1;
	}
}

static bool add_template(unsigned template_id) {
	FormaRecyclerTemplate t = {
		.template_id = template_id, .create = row_create, .bind = row_bind
	};
	return forma_recycler_add_template(g_recycler, &t);
}

static FormaWidget *make_scene(float width, float height, FormaBoxDirectionValue direction, bool scrollable) {
	reset_tracking();
	g_window = forma_window_create(forma_window_config(
		.title = "recycler box props", .width = (int)(REC_W + 100), .height = (int)(REC_H + 100)));
	if (!g_window) return NULL;
	FormaFont *font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(g_window, font)) {
		forma_window_destroy(g_window);
		g_window = NULL;
		return NULL;
	}
	g_root = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!g_root || !forma_window_set_root(g_window, g_root)) {
		forma_window_destroy(g_window);
		g_window = NULL;
		return NULL;
	}
	g_recycler = forma_recycler_create(g_window, forma_recycler_config(
		.width = forma_size_fixed(width), .height = forma_size_fixed(height),
		.direction = direction, .scrollable = forma_bool(scrollable),
		.padding = forma_padding(PAD), .spacing = forma_spacing(SPACING),
		.default_item_height = forma_metric(ROW)));
	if (!g_recycler || !forma_widget_add(g_root, g_recycler)) {
		forma_window_destroy(g_window);
		g_window = NULL;
		return NULL;
	}
	return g_root;
}

static void scene_destroy(void) {
	if (g_window) forma_window_destroy(g_window);
	g_window = NULL;
	g_root = NULL;
	g_recycler = NULL;
}

static FormaScrollState *rscroll(void) {
	return &((FormaRecycler *)g_recycler)->box.scroll;
}

static bool recapture_rec(void) {
	return forma_widget_get_bounds(g_recycler, &g_rec);
}

static bool row_rect(uint64_t index, FormaRect *out) {
	if (index >= 64 || !g_rows[index]) return false;
	return forma_widget_get_bounds(g_rows[index], out);
}

#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

/* ---------- 1. vertical: равные padding/spacing, первый/последний, без trailing ---------- */

static int test_vertical_padding_spacing(void) {
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), false));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 3));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	/* От края контейнера до первой записи ровно PAD; между записями ровно
	 * SPACING (никакого двойного применения); ширина = контент Recycler. */
	FormaRect r0, r1, r2;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(fabs(r0.x - (g_rec.x + PAD)) < EPS && fabs(r0.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r1.y - (g_rec.y + PAD + STEP)) < EPS);
	CHECK(fabs(r2.y - (g_rec.y + PAD + 2.0 * STEP)) < EPS);
	CHECK(fabs(r1.x - (g_rec.x + PAD)) < EPS);

	/* Первый/последний: нижний край последней = PAD + total. */
	CHECK(fabs(r2.y + r2.height - (g_rec.y + PAD + 3.0 * ROW + 2.0 * SPACING)) < EPS);
	CHECK(fabs(r0.height - ROW) < EPS && fabs(r1.height - ROW) < EPS);
	CHECK(fabs(r0.width - (g_rec.width - 2.0 * PAD)) < EPS);

	/* Extent без trailing spacing: total = 3*ROW + 2*SPACING (не +3-е). */
	FormaScrollState *scroll = rscroll();
	CHECK(fabs((double)scroll->content.y - (3.0 * ROW + 2.0 * SPACING)) < EPS);
	CHECK(fabs((double)scroll->scroll_max.y) < EPS); /* 130 < 190: прокрутки нет */

	scene_destroy();
	return 0;
}

/* ---------- 2. horizontal: те же семантики по X ---------- */

static int test_horizontal_padding_spacing(void) {
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_HORIZONTAL), false));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 3));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	FormaRect r0, r1, r2;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(fabs(r0.x - (g_rec.x + PAD)) < EPS && fabs(r0.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r1.x - (g_rec.x + PAD + STEP)) < EPS);
	CHECK(fabs(r2.x - (g_rec.x + PAD + 2.0 * STEP)) < EPS);
	CHECK(fabs(r1.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r0.width - ROW) < EPS);
	CHECK(fabs(r0.height - (g_rec.height - 2.0 * PAD)) < EPS);
	CHECK(fabs(r2.x + r2.width - (g_rec.x + PAD + 3.0 * ROW + 2.0 * SPACING)) < EPS);

	FormaScrollState *scroll = rscroll();
	CHECK(fabs((double)scroll->content.x - (3.0 * ROW + 2.0 * SPACING)) < EPS);
	CHECK(fabs((double)scroll->scroll_max.x) < EPS);

	scene_destroy();
	return 0;
}

/* ---------- 3. прокрутка в обоих направлениях ---------- */

static int test_scroll_both_directions(void) {
	/* vertical: 20 записей, scroll_max = total - (viewport - 2*PAD). */
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), true));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 20));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	double total = 20.0 * ROW + 19.0 * SPACING;
	FormaScrollState *scroll = rscroll();
	/* LAY-12: overflow-область включает нижний/правый padding: content =
	 * total + PAD (прокрутка до конца показывает последнюю строку целиком
	 * и PAD-зазор под ней). */
	CHECK(fabs((double)scroll->content.y - (total + PAD)) < EPS);
	CHECK(fabs((double)scroll->scroll_max.y - (total + PAD - (REC_H - 2.0 * PAD))) < EPS);

	/* scroll_to(1): запись 1 у верхней границы контентной области — на
	 * расстоянии PAD от края Recycler (padding живёт в viewport). */
	CHECK(forma_recycler_scroll_to(g_recycler, 1));
	forma_window_render(g_window);
	FormaRect r0, r1, r2;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(fabs(r1.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r0.y - (g_rec.y + PAD - STEP)) < EPS);
	CHECK(fabs(r2.y - (g_rec.y + PAD + STEP)) < EPS);

	/* horizontal: 20 записей по X. */
	scene_destroy();
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_HORIZONTAL), true));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 20));
	forma_window_render(g_window);
	CHECK(recapture_rec());
	scroll = rscroll();
	CHECK(fabs((double)scroll->scroll_max.x - (total + PAD - (REC_W - 2.0 * PAD))) < EPS);
	CHECK(forma_recycler_scroll_to(g_recycler, 2));
	forma_window_render(g_window);
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(row_rect(3, &r0));
	CHECK(fabs(r2.x - (g_rec.x + PAD)) < EPS);
	CHECK(fabs(r1.x - (g_rec.x + PAD - STEP)) < EPS);
	CHECK(fabs(r0.x - (g_rec.x + PAD + STEP)) < EPS);

	scene_destroy();
	return 0;
}

/* ---------- 4. выравнивание по поперечной оси (правила Box) ---------- */

static int test_cross_alignment(void) {
	/* Строки 100px на поперечной оси контента: правило Box — CENTER. */
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), false));
	CHECK(add_template(TID_FIXED));
	CHECK(forma_recycler_set_count(g_recycler, 2));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	FormaRect r0;
	CHECK(row_rect(0, &r0));
	double cross_available = g_rec.width - 2.0 * PAD;
	double expected_x = g_rec.x + PAD + (cross_available - 100.0) / 2.0;
	CHECK(fabs(r0.x - expected_x) < EPS);
	CHECK(fabs(r0.width - 100.0) < EPS);
	CHECK(fabs(r0.y - (g_rec.y + PAD)) < EPS); /* justify START по умолчанию */

	scene_destroy();
	return 0;
}

/* ---------- 5. justify главной оси (semantics Box) ---------- */

static int test_justify_main_axis(void) {
	/* LAY-24: justify != START отклоняется set'ом целиком (prefix-геометрия
	 * Recycler несовместима с распределением остатка); позиция не меняется. */
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), false));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 3));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	FormaRect r0, r1;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(fabs(r0.y - (g_rec.y + PAD)) < EPS); /* START: курсор без сдвига */
	CHECK(fabs(r1.y - (g_rec.y + PAD + STEP)) < EPS);

	CHECK(!forma_recycler_set(g_recycler, forma_recycler_config(
		.justify = forma_box_justify(FORMA_BOX_JUSTIFY_CENTER))));
	forma_window_render(g_window);
	CHECK(recapture_rec());
	CHECK(row_rect(0, &r0));
	CHECK(fabs(r0.y - (g_rec.y + PAD)) < EPS); /* отказ Leaves раскладку нетронутой */

	CHECK(!forma_recycler_set(g_recycler, forma_recycler_config(
		.justify = forma_box_justify(FORMA_BOX_JUSTIFY_END))));
	forma_window_render(g_window);
	CHECK(row_rect(0, &r0));
	CHECK(fabs(r0.y - (g_rec.y + PAD)) < EPS);

	/* Явный START принимается. */
	CHECK(forma_recycler_set(g_recycler, forma_recycler_config(
		.justify = forma_box_justify(FORMA_BOX_JUSTIFY_START))));
	forma_window_render(g_window);
	CHECK(row_rect(0, &r0));
	CHECK(fabs(r0.y - (g_rec.y + PAD)) < EPS);

	scene_destroy();
	return 0;
}

/* ---------- 6. смена direction на лету ---------- */

static int test_direction_change(void) {
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), false));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 3));
	forma_window_render(g_window);
	FormaRect before;
	CHECK(row_rect(0, &before));
	CHECK(fabs(before.height - ROW) < EPS);

	CHECK(forma_recycler_set(g_recycler, forma_recycler_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL))));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	/* Прежняя главная ось (высота) стала поперечной — сброс в FILL; новая
	 * главная (ширина) = размер записи. offset обеих осей = 0. */
	FormaRect r0, r1, r2;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(fabs(r0.x - (g_rec.x + PAD)) < EPS && fabs(r0.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r0.width - ROW) < EPS);
	CHECK(fabs(r0.height - (g_rec.height - 2.0 * PAD)) < EPS);
	CHECK(fabs(r1.x - (g_rec.x + PAD + STEP)) < EPS);
	CHECK(fabs(r2.x - (g_rec.x + PAD + 2.0 * STEP)) < EPS);
	FormaScrollState *scroll = rscroll();
	CHECK(fabs((double)scroll->offset.x) < EPS && fabs((double)scroll->offset.y) < EPS);
	CHECK(fabs((double)scroll->content.x - (3.0 * ROW + 2.0 * SPACING)) < EPS);

	/* Контент строк сохранён (rebind не требуется) — экземпляры те же. */
	CHECK(g_binds == 3 && g_creates == 3);

	scene_destroy();
	return 0;
}

/* ---------- 7. runtime-изменение layout-свойств (set) ---------- */

static int test_runtime_layout_set(void) {
	CHECK(make_scene(REC_W, REC_H, forma_box_direction(FORMA_BOX_VERTICAL), true));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 6));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	/* Рост viewport: строки дальше видимого диапазона привязываются. */
	CHECK(forma_recycler_set(g_recycler, forma_recycler_config(
		.height = forma_size_fixed(REC_H + STEP))));
	forma_window_render(g_window);
	CHECK(recapture_rec());
	FormaRect r5;
	CHECK(g_row_count >= 6);
	CHECK(row_rect(5, &r5));
	CHECK(fabs(r5.y - (g_rec.y + PAD + 5.0 * STEP)) < EPS);

	/* Смена spacing: шаг между записями меняется, позиции пересчитываются. */
	CHECK(forma_recycler_set(g_recycler, forma_recycler_config(
		.spacing = forma_spacing(15.0f))));
	forma_window_render(g_window);
	CHECK(recapture_rec());
	FormaRect r1, r2;
	CHECK(row_rect(1, &r1));
	CHECK(row_rect(2, &r2));
	CHECK(fabs(r1.y - (g_rec.y + PAD + ROW + 15.0f)) < EPS);
	CHECK(fabs(r2.y - (g_rec.y + PAD + 2.0 * ROW + 2.0 * 15.0f)) < EPS);
	FormaScrollState *scroll = rscroll();
	CHECK(fabs((double)scroll->content.y - (6.0 * ROW + 5.0 * 15.0f + PAD)) < EPS); /* LAY-12: trailing pad в extent */

	/* Смена padding: отступ первой записи от края = новый padding. */
	CHECK(forma_recycler_set(g_recycler, forma_recycler_config(
		.padding = forma_padding(12.0f))));
	forma_window_render(g_window);
	CHECK(recapture_rec());
	FormaRect r0;
	CHECK(row_rect(0, &r0));
	CHECK(fabs(r0.x - (g_rec.x + 12.0f)) < EPS && fabs(r0.y - (g_rec.y + 12.0f)) < EPS);
	CHECK(fabs((double)scroll->scroll_max.y - (6.0 * ROW + 5.0 * 15.0f + 12.0f - (g_rec.height - 24.0f))) < EPS); /* LAY-12: pad 12 */

	scene_destroy();
	return 0;
}

/* ---------- 8. вложение: Box с padding + RecyclerView ---------- */

static int test_nested_box(void) {
	reset_tracking();
	g_window = forma_window_create(forma_window_config(
		.title = "recycler nested", .width = (int)(REC_W + 100), .height = (int)(REC_H + 100)));
	CHECK(g_window);
	FormaFont *font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	CHECK(font && forma_window_set_font(g_window, font));
	g_root = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(0.0f)));
	CHECK(g_root && forma_window_set_root(g_window, g_root));
	g_recycler = forma_recycler_create(g_window, forma_recycler_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(PAD), .spacing = forma_spacing(SPACING),
		.default_item_height = forma_metric(ROW)));
	CHECK(g_recycler && forma_widget_add(g_root, g_recycler));
	CHECK(add_template(TID_FILL));
	CHECK(forma_recycler_set_count(g_recycler, 2));
	forma_window_render(g_window);
	CHECK(recapture_rec());

	/* Recycler занимает content-box внешнего Box (отступ 10); записи
	 * отсчитывают padding от своего контента. */
	FormaRect r0, r1;
	CHECK(row_rect(0, &r0));
	CHECK(row_rect(1, &r1));
	CHECK(fabs(r0.x - (g_rec.x + PAD)) < EPS && fabs(r0.y - (g_rec.y + PAD)) < EPS);
	CHECK(fabs(r1.y - (g_rec.y + PAD + STEP)) < EPS);
	CHECK(fabs(r0.width - (g_rec.width - 2.0 * PAD)) < EPS);
	CHECK(fabs(g_rec.x - 10.0f) < EPS && fabs(g_rec.y - 10.0f) < EPS);

	scene_destroy();
	return 0;
}

int main(void) {
	int code;
	if ((code = test_vertical_padding_spacing())) { fprintf(stderr, "test_vertical_padding_spacing: FAIL %d\n", code); return code; }
	printf("OK vertical padding/spacing: exact 5px edges and gaps, first/last positions, no trailing spacing\n");
	if ((code = test_horizontal_padding_spacing())) { fprintf(stderr, "test_horizontal_padding_spacing: FAIL %d\n", code); return code; }
	printf("OK horizontal padding/spacing: same semantics along X\n");
	if ((code = test_scroll_both_directions())) { fprintf(stderr, "test_scroll_both_directions: FAIL %d\n", code); return code; }
	printf("OK scroll both directions: scroll_max with padding, scroll_to keeps padding in viewport\n");
	if ((code = test_cross_alignment())) { fprintf(stderr, "test_cross_alignment: FAIL %d\n", code); return code; }
	printf("OK cross alignment: Box centering rule for narrower rows\n");
	if ((code = test_justify_main_axis())) { fprintf(stderr, "test_justify_main_axis: FAIL %d\n", code); return code; }
	printf("OK justify CENTER/END/START on positive leftover\n");
	if ((code = test_direction_change())) { fprintf(stderr, "test_direction_change: FAIL %d\n", code); return code; }
	printf("OK runtime direction change: axis swap, FILL reset, offsets zeroed\n");
	if ((code = test_runtime_layout_set())) { fprintf(stderr, "test_runtime_layout_set: FAIL %d\n", code); return code; }
	printf("OK runtime layout set: height/spacing/padding changes invalidate geometry\n");
	if ((code = test_nested_box())) { fprintf(stderr, "test_nested_box: FAIL %d\n", code); return code; }
	printf("OK nested Box + RecyclerView: recycler content-box, rows relative to it\n");
	printf("test_recycler_box_props: OK\n");
	return 0;
}
