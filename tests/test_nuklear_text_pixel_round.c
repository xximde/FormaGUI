/* A14: привязка позиций глифов к сетке физических пикселей.
 *
 * nk_draw_list_add_text формирует квады глифов из фракционных метрик
 * (offset и xadvance шрифта фракционные, у центрированного текста
 * фракционный rect). Атлас запекается 1:1 к физической пиксельной сетке,
 * поэтому фракционное начало квада размывает глиф при LINEAR-семплинге.
 * Исправление: nk_convert_config.pixel_round задаёт квант одного
 * физического пикселя в координатах draw list; при pixel_round > 0
 * начало каждого квада (углы TL/TR/BL) привязывается к этой сетке,
 * размеры квадов и UV не меняются. Бэкенд SDL3 ставит квант
 * logical_width/display_width всегда; pixel_round == 0 (memset-дефолт)
 * сохраняет прежнее поведение для остальных бэкендов.
 *
 * usage: test_nuklear_text_pixel_round
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */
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

static void stub_query(nk_handle handle, float height, struct nk_user_font_glyph *glyph, nk_rune codepoint, nk_rune next) {
	(void)handle; (void)height; (void)codepoint; (void)next;
	glyph->width = 8.3f;
	glyph->height = 10.4f;
	glyph->offset = nk_vec2(0.37f, 0.62f);
	glyph->xadvance = 8.4f;
	glyph->uv[0] = nk_vec2(0.0f, 0.0f);
	glyph->uv[1] = nk_vec2(1.0f, 1.0f);
}

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 8.4f;
}

static struct nk_user_font stub_font;

static void fill_convert_config(struct nk_convert_config *config, float pixel_round) {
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
	config->shape_AA = NK_ANTI_ALIASING_OFF;
	config->line_AA = NK_ANTI_ALIASING_OFF;
	config->pixel_round = pixel_round;
}

/* Копия вершин переживает освобождение буферов: main читает её после
 * convert_frame, читающий указатель в освобождённый блок - use-after-free,
 * результат зависит от состояния кучи (flaky). */
static struct test_vertex verts_copy[12];

/* Конвертирует кадр с двумя фракционными глифами, возвращает вершины. */
static int convert_frame(float pixel_round, const struct test_vertex **out_verts, int *out_vert_count) {
	struct nk_buffer cmds, verts, elems;
	struct nk_convert_config config;
	struct nk_window carrier;
	nk_flags res;

	fill_convert_config(&config, pixel_round);

	if (!nk_init_default(&ctx, 0)) return 10;
	nk_style_set_font(&ctx, &stub_font);
	/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin: контекст
	 * пересоздаётся на каждый вызов, поэтому носитель живой в рамках одного кадра
	 * (стек) и обнуляется явно — calloc-эквивалент статического носителя рецепта.
	 * Носитель — память теста: со списка кадра снимается nk_scope_unlink. */
	memset(&carrier, 0, sizeof(carrier));
	nk_clear(&ctx);                      /* новый кадр: ctx->seq++ и освобождение арены */
	nk_scope_publish(&ctx, &carrier);    /* порядок списка = порядок открытий = z-порядок */
	nk_scope_set_active(&ctx, &carrier); /* зеркало ctx->active — решение вызывающей стороны */
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 400, 300), 0)) return 11;
	{
		struct nk_command_buffer *canvas = &carrier.buffer;
		if (!canvas) return 12;
		nk_draw_text(canvas, nk_rect(10.3f, 20.6f, 100.0f, 14.0f), "AB", 2, &stub_font,
			nk_rgba(0, 0, 0, 0), nk_rgba(255, 255, 255, 255));
	}
	nk_scope_close(&ctx);

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);
	res = nk_convert(&ctx, &cmds, &verts, &elems, &config);
	if (res != NK_CONVERT_SUCCESS) return 13;

	/* 3 квада: фон панели + 2 глифа; каждый квад = 6 индексов / 4 вершины. */
	if (elems.allocated != 18 * (nk_size)sizeof(nk_draw_index)) return 14;
	*out_vert_count = (int)(verts.allocated / (nk_size)sizeof(struct test_vertex));
	if (*out_vert_count != 12) return 15;
	memcpy(verts_copy, nk_buffer_memory_const(&verts), sizeof(verts_copy));
	*out_verts = verts_copy;

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
	/* Носитель — стек этого кадра: уходит из списка до выхода из функции. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	return 0;
}

static int near_eq(float a, float b) {
	return fabsf(a - b) < 1.0e-4f;
}

static int is_multiple_of(float v, float q) {
	float r = v / q;
	return near_eq(r, floorf(r + 0.5f));
}

int main(void) {
	const struct test_vertex *v = 0;
	int count = 0;
	int rc;
	int q;

	stub_font.height = 14.0f;
	stub_font.query = stub_query;
	stub_font.width = stub_width; /* assert в nk_end требует непустой width */
	stub_font.texture = nk_handle_id(1);
	stub_font.userdata.ptr = 0;

	/* 1) pixel_round = 0: прежнее поведение, фракционные начала без привязки.
	 * 2.0.0: nk_command_text хранит x/y как float, фракционная часть rect
	 * сохраняется (10.3 остаётся 10.3); остаток дробности дают
	 * offset/xadvance метрики шрифта. */
	rc = convert_frame(0.0f, &v, &count);
	if (rc) return rc;
	/* квад 0 - фон панели (вынос 0.5px при AA off), якорь порядка команд */
	if (!near_eq(v[0].position[0], -0.5f) || !near_eq(v[0].position[1], -0.5f)) return 19;
	/* глиф A: rect.x 10.3 + offset 0.37 = 10.67; rect.y 20.6 + 0.62 = 21.22 */
	if (!near_eq(v[4].position[0], 10.67f) || !near_eq(v[4].position[1], 21.22f)) return 16;
	/* глиф B: pen 10.3 + xadvance 8.4 = 18.7 + offset 0.37 = 19.07 */
	if (!near_eq(v[8].position[0], 19.07f) || !near_eq(v[8].position[1], 21.22f)) return 17;

	/* 2) pixel_round = 1: начала квадов на целой сетке, размеры без изменений. */
	rc = convert_frame(1.0f, &v, &count);
	if (rc) return rc;
	if (!near_eq(v[4].position[0], 11.0f) || !near_eq(v[4].position[1], 21.0f)) return 20;
	if (!near_eq(v[8].position[0], 19.0f) || !near_eq(v[8].position[1], 21.0f)) return 21;
	for (q = 4; q < 12; q += 4) {
		const struct test_vertex *tl = &v[q + 0];
		const struct test_vertex *tr = &v[q + 1];
		const struct test_vertex *br = &v[q + 2];
		const struct test_vertex *bl = &v[q + 3];
		if (!near_eq(tl->position[0], bl->position[0])) return 22; /* общий X начала */
		if (!near_eq(tl->position[1], tr->position[1])) return 23; /* общий Y начала */
		if (!is_multiple_of(tl->position[0], 1.0f) || !is_multiple_of(tl->position[1], 1.0f)) return 24;
		/* размеры квадов не искажаются привязкой */
		if (!near_eq(tr->position[0] - tl->position[0], 8.3f)) return 25;
		if (!near_eq(br->position[1] - tl->position[1], 10.4f)) return 26;
		/* UV не тронуты */
		if (!near_eq(tl->uv[0], 0.0f) || !near_eq(tl->uv[1], 0.0f)) return 27;
		if (!near_eq(br->uv[0], 1.0f) || !near_eq(br->uv[1], 1.0f)) return 28;
	}

	/* 3) pixel_round = 0.5: сетка полупикселей (нестандартный DPI-квант). */
	rc = convert_frame(0.5f, &v, &count);
	if (rc) return rc;
	/* 10.67 -> 10.5; 21.22 -> 21.0; 19.07 -> 19.0 */
	if (!near_eq(v[4].position[0], 10.5f) || !near_eq(v[4].position[1], 21.0f)) return 30;
	if (!near_eq(v[8].position[0], 19.0f) || !near_eq(v[8].position[1], 21.0f)) return 31;

	printf("test_nuklear_text_pixel_round: PASS\n");
	return 0;
}
