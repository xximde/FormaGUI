/* Funnel геометрической обрезки на traversal Box (clipping §4.2 п.7).
 *
 * Проверки:
 *  1) clip+rounding-Box потребляет слот арены: запись по bounds группы,
 *     собственный радиус до клампа, bg_alpha фона, корневой parent_slot;
 *  2) вложенная цепь: parent_slot -> предок, clip_current_id = CLIP-id
 *     внутреннего, после кадра восстановлен родительский 0, open_depth 0;
 *  3) гейты: clip=false и radius==0 слот не потребляют (байт-идентичный
 *     путь без маски);
 *  4) команда фона группы несёт BASE-роль, содержимое — CLIP-id цепи;
 *  5) кадр перезаписывает арену (count не накапливается между кадрами);
 *  6) hit-гейт: регион под цепью режется rounded-областью внутреннего слоя,
 *     регион без цепи в той же точке остаётся.
 *
 * Сценарий suite_layout (белоящичный: арена окна и draw list читаются
 * напрямую; окно скрытое, FORMA_TEST_WINDOWS_HIDDEN).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/layouts/forma_box_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/object/forma_object_internal.h"
#include "rendering/forma_nuklear_clip_bridge_internal.h"
#include "platform/platform.h"

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *test_window(void) {
	return forma_window_create(forma_window_config(
		.title = forma_string("clip funnel"), .width = 400, .height = 300));
}

static int test_single_and_nested_chains(void) {
	FormaWindow *window = test_window();
	CHECK(window != NULL, 1, "create window");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	CHECK(font != NULL && forma_window_set_font(window, font), 2, "font");

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgbaf(1.0f, 1.0f, 1.0f, 1.0f),
		.rounding = forma_rounding(12.0f),
		.clip = forma_bool(true)));
	CHECK(root != NULL, 3, "root box");
	CHECK(forma_window_set_root(window, root), 4, "set root");

	FormaWidget *child = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(50.0f),
		.background = forma_color_rgbaf(0.0f, 0.0f, 1.0f, 1.0f),
		.rounding = forma_rounding(6.0f),
		.clip = forma_bool(true)));
	CHECK(child != NULL, 5, "child box");
	forma_widget_add(root, child);
	/* Пустой child рисует только собственный фон (BASE-роль); CLIP-роль
	 * несёт содержимое цепи — лист внутри child даёт команду для проверки. */
	FormaWidget *leaf = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(20.0f), .size.height = forma_size_fixed(20.0f),
		.background = forma_color_rgbaf(0.0f, 1.0f, 0.0f, 1.0f)));
	CHECK(leaf != NULL, 6, "leaf box");
	forma_widget_add(child, leaf);

	forma_window_render(window);

	/* 1)/2) арена кадра: слот 0 — неадресуемая заглушка кодека, корень в
	 * слоте 1, вложенная цепь в слоте 2. */
	CHECK(window->clip_record_count == 3, 10, "заглушка + две цепи");
	const FormaClipRecord *r0 = &window->clip_records[0];
	const FormaClipRecord *r1 = &window->clip_records[1];
	const FormaClipRecord *r2 = &window->clip_records[2];
	CHECK(r0->dead && r0->parent_slot == FORMA_CLIP_SLOT_NONE, 11, "заглушка слота 0");
	CHECK(!r1->dead && r1->parent_slot == FORMA_CLIP_SLOT_NONE, 12, "корень цепи");
	CHECK(r1->radius == 12.0f, 13, "радиус до клампа");
	CHECK(r1->bg_alpha == 1.0f, 14, "альфа фона корня");
	CHECK(!r2->dead && r2->parent_slot == 1, 15, "child ссылается на корень");
	CHECK(r2->radius == 6.0f && r2->bg_alpha == 1.0f, 16, "child геометрия/фон");
	CHECK(r2->w > 0.0f && r2->h > 0.0f, 17, "child bounds нетривиальны");
	CHECK(window->clip_current_id == 0, 18, "после кадра восстановлен родительский id");
	CHECK(window->clip_open_depth == 0, 19, "begin/end сбалансированы");

	/* 4) команда фона группы несёт BASE-роль, содержимое — CLIP-id цепи.
	 * Арифметика BACK-региона как в test_nuklear_b05_add_clip. */
	{
		const struct nk_context *nk = forma_platform_nuklear(window->platform);
		const struct nk_draw_list *dl = &nk->draw_list;
		const nk_byte *memory = (const nk_byte *)nk_buffer_memory(dl->buffer);
		nk_size size = nk_buffer_total(dl->buffer);
		const struct nk_draw_command *oldest =
			(const struct nk_draw_command *)(memory + (size - dl->cmd_offset));
		int base_seen = 0, clip_seen = 0;
		for (unsigned i = 0; i < dl->cmd_count; ++i) {
			const struct nk_draw_command *cmd = oldest - (dl->cmd_count - 1) + i;
			if (cmd->clip_shape_id == forma_clip_encode(1, FORMA_CLIP_ROLE_BASE)) base_seen = 1;
			if (cmd->clip_shape_id == forma_clip_encode(2, FORMA_CLIP_ROLE_CLIP)) clip_seen = 1;
		}
		CHECK(base_seen, 20, "фон группы с BASE-ролью в потоке");
		CHECK(clip_seen, 21, "содержимое с CLIP-id цепи");
	}

	/* 5) кадр перезаписывает арену, слоты не накапливаются. */
	forma_window_render(window);
	CHECK(window->clip_record_count == 3, 30, "count не накапливается");

	/* 3) гейты: clip=false у child и radius==0 у нового child2 слоты не
	 * потребляют — арена кадра остаётся на корне. */
	CHECK(forma_box_set(child, forma_box_config(.clip = forma_bool(false))), 40, "clip off");
	FormaWidget *child2 = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(30.0f), .size.height = forma_size_fixed(30.0f),
		.clip = forma_bool(true)));
	CHECK(child2 != NULL, 41, "child2 box");
	forma_widget_add(root, child2);
	forma_window_render(window);
	CHECK(window->clip_record_count == 2, 42, "гейты не потребляют слоты");
	CHECK(window->clip_records[1].radius == 12.0f, 43, "корень переписан");

	forma_window_destroy(window);
	return 0;
}

/* 6) hit-гейт: регионы содержимого цепи child в точке за скруглением
 * внутреннего слоя не отвечают, а регион внешней цепи (собственный регион
 * root, гейт его собственной цепью) в той же точке отвечает. Вертикальный
 * Box не перекрывает детей, поэтому внешним регионом за дугой child
 * выступает сам root; оба региона — реальные виджеты (hit_test валидирует
 * id по дереву), зарегистрированные штатным рендером. */
static int test_hit_gate_cuts_by_inner_layer(void) {
	FormaWindow *window = test_window();
	CHECK(window != NULL, 1, "create window");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	CHECK(font != NULL && forma_window_set_font(window, font), 2, "font");

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgbaf(1.0f, 1.0f, 1.0f, 1.0f),
		.rounding = forma_rounding(12.0f),
		.clip = forma_bool(true)));
	CHECK(root != NULL, 3, "root box");
	CHECK(forma_window_set_root(window, root), 4, "set root");

	FormaWidget *leaf_plain = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgbaf(0.0f, 1.0f, 0.0f, 1.0f)));
	CHECK(leaf_plain != NULL, 5, "plain box");
	forma_widget_add(root, leaf_plain);

	FormaWidget *child = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(50.0f), .size.height = forma_size_fixed(50.0f),
		.background = forma_color_rgbaf(0.0f, 0.0f, 1.0f, 1.0f),
		.rounding = forma_rounding(6.0f),
		.clip = forma_bool(true)));
	CHECK(child != NULL, 6, "child box");
	forma_widget_add(root, child);

	FormaWidget *leaf_top = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgbaf(1.0f, 0.0f, 1.0f, 1.0f)));
	CHECK(leaf_top != NULL, 7, "top box");
	forma_widget_add(child, leaf_top);

	forma_window_render(window);
	CHECK(window->clip_record_count == 3, 8, "цепи кадра");

	/* Слот 0 — заглушка кодека: корень в слоте 1, child в слоте 2. */
	const FormaClipRecord *r1 = &window->clip_records[2];
	const float cx = r1->x + r1->w * 0.5f;
	const float cy = r1->y + r1->h * 0.5f;
	/* Точка внутри AABB, но за дугой внутреннего слоя: t = 0.1*r даёт
	 * dist = sqrt(2)*(r - t) > r. */
	const float out_x = r1->x + 0.1f * r1->radius;
	const float out_y = r1->y + 0.1f * r1->radius;

	const FormaObjectId root_oid = forma_object_id(&((FormaWidget *)root)->object);
	const FormaObjectId chain_id = forma_object_id(&((FormaWidget *)leaf_top)->object);

	FormaHitTestTarget center = forma_window_hit_test(window, cx, cy);
	CHECK(center.kind == FORMA_HIT_TEST_WIDGET && center.id == chain_id && center.enabled, 20, "центр под цепью");
	FormaHitTestTarget arc = forma_window_hit_test(window, out_x, out_y);
	CHECK(arc.kind == FORMA_HIT_TEST_WIDGET && arc.id == root_oid && arc.enabled, 21, "за дугой отвечает регион внешней цепи");
	/* За скруглением самого root ни один регион под его цепью не отвечает. */
	FormaHitTestTarget corner = forma_window_hit_test(window, 0.6f, 0.6f);
	CHECK(corner.kind == FORMA_HIT_TEST_NONE, 22, "за дугой root ответов нет");

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_box_clip_funnel(int argc, char **argv) {
	(void)argc; (void)argv;
	int code = test_single_and_nested_chains();
	if (code) { fprintf(stderr, "single and nested chains: FAIL [%d]\n", code); return code; }
	printf("OK single and nested chains\n");
	code = test_hit_gate_cuts_by_inner_layer();
	if (code) { fprintf(stderr, "hit gate cuts by inner layer: FAIL [%d]\n", code); return code; }
	printf("OK hit gate cuts by inner layer\n");
	printf("test_box_clip_funnel: OK\n");
	return 0;
}
