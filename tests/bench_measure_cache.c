/* B1: бенчмарк measure-кэша. Сравнивает конфигурации compile-time
 * параметров (FORMA_MEASURE_CACHE_CAPACITY / _WAYS / _ADAPTIVE) на деревьях
 * N box'ов по 2 label'а (N/2+... ≈ 3N+1 измеряемых узла).
 *
 * Фазы на каждом N:
 *   cold      — измерение корня без кэша (истинная стоимость measure);
 *   cached    — begin/measure/end кадры (p50/p95/p99 по 150 кадрам);
 *   churn     — каждый кадр заменяет 1% поддеревьев (delete+create),
 *               дол промахов на живом дереве;
 *   lookup    — микробенчмарк повторного измерения внутри одного кадра
 *               (все попадания), ns на lookup.
 *
 * usage: bench_measure_cache_<config> [N...]
 * default N: 100 1000 4000 8000 16000 32000
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#ifndef FORMA_BENCH_CONFIG_NAME
#define FORMA_BENCH_CONFIG_NAME "unnamed"
#endif

#define WARMUP_FRAMES 20
#define MEASURED_FRAMES 150
#define CHURN_FRAMES 40
#define LOOKUP_PASSES 50

typedef struct {
	double *values;
	size_t count;
} Samples;

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

static double percentile(Samples s, double p) {
	if (!s.count) return 0.0;
	double *sorted = malloc(s.count * sizeof(double));
	if (!sorted) return 0.0;
	memcpy(sorted, s.values, s.count * sizeof(double));
	qsort(sorted, s.count, sizeof(double), cmp_double);
	double idx = p * (double)(s.count - 1);
	size_t lo = (size_t)idx;
	size_t hi = lo + 1 < s.count ? lo + 1 : lo;
	double frac = idx - (double)lo;
	double v = sorted[lo] + (sorted[hi] - sorted[lo]) * frac;
	free(sorted);
	return v;
}

static double now_us(void) {
	return (double)SDL_GetPerformanceCounter() * 1000000.0 / (double)SDL_GetPerformanceFrequency();
}

static FormaWindow *bench_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("measure cache bench"), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Поддерево для одного "ряда": Box + 2 label'а. Родителя возвращает add_row. */
static FormaWidget *bench_row(FormaWindow *window, FormaWidget *parent, size_t i) {
	char text[64];
	FormaWidget *row = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.spacing = forma_spacing(0.0f)));
	snprintf(text, sizeof(text), "row %zu alpha", i);
	FormaWidget *l0 = forma_label_create(window, forma_label_config(.text = forma_string(text)));
	snprintf(text, sizeof(text), "row %zu beta with more text", i);
	FormaWidget *l1 = forma_label_create(window, forma_label_config(.text = forma_string(text)));
	if (!row || !l0 || !l1 || !forma_widget_add(parent, row) ||
		!forma_widget_add(row, l0) || !forma_widget_add(row, l1)) return NULL;
	return row;
}

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget **rows;
	size_t row_count;
} Tree;

static Tree bench_tree(FormaWindow *window, size_t n) {
	Tree t = {0};
	t.window = window;
	t.rows = calloc(n, sizeof(FormaWidget *));
	if (!t.rows) return t;
	t.root = forma_window_get_root(window);
	for (size_t i = 0; i < n; i++) {
		t.rows[i] = bench_row(window, t.root, i);
		if (!t.rows[i]) { t.row_count = i; return t; }
	}
	t.row_count = n;
	return t;
}

static void bench_tree_destroy(Tree t) {
	/* Дети root'а: delete корневых rows каскадно уничтожает поддеревья. */
	forma_tree_mutation_scope_begin(&t.window->tree);
	for (size_t i = 0; i < t.row_count; i++)
		if (t.rows[i]) forma_widget_delete(t.rows[i]);
	forma_tree_mutation_scope_end(&t.window->tree);
	free(t.rows);
}

/* Один измеряемый проход: measure_constrained корня. */
static void bench_pass(FormaWidget *root, struct nk_context *nk, float width) {
	forma_widget_measure_constrained(root, nk, width);
}

static void bench_config_print(void) {
	printf("config=%s cache_memory_bytes=%zu\n",
		FORMA_BENCH_CONFIG_NAME,
		forma_measure_cache_memory_bytes());
}

static int bench_size(FormaWindow *window, struct nk_context *nk, size_t n) {
	printf("--- N=%zu (measurable ~%zu) ---\n", n, 3 * n + 1);
	Tree t = bench_tree(window, n);
	if (!t.rows || t.row_count != n) {
		fprintf(stderr, "bench: tree build failed at N=%zu\n", n);
		bench_tree_destroy(t);
		return (int)n;
	}
	float width = 800.0f;

	/* cold: кэш не активен, чистая стоимость измерений. */
	Samples cold = {0};
	cold.count = 30;
	cold.values = malloc(cold.count * sizeof(double));
	for (size_t f = 0; f < cold.count; f++) {
		double t0 = now_us();
		bench_pass(t.root, nk, width);
		cold.values[f] = now_us() - t0;
	}
	printf("phase=cold n=%zu frames=%zu p50_us=%.1f p95_us=%.1f max_us=%.1f\n",
		n, cold.count, percentile(cold, 0.50), percentile(cold, 0.95),
		cold.values[cold.count - 1]);

	/* cached: кадр = traversal-проход (measure root) + solver-модель
	 * (measure каждого row по отдельности). Row-ключи уже лежат в кэше
	 * после root-прохода; при нехватке ёмкости часть вытеснена — доля
	 * попаданий показывает выживаемость записей. */
	for (size_t f = 0; f < WARMUP_FRAMES; f++) {
		forma_widget_measure_cache_begin();
		bench_pass(t.root, nk, width);
		for (size_t i = 0; i < t.row_count; i++)
			forma_widget_measure_constrained(t.rows[i], nk, width);
		forma_widget_measure_cache_end();
	}
	Samples cached = {0};
	cached.count = MEASURED_FRAMES;
	cached.values = malloc(cached.count * sizeof(double));
	double hits_avg = 0.0, misses_avg = 0.0;
	for (size_t f = 0; f < MEASURED_FRAMES; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		bench_pass(t.root, nk, width);
		for (size_t i = 0; i < t.row_count; i++)
			forma_widget_measure_constrained(t.rows[i], nk, width);
		cached.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits_avg += (double)forma_measure_cache_stats.hits;
		misses_avg += (double)forma_measure_cache_stats.misses;
	}
	hits_avg /= (double)MEASURED_FRAMES;
	misses_avg /= (double)MEASURED_FRAMES;
	printf("phase=cached n=%zu frames=%u p50_us=%.1f p95_us=%.1f p99_us=%.1f hits=%.0f misses=%.0f hit_ratio=%.2f\n",
		n, MEASURED_FRAMES, percentile(cached, 0.50), percentile(cached, 0.95),
		percentile(cached, 0.99), hits_avg, misses_avg,
		hits_avg / (hits_avg + misses_avg > 0 ? hits_avg + misses_avg : 1.0));

	/* churn: каждый кадр заменяет 1% рядов (new pointers => дол промахов). */
	size_t replace_per_frame = n / 100 > 0 ? n / 100 : 1;
	Samples churn = {0};
	churn.count = CHURN_FRAMES;
	churn.values = malloc(churn.count * sizeof(double));
	double churn_misses_avg = 0.0;
	for (size_t f = 0; f < CHURN_FRAMES; f++) {
		forma_tree_mutation_scope_begin(&t.window->tree);
		for (size_t k = 0; k < replace_per_frame; k++) {
			size_t slot = (f * replace_per_frame + k) % n;
			forma_widget_delete(t.rows[slot]);
			t.rows[slot] = bench_row(window, t.root, f * replace_per_frame + k);
			if (!t.rows[slot]) t.rows[slot] = t.rows[0];
		}
		forma_tree_mutation_scope_end(&t.window->tree);
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		bench_pass(t.root, nk, width);
		churn.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		churn_misses_avg += (double)forma_measure_cache_stats.misses;
	}
	churn_misses_avg /= (double)CHURN_FRAMES;
	printf("phase=churn n=%zu frames=%u p50_us=%.1f p95_us=%.1f misses=%.0f replaced/frame=%zu\n",
		n, CHURN_FRAMES, percentile(churn, 0.50), percentile(churn, 0.95),
		churn_misses_avg, replace_per_frame);

	/* lookup: 50 повторных измерений каждого row по отдельности в одном
	 * cache-window — чистая стоимость поиска по кэшу (row-записи уже в
	 * кэше, рекурсии нет). */
	forma_widget_measure_cache_begin();
	bench_pass(t.root, nk, width); /* прогрев всех ключей этого окна */
	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	double t0 = now_us();
	for (size_t f = 0; f < LOOKUP_PASSES; f++)
		for (size_t i = 0; i < t.row_count; i++)
			forma_widget_measure_constrained(t.rows[i], nk, width);
	double total_us = now_us() - t0;
	double lookups = (double)LOOKUP_PASSES * (double)t.row_count;
	forma_widget_measure_cache_end();
	printf("phase=lookup n=%zu ns_per_lookup=%.1f total_us=%.1f hits=%.0f misses=%.0f\n",
		n, total_us * 1000.0 / lookups, total_us,
		(double)forma_measure_cache_stats.hits, (double)forma_measure_cache_stats.misses);

	/* render: реальные кадры forma_window_render — трафик повторных
	 * измерений такого, как его создаёт traversal+солвер. */
	for (int f = 0; f < 3; f++) forma_window_render(window); /* прогрев */
	Samples render = {0};
	render.count = 20;
	render.values = malloc(render.count * sizeof(double));
	double render_hits = 0.0, render_misses = 0.0;
	for (int f = 0; f < 20; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		double rt0 = now_us();
		forma_window_render(window);
		render.values[f] = now_us() - rt0;
		render_hits += (double)forma_measure_cache_stats.hits;
		render_misses += (double)forma_measure_cache_stats.misses;
	}
	printf("phase=render n=%zu frames=%zu p50_us=%.1f p95_us=%.1f hits=%.0f misses=%.0f\n",
		n, render.count, percentile(render, 0.50), percentile(render, 0.95),
		render_hits / 20.0, render_misses / 20.0);
	free(render.values);

	free(cold.values);
	free(cached.values);
	free(churn.values);
	bench_tree_destroy(t);
	return 0;
}

int main(int argc, char **argv) {
	static const size_t default_n[] = {100, 1000, 4000, 8000, 16000, 32000};
	size_t ns[16];
	size_t n_count = 0;
	for (int i = 1; i < argc && n_count < 16; i++)
		ns[n_count++] = (size_t)strtoull(argv[i], NULL, 10);
	if (!n_count) {
		for (size_t i = 0; i < sizeof(default_n) / sizeof(default_n[0]); i++)
			ns[n_count++] = default_n[i];
	}

	bench_config_print();
	FormaWindow *window = bench_window();
	if (!window) {
		fprintf(stderr, "bench: window create failed\n");
		return 1;
	}
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) {
		fprintf(stderr, "bench: frame_begin failed\n");
		forma_window_destroy(window);
		return 2;
	}

	for (size_t i = 0; i < n_count; i++) {
		int rc = bench_size(window, nk, ns[i]);
		if (rc) {
			fprintf(stderr, "bench: N=%zu failed\n", ns[i]);
			break;
		}
	}

	forma_platform_frame_end(window->platform);
	printf("cache_memory_after_all_phases_bytes=%zu\n",
		forma_measure_cache_memory_bytes());
	forma_window_destroy(window);
	printf("bench done: %s\n", FORMA_BENCH_CONFIG_NAME);
	return 0;
}
