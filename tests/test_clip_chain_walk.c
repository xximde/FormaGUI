/* Обход цепи геометрической обрезки (clipping §4.2): единственная реализация
 * forma_clip_chain_walk / forma_clip_chain_hit обслуживает GPU-резолвер,
 * внутренний hit-test и системный hit-test, поэтому рассогласование возможно
 * только дефектом самой реализации. Проверки:
 *  1) кодек слот/роль (slot 0 = «цепи нет»);
 *  2) отказы обхода не оставляют состояния;
 *  3) роль и bg_alpha по фону цепи (BASE сохраняется; CLIP/NONE по фону);
 *  4) bg_alpha — ближайший к содержимому предок с фоном (даже избыточный);
 *  5) правило избыточного слоя: граница 0.5 кванта с обеих сторон;
 *  6) глубокая цепь 16 слоёв выживает целиком (D9, без усечения);
 *  7) концентрическая цепь схлопывается до внутреннего слоя;
 *  8) подсчётный вызов точен, повторный вызов чист;
 *  9) hit: rounded-граница закрыта, внутренний слой = маска, мёртвые цепи;
 * 10) hit-vs-fill согласованность на сетке точек;
 * 11) снап-идентичность слоя с nk_draw_list_fill_shape (q = 0, 1, 0.5, -1, 2)
 *     и DPI-раздутие правила в квантах, не в логических px.
 *
 * Сценарий suite_gfx (линковка с forma_test_instrumented: мост и имплементация
 * форка в библиотеке; TU держит только декларации).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "rendering/forma_nuklear_clip_bridge_internal.h"

static int g_fails;

static void expect(const char *label, int cond) {
	if (!cond) {
		printf("clip_walk %s: FAIL\n", label);
		g_fails++;
	}
}

static FormaClipRecord rec(float x, float y, float w, float h, float radius, float bg, unsigned int parent) {
	FormaClipRecord r;
	r.x = x; r.y = y; r.w = w; r.h = h;
	r.radius = radius; r.bg_alpha = bg; r.parent_slot = parent; r.dead = 0;
	return r;
}

static int layer_eq(const FormaClipLayer *l, float x, float y, float w, float h, float radius) {
	return l->x == x && l->y == y && l->w == w && l->h == h && l->radius == radius;
}

/* Зеркало forma_clip_layer_contains: согласованность hit-vs-fill проверяется
 * против композиции слоёв обхода, выражение — то же SDF. */
static bool contains_manual(const FormaClipLayer *l, float x, float y) {
	float qx = (float)fabs(x - (l->x + l->w * 0.5f)) - l->w * 0.5f + l->radius;
	float qy = (float)fabs(y - (l->y + l->h * 0.5f)) - l->h * 0.5f + l->radius;
	float ox = qx > 0.0f ? qx : 0.0f;
	float oy = qy > 0.0f ? qy : 0.0f;
	float mx = qx > qy ? qx : qy;
	return (mx < 0.0f ? mx : 0.0f) + (float)sqrt(ox * ox + oy * oy) - l->radius <= 0.0f;
}

static void codec_cases(void) {
	expect("slot0-is-no-chain", forma_clip_slot(0) == 0 && forma_clip_role(0) == FORMA_CLIP_ROLE_NONE);
	expect("encode-base", forma_clip_encode(0, FORMA_CLIP_ROLE_BASE) == 1);
	expect("encode-clip", forma_clip_encode(0, FORMA_CLIP_ROLE_CLIP) == 2);
	expect("encode-clip-slot5", forma_clip_encode(5, FORMA_CLIP_ROLE_CLIP) == 22);
	expect("decode-roundtrip",
		forma_clip_slot(forma_clip_encode(0x00FFFFFFu, FORMA_CLIP_ROLE_BASE)) == 0x00FFFFFFu &&
		forma_clip_role(forma_clip_encode(0x00FFFFFFu, FORMA_CLIP_ROLE_BASE)) == FORMA_CLIP_ROLE_BASE);
	for (unsigned role = 0; role < 3; ++role)
		expect("decode-role", forma_clip_role(forma_clip_encode(7, role)) == role);
}

static void refusal_cases(void) {
	FormaClipRecord records[2];
	FormaClipLayer layers[8];
	FormaClipChain chain;

	records[0] = rec(0, 0, 200, 200, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 8, 0.5f, 0);

	memset(&chain, 0, sizeof(chain));
	expect("null-out-refused",
		!forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, NULL));
	expect("null-records-refused",
		!forma_clip_chain_walk(NULL, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 0);
	expect("zero-count-refused",
		!forma_clip_chain_walk(records, 0, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain));
	expect("zero-id-refused",
		!forma_clip_chain_walk(records, 2, 0, NULL, layers, &chain));
	expect("slot-out-of-range-refused",
		!forma_clip_chain_walk(records, 2, forma_clip_encode(5, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain));
	records[1].dead = 1;
	expect("dead-slot-refused",
		!forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain));
	records[1].dead = 0;
}

static void role_bg_cases(void) {
	FormaClipRecord records[4];
	FormaClipLayer layers[8];
	FormaClipChain chain;

	/* slot 0 не адресуем (id 0 = «цепи нет»): одиночная цепь живёт в слоте 1. */
	records[0] = rec(0, 0, 10, 10, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 8, 0.5f, FORMA_CLIP_SLOT_NONE);
	expect("base-keeps-role",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_BASE), NULL, layers, &chain) &&
		chain.count == 1 && chain.role == FORMA_CLIP_ROLE_BASE && chain.bg_alpha == 0.5f &&
		layer_eq(&layers[0], 10, 10, 100, 100, 8));

	records[1] = rec(10, 10, 100, 100, 8, 0.5f, FORMA_CLIP_SLOT_NONE);
	expect("clip-with-bg",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.role == FORMA_CLIP_ROLE_CLIP && chain.bg_alpha == 0.5f);

	records[1] = rec(10, 10, 100, 100, 8, 0, FORMA_CLIP_SLOT_NONE);
	expect("clip-without-bg-is-none",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.role == FORMA_CLIP_ROLE_NONE && chain.bg_alpha == 1.0f);

	records[1] = rec(10, 10, 100, 100, 8, 0.7f, FORMA_CLIP_SLOT_NONE);
	expect("none-role-normalizes-with-bg",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_NONE), NULL, layers, &chain) &&
		chain.role == FORMA_CLIP_ROLE_CLIP && chain.bg_alpha == 0.7f);

	records[1] = rec(10, 10, 100, 100, 8, 0, FORMA_CLIP_SLOT_NONE);
	expect("none-role-no-bg",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_NONE), NULL, layers, &chain) &&
		chain.role == FORMA_CLIP_ROLE_NONE && chain.bg_alpha == 1.0f);

	/* Ближайший к содержимому предок с фоном: обход поднимается от
	 * внутреннего; self всегда первый кандидат. */
	records[0] = rec(0, 0, 10, 10, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(0, 0, 300, 300, 0, 0.6f, FORMA_CLIP_SLOT_NONE);
	records[2] = rec(5, 5, 280, 280, 0, 0.4f, 1);
	records[3] = rec(10, 10, 250, 250, 0, 0.9f, 2);
	expect("bg-self-priority",
		forma_clip_chain_walk(records, 4, forma_clip_encode(3, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.bg_alpha == 0.9f);

	records[3] = rec(10, 10, 250, 250, 0, 0, 2);
	expect("bg-nearest-ancestor",
		forma_clip_chain_walk(records, 4, forma_clip_encode(3, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.bg_alpha == 0.4f);

	records[2] = rec(5, 5, 280, 280, 0, 0, 1);
	expect("bg-outer-reaches-through",
		forma_clip_chain_walk(records, 4, forma_clip_encode(3, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.bg_alpha == 0.6f && chain.role == FORMA_CLIP_ROLE_CLIP);
}

/* Правило избыточного слоя с квантом-фолбэком 1.0 (list == NULL): раздутие
 * конверта внутреннего слоя — 0.5 логического px. */
static void drop_rule_cases(void) {
	FormaClipRecord records[2];
	FormaClipLayer layers[8];
	FormaClipChain chain;

	/* Ровно на границе: углы раздутого конверта лежат на границе внешней
	 * rounded-области (закрытое <=) — слой избыточен. */
	records[0] = rec(9.5f, 9.5f, 101.0f, 101.0f, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 0, 0, 0);
	expect("boundary-inflate-exact-dropped",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 1 && layer_eq(&layers[0], 10, 10, 100, 100, 0));

	records[0] = rec(9.6f, 9.6f, 100.8f, 100.8f, 0, 0, FORMA_CLIP_SLOT_NONE);
	expect("inflate-below-margin-kept",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 2 && layer_eq(&layers[0], 9.6f, 9.6f, 100.8f, 100.8f, 0) && layers[1].x == 10.0f);

	records[0] = rec(0, 0, 120, 120, 5, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 0, 0, 0);
	expect("rounded-outer-redundant",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 1);

	records[0] = rec(0, 0, 50, 150, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 0, 0, 0);
	expect("crossing-outer-kept",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 2 && layer_eq(&layers[0], 0, 0, 50, 150, 0) && layers[1].x == 10.0f);
}

/* Лестница сдвинутых контейнеров: каждый предок перекрыт частично (ребро
 * внутреннего выходит за предка), правило избыточности не срабатывает. */
static void stair_chain(FormaClipRecord *records, int depth) {
	for (int i = 0; i < depth; ++i) {
		float shift = 6.0f * (float)(depth - 1 - i);
		records[i] = rec(30.0f - shift, 30.0f - shift, 340, 240, 0, 0,
			i ? (unsigned)(i - 1) : FORMA_CLIP_SLOT_NONE);
	}
}

static void deep_chain_cases(void) {
	FormaClipRecord records[16];
	FormaClipLayer layers[16];
	FormaClipChain chain;

	stair_chain(records, 16);
	expect("deep-16-survives",
		forma_clip_chain_walk(records, 16, forma_clip_encode(15, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 16);
	/* Порядок контрактации: внешний -> внутренний. */
	expect("deep-order-outer-first", layer_eq(&layers[0], -60, -60, 340, 240, 0));
	expect("deep-order-inner-last", layer_eq(&layers[15], 30, 30, 340, 240, 0));
	expect("deep-order-monotone", layers[1].x == -54.0f && layers[7].x == -18.0f &&
		layers[1].y == -54.0f);
}

static void concentric_cases(void) {
	FormaClipRecord records[3];
	FormaClipLayer layers[8];
	FormaClipChain chain;

	records[0] = rec(0, 0, 400, 300, 0, 0.6f, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(4, 4, 392, 292, 0, 0, 0);
	records[2] = rec(10, 10, 380, 280, 0, 0.25f, 1);
	expect("concentric-collapses-to-self",
		forma_clip_chain_walk(records, 3, forma_clip_encode(2, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 1 && layer_eq(&layers[0], 10, 10, 380, 280, 0) &&
		chain.bg_alpha == 0.25f);

	/* Избыточный предок всё ещё вносит фон: BASE-заливка существует независимо
	 * от того, связывает ли его маска пересечение. */
	records[2] = rec(10, 10, 380, 280, 0, 0, 1);
	expect("dropped-ancestor-still-contributes-bg",
		forma_clip_chain_walk(records, 3, forma_clip_encode(2, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 1 && chain.bg_alpha == 0.6f);

	/* Полоса-предок перекрывает внутренний частично и выживает рядом
	 * со схлопнутой концентрикой. */
	records[0] = rec(0, 0, 60, 400, 0, 0.5f, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(4, 4, 392, 292, 0, 0, 0);
	records[2] = rec(10, 10, 380, 280, 0, 0, 1);
	expect("strip-survives-concentric",
		forma_clip_chain_walk(records, 3, forma_clip_encode(2, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 2 && layer_eq(&layers[0], 0, 0, 60, 400, 0) &&
		layer_eq(&layers[1], 10, 10, 380, 280, 0));
}

static void count_purity_cases(void) {
	FormaClipRecord records[16];
	FormaClipLayer layers[16];
	FormaClipLayer layers2[16];
	FormaClipLayer before[16];
	FormaClipChain chain;

	stair_chain(records, 16);
	expect("count-only-exact",
		forma_clip_chain_walk(records, 16, forma_clip_encode(15, FORMA_CLIP_ROLE_CLIP), NULL, NULL, &chain) &&
		chain.count == 16);
	expect("count-only-refusal-zero",
		!forma_clip_chain_walk(records, 16, 0, NULL, NULL, &chain) && chain.count == 0);

	expect("filled-walk-first",
		forma_clip_chain_walk(records, 16, forma_clip_encode(15, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) &&
		chain.count == 16);
	memcpy(before, layers, sizeof(before));
	forma_clip_chain_walk(records, 16, forma_clip_encode(15, FORMA_CLIP_ROLE_CLIP), NULL, layers2, &chain);
	expect("recall-pure",
		memcmp(before, layers, sizeof(before)) == 0 && memcmp(layers, layers2, sizeof(layers)) == 0 &&
		chain.count == 16);
}

static void hit_cases(void) {
	FormaClipRecord records[2];

	expect("hit-null-records-true",
		forma_clip_chain_hit(NULL, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 50, 50));
	expect("hit-zero-id-true",
		forma_clip_chain_hit(records, 2, 0, NULL, 50, 50));
	expect("hit-nonfinite-false",
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, INFINITY, 50) &&
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 50, NAN));

	/* Лестница: внешний перекрыт частично и выживает, поэтому семантика
	 * «внутренний слой = маска» проверяется при живом предке. */
	records[0] = rec(4, 4, 100, 100, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 8, 0, 0);
	expect("hit-inside", forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 60, 60));
	expect("hit-outside-all",
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 150, 150));
	/* Внутренний слой — сама маска: точка внутри внешнего, но вне внутреннего,
	 * вне цепи. */
	expect("hit-outer-only-false",
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 4.5f, 4.5f));
	/* Дуга: точка за скруглением угла внутреннего слоя. */
	expect("hit-arc-outside",
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 11, 11));
	expect("hit-arc-inside",
		forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 13, 13));
	/* Граница маски геометрическая (центр пикселя против rounded-области):
	 * ровно на ребре — внутри, за ребром — вне. */
	expect("hit-edge-inclusive",
		forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 10.0f, 60));
	expect("hit-edge-exclusive",
		!forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 9.5f, 60));
	records[1].dead = 1;
	expect("hit-dead-true",
		forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, 150, 150));
	records[1].dead = 0;
}

static void agreement_cases(void) {
	FormaClipRecord records[2];
	FormaClipLayer layers[4];
	FormaClipChain chain;
	static const float pts[] = {0, 4, 5, 9.5f, 12, 60, 103, 104, 110.5f, 120};
	int mismatches = 0;

	records[0] = rec(4, 4, 100, 100, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 8, 0, 0);
	if (!forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, layers, &chain) ||
		chain.count != 2) {
		expect("agreement-walk-precondition", 0);
		return;
	}
	for (unsigned i = 0; i < sizeof(pts) / sizeof(pts[0]); ++i) {
		for (unsigned j = 0; j < sizeof(pts) / sizeof(pts[0]); ++j) {
			bool manual = contains_manual(&layers[0], pts[i], pts[j]) &&
				contains_manual(&layers[1], pts[i], pts[j]);
			bool hit = forma_clip_chain_hit(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), NULL, pts[i], pts[j]);
			if (manual != hit) mismatches++;
		}
	}
	expect("agreement-exact", mismatches == 0);
}

/* --- Снап-идентичность с формой контейнера (реальный draw list) ---------- */

static struct nk_buffer cmds, vertices, elements;
static struct nk_draw_list dl;
static struct nk_convert_config cfg;

static const struct nk_draw_vertex_layout_element walk_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_LAYOUT_END }
};

static void dl_fixture(float q) {
	memset(&cfg, 0, sizeof(cfg));
	cfg.global_alpha = 1.0f;
	cfg.line_AA = NK_ANTI_ALIASING_OFF;
	cfg.shape_AA = NK_ANTI_ALIASING_OFF;
	cfg.circle_segment_count = 12;
	cfg.curve_segment_count = 12;
	cfg.arc_segment_count = 12;
	cfg.vertex_layout = walk_layout;
	cfg.vertex_size = sizeof(float) * 2;
	cfg.pixel_round = q;

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	nk_draw_list_init(&dl);
	nk_draw_list_setup(&dl, &cfg, &cmds, &vertices, &elements, NK_ANTI_ALIASING_OFF, NK_ANTI_ALIASING_OFF);
}

static void dl_release(void) {
	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
}

static const struct nk_draw_command *cmd_back(unsigned back) {
	/* BACK-регион растёт вниз (арифметика как в test_nuklear_b05_add_clip). */
	const nk_byte *memory = (const nk_byte *)nk_buffer_memory(&cmds);
	nk_size size = nk_buffer_total(&cmds);
	const struct nk_draw_command *oldest =
		(const struct nk_draw_command *)(memory + (size - dl.cmd_offset));
	return oldest - (dl.cmd_count - 1) + back;
}

static void snap_identity_cases(void) {
	static const float quants[] = {0.0f, 1.0f, 0.5f, -1.0f, 2.0f};
	FormaClipRecord records[2];
	FormaClipLayer layers[4];
	FormaClipChain chain;

	for (unsigned qi = 0; qi < sizeof(quants) / sizeof(quants[0]); ++qi) {
		float q = quants[qi];
		struct nk_rect rect = nk_rect(10.4f, 7.6f, 99.9f, 50.4f);
		float radii[4] = {1000.0f, 1000.0f, 1000.0f, 1000.0f};

		dl_fixture(q);
		nk_draw_list_fill_shape(&dl, NK_SHAPE_ROUNDRECT_FILL, rect, radii, nk_rgb(255, 255, 255), NULL);
		expect("shape-cmd-emitted", dl.cmd_count == 2 &&
			cmd_back(1)->shape_opcode == NK_SHAPE_ROUNDRECT_FILL);

		records[0] = rec(0, 0, 10, 10, 0, 0, FORMA_CLIP_SLOT_NONE);
		records[1] = rec(10.4f, 7.6f, 99.9f, 50.4f, 1000.0f, 0, FORMA_CLIP_SLOT_NONE);
		if (!forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_NONE), &dl, layers, &chain) ||
			chain.count != 1) {
			expect("snap-walk-succeeds", 0);
			dl_release();
			continue;
		}
		/* Слой маски = геометрия самой нарисованной формы (та же функция снапа
		 * и тот же кламп радиуса), иначе BASE-подмена coverage неверна. */
		expect("snap-identity-rect", layer_eq(&layers[0],
			cmd_back(1)->shape_rect.x, cmd_back(1)->shape_rect.y,
			cmd_back(1)->shape_rect.w, cmd_back(1)->shape_rect.h,
			cmd_back(1)->shape_radii[0]));
		dl_release();
	}

	/* Прямая идентичность с nk_draw_list_snap_clip_layer и кламп радиуса
	 * половиной меньшей снапнутой стороны. */
	dl_fixture(1.0f);
	{
		struct nk_rect rect = nk_rect(10.4f, 7.6f, 99.9f, 50.4f);
		float radius = 1000.0f;
		struct nk_rect snapped = rect;
		float clamped = radius;
		records[0] = rec(0, 0, 10, 10, 0, 0, FORMA_CLIP_SLOT_NONE);
		records[1] = rec(10.4f, 7.6f, 99.9f, 50.4f, 1000.0f, 0, FORMA_CLIP_SLOT_NONE);
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_NONE), &dl, layers, &chain);
		nk_draw_list_snap_clip_layer(&dl, &snapped, &clamped);
		expect("snap-identity-direct", layer_eq(&layers[0], snapped.x, snapped.y, snapped.w, snapped.h, clamped));
		expect("radius-clamped-by-half-side", clamped == 25.0f && layers[0].radius == 25.0f);
	}
	dl_release();

	/* Снап обеих записей предшествует раздутию: на q=2 концентричный
	 * on-grid предок накрывает раздутый конверт внутреннего и схлопывается. */
	dl_fixture(2.0f);
	records[0] = rec(8.0f, 8.0f, 104.0f, 104.0f, 0, 0, FORMA_CLIP_SLOT_NONE);
	records[1] = rec(10, 10, 100, 100, 0, 0, 0);
	expect("dpi-snap-then-inflate-dropped",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), &dl, layers, &chain) &&
		chain.count == 1);
	records[0] = rec(12.0f, 8.0f, 100.0f, 104.0f, 0, 0, FORMA_CLIP_SLOT_NONE);
	expect("dpi-crossing-kept",
		forma_clip_chain_walk(records, 2, forma_clip_encode(1, FORMA_CLIP_ROLE_CLIP), &dl, layers, &chain) &&
		chain.count == 2);
	dl_release();
}

int forma_test_entry_test_clip_chain_walk(int argc, char **argv) {
	(void)argc; (void)argv;

	codec_cases();
	refusal_cases();
	role_bg_cases();
	drop_rule_cases();
	deep_chain_cases();
	concentric_cases();
	count_purity_cases();
	hit_cases();
	agreement_cases();
	snap_identity_cases();

	if (g_fails) {
		printf("test_clip_chain_walk: FAILED (%d)\n", g_fails);
		return 10 + g_fails;
	}
	printf("test_clip_chain_walk: OK\n");
	return 0;
}
