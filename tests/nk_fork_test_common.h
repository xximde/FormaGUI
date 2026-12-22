/* Общие конструкции автономных Nuklear-тестов (fork-класс, D7 2026-12-17).
 * Включать после nuklear.h. Сюда переносится только буквально идентичный
 * код; эквивалентность = байт-в-байт перенос + прогон соответствующих тестов. */
#ifndef NK_FORK_TEST_COMMON_H
#define NK_FORK_TEST_COMMON_H

#include <stdlib.h>
#include <string.h>

/* Общая вершинная раскладка конвертации (position/uv/R8G8B8A8 color). */
struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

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

/* Отравляющий аллокатор: блоки держатся живыми до pa_free_all, при
 * free отравляются 0xFF - чтение по устаревшему указателю даёт NaN. */
#define PA_TRACK 64

struct poison_alloc {
	int reallocs;
	void *ptrs[PA_TRACK];
	nk_size sizes[PA_TRACK];
	int count;
};

static int pa_find(struct poison_alloc *a, void *ptr) {
	int i;
	for (i = 0; i < a->count; i++)
		if (a->ptrs[i] == ptr) return i;
	return -1;
}

static void *pa_alloc(nk_handle handle, void *old, nk_size size) {
	struct poison_alloc *a = (struct poison_alloc *)handle.ptr;
	void *p = malloc(size);
	if (!p) return NULL;
	/* Аллокатор не обязан копировать содержимое: nk_buffer_realloc сам
	 * копирует блок и затем зовёт free. Отравление старого блока должно
	 * происходить в free - иначе копия nk_buffer_realloc затрёт паттерн
	 * валидными байтами ещё до отравления. */
	if (old) a->reallocs++;
	if (a->count < PA_TRACK) {
		a->ptrs[a->count] = p;
		a->sizes[a->count] = size;
		a->count++;
	}
	return p;
}

static void pa_free(nk_handle handle, void *ptr) {
	struct poison_alloc *a = (struct poison_alloc *)handle.ptr;
	int idx = pa_find(a, ptr);
	if (idx >= 0) {
		/* Отравляем и оставляем блок живым до конца теста: чтение по
		 * устаревшему указателю даёт NaN и ловится проверкой конечности.
		 * Запись не удаляется из трекера - pa_free_all освободит её после
		 * всех проверок, чтобы тест не оставлял утечек. */
		memset(ptr, 0xFF, a->sizes[idx]);
		return;
	}
	free(ptr);
}

static void pa_free_all(struct poison_alloc *a) {
	for (int i = 0; i < a->count; i++)
		free(a->ptrs[i]);
	a->count = 0;
}

#endif
