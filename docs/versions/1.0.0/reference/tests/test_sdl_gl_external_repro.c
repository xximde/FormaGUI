/* P1 §6: минимальный SDL3+OpenGL воспроизводитель БЕЗ FormaGUI.
 *
 * Бинарник не линкует ни один TU FormaGUI (только SDL3). Жизненный цикл:
 * SDL_Init(VIDEO) -> окно (OpenGL, hidden) -> GL 3.3 контекст ->
 * glClearColor/glClear -> destroy. Под LSan процесс завершается
 * ненулевым кодом (23) с Mesa-сигнатурой libGLX_mesa.so.0 (в CI #15:
 * 604B direct + 448B direct + 107072B indirect на одно окно+контекст,
 * 481 аллокация). Идентичная сигнатура здесь, где FormaGUI-кода нет, —
 * доказательство внешнего происхождения утечек, зафиксированных в
 * FormaGUI-тестах и подавленных tests/sanitizers/lsan_mesa.supp.
 *
 * Семантика (вместо прежнего WILL_FAIL, который принимал любой
 * ненулевой exit): родитель запускает себя в режиме "gl-child" через
 * fork/exec, переопределяя LSAN_OPTIONS дочернего процесса на
 * "detect_leaks=1" — подавление Mesa в ребёнке НЕ действует, поэтому
 * утечка обязана проявиться независимо от того, активен ли suppression
 * в джобе. Родитель подтверждает сигнатуру в выводе ребёнка:
 *   PASS — ребёнок прерван LSan и в отчёте есть libGLX_mesa;
 *   FAIL — ребёнок вернул 0 (Mesa перестала течь: снять suppression);
 *   FAIL — ненулевой exit без сигнатуры (отказ жизненного цикла SDL
 *          2-6 или чужая ошибка; отчёт печатается в лог).
 * Красный тест здесь — не шум, а сигнал пересмотреть suppression.
 *
 * Только Linux; регистрируется в sanitizer-сборках.
 */
/* -std=c17 (CMAKE_C_EXTENSIONS OFF) на glibc прячет POSIX-объявления:
 * без _DEFAULT_SOURCE нет fork/readlink/execv/waitpid. SDL.h приходит
 * первым и уже тянет glibc-заголовки, поэтому define — до него. */
#if !defined(_WIN32)
#define _DEFAULT_SOURCE
#endif

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef void (*repro_glClearColor_fn)(float, float, float, float);
typedef unsigned int (*repro_glClear_fn)(unsigned int);

#define REPRO_GL_COLOR_BUFFER_BIT 0x00004000u

static int gl_child(void) {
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
	printf("repro: lifecycle OK (LSan в ребёнке обязан поймать Mesa)\n");
	return 0;
}

static int read_all(const char *path, char *buf, size_t cap) {
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	size_t n = fread(buf, 1, cap - 1, f);
	fclose(f);
	buf[n] = '\0';
	return 1;
}

int main(int argc, char **argv) {
	if (argc == 2 && strcmp(argv[1], "gl-child") == 0) return gl_child();

	char exe[4096];
	ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	if (n <= 0) {
		printf("repro: FAIL readlink /proc/self/exe\n");
		return 1;
	}
	exe[n] = '\0';

	const char *out_path = "/tmp/test_sdl_gl_external_repro.out";
	FILE *out = fopen(out_path, "wb");
	if (!out) {
		printf("repro: FAIL open tmpfile\n");
		return 1;
	}

	pid_t pid = fork();
	if (pid < 0) {
		printf("repro: FAIL fork\n");
		fclose(out);
		remove(out_path);
		return 1;
	}
	if (pid == 0) {
		/* Ребёнок без suppressions: Mesa-утечка обязана проявиться
		 * независимо от LSAN_OPTIONS джобы. */
		setenv("LSAN_OPTIONS", "detect_leaks=1", 1);
		dup2(fileno(out), STDERR_FILENO);
		fclose(out);
		char *const args[] = { exe, (char *)"gl-child", NULL };
		execv(exe, args);
		_exit(127);
	}
	fclose(out);

	int status = 0;
	waitpid(pid, &status, 0);
	int child_ok = WIFEXITED(status) ? WEXITSTATUS(status) : -1;

	static char buf[65536];
	int have_report = read_all(out_path, buf, sizeof(buf));
	remove(out_path);

	if (child_ok == 0) {
		printf("repro: FAIL Mesa-утечка не воспроизвелась (exit 0) — "
			"снять tests/sanitizers/lsan_mesa.supp\n");
		return 1;
	}
	if (!have_report ||
		!strstr(buf, "LeakSanitizer: detected memory leaks") ||
		!strstr(buf, "libGLX_mesa")) {
		printf("repro: FAIL ребёнок прерван без Mesa-сигнатуры (exit=%d), вывод:\n%s",
			child_ok, have_report ? buf : "(нет вывода)");
		return 1;
	}
	printf("repro: PASS Mesa-сигнатура подтверждена (exit=%d)\n", child_ok);
	return 0;
}
