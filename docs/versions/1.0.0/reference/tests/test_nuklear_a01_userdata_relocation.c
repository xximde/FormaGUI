/* A01: в nk_draw_list_path_fill/path_stroke фиксация userdata обязана
 * произойти ДО извлечения указателя точек пути. push_userdata при смене
 * userdata пушит новую draw-команду и может перерасширить command buffer;
 * прежний порядок (сначала points, потом push) оставлял указатель точек
 * на прежнем блоке памяти.
 *
 * Детектор: "переезжающий" аллокатор после копирования заливает старый
 * блок 0xFF (NaN-паттерн) и держит его живым. Прежний код читал точки
 * пути из отравленного блока - вершины получали NaN, тест падает по
 * проверке конечности. Исправный код извлекает точки из нового блока.
 *
 * Сцена: fill треугольника с userdata=11, затем смена userdata на 22,
 * набивка пути точками до состояния "не хватает ровно одной draw-команды"
 * и повторный path_fill - переезд буфера происходит внутри push_userdata.
 *
 * usage: test_nuklear_a01_userdata_relocation
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

int main(void) {
	struct poison_alloc pa = { 0 };
	struct nk_allocator pal;
	struct nk_buffer cmds, verts, elems;
	struct nk_convert_config config;
	struct nk_draw_list list;
	int reallocs_before;
	float px = 100.0f, py = 100.0f;
	int phase2_points = 0;
	nk_size i, total_vertices;

	static const struct nk_draw_vertex_layout_element vertex_layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, position) },
		{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv) },
		{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col) },
		{ NK_VERTEX_LAYOUT_END }
	};

	pal.alloc = pa_alloc;
	pal.free = pa_free;
	pal.userdata = nk_handle_ptr(&pa);

	memset(&config, 0, sizeof(config));
	config.vertex_layout = vertex_layout;
	config.vertex_size = sizeof(struct test_vertex);
	config.vertex_alignment = NK_ALIGNOF(struct test_vertex);
	config.tex_null.texture = nk_handle_id(0);
	config.tex_null.uv = nk_vec2(0.0f, 0.0f);
	config.circle_segment_count = 32;
	config.curve_segment_count = 32;
	config.arc_segment_count = 32;
	config.global_alpha = 1.0f;
	config.shape_AA = NK_ANTI_ALIASING_ON;
	config.line_AA = NK_ANTI_ALIASING_ON;

	nk_buffer_init(&cmds, &pal, 512);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);

	nk_draw_list_init(&list);
	nk_draw_list_setup(&list, &config, &cmds, &verts, &elems,
		NK_ANTI_ALIASING_ON, NK_ANTI_ALIASING_ON);
	list.clip_rect = nk_rect(0.0f, 0.0f, 1000.0f, 1000.0f);

	/* фаза 1: fill треугольника с userdata=11 */
	list.userdata = nk_handle_id(11);
	nk_draw_list_path_line_to(&list, nk_vec2(1.0f, 1.0f));
	nk_draw_list_path_line_to(&list, nk_vec2(50.0f, 10.0f));
	nk_draw_list_path_line_to(&list, nk_vec2(25.0f, 40.0f));
	nk_draw_list_path_fill(&list, nk_rgba(255, 255, 255, 255));
	if (list.cmd_count != 1) return 10;

	/* фаза 2: смена userdata + путь, набитый до состояния "свободного
	 * места меньше одной draw-команды" - push_userdata внутри path_fill
	 * обязан переехать буфер */
	list.userdata = nk_handle_id(22);
	reallocs_before = pa.reallocs;
	while ((list.buffer->size - list.buffer->allocated) >= sizeof(struct nk_draw_command)) {
		nk_draw_list_path_line_to(&list, nk_vec2(px, py));
		phase2_points++;
		px = (px * 1.7f) + 3.0f;
		py = (py * 1.3f) + 1.0f;
		if (px > 900.0f) px -= 500.0f;
		if (py > 900.0f) py -= 500.0f;
	}
	if (phase2_points < 3) {
		printf("a01: FAIL scenario not exercised: only %d path points\n", phase2_points);
		return 11;
	}

	nk_draw_list_path_fill(&list, nk_rgba(255, 255, 255, 255));
	if (pa.reallocs != reallocs_before + 1) {
		printf("a01: FAIL scenario not exercised: reallocs %d -> %d\n",
			reallocs_before, pa.reallocs);
		return 12;
	}
	if (list.path_count != 0) return 13;
	if (list.cmd_count != 2) return 14;

	/* все вершины конечны: отравленный блок читается только по устаревшему
	 * указателю, исправный код берёт точки из нового блока */
	total_vertices = verts.allocated / sizeof(struct test_vertex);
	if (total_vertices != 6 + (nk_size)phase2_points * 2) {
		printf("a01: FAIL vertices=%d expected %d\n",
			(int)total_vertices, 6 + phase2_points * 2);
		return 15;
	}
	for (i = 0; i < total_vertices; i++) {
		const struct test_vertex *v =
			(const struct test_vertex *)((const nk_byte *)verts.memory.ptr +
				i * sizeof(struct test_vertex));
		if (!(v->position[0] == v->position[0]) ||
			!(v->position[1] == v->position[1])) {
			printf("a01: FAIL vertex[%d] is NaN (чтение из отравленного блока)\n", (int)i);
			return 16;
		}
	}
	/* первая вершина - точка (1,1) треугольника фазы 1; AA-фолбэк
	 * экструдирует вершины на dm (|dm| <= AA_SIZE), поэтому проверка
	 * с допуском */
	{
		const struct test_vertex *v0 = (const struct test_vertex *)verts.memory.ptr;
		float dx = v0->position[0] - 1.0f, dy = v0->position[1] - 1.0f;
		if (dx < -1.5f || dx > 1.5f || dy < -1.5f || dy > 1.5f) return 17;
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
	pa_free_all(&pa);
	printf("test_nuklear_a01_userdata_relocation: PASS\n");
	return 0;
}
