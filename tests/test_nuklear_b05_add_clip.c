/* B05: nk_draw_list_add_clip не создаёт команд для тождественных переходов.
 * 1) повторный add_clip с тем же клипом продолжают текущую команду;
 * 2) смена клипа на непустой команде пушит, а на пустой - перенимает клип
 *    вместо цепочки пустых команд;
 * 3) геометрия попадает в команду с тем clip_rect, который был активен при
 *    её записи;
 * 4) push_image/add_image: смена текстуры создаёт переход, пустая
 *    image-команда переннимает клип (поведение push_image не менялось);
 * 5) clip_shape_id (цепь геометрической обрезки) входит в сравниваемое
 *    значение перехода: равный rect с другим id - новый переход, пустая
 *    команда перенимает и rect, и id;
 * 6) контекстный поток команд: nk_push_scissor переносит текущий id,
 *    nk_push_scissor_clipped его ставит или сбрасывает нул (сам по себе
 *    nk_null_rect цепь не трогает), а group begin/end сохраняют роль
 *    цепи (base - фон панели, clip -
 *    потомки, после group end восстанавливается родительский id);
 * 7) под активной цепью plain-заливка (rounding == 0) уходит в
 *    аналитический путь, при id == 0 остаётся в тесселяционном;
 * 8) mirror-ассерт layout'а команды: поле вписано в разрыв выравнивания и
 *    не двигает sizeof/offset'ы существующих полей;
 * 9) снап-идентичность snap_clip_layer с fill_shape (q = 0, 1, 0.5, -1):
 *    слой маски обязан совпадать с нарисованной формой контейнера;
 * 10) CPU-сверка аналитической математики маски с моделью (отчёт §6 этап 2
 *    п.4): транскрипция GLSL-чанка против эталонов composition_model.py.
 *
 * usage: test_nuklear_b05_add_clip
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "nk_fork_test_common.h"

/* 8) Размер команды не растёт (clipping §4.1): зеркало layout'а без нового
 * поля обязано совпадать и по sizeof, и по offset'ам полей, которые читает
 * бэкенд. Поле лежит в 4-байтном разрыве после elem_count; на сборке, где
 * такого разрыва нет (иное выравнивание nk_handle), ассерт падает на
 * компиляции, а не в рантайме. */
struct b05_command_mirror {
	unsigned int elem_count;
	struct nk_rect clip_rect;
	nk_handle texture;
	unsigned int shape_opcode;
	struct nk_rect shape_rect;
	float shape_radii[4];
	struct nk_color shape_color;
	float shape_params[4];
#ifdef NK_INCLUDE_COMMAND_USERDATA
	nk_handle userdata;
#endif
};
/* 8) clip_shape_id вписан в разрыв выравнивания между clip_rect и 8-байтным
 * nk_handle: зеркало без нового поля сохраняет sizeof и смещения texture,
 * shape_opcode, userdata. Поле вне разрыва (или в конце) этот гейт валит. */
static_assert(sizeof(struct nk_draw_command) == sizeof(struct b05_command_mirror),
	"clip_shape_id must occupy the alignment hole");
static_assert(offsetof(struct nk_draw_command, texture) == offsetof(struct b05_command_mirror, texture),
	"texture offset moved by clip_shape_id");
static_assert(offsetof(struct nk_draw_command, shape_opcode) == offsetof(struct b05_command_mirror, shape_opcode),
	"shape_opcode offset moved by clip_shape_id");
#ifdef NK_INCLUDE_COMMAND_USERDATA
static_assert(offsetof(struct nk_draw_command, userdata) == offsetof(struct b05_command_mirror, userdata),
	"userdata offset moved by clip_shape_id");
#endif

/* Кодировка роли в id (clipping §4.1): форк значение не интерпретирует, а
 * переход обязан различать роли - сравнивается id целиком. */
#define B05_BASE(chain) (((chain) << 2) | 1u)
#define B05_CLIP(chain) (((chain) << 2) | 2u)

static struct nk_buffer cmds, vertices, elements;
static struct nk_draw_list list;
static struct nk_convert_config cfg;

static const struct nk_draw_vertex_layout_element layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 8 },
	{ NK_VERTEX_COLOR, NK_FORMAT_RGBA32, 16 },
	{ NK_VERTEX_LAYOUT_END }
};

typedef struct {
	float pos[2];
	float uv[2];
	nk_uint color;
} v5;

static void fixture(void) {
	memset(&cfg, 0, sizeof(cfg));
	cfg.global_alpha = 1.0f;
	cfg.line_AA = NK_ANTI_ALIASING_OFF;
	cfg.shape_AA = NK_ANTI_ALIASING_OFF;
	cfg.circle_segment_count = 12;
	cfg.arc_segment_count = 12;
	cfg.curve_segment_count = 12;
	cfg.vertex_size = sizeof(v5);
	cfg.vertex_layout = layout;

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	nk_draw_list_init(&list);
	nk_draw_list_setup(&list, &cfg, &cmds, &vertices, &elements,
		NK_ANTI_ALIASING_OFF, NK_ANTI_ALIASING_OFF);
}

static void draw_quad(void) {
	nk_draw_list_fill_rect(&list, nk_rect(10, 10, 40, 40), nk_rgb(255, 255, 255), 0.0f);
}

static const struct nk_draw_command *cmd_at(unsigned back_index) {
	/* BACK-регион растёт вниз: первая команда - по наивысшему адресу, newest -
	 * по самому низкому. Арифметика как в nk_draw_list_command_last, дальше
	 * шаг от newest в сторону oldest. */
	void *memory = nk_buffer_memory(&cmds);
	nk_size size = nk_buffer_total(&cmds);
	struct nk_draw_command *oldest = nk_ptr_add(struct nk_draw_command, memory, size - list.cmd_offset);
	return oldest - (list.cmd_count - 1) + back_index;
}

static int expect(const char *label, int cond) {
	if (!cond) {
		printf("b05 %s: FAIL\n", label);
		return 1;
	}
	printf("b05 %s: ok\n", label);
	return 0;
}

/* 5) clip_shape_id входит в сравнение перехода: равный rect с другим id -
 * отдельная команда (иначе маски двух цепей слились бы в одну), пустая
 * команда перенимает пару целиком, геометрия наследует активный id. */
static void fixture_release(void) {
	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
}

static int shape_id_cases(void) {
	int fails = 0;

	fixture_release();
	fixture();

	list.clip_shape_id = B05_BASE(3);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	nk_draw_list_fill_rect(&list, nk_rect(1, 1, 2, 2), nk_rgb(255, 255, 255), 0.0f);
	fails += expect("id-stamped-on-command", cmd_at(0)->clip_shape_id == B05_BASE(3));
	unsigned pushed = list.cmd_count;

	/* тот же rect, другой id - новый переход */
	list.clip_shape_id = B05_CLIP(3);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	fails += expect("equal-rect-different-id-pushes", list.cmd_count == pushed + 1);
	fails += expect("new-command-carries-new-id", cmd_at(0)->clip_shape_id == B05_CLIP(3));
	fails += expect("previous-command-keeps-old-id", cmd_at(1)->clip_shape_id == B05_BASE(3));

	/* равная пара (rect, id) - дедуп, как и без цепей */
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	fails += expect("equal-pair-no-new-command", list.cmd_count == pushed + 1);

	/* пустая команда перенимает пару: ни лишнего перехода, ни потери id */
	list.clip_shape_id = B05_BASE(9);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 60, 60));
	fails += expect("empty-adopts-pair", list.cmd_count == pushed + 1 &&
		cmd_at(0)->clip_shape_id == B05_BASE(9) && cmd_at(0)->clip_rect.w == 60);
	draw_quad();
	fails += expect("geometry-after-adopt-keeps-pair", list.cmd_count == pushed + 1 &&
		cmd_at(0)->clip_shape_id == B05_BASE(9));

	/* id == 0 - обычная прямоугольная семантика: переход к нулевой цепи
	 * создаёт команду, а дальнейшие равные нулевые пары дедуплицируются */
	list.clip_shape_id = 0;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 60, 60));
	fails += expect("chain-to-zero-pushes-boundary", list.cmd_count == pushed + 2);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 60, 60));
	fails += expect("zero-id-still-dedups-equal-pair", list.cmd_count == pushed + 2);

	fixture_release();
	return fails;
}

/* 6)/7) контекстный поток команд: id переносится через NK_COMMAND_SCISSOR,
 * plain-пуш его сохраняет, null-пуш сбрасывает, а plain-заливка под активной
 * цепью уходит в аналитический путь. */
static float b05_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

struct b05_flow {
	unsigned id;
	unsigned opcode;
	unsigned elems;
	struct nk_rect clip;
};

static unsigned b05_collect(const struct nk_context *ctx, const struct nk_buffer *cmds,
	struct b05_flow *out, unsigned cap) {
	const struct nk_draw_command *c;
	unsigned n = 0;
	nk_draw_foreach(c, ctx, cmds) {
		if (!c->elem_count && !c->shape_opcode) continue;
		if (n < cap) {
			out[n].id = c->clip_shape_id;
			out[n].opcode = c->shape_opcode;
			out[n].elems = c->elem_count;
			out[n].clip = c->clip_rect;
		}
		n++;
	}
	return n < cap ? n : cap;
}

static int within(struct nk_rect a, struct nk_rect b) {
	return a.x >= b.x && a.y >= b.y &&
		a.x + a.w <= b.x + b.w && a.y + a.h <= b.y + b.h;
}

static void b05_setup(struct nk_context *ctx, struct nk_convert_config *cfg,
	struct nk_buffer *cmds, struct nk_buffer *vertices, struct nk_buffer *elements) {
	static struct nk_user_font font;
	font.width = b05_font_width;
	font.height = 14.0f;
	nk_init_default(ctx, &font);
	nk_style_set_font(ctx, &font);
	fill_convert_config(cfg);
	/* 7) аналитический путь включён: без него plain-заливка под цепью не имеет
	 * куда route'иться, а маске нужен аналитический контур. */
	cfg->shape_analytic = nk_true;
	nk_buffer_init_default(cmds);
	nk_buffer_init_default(vertices);
	nk_buffer_init_default(elements);
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом цепь clip_shape_id, кадру нужны только layout и canvas. Носитель
 * носитель — память теста (кадрового GC больше нет), поэтому снимается со списка
 * явно; буфер возвращается в состояние calloc в b05_release — следующий кейс
 * переинициализирует ctx (nk_setup даёт seq = 1) и обязан увидеть свежий id. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static void b05_release(struct nk_context *ctx, struct nk_buffer *cmds,
	struct nk_buffer *vertices, struct nk_buffer *elements) {
	nk_scope_unlink(ctx, &carrier);
	memset(&carrier, 0, sizeof(carrier));
	nk_clear(ctx);
	/* nk_clear освобождает draw/rows/aggregate, но не element-pool окон:
	 * страницы nk_create_window/nk_create_page_element висят на nk_pool
	 * и возвращаются только nk_free (nk_pool_free). Без этого шага на
	 * LSan-оси каждый кейс уносил pool-блок (LSan CI 26.12). */
	nk_free(ctx);
	nk_buffer_free(cmds);
	nk_buffer_free(vertices);
	nk_buffer_free(elements);
}

static int scissor_id_cases(void) {
	int fails = 0;
	struct nk_context ctx;
	struct nk_convert_config cfg;
	struct nk_buffer cmds, vertices, elements;
	struct b05_flow flow[32];

	b05_setup(&ctx, &cfg, &cmds, &vertices, &elements);

	nk_scope_publish(&ctx, &carrier);      /* порядок списка = порядок открытий */
	nk_scope_set_active(&ctx, &carrier);   /* зеркало ctx->active — решение теста */
	if (nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 200), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
		struct nk_command_buffer *b = &carrier.buffer;
		fails += expect("fresh-buffer-has-no-shape", b->clip_shape_id == 0);

		nk_push_scissor(b, nk_rect(0, 0, 200, 200));
		fails += expect("plain-push-keeps-zero-id", b->clip_shape_id == 0);

		nk_push_scissor_clipped(b, nk_rect(0, 0, 200, 200), B05_BASE(7));
		fails += expect("clipped-push-sets-id", b->clip_shape_id == B05_BASE(7));
		nk_fill_rect(b, nk_rect(10, 10, 20, 20), 0.0f, nk_rgb(255, 255, 255));

		nk_push_scissor_clipped(b, nk_rect(0, 0, 120, 120), B05_CLIP(7));
		nk_fill_rect(b, nk_rect(20, 20, 20, 20), 0.0f, nk_rgb(255, 255, 255));

		nk_push_scissor(b, nk_rect(0, 0, 120, 120));
		fails += expect("plain-push-keeps-shape-id", b->clip_shape_id == B05_CLIP(7));

		nk_push_scissor(b, nk_null_rect);
		fails += expect("plain-null-push-keeps-id", b->clip_shape_id == B05_CLIP(7));

		nk_push_scissor_clipped(b, nk_null_rect, 0);
		fails += expect("explicit-zero-resets-id", b->clip_shape_id == 0);
		nk_fill_rect(b, nk_rect(30, 30, 20, 20), 0.0f, nk_rgb(255, 255, 255));
	}
	nk_scope_close(&ctx);

	if (nk_convert(&ctx, &cmds, &vertices, &elements, &cfg) != NK_CONVERT_SUCCESS) {
		fails += expect("convert-succeeded", 0);
		b05_release(&ctx, &cmds, &vertices, &elements);
		return fails;
	}
	unsigned n = b05_collect(&ctx, &cmds, flow, 32);
	fails += expect("flow-carries-three-tail-ids", n >= 3 &&
		flow[n - 3].id == B05_BASE(7) && flow[n - 2].id == B05_CLIP(7) && flow[n - 1].id == 0);
	/* 7) под цепью plain-заливка (rounding == 0) стала аналитической с нулевыми
	 * радиусами; без цепи осталась тесселяционной. */
	fails += expect("fill-under-chain-routed-to-shape", n >= 3 &&
		flow[n - 3].opcode == NK_SHAPE_ROUNDRECT_FILL);
	fails += expect("fill-without-chain-stays-tess", n >= 1 &&
		flow[n - 1].opcode == 0 && flow[n - 1].elems != 0);

	b05_release(&ctx, &cmds, &vertices, &elements);
	return fails;
}

static int group_id_cases(void) {
	int fails = 0;
	struct nk_context ctx;
	struct nk_convert_config cfg;
	struct nk_buffer cmds, vertices, elements;
	struct b05_flow flow[32];
	nk_uint ox = 0, oy = 0;

	b05_setup(&ctx, &cfg, &cmds, &vertices, &elements);

	nk_scope_publish(&ctx, &carrier);
	nk_scope_set_active(&ctx, &carrier);
	if (nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 200), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
		struct nk_command_buffer *b = &carrier.buffer;
		nk_push_scissor_clipped(b, nk_rect(0, 0, 200, 200), B05_BASE(5));
		if (nk_group_scrolled_offset_begin(&ctx, &ox, &oy, "g", NK_WINDOW_NO_SCROLLBAR)) {
			/* фон группы эмитирован внутри nk_panel_begin тем же id, что стоял
			 * в буфере на входе, то есть с ролью base. */
			struct nk_command_buffer *gb = &carrier.buffer;
			nk_push_scissor_clipped(gb, ctx.current->layout->clip, B05_CLIP(5));
			nk_fill_rect(gb, nk_rect(20, 20, 20, 20), 0.0f, nk_rgb(255, 255, 255));
			nk_push_scissor_clipped(gb, ctx.current->layout->parent->clip, B05_CLIP(3));
			nk_group_end(&ctx);
			nk_fill_rect(&carrier.buffer, nk_rect(40, 40, 20, 20), 0.0f, nk_rgb(255, 255, 255));
		} else fails += expect("group-opened", 0);
	}
	nk_scope_close(&ctx);

	if (nk_convert(&ctx, &cmds, &vertices, &elements, &cfg) != NK_CONVERT_SUCCESS) {
		fails += expect("convert-succeeded", 0);
		b05_release(&ctx, &cmds, &vertices, &elements);
		return fails;
	}
	unsigned n = b05_collect(&ctx, &cmds, flow, 32);
	int base_i = -1, clip_i = -1;
	for (unsigned i = 0; i < n; i++) {
		if (flow[i].id == B05_BASE(5) && base_i < 0) base_i = (int)i;
		if (flow[i].id == B05_CLIP(5) && clip_i < 0) clip_i = (int)i;
	}
	fails += expect("group-background-carries-base", base_i >= 0);
	fails += expect("group-descendant-carries-clip", clip_i > base_i);
	fails += expect("sibling-restored-to-parent", n >= 1 && flow[n - 1].id == B05_CLIP(3));
	/* D2: scissor-прямоугольник остаётся обязательным - маска добавляется к
	 * нему слоём, а не заменяет его. */
	fails += expect("aabb-still-nested", base_i >= 0 && clip_i > base_i &&
		within(flow[base_i].clip, nk_rect(0, 0, 200, 200)) &&
		within(flow[clip_i].clip, flow[base_i].clip));

	b05_release(&ctx, &cmds, &vertices, &elements);
	return fails;
}

/* 9) снап-идентичность: nk_draw_list_snap_clip_layer обязан давать ту же
 * геометрию, что nk_draw_list_fill_shape для той же записи и кванта
 * (маска контейнера = нарисованная форма; q = 0, 1, 0.5, -1). */
static int snap_identity_cases(void) {
	int fails = 0;
	static const float quants[] = {0.0f, 1.0f, 0.5f, -1.0f};
	struct nk_rect rect = nk_rect(10.4f, 7.6f, 99.9f, 50.4f);
	float radii[4] = {12.0f, 12.0f, 12.0f, 12.0f};

	for (unsigned qi = 0; qi < sizeof(quants) / sizeof(quants[0]); ++qi) {
		struct nk_rect snapped = rect;
		float clamped = 12.0f;
		/* Буферы глобального fixture могут быть уже освобождены предыдущим
		 * кейсом (fixture_release в его хвосте): fixture() в начале итерации
		 * и release в конце, без ведущего release (двойной free). */
		fixture();
		list.config.pixel_round = quants[qi];
		nk_draw_list_fill_shape(&list, NK_SHAPE_ROUNDRECT_FILL, rect, radii, nk_rgb(255, 255, 255), NULL);
		fails += expect("fill-shape-emitted",
			list.cmd_count == 2 && cmd_at(1)->shape_opcode == NK_SHAPE_ROUNDRECT_FILL);
		/* Тот же вход (rect, 12), тот же квант: слой маски обязан совпасть
		 * с нарисованной формой и по rect, и по радиусу. */
		nk_draw_list_snap_clip_layer(&list, &snapped, &clamped);
		fails += expect("snap-identity-rect",
			snapped.x == cmd_at(1)->shape_rect.x && snapped.y == cmd_at(1)->shape_rect.y &&
			snapped.w == cmd_at(1)->shape_rect.w && snapped.h == cmd_at(1)->shape_rect.h);
		fails += expect("snap-identity-radius", clamped == cmd_at(1)->shape_radii[0]);
		fixture_release();
	}
	return fails;
}

/* 10) Транскрипция аналитического GLSL-чанка nk_sdl3_cover_glsl(-chain) из
 * src/includes/nuklear/nuklear_sdl3_gl3.h: формулы float32 (как highp в
 * GLSL) и порядок слагаемых 1:1 с шейдерными литералами - float32-сумма в
 * area_rb_rect чувствительна к порядку. Сверка с эталонами composition_model.py
 * (mask_cov, float64): таблица снята на сетке 1x1-пиксельных смещений,
 * 256 точек на угол цепи (отчёт §6 этап 2 п.4 - единственный способ
 * гарантировать, что §3.3 не разъехался между моделью и шейдером). */

static float mp_fclampf(float v, float lo, float hi) {
	return fminf(fmaxf(v, lo), hi);
}

static float mp_sd_round_box(float px, float py, float bx, float by, float r) {
	float qx = fabsf(px) - bx + r;
	float qy = fabsf(py) - by + r;
	return fminf(fmaxf(qx, qy), 0.0f)
		+ sqrtf(fmaxf(qx, 0.0f) * fmaxf(qx, 0.0f)
			+ fmaxf(qy, 0.0f) * fmaxf(qy, 0.0f)) - r;
}

static float mp_rect_rect(float x0, float x1, float y0, float y1,
	float r0x, float r0y, float r1x, float r1y) {
	float ex = fmaxf(fminf(x1, r1x) - fmaxf(x0, r0x), 0.0f);
	float ey = fmaxf(fminf(y1, r1y) - fmaxf(y0, r0y), 0.0f);
	return ex * ey;
}

static float mp_disc_g(float z, float r) {
	return 0.5f * (z * sqrtf(fmaxf(r * r - z * z, 0.0f))
		+ r * r * asinf(mp_fclampf(z / r, -1.0f, 1.0f)));
}

static float mp_p_cap(float z, float cap, float r) {
	if (cap <= 0.0f) return cap * z;
	if (cap >= r) return mp_disc_g(z, r);
	float ta = sqrtf(fmaxf(r * r - cap * cap, 0.0f));
	return cap * fminf(z, ta) + fmaxf(mp_disc_g(z, r) - mp_disc_g(ta, r), 0.0f);
}

static float mp_sgn_int(float t0, float t1, float cap, float r) {
	float s1 = (t1 > 0.0f) - (t1 < 0.0f);
	float s0 = (t0 > 0.0f) - (t0 < 0.0f);
	return mp_p_cap(fabsf(t1), cap, r) * s1 - mp_p_cap(fabsf(t0), cap, r) * s0;
}

static float mp_disc_rect(float x0, float x1, float y0, float y1,
	float cx, float cy, float r) {
	float t0 = fmaxf(x0 - cx, -r), t1 = fminf(x1 - cx, r);
	if (t0 >= t1) return 0.0f;
	float a = y1 - cy, b = cy - y0;
	float neg = fminf(a, b), pos = fmaxf(a, b);
	if (pos < 0.0f) return 0.0f;
	if (neg < 0.0f) {
		float sstar = -neg;
		if (sstar > pos || sstar >= r) return 0.0f;
		float zs = sqrtf(fmaxf(r * r - sstar * sstar, 0.0f));
		float u0 = fmaxf(t0, -zs), u1 = fminf(t1, zs);
		if (u0 >= u1) return 0.0f;
		t0 = u0;
		t1 = u1;
	}
	return mp_sgn_int(t0, t1, a, r) + mp_sgn_int(t0, t1, b, r);
}

/* Площадь (x0..x1, y0..y1) ∩ rounded box(b, r) с центром в (0,0). */
static float mp_area_rb_rect(float x0, float x1, float y0, float y1,
	float bx, float by, float r) {
	float ibx = fmaxf(bx - r, 0.0f), iby = fmaxf(by - r, 0.0f);
	float A = mp_rect_rect(x0, x1, y0, y1, -ibx, -iby, ibx, iby);
	A += mp_rect_rect(x0, x1, y0, y1, -bx, -iby, -ibx, iby);
	A += mp_rect_rect(x0, x1, y0, y1, ibx, -iby, bx, iby);
	A += mp_rect_rect(x0, x1, y0, y1, -ibx, -by, ibx, -iby);
	A += mp_rect_rect(x0, x1, y0, y1, -ibx, iby, ibx, by);
	A += mp_disc_rect(fmaxf(x0, ibx), fminf(x1, bx), fmaxf(y0, iby), fminf(y1, by), ibx, iby, r);
	A += mp_disc_rect(fmaxf(x0, -bx), fminf(x1, -ibx), fmaxf(y0, iby), fminf(y1, by), -ibx, iby, r);
	A += mp_disc_rect(fmaxf(x0, ibx), fminf(x1, bx), fmaxf(y0, -by), fminf(y1, -iby), ibx, -iby, r);
	A += mp_disc_rect(fmaxf(x0, -bx), fminf(x1, -ibx), fmaxf(y0, -by), fminf(y1, -iby), -ibx, -iby, r);
	return A;
}

static float mp_area_layer_cover(float q0x, float q0y, float q1x, float q1y,
	float cx, float cy, float bx, float by, float r) {
	float farx = fmaxf(fabsf(q0x - cx), fabsf(q1x - cx));
	float fary = fmaxf(fabsf(q0y - cy), fabsf(q1y - cy));
	if (mp_sd_round_box(farx, fary, bx, by, r) < -0.7072f)
		return (q1x - q0x) * (q1y - q0y);
	return mp_area_rb_rect(q0x - cx, q1x - cx, q0y - cy, q1y - cy, bx, by, r);
}

/* GLSL chain_area: L[i] = (cx, cy, bx, by), R[i] = радиус слоя. */
static float mp_chain_area(float p0x, float p0y, float p1x, float p1y,
	float lox, float loy, float hix, float hiy,
	const float (*L)[4], const float *R, int n) {
	float q0x = fmaxf(p0x, lox), q0y = fmaxf(p0y, loy);
	float q1x = fminf(p1x, hix), q1y = fminf(p1y, hiy);
	float v = 1.0f;
	if (q0x >= q1x || q0y >= q1y) return 0.0f;
	for (int i = 0; i < n; ++i)
		v = fminf(v, mp_area_layer_cover(q0x, q0y, q1x, q1y,
			L[i][0], L[i][1], L[i][2], L[i][3], R[i]));
	return v;
}

/* GLSL clip_compose (§3.3): out[0] - покрытие примитива относительно
 * обрезанной области, out[1] - абсолютная alpha выхода. */
static void mp_clip_compose(float a, float c, float p0x, float p0y,
	float p1x, float p1y, float lox, float loy, float hix, float hiy,
	int role, float bg_alpha, const float (*L)[4], const float *R, int n,
	float out[2]) {
	float m;
	if (n <= 0) {
		out[0] = c;
		out[1] = a * c;
		return;
	}
	m = mp_chain_area(p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y, L, R, n);
	if (m >= 1.0f) {
		out[0] = c;
		out[1] = a * c;
		return;
	}
	if (role == 1) {
		out[0] = m;
		out[1] = a * m;
		return;
	}
	float cc = fminf(c, mp_chain_area(p0x, p0y, p1x, p1y, lox, loy, hix, hiy, L, R, n));
	if (role == 2) {
		float na = (bg_alpha >= 1.0f)
			? a * cc
			: a * cc * (1.0f - bg_alpha) / fmaxf(1.0f - bg_alpha * m, 1e-5f);
		out[0] = cc;
		out[1] = mp_fclampf(na, 0.0f, 1.0f);
		return;
	}
	out[0] = cc;
	out[1] = a * cc;
}

/* --- эталонная таблица parity-кейса: сгенерирована _work/clip_parity_gen.py
 * из composition_model.py (mask_cov, float64). Сетка 16x16 пикселей с шагом
 * 1 px вокруг угла цепи. exact: 1/0 - ожидается бит-точный 1.0f/0.0f (ранний
 * выход дальнего угла у всех слоёв / пустое пересечение с одним из слоёв),
 * -1 - сравнение только по дельте <= MP_EPS (полоса AA). */
#define MP_EPS 3e-5f
typedef struct { float x, y, ref; signed char exact; } mp_ref_point;
static const mp_ref_point mp_cfgA_pts[] = {
	{113.0f, -27.0f, 0, 0},{113.0f, -26.0f, 0, 0},
	{113.0f, -25.0f, 0, 0},{113.0f, -24.0f, 0, 0},
	{113.0f, -23.0f, 0, 0},{113.0f, -22.0f, 0, 0},
	{113.0f, -21.0f, 0, 0},{113.0f, -20.0f, 0.431917669, -1},
	{113.0f, -19.0f, 1, -1},{113.0f, -18.0f, 1, 1},
	{113.0f, -17.0f, 1, 1},{113.0f, -16.0f, 1, 1},
	{113.0f, -15.0f, 1, 1},{113.0f, -14.0f, 1, 1},
	{113.0f, -13.0f, 1, 1},{113.0f, -12.0f, 1, 1},
	{114.0f, -27.0f, 0, 0},{114.0f, -26.0f, 0, 0},
	{114.0f, -25.0f, 0, 0},{114.0f, -24.0f, 0, 0},
	{114.0f, -23.0f, 0, 0},{114.0f, -22.0f, 0, 0},
	{114.0f, -21.0f, 0, 0},{114.0f, -20.0f, 0.240224147, -1},
	{114.0f, -19.0f, 1, -1},{114.0f, -18.0f, 1, 1},
	{114.0f, -17.0f, 1, 1},{114.0f, -16.0f, 1, 1},
	{114.0f, -15.0f, 1, 1},{114.0f, -14.0f, 1, 1},
	{114.0f, -13.0f, 1, 1},{114.0f, -12.0f, 1, 1},
	{115.0f, -27.0f, 0, 0},{115.0f, -26.0f, 0, 0},
	{115.0f, -25.0f, 0, 0},{115.0f, -24.0f, 0, 0},
	{115.0f, -23.0f, 0, 0},{115.0f, -22.0f, 0, 0},
	{115.0f, -21.0f, 0, 0},{115.0f, -20.0f, 0.0143841521, -1},
	{115.0f, -19.0f, 0.895268507, -1},{115.0f, -18.0f, 1, -1},
	{115.0f, -17.0f, 1, 1},{115.0f, -16.0f, 1, 1},
	{115.0f, -15.0f, 1, 1},{115.0f, -14.0f, 1, 1},
	{115.0f, -13.0f, 1, 1},{115.0f, -12.0f, 1, 1},
	{116.0f, -27.0f, 0, 0},{116.0f, -26.0f, 0, 0},
	{116.0f, -25.0f, 0, 0},{116.0f, -24.0f, 0, 0},
	{116.0f, -23.0f, 0, 0},{116.0f, -22.0f, 0, 0},
	{116.0f, -21.0f, 0, 0},{116.0f, -20.0f, 0, 0},
	{116.0f, -19.0f, 0.420167677, -1},{116.0f, -18.0f, 1, -1},
	{116.0f, -17.0f, 1, 1},{116.0f, -16.0f, 1, 1},
	{116.0f, -15.0f, 1, 1},{116.0f, -14.0f, 1, 1},
	{116.0f, -13.0f, 1, 1},{116.0f, -12.0f, 1, 1},
	{117.0f, -27.0f, 0, 0},{117.0f, -26.0f, 0, 0},
	{117.0f, -25.0f, 0, 0},{117.0f, -24.0f, 0, 0},
	{117.0f, -23.0f, 0, 0},{117.0f, -22.0f, 0, 0},
	{117.0f, -21.0f, 0, 0},{117.0f, -20.0f, 0, 0},
	{117.0f, -19.0f, 0.0094442151, -1},{117.0f, -18.0f, 0.724560124, -1},
	{117.0f, -17.0f, 1, -1},{117.0f, -16.0f, 1, 1},
	{117.0f, -15.0f, 1, 1},{117.0f, -14.0f, 1, 1},
	{117.0f, -13.0f, 1, 1},{117.0f, -12.0f, 1, 1},
	{118.0f, -27.0f, 0, 0},{118.0f, -26.0f, 0, 0},
	{118.0f, -25.0f, 0, 0},{118.0f, -24.0f, 0, 0},
	{118.0f, -23.0f, 0, 0},{118.0f, -22.0f, 0, 0},
	{118.0f, -21.0f, 0, 0},{118.0f, -20.0f, 0, 0},
	{118.0f, -19.0f, 0, 0},{118.0f, -18.0f, 0.0487608639, -1},
	{118.0f, -17.0f, 0.724560124, -1},{118.0f, -16.0f, 1, -1},
	{118.0f, -15.0f, 1, -1},{118.0f, -14.0f, 1, 1},
	{118.0f, -13.0f, 1, 1},{118.0f, -12.0f, 1, 1},
	{119.0f, -27.0f, 0, 0},{119.0f, -26.0f, 0, 0},
	{119.0f, -25.0f, 0, 0},{119.0f, -24.0f, 0, 0},
	{119.0f, -23.0f, 0, 0},{119.0f, -22.0f, 0, 0},
	{119.0f, -21.0f, 0, 0},{119.0f, -20.0f, 0, 0},
	{119.0f, -19.0f, 0, 0},{119.0f, -18.0f, 0, 0},
	{119.0f, -17.0f, 0.0094442151, -1},{119.0f, -16.0f, 0.420167677, -1},
	{119.0f, -15.0f, 0.895268507, -1},{119.0f, -14.0f, 1, -1},
	{119.0f, -13.0f, 1, -1},{119.0f, -12.0f, 1, -1},
	{120.0f, -27.0f, 0, 0},{120.0f, -26.0f, 0, 0},
	{120.0f, -25.0f, 0, 0},{120.0f, -24.0f, 0, 0},
	{120.0f, -23.0f, 0, 0},{120.0f, -22.0f, 0, 0},
	{120.0f, -21.0f, 0, 0},{120.0f, -20.0f, 0, 0},
	{120.0f, -19.0f, 0, 0},{120.0f, -18.0f, 0, 0},
	{120.0f, -17.0f, 0, 0},{120.0f, -16.0f, 0, 0},
	{120.0f, -15.0f, 0.0143841521, -1},{120.0f, -14.0f, 0.240224147, -1},
	{120.0f, -13.0f, 0.431917669, -1},{120.0f, -12.0f, 0.497394305, -1},
	{121.0f, -27.0f, 0, 0},{121.0f, -26.0f, 0, 0},
	{121.0f, -25.0f, 0, 0},{121.0f, -24.0f, 0, 0},
	{121.0f, -23.0f, 0, 0},{121.0f, -22.0f, 0, 0},
	{121.0f, -21.0f, 0, 0},{121.0f, -20.0f, 0, 0},
	{121.0f, -19.0f, 0, 0},{121.0f, -18.0f, 0, 0},
	{121.0f, -17.0f, 0, 0},{121.0f, -16.0f, 0, 0},
	{121.0f, -15.0f, 0, 0},{121.0f, -14.0f, 0, 0},
	{121.0f, -13.0f, 0, 0},{121.0f, -12.0f, 0, 0},
	{122.0f, -27.0f, 0, 0},{122.0f, -26.0f, 0, 0},
	{122.0f, -25.0f, 0, 0},{122.0f, -24.0f, 0, 0},
	{122.0f, -23.0f, 0, 0},{122.0f, -22.0f, 0, 0},
	{122.0f, -21.0f, 0, 0},{122.0f, -20.0f, 0, 0},
	{122.0f, -19.0f, 0, 0},{122.0f, -18.0f, 0, 0},
	{122.0f, -17.0f, 0, 0},{122.0f, -16.0f, 0, 0},
	{122.0f, -15.0f, 0, 0},{122.0f, -14.0f, 0, 0},
	{122.0f, -13.0f, 0, 0},{122.0f, -12.0f, 0, 0},
	{123.0f, -27.0f, 0, 0},{123.0f, -26.0f, 0, 0},
	{123.0f, -25.0f, 0, 0},{123.0f, -24.0f, 0, 0},
	{123.0f, -23.0f, 0, 0},{123.0f, -22.0f, 0, 0},
	{123.0f, -21.0f, 0, 0},{123.0f, -20.0f, 0, 0},
	{123.0f, -19.0f, 0, 0},{123.0f, -18.0f, 0, 0},
	{123.0f, -17.0f, 0, 0},{123.0f, -16.0f, 0, 0},
	{123.0f, -15.0f, 0, 0},{123.0f, -14.0f, 0, 0},
	{123.0f, -13.0f, 0, 0},{123.0f, -12.0f, 0, 0},
	{124.0f, -27.0f, 0, 0},{124.0f, -26.0f, 0, 0},
	{124.0f, -25.0f, 0, 0},{124.0f, -24.0f, 0, 0},
	{124.0f, -23.0f, 0, 0},{124.0f, -22.0f, 0, 0},
	{124.0f, -21.0f, 0, 0},{124.0f, -20.0f, 0, 0},
	{124.0f, -19.0f, 0, 0},{124.0f, -18.0f, 0, 0},
	{124.0f, -17.0f, 0, 0},{124.0f, -16.0f, 0, 0},
	{124.0f, -15.0f, 0, 0},{124.0f, -14.0f, 0, 0},
	{124.0f, -13.0f, 0, 0},{124.0f, -12.0f, 0, 0},
	{125.0f, -27.0f, 0, 0},{125.0f, -26.0f, 0, 0},
	{125.0f, -25.0f, 0, 0},{125.0f, -24.0f, 0, 0},
	{125.0f, -23.0f, 0, 0},{125.0f, -22.0f, 0, 0},
	{125.0f, -21.0f, 0, 0},{125.0f, -20.0f, 0, 0},
	{125.0f, -19.0f, 0, 0},{125.0f, -18.0f, 0, 0},
	{125.0f, -17.0f, 0, 0},{125.0f, -16.0f, 0, 0},
	{125.0f, -15.0f, 0, 0},{125.0f, -14.0f, 0, 0},
	{125.0f, -13.0f, 0, 0},{125.0f, -12.0f, 0, 0},
	{126.0f, -27.0f, 0, 0},{126.0f, -26.0f, 0, 0},
	{126.0f, -25.0f, 0, 0},{126.0f, -24.0f, 0, 0},
	{126.0f, -23.0f, 0, 0},{126.0f, -22.0f, 0, 0},
	{126.0f, -21.0f, 0, 0},{126.0f, -20.0f, 0, 0},
	{126.0f, -19.0f, 0, 0},{126.0f, -18.0f, 0, 0},
	{126.0f, -17.0f, 0, 0},{126.0f, -16.0f, 0, 0},
	{126.0f, -15.0f, 0, 0},{126.0f, -14.0f, 0, 0},
	{126.0f, -13.0f, 0, 0},{126.0f, -12.0f, 0, 0},
	{127.0f, -27.0f, 0, 0},{127.0f, -26.0f, 0, 0},
	{127.0f, -25.0f, 0, 0},{127.0f, -24.0f, 0, 0},
	{127.0f, -23.0f, 0, 0},{127.0f, -22.0f, 0, 0},
	{127.0f, -21.0f, 0, 0},{127.0f, -20.0f, 0, 0},
	{127.0f, -19.0f, 0, 0},{127.0f, -18.0f, 0, 0},
	{127.0f, -17.0f, 0, 0},{127.0f, -16.0f, 0, 0},
	{127.0f, -15.0f, 0, 0},{127.0f, -14.0f, 0, 0},
	{127.0f, -13.0f, 0, 0},{127.0f, -12.0f, 0, 0},
	{128.0f, -27.0f, 0, 0},{128.0f, -26.0f, 0, 0},
	{128.0f, -25.0f, 0, 0},{128.0f, -24.0f, 0, 0},
	{128.0f, -23.0f, 0, 0},{128.0f, -22.0f, 0, 0},
	{128.0f, -21.0f, 0, 0},{128.0f, -20.0f, 0, 0},
	{128.0f, -19.0f, 0, 0},{128.0f, -18.0f, 0, 0},
	{128.0f, -17.0f, 0, 0},{128.0f, -16.0f, 0, 0},
	{128.0f, -15.0f, 0, 0},{128.0f, -14.0f, 0, 0},
	{128.0f, -13.0f, 0, 0},{128.0f, -12.0f, 0, 0},
};
static const float mp_cfgA_L[1][4] = {
	{0.0f, 0.0f, 120.0f, 20.0f},
};
static const float mp_cfgA_R[1] = {
	8.0f
};
static const mp_ref_point mp_cfgB_pts[] = {
	{114.0f, -19.0f, 0, 0},{114.0f, -18.0f, 0, 0},
	{114.0f, -17.0f, 0, 0},{114.0f, -16.0f, 0, 0},
	{114.0f, -15.0f, 0, 0},{114.0f, -14.0f, 0, 0},
	{114.0f, -13.0f, 0, 0},{114.0f, -12.0f, 0.5, -1},
	{114.0f, -11.0f, 1, -1},{114.0f, -10.0f, 1, 1},
	{114.0f, -9.0f, 1, 1},{114.0f, -8.0f, 1, 1},
	{114.0f, -7.0f, 1, 1},{114.0f, -6.0f, 1, 1},
	{114.0f, -5.0f, 1, 1},{114.0f, -4.0f, 1, 1},
	{115.0f, -19.0f, 0, 0},{115.0f, -18.0f, 0, 0},
	{115.0f, -17.0f, 0, 0},{115.0f, -16.0f, 0, 0},
	{115.0f, -15.0f, 0, 0},{115.0f, -14.0f, 0, 0},
	{115.0f, -13.0f, 0, 0},{115.0f, -12.0f, 0.5, -1},
	{115.0f, -11.0f, 1, -1},{115.0f, -10.0f, 1, 1},
	{115.0f, -9.0f, 1, 1},{115.0f, -8.0f, 1, 1},
	{115.0f, -7.0f, 1, 1},{115.0f, -6.0f, 1, 1},
	{115.0f, -5.0f, 1, 1},{115.0f, -4.0f, 1, 1},
	{116.0f, -19.0f, 0, 0},{116.0f, -18.0f, 0, 0},
	{116.0f, -17.0f, 0, 0},{116.0f, -16.0f, 0, 0},
	{116.0f, -15.0f, 0, 0},{116.0f, -14.0f, 0, 0},
	{116.0f, -13.0f, 0, 0},{116.0f, -12.0f, 0.496524152, -1},
	{116.0f, -11.0f, 1, -1},{116.0f, -10.0f, 1, 1},
	{116.0f, -9.0f, 1, 1},{116.0f, -8.0f, 1, 1},
	{116.0f, -7.0f, 1, 1},{116.0f, -6.0f, 1, 1},
	{116.0f, -5.0f, 1, 1},{116.0f, -4.0f, 1, 1},
	{117.0f, -19.0f, 0, 0},{117.0f, -18.0f, 0, 0},
	{117.0f, -17.0f, 0, 0},{117.0f, -16.0f, 0, 0},
	{117.0f, -15.0f, 0, 0},{117.0f, -14.0f, 0, 0},
	{117.0f, -13.0f, 0, 0},{117.0f, -12.0f, 0.408826705, -1},
	{117.0f, -11.0f, 1, -1},{117.0f, -10.0f, 1, 1},
	{117.0f, -9.0f, 1, 1},{117.0f, -8.0f, 1, 1},
	{117.0f, -7.0f, 1, 1},{117.0f, -6.0f, 1, 1},
	{117.0f, -5.0f, 1, 1},{117.0f, -4.0f, 1, 1},
	{118.0f, -19.0f, 0, 0},{118.0f, -18.0f, 0, 0},
	{118.0f, -17.0f, 0, 0},{118.0f, -16.0f, 0, 0},
	{118.0f, -15.0f, 0, 0},{118.0f, -14.0f, 0, 0},
	{118.0f, -13.0f, 0, 0},{118.0f, -12.0f, 0.15086232, -1},
	{118.0f, -11.0f, 0.997689658, -1},{118.0f, -10.0f, 1, 1},
	{118.0f, -9.0f, 1, 1},{118.0f, -8.0f, 1, 1},
	{118.0f, -7.0f, 1, 1},{118.0f, -6.0f, 1, 1},
	{118.0f, -5.0f, 1, 1},{118.0f, -4.0f, 1, 1},
	{119.0f, -19.0f, 0, 0},{119.0f, -18.0f, 0, 0},
	{119.0f, -17.0f, 0, 0},{119.0f, -16.0f, 0, 0},
	{119.0f, -15.0f, 0, 0},{119.0f, -14.0f, 0, 0},
	{119.0f, -13.0f, 0, 0},{119.0f, -12.0f, 0, -1},
	{119.0f, -11.0f, 0.685420754, -1},{119.0f, -10.0f, 1, -1},
	{119.0f, -9.0f, 1, -1},{119.0f, -8.0f, 1, -1},
	{119.0f, -7.0f, 1, -1},{119.0f, -6.0f, 1, -1},
	{119.0f, -5.0f, 1, -1},{119.0f, -4.0f, 1, -1},
	{120.0f, -19.0f, 0, 0},{120.0f, -18.0f, 0, 0},
	{120.0f, -17.0f, 0, 0},{120.0f, -16.0f, 0, 0},
	{120.0f, -15.0f, 0, 0},{120.0f, -14.0f, 0, 0},
	{120.0f, -13.0f, 0, 0},{120.0f, -12.0f, 0, 0},
	{120.0f, -11.0f, 0.0904821967, -1},{120.0f, -10.0f, 0.5, -1},
	{120.0f, -9.0f, 0.5, -1},{120.0f, -8.0f, 0.5, -1},
	{120.0f, -7.0f, 0.5, -1},{120.0f, -6.0f, 0.5, -1},
	{120.0f, -5.0f, 0.5, -1},{120.0f, -4.0f, 0.5, -1},
	{121.0f, -19.0f, 0, 0},{121.0f, -18.0f, 0, 0},
	{121.0f, -17.0f, 0, 0},{121.0f, -16.0f, 0, 0},
	{121.0f, -15.0f, 0, 0},{121.0f, -14.0f, 0, 0},
	{121.0f, -13.0f, 0, 0},{121.0f, -12.0f, 0, 0},
	{121.0f, -11.0f, 0, 0},{121.0f, -10.0f, 0, 0},
	{121.0f, -9.0f, 0, 0},{121.0f, -8.0f, 0, 0},
	{121.0f, -7.0f, 0, 0},{121.0f, -6.0f, 0, 0},
	{121.0f, -5.0f, 0, 0},{121.0f, -4.0f, 0, 0},
	{122.0f, -19.0f, 0, 0},{122.0f, -18.0f, 0, 0},
	{122.0f, -17.0f, 0, 0},{122.0f, -16.0f, 0, 0},
	{122.0f, -15.0f, 0, 0},{122.0f, -14.0f, 0, 0},
	{122.0f, -13.0f, 0, 0},{122.0f, -12.0f, 0, 0},
	{122.0f, -11.0f, 0, 0},{122.0f, -10.0f, 0, 0},
	{122.0f, -9.0f, 0, 0},{122.0f, -8.0f, 0, 0},
	{122.0f, -7.0f, 0, 0},{122.0f, -6.0f, 0, 0},
	{122.0f, -5.0f, 0, 0},{122.0f, -4.0f, 0, 0},
	{123.0f, -19.0f, 0, 0},{123.0f, -18.0f, 0, 0},
	{123.0f, -17.0f, 0, 0},{123.0f, -16.0f, 0, 0},
	{123.0f, -15.0f, 0, 0},{123.0f, -14.0f, 0, 0},
	{123.0f, -13.0f, 0, 0},{123.0f, -12.0f, 0, 0},
	{123.0f, -11.0f, 0, 0},{123.0f, -10.0f, 0, 0},
	{123.0f, -9.0f, 0, 0},{123.0f, -8.0f, 0, 0},
	{123.0f, -7.0f, 0, 0},{123.0f, -6.0f, 0, 0},
	{123.0f, -5.0f, 0, 0},{123.0f, -4.0f, 0, 0},
	{124.0f, -19.0f, 0, 0},{124.0f, -18.0f, 0, 0},
	{124.0f, -17.0f, 0, 0},{124.0f, -16.0f, 0, 0},
	{124.0f, -15.0f, 0, 0},{124.0f, -14.0f, 0, 0},
	{124.0f, -13.0f, 0, 0},{124.0f, -12.0f, 0, 0},
	{124.0f, -11.0f, 0, 0},{124.0f, -10.0f, 0, 0},
	{124.0f, -9.0f, 0, 0},{124.0f, -8.0f, 0, 0},
	{124.0f, -7.0f, 0, 0},{124.0f, -6.0f, 0, 0},
	{124.0f, -5.0f, 0, 0},{124.0f, -4.0f, 0, 0},
	{125.0f, -19.0f, 0, 0},{125.0f, -18.0f, 0, 0},
	{125.0f, -17.0f, 0, 0},{125.0f, -16.0f, 0, 0},
	{125.0f, -15.0f, 0, 0},{125.0f, -14.0f, 0, 0},
	{125.0f, -13.0f, 0, 0},{125.0f, -12.0f, 0, 0},
	{125.0f, -11.0f, 0, 0},{125.0f, -10.0f, 0, 0},
	{125.0f, -9.0f, 0, 0},{125.0f, -8.0f, 0, 0},
	{125.0f, -7.0f, 0, 0},{125.0f, -6.0f, 0, 0},
	{125.0f, -5.0f, 0, 0},{125.0f, -4.0f, 0, 0},
	{126.0f, -19.0f, 0, 0},{126.0f, -18.0f, 0, 0},
	{126.0f, -17.0f, 0, 0},{126.0f, -16.0f, 0, 0},
	{126.0f, -15.0f, 0, 0},{126.0f, -14.0f, 0, 0},
	{126.0f, -13.0f, 0, 0},{126.0f, -12.0f, 0, 0},
	{126.0f, -11.0f, 0, 0},{126.0f, -10.0f, 0, 0},
	{126.0f, -9.0f, 0, 0},{126.0f, -8.0f, 0, 0},
	{126.0f, -7.0f, 0, 0},{126.0f, -6.0f, 0, 0},
	{126.0f, -5.0f, 0, 0},{126.0f, -4.0f, 0, 0},
	{127.0f, -19.0f, 0, 0},{127.0f, -18.0f, 0, 0},
	{127.0f, -17.0f, 0, 0},{127.0f, -16.0f, 0, 0},
	{127.0f, -15.0f, 0, 0},{127.0f, -14.0f, 0, 0},
	{127.0f, -13.0f, 0, 0},{127.0f, -12.0f, 0, 0},
	{127.0f, -11.0f, 0, 0},{127.0f, -10.0f, 0, 0},
	{127.0f, -9.0f, 0, 0},{127.0f, -8.0f, 0, 0},
	{127.0f, -7.0f, 0, 0},{127.0f, -6.0f, 0, 0},
	{127.0f, -5.0f, 0, 0},{127.0f, -4.0f, 0, 0},
	{128.0f, -19.0f, 0, 0},{128.0f, -18.0f, 0, 0},
	{128.0f, -17.0f, 0, 0},{128.0f, -16.0f, 0, 0},
	{128.0f, -15.0f, 0, 0},{128.0f, -14.0f, 0, 0},
	{128.0f, -13.0f, 0, 0},{128.0f, -12.0f, 0, 0},
	{128.0f, -11.0f, 0, 0},{128.0f, -10.0f, 0, 0},
	{128.0f, -9.0f, 0, 0},{128.0f, -8.0f, 0, 0},
	{128.0f, -7.0f, 0, 0},{128.0f, -6.0f, 0, 0},
	{128.0f, -5.0f, 0, 0},{128.0f, -4.0f, 0, 0},
	{129.0f, -19.0f, 0, 0},{129.0f, -18.0f, 0, 0},
	{129.0f, -17.0f, 0, 0},{129.0f, -16.0f, 0, 0},
	{129.0f, -15.0f, 0, 0},{129.0f, -14.0f, 0, 0},
	{129.0f, -13.0f, 0, 0},{129.0f, -12.0f, 0, 0},
	{129.0f, -11.0f, 0, 0},{129.0f, -10.0f, 0, 0},
	{129.0f, -9.0f, 0, 0},{129.0f, -8.0f, 0, 0},
	{129.0f, -7.0f, 0, 0},{129.0f, -6.0f, 0, 0},
	{129.0f, -5.0f, 0, 0},{129.0f, -4.0f, 0, 0},
};
static const float mp_cfgB_L[2][4] = {
	{0.0f, 0.0f, 120.0f, 20.0f},
	{112.0f, -4.0f, 10.0f, 8.0f},
};
static const float mp_cfgB_R[2] = {
	8.0f, 6.0f
};
static const mp_ref_point mp_cfgC_pts[] = {
	{82.0f, 0.0f, 1, 1},{82.0f, 1.0f, 1, 1},
	{82.0f, 2.0f, 1, 1},{82.0f, 3.0f, 1, 1},
	{82.0f, 4.0f, 1, 1},{82.0f, 5.0f, 1, 1},
	{82.0f, 6.0f, 1, 1},{82.0f, 7.0f, 1, -1},
	{82.0f, 8.0f, 0.5, -1},{82.0f, 9.0f, 0, 0},
	{82.0f, 10.0f, 0, 0},{82.0f, 11.0f, 0, 0},
	{82.0f, 12.0f, 0, 0},{82.0f, 13.0f, 0, 0},
	{82.0f, 14.0f, 0, 0},{82.0f, 15.0f, 0, 0},
	{83.0f, 0.0f, 1, 1},{83.0f, 1.0f, 1, 1},
	{83.0f, 2.0f, 1, 1},{83.0f, 3.0f, 1, 1},
	{83.0f, 4.0f, 1, 1},{83.0f, 5.0f, 1, 1},
	{83.0f, 6.0f, 1, 1},{83.0f, 7.0f, 1, -1},
	{83.0f, 8.0f, 0.5, -1},{83.0f, 9.0f, 0, 0},
	{83.0f, 10.0f, 0, 0},{83.0f, 11.0f, 0, 0},
	{83.0f, 12.0f, 0, 0},{83.0f, 13.0f, 0, 0},
	{83.0f, 14.0f, 0, 0},{83.0f, 15.0f, 0, 0},
	{84.0f, 0.0f, 1, 1},{84.0f, 1.0f, 1, 1},
	{84.0f, 2.0f, 1, 1},{84.0f, 3.0f, 1, 1},
	{84.0f, 4.0f, 1, 1},{84.0f, 5.0f, 1, 1},
	{84.0f, 6.0f, 1, 1},{84.0f, 7.0f, 1, -1},
	{84.0f, 8.0f, 0.5, -1},{84.0f, 9.0f, 0, 0},
	{84.0f, 10.0f, 0, 0},{84.0f, 11.0f, 0, 0},
	{84.0f, 12.0f, 0, 0},{84.0f, 13.0f, 0, 0},
	{84.0f, 14.0f, 0, 0},{84.0f, 15.0f, 0, 0},
	{85.0f, 0.0f, 1, 1},{85.0f, 1.0f, 1, 1},
	{85.0f, 2.0f, 1, 1},{85.0f, 3.0f, 1, 1},
	{85.0f, 4.0f, 1, 1},{85.0f, 5.0f, 1, 1},
	{85.0f, 6.0f, 1, 1},{85.0f, 7.0f, 1, -1},
	{85.0f, 8.0f, 0.5, -1},{85.0f, 9.0f, 0, 0},
	{85.0f, 10.0f, 0, 0},{85.0f, 11.0f, 0, 0},
	{85.0f, 12.0f, 0, 0},{85.0f, 13.0f, 0, 0},
	{85.0f, 14.0f, 0, 0},{85.0f, 15.0f, 0, 0},
	{86.0f, 0.0f, 1, 1},{86.0f, 1.0f, 1, 1},
	{86.0f, 2.0f, 1, 1},{86.0f, 3.0f, 1, 1},
	{86.0f, 4.0f, 1, 1},{86.0f, 5.0f, 1, 1},
	{86.0f, 6.0f, 1, 1},{86.0f, 7.0f, 1, -1},
	{86.0f, 8.0f, 0.494779391, -1},{86.0f, 9.0f, 0, 0},
	{86.0f, 10.0f, 0, 0},{86.0f, 11.0f, 0, 0},
	{86.0f, 12.0f, 0, 0},{86.0f, 13.0f, 0, 0},
	{86.0f, 14.0f, 0, 0},{86.0f, 15.0f, 0, 0},
	{87.0f, 0.0f, 1, 1},{87.0f, 1.0f, 1, 1},
	{87.0f, 2.0f, 1, 1},{87.0f, 3.0f, 1, 1},
	{87.0f, 4.0f, 1, 1},{87.0f, 5.0f, 1, 1},
	{87.0f, 6.0f, 1, 1},{87.0f, 7.0f, 1, -1},
	{87.0f, 8.0f, 0.361469238, -1},{87.0f, 9.0f, 0, 0},
	{87.0f, 10.0f, 0, 0},{87.0f, 11.0f, 0, 0},
	{87.0f, 12.0f, 0, 0},{87.0f, 13.0f, 0, 0},
	{87.0f, 14.0f, 0, 0},{87.0f, 15.0f, 0, 0},
	{88.0f, 0.0f, 1, 1},{88.0f, 1.0f, 1, 1},
	{88.0f, 2.0f, 1, 1},{88.0f, 3.0f, 1, 1},
	{88.0f, 4.0f, 1, 1},{88.0f, 5.0f, 1, 1},
	{88.0f, 6.0f, 1, -1},{88.0f, 7.0f, 0.900152358, -1},
	{88.0f, 8.0f, 0.0477750257, -1},{88.0f, 9.0f, 0, 0},
	{88.0f, 10.0f, 0, 0},{88.0f, 11.0f, 0, 0},
	{88.0f, 12.0f, 0, 0},{88.0f, 13.0f, 0, 0},
	{88.0f, 14.0f, 0, 0},{88.0f, 15.0f, 0, 0},
	{89.0f, 0.0f, 1, -1},{89.0f, 1.0f, 1, -1},
	{89.0f, 2.0f, 1, -1},{89.0f, 3.0f, 1, -1},
	{89.0f, 4.0f, 1, -1},{89.0f, 5.0f, 1, -1},
	{89.0f, 6.0f, 0.900152358, -1},{89.0f, 7.0f, 0.208018589, -1},
	{89.0f, 8.0f, 0, 0},{89.0f, 9.0f, 0, 0},
	{89.0f, 10.0f, 0, 0},{89.0f, 11.0f, 0, 0},
	{89.0f, 12.0f, 0, 0},{89.0f, 13.0f, 0, 0},
	{89.0f, 14.0f, 0, 0},{89.0f, 15.0f, 0, 0},
	{90.0f, 0.0f, 0.5, -1},{90.0f, 1.0f, 0.5, -1},
	{90.0f, 2.0f, 0.5, -1},{90.0f, 3.0f, 0.5, -1},
	{90.0f, 4.0f, 0.494779391, -1},{90.0f, 5.0f, 0.361469238, -1},
	{90.0f, 6.0f, 0.0477750257, -1},{90.0f, 7.0f, 0, 0},
	{90.0f, 8.0f, 0, 0},{90.0f, 9.0f, 0, 0},
	{90.0f, 10.0f, 0, 0},{90.0f, 11.0f, 0, 0},
	{90.0f, 12.0f, 0, 0},{90.0f, 13.0f, 0, 0},
	{90.0f, 14.0f, 0, 0},{90.0f, 15.0f, 0, 0},
	{91.0f, 0.0f, 0, 0},{91.0f, 1.0f, 0, 0},
	{91.0f, 2.0f, 0, 0},{91.0f, 3.0f, 0, 0},
	{91.0f, 4.0f, 0, 0},{91.0f, 5.0f, 0, 0},
	{91.0f, 6.0f, 0, 0},{91.0f, 7.0f, 0, 0},
	{91.0f, 8.0f, 0, 0},{91.0f, 9.0f, 0, 0},
	{91.0f, 10.0f, 0, 0},{91.0f, 11.0f, 0, 0},
	{91.0f, 12.0f, 0, 0},{91.0f, 13.0f, 0, 0},
	{91.0f, 14.0f, 0, 0},{91.0f, 15.0f, 0, 0},
	{92.0f, 0.0f, 0, 0},{92.0f, 1.0f, 0, 0},
	{92.0f, 2.0f, 0, 0},{92.0f, 3.0f, 0, 0},
	{92.0f, 4.0f, 0, 0},{92.0f, 5.0f, 0, 0},
	{92.0f, 6.0f, 0, 0},{92.0f, 7.0f, 0, 0},
	{92.0f, 8.0f, 0, 0},{92.0f, 9.0f, 0, 0},
	{92.0f, 10.0f, 0, 0},{92.0f, 11.0f, 0, 0},
	{92.0f, 12.0f, 0, 0},{92.0f, 13.0f, 0, 0},
	{92.0f, 14.0f, 0, 0},{92.0f, 15.0f, 0, 0},
	{93.0f, 0.0f, 0, 0},{93.0f, 1.0f, 0, 0},
	{93.0f, 2.0f, 0, 0},{93.0f, 3.0f, 0, 0},
	{93.0f, 4.0f, 0, 0},{93.0f, 5.0f, 0, 0},
	{93.0f, 6.0f, 0, 0},{93.0f, 7.0f, 0, 0},
	{93.0f, 8.0f, 0, 0},{93.0f, 9.0f, 0, 0},
	{93.0f, 10.0f, 0, 0},{93.0f, 11.0f, 0, 0},
	{93.0f, 12.0f, 0, 0},{93.0f, 13.0f, 0, 0},
	{93.0f, 14.0f, 0, 0},{93.0f, 15.0f, 0, 0},
	{94.0f, 0.0f, 0, 0},{94.0f, 1.0f, 0, 0},
	{94.0f, 2.0f, 0, 0},{94.0f, 3.0f, 0, 0},
	{94.0f, 4.0f, 0, 0},{94.0f, 5.0f, 0, 0},
	{94.0f, 6.0f, 0, 0},{94.0f, 7.0f, 0, 0},
	{94.0f, 8.0f, 0, 0},{94.0f, 9.0f, 0, 0},
	{94.0f, 10.0f, 0, 0},{94.0f, 11.0f, 0, 0},
	{94.0f, 12.0f, 0, 0},{94.0f, 13.0f, 0, 0},
	{94.0f, 14.0f, 0, 0},{94.0f, 15.0f, 0, 0},
	{95.0f, 0.0f, 0, 0},{95.0f, 1.0f, 0, 0},
	{95.0f, 2.0f, 0, 0},{95.0f, 3.0f, 0, 0},
	{95.0f, 4.0f, 0, 0},{95.0f, 5.0f, 0, 0},
	{95.0f, 6.0f, 0, 0},{95.0f, 7.0f, 0, 0},
	{95.0f, 8.0f, 0, 0},{95.0f, 9.0f, 0, 0},
	{95.0f, 10.0f, 0, 0},{95.0f, 11.0f, 0, 0},
	{95.0f, 12.0f, 0, 0},{95.0f, 13.0f, 0, 0},
	{95.0f, 14.0f, 0, 0},{95.0f, 15.0f, 0, 0},
	{96.0f, 0.0f, 0, 0},{96.0f, 1.0f, 0, 0},
	{96.0f, 2.0f, 0, 0},{96.0f, 3.0f, 0, 0},
	{96.0f, 4.0f, 0, 0},{96.0f, 5.0f, 0, 0},
	{96.0f, 6.0f, 0, 0},{96.0f, 7.0f, 0, 0},
	{96.0f, 8.0f, 0, 0},{96.0f, 9.0f, 0, 0},
	{96.0f, 10.0f, 0, 0},{96.0f, 11.0f, 0, 0},
	{96.0f, 12.0f, 0, 0},{96.0f, 13.0f, 0, 0},
	{96.0f, 14.0f, 0, 0},{96.0f, 15.0f, 0, 0},
	{97.0f, 0.0f, 0, 0},{97.0f, 1.0f, 0, 0},
	{97.0f, 2.0f, 0, 0},{97.0f, 3.0f, 0, 0},
	{97.0f, 4.0f, 0, 0},{97.0f, 5.0f, 0, 0},
	{97.0f, 6.0f, 0, 0},{97.0f, 7.0f, 0, 0},
	{97.0f, 8.0f, 0, 0},{97.0f, 9.0f, 0, 0},
	{97.0f, 10.0f, 0, 0},{97.0f, 11.0f, 0, 0},
	{97.0f, 12.0f, 0, 0},{97.0f, 13.0f, 0, 0},
	{97.0f, 14.0f, 0, 0},{97.0f, 15.0f, 0, 0},
};
static const float mp_cfgC_L[4][4] = {
	{0.0f, 0.0f, 120.0f, 20.0f},
	{0.0f, 0.0f, 110.0f, 16.0f},
	{0.0f, 0.0f, 100.0f, 12.0f},
	{0.0f, 0.0f, 90.0f, 8.0f},
};
static const float mp_cfgC_R[4] = {
	8.0f, 6.0f, 5.0f, 4.0f
};
static const struct {
	const char *name;
	const mp_ref_point *pts;
	int npts;
	const float (*L)[4];
	const float *R;
	int n;
} mp_table[] = {
	{"cfgA", mp_cfgA_pts, 256, mp_cfgA_L, mp_cfgA_R, 1},
	{"cfgB", mp_cfgB_pts, 256, mp_cfgB_L, mp_cfgB_R, 2},
	{"cfgC", mp_cfgC_pts, 256, mp_cfgC_L, mp_cfgC_R, 4},
};

static int model_parity_cases(void) {
	int fails = 0;

	/* chain_area против эталона модели на всех трёх конфигурациях цепи */
	for (unsigned t = 0; t < sizeof(mp_table) / sizeof(mp_table[0]); ++t) {
		const mp_ref_point *pts = mp_table[t].pts;
		for (int k = 0; k < mp_table[t].npts; ++k) {
			float qx = pts[k].x, qy = pts[k].y;
			float v = mp_chain_area(qx - 0.5f, qy - 0.5f, qx + 0.5f, qy + 0.5f,
				qx - 0.5f, qy - 0.5f, qx + 0.5f, qy + 0.5f,
				mp_table[t].L, mp_table[t].R, mp_table[t].n);
			if (pts[k].exact == 1 && v != 1.0f) {
				printf("b05 parity %s (%g,%g): expected exact 1.0f, got %.9g\n",
					mp_table[t].name, qx, qy, v);
				fails++;
				continue;
			}
			if (pts[k].exact == 0 && v != 0.0f) {
				printf("b05 parity %s (%g,%g): expected exact 0.0f, got %.9g\n",
					mp_table[t].name, qx, qy, v);
				fails++;
				continue;
			}
			if (fabsf(v - pts[k].ref) > MP_EPS) {
				printf("b05 parity %s (%g,%g): ref %.9g vs %.9g\n",
					mp_table[t].name, qx, qy, pts[k].ref, v);
				fails++;
			}
		}
	}

	/* Композиция ролей §3.3 на сетке cfgA с прямоугольным примитивом
	 * (кнопка C1 вплотную к правому краю контейнера); main-программа:
	 * lo = hi = пиксель. */
	const float (*AL)[4] = mp_cfgA_L;
	const float *AR = mp_cfgA_R;
	for (int k = 0; k < 256; ++k) {
		float qx = mp_cfgA_pts[k].x, qy = mp_cfgA_pts[k].y;
		float p0x = qx - 0.5f, p0y = qy - 0.5f, p1x = qx + 0.5f, p1y = qy + 0.5f;
		float c = mp_rect_rect(p0x, p1x, p0y, p1y,
			97.0f - 23.0f, -20.0f, 97.0f + 23.0f, 20.0f);
		float m = mp_chain_area(p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y, AL, AR, 1);
		float o1[2], o2[2], o0[2], ob[2];

		/* роль base: покрытие = площадь цепи, alpha = a*m (бит-точно) */
		mp_clip_compose(1.0f, c, p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y,
			1, 1.0f, AL, AR, 1, o1);
		if (o1[0] != m || o1[1] != m) {
			printf("b05 parity role=base (%g,%g): (%.9g,%.9g) vs m=%.9g\n",
				qx, qy, o1[0], o1[1], m);
			fails++;
		}
		/* роль clip, непрозрачная база: interior - бит-точный (c, a*c),
		 * полоса - alpha = a*cc (over с обрезанным покрытием, ранее
		 * нарисованный dst сохраняет вклад) с клампом [0,1] */
		mp_clip_compose(1.0f, c, p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y,
			2, 1.0f, AL, AR, 1, o2);
		if (m >= 1.0f) {
			if (o2[0] != c || o2[1] != c) {
				printf("b05 parity role=clip interior (%g,%g)\n", qx, qy);
				fails++;
			}
		} else {
			float cc = fminf(c, m);
			float na = mp_fclampf(cc, 0.0f, 1.0f);
			if (o2[0] != cc || o2[1] != na) {
				printf("b05 parity role=clip (%g,%g): (%.9g,%.9g)\n", qx, qy, o2[0], o2[1]);
				fails++;
			}
		}
		/* роль none: обычный over уже обрезанной площади (бит-точно) */
		mp_clip_compose(1.0f, c, p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y,
			0, 1.0f, AL, AR, 1, o0);
		{
			float cc = (m >= 1.0f) ? c : fminf(c, m);
			if (o0[0] != cc || o0[1] != cc) {
				printf("b05 parity role=none (%g,%g)\n", qx, qy);
				fails++;
			}
		}
		/* роль clip, полупрозрачная база (a = bg = 0.6): модель norm_bgfix
		 * A = a*cc*(1-bg)/(1-bg*m); на этом домене 1 - bg*m >= 0.4, т.е.
		 * floor 1e-5 знаменателя не участвует и формулы совпадают
		 * (float32 против float64 - дельта <= 1e-5). */
		mp_clip_compose(0.6f, c, p0x, p0y, p1x, p1y, p0x, p0y, p1x, p1y,
			2, 0.6f, AL, AR, 1, ob);
		if (m >= 1.0f) {
			if (ob[1] != 0.6f * c) {
				printf("b05 parity bgfix interior (%g,%g)\n", qx, qy);
				fails++;
			}
		} else {
			double A = 0.6 * ob[0] * 0.4 / (1.0 - 0.6 * m);
			if (fabs(ob[1] - A) > 1e-5) {
				printf("b05 parity bgfix (%g,%g): %.9g vs %.9g\n", qx, qy, ob[1], A);
				fails++;
			}
		}
	}

	if (fails)
		printf("b05 parity: %d failures\n", fails);
	else
		printf("b05 parity: ok (768 chain points, 256x4 compose points)\n");
	return fails;
}

int main(void) {
	int fails = 0;

	fixture();

	/* 1) первый add_clip создаёт команду; повторный с тем же клипом - нет */
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	draw_quad();
	unsigned quad_elems = cmd_at(0)->elem_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	draw_quad();
	fails += expect("same-clip-no-new-command", list.cmd_count == 1);
	fails += expect("same-clip-geometry-accumulates", cmd_at(0)->elem_count == 2 * quad_elems);
	fails += expect("same-clip-attribution", cmd_at(0)->clip_rect.x == 0 && cmd_at(0)->clip_rect.w == 100);

	/* 2) смена клипа на непустой команде пушит; переход на ПУСТОЙ -
	 * перенимает клип без новой команды */
	unsigned nonempty_cmds = list.cmd_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 50, 50));
	fails += expect("clip-change-pushes-command", list.cmd_count == nonempty_cmds + 1);
	nk_draw_list_add_clip(&list, nk_rect(50, 0, 50, 50)); /* команда ещё пуста */
	fails += expect("empty-adopt-no-new-command", list.cmd_count == nonempty_cmds + 1);
	fails += expect("empty-adopt-clip-updated",
		cmd_at(0)->clip_rect.x == 50 && cmd_at(0)->clip_rect.w == 50);
	draw_quad();
	/* геометрия после принятия клипа - в той же команде с новым клипом */
	fails += expect("geometry-after-adopt-same-command", list.cmd_count == nonempty_cmds + 1);
	fails += expect("geometry-after-adopt-attribution", cmd_at(0)->elem_count == quad_elems);

	/* 3) геометрия расходится по командам согласно истории переходов */
	unsigned before = list.cmd_count;
	unsigned prev_elems = cmd_at(0)->elem_count;
	nk_draw_list_add_clip(&list, nk_rect(25, 25, 25, 25));
	fails += expect("clip-change-pushes-command-2", list.cmd_count == before + 1);
	draw_quad();
	fails += expect("clip-change-geometry-in-new-command",
		cmd_at(0)->elem_count == quad_elems && cmd_at(1)->elem_count == prev_elems);

	/* 4) attribution: клипы команд соответствуют истории переходов */
	fails += expect("attribution-last", cmd_at(0)->clip_rect.x == 25 && cmd_at(0)->clip_rect.y == 25);
	fails += expect("attribution-mid", cmd_at(1)->clip_rect.x == 50);

	/* 4) смена текстуры создаёт переход на непустой команде */
	unsigned cmds_before_tex = list.cmd_count;
	struct nk_image img;
	memset(&img, 0, sizeof(img));
	img.handle = nk_handle_id(42);
	img.w = 10;
	img.h = 10;
	nk_draw_list_add_image(&list, img, nk_rect(0, 0, 10, 10), nk_rgb(255, 255, 255));
	fails += expect("texture-change-pushes-command", list.cmd_count == cmds_before_tex + 1);
	/* add_image рисует квад, поэтому команда с новой текстурой непуста */
	fails += expect("texture-change-geometry-in-new-command", cmd_at(0)->elem_count == quad_elems);

	/* 5) push_image без геометрии оставляет пустую команду; add_clip с новым
	 * клипом перенимает её (текстура сохраняется) */
	unsigned cmds_before_push = list.cmd_count;
	nk_draw_list_push_image(&list, nk_handle_id(7));
	fails += expect("push-image-creates-empty-command", list.cmd_count == cmds_before_push + 1);
	unsigned cmds_before_adopt = list.cmd_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 5, 5));
	fails += expect("image-empty-adopt", list.cmd_count == cmds_before_adopt);
	fails += expect("image-empty-adopt-clip", cmd_at(0)->clip_rect.w == 5 && cmd_at(0)->clip_rect.h == 5);
	draw_quad();
	fails += expect("geometry-after-image-adopt-same-command", list.cmd_count == cmds_before_adopt);

	fails += shape_id_cases();
	fails += scissor_id_cases();
	fails += group_id_cases();
	fails += snap_identity_cases();
	fails += model_parity_cases();

	if (fails) {
		printf("test_nuklear_b05_add_clip: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b05_add_clip: PASS\n");
	return 0;
}
