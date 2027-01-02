/* Этап 2 (FloatWin): платформенный слой спутников и share group.
 * Проверяется: все спутники root в одной GL share group; adopt шрифтов root
 * (равенство atlas size, font_set с handle'ами производителя, дисциплина
 * поколений без разыменования устаревших handle'ов); независимый рендер всех
 * поверхностей (32 устройства); shared image (adopt + идемпотентность +
 * destroy с unadopt); публикации атласа при «скрытом» потребителе (рендер
 * потребителя отсутствует между публикациями); новый потребитель после
 * нескольких публикаций; уничтожение в разном порядке; повторные
 * create/destroy циклы; fault injection глубочайшей точки частичной
 * инициализации (полный rollback, восстановление работы). */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "nuklear/nuklear.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

static const uint32_t LATIN[] = {0x20, 0x7E, 0};

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin. Носитель
 * живёт на стеке этого вызова, поэтому снимается со списка контекста после
 * рендера: запись лежит в стеке этого вызова и nk_clear её не освобождает, а nk_build
 * следующего кадра прошёлся бы по умершему стеку. Рендер обязан застать
 * носитель опубликованным — иначе поверхность рисуется пустой. */
static int render_frame(FormaPlatformWindow *window) {
	struct nk_context *ctx = forma_platform_frame_begin(window);
	if (!ctx) return -1;
	struct nk_window carrier;
	memset(&carrier, 0, sizeof(carrier));
	nk_scope_publish(ctx, &carrier);
	nk_scope_set_active(ctx, &carrier);
	if (nk_scope_open(ctx, &carrier, nk_rect(0, 0, 150, 110), 0)) {
		nk_layout_row_static(ctx, 20, 60, 2);
		nk_button_label(ctx, "btn");
		nk_label(ctx, "s", NK_TEXT_LEFT);
		nk_scope_close(ctx);
	}
	int commands = 0;
	const struct nk_command *cmd = NULL;
	nk_foreach(cmd, ctx) commands++;
	forma_platform_frame_end(window);
	nk_scope_set_active(ctx, NULL);
	nk_scope_unlink(ctx, &carrier);
	CHECK(forma_platform_gl_error_check(window));
	return commands;
}

static bool satellite_fail_hook(void) { return true; }

/* Этап 3 (FloatWin): событие спутника из timer-потока будит блокирующее
 * дежурство root (routed wake: чужой windowID уходит в очередь владельца,
 * wait возвращает true немедленно). */
typedef struct { SDL_WindowID id; } WakePayload;

static Uint32 SDLCALL wake_timer_cb(void *userdata, SDL_TimerID timer, Uint32 interval) {
	(void)interval;
	WakePayload *payload = userdata;
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.windowID = payload->id;
	event.motion.x = 555.0f;
	SDL_PushEvent(&event);
	SDL_RemoveTimer(timer);
	return 0;
}

int forma_test_entry_test_platform_floatwin(int argc, char **argv) {
    (void)argc; (void)argv;
	CHECK(forma_platform_runtime_start());

	FormaPlatformWindow *root = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("fw-root")));
	CHECK(root != NULL);

	/* --- 1: 32 спутника, все в одной share group -------------------------- */
	enum { SATS = 32 };
	FormaPlatformWindow *sats[SATS] = {0};
	char title[32];
	for (int i = 0; i < SATS; i++) {
		snprintf(title, sizeof(title), "fw-s%02d", i);
		sats[i] = forma_platform_window_create_satellite(root,
			forma_window_config(.width = 160, .height = 120, .title = forma_string(title)), true);
		CHECK(sats[i] != NULL);
		CHECK(forma_platform_same_share_group(root, sats[i]));
	}
	for (int i = 0; i < SATS; i++)
		for (int j = i + 1; j < SATS; j++)
			CHECK(forma_platform_same_share_group(sats[i], sats[j]));

	/* --- 2: default-bake атласа при создании согласован в группе ----------- */
	{
		int rw = 0, rh = 0, sw = 0, sh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh) && rw > 0 && rh > 0);
		CHECK(forma_platform_font_atlas_size(sats[0], &sw, &sh));
		CHECK(sw == rw && sh == rh);
	}

	/* --- 3: независимый рендер всех поверхностей --------------------------- */
	for (int f = 0; f < 3; f++) {
		CHECK(render_frame(root) > 0);
		for (int i = 0; i < SATS; i++)
			CHECK(render_frame(sats[i]) > 0);
	}

	/* --- 4: общий atlas: rebuild root, adopt спутниками, font_set --------- */
	FormaPlatformFont *fonts[1] = {0};
	FormaPlatformFontConfig cfg = {.path = "fonts/cascadia.ttf", .size = 13.0f,
		.glyphs = FORMA_FONT_GLYPHS_TEXT, .ranges = LATIN};
	CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
	CHECK(forma_platform_font_nuklear(fonts[0]) != NULL);
	{
		int rw = 0, rh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(rw > 0 && rh > 0);
		for (int i = 0; i < SATS; i++) {
			int sw = 0, sh = 0;
			CHECK(forma_platform_font_atlas_size(sats[i], &sw, &sh));
			CHECK(sw == rw && sh == rh);
			CHECK(forma_platform_font_set(sats[i], fonts[0]));
		}
	}
	CHECK(forma_platform_font_set(root, fonts[0]));

	/* --- 5: дисциплина поколений: handle прошлого массива отклоняется ----- */
	{
		FormaPlatformFont *stale = fonts[0];     /* указатель старого массива */
		CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
		CHECK(stale != fonts[0]);
		CHECK(forma_platform_font_set(root, fonts[0]));
		/* отказ по членству без разыменования освобождённого массива */
		CHECK(forma_platform_font_set(root, stale) == false);
		CHECK(forma_platform_font_set(sats[0], stale) == false);
		for (int i = 0; i < SATS; i++)
			CHECK(forma_platform_font_set(sats[i], fonts[0]));
	}

	/* --- 6: shared image: load на root, adopt, отрисовка, destroy --------- */
	{
		FormaPlatformImage *img =
			forma_platform_image_load(root, "demos/assets/studio_image.png");
		CHECK(img != NULL);
		CHECK(forma_platform_image_adopt(sats[0], img));
		CHECK(forma_platform_image_adopt(sats[0], img));   /* идемпотент */
		CHECK(forma_platform_image_adopt(sats[1], img));
		struct nk_context *ctx = forma_platform_frame_begin(sats[0]);
		CHECK(ctx != NULL);
		/* Тот же каркас, что в render_frame: носитель на стеке, снимается после
		 * рендера — изображение обязано быть заэмитировано этим кадром. */
		struct nk_window carrier;
		memset(&carrier, 0, sizeof(carrier));
		nk_scope_publish(ctx, &carrier);
		nk_scope_set_active(ctx, &carrier);
		if (nk_scope_open(ctx, &carrier, nk_rect(0, 0, 150, 110), 0)) {
			nk_layout_row_static(ctx, 32, 32, 1);
			nk_image(ctx, *forma_platform_image_nuklear(img));
			nk_scope_close(ctx);
		}
		forma_platform_frame_end(sats[0]);
		nk_scope_set_active(ctx, NULL);
		nk_scope_unlink(ctx, &carrier);
		forma_platform_image_destroy(root, img);
		CHECK(render_frame(sats[0]) > 0);
		CHECK(render_frame(sats[1]) > 0);
	}

	/* --- 7: публикации атласа при «скрытом» потребителе --------------------- */
	{
		CHECK(render_frame(sats[2]) > 0);   /* потребитель активен */
		for (int i = 0; i < 3; i++)
			CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
		int rw = 0, rh = 0, sw = 0, sh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(forma_platform_font_atlas_size(sats[2], &sw, &sh));
		CHECK(sw == rw && sh == rh);               /* re-adopt без рендера */
		CHECK(render_frame(sats[2]) > 0);   /* восстановление */
	}

	/* --- 8: новый потребитель после нескольких публикаций ------------------ */
	{
		FormaPlatformWindow *late = forma_platform_window_create_satellite(root,
			forma_window_config(.width = 160, .height = 120, .title = forma_string("fw-late")), true);
		CHECK(late != NULL);
		int lw = 0, lh = 0, rw = 0, rh = 0;
		CHECK(forma_platform_font_atlas_size(late, &lw, &lh));
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(lw == rw && lh == rh);               /* adopt при создании */
		CHECK(forma_platform_font_set(late, fonts[0]));
		CHECK(render_frame(late) > 0);
		forma_platform_window_destroy(late);
	}

	/* --- 9: уничтожение в разном порядке ------------------------------------ */
	{
		forma_platform_window_destroy(sats[5]);
		sats[5] = NULL;                            /* reverse loop skips it */
		CHECK(render_frame(root) > 0);
		CHECK(render_frame(sats[6]) > 0);
		/* обратный порядок, root последним */
		for (int i = SATS - 1; i >= 0; i--)
			if (sats[i]) forma_platform_window_destroy(sats[i]);
		CHECK(render_frame(root) > 0);
		forma_platform_window_destroy(root);
	}

	/* --- 10: повторные create/destroy циклы --------------------------------- */
	for (int round = 0; round < 3; round++) {
		FormaPlatformWindow *r = forma_platform_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("fw-r")));
		CHECK(r != NULL);
		FormaPlatformWindow *a = forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = forma_string("fw-ra")), true);
		CHECK(a != NULL);
		CHECK(forma_platform_same_share_group(r, a));
		CHECK(render_frame(r) > 0);
		CHECK(render_frame(a) > 0);
		forma_platform_window_destroy(a);
		CHECK(render_frame(r) > 0);
		forma_platform_window_destroy(r);
	}

	/* --- 11: fault injection глубочайшей точки частичной инициализации ----- */
	{
		FormaPlatformWindow *r = forma_platform_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("fw-f")));
		CHECK(r != NULL);
		forma_platform_satellite_init_fail_hook = satellite_fail_hook;
		CHECK(forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = forma_string("fw-fx")), true) == NULL);
		forma_platform_satellite_init_fail_hook = NULL;
		CHECK(render_frame(r) > 0);
		FormaPlatformWindow *a = forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = forma_string("fw-fy")), true);
		CHECK(a != NULL);
		CHECK(render_frame(r) > 0);
		CHECK(render_frame(a) > 0);
		forma_platform_window_destroy(a);
		forma_platform_window_destroy(r);
	}

	/* --- 12: routed wake: событие спутника будит блокирующее дежурство root - */
	{
		FormaPlatformWindow *wr = forma_platform_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("fw-wr")));
		CHECK(wr != NULL);
		FormaPlatformWindow *ws = forma_platform_window_create_satellite(wr,
			forma_window_config(.width = 160, .height = 120, .title = forma_string("fw-ws")), true);
		CHECK(ws != NULL);
		struct nk_context *cr = forma_platform_frame_begin(wr);
		struct nk_context *cs = forma_platform_frame_begin(ws);
		CHECK(cr != NULL && cs != NULL);

		int count = 0;
		SDL_Window **wins = SDL_GetWindows(&count);
		/* SDL выделяет массив на каждый вызов: читаем id и освобождаем до CHECK. */
		SDL_WindowID ida = (count == 2) ? SDL_GetWindowID(wins[0]) : 0;
		SDL_WindowID idb = (count == 2) ? SDL_GetWindowID(wins[1]) : 0;
		SDL_free(wins);
		CHECK(count == 2 && ida != 0 && idb != 0);

		/* Атрибуция по факту доставки: motion(ida) смещает ровно одно окно.
		 * cr - ctx wr (root), cs - ctx ws (спутник); сдвиг указывает, какой
		 * из id принадлежит спутнику. */
		float a0 = cr->input.mouse.pos.x, b0 = cs->input.mouse.pos.x;
		SDL_Event event;
		SDL_zero(event);
		event.type = SDL_EVENT_MOUSE_MOTION;
		event.motion.windowID = ida;
		event.motion.x = 111.0f;
		CHECK(SDL_PushEvent(&event));
		CHECK(forma_platform_frame_begin(wr) != NULL);
		CHECK(forma_platform_frame_begin(ws) != NULL);
		float a1 = cr->input.mouse.pos.x, b1 = cs->input.mouse.pos.x;
		CHECK((a1 != a0) != (b1 != b0));
		SDL_WindowID sat_id = (b1 != b0) ? ida : idb;
		float sat_before = b1;
		float root_before = a1;
		struct nk_context *sat_ctx = cs;
		struct nk_context *root_ctx = cr;

		/* Стабильно пустая SDL-очередь перед блокирующим wait: device-churn
		 * старта уже отработан кадрами, двойной дренаж ловит pump-хвосты. */
		SDL_PumpEvents();
		SDL_Event discard;
		while (SDL_PollEvent(&discard)) {}
		SDL_PumpEvents();
		while (SDL_PollEvent(&discard)) {}

		/* Очереди пусты; событие из timer-потока забирает блокирующий wait
		 * (routed wake: чужой windowID - в очередь владельца, wait true). */
		WakePayload payload = {.id = sat_id};
		SDL_TimerID timer = SDL_AddTimer(80, wake_timer_cb, &payload);
		CHECK(timer != 0);
		CHECK(forma_platform_wait_event(wr, 500) == true);

		/* Событие доставлено кадром спутника (если wait вернулся раньше
		 * таймера по ambient-событию - доставку догоняет кадр спутника);
		 * input root не тронут. */
		for (int i = 0; i < 100 && sat_ctx->input.mouse.pos.x == sat_before; i++) {
			CHECK(forma_platform_frame_begin(ws) != NULL);
			if (sat_ctx->input.mouse.pos.x == sat_before) SDL_Delay(10);
		}
		CHECK(sat_ctx->input.mouse.pos.x != sat_before);
		CHECK(forma_platform_frame_begin(wr) != NULL);
		CHECK(root_ctx->input.mouse.pos.x == root_before);

		forma_platform_window_destroy(ws);
		forma_platform_window_destroy(wr);
	}

	forma_platform_runtime_stop();
	printf("test_platform_floatwin: PASS\n");
	return 0;
}
