/* A12: при NK_WINDOW_NO_INPUT ввода нет (in == 0), но перемещаемое окно
 * всё равно читало кнопки мыши в nk_panel_begin - deref NULL и падение.
 * Исправление: движение заголовком выполняется только при наличии ввода.
 *
 * Кадр 1 воспроизводит сцену: MOVABLE + NO_INPUT + клик внутри заголовка.
 * Прежний код падал бы здесь (чтение in->mouse.buttons по NULL), исправный
 * завершает кадр и не сдвигает окно. Кадры 2-4 - положительный контроль:
 * обычное перемещаемое окно с вводом живо и двигается заголовком
 * (кадр нажатия не двигает, кадр удержания с движением двигает).
 *
 * usage: test_nuklear_a12_no_input_movable
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin. Живой
 * механизм здесь - guard в nk_panel_begin (движение заголовком только при
 * наличии ввода), а он вызывается и из nk_scope_open; реестр окон по имени
 * в проверке не участвует. Носитель - память теста, снимается nk_scope_unlink. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static nk_bool
frame_open(struct nk_context *ctx, struct nk_rect bounds, nk_flags flags)
{
	nk_clear(ctx);                      /* новый кадр: ctx->seq++ и освобождение арены */
	nk_scope_publish(ctx, &carrier);    /* порядок списка = порядок открытий = z-порядок */
	nk_scope_set_active(ctx, &carrier); /* зеркало ctx->active — решение вызывающей стороны */
	return nk_scope_open(ctx, &carrier, bounds, flags);
}

/* Панель действительно создана в этом кадре (то, что давал nk_window_find по
 * реестру): читается внутри кадра, до закрытия. */
#define FRAMED(ctx) ((ctx)->current == &carrier && (ctx)->current->layout)

int main(void) {
	struct nk_context ctx;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	if (!nk_init_default(&ctx, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);

	/* кадр 1: NO_INPUT + MOVABLE + клик в заголовке; прежний код deref NULL */
	nk_input_begin(&ctx);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_true);
	nk_input_end(&ctx);
	if (!frame_open(&ctx, nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE | NK_WINDOW_NO_INPUT)) return 11;
	nk_bool framed = FRAMED(&ctx);
	nk_scope_close(&ctx);

	if (!framed) return 12;
	if (!(carrier.flags & NK_WINDOW_NO_INPUT)) return 13;
	if (carrier.bounds.x != 10.0f || carrier.bounds.y != 10.0f) return 14;
	nk_clear(&ctx);

	/* кадр 2: отпустить кнопку */
	nk_input_begin(&ctx);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_false);
	nk_input_end(&ctx);
	if (!frame_open(&ctx, nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 15;
	nk_scope_close(&ctx);
	nk_clear(&ctx);

	/* кадр 3: нажатие в заголовке; кадр нажатия окно не двигает */
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 15, 12);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_true);
	nk_input_end(&ctx);
	if (!frame_open(&ctx, nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 16;
	framed = FRAMED(&ctx);
	nk_scope_close(&ctx);
	if (!framed) return 17;
	nk_clear(&ctx);

	/* кадр 4: удержание + движение - окно двигается на дельту */
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 25, 17);
	nk_input_end(&ctx);
	if (!frame_open(&ctx, nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 18;
	framed = FRAMED(&ctx);
	nk_scope_close(&ctx);

	if (!framed) return 19;
	if (carrier.bounds.x != 20.0f || carrier.bounds.y != 15.0f) {
		printf("a12: FAIL movable window did not track drag: (%f, %f)\n",
			carrier.bounds.x, carrier.bounds.y);
		return 20;
	}

	/* K1/WP3: носитель - память теста: со списка кадра снимается самим тестом. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);
	printf("test_nuklear_a12_no_input_movable: PASS\n");
	return 0;
}
