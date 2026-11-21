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
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

int main(void) {
	struct nk_context ctx;
	struct nk_window *win;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	if (!nk_init_default(&ctx, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);

	/* кадр 1: NO_INPUT + MOVABLE + клик в заголовке; прежний код deref NULL */
	nk_input_begin(&ctx);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_true);
	nk_input_end(&ctx);
	if (!nk_begin(&ctx, "no_input", nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE | NK_WINDOW_NO_INPUT)) return 11;
	nk_end(&ctx);

	win = nk_window_find(&ctx, "no_input");
	if (!win) return 12;
	if (!(win->flags & NK_WINDOW_NO_INPUT)) return 13;
	if (win->bounds.x != 10.0f || win->bounds.y != 10.0f) return 14;
	nk_clear(&ctx);

	/* кадр 2: отпустить кнопку */
	nk_input_begin(&ctx);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_false);
	nk_input_end(&ctx);
	if (!nk_begin(&ctx, "no_input", nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 15;
	nk_end(&ctx);
	nk_clear(&ctx);

	/* кадр 3: нажатие в заголовке; кадр нажатия окно не двигает */
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 15, 12);
	nk_input_button(&ctx, NK_BUTTON_LEFT, 15, 12, nk_true);
	nk_input_end(&ctx);
	if (!nk_begin(&ctx, "no_input", nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 16;
	nk_end(&ctx);
	win = nk_window_find(&ctx, "no_input");
	if (!win) return 17;
	nk_clear(&ctx);

	/* кадр 4: удержание + движение - окно двигается на дельту */
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 25, 17);
	nk_input_end(&ctx);
	if (!nk_begin(&ctx, "no_input", nk_rect(10, 10, 200, 100),
		NK_WINDOW_MOVABLE)) return 18;
	nk_end(&ctx);

	win = nk_window_find(&ctx, "no_input");
	if (!win) return 19;
	if (win->bounds.x != 20.0f || win->bounds.y != 15.0f) {
		printf("a12: FAIL movable window did not track drag: (%f, %f)\n",
			win->bounds.x, win->bounds.y);
		return 20;
	}

	nk_free(&ctx);
	printf("test_nuklear_a12_no_input_movable: PASS\n");
	return 0;
}
