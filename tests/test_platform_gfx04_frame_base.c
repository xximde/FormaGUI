/*
 * GFX-04: кадр обязан начинаться с определённой базы (glClear в
 * forma_platform_frame_end до nk_sdl3_render). До фиксации передний буфер
 * не очищался: сторонняя запись в бэкбуфер переносилась в следующий кадр,
 * alpha прозрачных окон копилась к 1, первое содержимое после resize/отказа
 * не определено.
 *
 * Проба — платформенный кадр без core-прохода (frame_begin+frame_end напрямую,
 * nk-очередь пуста): единственный источник пикселей кадра — база очистки.
 * Наблюдение — шов forma_platform_test_pre_swap_hook (контекст окна активен,
 * кадр готов до SDL_GL_SwapWindow): снимок всего буфера; в режиме paint —
 * белая заливка поверх кадра (имитация остатка, который без очистки перешёл
 * бы дальше; на WGL presented-кадр сохраняется в бэкбуфере, см.
 * readback-коммент test_floatwin_visual).
 *
 * Проверяется:
 *  1) непрозрачное окно, кадр N1: весь буфер (0,0,0,255);
 *  2) белая заливка в N1, пустые кадры N2/N3: читается снова (0,0,0,255) —
 *     остаток между кадрами не переносится;
 *  3) прозрачное окно (если платформа подтвердила SDL_WINDOW_TRANSPARENT):
 *     та же схема читается (0,0,0,0) — alpha не копится.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/* Тестовые швы объявляются в тестах (конвенция forma_platform_fonts_build_hook). */
extern void (*forma_platform_test_pre_swap_hook)(FormaPlatformWindow *window);

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx04_frame_base: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static unsigned char *g_pixels;
static size_t g_capacity;
static int g_w, g_h;
static bool g_captured;
static bool g_paint_after_capture;
static bool g_paint_only; /* заливка без снимка (кадр-источник остатка) */

static void pre_swap_probe(FormaPlatformWindow *window) {
	int w = 0, h = 0;
	SDL_Window *handle = (SDL_Window *)forma_platform_test_window_handle(window);
	if (!handle || !SDL_GetWindowSizeInPixels(handle, &w, &h) || w <= 0 || h <= 0) return;
	size_t need = (size_t)w * (size_t)h * 4;
	if (need > g_capacity) {
		free(g_pixels);
		g_pixels = malloc(need);
		if (!g_pixels) { g_capacity = 0; return; }
		g_capacity = need;
	}
	if (!g_paint_only) {
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g_pixels);
		if (glGetError() != GL_NO_ERROR) return;
		g_w = w;
		g_h = h;
		g_captured = true;
	}
	if (g_paint_after_capture) {
		GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
		if (scissor) glDisable(GL_SCISSOR_TEST);
		glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (scissor) glEnable(GL_SCISSOR_TEST);
	}
}

static void arm(bool capture, bool paint) {
	g_captured = false;
	g_paint_after_capture = paint;
	g_paint_only = !capture && paint;
}

/* true, если весь буфер равен (r,g,b,a); при расхождении печатает виновника. */
static bool buffer_is(unsigned char r, unsigned char gg, unsigned char b, unsigned char a) {
	if (!g_captured) return false;
	for (int i = 0; i < g_w * g_h; i++) {
		const unsigned char *p = g_pixels + (size_t)i * 4;
		if (p[0] != r || p[1] != gg || p[2] != b || p[3] != a) {
			printf("test_platform_gfx04_frame_base: px %d = %02X%02X%02X%02X, expected %02X%02X%02X%02X\n",
				i, p[0], p[1], p[2], p[3], r, gg, b, a);
			return false;
		}
	}
	return true;
}

static void pump(FormaWindow *window, int frames) {
	/* Платформенный кадр без core-прохода: nk-очередь пуста, кадр состоит
	 * ровно из базы очистки. forma_window_render всегда рисует full-window
	 * background quad (forma_window.c:956), который закрыл бы наблюдаемую
	 * область - проба иначе не атрибутируется клиру. */
	(void)frames;
	forma_platform_frame_begin(window->platform);
	forma_platform_frame_end(window->platform);
}

static int run_probe(FormaWindow *window, unsigned char a) {
	forma_platform_test_pre_swap_hook = pre_swap_probe;
	arm(true, false);
	pump(window, 1);
	CHECK(g_captured);
	CHECK(g_w == 320 && g_h == 240);
	CHECK(buffer_is(0, 0, 0, a));

	/* Остаток: белая заливка кадра N1 (затем swap). */
	arm(true, true);
	pump(window, 1);
	CHECK(g_captured);

	/* Пустые кадры N2/N3 обязаны читаться базой, а не белым. */
	arm(true, false);
	pump(window, 1);
	CHECK(g_captured);
	CHECK(buffer_is(0, 0, 0, a));
	arm(true, false);
	pump(window, 1);
	CHECK(g_captured);
	CHECK(buffer_is(0, 0, 0, a));

	forma_platform_test_pre_swap_hook = NULL;
	return 0;
}

static int test_opaque_base(void) {
	/* Empty tree: единственный источник пикселей кадра - база очистки. */
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("gfx04 opaque"), .width = 320, .height = 240));
	CHECK(window != NULL);
	int rc = run_probe(window, 255);
	forma_window_destroy(window);
	return rc;
}

static int test_transparent_base(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("gfx04 transparent"), .width = 320, .height = 240, .transparent = forma_bool(true)));
	CHECK(window != NULL);
	SDL_Window *handle = (SDL_Window *)forma_platform_test_window_handle(window->platform);
	bool active = handle && (SDL_GetWindowFlags(handle) & SDL_WINDOW_TRANSPARENT) != 0;
	printf("test_platform_gfx04_frame_base: transparent_active=%d\n", (int)active);
	/* Фолбэк платформы (прозрачность не подтверждена) - база opaque. */
	int rc = run_probe(window, active ? 0 : 255);
	forma_window_destroy(window);
	return rc;
}

int forma_test_entry_test_platform_gfx04_frame_base(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	/* Пин масштаба до boot runtime: pixel-размер окна == логический. */
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);
	int rc = test_opaque_base();
	if (!rc) rc = test_transparent_base();
	free(g_pixels);
	if (rc) return rc;
	printf("test_platform_gfx04_frame_base: PASS\n");
	return 0;
}
