/* G01: бэкенд загружает в GPU используемые байты конвертации, а не ёмкость.
 *
 * Бэкенд (nuklear_sdl3_gl3.h) после nk_convert вызывает glBufferData с
 * размером dev->vertices.allocated / dev->elements.allocated. Этот тест
 * фиксирует семантику форка, на которую опирается загрузка:
 *
 * 1. Конвертация аллоцирует vertices/elements только с FRONT-стороны,
 *    поэтому buffer->allocated равен точно байтам, на которые ссылается
 *    список команд: elements.allocated == сумме elem_count * sizeof
 *    (nk_draw_index), vertices.allocated == vertex_count * vertex_size.
 * 2. AA-скретч (normals примитивов с толщиной/сглаживанием) снимается
 *    mark/reset до конца конвертации - allocated его не учитывает.
 * 3. nk_buffer_total() - это размер блока (ёмкость): после роста блока на
 *    большом кадре он остаётся большим и на маленьком кадре, то есть старая
 *    загрузка nk_buffer_total переносила в GPU ёмкость всех прошлых кадров.
 *
 * usage: test_buffer_used_bytes
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

static struct nk_context ctx;

static float dummy_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font dummy_font;

static void fill_convert_config(struct nk_convert_config *config) {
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
	config->shape_AA = NK_ANTI_ALIASING_ON;
	config->line_AA = NK_ANTI_ALIASING_ON;
}

/* Проверка 1: allocated == точно байты, на которые ссылается команда. */
static int test_used_bytes_exact(void) {
	if (!nk_begin(&ctx, "exact", nk_rect(0, 0, 400, 300), 0)) return 10;
	struct nk_command_buffer *canvas = nk_window_get_canvas(&ctx);
	if (!canvas) return 11;
	struct nk_color white = nk_rgba(255, 255, 255, 255);

	/* Смесь примитивов: rects без скретча + примитивы с AA-скретчем
	 * (толстая линия, круг, кривая) + stroke-версии. */
	for (int i = 0; i < 40; i++)
		nk_fill_rect(canvas, nk_rect((float)(i % 20) * 10.0f, (float)(i / 20) * 40.0f, 30.0f, 20.0f), 3.0f, white);
	nk_stroke_line(canvas, 0.0f, 200.0f, 380.0f, 250.0f, 5.0f, white);
	nk_stroke_line(canvas, 0.0f, 220.0f, 380.0f, 230.0f, 1.0f, white);
	nk_fill_circle(canvas, nk_rect(10, 10, 50, 50), white);
	nk_stroke_circle(canvas, nk_rect(70, 10, 50, 50), 3.0f, white);
	nk_fill_triangle(canvas, 100.0f, 10.0f, 130.0f, 60.0f, 70.0f, 60.0f, white);
	nk_stroke_curve(canvas, 150.0f, 50.0f, 180.0f, 10.0f, 210.0f, 90.0f, 240.0f, 50.0f, 4.0f, white);
	{
		static const float pl_points[] = {260.0f, 20.0f, 290.0f, 60.0f, 320.0f, 20.0f, 350.0f, 60.0f};
		nk_stroke_polyline(canvas, pl_points, 4, 5.0f, white);
	}
	nk_end(&ctx);

	struct nk_convert_config config;
	fill_convert_config(&config);
	struct nk_buffer cmds, vertices, elements;
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	nk_flags result = nk_convert(&ctx, &cmds, &vertices, &elements, &config);
	if (result != NK_CONVERT_SUCCESS) {
		fprintf(stderr, "nk_convert failed: %lu\n", (unsigned long)result);
		return 12;
	}

	size_t command_elements = 0;
	const struct nk_draw_command *draw = nk__draw_begin(&ctx, &cmds);
	while (draw) {
		command_elements += draw->elem_count;
		draw = nk__draw_next(draw, &cmds, &ctx);
	}
	if (!command_elements) {
		fprintf(stderr, "no draw commands produced\n");
		return 13;
	}

	if (elements.allocated != command_elements * sizeof(nk_draw_index)) {
		fprintf(stderr, "elements.allocated %zu != referenced %zu\n",
			(size_t)elements.allocated, command_elements * sizeof(nk_draw_index));
		return 14;
	}
	if (elements.allocated % sizeof(nk_draw_index)) {
		fprintf(stderr, "elements.allocated %zu not index-multiple\n", (size_t)elements.allocated);
		return 15;
	}
	if (vertices.allocated != (size_t)ctx.draw_list.vertex_count * sizeof(struct test_vertex)) {
		fprintf(stderr, "vertices.allocated %zu != vertex_count*vertex_size %u*%zu\n",
			(size_t)vertices.allocated, (unsigned)ctx.draw_list.vertex_count,
			sizeof(struct test_vertex));
		return 16;
	}

	/* Все индексы указывают внутрь диапазона, который загрузил бы бэкенд. */
	size_t vertex_capacity_used = vertices.allocated / sizeof(struct test_vertex);
	const nk_draw_index *indices = (const nk_draw_index *)nk_buffer_memory_const(&elements);
	for (size_t i = 0; i < command_elements; i++) {
		if ((unsigned)indices[i] >= vertex_capacity_used) {
			fprintf(stderr, "index %zu = %u outside uploaded vertices %zu\n",
				i, (unsigned)indices[i], vertex_capacity_used);
			return 17;
		}
	}

	/* Контраст со старым поведением: nk_buffer_total - ёмкость блока. */
	if (nk_buffer_total(&vertices) < vertices.allocated ||
		nk_buffer_total(&elements) < elements.allocated) {
		fprintf(stderr, "total() below allocated: vtx %zu/%zu idx %zu/%zu\n",
			(size_t)nk_buffer_total(&vertices), (size_t)vertices.allocated,
			(size_t)nk_buffer_total(&elements), (size_t)elements.allocated);
		return 18;
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
	nk_end(&ctx);
	return 0;
}

/* Проверка 2: маленький кадр после большого - ёмкость сохраняется, allocated
 * падает. Именно кадр-за-кадром бэкенд переиспользует dev->vertices/dev->elements
 * (nk_buffer_clear, без free), поэтому старая загрузка переносила бы в GPU
 * ёмкость крупнейшего кадра бесконечно долго. */
static int test_capacity_persists(void) {
	struct nk_convert_config config;
	fill_convert_config(&config);
	struct nk_buffer cmds, vertices, elements;
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);

	/* Большой кадр: растит блоки. */
	if (!nk_begin(&ctx, "large", nk_rect(0, 0, 400, 300), 0)) return 20;
	struct nk_command_buffer *canvas = nk_window_get_canvas(&ctx);
	if (!canvas) return 21;
	struct nk_color white = nk_rgba(255, 255, 255, 255);
	for (int i = 0; i < 5000; i++)
		nk_fill_rect(canvas, nk_rect((float)(i % 200) * 2.0f, (float)(i / 200) * 2.0f, 30.0f, 20.0f), 2.0f, white);
	nk_end(&ctx);
	if (nk_convert(&ctx, &cmds, &vertices, &elements, &config) != NK_CONVERT_SUCCESS) return 22;
	nk_clear(&ctx);
	nk_size large_capacity = nk_buffer_total(&vertices);
	nk_size large_used = vertices.allocated;
	if (large_used < 1000 * sizeof(struct test_vertex)) {
		fprintf(stderr, "large frame unexpectedly small: %zu bytes\n", (size_t)large_used);
		return 23;
	}

	/* Маленький кадр в те же буферы (как в бэкенде: clear + convert). */
	nk_buffer_clear(&cmds);
	nk_buffer_clear(&vertices);
	nk_buffer_clear(&elements);
	if (!nk_begin(&ctx, "small", nk_rect(0, 0, 400, 300), 0)) return 24;
	canvas = nk_window_get_canvas(&ctx);
	if (!canvas) return 25;
	nk_fill_rect(canvas, nk_rect(5, 5, 100, 50), 0.0f, white);
	nk_end(&ctx);
	if (nk_convert(&ctx, &cmds, &vertices, &elements, &config) != NK_CONVERT_SUCCESS) return 26;

	if (nk_buffer_total(&vertices) != large_capacity) {
		fprintf(stderr, "capacity shrunk: %zu -> %zu\n",
			(size_t)large_capacity, (size_t)nk_buffer_total(&vertices));
		return 27;
	}
	if (vertices.allocated >= large_used) {
		fprintf(stderr, "used did not shrink: %zu >= %zu\n",
			(size_t)vertices.allocated, (size_t)large_used);
		return 28;
	}
	/* Старметод загружал бы ёмкость, минимум на порядок превышающую нужное. */
	if (nk_buffer_total(&vertices) < vertices.allocated * 4) {
		fprintf(stderr, "waste not demonstrated: capacity %zu, used %zu\n",
			(size_t)nk_buffer_total(&vertices), (size_t)vertices.allocated);
		return 29;
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
	nk_clear(&ctx);
	return 0;
}

int main(void) {
	dummy_font.width = dummy_font_width;
	dummy_font.height = 18.0f;
	if (!nk_init_default(&ctx, &dummy_font)) return 2;
	ctx.style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	ctx.style.window.header.normal = nk_style_item_color(nk_rgba(0, 0, 0, 0));

	int status = test_used_bytes_exact();
	if (status) return status;
	printf("OK allocated == referenced bytes (FRONT semantics, AA scratch excluded)\n");

	status = test_capacity_persists();
	if (status) return status;
	printf("OK capacity persists across frames, used bytes shrink (old upload = waste)\n");

	return 0;
}
