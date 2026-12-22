#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * R03: key-up освобождает логическое отображение, записанное key-down,
 * а не перемаппируется текущими модификаторами.
 *
 * Дефект: nk_sdl3_key_map выбирал отображение по модификаторам кадра для
 * обоих направлений. Ctrl+Left -> release Ctrl -> release Left поднимал
 * NK_KEY_LEFT (не нажимавшийся), NK_KEY_TEXT_WORD_LEFT застревал down;
 * Ctrl+C с уже отпущенным Ctrl не поднимал NK_KEY_COPY вовсе.
 *
 * Проверки по состоянию nk->input.keyboard (down персистентен между
 * кадрами, clicked - переход кадра): отпускание после смены модификаторов,
 * авторепит удержания, потеря фокуса, обычный путь и двойные отображения
 * (HOME -> TEXT_START + SCROLL_START).
 */

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 200, .height = 120
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static void forma_test_push_key_mod(SDL_Keycode code, Uint16 mod, bool down, bool repeat) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = repeat;
	SDL_PushEvent(&event);
}

static struct nk_context *nk_of(FormaWindow *window) {
	return forma_platform_nuklear(window->platform);
}

/* ---------- 1. Ctrl+Left, отпускание Ctrl перед Left ---------- */

static int test_word_left_release_after_ctrl_release(void) {
	FormaWindow *window = forma_test_window("FormaGUI key track wordleft");
	if (!window) return 10;
	struct nk_context *nk = nk_of(window);
	if (!nk) { forma_window_destroy(window); return 11; }

	forma_window_render(window);

	/* Ctrl+Left: поднят WORD_LEFT, не NK_KEY_LEFT. */
	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_CTRL, true, false);
	forma_window_render(window);
	if (!nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down) { forma_window_destroy(window); return 12; }

	/* Отпускание Left с уже снятым Ctrl: вверх идёт WORD_LEFT (запись
	 * key-down), переход приписан WORD_LEFT; NK_KEY_LEFT не затронут. */
	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].clicked != 1 ||
		nk->input.keyboard.keys[NK_KEY_LEFT].clicked) { forma_window_destroy(window); return 13; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Ctrl+C, отпускание Ctrl перед C ---------- */

static int test_ctrl_shortcut_release(void) {
	FormaWindow *window = forma_test_window("FormaGUI key track ctrlc");
	if (!window) return 20;
	struct nk_context *nk = nk_of(window);
	if (!nk) { forma_window_destroy(window); return 21; }

	forma_window_render(window);

	forma_test_push_key_mod(SDLK_C, SDL_KMOD_CTRL, true, false);
	forma_window_render(window);
	if (!nk->input.keyboard.keys[NK_KEY_COPY].down) { forma_window_destroy(window); return 22; }

	/* Дефект: key-up C без Ctrl не давал отображения - COPY оставался
	 * down неограниченно. Исправно: освобождение с переходом COPY. */
	forma_test_push_key_mod(SDLK_C, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_COPY].down ||
		nk->input.keyboard.keys[NK_KEY_COPY].clicked != 1) { forma_window_destroy(window); return 23; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Авторепит удержания не перемаппирует ---------- */

static int test_repeat_keeps_mapping(void) {
	FormaWindow *window = forma_test_window("FormaGUI key track repeat");
	if (!window) return 30;
	struct nk_context *nk = nk_of(window);
	if (!nk) { forma_window_destroy(window); return 31; }

	forma_window_render(window);

	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_CTRL, true, false);
	forma_window_render(window);

	/* Повтор удержания после отпускания Ctrl: down идёт по записи
	 * key-down (WORD_LEFT), не по текущим модификаторам. */
	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, true, true);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down != 1 ||
		nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].clicked != 1 ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down) { forma_window_destroy(window); return 32; }

	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down) { forma_window_destroy(window); return 33; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Потеря фокуса: всё поднято, up без записи безвреден ---------- */

static int test_focus_loss_releases(void) {
	FormaWindow *window = forma_test_window("FormaGUI key track focus");
	if (!window) return 40;
	struct nk_context *nk = nk_of(window);
	if (!nk) { forma_window_destroy(window); return 41; }

	forma_window_render(window);

	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_CTRL, true, false);
	forma_window_render(window);
	if (!nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down) { forma_window_destroy(window); return 42; }

	SDL_Event lost;
	SDL_zero(lost);
	lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&lost);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down) { forma_window_destroy(window); return 43; }

	/* Физический up после потери фокуса: записи нет - без переходов
	 * (дефектный вариант дал бы фантомный up NK_KEY_LEFT). */
	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].clicked) { forma_window_destroy(window); return 44; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. Обычный путь и двойное отображение HOME ---------- */

static int test_plain_and_home_dual(void) {
	FormaWindow *window = forma_test_window("FormaGUI key track plain");
	if (!window) return 50;
	struct nk_context *nk = nk_of(window);
	if (!nk) { forma_window_destroy(window); return 51; }

	forma_window_render(window);

	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, true, false);
	forma_window_render(window);
	if (!nk->input.keyboard.keys[NK_KEY_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].clicked != 1) { forma_window_destroy(window); return 52; }

	forma_test_push_key_mod(SDLK_LEFT, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_LEFT].down ||
		nk->input.keyboard.keys[NK_KEY_LEFT].clicked != 1) { forma_window_destroy(window); return 53; }

	/* HOME -> TEXT_START + SCROLL_START: оба вниз, оба вверх. */
	forma_test_push_key_mod(SDLK_HOME, SDL_KMOD_NONE, true, false);
	forma_window_render(window);
	if (!nk->input.keyboard.keys[NK_KEY_TEXT_START].down ||
		!nk->input.keyboard.keys[NK_KEY_SCROLL_START].down) { forma_window_destroy(window); return 54; }

	forma_test_push_key_mod(SDLK_HOME, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (nk->input.keyboard.keys[NK_KEY_TEXT_START].down ||
		nk->input.keyboard.keys[NK_KEY_SCROLL_START].down) { forma_window_destroy(window); return 55; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_key_track(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_word_left_release_after_ctrl_release())) { fprintf(stderr, "test_word_left_release_after_ctrl_release: FAIL %d\n", code); return code; }
	printf("OK word-left released after Ctrl release\n");
	if ((code = test_ctrl_shortcut_release())) { fprintf(stderr, "test_ctrl_shortcut_release: FAIL %d\n", code); return code; }
	printf("OK Ctrl+C released after Ctrl release\n");
	if ((code = test_repeat_keeps_mapping())) { fprintf(stderr, "test_repeat_keeps_mapping: FAIL %d\n", code); return code; }
	printf("OK repeat keeps key-down mapping\n");
	if ((code = test_focus_loss_releases())) { fprintf(stderr, "test_focus_loss_releases: FAIL %d\n", code); return code; }
	printf("OK focus loss releases keys, late up is harmless\n");
	if ((code = test_plain_and_home_dual())) { fprintf(stderr, "test_plain_and_home_dual: FAIL %d\n", code); return code; }
	printf("OK plain path and HOME dual mapping\n");

	printf("test_key_track: OK\n");
	return 0;
}
