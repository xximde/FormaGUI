/* A04/A05: nk_convert не возвращает SUCCESS для неполного кадра.
 *
 * A04: отказ скретча AA-штриха (normals во vertices-буфере под mark/reset)
 * оставляет потребность в needed, примитив получает дегенеративные
 * индексы, указывающие на первую вершину примитива (в диапазоне вершин),
 * FRONT возвращается к отметке - nk_convert обязан вернуть
 * NK_CONVERT_VERTEX_BUFFER_FULL.
 *
 * A05: отказ аллокации команды (push_command вернул 0) невидим для пары
 * needed/allocated; фиксируется command_alloc_failed и nk_convert обязан
 * вернуть NK_CONVERT_COMMAND_BUFFER_FULL.
 *
 * Отказ инъектируется по номеру вызова аллокатора конкретного буфера:
 * вызов 1 - стартовый блок nk_buffer_init, далее - аллокации конвертации.
 * В-блочные аллокации аллокатор не вызывают, поэтому fail_call=2 -
 * первый рост буфера во время конвертации: стартовые размеры подобраны
 * так, чтобы ядро примитива помещалось (vertices 200 >= 8*20), а скретч
 * normals (80) и команда scissor гарантированно требовали роста.
 * Кадр: окно с фоном (fill 4 точек) и одна линия толщиной 2 (thick-ветка)
 * на AA-конвертации.
 *
 * usage: test_nuklear_convert_alloc_failures
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <stdlib.h>

struct fail_alloc {
	int calls;
	int fail_call;      /* 0 - не отказывать */
	int failed_hit;
};

static void *fa_alloc(nk_handle handle, void *old, nk_size size) {
	struct fail_alloc *a = (struct fail_alloc *)handle.ptr;
	(void)old;
	a->calls++;
	if (a->fail_call && a->calls == a->fail_call) {
		a->failed_hit = 1;
		return NULL;
	}
	return malloc(size);
}

static void fa_free(nk_handle handle, void *ptr) {
	(void)handle;
	free(ptr);
}

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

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

/* Кадр: окно с одной AA-линией (thick: 2 точки, thickness 2.0 > 1.0). */
static void build_frame(struct nk_context *ctx) {
	if (!nk_begin(ctx, "f", nk_rect(0, 0, 200, 200), 0)) return;
	nk_stroke_line(nk_window_get_canvas(ctx),
		10.0f, 10.0f, 60.0f, 60.0f, 2.0f,
		nk_rgba(255, 255, 255, 255));
	nk_end(ctx);
}

int main(void) {
	struct nk_context ctx;
	struct nk_convert_config config;
	struct fail_alloc ca = { 0, 0, 0 }, va = { 0, 0, 0 }, ea = { 0, 0, 0 };
	struct nk_buffer cmds, verts, elems;
	nk_flags res;
	nk_size i;
	const nk_byte *base;
	const struct test_vertex *v0;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;
	if (!nk_init_default(&ctx, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);
	fill_convert_config(&config);

	/* --- A04: отказ скретча во vertices-буфере -------------------------- */
	/* вызовы va: 1 - блок nk_buffer_init, далее только grow-вызовы.
	 * Кадр конвертирует scissor, фон окна (fill 4 точек: 160 байт core +
	 * 64 байта скретч) и AA-линию (core 160, скретч 80). Стартовые 360
	 * байт вмещают фон и core линии (320), но не скретч линии (400) -
	 * отказ на вызове va 2. */
	va.fail_call = 2;
	nk_buffer_init(&cmds, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&ca) }, 4096);
	nk_buffer_init(&verts, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&va) }, 360);
	nk_buffer_init(&elems, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&ea) }, 4096);
	build_frame(&ctx);

	res = nk_convert(&ctx, &cmds, &verts, &elems, &config);
	if (res != NK_CONVERT_VERTEX_BUFFER_FULL) {
		printf("a04: FAIL convert status 0x%x expected NK_CONVERT_VERTEX_BUFFER_FULL\n",
			(unsigned)res);
		return 20;
	}
	if (!va.failed_hit) return 21;
	if (ca.failed_hit) return 22;
	if (ea.failed_hit) return 23;

	/* индексы фона (первые 30) остаются валидными и в диапазоне своих
	 * вершин; 18 индексов линии с сорванным скретчем дегенеративны и
	 * указывают на первую вершину примитива (index 8, после 8 вершин
	 * фона) */
	base = (const nk_byte *)elems.memory.ptr;
	if (elems.allocated != 48 * sizeof(nk_draw_index)) {
		printf("a04: FAIL elems.allocated=%d expected %d\n",
			(int)elems.allocated, (int)(48 * sizeof(nk_draw_index)));
		return 24;
	}
	for (i = 0; i < 30; ++i) {
		nk_draw_index idx;
		memcpy(&idx, base + i * sizeof(idx), sizeof(idx));
		if (idx >= 8) {
			printf("a04: FAIL background ids[%d]=%u expected < 8\n", (int)i, (unsigned)idx);
			return 24;
		}
	}
	for (i = 30; i < 48; ++i) {
		nk_draw_index idx;
		memcpy(&idx, base + i * sizeof(idx), sizeof(idx));
		if (idx != 8) {
			printf("a04: FAIL element[%d]=%u expected degenerate 8\n", (int)i, (unsigned)idx);
			return 24;
		}
	}

	/* FRONT возвращён к отметке: 16 вершин (8 фона + 8 core линии);
	 * вершина 8 - points[0] линии, записана дегенеративным фолбэком до
	 * сброса и остаётся валидной */
	v0 = (const struct test_vertex *)
		((const nk_byte *)verts.memory.ptr + 8 * sizeof(struct test_vertex));
	if (v0->position[0] != 10.0f || v0->position[1] != 10.0f) {
		printf("a04: FAIL vertex8=(%f,%f) expected (10,10)\n",
			v0->position[0], v0->position[1]);
		return 26;
	}
	if (verts.allocated != 16 * sizeof(struct test_vertex)) {
		printf("a04: FAIL vertices.allocated=%d expected %d\n",
			(int)verts.allocated, (int)(16 * sizeof(struct test_vertex)));
		return 27;
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);

	/* --- A05: отказ аллокации команды ----------------------------------- */
	/* секция A04 уже отрисовала кадр "f" - nk_clear завершает её seq */
	nk_clear(&ctx);
	ca = (struct fail_alloc){ 0, 0, 0 };
	va = (struct fail_alloc){ 0, 0, 0 };
	ea = (struct fail_alloc){ 0, 0, 0 };
	/* вызовы ca: 1 - блок nk_buffer_init, далее - grow: scissor (32)
	 * помещается в стартовые 40 байт, следующий fill фона (40) нет -
	 * отказ на вызове ca 2 */
	ca.fail_call = 2;
	nk_buffer_init(&cmds, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&ca) }, 40);
	nk_buffer_init(&verts, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&va) }, 4096);
	nk_buffer_init(&elems, &(struct nk_allocator){
		.alloc = fa_alloc, .free = fa_free, .userdata = nk_handle_ptr(&ea) }, 4096);
	build_frame(&ctx);

	res = nk_convert(&ctx, &cmds, &verts, &elems, &config);
	if (res != NK_CONVERT_COMMAND_BUFFER_FULL) {
		printf("a05: FAIL convert status 0x%x expected NK_CONVERT_COMMAND_BUFFER_FULL\n",
			(unsigned)res);
		return 30;
	}
	if (!ca.failed_hit) return 31;

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);

	nk_free(&ctx);
	printf("test_nuklear_convert_alloc_failures: PASS\n");
	return 0;
}
