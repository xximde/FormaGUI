#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "forma_alloc_hooks.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/*
 * B3: дополнительные измерения. Не CTest-тест: времена осмысленны только в
 * Release-сборке, запуск из корня репозитория (шрифты по относительному пути).
 *
 * 1. idle CPU: реальное потребление CPU-времени процессом (user+kernel,
 *    GetProcessTimes на Windows; clock() как fallback сводится к wall) за
 *    фиксированные 2000 мс в двух режимах: continuous render и wait_event
 *    duty cycle. Static-дерево 100 лейблов.
 * 2. steady-state кадр: счётчики shim-хуков аллокатора вокруг 100 рендеров
 *    после 30 кадров прогрева (дерево 100 лейблов). Ожидание: allocs == 0.
 * 3. Font lifecycle: forma_font_load/destroy каждый триггерит полное
 *    перестроение атласа; замер destroy одного шрифта (rebuild остальных),
 *    destroy остальных и forma_window_destroy.
 */

static double now_ms(void) {
	return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static double cpu_ms(void) {
#ifdef _WIN32
	FILETIME creation, exit, kernel, user;
	ULARGE_INTEGER k, u;
	if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0.0;
	k.LowPart = kernel.dwLowDateTime;
	k.HighPart = kernel.dwHighDateTime;
	u.LowPart = user.dwLowDateTime;
	u.HighPart = user.dwHighDateTime;
	return (double)(k.QuadPart + u.QuadPart) / 10000.0; /* 100нс -> мс */
#else
	return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
#endif
}

static int g_counting;
static size_t g_allocs, g_bytes, g_frees;

static void allocs_begin(void) {
	g_allocs = 0;
	g_bytes = 0;
	g_frees = 0;
	g_counting = true;
}

static void allocs_end(void) {
	g_counting = false;
}

void *forma_test_malloc(size_t size) {
	void *p = malloc(size);
	if (g_counting && p) { g_allocs++; g_bytes += size; }
	return p;
}

void *forma_test_calloc(size_t nmemb, size_t size) {
	void *p = calloc(nmemb, size);
	if (g_counting && p) { g_allocs++; g_bytes += nmemb * size; }
	return p;
}

void *forma_test_realloc(void *ptr, size_t size) {
	void *p = realloc(ptr, size);
	if (!g_counting) return p;
	if (p && !ptr) { g_allocs++; g_bytes += size; }
	else if (p && ptr && p != ptr) { g_frees++; g_allocs++; g_bytes += size; }
	return p;
}

void forma_test_free(void *ptr) {
	if (g_counting && ptr) g_frees++;
	free(ptr);
}

#define WINDOW_W 800
#define WINDOW_H 600
#define IDLE_WALL_MS 2000.0

static FormaWindow *bench_window(const char *title, size_t labels) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = WINDOW_W, .height = WINDOW_H));
	if (!window) return NULL;
	SDL_GL_SetSwapInterval(0);
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (font) forma_window_set_font(window, font);
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return NULL; }
	for (size_t i = 0; i < labels; i++) {
		FormaWidget *child = forma_label_create(window, forma_label_config(
			.text = forma_string("row"), .size.height = forma_size_fixed(20.0f)));
		if (!child || !forma_widget_add(root, child)) { forma_window_destroy(window); return NULL; }
	}
	return window;
}

static void bench_idle(FormaWindow *window) {
	int renders = 0;
	double wall = 0.0, cpu = 0.0;

	for (int w = 0; w < 30; w++) forma_window_render(window);

	double wall_start = now_ms(), cpu_start = cpu_ms();
	while ((wall = now_ms() - wall_start) < IDLE_WALL_MS) {
		forma_window_render(window);
		renders++;
	}
	cpu = cpu_ms() - cpu_start;
	printf("BENCH b3 idle_continuous wall_ms=%.0f cpu_ms=%.1f cpu_percent=%.1f renders=%d frame_cpu_ms=%.3f\n",
		wall, cpu, 100.0 * cpu / wall, renders, cpu / (renders ? (double)renders : 1));

	renders = 0;
	long wait_cycles = 0;
	wall_start = now_ms();
	cpu_start = cpu_ms();
	while ((wall = now_ms() - wall_start) < IDLE_WALL_MS) {
		if (forma_window_wait_event(window, 16)) {
			forma_window_render(window);
			renders++;
		}
		wait_cycles++;
	}
	cpu = cpu_ms() - cpu_start;
	printf("BENCH b3 idle_wait_event wall_ms=%.0f cpu_ms=%.1f cpu_percent=%.1f renders=%d wait_cycles=%ld\n",
		wall, cpu, 100.0 * cpu / wall, renders, wait_cycles);
}

static void bench_steady_allocs(FormaWindow *window) {
	for (int w = 0; w < 30; w++) forma_window_render(window);
	allocs_begin();
	for (int w = 0; w < 100; w++) forma_window_render(window);
	allocs_end();
	printf("BENCH b3 steady_frames n=100 allocs=%zu bytes=%zu frees=%zu live=%zd %s\n",
		g_allocs, g_bytes, g_frees, (ptrdiff_t)(g_allocs - g_frees),
		g_allocs == 0 ? "(zero)" : "(ALLOCATIONS PRESENT)");
}

static void bench_font_lifecycle(FormaWindow *window) {
	static const char *paths[] = {
		"fonts/sharetech.otf", "fonts/cascadia.ttf"
	};
	enum { FONTS = 2 };
	FormaFont *fonts[FONTS] = {0};
	for (int i = 0; i < FONTS; i++) {
		double t0 = now_ms();
		fonts[i] = forma_font_load(window, paths[i], 16.0f);
		printf("BENCH b3 font_load path=%s ms=%.1f (%s)\n",
			paths[i], now_ms() - t0, fonts[i] ? "ok" : "FAILED");
		if (!fonts[i]) return;
	}
	forma_window_render(window);

	double t0 = now_ms();
	if (!forma_font_destroy(fonts[FONTS - 1])) { fprintf(stderr, "font destroy failed\n"); return; }
	printf("BENCH b3 font_destroy_one ms=%.1f (atlas rebuild of %d)\n", now_ms() - t0, FONTS - 1);

	t0 = now_ms();
	for (int i = 0; i < FONTS - 1; i++)
		if (!forma_font_destroy(fonts[i])) { fprintf(stderr, "font destroy failed\n"); return; }
	printf("BENCH b3 font_destroy_rest ms=%.1f\n", now_ms() - t0);

	t0 = now_ms();
	forma_window_destroy(window);
	printf("BENCH b3 window_destroy ms=%.1f (atlas clear + GL context + SDL window)\n", now_ms() - t0);
}

int main(void) {
	printf("== bench_b3 (idle CPU / steady-frame allocs / font lifecycle) ==\n");

	FormaWindow *window = bench_window("b3 idle", 100);
	if (!window) { fprintf(stderr, "window failed\n"); return 1; }
	bench_idle(window);
	bench_steady_allocs(window);
	bench_font_lifecycle(window);

	SDL_Quit();
	printf("bench_b3: done\n");
	return 0;
}
