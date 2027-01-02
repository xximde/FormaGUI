/* LAY-15 (owner Q1, 2026-12-04): nk_widget() квантует слот по той же
 * реберной сетке, что и растеризация (draw_list.config.pixel_round,
 * nk_draw_list_snap_rect_edges), а не секущим (int): владение
 * пограничным пикселем переворачивается ровно там, где меняется
 * отрисовка; общая грань соседних слотов получает одно значение
 * (мост без зазоров/перекрытий). pixel_round == 0 сохраняет прежнее
 * поведение (обратная совместимость до первого nk_convert).
 *
 * q = 1/1.5 (сетка 2/3 логического px): слоты 100.6 высотой.
 * Грань raw=100.6: trunc → 100, snap → 100.667. Точка 100.4 (центр
 * последнего device-ряда первой полосы) должна принадлежать ПЕРВОМУ
 * виджету (как нарисовано), а не второму (как было при trunc).
 *
 * usage: test_nuklear_lay15_gate
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <math.h>
#include <stdio.h>

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом геометрия гейта nk_widget, кадру нужны только layout и canvas.
 * Носитель — память теста (кадрового GC больше нет), поэтому снимается со
 * списка явно перед nk_free. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

#define ROW_H 100.6f

static int grid_edge(float edge, float q) {
	float g = edge / q;
	return fabsf(g - nearbyintf(g)) < 1e-3f;
}

int main(void) {
	struct nk_context ctx;
	struct nk_rect a, b;
	enum nk_widget_layout_states sa, sb;
	const float q = 1.0f / 1.5f;
	float my;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	/* --- 1: снап-сетка — ownership по нарисованной границе ------------- */
	if (!nk_init_default(&ctx, &stub_font)) return 10;
	ctx.draw_list.config.pixel_round = q;
	ctx.style.window.spacing = nk_vec2(0.0f, 0.0f); /* мост впритык */

	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 10, 0);
	nk_input_end(&ctx);
	nk_scope_publish(&ctx, &carrier);      /* порядок списка = порядок открытий */
	nk_scope_set_active(&ctx, &carrier);   /* зеркало ctx->active — решение теста */
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 600), NK_WINDOW_NO_SCROLLBAR)) return 11;
	nk_layout_row_dynamic(&ctx, ROW_H, 1);
	sa = nk_widget(&a, &ctx);
	sb = nk_widget(&b, &ctx);
	nk_scope_close(&ctx);

	/* Общая грань: обе квантованные версии совпадают (мост без зазоров). */
	if (fabsf(b.y - (a.y + a.h)) > 1e-4f) {
		printf("lay15: b.y=%f != a-bottom=%f\n", b.y, a.y + a.h);
		nk_free(&ctx);
		return 12;
	}
	/* Все рёбра на физической сетке q (x-рёбра окна, y/x-h грань слота). */
	if (!grid_edge(a.y, q) || !grid_edge(b.y, q) || !grid_edge(b.y + b.h, q) ||
		!grid_edge(a.x, q) || !grid_edge(a.x + a.w, q)) {
		printf("lay15: edge off grid a=(%f,%f,%f,%f) b.y=%f\n", a.x, a.y, a.w, a.h, b.y);
		nk_free(&ctx);
		return 13;
	}
	/* Грань действительно сдвинулась относительно trunc (иначе тест пустой). */
	if (b.y < (float)((int)(a.y + ROW_H))) {
		nk_free(&ctx);
		return 14;
	}
	/* Контекст жив (nk_clear, не nk_free): второй проход ниже использует
	 * его повторно; пулы освобождает nk_free перед реинициализацией. */
	nk_clear(&ctx);

	/* Курсор — центр последнего device-ряда первой полосы (на 0.267 лог.
	 * ниже снап-грани, на 0.4 выше trunc-грани): новый код отдаёт ряд А,
	 * прежний отдавал бы B. */
	my = b.y - 0.2667f;
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 10, my);
	nk_input_end(&ctx);
	nk_scope_publish(&ctx, &carrier);
	nk_scope_set_active(&ctx, &carrier);
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 600), NK_WINDOW_NO_SCROLLBAR)) return 15;
	nk_layout_row_dynamic(&ctx, ROW_H, 1);
	sa = nk_widget(&a, &ctx);
	sb = nk_widget(&b, &ctx);
	nk_scope_close(&ctx);
	if (sa != NK_WIDGET_VALID || sb != NK_WIDGET_ROM) {
		printf("lay15: ownership sa=%d sb=%d (ожидалось VALID=%d ROM=%d)\n",
			(int)sa, (int)sb, (int)NK_WIDGET_VALID, (int)NK_WIDGET_ROM);
		nk_free(&ctx);
		return 16;
	}
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);

	/* --- 2: q == 0 — прежнее усечение сохранено ------------------------- */
	if (!nk_init_default(&ctx, &stub_font)) return 20;
	ctx.draw_list.config.pixel_round = 0.0f;
	ctx.style.window.spacing = nk_vec2(0.0f, 0.0f);
	nk_input_begin(&ctx);
	nk_input_motion(&ctx, 10, 0);
	nk_input_end(&ctx);
	nk_scope_publish(&ctx, &carrier);
	nk_scope_set_active(&ctx, &carrier);
	if (!nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 600), NK_WINDOW_NO_SCROLLBAR)) return 21;
	nk_layout_row_dynamic(&ctx, ROW_H, 1);
	sa = nk_widget(&a, &ctx);
	sb = nk_widget(&b, &ctx);
	nk_scope_close(&ctx);
	/* trunc: высота усекается до 100, следующий слот начинается с int-грани. */
	if (fabsf(a.h - 100.0f) > 1e-4f || fabsf(b.y - (a.y + 100.0f)) > 1e-4f) {
		printf("lay15: legacy trunc a.h=%f b.y=%f (a.y=%f)\n", a.h, b.y, a.y);
		nk_free(&ctx);
		return 22;
	}
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);

	printf("test_nuklear_lay15_gate: OK\n");
	return 0;
}
