/* Этап 2 (FloatWin): замер стоимости спутников. Ручной запуск из Release-
 * каталога (в CTest не регистрируется: времена зависят от машины), из корня
 * репозитория - paths шрифтов/ассетов относительные.
 *
 * Сценарии: root + N спутников (N = 0, 1, 4, 8, 32), у каждого минимальное
 * дерево (box + кнопка). Замеры на конфигурацию:
 *   - create: время создания root+N спутников и деревьев;
 *   - active: кадр root + все спутники рендерятся (лучший из 3 повторов);
 *   - hidden: спутники скрыты (forma_window_hide), рендерится только root
 *     (лучший из 3 повторов) - стоимость «скрытых потребителей»;
 *   - RSS: рабочий set процесса после создания конфигурации.
 * Правильность не проверяется (только отсутствие отказов создания и
 * крахов); печать - таблицей в stdout. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

enum { FRAMES = 30, REPS = 3 };

static double pacing_buf[FRAMES];

static size_t rss_kb(void) {
#if defined(_WIN32)
	PROCESS_MEMORY_COUNTERS pmc;
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
		return (size_t)(pmc.WorkingSetSize / 1024);
	return 0;
#else
	struct rusage ru;
	if (getrusage(RUSAGE_SELF, &ru) == 0) return (size_t)ru.ru_maxrss;
	return 0;
#endif
}

static FormaWidget *mini_tree(FormaWindow *window) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = "S", .width = forma_size_fixed(80.0f), .height = forma_size_fixed(24.0f)));
	if (!btn || !forma_widget_add(box, btn)) return NULL;
	return box;
}

static double best_of_frames(FormaWindow **wins, int count, int frames, double *pacing) {
	double best = 1e30;
	for (int rep = 0; rep < REPS; rep++) {
		double rep_pacing[FRAMES];
		uint64_t total0 = SDL_GetPerformanceCounter();
		for (int f = 0; f < frames; f++) {
			uint64_t t0 = SDL_GetPerformanceCounter();
			for (int i = 0; i < count; i++) forma_window_render(wins[i]);
			rep_pacing[f] = (double)(SDL_GetPerformanceCounter() - t0) *
				1000.0 / (double)SDL_GetPerformanceFrequency();
		}
		double per_frame = (double)(SDL_GetPerformanceCounter() - total0) *
			1000.0 / (double)SDL_GetPerformanceFrequency() / (double)frames;
		if (per_frame < best) {
			best = per_frame;
			if (pacing) memcpy(pacing, rep_pacing, (size_t)frames * sizeof(*pacing));
		}
	}
	return best;
}

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

static void pacing_stats(const double *frames_ms, int frames, double *p50, double *p95, double *max) {
	double sorted[FRAMES];
	memcpy(sorted, frames_ms, (size_t)frames * sizeof(*sorted));
	qsort(sorted, (size_t)frames, sizeof(*sorted), cmp_double);
	*p50 = sorted[frames / 2];
	*p95 = sorted[(int)((double)frames * 0.95)];
	*max = sorted[frames - 1];
}

int main(void) {
	static const int counts[] = {0, 1, 4, 8, 32};
	static const char *fmt =
		"N=%2d  create %7.1f ms  active %7.3f ms/frame (%6.3f/window)  "
		"hidden %7.3f ms/frame  RSS %8zu KB\n";

	printf("bench_floatwin (FRAMES=%d, best-of-%d)\n", FRAMES, REPS);
	printf("%s", "N       create             active                   hidden           RSS\n");

	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = "bench-fw"));
	if (!root) return 1;
	FormaFont *font = forma_font_load(root, "fonts/text.ttf", 13.0f);
	if (!font || !forma_window_set_font(root, font)) return 1;
	(void)mini_tree(root);
	/* прогрев: bake атласа до цикла замеров */
	forma_window_render(root);
	forma_window_render(root);

	for (unsigned n = 0; n < sizeof(counts) / sizeof(counts[0]); n++) {
		int count = counts[n];
		FormaWindow *wins[33];
		wins[0] = root;
		uint64_t t0 = SDL_GetPerformanceCounter();
		for (int i = 0; i < count; i++) {
			char title[32];
			snprintf(title, sizeof(title), "bench-fw-%d", i);
			FormaWindow *sat = forma_window_create_satellite(root,
				forma_window_config(.width = 160, .height = 120, .title = title));
			if (!sat) return 1;
			if (!mini_tree(sat)) return 1;
			wins[1 + i] = sat;
		}
		double create_ms = (double)(SDL_GetPerformanceCounter() - t0) *
			1000.0 / (double)SDL_GetPerformanceFrequency();

		double active_ms = best_of_frames(wins, count + 1, FRAMES, pacing_buf);
		double p50, p95, max;
		pacing_stats(pacing_buf, FRAMES, &p50, &p95, &max);

		double hidden_ms = active_ms;
		if (count > 0) {
			for (int i = 0; i < count; i++) forma_window_hide(wins[1 + i]);
			hidden_ms = best_of_frames(wins, 1, FRAMES, NULL);
			for (int i = 0; i < count; i++) forma_window_show(wins[1 + i]);
		}

		printf(fmt, count, create_ms, active_ms,
			count > 0 ? active_ms / (double)(count + 1) : active_ms,
			hidden_ms, rss_kb());
		printf("        pacing p50 %7.3f  p95 %7.3f  max %7.3f ms\n", p50, p95, max);

		for (int i = count; i >= 1; i--) forma_window_destroy(wins[i]);
	}

	forma_window_destroy(root);
	printf("bench_floatwin: DONE\n");
	return 0;
}
