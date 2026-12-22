/* B03: специализированная запись вершин для стандартного лейаута
 * float2(pos)+float2(uv)+R32G32B32A32_FLOAT(color) (Q2: линейный float RGBA,
 * 32 байта на вершину). Путь выбирается один раз в nk_draw_list_setup
 * (nk_draw_vertex_layout_is_fast) и обязан давать побитово ту же геометрию,
 * что общий путь разбора лейаута.
 *
 * Два draw list'а с одинаковым конфигом: fast (флаг выставлен setup'ом) и
 * generic (флаг сброшен вручную). В оба записывается одна и та же
 * последовательность примитивов (fill/stroke с AA, окружности, полигоны,
 * multi-color rect, image-команда). Сравниваются число вершин, элементов,
 * команд и побайтово vertex/index буферы.
 *
 * Дополнительно: нестандартный лейаут (SSHORT-позиции, RGBA32-цвет,
 * vertex_size 16) не распознаётся как fast (флаг 0) и продолжает работать
 * общим путём — заодно покрывает u8-упаковку RGBA32 в nk_draw_vertex_color.
 *
 * usage: test_nuklear_b03_vertex_fast
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	float pos[2];
	float uv[2];
	float color[4];
} b03_vertex;

static const struct nk_draw_vertex_layout_element b03_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 8 },
	{ NK_VERTEX_COLOR, NK_FORMAT_R32G32B32A32_FLOAT, 16 },
	{ NK_VERTEX_LAYOUT_END }
};

static const struct nk_draw_vertex_layout_element b03_odd_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_SSHORT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 4 },
	{ NK_VERTEX_COLOR, NK_FORMAT_RGBA32, 12 },
	{ NK_VERTEX_LAYOUT_END }
};

static struct nk_buffer b03_cmds[3], b03_vertices[3], b03_elements[3];
static struct nk_draw_list b03_fast, b03_slow, b03_odd;

static void record_sequence(struct nk_draw_list *list) {
	const struct nk_vec2 fan[5] = {
		{ 10.0f, 10.0f }, { 90.0f, 15.0f }, { 85.0f, 80.0f },
		{ 30.0f, 88.0f }, { 12.0f, 60.0f }
	};
	const struct nk_vec2 poly[4] = {
		{ 110.0f, 20.0f }, { 150.0f, 45.0f }, { 130.0f, 90.0f }, { 95.0f, 70.0f }
	};

	nk_draw_list_fill_rect(list, nk_rect(5, 5, 100, 50), nk_rgb(200, 30, 90), 6.0f);
	nk_draw_list_fill_rect_multi_color(list, nk_rect(20, 20, 60, 40),
		nk_rgba(255, 0, 0, 255), nk_rgba(0, 255, 0, 128),
		nk_rgba(0, 0, 255, 64), nk_rgba(255, 255, 0, 200));
	nk_draw_list_stroke_rect(list, nk_rect(8, 8, 90, 44), nk_rgb(255, 255, 255), 3.0f, 2.5f);
	nk_draw_list_fill_circle(list, nk_vec2(60, 60), 25.0f, nk_rgba(10, 200, 100, 255), 22);
	nk_draw_list_stroke_circle(list, nk_vec2(60, 60), 30.0f, nk_rgba(255, 255, 0, 255), 22, 1.0f);
	nk_draw_list_fill_poly_convex(list, fan, 5, nk_rgba(90, 90, 200, 255), NK_ANTI_ALIASING_ON);
	nk_draw_list_stroke_poly_line(list, poly, 4, nk_rgb(255, 128, 0), NK_STROKE_OPEN, 3.0f, NK_ANTI_ALIASING_ON);
	nk_draw_list_stroke_poly_line(list, poly, 4, nk_rgb(0, 255, 255), NK_STROKE_CLOSED, 1.5f, NK_ANTI_ALIASING_ON);
	struct nk_image img;
	memset(&img, 0, sizeof(img));
	img.handle = nk_handle_id(9);
	img.w = 30;
	img.h = 30;
	nk_draw_list_add_image(list, img, nk_rect(120, 120, 30, 30), nk_rgb(255, 255, 255));
}

int main(void) {
	int fails = 0;
	struct nk_convert_config cfg;
	unsigned vi, ei, ci;
	size_t v_bytes;
	b03_vertex probe;
	(void)probe;

	memset(&cfg, 0, sizeof(cfg));
	cfg.global_alpha = 1.0f;
	cfg.line_AA = NK_ANTI_ALIASING_ON;
	cfg.shape_AA = NK_ANTI_ALIASING_ON;
	cfg.circle_segment_count = 22;
	cfg.arc_segment_count = 22;
	cfg.curve_segment_count = 22;
	cfg.vertex_size = sizeof(b03_vertex);
	cfg.vertex_layout = b03_layout;

	nk_buffer_init_default(&b03_cmds[0]);
	nk_buffer_init_default(&b03_vertices[0]);
	nk_buffer_init_default(&b03_elements[0]);
	nk_buffer_init_default(&b03_cmds[1]);
	nk_buffer_init_default(&b03_vertices[1]);
	nk_buffer_init_default(&b03_elements[1]);
	nk_buffer_init_default(&b03_cmds[2]);
	nk_buffer_init_default(&b03_vertices[2]);
	nk_buffer_init_default(&b03_elements[2]);

	nk_draw_list_init(&b03_fast);
	nk_draw_list_init(&b03_slow);
	nk_draw_list_init(&b03_odd);
	nk_draw_list_setup(&b03_fast, &cfg, &b03_cmds[0], &b03_vertices[0], &b03_elements[0],
		NK_ANTI_ALIASING_ON, NK_ANTI_ALIASING_ON);
	nk_draw_list_setup(&b03_slow, &cfg, &b03_cmds[1], &b03_vertices[1], &b03_elements[1],
		NK_ANTI_ALIASING_ON, NK_ANTI_ALIASING_ON);
	b03_slow.fast_vertex_layout = 0; /* форсируем общий путь при том же лейауте */

	/* распознавание лейаутов */
	if (!b03_fast.fast_vertex_layout) {
		printf("b03 detect: FAIL standard layout not detected as fast\n");
		fails++;
	}
	{
		struct nk_convert_config odd_cfg = cfg;
		odd_cfg.vertex_size = 16;
		odd_cfg.vertex_layout = b03_odd_layout;
		nk_draw_list_setup(&b03_odd, &odd_cfg, &b03_cmds[2], &b03_vertices[2], &b03_elements[2],
			NK_ANTI_ALIASING_ON, NK_ANTI_ALIASING_ON);
		if (b03_odd.fast_vertex_layout) {
			printf("b03 detect: FAIL non-standard layout detected as fast\n");
			fails++;
		}
	}

	record_sequence(&b03_fast);
	record_sequence(&b03_slow);

	/* одинаковые счётчики */
	if (b03_fast.vertex_count != b03_slow.vertex_count) {
		printf("b03 counts: FAIL vertices %u != %u\n",
			b03_fast.vertex_count, b03_slow.vertex_count);
		fails++;
	}
	if (b03_fast.element_count != b03_slow.element_count) {
		printf("b03 counts: FAIL elements %u != %u\n",
			b03_fast.element_count, b03_slow.element_count);
		fails++;
	}
	if (b03_fast.cmd_count != b03_slow.cmd_count) {
		printf("b03 counts: FAIL commands %u != %u\n",
			b03_fast.cmd_count, b03_slow.cmd_count);
		fails++;
	}

	v_bytes = (size_t)b03_fast.vertex_count * cfg.vertex_size;

	/* вершины: побитово float-поля и линейный float-цвет через один и тот
	 * же nk_rgba_f (fast) / nk_draw_vertex_color-FLOAT-кейс (general) */
	if (!fails && v_bytes) {
		const b03_vertex *a = b03_vertices[0].memory.ptr;
		const b03_vertex *b = b03_vertices[1].memory.ptr;
		for (vi = 0; vi < b03_fast.vertex_count; vi++) {
			if (memcmp(&a[vi], &b[vi], sizeof(b03_vertex)) != 0) {
				printf("b03 vertices: FAIL mismatch at vertex %u: "
					"pos=(%f,%f) uv=(%f,%f) color=(%.6f,%.6f,%.6f,%.6f) vs "
					"pos=(%f,%f) uv=(%f,%f) color=(%.6f,%.6f,%.6f,%.6f)\n",
					vi, a[vi].pos[0], a[vi].pos[1], a[vi].uv[0], a[vi].uv[1],
					a[vi].color[0], a[vi].color[1], a[vi].color[2], a[vi].color[3],
					b[vi].pos[0], b[vi].pos[1], b[vi].uv[0], b[vi].uv[1],
					b[vi].color[0], b[vi].color[1], b[vi].color[2], b[vi].color[3]);
				fails++;
				break;
			}
		}
	}
	if (!fails && v_bytes) printf("b03 vertices: ok (%u vertices)\n", b03_fast.vertex_count);

	/* Q2: семантика домена — первый fill_rect (nk_rgb(200,30,90)) обязан нести
	 * sRGB-decode байтов ровно один раз (линейный float, альфа 1.0). */
	if (!fails && v_bytes) {
		const b03_vertex *a = b03_vertices[0].memory.ptr;
		double c0 = 200.0/255.0, c1 = 30.0/255.0, c2 = 90.0/255.0;
		float e0 = (float)((c0 <= 0.04045) ? c0/12.92 : pow((c0+0.055)/1.055, 2.4));
		float e1 = (float)((c1 <= 0.04045) ? c1/12.92 : pow((c1+0.055)/1.055, 2.4));
		float e2 = (float)((c2 <= 0.04045) ? c2/12.92 : pow((c2+0.055)/1.055, 2.4));
		float d;
		int sem_fail = 0;
		d = a[0].color[0] - e0; if (d < 0) d = -d;
		if (d > 1e-6f) sem_fail = 1;
		d = a[0].color[1] - e1; if (d < 0) d = -d;
		if (d > 1e-6f) sem_fail = 1;
		d = a[0].color[2] - e2; if (d < 0) d = -d;
		if (d > 1e-6f) sem_fail = 1;
		if (a[0].color[3] != 1.0f) sem_fail = 1;
		if (sem_fail) {
			printf("b03 domain: FAIL vertex 0 color=(%.8f,%.8f,%.8f,%.8f) "
				"expected linear decode of (200,30,90,255)\n",
				a[0].color[0], a[0].color[1], a[0].color[2], a[0].color[3]);
			fails++;
		} else {
			printf("b03 domain: ok (linear decode applied once)\n");
		}
	}

	/* индексы побайтово */
	{
		const nk_draw_index *ea = b03_elements[0].memory.ptr;
		const nk_draw_index *eb = b03_elements[1].memory.ptr;
		for (ei = 0; ei < b03_fast.element_count; ei++) {
			if (ea[ei] != eb[ei]) {
				printf("b03 elements: FAIL mismatch at %u: %u vs %u\n",
					ei, (unsigned)ea[ei], (unsigned)eb[ei]);
				fails++;
				break;
			}
		}
		if (!fails) printf("b03 elements: ok (%u indices)\n", b03_fast.element_count);
	}

	/* команды: полевое сравнение - у struct nk_draw_command есть незаписанный
	 * хвостовой padding, memcmp сравнивал бы мусор из malloc */
	{
		unsigned cmd_fail = 0;
		const struct nk_draw_command *ca, *cb;
		unsigned total = b03_fast.cmd_count;
		ca = nk__draw_list_begin(&b03_fast, &b03_cmds[0]);
		cb = nk__draw_list_begin(&b03_slow, &b03_cmds[1]);
		for (ci = 0; ci < total && ca && cb; ci++) {
			if (ca->elem_count != cb->elem_count ||
				ca->clip_rect.x != cb->clip_rect.x || ca->clip_rect.y != cb->clip_rect.y ||
				ca->clip_rect.w != cb->clip_rect.w || ca->clip_rect.h != cb->clip_rect.h ||
				ca->texture.id != cb->texture.id ||
#ifdef NK_INCLUDE_COMMAND_USERDATA
				ca->userdata.id != cb->userdata.id ||
#endif
				0) cmd_fail = 1;
			ca = nk__draw_list_next(ca, &b03_cmds[0], &b03_fast);
			cb = nk__draw_list_next(cb, &b03_cmds[1], &b03_slow);
		}
		if (cmd_fail) {
			printf("b03 commands: FAIL draw command fields differ\n");
			fails++;
		} else {
			printf("b03 commands: ok (%u commands)\n", total);
		}
	}

	/* нестандартный лейаут продолжает писать общим путём */
	record_sequence(&b03_odd);
	if (!b03_odd.vertex_count) {
		printf("b03 odd: FAIL generic path produced no vertices\n");
		fails++;
	}

	if (fails) {
		printf("test_nuklear_b03_vertex_fast: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b03_vertex_fast: PASS\n");
	return 0;
}
