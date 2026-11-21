/* A07: несколько физических владельцев одного логического ключа. RETURN и
 * KP_ENTER оба отображаются в NK_KEY_ENTER; наивный бэкенд шлёт
 * nk_input_key на каждый физический event - второй down удваивал clicked,
 * первый key-up отпускал ещё удерживаемый вторым владельцем ключ.
 * Исправление: счётчик владельцев key_down_count - down уходит только при
 * переходе 0->1, up - только при возврате в 0.
 *
 * Тест собирает SDL_KeyboardEvent вручную и кормит nk_sdl3_handle_event;
 * key-путь не вызывает SDL-функций, поэтому SDL/GL никогда не
 * инициализируются (достаточно инициализировать sdl.ctx и ui_scale).
 *
 * Сценарии:
 *   1. RETURN down -> KP_ENTER down -> RETURN up -> KP_ENTER up:
 *      ровно один down/clicked на всю пару, up только после обоих отпусканий.
 *   2. Лишний key-up без владельца ничего не меняет.
 *   3. Повтор удержания по записи key-down шлёт down, не создавая нового
 *      владельца (R03).
 *   4. Повтор без записи (потеря фокуса при удержании) создаёт нового
 *      владельца и шлёт авторепит down.
 *
 * usage: test_nuklear_sdl3_key_owners
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define GLAD_GL_IMPLEMENTATION
#include <glad/gl.h>

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#define NK_SDL3_GL3_IMPLEMENTATION
#include "nuklear_sdl3_gl3.h"

#include <stdio.h>

/* Заглушки моста эффектов: линкер требует определения, исполнение
 * невозможно в headless-тесте. */
bool forma_nuklear_effect_bridge_draw(const struct nk_draw_command *cmd,
	float scale_x, float scale_y, int framebuffer_w, int framebuffer_h) {
	(void)cmd; (void)scale_x; (void)scale_y; (void)framebuffer_w; (void)framebuffer_h;
	return false;
}
void forma_nuklear_effect_bridge_clear(void) {}
void forma_nuklear_effect_bridge_destroy(void) {}

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static SDL_Event key_event(SDL_Keycode code, int down, int repeat, unsigned mod) {
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	e.key.key = code;
	e.key.mod = (SDL_Keymod)mod;
	e.key.down = down ? true : false;
	e.key.repeat = repeat ? true : false;
	return e;
}

/* Состояние NK_KEY_ENTER: down-флаг и счётчик clicked. */
static int enter_down(void) {
	return sdl.ctx.input.keyboard.keys[NK_KEY_ENTER].down != 0;
}
static int enter_clicked(void) {
	return (int)sdl.ctx.input.keyboard.keys[NK_KEY_ENTER].clicked;
}
static int enter_owners(void) {
	return sdl.key_down_count[NK_KEY_ENTER];
}

int main(void) {
	static struct nk_user_font stub_font;
	SDL_Event e;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	if (!nk_init_default(&sdl.ctx, &stub_font)) return 10;
	nk_style_set_font(&sdl.ctx, &stub_font);
	sdl.ui_scale = 1.0f;

	/* --- 1: два физических владельца NK_KEY_ENTER ----------------------- */
	e = key_event(SDLK_RETURN, 1, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 11;
	if (enter_down() != 1) return 12;
	if (enter_clicked() != 1) return 13;
	if (enter_owners() != 1) return 14;

	e = key_event(SDLK_KP_ENTER, 1, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 15;
	if (enter_down() != 1) return 16;
	if (enter_clicked() != 1) return 17;   /* второй владелец не удваивает */
	if (enter_owners() != 2) return 18;

	e = key_event(SDLK_RETURN, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 19;
	if (enter_down() != 1) return 20;      /* KP_ENTER ещё держит */
	if (enter_clicked() != 1) return 21;
	if (enter_owners() != 1) return 22;

	e = key_event(SDLK_KP_ENTER, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 23;
	if (enter_down() != 0) return 24;      /* последний владелец отпустил */
	if (enter_clicked() != 2) return 25;   /* один полный цикл нажатия */
	if (enter_owners() != 0) return 26;

	/* --- 2: лишний key-up без владельца --------------------------------- */
	e = key_event(SDLK_KP_ENTER, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 27;
	if (enter_down() != 0) return 28;
	if (enter_clicked() != 2) return 29;
	if (enter_owners() != 0) return 30;

	/* --- 3: авторепит удержания по записи key-down (R03) ----------------- */
	e = key_event(SDLK_RETURN, 1, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 31;
	if (enter_owners() != 1) return 32;

	e = key_event(SDLK_KP_ENTER, 1, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 33;
	if (enter_clicked() != 3) return 34;   /* 1 (цикл 1) + down + владельцы */

	e = key_event(SDLK_RETURN, 1, 1, 0);   /* repeat удерживаемого RETURN */
	if (!nk_sdl3_handle_event(&e)) return 35;
	if (enter_down() != 1) return 36;
	if (enter_clicked() != 4) return 37;   /* авторепит down по записи */
	if (enter_owners() != 2) return 38;    /* нового владельца нет */

	e = key_event(SDLK_RETURN, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 39;
	if (enter_down() != 1) return 40;      /* KP_ENTER держит */
	if (enter_owners() != 1) return 41;

	e = key_event(SDLK_KP_ENTER, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 42;
	if (enter_down() != 0) return 43;
	if (enter_owners() != 0) return 44;

	/* --- 4: авторепит без записи (потеря фокуса при удержании) ---------- */
	e = key_event(SDLK_RETURN, 1, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 45;
	if (enter_owners() != 1) return 46;
	/* запись key-down теряется, счётчик владельцев сохраняется */
	{
		int slot = nk_sdl3_key_track_find((int)SDLK_RETURN);
		if (slot < 0) return 47;
		sdl.key_track[slot].code = 0;
		sdl.key_track[slot].count = 0;
	}

	e = key_event(SDLK_RETURN, 1, 1, 0);
	if (!nk_sdl3_handle_event(&e)) return 48;
	if (enter_down() != 1) return 49;
	if (enter_clicked() != 7) return 50;   /* 6 от e45 + авторепит down */
	if (enter_owners() != 2) return 51;

	e = key_event(SDLK_RETURN, 0, 0, 0);
	if (!nk_sdl3_handle_event(&e)) return 52;
	if (enter_owners() != 1) return 53;    /* отпустился только повторный */
	if (enter_down() != 1) return 54;

	printf("test_nuklear_sdl3_key_owners: PASS\n");
	return 0;
}
