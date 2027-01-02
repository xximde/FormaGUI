#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "rendering/forma_effect_marker_internal.h"
#include "rendering/forma_nuklear_effect_bridge_internal.h"

/*
 * G03: метки эффектов живут в переиспользуемом чанковом скретче, индекс
 * указателей сортируется один раз за кадр, lookup - O(log E).
 *
 * Проверки (lookup - чистая арифметика адресов, GL не вызывается: bridge_draw
 * даётся вырожденный clip, gaussian render возвращается до первого GL-вызова;
 * GFX-05: recognition измеряется швом bridge_recognize, а bridge_draw при
 * вырожденной геометрии обязан возвращать false - suppression только при
 * успехе composite):
 * 1. Рост через границы чанков и удвоения индекса: 200 меток опознаются
 *    попарно с командами, адреса не "поехали" (все userdata различны).
 * 2. Посторонний userdata не опознаётся (валидация членства, а не размера).
 * 3. Повторное использование скретча: после clear() новый кадр работает.
 * 4. Валидация входа marker_gauss.
 */

static struct nk_context ctx;
/* K1/Б2: кадр держит чистый форковый носитель (nk_scope_open/close), а не
 * nk_begin: под тестом реестр меток эффектов, ему нужны только canvas с
 * включённым клипом и живой ctx->seq. Носитель — статическая память теста,
 * и кадрового GC в nk_clear больше нет: снимается явно nk_scope_unlink. */
static struct nk_window carrier;

static float dummy_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font dummy_font;

static void fill_convert_config(struct nk_convert_config *config) {
	memset(config, 0, sizeof(*config));
	static const struct nk_draw_vertex_layout_element vertex_layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct nk_vec2, x) },
		{ NK_VERTEX_LAYOUT_END }
	};
	config->vertex_layout = vertex_layout;
	config->vertex_size = sizeof(struct nk_vec2);
	config->vertex_alignment = NK_ALIGNOF(struct nk_vec2);
	config->tex_null.texture = nk_handle_id(0);
	config->tex_null.uv = nk_vec2(0.0f, 0.0f);
	config->circle_segment_count = 32;
	config->curve_segment_count = 32;
	config->arc_segment_count = 32;
	config->global_alpha = 1.0f;
	config->shape_AA = NK_ANTI_ALIASING_OFF;
	config->line_AA = NK_ANTI_ALIASING_OFF;
}

/* Кадр: markers эффектов + foreign посторонних команд; конвертация; подсчёт
 * распознанных bridge_draw-ом команд и сбор pointer'ов распознанных. */
static int run_frame(int markers, int foreign, size_t *recognized, nk_handle *seen, size_t seen_cap) {
	nk_clear(&ctx);
	/* Прямоугольник меток обязан пересекаться с clip контента окна: fill_rect
	 * целиком обрезанную геометрию отбрасывает ещё при записи (команды нет -
	 * это корректное поведение, метки реальных виджетов всегда внутри
	 * контента). Окно шире сетки 50x8 + паддинги, чтобы ничего не обрезалось. */
	nk_scope_publish(&ctx, &carrier);
	nk_scope_set_active(&ctx, &carrier);
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 500, 320), 0)) return 10;
	struct nk_command_buffer *canvas = &carrier.buffer;
	nk_handle foreign_handle = nk_handle_ptr(&ctx);
	for (int i = 0; i < markers; i++) {
		float x = 8.0f + (float)(i % 50) * 8.0f, y = 8.0f + (float)(i / 50) * 14.0f;
		if (!forma_effect_marker_gauss(&ctx, canvas, nk_rect(x, y, 6.0f, 6.0f), 4.0f, 2.0f)) return 11;
	}
	for (int i = 0; i < foreign; i++) {
		float x = 8.0f + (float)(i % 50) * 8.0f, y = 68.0f + (float)(i / 50) * 14.0f;
		nk_handle previous = ctx.userdata;
		nk_set_user_data(&ctx, foreign_handle);
		nk_fill_rect(canvas, nk_rect(x, y, 6.0f, 6.0f), 0.0f, nk_rgba(255, 255, 255, 255));
		nk_set_user_data(&ctx, previous);
	}
	nk_scope_close(&ctx);

	struct nk_convert_config config;
	fill_convert_config(&config);
	struct nk_buffer cmds, vertices, elements;
	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	if (nk_convert(&ctx, &cmds, &vertices, &elements, &config) != NK_CONVERT_SUCCESS) return 12;

	/* scale 0: пересечение маркера и clip вырождено, gaussian render
	 * возвращается до GL; GFX-05: bridge_draw при этом обязан вернуть false
	 * (suppression только при успехе composite), recognition измеряется
	 * швом bridge_recognize. */
	*recognized = 0;
	size_t found = 0;
	int idx = 0;
	const struct nk_draw_command *cmd = nk__draw_begin(&ctx, &cmds);
	while (cmd) {
		if (getenv("EFFECT_MARKERS_DEBUG"))
			fprintf(stderr, "cmd[%d] elems=%u userdata=%p\n", idx++, cmd->elem_count, cmd->userdata.ptr);
		bool marker = forma_nuklear_effect_bridge_recognize(cmd);
		if (forma_nuklear_effect_bridge_draw(NULL, cmd, 0.0f, 0.0f, 100, 100, 0, 0, false)) return 17;
		if (marker) {
			if (found < seen_cap) seen[found] = cmd->userdata;
			found++;
		}
		cmd = nk__draw_next(cmd, &cmds, &ctx);
	}
	*recognized = found;
	nk_buffer_free(&cmds);
	nk_buffer_free(&vertices);
	nk_buffer_free(&elements);
	return 0;
}

static int cmp_handle_ptr(const void *a, const void *b) {
	const nk_handle *ha = a, *hb = b;
	/* uintptr_t: указатели из разных аллокаций, "<"/">" для них UB (D09). */
	uintptr_t ia = (uintptr_t)ha->ptr, ib = (uintptr_t)hb->ptr;
	return (ia > ib) - (ia < ib);
}

static int test_growth_and_membership(void) {
	enum { MARKERS = 200, FOREIGN = 37 };
	nk_handle seen[MARKERS > FOREIGN ? MARKERS : FOREIGN];
	size_t recognized = 0;
	int status = run_frame(MARKERS, FOREIGN, &recognized, seen, sizeof(seen) / sizeof(seen[0]));
	if (status) return status;
	if (recognized != MARKERS) {
		fprintf(stderr, "recognized %zu effect commands, expected %d\n", recognized, MARKERS);
		return 13;
	}
	/* Каждая метка даёт свою команду с уникальным адресом: рост чанков и
	 * удвоения индекса не переместили записи. */
	qsort(seen, recognized, sizeof(seen[0]), cmp_handle_ptr);
	for (size_t i = 1; i < recognized; i++) {
		if (seen[i].ptr == seen[i - 1].ptr) {
			fprintf(stderr, "duplicate marker address at %zu\n", i);
			return 14;
		}
	}
	printf("OK 200 markers across chunk/index growth boundaries, all unique\n");

	/* Посторонний userdata не распознаётся. */
	status = run_frame(0, FOREIGN, &recognized, seen, sizeof(seen) / sizeof(seen[0]));
	if (status) return status;
	if (recognized != 0) {
		fprintf(stderr, "foreign userdata recognized %zu times\n", recognized);
		return 15;
	}
	printf("OK foreign userdata rejected\n");
	return 0;
}

static int test_scratch_reuse(void) {
	nk_handle seen[64];
	size_t recognized = 0;
	int status = run_frame(3, 5, &recognized, seen, 64);
	if (status) return status;
	if (recognized != 3) {
		fprintf(stderr, "reuse frame recognized %zu, expected 3\n", recognized);
		return 20;
	}
	printf("OK scratch reused after clear\n");
	return 0;
}

static int test_input_validation(void) {
	if (forma_effect_marker_gauss(NULL, NULL, nk_rect(0, 0, 10, 10), 4.0f, 0.0f)) return 30;
	if (forma_effect_marker_gauss(&ctx, NULL, nk_rect(0, 0, 10, 10), 4.0f, 0.0f)) return 34;
	if (forma_effect_marker_gauss(&ctx, &carrier.buffer, nk_rect(0, 0, 10, 10), 0.0f, 0.0f)) return 31;
	if (forma_effect_marker_gauss(&ctx, &carrier.buffer, nk_rect(0, 0, -1.0f, 10.0f), 4.0f, 0.0f)) return 32;
	if (forma_effect_marker_gauss(&ctx, &carrier.buffer, nk_rect(0, 0, 10.0f, 0.0f), 4.0f, 0.0f)) return 33;
	printf("OK invalid marker input rejected\n");
	return 0;
}

int forma_test_entry_test_effect_markers(int argc, char **argv) {
    (void)argc; (void)argv;
	dummy_font.width = dummy_font_width;
	dummy_font.height = 18.0f;
	if (!nk_init_default(&ctx, &dummy_font)) return 2;
	ctx.style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	ctx.style.window.header.normal = nk_style_item_color(nk_rgba(0, 0, 0, 0));

	int status = test_growth_and_membership();
	if (status) return status;
	status = test_scratch_reuse();
	if (status) return status;
	status = test_input_validation();
	if (status) return status;

	forma_nuklear_effect_bridge_destroy(NULL);
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	printf("test_effect_markers: OK\n");
	return 0;
}
