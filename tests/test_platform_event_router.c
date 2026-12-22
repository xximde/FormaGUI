/* Этап 1 (S7): маршрутизация событий единого pump.
 * Проверяется доставка событий по реестру windowID→окно: своё windowID
 * попадает в очередь владельца и дренируется его frame_begin; события,
 * закачанные чужим pump, не трогают input до своего кадра; чужой
 * windowID отбрасывается; без-оконные (QUIT) доставляются всем окнам;
 * уничтожение окна не ломает очередь остальных. */
#include <SDL3/SDL.h>
#include <stdio.h>

#include "nuklear/nuklear.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

int forma_test_entry_test_platform_event_router(int argc, char **argv) {
    (void)argc; (void)argv;
	CHECK(forma_platform_runtime_start());

	FormaPlatformWindow *wa = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("router-a")));
	CHECK(wa != NULL);
	FormaPlatformWindow *wb = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("router-b")));
	CHECK(wb != NULL);

	/* --- 1: атрибуция id→окно, своё windowID доставляется владельцу ----- */
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	/* Массив SDL выделяет на каждый вызов — освобождать до любого выхода. */
	SDL_WindowID ida = (count == 2) ? SDL_GetWindowID(wins[0]) : 0;
	SDL_WindowID idb = (count == 2) ? SDL_GetWindowID(wins[1]) : 0;
	SDL_free(wins);
	CHECK(ida != 0 && idb != 0);

	struct nk_context *ca = forma_platform_frame_begin(wa);
	CHECK(ca != NULL);
	struct nk_context *cb = forma_platform_frame_begin(wb);
	CHECK(cb != NULL);

	/* Порядок SDL_GetWindows не обязан совпадать с порядком создания:
	 * атрибуция по факту доставки — motion(ida) смещает ровно одно окно. */
	float a0 = ca->input.mouse.pos.x;
	float b0 = cb->input.mouse.pos.x;
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = ida;
	e.motion.x = 111;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	float a1 = ca->input.mouse.pos.x;
	float b1 = cb->input.mouse.pos.x;
	CHECK((a1 != a0) != (b1 != b0));            /* ровно один получатель */

	FormaPlatformWindow *win_a = (a1 != a0) ? wa : wb;  /* владелец ida */
	FormaPlatformWindow *win_b = (a1 != a0) ? wb : wa;  /* владелец idb */
	struct nk_context *ctx_a = (a1 != a0) ? ca : cb;
	struct nk_context *ctx_b = (a1 != a0) ? cb : ca;

	/* --- 2: кросс-pump — чужой pump кладёт в очередь, свой кадр доставляет */
	float bx2 = ctx_b->input.mouse.pos.x;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = idb;
	e.motion.x = 333;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(win_a) != NULL);
	CHECK(ctx_b->input.mouse.pos.x == bx2);     /* ещё лежит в очереди B */
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(ctx_b->input.mouse.pos.x != bx2);     /* доставлено кадром B */

	float ax2 = ctx_a->input.mouse.pos.x;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = ida;
	e.motion.x = 222;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(ctx_a->input.mouse.pos.x == ax2);     /* B не тронул input A */
	CHECK(forma_platform_frame_begin(win_a) != NULL);
	CHECK(ctx_a->input.mouse.pos.x != ax2);     /* доставлено кадром A */

	/* --- 3: чужой windowID — drop --------------------------------------- */
	float ax3 = ctx_a->input.mouse.pos.x;
	float bx3 = ctx_b->input.mouse.pos.x;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = 0xF0000000;             /* не в реестре */
	e.motion.x = 999;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(win_a) != NULL);
	CHECK(ctx_a->input.mouse.pos.x == ax3);
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(ctx_b->input.mouse.pos.x == bx3);

	/* --- 3b: wait_event — своё событие в pending, чужое не трогает input -- */
	float ax4 = ctx_a->input.mouse.pos.x;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = idb;
	e.motion.x = 777;
	CHECK(SDL_PushEvent(&e));
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = ida;
	e.motion.x = 888;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_wait_event(win_a, 200));
	CHECK(forma_platform_frame_begin(win_a) != NULL);
	CHECK(ctx_a->input.mouse.pos.x != ax4);     /* своё 888 доставлено A */
	CHECK(ctx_b->input.mouse.pos.x == bx3);     /* чужое 777 не попало в A */
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(ctx_b->input.mouse.pos.x != bx3);     /* 777 доставлено кадром B */

	/* --- 4: QUIT — без-оконное событие, доставляется всем окнам ---------- */
	SDL_zero(e);
	e.type = SDL_EVENT_QUIT;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(win_a) != NULL);
	CHECK(forma_platform_window_should_close(win_a));
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(forma_platform_window_should_close(win_b));

	/* --- 5: уничтожение A, B продолжает работать ------------------------ */
	forma_platform_window_destroy(win_a);
	float bx5 = ctx_b->input.mouse.pos.x;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = idb;
	e.motion.x = 555;
	CHECK(SDL_PushEvent(&e));
	CHECK(forma_platform_frame_begin(win_b) != NULL);
	CHECK(ctx_b->input.mouse.pos.x != bx5);
	forma_platform_window_destroy(win_b);

	/* --- 6: повторный цикл create/destroy -------------------------------- */
	FormaPlatformWindow *wc = forma_platform_window_create(
		forma_window_config(.width = 160, .height = 120, .title = forma_string("router-c")));
	CHECK(wc != NULL);
	CHECK(forma_platform_frame_begin(wc) != NULL);
	forma_platform_window_destroy(wc);
	FormaPlatformWindow *wd = forma_platform_window_create(
		forma_window_config(.width = 160, .height = 120, .title = forma_string("router-d")));
	CHECK(wd != NULL);
	CHECK(forma_platform_frame_begin(wd) != NULL);
	forma_platform_window_destroy(wd);

	forma_platform_runtime_stop();
	printf("test_platform_event_router: PASS\n");
	return 0;
}
