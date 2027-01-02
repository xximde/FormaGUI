/* A10: кламп радиуса скруглённого прямоугольника половиной меньшей стороны.
 *
 * Прежний кламп по полной стороне пропускал радиус > min(w,h)/2: дуга
 * проходила через противоположный край, путь самопересекался и выпуклая
 * заливка выворачивалась. Исправление: r = min(r, |w|/2, |h|/2), отрицательный
 * rounding означает прямой угол (r -> 0).
 *
 * Регрессия проверяется по границам вершин заливки: у неисправленного пути
 * дуги радиуса 8 на прямоугольнике 10x4 выходят за нижний край (y до ~7.5
 * при высоте 4), исправленный путь остаётся в прямоугольнике (+0.5px вынос
 * при AA off). Через команду NK_COMMAND_RECT_FILLED отрицательный rounding
 * недостижим (команда хранит unsigned short со сатурацией), поэтому
 * негативный кламп покрывается только прямым вызовом draw-list API и здесь
 * не тестируется.
 *
 * usage: test_nuklear_a10_rect_radius
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */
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
/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin: тесту
 * нужны только canvas с включённым клипом и очередь команд (оракул — вершины
 * после nk_convert), реестр окон по имени в проверке не участвует. Носитель
 * тестовый: со списка кадра его снимает nk_scope_unlink перед nk_free. */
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

static void fill_config(struct nk_convert_config *config) {
	/* pixel_round читается nk_draw_list_snap_rect_edges на пути fill_rect:
	 * неинициализированное значение рвёт границы rect на чужую сетку, и
	 * проверка ниже (жёстко 0..10 / 0..4) падает на мусоре стека. */
	memset(config, 0, sizeof(*config));
	static const struct nk_draw_vertex_layout_element vertex_layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, position) },
		{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv) },
		{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col) },
		{ NK_VERTEX_LAYOUT_END }
	};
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
}

int main(void) {
	struct nk_buffer cmds, verts, elems;
	struct nk_convert_config config;
	nk_flags res;

	dummy_font.width = dummy_font_width;
	dummy_font.height = 18.0f;
	if (!nk_init_default(&ctx, &dummy_font)) return 10;
	/* Прозрачные фон и заголовок окна: единственная заливка - наш прямоугольник. */
	ctx.style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	ctx.style.window.header.normal = nk_style_item_color(nk_rgba(0, 0, 0, 0));

	if (!frame_begin(&ctx, nk_rect(0, 0, 400, 300), 0)) return 11;
	{
		struct nk_command_buffer *canvas = &carrier.buffer;
		if (!canvas) return 12;
		nk_fill_rect(canvas, nk_rect(0.0f, 0.0f, 10.0f, 4.0f), 8.0f,
			nk_rgba(255, 255, 255, 255));
	}
	frame_end(&ctx);

	fill_config(&config);
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);
	res = nk_convert(&ctx, &cmds, &verts, &elems, &config);
	if (res != NK_CONVERT_SUCCESS) return 13;

	{
		/* fill AA off: одна вершина на точку пути. 4 дуги по 8 сегментов
		 * дают 4*(8+1)=36 точек пути. */
		const struct test_vertex *v = nk_buffer_memory_const(&verts);
		nk_size count = verts.allocated / (nk_size)sizeof(struct test_vertex);
		nk_size i;
		if (count != 36) {
			printf("a10: FAIL vertex count %d expected 36\n", (int)count);
			return 14;
		}
		/* путь с клампом r=2 остаётся в прямоугольнике (-0.5 .. w/h) */
		for (i = 0; i < count; i++) {
			float x = v[i].position[0], y = v[i].position[1];
			if (x < -0.51f || x > 10.01f || y < -0.51f || y > 4.01f) {
				printf("a10: FAIL vertex %d = (%f, %f) out of rect\n", (int)i, x, y);
				return 15;
			}
		}
		/* положительная площадь полигона (не вывернутая заливка):
		 * shoelace по парам индексов первых (n-2)*3 треугольников */
		{
			const nk_draw_index *idx = nk_buffer_memory_const(&elems);
			double area = 0.0;
			nk_size t;
			for (t = 0; t + 2 < (34 * 3); t += 3) {
				const struct test_vertex *a = &v[idx[t + 0]];
				const struct test_vertex *b = &v[idx[t + 1]];
				const struct test_vertex *c = &v[idx[t + 2]];
				area += (double)a->position[0] * (b->position[1] - c->position[1])
					+ (double)b->position[0] * (c->position[1] - a->position[1])
					+ (double)c->position[0] * (a->position[1] - b->position[1]);
			}
			if (area <= 0.0) {
				printf("a10: FAIL polygon area %f (unfolded fill)\n", area);
				return 16;
			}
		}
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
	/* K1/WP3: носитель — память теста: со списка кадра снимается самим тестом. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	printf("test_nuklear_a10_rect_radius: PASS\n");
	return 0;
}
