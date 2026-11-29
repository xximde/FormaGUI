/* Снап рёбер прямоугольной геометрии к сетке физических пикселей.
 *
 * Аудит рендеринга 2026-11-29: после P2 (0bdc4f5, float command domain)
 * дробное ребро прямоугольника попадало центром 1px AA-рампы
 * fill_poly_convex на центр пикселя — промежуточный 50%-столбец
 * (сигнатура «24→32→40» в ShadowsocksWrapper). Исправление:
 * nk_draw_list_fill_rect / nk_draw_list_stroke_rect привязывают конечные
 * координаты рёбер (x, y, x+w, y+h) к сетке config.pixel_round — тем же
 * механизмом, что и позиции глифов (A14). Округляются рёбра, а не позиция
 * и размер независимо: два примитива, делящие ребро, получают одно и то же
 * значение — без зазоров и перекрытий.
 *
 * Тест проверяет свойства растеризации на уровне вершин draw list
 * (продакшн-настройки AA): универсальное свойство AA-рампы — центр рампы
 * (midpoint внутренней a=255 и внешней a=0 вершин пары) совпадает с точкой
 * пути. После снапа центры рамп лежат на рёбрах, привязанных к сетке
 * pixel_round, — на целом/дробном rect, при q=0.8 (DPI 125%), для fill и
 * stroke, скруглённого и прямого, при AA on/off; соседние боксы дают
 * идентичный центр рампы на общем ребре; multi-color (градиент) и клип
 * остаются в float-домене без снапа.
 *
 * usage: test_rect_pixel_snap
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

static struct nk_draw_list list;
static struct nk_buffer cmds, verts, elems;

static void fill_convert_config(struct nk_convert_config *config, float pixel_round,
	enum nk_anti_aliasing aa) {
	static const struct nk_draw_vertex_layout_element vertex_layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, position) },
		{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv) },
		{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col) },
		{ NK_VERTEX_LAYOUT_END }
	};
	memset(config, 0, sizeof(*config));
	config->vertex_layout = vertex_layout;
	config->vertex_size = sizeof(struct test_vertex);
	config->vertex_alignment = NK_ALIGNOF(struct test_vertex);
	config->tex_null.texture = nk_handle_id(0);
	config->tex_null.uv = nk_vec2(0.0f, 0.0f);
	config->circle_segment_count = 32;
	config->curve_segment_count = 32;
	config->arc_segment_count = 32;
	config->global_alpha = 1.0f;
	config->shape_AA = aa;
	config->line_AA = aa;
	config->pixel_round = pixel_round;
}

static int frame_begin(float pixel_round, enum nk_anti_aliasing aa) {
	struct nk_convert_config config;
	nk_zero(&list, sizeof(list));
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);
	nk_draw_list_init(&list);
	fill_convert_config(&config, pixel_round, aa);
	nk_draw_list_setup(&list, &config, &cmds, &verts, &elems, aa, aa);
	return 0;
}

/* Возвращает копию вершин; буферы остаются жить до frame_end. */
static const struct test_vertex *frame_vertices(int *out_count) {
	*out_count = (int)(verts.allocated / (nk_size)sizeof(struct test_vertex));
	return (const struct test_vertex *)nk_buffer_memory_const(&verts);
}

static void frame_end(void) {
	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
}

static int near_eq(float a, float b) {
	return fabsf(a - b) < 1.0e-4f;
}

static int near_eq3(float a, float b) {
	return fabsf(a - b) < 1.0e-3f;
}

static int is_multiple_of(float v, float q) {
	float n = nk_roundf(v / q);
	return near_eq3(n * q, v);
}

/* Вершины примитива с заданным RGB (alpha различает сплошную/рампную
 * вершину), в порядке выдачи. */
static int collect_rgb(const struct test_vertex *v, int count, const nk_byte rgb[3],
	struct test_vertex *out, int max_out) {
	int i, n = 0;
	for (i = 0; i < count; i++) {
		if (v[i].col[0] == rgb[0] && v[i].col[1] == rgb[1] && v[i].col[2] == rgb[2]) {
			if (n >= max_out) return -1;
			out[n++] = v[i];
		}
	}
	return n;
}

/* Сет-поиск: существует ли вершина рядом с точкой (x,y) и заданной alpha. */
static int has_vtx(const struct test_vertex *v, int n, float x, float y, nk_byte a) {
	int i;
	for (i = 0; i < n; i++)
		if (v[i].col[3] == a && near_eq(v[i].position[0], x) && near_eq(v[i].position[1], y))
			return 1;
	return 0;
}

/* Центры AA-рамп fill-примитива: пары (inner a=255, outer a=0) идут
 * подряд; midpoint пары == точка пути (универсальное свойство
 * fill_poly_convex). Пишет midpoint'ы, возвращает число пар. */
static int fill_ramp_centers(const struct test_vertex *v, int n, float *mx, float *my,
	int max_pairs) {
	int k, pairs = 0;
	if (n % 2 != 0) return -1;
	for (k = 0; k + 1 < n; k += 2) {
		if (v[k].col[3] != 255 || v[k + 1].col[3] != 0) return -2;
		if (pairs >= max_pairs) return -3;
		mx[pairs] = (v[k].position[0] + v[k + 1].position[0]) * 0.5f;
		my[pairs] = (v[k].position[1] + v[k + 1].position[1]) * 0.5f;
		pairs++;
	}
	return pairs;
}

static int has_center(const float *mx, const float *my, int n, float x, float y) {
	int i;
	for (i = 0; i < n; i++)
		if (near_eq(mx[i], x) && near_eq(my[i], y)) return 1;
	return 0;
}

static int near_center(const float *mx, const float *my, int n, float x, float y, float tol) {
	int i;
	for (i = 0; i < n; i++)
		if (fabsf(mx[i] - x) < tol && fabsf(my[i] - y) < tol) return 1;
	return 0;
}

/* ---- Кейс 1/2/3: fill r=0, rect с дробными рёбрами, q = 1 / 0 / 0.8 ---- */
static int case_fill_q(void) {
	static const struct { float q; } variants[] = { {1.0f}, {0.0f}, {0.8f} };
	/* Ожидаемые центры рамп = снапнутые углы (x0,y0,x1,y1); q=0 — сырые. */
	static const float exp_q1[4][2] = { {404.0f,101.0f},{793.0f,101.0f},{793.0f,201.0f},{404.0f,201.0f} };
	static const float exp_q0[4][2] = { {403.5f,100.5f},{793.0f,100.5f},{793.0f,200.5f},{403.5f,200.5f} };
	static const float exp_q08[4][2] = { {403.2f,100.8f},{792.8f,100.8f},{792.8f,200.8f},{403.2f,200.8f} };
	const nk_byte rgb[3] = { 200, 60, 30 };
	size_t vi;
	for (vi = 0; vi < sizeof(variants) / sizeof(variants[0]); vi++) {
		const float q = variants[vi].q;
		const float (*expv)[2] = (q == 1.0f) ? exp_q1 : (q == 0.0f) ? exp_q0 : exp_q08;
		const struct test_vertex *v;
		struct test_vertex prim[64];
		float mx[32], my[32];
		int count, n, pairs, i;
		frame_begin(q, NK_ANTI_ALIASING_ON);
		nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
		nk_draw_list_fill_rect(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
			nk_rgba(rgb[0], rgb[1], rgb[2], 255), 0.0f);
		v = frame_vertices(&count);
		n = collect_rgb(v, count, rgb, prim, 64);
		if (n != 8) { fprintf(stderr, "fill q=%.1f: vertex count %d != 8\n", q, n); frame_end(); return 20; }
		pairs = fill_ramp_centers(prim, n, mx, my, 32);
		if (pairs != 4) { fprintf(stderr, "fill q=%.1f: pairs %d != 4\n", q, pairs); frame_end(); return 21; }
		for (i = 0; i < 4; i++) {
			if (!has_center(mx, my, pairs, expv[i][0], expv[i][1])) {
				fprintf(stderr, "fill q=%.1f: corner %d (%.3f,%.3f) missing\n", q, i, expv[i][0], expv[i][1]);
				frame_end(); return 22;
			}
		}
		if (q > 0.0f) {
			for (i = 0; i < pairs; i++) {
				if (!is_multiple_of(mx[i], q) || !is_multiple_of(my[i], q)) {
					fprintf(stderr, "fill q=%.1f: ramp center %d (%.4f,%.4f) off grid\n", q, i, mx[i], my[i]);
					frame_end(); return 23;
				}
			}
		}
		frame_end();
	}
	return 0;
}

/* ---- Кейс 4: соседние боксы, общее дробное ребро 403.5 ---- */
static int case_adjacency(void) {
	const nk_byte rgb1[3] = { 200, 60, 30 };
	const nk_byte rgb2[3] = { 60, 30, 200 };
	const struct test_vertex *v;
	struct test_vertex p1[64], p2[64];
	float mx1[32], my1[32], mx2[32], my2[32];
	int count, n1, n2, pr1, pr2, i;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_fill_rect(&list, nk_rect(100.5f, 50.5f, 303.0f, 100.0f),
		nk_rgba(200, 60, 30, 255), 0.0f);
	nk_draw_list_fill_rect(&list, nk_rect(403.5f, 50.5f, 200.0f, 100.0f),
		nk_rgba(60, 30, 200, 255), 0.0f);
	v = frame_vertices(&count);
	n1 = collect_rgb(v, count, rgb1, p1, 64);
	n2 = collect_rgb(v, count, rgb2, p2, 64);
	if (n1 != 8 || n2 != 8) { fprintf(stderr, "adjacency: counts %d/%d != 8/8\n", n1, n2); frame_end(); return 30; }
	pr1 = fill_ramp_centers(p1, n1, mx1, my1, 32);
	pr2 = fill_ramp_centers(p2, n2, mx2, my2, 32);
	if (pr1 != 4 || pr2 != 4) { fprintf(stderr, "adjacency: pairs %d/%d\n", pr1, pr2); frame_end(); return 31; }
	/* R1 x1 = 404, R2 x0 = 404 — общий центр рампы на общем ребре: ни
	 * зазора, ни двойной рампы. Общие y-рёбра (50.5 -> 51, 150.5 -> 151). */
	for (i = 0; i < 4; i++) {
		float x, y;
		if (i % 2 == 0) { x = 404.0f; y = 51.0f; } else { x = 404.0f; y = 151.0f; }
		if (!has_center(mx1, my1, pr1, x, y) || !has_center(mx2, my2, pr2, x, y)) {
			fprintf(stderr, "adjacency: shared edge center (%.1f,%.1f) missing (rect %d)\n", x, y, i % 2);
			frame_end(); return 32;
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 5: fill r=8, скруглённый, прямые участки на снапнутых рёбрах ---- */
static int case_rounded(void) {
	const nk_byte rgb[3] = { 200, 60, 30 };
	const struct test_vertex *v;
	struct test_vertex prim[256];
	float mx[128], my[128];
	/* Путь r=8 = 4 дуги по 8 сегментов; на каждом прямом участке ровно
	 * две касательные точки (концы дуг), считанные тригонометрией из
	 * снапнутых границ (допуск float ~1e-3). */
	static const float tangent[8][2] = {
		{412.0f,101.0f},{785.0f,101.0f},   /* top */
		{412.0f,201.0f},{785.0f,201.0f},   /* bottom */
		{404.0f,109.0f},{404.0f,193.0f},   /* left */
		{793.0f,109.0f},{793.0f,193.0f} }; /* right */
	int count, n, pairs, i, j;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_fill_rect(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
		nk_rgba(200, 60, 30, 255), 8.0f);
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 256);
	if (n <= 0 || n % 2 != 0) { fprintf(stderr, "rounded: vertex count %d\n", n); frame_end(); return 40; }
	pairs = fill_ramp_centers(prim, n, mx, my, 128);
	if (pairs < 8) { fprintf(stderr, "rounded: pairs %d < 8\n", pairs); frame_end(); return 41; }
	for (j = 0; j < 8; j++) {
		/* Касательные копятся дрейф ~0.008 px от пошаговой ротации дуги;
		 * неснапнутая касательная была бы в 0.5 px от снапнутой. */
		if (!near_center(mx, my, pairs, tangent[j][0], tangent[j][1], 0.05f)) {
			fprintf(stderr, "rounded: tangent %d (%.1f,%.1f) missing\n", j, tangent[j][0], tangent[j][1]);
			frame_end(); return 42;
		}
	}
	/* Анти-регрессия: на прямых участках (вне дуг углов) ни один центр
	 * рампы не сидит в полупиксельной полосе неснапнутого ребра
	 * (100.5/200.5/403.5/793.5 ± 0.4) — сигнатура дефекта «24→32→40». */
	for (i = 0; i < pairs; i++) {
		if (mx[i] > 412.5f && mx[i] < 784.5f &&
			(fabsf(my[i] - 100.5f) < 0.4f || fabsf(my[i] - 200.5f) < 0.4f)) {
			fprintf(stderr, "rounded: ramp center %d (%.4f,%.4f) in unsnapped hband\n", i, mx[i], my[i]);
			frame_end(); return 43;
		}
		if (my[i] > 109.5f && my[i] < 192.5f &&
			(fabsf(mx[i] - 403.5f) < 0.4f || fabsf(mx[i] - 793.5f) < 0.4f)) {
			fprintf(stderr, "rounded: ramp center %d (%.4f,%.4f) in unsnapped vband\n", i, mx[i], my[i]);
			frame_end(); return 43;
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 6: stroke t=1 (тонкая), центр рампы = снапнутое ребро ---- */
static int case_stroke_thin(void) {
	const nk_byte rgb[3] = { 30, 200, 60 };
	const struct test_vertex *v;
	struct test_vertex prim[64];
	static const float corners[4][2] = { {404.0f,101.0f},{793.0f,101.0f},{793.0f,201.0f},{404.0f,201.0f} };
	int count, n, i;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_stroke_rect(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
		nk_rgba(30, 200, 60, 255), 0.0f, 1.0f);
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 64);
	/* Тонкий stroke: на точку пути 3 вершины (сплошная в точке пути, две
	 * рампные ±AA по митеру) = 12. Сплошные — точно снапнутые углы;
	 * рампные пары сходятся в угол с диагональных смещений ±(1,1). */
	if (n != 12) { fprintf(stderr, "stroke thin: vertex count %d != 12\n", n); frame_end(); return 50; }
	for (i = 0; i < 4; i++) {
		float px = corners[i][0], py = corners[i][1];
		if (!has_vtx(prim, n, px, py, 255)) {
			fprintf(stderr, "stroke thin: solid corner %d (%.1f,%.1f) missing\n", i, px, py);
			frame_end(); return 52;
		}
		if (!has_vtx(prim, n, px, py, 255)) {
			fprintf(stderr, "stroke thin: solid corner %d (%.1f,%.1f) missing\n", i, px, py);
			frame_end(); return 52;
		}
		/* Рампная пара сходится в угол: (t1+t2)/2 == p. Смещения dm несут
		 * погрешность ~0.1% NK_INV_SQRT — проверяем среднее, не offsets. */
		{
			int a1, a2, ok = 0;
			for (a1 = 0; a1 < n && !ok; a1++) {
				if (prim[a1].col[3] != 0) continue;
				for (a2 = a1 + 1; a2 < n; a2++) {
					if (prim[a2].col[3] != 0) continue;
					if (near_eq((prim[a1].position[0] + prim[a2].position[0]) * 0.5f, px) &&
						near_eq((prim[a1].position[1] + prim[a2].position[1]) * 0.5f, py)) { ok = 1; break; }
				}
			}
			if (!ok) {
				int d;
				fprintf(stderr, "stroke thin: ramp pair of corner %d missing, vertices:\n", i);
				for (d = 0; d < n; d++)
					fprintf(stderr, "  [%d] (%.4f,%.4f) a=%u\n", d, prim[d].position[0], prim[d].position[1], prim[d].col[3]);
				frame_end(); return 53;
			}
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 7: stroke t=3 (thick), полоса [p±1] на снапнутых рёбрах ---- */
static int case_stroke_thick(void) {
	const nk_byte rgb[3] = { 30, 200, 60 };
	const struct test_vertex *v;
	struct test_vertex prim[64];
	static const float corners[4][2] = { {404.0f,101.0f},{793.0f,101.0f},{793.0f,201.0f},{404.0f,201.0f} };
	int count, n, c;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_stroke_rect(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
		nk_rgba(30, 200, 60, 255), 0.0f, 3.0f);
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 64);
	/* Thick stroke: на точку пути 4 вершины [p±(t-1)/2*dm сплошные,
	 * p±((t-1)/2+AA)*dm рампные]; dm 90°-митер = (±1,±1):
	 * сплошные p±(1,1), рампные p±(2,2) = 16 вершин. */
	if (n != 16) { fprintf(stderr, "stroke thick: vertex count %d != 16\n", n); frame_end(); return 60; }
	/* Thick stroke: на точку пути 4 вершины [p+dm_out рампная, p+dm_in и
	 * p-dm_in сплошные, p-dm_out рампная]. Обе пары сходятся в точку пути:
	 * (s1+s2)/2 == p и (t1+t2)/2 == p. Смещения несут погрешность ~0.1%
	 * NK_INV_SQRT — проверяем среднее, не offsets. */
	for (c = 0; c < 4; c++) {
		float px = corners[c][0], py = corners[c][1];
		int a1, a2, ok_s = 0, ok_t = 0;
		for (a1 = 0; a1 < n; a1++) {
			for (a2 = a1 + 1; a2 < n; a2++) {
				nk_byte al1 = prim[a1].col[3], al2 = prim[a2].col[3];
				float mxp = (prim[a1].position[0] + prim[a2].position[0]) * 0.5f;
				float myp = (prim[a1].position[1] + prim[a2].position[1]) * 0.5f;
				if (al1 != al2) continue;
				if (!near_eq(mxp, px) || !near_eq(myp, py)) continue;
				if (al1 == 255) ok_s = 1; else ok_t = 1;
			}
		}
		if (!ok_s || !ok_t) {
			int d;
			fprintf(stderr, "stroke thick: corner %d pair missing (solid=%d ramp=%d), vertices:\n", c, ok_s, ok_t);
			for (d = 0; d < n; d++)
				fprintf(stderr, "  [%d] (%.4f,%.4f) a=%u\n", d, prim[d].position[0], prim[d].position[1], prim[d].col[3]);
			frame_end(); return 61;
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 8: fill AA off, снап применяется и без AA ---- */
static int case_fill_aa_off(void) {
	const nk_byte rgb[3] = { 200, 60, 30 };
	const struct test_vertex *v;
	struct test_vertex prim[64];
	/* AA-off fill смещает TL на -0.5 (классика Nuklear), BR не смещает:
	 * путь (x0-0.5, y0-0.5)..(x1, y1) по снапнутым рёбрам. */
	static const float exp[4][2] = { {403.5f,100.5f},{793.0f,100.5f},{793.0f,201.0f},{403.5f,201.0f} };
	int count, n, i;
	frame_begin(1.0f, NK_ANTI_ALIASING_OFF);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_fill_rect(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
		nk_rgba(200, 60, 30, 255), 0.0f);
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 64);
	if (n != 4) { fprintf(stderr, "fill aa-off: vertex count %d != 4\n", n); frame_end(); return 70; }
	for (i = 0; i < 4; i++) {
		if (prim[i].col[3] != 255) { fprintf(stderr, "fill aa-off: alpha %d\n", prim[i].col[3]); frame_end(); return 71; }
		if (!near_eq(prim[i].position[0], exp[i][0]) || !near_eq(prim[i].position[1], exp[i][1])) {
			fprintf(stderr, "fill aa-off: vertex %d (%.3f,%.3f) != (%.3f,%.3f)\n",
				i, prim[i].position[0], prim[i].position[1], exp[i][0], exp[i][1]);
			frame_end(); return 72;
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 9: multi-color (градиент) снапу не подлежит ---- */
static int case_multi_color(void) {
	const nk_byte rgb[3] = { 90, 90, 90 };
	const struct test_vertex *v;
	struct test_vertex prim[64];
	/* Все 4 угла несут один RGB с разной alpha — фильтр по RGB ловит все
	 * вершины градиента; позиции обязаны остаться сырыми (без снапа). */
	static const float exp[4][2] = { {403.5f,100.5f},{793.0f,100.5f},{793.0f,200.5f},{403.5f,200.5f} };
	int count, n, i;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 300));
	nk_draw_list_fill_rect_multi_color(&list, nk_rect(403.5f, 100.5f, 389.5f, 100.0f),
		nk_rgba(90, 90, 90, 255), nk_rgba(90, 90, 90, 255),
		nk_rgba(90, 90, 90, 255), nk_rgba(90, 90, 90, 255));
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 64);
	if (n != 4) { fprintf(stderr, "multi-color: vertex count %d != 4\n", n); frame_end(); return 80; }
	for (i = 0; i < 4; i++) {
		if (!near_eq(prim[i].position[0], exp[i][0]) || !near_eq(prim[i].position[1], exp[i][1])) {
			fprintf(stderr, "multi-color: vertex %d (%.3f,%.3f) snapped, expected raw (%.3f,%.3f)\n",
				i, prim[i].position[0], prim[i].position[1], exp[i][0], exp[i][1]);
			frame_end(); return 81;
		}
	}
	frame_end();
	return 0;
}

/* ---- Кейс 10: клип остаётся в float-домене, fill при этом снапится ---- */
static int case_clip_float_domain(void) {
	const nk_byte rgb[3] = { 200, 60, 30 };
	const struct test_vertex *v;
	struct test_vertex prim[64];
	float mx[32], my[32];
	static const float exp[4][2] = { {151.0f,81.0f},{251.0f,81.0f},{251.0f,141.0f},{151.0f,141.0f} };
	const struct nk_draw_command *cmd;
	int count, n, pairs, i, found = 0;
	frame_begin(1.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_add_clip(&list, nk_rect(100.3f, 50.7f, 250.0f, 120.0f));
	nk_draw_list_fill_rect(&list, nk_rect(150.5f, 80.5f, 100.5f, 60.5f),
		nk_rgba(200, 60, 30, 255), 0.0f);
	v = frame_vertices(&count);
	n = collect_rgb(v, count, rgb, prim, 64);
	if (n != 8) { fprintf(stderr, "clip: vertex count %d != 8\n", n); frame_end(); return 90; }
	pairs = fill_ramp_centers(prim, n, mx, my, 32);
	if (pairs != 4) { fprintf(stderr, "clip: pairs %d\n", pairs); frame_end(); return 91; }
	for (i = 0; i < 4; i++) {
		if (!has_center(mx, my, pairs, exp[i][0], exp[i][1])) {
			fprintf(stderr, "clip: snapped corner %d missing\n", i);
			frame_end(); return 92;
		}
	}
	/* Команда, содержащая fill, несёт исходный дробный clip_rect. */
	for (cmd = nk__draw_list_begin(&list, &cmds); cmd; cmd = nk__draw_list_next(cmd, &cmds, &list)) {
		if (near_eq(cmd->clip_rect.x, 100.3f) && near_eq(cmd->clip_rect.y, 50.7f) &&
			near_eq(cmd->clip_rect.w, 250.0f) && near_eq(cmd->clip_rect.h, 120.0f)) {
			found = 1;
			break;
		}
	}
	if (!found) { fprintf(stderr, "clip: fractional clip_rect lost\n"); frame_end(); return 93; }
	frame_end();
	return 0;
}

int main(void) {
	int rc;
	if ((rc = case_fill_q()) != 0) return rc;
	if ((rc = case_adjacency()) != 0) return rc;
	if ((rc = case_rounded()) != 0) return rc;
	if ((rc = case_stroke_thin()) != 0) return rc;
	if ((rc = case_stroke_thick()) != 0) return rc;
	if ((rc = case_fill_aa_off()) != 0) return rc;
	if ((rc = case_multi_color()) != 0) return rc;
	if ((rc = case_clip_float_domain()) != 0) return rc;
	printf("test_rect_pixel_snap: all 8 cases passed\n");
	return 0;
}
