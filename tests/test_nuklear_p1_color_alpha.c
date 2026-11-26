/* P1: AL-05 (nk_rgba_f/nk_rgb_f float->byte rounding) и AL-06 (двойное
 * применение global_alpha в AA-stroke пути draw list'а).
 *
 * AL-05: преобразование усекало (nk_byte)(x*255.0f), поэтому 0.5f давало 127
 * (а не 128), 0.999f давало 254 на границе контракта API. Исправление —
 * округление +0.5f перед усечением; SATURATE ограничивает 1.0f -> 255.5f -> 255.
 *
 * AL-06: nk_draw_list_stroke_poly_line умножал color.a на global_alpha дважды
 * (до nk_color_fv и повторно в сайте nk_color_fv), поэтому AA-stroke при
 * global_alpha=0.5 рисовался с alpha*G*G (63 вместо 127 на белом цвете).
 * Исправление: единственное применение в сайте nk_color_fv, как в fill/text.
 *
 * usage: test_nuklear_p1_color_alpha
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	float pos[2];
	float uv[2];
	unsigned char col[4];
} p1_vertex;

static const struct nk_draw_vertex_layout_element p1_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(p1_vertex, pos) },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(p1_vertex, uv) },
	{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(p1_vertex, col) },
	{ NK_VERTEX_LAYOUT_END }
};

static struct nk_buffer cmds, verts, elems;
static struct nk_draw_list list;
static struct nk_convert_config cfg;

static void p1_setup(float global_alpha) {
	memset(&cfg, 0, sizeof(cfg));
	cfg.global_alpha = global_alpha;
	cfg.line_AA = NK_ANTI_ALIASING_ON;
	cfg.shape_AA = NK_ANTI_ALIASING_ON;
	cfg.circle_segment_count = 22;
	cfg.arc_segment_count = 22;
	cfg.curve_segment_count = 22;
	cfg.vertex_size = sizeof(p1_vertex);
	cfg.vertex_layout = p1_layout;
	cfg.tex_null.texture.id = 0;
	cfg.tex_null.uv = nk_vec2(0, 0);

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);
	nk_draw_list_init(&list);
	nk_draw_list_setup(&list, &cfg, &cmds, &verts, &elems,
		NK_ANTI_ALIASING_ON, NK_ANTI_ALIASING_ON);
	/* первый примитив обязан существовать командой: alloc элементов
	 * привязан к последней команде draw list'а */
	nk_draw_list_add_clip(&list, nk_null_rect);
}

static void p1_teardown(void) {
	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
}

static const p1_vertex *p1_verts(void) {
	return (const p1_vertex *)nk_buffer_memory_const(&verts);
}

/* проверяет alpha только core-вершин: тонкий путь [p, m+, m-] — i%3==0;
 * thick [out+, in+, in-, out-] — i%4==1|2; fill [in, out] — i%2==0.
 * col_trans-вершины несут alpha 0 by design. */
static int p1_count_alpha(int expect_min, int expect_max, int stride, int ofs, int ofs2,
	const char *what) {
	const p1_vertex *V = p1_verts();
	nk_size i, n = (nk_size)verts.allocated / sizeof(p1_vertex);
	int fails = 0;
	for (i = 0; i < n; i++) {
		int core = ((int)i % stride) == ofs || ((int)i % stride) == ofs2;
		int a;
		if (!core) continue;
		a = V[i].col[3];
		if (a < expect_min || a > expect_max) {
			printf("p1 alpha: FAIL %s vertex %zu/%zu alpha=%d expected [%d..%d]\n",
				what, i, n, a, expect_min, expect_max);
			fails++;
			break;
		}
	}
	return fails;
}

static void test_al05(void) {
	int fails = 0;
	struct nk_color c;

	/* 0.5f -> 128 (усечение давало 127) */
	c = nk_rgba_f(0.5f, 0.5f, 0.5f, 0.5f);
	if (c.r != 128 || c.g != 128 || c.b != 128 || c.a != 128) {
		printf("al05: FAIL nk_rgba_f(0.5) -> (%u,%u,%u,%u) expected (128,128,128,128)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}

	/* граница контракта: 1.0f -> 255 (было 254 при усечении из-за
	 * погрешности умножения), 0.999f -> 255 (254.745 -> 255) */
	c = nk_rgba_f(1.0f, 1.0f, 1.0f, 1.0f);
	if (c.r != 255 || c.g != 255 || c.b != 255 || c.a != 255) {
		printf("al05: FAIL nk_rgba_f(1.0) -> (%u,%u,%u,%u) expected (255,255,255,255)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}
	c = nk_rgba_f(0.999f, 0.999f, 0.999f, 0.999f);
	if (c.r != 255 || c.g != 255 || c.b != 255 || c.a != 255) {
		printf("al05: FAIL nk_rgba_f(0.999) -> (%u,%u,%u,%u) expected (255,255,255,255)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}

	/* 0 -> 0, SATURATE за пределами [0,1] */
	c = nk_rgba_f(0.0f, 0.0f, 0.0f, 0.0f);
	if (c.r != 0 || c.g != 0 || c.b != 0 || c.a != 0) {
		printf("al05: FAIL nk_rgba_f(0.0) -> (%u,%u,%u,%u) expected 0\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}
	c = nk_rgba_f(-0.25f, 1.5f, -1.0f, 2.0f);
	if (c.r != 0 || c.g != 255 || c.b != 0 || c.a != 255) {
		printf("al05: FAIL nk_rgba_f(out of range) -> (%u,%u,%u,%u) expected (0,255,0,255)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}

	/* 0.25f -> 64 (усечение давало 63) */
	c = nk_rgb_f(0.5f, 0.25f, 1.0f);
	if (c.r != 128 || c.g != 64 || c.b != 255) {
		printf("al05: FAIL nk_rgb_f(0.5,0.25,1.0) -> (%u,%u,%u) expected (128,64,255)\n",
			c.r, c.g, c.b);
		fails++;
	}

	if (fails == 0) printf("al05: OK nk_rgba_f/nk_rgb_f rounding\n");
}

static int test_al06_thin(void) {
	int fails;
	/* тонкий AA-stroke при global_alpha=0.5: ядро пути несёт alpha 127
	 * (255*G), а не 63 (255*G*G) */
	p1_setup(0.5f);
	nk_draw_list_stroke_poly_line(&list,
		(const struct nk_vec2[]){ {30, 185}, {150, 305} }, 2,
		nk_rgb(255, 255, 255), NK_STROKE_OPEN, 1.0f, NK_ANTI_ALIASING_ON);
	fails = p1_count_alpha(126, 128, 3, 0, -1, "thin stroke global_alpha=0.5");
	p1_teardown();
	if (fails == 0) printf("al06: OK thin stroke single alpha application\n");
	return fails;
}

static int test_al06_thick(void) {
	int fails;
	p1_setup(0.5f);
	nk_draw_list_stroke_poly_line(&list,
		(const struct nk_vec2[]){ {30, 185}, {150, 185} }, 2,
		nk_rgb(255, 255, 255), NK_STROKE_OPEN, 2.0f, NK_ANTI_ALIASING_ON);
	fails = p1_count_alpha(126, 128, 4, 1, 2, "thick stroke global_alpha=0.5");
	p1_teardown();
	if (fails == 0) printf("al06: OK thick stroke single alpha application\n");
	return fails;
}

static int test_al06_fill(void) {
	int fails;
	/* fill-путь всегда применял alpha однократно: 127 и после AL-06 */
	p1_setup(0.5f);
	nk_draw_list_fill_poly_convex(&list,
		(const struct nk_vec2[]){ {30, 185}, {150, 185}, {150, 305}, {30, 305} }, 4,
		nk_rgb(255, 255, 255), NK_ANTI_ALIASING_ON);
	fails = p1_count_alpha(126, 128, 2, 0, -1, "fill global_alpha=0.5");
	p1_teardown();
	if (fails == 0) printf("al06: OK fill path single alpha application\n");
	return fails;
}

static int test_al06_unit(void) {
	int fails;
	/* global_alpha=1.0 не должен менять alpha вообще */
	p1_setup(1.0f);
	nk_draw_list_stroke_poly_line(&list,
		(const struct nk_vec2[]){ {30, 185}, {150, 305} }, 2,
		nk_rgb(255, 255, 255), NK_STROKE_OPEN, 1.0f, NK_ANTI_ALIASING_ON);
	fails = p1_count_alpha(255, 255, 3, 0, -1, "global_alpha=1.0");
	p1_teardown();
	if (fails == 0) printf("al06: OK global_alpha=1.0 passthrough\n");
	return fails;
}

int main(void) {
	int fails = 0;
	test_al05();
	fails += test_al06_thin();
	fails += test_al06_thick();
	fails += test_al06_fill();
	fails += test_al06_unit();
	if (fails == 0) printf("test_nuklear_p1_color_alpha: PASS\n");
	else printf("test_nuklear_p1_color_alpha: %d FAIL(s)\n", fails);
	return fails;
}
