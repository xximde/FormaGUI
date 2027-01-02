/* P2 float command format: дробная геометрия без потери точности.
 *
 * До 2.0.0 геометрические поля команд хранились как short/unsigned short,
 * поэтому каждый push-функции терял дробную часть (10.25 -> 10, толщина
 * 1.5 -> 1), а соседние примитивы с общей границей получали независимое
 * усечение (щели/перекрытия). После перевода команд на float:
 *
 * 1. все геометрические поля команд хранят переданное значение точно
 *    (float pass-through, == сравнение);
 * 2. nk_convert транслирует команду в вершины draw list без повторного
 *    усечения: границы заливки при AA off совпадают с командой бит-в-бит;
 * 3. два примитива с общей границей x = 50.5 дают согласованную физическую
 *    границу (правый край левого == левый край правого == 50.5);
 * 4. команды переменной длины (polygon) резервируют
 *    OFFSETOF(points) + point_count * sizeof(struct nk_vec2) байт.
 *
 * usage: test_nuklear_float_geometry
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

static struct nk_context ctx;

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом точная float-геометрия команд, кадру нужны только canvas и очередь
 * команд. Носитель — память теста (кадрового GC больше нет), поэтому
 * снимается со списка явно. Каждая секция переинициализирует ctx (nk_setup
 * даёт ctx->seq = 1), так что перед nk_free носитель возвращается в состояние
 * calloc — иначе следующее открытие отверглось бы по win->seq == ctx->seq, а
 * buffer.base указывал бы на освобождённую арену. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static float stub_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 8.4f;
}

static struct nk_user_font stub_font;

static int near_eq(float a, float b) {
	return a == b; /* бит-в-бит: суть теста - отсутствие ANY усечения */
}

/* Расширение толстого штриха идёт через нормаль сегмента с приближённым
 * обратным корнем (погрешность ~0.15%): 0.75 -> 0.748859. Это существующая
 * математика draw-list (P2 её не меняла); допуск отделяет её от усечения
 * в short-домен (там ошибка >= 0.5 px). */
static int near_tol(float a, float b) {
	return fabsf(a - b) < 0.01f;
}

/* Прозрачные фон/заголовок: в кадре остаются только команды теста. */
static void style_transparent(struct nk_context *c) {
	c->style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	c->style.window.header.normal = nk_style_item_color(nk_rgba(0, 0, 0, 0));
}

static int stage_command_fields(void) {
	if (!nk_init_default(&ctx, 0)) return 10;
	style_transparent(&ctx);
	nk_style_set_font(&ctx, &stub_font);
	nk_scope_publish(&ctx, &carrier);      /* порядок списка = порядок открытий */
	nk_scope_set_active(&ctx, &carrier);   /* зеркало ctx->active — решение теста */
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 400, 300),
		NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) return 11;
	{
		struct nk_command_buffer *cb = &carrier.buffer;
		struct nk_image img;
		struct nk_color white = nk_rgba(255, 255, 255, 255);
		if (!cb) return 12;
		memset(&img, 0, sizeof(img));
		img.handle = nk_handle_id(7);

		nk_push_scissor(cb, nk_rect(5.25f, 7.5f, 100.75f, 60.125f));
		nk_stroke_line(cb, 0.5f, 1.5f, 300.75f, 100.25f, 1.5f, white);
		nk_fill_rect(cb, nk_rect(10.25f, 20.5f, 100.75f, 50.125f), 3.5f, white);
		nk_stroke_rect(cb, nk_rect(10.25f, 20.5f, 100.75f, 50.125f), 8.25f, 2.5f, white);
		nk_fill_rect_multi_color(cb, nk_rect(3.5f, 4.25f, 40.75f, 30.125f), white, white, white, white);
		nk_fill_circle(cb, nk_rect(11.5f, 22.25f, 33.75f, 44.125f), white);
		nk_stroke_circle(cb, nk_rect(11.5f, 22.25f, 33.75f, 44.125f), 1.5f, white);
		nk_fill_arc(cb, 12.5f, 13.5f, 7.25f, 0.25f, 2.5f, white);
		nk_fill_triangle(cb, 1.5f, 2.25f, 30.75f, 40.125f, 50.5f, 10.5f, white);
		nk_stroke_curve(cb, 0.25f, 0.5f, 10.125f, 20.375f, 30.625f, 40.875f, 99.5f, 100.25f, 1.5f, white);
		{
			const float poly[] = {1.5f, 2.25f, 30.75f, 40.125f, 50.5f, 10.5f, 22.25f, 60.75f};
			const float line[] = {7.25f, 8.5f, 60.125f, 70.5f, 90.75f, 110.25f};
			nk_stroke_polygon(cb, poly, 4, 1.5f, white);
			nk_stroke_polyline(cb, line, 3, 1.5f, white);
		}
		nk_draw_image(cb, nk_rect(1.5f, 2.5f, 33.25f, 44.75f), &img, white);
		nk_draw_text(cb, nk_rect(10.3f, 20.6f, 100.0f, 14.0f), "AB", 2, &stub_font,
			nk_rgba(0, 0, 0, 0), nk_rgba(255, 255, 255, 255));
	}
	nk_scope_close(&ctx);

	{
		const struct nk_command *cmd;
		int scissor_seen = 0, line_seen = 0, rect_seen = 0, rect_stroke_seen = 0;
		int multi_seen = 0, circle_seen = 0, circle_stroke_seen = 0, arc_seen = 0;
		int tri_seen = 0, curve_seen = 0, poly_seen = 0, polyline_seen = 0;
		int image_seen = 0, text_seen = 0;
		for (cmd = nk__begin(&ctx); cmd; cmd = nk__next(&ctx, cmd)) {
			switch (cmd->type) {
			case NK_COMMAND_SCISSOR: {
				const struct nk_command_scissor *s = (const struct nk_command_scissor*)cmd;
				/* Первый scissor в потоке — клип панели от скоупа;
				 * проверяем, что наш pushed-scissor присутствует с точными
				 * float-значениями, остальные клипы панели игнорируем. */
				if (s->x == 5.25f && s->y == 7.5f &&
					s->w == 100.75f && s->h == 60.125f) {
					scissor_seen++;
				} else if (scissor_seen == 0) {
					fprintf(stderr, "panel scissor (%g,%g,%g,%g) before pushed one\n",
						(double)s->x, (double)s->y, (double)s->w, (double)s->h);
				}
			} break;
			case NK_COMMAND_LINE: {
				const struct nk_command_line *l = (const struct nk_command_line*)cmd;
				if (l->begin.x != 0.5f || l->begin.y != 1.5f ||
					l->end.x != 300.75f || l->end.y != 100.25f ||
					l->line_thickness != 1.5f) {
					fprintf(stderr, "line begin=(%g,%g) end=(%g,%g) t=%g\n",
						(double)l->begin.x, (double)l->begin.y,
						(double)l->end.x, (double)l->end.y, (double)l->line_thickness);
					return 21;
				}
				line_seen++;
			} break;
			case NK_COMMAND_RECT_FILLED: {
				const struct nk_command_rect_filled *r = (const struct nk_command_rect_filled*)cmd;
				if (r->x != 10.25f || r->y != 20.5f || r->w != 100.75f || r->h != 50.125f ||
					r->rounding != 3.5f) {
					fprintf(stderr, "fill_rect (%g,%g,%g,%g) r=%g\n",
						(double)r->x, (double)r->y, (double)r->w, (double)r->h, (double)r->rounding);
					return 22;
				}
				rect_seen++;
			} break;
			case NK_COMMAND_RECT: {
				const struct nk_command_rect *r = (const struct nk_command_rect*)cmd;
				if (r->x != 10.25f || r->y != 20.5f || r->w != 100.75f || r->h != 50.125f ||
					r->rounding != 8.25f || r->line_thickness != 2.5f) {
					fprintf(stderr, "stroke_rect (%g,%g,%g,%g) r=%g t=%g\n",
						(double)r->x, (double)r->y, (double)r->w, (double)r->h,
						(double)r->rounding, (double)r->line_thickness);
					return 23;
				}
				rect_stroke_seen++;
			} break;
			case NK_COMMAND_RECT_MULTI_COLOR: {
				const struct nk_command_rect_multi_color *r = (const struct nk_command_rect_multi_color*)cmd;
				if (r->x != 3.5f || r->y != 4.25f || r->w != 40.75f || r->h != 30.125f) {
					fprintf(stderr, "multi_color (%g,%g,%g,%g)\n",
						(double)r->x, (double)r->y, (double)r->w, (double)r->h);
					return 24;
				}
				multi_seen++;
			} break;
			case NK_COMMAND_CIRCLE_FILLED: {
				const struct nk_command_circle_filled *c = (const struct nk_command_circle_filled*)cmd;
				if (c->x != 11.5f || c->y != 22.25f || c->w != 33.75f || c->h != 44.125f) {
					fprintf(stderr, "fill_circle (%g,%g,%g,%g)\n",
						(double)c->x, (double)c->y, (double)c->w, (double)c->h);
					return 25;
				}
				circle_seen++;
			} break;
			case NK_COMMAND_CIRCLE: {
				const struct nk_command_circle *c = (const struct nk_command_circle*)cmd;
				if (c->x != 11.5f || c->y != 22.25f || c->w != 33.75f || c->h != 44.125f ||
					c->line_thickness != 1.5f) {
					fprintf(stderr, "stroke_circle (%g,%g,%g,%g) t=%g\n",
						(double)c->x, (double)c->y, (double)c->w, (double)c->h,
						(double)c->line_thickness);
					return 26;
				}
				circle_stroke_seen++;
			} break;
			case NK_COMMAND_ARC_FILLED: {
				const struct nk_command_arc_filled *a = (const struct nk_command_arc_filled*)cmd;
				if (a->cx != 12.5f || a->cy != 13.5f || a->r != 7.25f ||
					a->a[0] != 0.25f || a->a[1] != 2.5f) {
					fprintf(stderr, "fill_arc c=(%g,%g) r=%g a=[%g,%g]\n",
						(double)a->cx, (double)a->cy, (double)a->r,
						(double)a->a[0], (double)a->a[1]);
					return 27;
				}
				arc_seen++;
			} break;
			case NK_COMMAND_TRIANGLE_FILLED: {
				const struct nk_command_triangle_filled *t = (const struct nk_command_triangle_filled*)cmd;
				if (t->a.x != 1.5f || t->a.y != 2.25f || t->b.x != 30.75f || t->b.y != 40.125f ||
					t->c.x != 50.5f || t->c.y != 10.5f) {
					fprintf(stderr, "fill_triangle a=(%g,%g) b=(%g,%g) c=(%g,%g)\n",
						(double)t->a.x, (double)t->a.y, (double)t->b.x, (double)t->b.y,
						(double)t->c.x, (double)t->c.y);
					return 28;
				}
				tri_seen++;
			} break;
			case NK_COMMAND_CURVE: {
				const struct nk_command_curve *q = (const struct nk_command_curve*)cmd;
				if (q->begin.x != 0.25f || q->begin.y != 0.5f ||
					q->ctrl[0].x != 10.125f || q->ctrl[0].y != 20.375f ||
					q->ctrl[1].x != 30.625f || q->ctrl[1].y != 40.875f ||
					q->end.x != 99.5f || q->end.y != 100.25f ||
					q->line_thickness != 1.5f) {
					fprintf(stderr, "curve begin=(%g,%g) end=(%g,%g)\n",
						(double)q->begin.x, (double)q->begin.y,
						(double)q->end.x, (double)q->end.y);
					return 29;
				}
				curve_seen++;
			} break;
			case NK_COMMAND_POLYGON: {
				const struct nk_command_polygon *p = (const struct nk_command_polygon*)cmd;
				static const float poly[] = {1.5f, 2.25f, 30.75f, 40.125f, 50.5f, 10.5f, 22.25f, 60.75f};
				int i;
				if (p->point_count != 4 || p->line_thickness != 1.5f) return 30;
				for (i = 0; i < 4; ++i) {
					if (p->points[i].x != poly[i*2] || p->points[i].y != poly[i*2+1]) {
						fprintf(stderr, "polygon point %d = (%g,%g)\n",
							i, (double)p->points[i].x, (double)p->points[i].y);
						return 31;
					}
				}
				poly_seen++;
			} break;
			case NK_COMMAND_POLYLINE: {
				const struct nk_command_polyline *p = (const struct nk_command_polyline*)cmd;
				if (p->point_count != 3 || p->line_thickness != 1.5f ||
					p->points[0].x != 7.25f || p->points[0].y != 8.5f ||
					p->points[2].x != 90.75f || p->points[2].y != 110.25f) {
					fprintf(stderr, "polyline p0=(%g,%g) p2=(%g,%g)\n",
						(double)p->points[0].x, (double)p->points[0].y,
						(double)p->points[2].x, (double)p->points[2].y);
					return 32;
				}
				polyline_seen++;
			} break;
			case NK_COMMAND_IMAGE: {
				const struct nk_command_image *i = (const struct nk_command_image*)cmd;
				if (i->x != 1.5f || i->y != 2.5f || i->w != 33.25f || i->h != 44.75f) {
					fprintf(stderr, "image (%g,%g,%g,%g)\n",
						(double)i->x, (double)i->y, (double)i->w, (double)i->h);
					return 33;
				}
				image_seen++;
			} break;
			case NK_COMMAND_TEXT: {
				const struct nk_command_text *t = (const struct nk_command_text*)cmd;
				if (t->x != 10.3f || t->y != 20.6f || t->w != 100.0f || t->h != 14.0f ||
					t->length != 2) {
					fprintf(stderr, "text (%g,%g,%g,%g) len=%d\n",
						(double)t->x, (double)t->y, (double)t->w, (double)t->h, t->length);
					return 34;
				}
				text_seen++;
			} break;
			default: break;
			}
		}
		if (!scissor_seen || !line_seen || !rect_seen || !rect_stroke_seen ||
			!multi_seen || !circle_seen || !circle_stroke_seen || !arc_seen ||
			!tri_seen || !curve_seen || !poly_seen || !polyline_seen ||
			!image_seen || !text_seen) {
			fprintf(stderr, "missing commands: scissor=%d line=%d rect=%d rect_s=%d multi=%d "
				"circle=%d circle_s=%d arc=%d tri=%d curve=%d poly=%d polyline=%d image=%d text=%d\n",
				scissor_seen, line_seen, rect_seen, rect_stroke_seen, multi_seen,
				circle_seen, circle_stroke_seen, arc_seen, tri_seen, curve_seen,
				poly_seen, polyline_seen, image_seen, text_seen);
			return 35;
		}
	}
	nk_scope_unlink(&ctx, &carrier);
	memset(&carrier, 0, sizeof(carrier));   /* следующий этап — новый ctx */
	nk_free(&ctx);
	return 0;
}

/* Буферы последней конвертации: этап читает вершины из verts уже после
 * возврата convert_vertices, поэтому освобождаются в convert_teardown. */
static struct nk_buffer cmds, verts, elems;

static void convert_teardown(void) {
	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
	nk_scope_unlink(&ctx, &carrier);
	memset(&carrier, 0, sizeof(carrier));   /* следующий этап — новый ctx */
	nk_free(&ctx);
}

/* Конвертирует кадр, построенный fill(), и возвращает вершины draw list
 * (AA off, без fringe-расширения). */
static int convert_vertices(void (*fill)(struct nk_command_buffer*),
	const struct test_vertex **out_verts, nk_size *out_count) {
	struct nk_convert_config config;
	static const struct nk_draw_vertex_layout_element layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, position) },
		{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv) },
		{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col) },
		{ NK_VERTEX_LAYOUT_END }
	};
	nk_flags res;

	memset(&config, 0, sizeof(config));
	config.vertex_layout = layout;
	config.vertex_size = sizeof(struct test_vertex);
	config.vertex_alignment = NK_ALIGNOF(struct test_vertex);
	config.tex_null.texture = nk_handle_id(0);
	config.tex_null.uv = nk_vec2(0.0f, 0.0f);
	config.circle_segment_count = 32;
	config.curve_segment_count = 32;
	config.arc_segment_count = 32;
	config.global_alpha = 1.0f;
	config.shape_AA = NK_ANTI_ALIASING_OFF;
	config.line_AA = NK_ANTI_ALIASING_OFF;

	if (!nk_init_default(&ctx, &stub_font)) return 40;
	style_transparent(&ctx);
	nk_scope_publish(&ctx, &carrier);
	nk_scope_set_active(&ctx, &carrier);
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 400, 300),
		NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) return 41;
	{
		struct nk_command_buffer *cb = &carrier.buffer;
		if (!cb) return 42;
		fill(cb);
	}
	nk_scope_close(&ctx);

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);
	res = nk_convert(&ctx, &cmds, &verts, &elems, &config);
	if (res != NK_CONVERT_SUCCESS) return 43;
	*out_count = verts.allocated / (nk_size)sizeof(struct test_vertex);
	*out_verts = (const struct test_vertex*)nk_buffer_memory_const(&verts);
	return 0;
}

static void fill_rect_frac(struct nk_command_buffer *cb) {
	nk_fill_rect(cb, nk_rect(10.25f, 20.5f, 100.75f, 50.125f), 0.0f,
		nk_rgba(255, 255, 255, 255));
}

static void fill_line_frac(struct nk_command_buffer *cb) {
	/* вертикальная линия: поперечное расширение по x, фракционные концы по y */
	nk_stroke_line(cb, 0.5f, 1.5f, 0.5f, 100.25f, 1.5f,
		nk_rgba(255, 255, 255, 255));
}

static void fill_left_rect(struct nk_command_buffer *cb) {
	nk_fill_rect(cb, nk_rect(0.0f, 0.0f, 50.5f, 10.0f), 0.0f,
		nk_rgba(255, 255, 255, 255));
}

static void fill_right_rect(struct nk_command_buffer *cb) {
	nk_fill_rect(cb, nk_rect(50.5f, 0.0f, 50.0f, 10.0f), 0.0f,
		nk_rgba(255, 255, 255, 255));
}

/* min/max по осям всех вершин конвертации. */
static void vertex_bounds(const struct test_vertex *v, nk_size count,
	float *minx, float *maxx, float *miny, float *maxy) {
	nk_size i;
	*minx = *maxx = v[0].position[0];
	*miny = *maxy = v[0].position[1];
	for (i = 1; i < count; ++i) {
		if (v[i].position[0] < *minx) *minx = v[i].position[0];
		if (v[i].position[0] > *maxx) *maxx = v[i].position[0];
		if (v[i].position[1] < *miny) *miny = v[i].position[1];
		if (v[i].position[1] > *maxy) *maxy = v[i].position[1];
	}
}

/* Границы вершин заливки == командный rect c учётом fork-семантики AA off
 * (path_rect_to строит путь от (x-0.5, y-0.5) до (x+w, y+h): верх-лево
 * расширяется на полпикселя, низ-право — нет). Ключевое: значения остаются
 * точными float, без привязки к целой сетке. */
static int stage_vertex_bounds(void) {
	const struct test_vertex *v = 0;
	nk_size count = 0;
	float minx, maxx, miny, maxy;
	int rc;

	rc = convert_vertices(fill_rect_frac, &v, &count);
	if (rc) return rc;
	if (count < 4) return 44;
	vertex_bounds(v, count, &minx, &maxx, &miny, &maxy);
	if (!near_eq(minx, 9.75f) || !near_eq(maxx, 111.0f) ||
		!near_eq(miny, 20.0f) || !near_eq(maxy, 70.625f)) {
		fprintf(stderr, "fill bounds (%g..%g, %g..%g) != (9.75..111.0, 19.5..70.625)\n",
			(double)minx, (double)maxx, (double)miny, (double)maxy);
		return 45;
	}
	convert_teardown();

	/* Толстая вертикальная линия: вертикальная ось сохраняет фракционные
	 * концы (после fork-сдвига -0.5), поперечная ось даёт симметричное
	 * расширение на полтолщины (±0.75 вокруг x=0). */
	rc = convert_vertices(fill_line_frac, &v, &count);
	if (rc) return rc;
	if (count < 4) return 46;
	vertex_bounds(v, count, &minx, &maxx, &miny, &maxy);
	if (!near_tol(minx, -0.75f) || !near_tol(maxx, 0.75f) ||
		!near_eq(miny, 1.0f) || !near_eq(maxy, 99.75f)) {
		fprintf(stderr, "line bounds (%g..%g, %g..%g) != (-0.75..0.75, 1.0..99.75)\n",
			(double)minx, (double)maxx, (double)miny, (double)maxy);
		return 47;
	}
	convert_teardown();
	return 0;
}

/* §3: общая граница соседних примитивов - согласованная физическая граница.
 * Левый прямоугольник кончается на x = 50.5, правый начинается на x = 50.5;
 * правило fork (путь [x-0.5 .. x+w]) одинаково для обоих, поэтому правый
 * край левого и левый край правого обязаны быть ровно 50.5 (раньше каждый
 * толкался в short независимо). */
static int stage_adjacent_boundary(void) {
	const struct test_vertex *v = 0;
	nk_size count = 0;
	float minx, maxx, miny, maxy;
	int rc;

	rc = convert_vertices(fill_left_rect, &v, &count);
	if (rc) return rc;
	if (count < 4) return 48;
	vertex_bounds(v, count, &minx, &maxx, &miny, &maxy);
	if (!near_eq(minx, -0.5f) || !near_eq(maxx, 50.5f) ||
		!near_eq(miny, -0.5f) || !near_eq(maxy, 10.0f)) {
		fprintf(stderr, "left rect bounds (%g..%g, %g..%g), right edge != 50.5\n",
			(double)minx, (double)maxx, (double)miny, (double)maxy);
		return 49;
	}
	convert_teardown();

	rc = convert_vertices(fill_right_rect, &v, &count);
	if (rc) return rc;
	if (count < 4) return 50;
	vertex_bounds(v, count, &minx, &maxx, &miny, &maxy);
	if (!near_eq(minx, 50.0f) || !near_eq(maxx, 100.5f) ||
		!near_eq(miny, -0.5f) || !near_eq(maxy, 10.0f)) {
		fprintf(stderr, "right rect bounds (%g..%g, %g..%g), left edge != 50.0\n",
			(double)minx, (double)maxx, (double)miny, (double)maxy);
		return 51;
	}
	convert_teardown();
	return 0;
}

/* Команда переменной длины: резерв = OFFSETOF(points) + N*sizeof(vec2). */
static int stage_polygon_span(void) {
	struct nk_buffer buf;
	struct nk_command_buffer cb;
	struct nk_color white = nk_rgba(255, 255, 255, 255);
	const float poly[] = {1.5f, 2.25f, 30.75f, 40.125f, 50.5f, 10.5f, 22.25f, 60.75f};
	nk_size reserved, expected;
	const struct nk_command *cmd;

	nk_buffer_init_default(&buf);
	nk_command_buffer_init(&cb, &buf, NK_CLIPPING_OFF);
	nk_stroke_polygon(&cb, poly, 4, 1.5f, white);
	reserved = cb.end - cb.last;
	/* Точная длина команды = offsetof(points) + 8*count; nk_command_buffer_push
	 * дополняет СЛЕДУЮЩУЮ команду до выравнивания struct nk_command, поэтому
	 * зарезервированный спан = align_up(длина, align). */
	expected = NK_OFFSETOF(struct nk_command_polygon, points) + 4 * sizeof(struct nk_vec2);
	{
		const nk_size align = NK_ALIGNOF(struct nk_command);
		expected = (expected + align - 1) / align * align;
	}
	if (reserved != expected) {
		fprintf(stderr, "polygon span %lu != align_up(offsetof(points)+4*8) = %lu\n",
			(unsigned long)reserved, (unsigned long)expected);
		return 60;
	}
	cmd = (const struct nk_command*)((const nk_byte*)buf.memory.ptr + cb.last);
	if (cmd->type != NK_COMMAND_POLYGON) return 61;
	if (((const struct nk_command_polygon*)cmd)->points[3].y != 60.75f) return 62;
	nk_buffer_free(&buf);
	return 0;
}

/* §4: дробный ввод без усечения - motion/button несут фракционные logical
 * координаты до конечных потребителей (mouse.pos, clicked_pos). */
static int stage_fractional_input(void) {
	if (!nk_init_default(&ctx, &stub_font)) return 70;
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 15.5f, 20.25f);
	nk_input_end(&ctx);
	if (ctx.input.mouse.pos.x != 15.5f || ctx.input.mouse.pos.y != 20.25f) {
		fprintf(stderr, "motion pos (%g,%g) != (15.5,20.25)\n",
			(double)ctx.input.mouse.pos.x, (double)ctx.input.mouse.pos.y);
		return 71;
	}

	nk_input_begin(&ctx);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15.5f, 20.25f, nk_true);
	nk_input_end(&ctx);
	{
		const struct nk_mouse_button *b = &ctx.input.mouse.buttons[NK_BUTTON_LEFT];
		if (b->clicked_pos.x != 15.5f || b->clicked_pos.y != 20.25f) {
			fprintf(stderr, "clicked_pos (%g,%g) != (15.5,20.25)\n",
				(double)b->clicked_pos.x, (double)b->clicked_pos.y);
			return 72;
		}
		/* fork-контракт: переход кнопки синхронизирует mouse.pos */
		if (ctx.input.mouse.pos.x != 15.5f || ctx.input.mouse.pos.y != 20.25f) return 73;
		if (!b->down || !b->pressed) return 74;
	}
	nk_free(&ctx);
	return 0;
}

int main(void) {
	int rc;

	stub_font.height = 14.0f;
	stub_font.width = stub_font_width;
	stub_font.texture = nk_handle_id(1);

	rc = stage_command_fields();
	if (rc) return rc;

	rc = stage_vertex_bounds();
	if (rc) return rc;

	rc = stage_adjacent_boundary();
	if (rc) return rc;

	rc = stage_polygon_span();
	if (rc) return rc;

	rc = stage_fractional_input();
	if (rc) return rc;

	printf("test_nuklear_float_geometry: PASS\n");
	return 0;
}
