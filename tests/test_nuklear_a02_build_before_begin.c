/* A02: nk__begin обязан выполнять nk_build до чтения базового указателя
 * памяти контекста. nk_build может рисовать software cursor в ctx->memory
 * и перерасширить арену; прежний порядок (база до build) возвращал
 * указатель первой команды в прежний блок памяти.
 *
 * Детектор: "переезжающий" аллокатор заливает старый блок 0xFF после
 * копирования. Сцена: окно набивается командами до состояния "свободного
 * места меньше одной команды изображения", включается software cursor -
 * nk_build рисует его в ctx->memory и переезжает буфер. Итерация команд
 * после nk_end обязана вернуть валидный список (типы в диапазоне,
 * команда курсора присутствует).
 *
 * usage: test_nuklear_a02_build_before_begin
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

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

int main(void) {
	struct poison_alloc pa = { 0 };
	struct nk_allocator pal;
	struct nk_context ctx;
	struct nk_user_font stub_font;
	struct nk_cursor cursor;
	const struct nk_command *cmd;
	int reallocs_before;
	int count = 0;
	int found_cursor_image = 0;
	float x = 0.0f, y = 0.0f;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	pal.alloc = pa_alloc;
	pal.free = pa_free;
	pal.userdata = nk_handle_ptr(&pa);

	if (!nk_init(&ctx, &pal, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);

	/* software cursor: image-команда рисуется nk_build'ом в ctx->memory */
	memset(&cursor, 0, sizeof(cursor));
	cursor.img.handle = nk_handle_id(7);
	cursor.img.w = 12;
	cursor.img.h = 18;
	cursor.size = nk_vec2(12.0f, 18.0f);
	cursor.offset = nk_vec2(2.0f, 3.0f);
	ctx.style.cursors[NK_CURSOR_ARROW] = &cursor;
	ctx.style.cursor_visible = nk_true;

	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 5, 5);
	nk_input_end(&ctx);

	/* кадр набивается до состояния "меньше одной команды изображения".
	 * nk_end сам может вытолкнуть grow - тогда свободного места при
	 * nk__begin снова много и сцена не сработала бы; поэтому кадр
	 * повторяется (nk_clear сбрасывает FRONT, ёмкость сохраняется),
	 * пока после nk_end свободного места меньше одной команды курсора */
	{
		int frame;
		for (frame = 0; frame < 16; frame++) {
			if (!nk_begin(&ctx, "w", nk_rect(0, 0, 600, 400), 0)) return 11;
			while ((ctx.memory.size - ctx.memory.allocated) >=
					sizeof(struct nk_command_image)) {
				nk_fill_rect(nk_window_get_canvas(&ctx), nk_rect(x, y, 10.0f, 10.0f),
					0.0f, nk_rgba(255, 255, 255, 255));
				x += 15.0f;
				if (x > 580.0f) { x = 0.0f; y += 15.0f; }
			}
			nk_end(&ctx);
			if ((ctx.memory.size - ctx.memory.allocated) <
					sizeof(struct nk_command_image))
				break;
			nk_clear(&ctx);
		}
		if (frame == 16) return 12;
	}

	reallocs_before = pa.reallocs;
	cmd = nk__begin(&ctx);
	/* ленивый nk_build внутри nk__begin рисует cursor image и обязан
	 * переехать арену; база читается уже после build */
	if (pa.reallocs == reallocs_before) {
		printf("a02: FAIL scenario not exercised: no relocation during build\n");
		return 13;
	}

	while (cmd) {
		if (cmd->type < 0 || cmd->type > NK_COMMAND_CUSTOM) {
			printf("a02: FAIL command %d has garbage type %d (устаревший базовый указатель)\n",
				count, (int)cmd->type);
			return 13;
		}
		/* next == allocated - терминатор цепочки (nk__next по нему
		 * заканчивает), мусор - только смещение за allocated */
		if (cmd->next > ctx.memory.allocated) return 14;
		if (cmd->type == NK_COMMAND_IMAGE) found_cursor_image++;
		count++;
		cmd = nk__next(&ctx, cmd);
	}
	if (count < 3) {
		printf("a02: FAIL too few commands: %d\n", count);
		return 15;
	}
	if (!found_cursor_image) return 16;

	/* повторная итерация - build уже выполнен, база стабильна */
	count = 0;
	for (cmd = nk__begin(&ctx); cmd; cmd = nk__next(&ctx, cmd)) {
		if (cmd->type < 0 || cmd->type > NK_COMMAND_CUSTOM) return 17;
		count++;
	}
	if (count < 3) return 18;

	nk_free(&ctx);
	pa_free_all(&pa);
	printf("test_nuklear_a02_build_before_begin: PASS\n");
	return 0;
}
