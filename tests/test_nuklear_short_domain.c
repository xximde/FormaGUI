/* 0.9.0-A numeric safety: Nuklear fork command domain, no FormaGUI API.
 *
 * 1. Rounding/thickness domain (2.0.0 float command format): geometry fields
 *    are float, so no saturation to [0, 65535] exists anymore. The fork still
 *    validates style values only as finite/non-negative, so the push layer
 *    clamps negative rounding to 0 (NaN fails both comparisons and stores 0)
 *    and passes large values through unchanged. Verify the exact stored
 *    values for 1e9, NaN, -5, 65535.5, 4 and thickness 70000.
 *
 * 2. G02 32-bit vertex index domain: a dense scene beyond the old 65535
 *    (nk_ushort) ceiling converts completely - no drops, no wrapped indices.
 *    Vertex/index exhaustion of fixed (static) buffers must surface in the
 *    nk_convert status (NK_CONVERT_VERTEX/ELEMENT_BUFFER_FULL) instead of
 *    passing silently. A04 contract: a budget that fits only the final
 *    allocations forces the AA-scratch fallback and surfaces as
 *    NK_CONVERT_VERTEX_BUFFER_FULL (no false SUCCESS); a block-capacity
 *    budget (covers the transient scratch peak) converts with SUCCESS.
 *
 * usage: test_nuklear_short_domain
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */
#include "nuklear_config.h"
#include "nuklear.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

static struct nk_context ctx;
/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin. Предмет
 * теста — домен команд и статусы nk_convert; реестр окон по имени нужен только
 * как способ наполнить arena командами. Запись — память теста, и кадрового GC
 * в nk_clear больше нет: со списка она уходит сама, перед nk_free. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static nk_bool frame_begin(struct nk_context *ctx, struct nk_rect bounds, nk_flags flags) {
	nk_clear(ctx);                     /* новый кадр: ctx->seq++ и освобождение арены */
	nk_scope_publish(ctx, &carrier);   /* порядок списка = порядок открытий = z-порядок */
	nk_scope_set_active(ctx, &carrier);/* зеркало ctx->active — решение вызывающей стороны */
	return nk_scope_open(ctx, &carrier, bounds, flags);
}

static void frame_end(struct nk_context *ctx) {
	nk_scope_close(ctx);
}

static float dummy_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font dummy_font;

static int test_rounding_domain(void) {
	if (!frame_begin(&ctx, nk_rect(0, 0, 400, 300), 0)) return 10;

	struct nk_command_buffer *canvas = &carrier.buffer;
	if (!canvas) return 11;
	struct nk_color white = nk_rgba(255, 255, 255, 255);
	nk_fill_rect(canvas, nk_rect(10, 10, 100, 50), 1.0e9f, white);
	nk_fill_rect(canvas, nk_rect(10, 70, 100, 50), NAN, white);
	nk_fill_rect(canvas, nk_rect(10, 130, 100, 50), -5.0f, white);
	nk_fill_rect(canvas, nk_rect(10, 190, 100, 50), 65535.5f, white);
	nk_fill_rect(canvas, nk_rect(10, 250, 100, 40), 4.0f, white);
	nk_stroke_rect(canvas, nk_rect(120, 10, 100, 50), 70000.0f, 70000.0f, white);

	const float expected[] = {1.0e9f, 0.0f, 0.0f, 65535.5f, 4.0f, 70000.0f};
	size_t found = 0;
	const struct nk_command *cmd = 0;
	nk_foreach(cmd, &ctx) {
		if (cmd->type != NK_COMMAND_RECT && cmd->type != NK_COMMAND_RECT_FILLED) continue;
		float rounding = cmd->type == NK_COMMAND_RECT
			? ((const struct nk_command_rect *)cmd)->rounding
			: ((const struct nk_command_rect_filled *)cmd)->rounding;
		if (found >= sizeof(expected) / sizeof(expected[0])) {
			fprintf(stderr, "unexpected extra rect command\n");
			return 12;
		}
		if (rounding != expected[found]) {
			fprintf(stderr, "rect #%zu rounding %g, expected %g\n",
				found, (double)rounding, (double)expected[found]);
			return 13;
		}
		found++;
	}
	if (found != sizeof(expected) / sizeof(expected[0])) {
		fprintf(stderr, "rect commands found %zu, expected %zu\n", found,
			sizeof(expected) / sizeof(expected[0]));
		return 14;
	}
	frame_end(&ctx);
	return 0;
}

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

/* Конвертирует текущий кадр и проверяет базовую консистентность draw list. */
static int convert_and_measure(size_t *out_vertices, size_t *out_elements) {
	struct nk_convert_config config;
	fill_convert_config(&config);

	struct nk_buffer cmds, vertices, elements;
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	nk_flags result = nk_convert(&ctx, &cmds, &vertices, &elements, &config);
	if (result != NK_CONVERT_SUCCESS) {
		fprintf(stderr, "nk_convert failed: %lu\n", (unsigned long)result);
		return 22;
	}

	size_t total_elements = ctx.draw_list.element_count;
	size_t command_elements = 0;
	const struct nk_draw_command *draw = nk__draw_begin(&ctx, &cmds);
	while (draw) {
		command_elements += draw->elem_count;
		draw = nk__draw_next(draw, &cmds, &ctx);
	}
	if (command_elements != total_elements) {
		fprintf(stderr, "element accounting mismatch: commands %zu, buffer %zu\n",
			command_elements, total_elements);
		return 23;
	}

	const nk_draw_index *indices = (const nk_draw_index *)nk_buffer_memory_const(&elements);
	for (size_t i = 0; i < total_elements; i++) {
		if ((unsigned)indices[i] >= ctx.draw_list.vertex_count) {
			fprintf(stderr, "index %zu = %u out of vertex range %u\n",
				i, (unsigned)indices[i], (unsigned)ctx.draw_list.vertex_count);
			return 24;
		}
	}

	*out_vertices = ctx.draw_list.vertex_count;
	*out_elements = total_elements;
	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
	return 0;
}

static int build_rect_frame(int rects) {
	nk_clear(&ctx);
	if (!frame_begin(&ctx, nk_rect(0, 0, 400, 300), 0)) return 20;
	struct nk_command_buffer *canvas = &carrier.buffer;
	if (!canvas) return 21;
	struct nk_color white = nk_rgba(255, 255, 255, 255);
	for (int i = 0; i < rects; i++)
		nk_fill_rect(canvas, nk_rect((float)(i % 360), (float)(i % 260), 40.0f, 30.0f), 2.0f, white);
	frame_end(&ctx);
	return 0;
}

static int test_index_domain_32bit(void) {
	/* Калибровочный кадр: сколько вершин/индексов даёт один rect. */
	int status = build_rect_frame(1000);
	if (status) return status;
	size_t cal_vertices = 0, cal_elements = 0;
	status = convert_and_measure(&cal_vertices, &cal_elements);
	if (status) return status;
	if (cal_vertices < (size_t)1000) return 25;
	size_t per_rect_vertices = cal_vertices / (size_t)1000;
	size_t per_rect_elements = cal_elements / (size_t)1000;

	/* Основной кадр: объём заведомо превышает старый 16-битный потолок.
	 * С 32-битными индексами конвертируется целиком: ни один примитив
	 * не отбрасывается, ни один индекс не оборачивается (это проверяет
	 * convert_and_measure по диапазону вершин). */
	const int rects = 20000;
	status = build_rect_frame(rects);
	if (status) return status;
	size_t vertices = 0, elements = 0;
	status = convert_and_measure(&vertices, &elements);
	if (status) return status;

	if (vertices <= 65535) {
		fprintf(stderr, "scene stayed within the old 16-bit domain: %zu\n", vertices);
		return 26;
	}
	if (vertices != per_rect_vertices * (size_t)rects ||
		elements != per_rect_elements * (size_t)rects) {
		fprintf(stderr, "drops observed: %zu vtx/%zu idx for %d rects (%zu/%zu per rect)\n",
			vertices, elements, rects, per_rect_vertices, per_rect_elements);
		return 27;
	}
	return 0;
}

/* Исчерпание фиксированных буферов включается в статус nk_convert. */
static int test_exhaustion_surfaced(void) {
	struct nk_convert_config config;
	fill_convert_config(&config);

	/* Требуемый объём сцены из 1000 rect измеряется динамической конвертацией:
	 * при полном успехе needed == allocated. */
	int status = build_rect_frame(1000);
	if (status) return status;
	struct nk_buffer cmds, vertices, elements;
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	if (nk_convert(&ctx, &cmds, &vertices, &elements, &config) != NK_CONVERT_SUCCESS) return 30;
	nk_size vertex_need = vertices.allocated;
	nk_size element_need = elements.allocated;
	/* Ёмкость выросшего блока покрывает и транзитный пик AA-скретча
	 * (needed после reset его не сохраняет - форк откатывает needed вместе
	 * с allocated, остаются только отказавшие аллокации). */
	nk_size vertex_total = nk_buffer_total(&vertices);
	nk_size element_total = nk_buffer_total(&elements);
	/* commands лежат в cmds с BACK-стороны блока: allocated покрывает только
	 * FRONT-точки пути, поэтому бюджет берём по выросшей ёмкости блока. */
	nk_size cmd_capacity = nk_buffer_total(&cmds);
	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);

	nk_byte *vstore = malloc(vertex_need);
	nk_byte *estore = malloc(element_need);
	nk_byte *cstore = malloc(cmd_capacity + 256);
	if (!vstore || !estore || !cstore) {
		free(vstore); free(estore); free(cstore);
		return 31;
	}

	/* Дефицит вершин (на 1 байт): отказ обязан дойти до статуса конвертации.
	 * commands (BACK-аллокация) получает запас - точное заполнение снизу
	 * вверх у BACK не помещается. */
	struct nk_buffer vbuf, ebuf, cbuf;
	nk_buffer_init_fixed(&vbuf, vstore, vertex_need - 1);
	nk_buffer_init_fixed(&ebuf, estore, element_need);
	nk_buffer_init_fixed(&cbuf, cstore, cmd_capacity + 256);
	status = build_rect_frame(1000);
	if (status) { free(vstore); free(estore); free(cstore); return status; }
	nk_flags res = nk_convert(&ctx, &cbuf, &vbuf, &ebuf, &config);
	if (!(res & NK_CONVERT_VERTEX_BUFFER_FULL)) {
		fprintf(stderr, "vertex exhaustion not surfaced: %lu\n", (unsigned long)res);
		free(vstore); free(estore); free(cstore);
		return 32;
	}
	nk_buffer_free(&vbuf); nk_buffer_free(&ebuf); nk_buffer_free(&cbuf);

	/* Дефицит индексов (на 1 байт). */
	nk_buffer_init_fixed(&vbuf, vstore, vertex_need);
	nk_buffer_init_fixed(&ebuf, estore, element_need - 1);
	nk_buffer_init_fixed(&cbuf, cstore, cmd_capacity + 256);
	status = build_rect_frame(1000);
	if (status) { free(vstore); free(estore); free(cstore); return status; }
	res = nk_convert(&ctx, &cbuf, &vbuf, &ebuf, &config);
	if (!(res & NK_CONVERT_ELEMENT_BUFFER_FULL)) {
		fprintf(stderr, "element exhaustion not surfaced: %lu\n", (unsigned long)res);
		free(vstore); free(estore); free(cstore);
		return 33;
	}
	nk_buffer_free(&vbuf); nk_buffer_free(&ebuf); nk_buffer_free(&cbuf);

	/* A04-контракт: бюджет, покрывающий только финальные аллокации примитивов
	 * (allocated динамического кадра) + alignment-запас. Core-аллокации всех
	 * примитивов проходят, но AA-скретч между ними не помещается и уходит в
	 * деградат-фоллбек форка. Потребность в нехватавшем скретче остаётся в
	 * needed, поэтому конвертация обязана вернуть VERTEX_BUFFER_FULL, а не
	 * ложный SUCCESS. */
	nk_byte *vstore2 = malloc(vertex_total + 4);
	nk_byte *estore2 = malloc(element_total + 4);
	if (!vstore2 || !estore2) {
		free(vstore); free(estore); free(vstore2); free(estore2); free(cstore);
		return 35;
	}
	nk_buffer_init_fixed(&vbuf, vstore, vertex_need + 4);
	nk_buffer_init_fixed(&ebuf, estore, element_need + 4);
	nk_buffer_init_fixed(&cbuf, cstore, cmd_capacity + 256);
	status = build_rect_frame(1000);
	if (status) { free(vstore); free(estore); free(vstore2); free(estore2); free(cstore); return status; }
	res = nk_convert(&ctx, &cbuf, &vbuf, &ebuf, &config);
	if (!(res & NK_CONVERT_VERTEX_BUFFER_FULL)) {
		fprintf(stderr, "final-only budget not surfaced: %lu\n", (unsigned long)res);
		free(vstore); free(estore); free(vstore2); free(estore2); free(cstore);
		return 34;
	}
	nk_buffer_free(&vbuf); nk_buffer_free(&ebuf); nk_buffer_free(&cbuf);

	/* Полный бюджет: ёмкость блока динамического кадра покрывает финальные
	 * аллокации и транзитный пик AA-скретча - все аллокации проходят, статус
	 * SUCCESS. */
	nk_buffer_init_fixed(&vbuf, vstore2, vertex_total + 4);
	nk_buffer_init_fixed(&ebuf, estore2, element_total + 4);
	nk_buffer_init_fixed(&cbuf, cstore, cmd_capacity + 256);
	status = build_rect_frame(1000);
	if (status) { free(vstore); free(estore); free(vstore2); free(estore2); free(cstore); return status; }
	res = nk_convert(&ctx, &cbuf, &vbuf, &ebuf, &config);
	if (res != NK_CONVERT_SUCCESS) {
		fprintf(stderr, "full-budget static conversion failed: %lu\n", (unsigned long)res);
		free(vstore); free(estore); free(vstore2); free(estore2); free(cstore);
		return 36;
	}
	nk_buffer_free(&vbuf); nk_buffer_free(&ebuf); nk_buffer_free(&cbuf);

	free(vstore);
	free(estore);
	free(vstore2);
	free(estore2);
	free(cstore);
	return 0;
}

int main(void) {
	dummy_font.width = dummy_font_width;
	dummy_font.height = 18.0f;
	if (!nk_init_default(&ctx, &dummy_font)) return 2;
	/* Прозрачные фон и заголовок окна: единственные rect-команды — наши. */
	ctx.style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	ctx.style.window.header.normal = nk_style_item_color(nk_rgba(0, 0, 0, 0));

	int status = test_rounding_domain();
	if (status) return status;

	status = test_index_domain_32bit();
	if (status) return status;

	status = test_exhaustion_surfaced();
	if (status) return status;

	/* K1/WP3: носитель — память теста: со списка кадра снимается самим тестом. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	printf("nuklear short domain: OK\n");
	return 0;
}
