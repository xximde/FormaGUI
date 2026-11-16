/* P1 §6: минимальный SDL3+OpenGL воспроизводитель БЕЗ FormaGUI.
 *
 * Бинарник не линкует ни один TU FormaGUI (только SDL3). Жизненный цикл
 * повторяет пользовательский сценарий GUI-тестов: SDL_Init(VIDEO) ->
 * окно (OpenGL, hidden) -> GL 3.3 контекст -> glClearColor/glClear ->
 * destroy. Под LSan процесс обязан завершиться ненулевым кодом (23) с
 * Mesa-сигнатурой libGLX_mesa.so.0 (в CI #15: 604B direct + 448B direct +
 * 107072B indirect на одно окно+контекст, 481 аллокация). Идентичная
 * сигнатура здесь, где FormaGUI-кода нет, — доказательство внешнего
 * происхождения утечек, зафиксированных в FormaGUI-тестах.
 *
 * ctest-семантика: тест зарегистрирован с WILL_FAIL — «зелёный» ровно
 * пока утечка воспроизводится (ненулевой exit). Если Mesa/SDL перестанут
 * течь, процесс вернёт 0, тест начнёт падать и напомнит снять WILL_FAIL
 * и пересмотреть suppression-решение. Коды 2-5 — отказ жизненного цикла
 * SDL (тоже ненулевой exit для WILL_FAIL, но виден в логе и отличается
 * по печати "repro: FAIL"). Сравнение сигнатур — по CI-логу: stdout
 * здесь печатает этапы, stderr — LSan-отчёт.
 */

#include <SDL3/SDL.h>
#include <stdio.h>

typedef void (*repro_glClearColor_fn)(float, float, float, float);
typedef unsigned int (*repro_glClear_fn)(unsigned int);

#define REPRO_GL_COLOR_BUFFER_BIT 0x00004000u

int main(void) {
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		printf("repro: FAIL SDL_Init: %s\n", SDL_GetError());
		return 2;
	}
	printf("repro: SDL_Init OK\n");

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);

	SDL_Window *window = SDL_CreateWindow("sdl-gl-external-repro", 320, 240,
		SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
	if (!window) {
		printf("repro: FAIL SDL_CreateWindow: %s\n", SDL_GetError());
		SDL_Quit();
		return 3;
	}
	printf("repro: window OK\n");

	SDL_GLContext ctx = SDL_GL_CreateContext(window);
	if (!ctx) {
		printf("repro: FAIL SDL_GL_CreateContext: %s\n", SDL_GetError());
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 4;
	}
	printf("repro: GL context OK\n");

	if (!SDL_GL_MakeCurrent(window, ctx)) {
		printf("repro: FAIL SDL_GL_MakeCurrent: %s\n", SDL_GetError());
		SDL_GL_DestroyContext(ctx);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 5;
	}

	repro_glClearColor_fn gl_clear_color =
		(repro_glClearColor_fn)SDL_GL_GetProcAddress("glClearColor");
	repro_glClear_fn gl_clear =
		(repro_glClear_fn)SDL_GL_GetProcAddress("glClear");
	if (gl_clear_color && gl_clear) {
		gl_clear_color(0.2f, 0.3f, 0.4f, 1.0f);
		gl_clear(REPRO_GL_COLOR_BUFFER_BIT);
		printf("repro: glClear OK\n");
	} else {
		printf("repro: FAIL gl proc-address\n");
		SDL_GL_DestroyContext(ctx);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 6;
	}

	SDL_GL_DestroyContext(ctx);
	SDL_DestroyWindow(window);
	SDL_Quit();
	printf("repro: lifecycle OK (awaiting LSan external-leak exit)\n");
	return 0;
}
