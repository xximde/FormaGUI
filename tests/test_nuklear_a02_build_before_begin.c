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
#include "nuklear_config.h"
#include "nuklear.h"
#include "nk_fork_test_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin. Тесту
 * нужен только наполненный командами canvas при живом ctx->seq (предмет —
 * порядок nk_build/чтения базы в nk__begin); реестр окон по имени в этом пути
 * не участвует. Носитель — память теста: снимается явно nk_scope_unlink. */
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

	/* Сцена обязана детерминированно прийти к состоянию "после nk_scope_close
	 * свободного места меньше одной команды изображения". Прямой fill до
	 * free<sizeof(image) этому мешает: pushes конца панели (scissor-reset)
	 * не влезают в остаток и вытолкивают grow - после nk_scope_close свободного
	 * места снова много, и повтор кадров вслепую не сходится. Поэтому
	 * fill-цель наращивается шагом 64: остаток заполнения перебирается,
	 * и на некотором шаге push конца панели умещается без grow, оставляя
	 * после nk_scope_close меньше команды изображения - ровно то состояние, при
	 * котором ленивый nk_build обязан переехать арену. y заворачивается по
	 * строкам clip канваса: команда полностью вне clip culled и не
	 * аллоцирует, что зацикливало заполнение (причина прежнего зависания). */
	{
		int frame;
		int exercised = 0;
		nk_size target;
		for (frame = 0, target = 0;
			 target < 8192 && !exercised && frame < 16;
			 target += 64, frame++) {
			int iters = 0;
			struct nk_command_buffer *cv;
			if (!frame_begin(&ctx, nk_rect(0, 0, 600, 400), 0)) return 11;
			cv = &carrier.buffer;
			while ((ctx.memory.size - ctx.memory.allocated) >=
					sizeof(struct nk_command_image) + target) {
				nk_fill_rect(cv, nk_rect(x, y, 10.0f, 10.0f),
					0.0f, nk_rgba(255, 255, 255, 255));
				x += 15.0f;
				if (x > 580.0f) { x = 0.0f; y += 15.0f; }
				if (y > 375.0f) y = 0.0f;
				if (++iters > 20000) return 12;
			}
			frame_end(&ctx);
			if ((ctx.memory.size - ctx.memory.allocated) <
					sizeof(struct nk_command_image))
				exercised = 1;
			else if (ctx.memory.size > (nk_size)1 << 22)
				return 12;
			else
				nk_clear(&ctx);
		}
		if (!exercised) return 12;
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

	/* K1/WP3: носитель — память теста: со списка кадра снимается самим тестом. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	pa_free_all(&pa);
	printf("test_nuklear_a02_build_before_begin: PASS\n");
	return 0;
}
