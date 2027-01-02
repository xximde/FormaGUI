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
#include "nuklear_config.h"
#include "nuklear.h"
#include "nk_fork_test_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом отказ аллокатора конвертации, ему нужны только canvas и очередь
 * команд. Носитель — статическая память теста, и кадрового GC в nk_clear
 * больше нет: со списка кадра его снимает сам тест перед nk_free. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

/* Кадр: окно с одной AA-линией (thick: 2 точки, thickness 2.0 > 1.0). */
static void build_frame(struct nk_context *ctx) {
	nk_scope_publish(ctx, &carrier);      /* порядок списка = порядок открытий */
	nk_scope_set_active(ctx, &carrier);   /* зеркало ctx->active — решение теста */
	if (!nk_scope_open(ctx, &carrier, nk_rect(0, 0, 200, 200), 0)) return;
	nk_stroke_line(&carrier.buffer,
		10.0f, 10.0f, 60.0f, 60.0f, 2.0f,
		nk_rgba(255, 255, 255, 255));
	nk_scope_close(ctx);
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
	/* секция A04 уже отрисовала кадр — nk_clear завершает его seq (без нового
	 * seq повторное открытие того же носителя отвергается) */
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

	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	printf("test_nuklear_convert_alloc_failures: PASS\n");
	return 0;
}
