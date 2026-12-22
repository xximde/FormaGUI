/* P1: AL-05 (float-конверторы цвета: домен и границы) и AL-06 (двойное
 * применение global_alpha в AA-stroke пути draw list'а).
 *
 * AL-05 (до Q2): преобразование усекало (nk_byte)(x*255.0f), поэтому 0.5f
 * давало 127; исправлено округлением. С Q2 nk_rgba_f/nk_rgb_f возвращают
 * ЛИНЕЙНЫЙ float (sRGB-float вход декодируется кусочным переносом RD-06),
 * saturate границ сохранён; u8-упаковка sRGB-значений живёт в writer'е
 * вершин (NK_FORMAT_R8G8B8A8/RGBA32) и проверяется решёткой ниже.
 *
 * AL-06: nk_draw_list_stroke_poly_line умножал color.a на global_alpha дважды
 * (до nk_color_fv и повторно в сайте nk_color_fv), поэтому AA-stroke при
 * global_alpha=0.5 рисовался с alpha*G*G. Исправление: единственное
 * применение в сайте nk_color_fv, как в fill/text.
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

static int nearf(float v, float e, float tol) {
	float d = v - e;
	if (d < 0.0f) d = -d;
	return d <= tol;
}

static char hex_char(int i) {
	return (char)(i <= 9 ? '0' + i : 'A' - 10 + i);
}

static int test_al05(void) {
	int fails = 0;
	struct nk_color c;
	/* sRGB-decode (RD-06, двойная точность): 0.5 -> 0.21404114,
	 * 0.999 -> 0.99772660, 0.25 -> 0.05087609. */
	const float DEC05 = 0.21404114f;
	const float DEC999 = 0.99772660f;
	const float DEC025 = 0.05087609f;

	/* sRGB-float вход декодируется в линейный float; альфа линейна. */
	c = nk_rgba_f(0.5f, 0.5f, 0.5f, 0.5f);
	if (!nearf(c.r, DEC05, 1e-6f) || !nearf(c.g, DEC05, 1e-6f) ||
		!nearf(c.b, DEC05, 1e-6f) || c.a != 0.5f) {
		printf("al05: FAIL nk_rgba_f(0.5) -> (%.8f,%.8f,%.8f,%.8f) expected (%.8f,%.8f,%.8f,0.5)\n",
			c.r, c.g, c.b, c.a, DEC05, DEC05, DEC05);
		fails++;
	}

	/* границы: 1.0f -> 1.0f, 0.999f -> decode(0.999) */
	c = nk_rgba_f(1.0f, 1.0f, 1.0f, 1.0f);
	if (c.r != 1.0f || c.g != 1.0f || c.b != 1.0f || c.a != 1.0f) {
		printf("al05: FAIL nk_rgba_f(1.0) -> (%.8f,%.8f,%.8f,%.8f) expected (1,1,1,1)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}
	c = nk_rgba_f(0.999f, 0.999f, 0.999f, 0.999f);
	if (!nearf(c.r, DEC999, 1e-6f) || !nearf(c.g, DEC999, 1e-6f) ||
		!nearf(c.b, DEC999, 1e-6f) || c.a != 0.999f) {
		printf("al05: FAIL nk_rgba_f(0.999) -> (%.8f,%.8f,%.8f,%.8f) expected (%.8f x3, 0.999)\n",
			c.r, c.g, c.b, c.a, DEC999);
		fails++;
	}

	/* 0 -> 0, SATURATE за пределами [0,1] */
	c = nk_rgba_f(0.0f, 0.0f, 0.0f, 0.0f);
	if (c.r != 0.0f || c.g != 0.0f || c.b != 0.0f || c.a != 0.0f) {
		printf("al05: FAIL nk_rgba_f(0.0) -> (%.8f,%.8f,%.8f,%.8f) expected 0\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}
	c = nk_rgba_f(-0.25f, 1.5f, -1.0f, 2.0f);
	if (c.r != 0.0f || c.g != 1.0f || c.b != 0.0f || c.a != 1.0f) {
		printf("al05: FAIL nk_rgba_f(out of range) -> (%.8f,%.8f,%.8f,%.8f) expected (0,1,0,1)\n",
			c.r, c.g, c.b, c.a);
		fails++;
	}

	c = nk_rgb_f(0.5f, 0.25f, 1.0f);
	if (!nearf(c.r, DEC05, 1e-6f) || !nearf(c.g, DEC025, 1e-6f) ||
		c.b != 1.0f || c.a != 1.0f) {
		printf("al05: FAIL nk_rgb_f(0.5,0.25,1.0) -> (%.8f,%.8f,%.8f,%.8f) expected (%.8f,%.8f,1,1)\n",
			c.r, c.g, c.b, c.a, DEC05, DEC025);
		fails++;
	}

	/* u8-решётка (AL-05 округление теперь в encode_u8): byte -> decode_u8 ->
	 * encode_u8 == byte bit-в-bit на репрезентативных точках решётки,
	 * включая сегментные границы 12/13 и верх 254/255. */
	{
		const int lattice[] = { 0, 1, 12, 13, 25, 50, 100, 128, 200, 254, 255 };
		char hex[8];
		nk_size i;
		for (i = 0; i < sizeof(lattice)/sizeof(lattice[0]); i++) {
			/* hex = "RRGGBB": позиции 0/2/4 — старший nibble, 1/3/5 — младший. */
			nk_color_hex_rgb(hex, nk_rgba(lattice[i], lattice[i], lattice[i], 255));
			if (hex[0] != hex_char(lattice[i] >> 4) ||
				hex[1] != hex_char(lattice[i] & 15) ||
				hex[2] != hex_char(lattice[i] >> 4) ||
				hex[3] != hex_char(lattice[i] & 15) ||
				hex[4] != hex_char(lattice[i] >> 4) ||
				hex[5] != hex_char(lattice[i] & 15)) {
				printf("al05: FAIL lattice %d -> hex '%s'\n", lattice[i], hex);
				fails++;
			}
		}
	}

	if (fails == 0) printf("al05: OK nk_rgba_f/nk_rgb_f linear domain + u8 lattice\n");
	return fails;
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
	fails += test_al05();
	fails += test_al06_thin();
	fails += test_al06_thick();
	fails += test_al06_fill();
	fails += test_al06_unit();
	if (fails == 0) printf("test_nuklear_p1_color_alpha: PASS\n");
	else printf("test_nuklear_p1_color_alpha: %d FAIL(s)\n", fails);
	return fails;
}
