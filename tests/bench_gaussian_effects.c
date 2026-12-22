/* B2: end-to-end бенчмарк Gaussian backdrop-эффектов через публичный API.
 * K панелей с FORMA_EFFECT_GAUSS_BACKDROP (радиус 24) на корневом Box;
 * vsync выключен, замер чистого CPU-времени forma_window_render и
 * полного кадра с glFinish (GPU включительно). Запускается до и после
 * оптимизаций рендерера эффектов; времена зависят от машины.
 *
 * usage: bench_gaussian_effects [K...]  default: 1 4 8 16 32
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>

#define WARMUP_FRAMES 20
#define MEASURED_FRAMES 100

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

static double percentile(double *values, size_t count, double p) {
	if (!count) return 0.0;
	double *sorted = malloc(count * sizeof(double));
	if (!sorted) return 0.0;
	memcpy(sorted, values, count * sizeof(double));
	qsort(sorted, count, sizeof(double), cmp_double);
	double idx = p * (double)(count - 1);
	size_t lo = (size_t)idx;
	size_t hi = lo + 1 < count ? lo + 1 : lo;
	double v = sorted[lo] + (sorted[hi] - sorted[lo]) * (idx - (double)lo);
	free(sorted);
	return v;
}

static double now_us(void) {
	return (double)SDL_GetPerformanceCounter() * 1000000.0 / (double)SDL_GetPerformanceFrequency();
}

static const int PANEL = 110;
static const float BLUR_RADIUS = 24.0f;

static FormaWidget *make_panel(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed((float)PANEL),
		.size.height = forma_size_fixed((float)PANEL),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(BLUR_RADIUS)))));
}

static int bench_count(size_t k) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("gaussian effects bench"), .width = 800, .height = 600));
	if (!window) { fprintf(stderr, "window failed\n"); return 1; }
	SDL_GL_SetSwapInterval(0); /* без вертикальной синхронизации - чистое CPU-время */
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 14.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return 2;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.spacing = forma_spacing(6.0f)));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 3;
	}
	/* Сетка панелей: до 6 панелей в строке, каждая панель - fixed Box с
	 * backdrop-эффектом. Порядок draw-команд: панель, затем её контент. */
	size_t per_row = 6;
	for (size_t i = 0; i < k; i += per_row) {
		size_t count = k - i < per_row ? k - i : per_row;
		FormaWidget *row = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed((float)PANEL),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.spacing = forma_spacing(6.0f)));
		if (!row || !forma_widget_add(root, row)) { forma_window_destroy(window); return 4; }
		for (size_t j = 0; j < count; j++) {
			FormaWidget *panel = make_panel(window);
			if (!panel || !forma_widget_add(row, panel)) { forma_window_destroy(window); return 5; }
		}
	}

	for (int f = 0; f < WARMUP_FRAMES; f++) forma_window_render(window);

	double *cpu = malloc(MEASURED_FRAMES * sizeof(double));
	double *gpu = malloc(MEASURED_FRAMES * sizeof(double));
	if (!cpu || !gpu) { free(cpu); free(gpu); forma_window_destroy(window); return 6; }
	for (int f = 0; f < MEASURED_FRAMES; f++) {
		double t0 = now_us();
		forma_window_render(window);
		double t1 = now_us();
		glFinish();
		double t2 = now_us();
		cpu[f] = t1 - t0;
		gpu[f] = t2 - t0;
	}
	qsort(cpu, MEASURED_FRAMES, sizeof(double), cmp_double);
	qsort(gpu, MEASURED_FRAMES, sizeof(double), cmp_double);
	printf("effects=%2zu cpu_p50=%8.1f cpu_p95=%8.1f us | frame_glfinish_p50=%8.1f us\n",
		k,
		percentile(cpu, MEASURED_FRAMES, 0.50),
		percentile(cpu, MEASURED_FRAMES, 0.95),
		percentile(gpu, MEASURED_FRAMES, 0.50));
	free(cpu);
	free(gpu);
	forma_window_destroy(window);
	return 0;
}

int main(int argc, char **argv) {
	static const size_t default_k[] = {1, 4, 8, 16, 32};
	size_t ks[16];
	size_t count = 0;
	for (int i = 1; i < argc && count < 16; i++)
		ks[count++] = (size_t)strtoull(argv[i], NULL, 10);
	if (!count)
		for (size_t i = 0; i < sizeof(default_k) / sizeof(default_k[0]); i++)
			ks[count++] = default_k[i];

	/* Фон под эффектами: один прогон заполняет бэкбуфер узором через
	 * обычные draw-команды; backdrop-размытие читает бэкбуфер, поэтому
	 * первый кадр создаёт content под панелями. */
	printf("== bench_gaussian_effects (radius=%.0f, panel=%d, frames=%d, vsync off) ==\n",
		BLUR_RADIUS, PANEL, MEASURED_FRAMES);
	for (size_t i = 0; i < count; i++) {
		int rc = bench_count(ks[i]);
		if (rc) {
			fprintf(stderr, "bench: K=%zu failed (%d)\n", ks[i], rc);
			return rc;
		}
	}
	printf("bench_gaussian_effects: done\n");
	return 0;
}
