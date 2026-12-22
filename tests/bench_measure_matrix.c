/* MC4: матрица сценариев measure-кэша. Каждый вариант кэша собирается
 * отдельным exe (forma_add_measure_cache_bench в CMakeLists): default
 * HASH+PASS (adaptive/static), SIDECAR (slot-indexed PASS), PERSISTENT
 * (HASH + per-widget revisions).
 *
 * Сценарии (id — порядковый):
 *    0 steady_cached      begin+root-pass+per-row passes+end (главная метрика)
 *    1 cold_measure       тот же проход без cache-окна (истинная стоимость)
 *    2 per_row_lookup     повторные measure_constrained рядов в одном окне
 *    3 churn_1pct         delete+create 1% рядов за кадр
 *    4 churn_10pct        10% рядов за кадр
 *    5 churn_50pct        50% рядов за кадр (давление вытеснений)
 *    6 text_mutate        set_text 1% первых label'ов рядов (mutator-touch)
 *    7 layout_mutate      set_layout 1% рядов (mutator-touch)
 *    8 visibility_toggle  detach/attach 1% рядов (deferred commit + хуки)
 *    9 reparent           перенос ряда между контейнерами (commit + хуки)
 *   10 fifo_recycle       append нового ряда в хвост, delete головы
 *   11 wide_steady        один вертикальный Box из N label'ов (форма W05)
 *   12 deep_steady        цепочка Box depth=min(N,400) (глубина FORMA_TREE_MAX_DEPTH=512)
 *   13 mixed_steady       ряды из 5 классов widget (label/button/checkbox/
 *                         progress/slider)
 *   14 resize_sweep       measure_constrained корня по 8 ширинам (ключи ширины)
 *   15 font_invalidate    смена шрифта окна каждый кадр (глобальная
 *                         инвалидация font-событием)
 *   16 touch_storm        forma_widget_measure_cache_touch 1% рядов за кадр
 *                         (стоимость хука: глобальная эпоха vs per-widget)
 *   17 render_frames      полные forma_window_render кадры
 *
 * usage: bench_measure_matrix_<config> [N...] [--scenarios 0,1,5-9]
 * default N: 10 50 100 200 500 1000 2000 4000 8000 16000 32000 65000 100000
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

#define WARMUP_FRAMES 10
#define STEADY_FRAMES 100
#define COLD_FRAMES 10
#define CHURN_FRAMES 30
#define MUTATE_FRAMES 40
#define RESIZE_WIDTHS 8

typedef struct {
	double *values;
	size_t count;
} Samples;

static const char *const scenario_names[] = {
	"steady_cached", "cold_measure", "per_row_lookup",
	"churn_1pct", "churn_10pct", "churn_50pct",
	"text_mutate", "layout_mutate", "visibility_toggle", "reparent",
	"fifo_recycle", "wide_steady", "deep_steady", "mixed_steady",
	"resize_sweep", "font_invalidate", "touch_storm", "render_frames"
};
#define SCENARIO_COUNT (sizeof(scenario_names) / sizeof(scenario_names[0]))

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

static void sample_init(Samples *s, size_t count) {
	s->count = count;
	s->values = malloc(count * sizeof(double));
}

static void sample_free(Samples *s) {
	free(s->values);
	s->values = NULL;
}

static void print_result(const char *scenario, size_t n, Samples s, double hits, double misses) {
	double sum = 0.0;
	for (size_t i = 0; i < s.count; i++) sum += s.values[i];
	printf("scenario=%s config=" FORMA_BENCH_CONFIG_NAME " n=%zu frames=%zu "
		"p50_us=%.1f p95_us=%.1f p99_us=%.1f avg_us=%.1f hits_per_frame=%.0f "
		"misses_per_frame=%.0f hit_ratio=%.3f\n",
		scenario, n, s.count, percentile(s, 0.50), percentile(s, 0.95),
		percentile(s, 0.99), s.count ? sum / (double)s.count : 0.0, hits, misses,
		hits / (hits + misses > 0 ? hits + misses : 1.0));
}

static FormaWindow *bench_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("measure cache matrix"), .width = 800, .height = 600));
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

/* Ряд: Box + 2 label'а; labels[i] хранит первый label (цель text_mutate). */
static FormaWidget *bench_row(FormaWindow *window, FormaWidget *parent, size_t i,
	FormaWidget **label_out) {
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
	if (label_out) *label_out = l0;
	return row;
}

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget **rows;
	FormaWidget **labels;
	size_t row_count;
} Tree;

static Tree bench_tree(FormaWindow *window, size_t n) {
	Tree t = {0};
	t.window = window;
	t.rows = calloc(n, sizeof(FormaWidget *));
	t.labels = calloc(n, sizeof(FormaWidget *));
	if (!t.rows || !t.labels) { free(t.rows); free(t.labels); t.rows = NULL; return t; }
	t.root = forma_window_get_root(window);
	for (size_t i = 0; i < n; i++) {
		t.rows[i] = bench_row(window, t.root, i, &t.labels[i]);
		if (!t.rows[i]) { t.row_count = i; return t; }
	}
	t.row_count = n;
	return t;
}

static void bench_tree_destroy(Tree t) {
	if (!t.rows) { free(t.labels); return; }
	forma_tree_mutation_scope_begin(&t.window->tree);
	for (size_t i = 0; i < t.row_count; i++)
		if (t.rows[i]) forma_widget_delete(t.rows[i]);
	forma_tree_mutation_scope_end(&t.window->tree);
	free(t.rows);
	free(t.labels);
}

/* Дерево из двух контейнеров (для reparent). */
typedef struct {
	Tree base;
	FormaWidget *box_a;
	FormaWidget *box_b;
	unsigned char *in_b;
} SplitTree;

static SplitTree bench_split_tree(FormaWindow *window, size_t n) {
	SplitTree st = {0};
	st.base.window = window;
	st.base.rows = calloc(n, sizeof(FormaWidget *));
	st.base.labels = calloc(n, sizeof(FormaWidget *));
	st.in_b = calloc(n, sizeof(unsigned char));
	if (!st.base.rows || !st.base.labels || !st.in_b) {
		free(st.base.rows); free(st.base.labels); free(st.in_b);
		st.base.rows = NULL;
		return st;
	}
	st.base.root = forma_window_get_root(window);
	st.box_a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	st.box_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	if (!st.box_a || !st.box_b ||
		!forma_widget_add(st.base.root, st.box_a) ||
		!forma_widget_add(st.base.root, st.box_b)) return st;
	size_t half = n / 2;
	for (size_t i = 0; i < n; i++) {
		st.base.rows[i] = bench_row(window, i < half ? st.box_a : st.box_b, i, &st.base.labels[i]);
		st.in_b[i] = i >= half;
		if (!st.base.rows[i]) { st.base.row_count = i; return st; }
	}
	st.base.row_count = n;
	return st;
}

static void bench_split_destroy(SplitTree st) {
	if (!st.base.rows) { free(st.base.labels); free(st.in_b); return; }
	forma_tree_mutation_scope_begin(&st.base.window->tree);
	for (size_t i = 0; i < st.base.row_count; i++)
		if (st.base.rows[i]) forma_widget_delete(st.base.rows[i]);
	forma_tree_mutation_scope_end(&st.base.window->tree);
	free(st.base.rows);
	free(st.base.labels);
	free(st.in_b);
}

/* Широкий Box: N label'ов — прямые дети root. */
typedef struct {
	FormaWindow *window;
	FormaWidget **items;
	size_t count;
} FlatTree;

static FlatTree bench_flat_tree(FormaWindow *window, size_t n) {
	FlatTree t = {0};
	t.window = window;
	t.items = calloc(n, sizeof(FormaWidget *));
	if (!t.items) return t;
	FormaWidget *root = forma_window_get_root(window);
	for (size_t i = 0; i < n; i++) {
		char text[64];
		snprintf(text, sizeof(text), "wide label %zu with padding text", i);
		t.items[i] = forma_label_create(window, forma_label_config(.text = forma_string(text)));
		if (!t.items[i] || !forma_widget_add(root, t.items[i])) { t.count = i; return t; }
	}
	t.count = n;
	return t;
}

static void bench_flat_destroy(FlatTree t) {
	if (!t.items) return;
	forma_tree_mutation_scope_begin(&t.window->tree);
	for (size_t i = 0; i < t.count; i++)
		if (t.items[i]) forma_widget_delete(t.items[i]);
	forma_tree_mutation_scope_end(&t.window->tree);
	free(t.items);
}

/* Смешанные классы: row Box + один из 5 widget'ов по циклу. */
typedef struct {
	FormaWindow *window;
	FormaWidget **rows;
	size_t count;
} MixedTree;

static MixedTree bench_mixed_tree(FormaWindow *window, size_t n) {
	MixedTree t = {0};
	t.window = window;
	t.rows = calloc(n, sizeof(FormaWidget *));
	if (!t.rows) return t;
	FormaWidget *root = forma_window_get_root(window);
	for (size_t i = 0; i < n; i++) {
		char text[64];
		FormaWidget *row = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_auto(),
			.direction = FORMA_DIRECTION_HORIZONTAL));
		FormaWidget *w = NULL;
		snprintf(text, sizeof(text), "mixed %zu", i);
		switch (i % 5) {
			case 0: w = forma_label_create(window, forma_label_config(.text = forma_string(text))); break;
			case 1: w = forma_button_create(window, forma_button_config(.text = forma_string(text))); break;
			case 2: w = forma_checkbox_create(window, forma_checkbox_config(.checked = forma_bool(true))); break;
			case 3: w = forma_progress_create(window, forma_progress_config(.value = forma_float((float)(i % 100) / 100.0f))); break;
			default: w = forma_slider_create(window, forma_slider_config(.value = forma_float((float)(i % 100) / 100.0f))); break;
		}
		if (!row || !w || !forma_widget_add(root, row) || !forma_widget_add(row, w)) {
			t.count = i;
			return t;
		}
		t.rows[i] = row;
	}
	t.count = n;
	return t;
}

static void bench_mixed_destroy(MixedTree t) {
	if (!t.rows) return;
	forma_tree_mutation_scope_begin(&t.window->tree);
	for (size_t i = 0; i < t.count; i++)
		if (t.rows[i]) forma_widget_delete(t.rows[i]);
	forma_tree_mutation_scope_end(&t.window->tree);
	free(t.rows);
}

static double cache_memory_mb(void) {
	return (double)forma_measure_cache_memory_bytes() / (1024.0 * 1024.0);
}

/* ---- сценарии на rows-дереве ---- */

static void scenario_steady(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	for (size_t f = 0; f < WARMUP_FRAMES; f++) {
		forma_widget_measure_cache_begin();
		forma_widget_measure_constrained(t->root, nk, width);
		for (size_t i = 0; i < t->row_count; i++)
			forma_widget_measure_constrained(t->rows[i], nk, width);
		forma_widget_measure_cache_end();
	}
	Samples s = {0};
	sample_init(&s, STEADY_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		for (size_t i = 0; i < t->row_count; i++)
			forma_widget_measure_constrained(t->rows[i], nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("steady_cached", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_cold(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	Samples s = {0};
	sample_init(&s, COLD_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		for (size_t i = 0; i < t->row_count; i++)
			forma_widget_measure_constrained(t->rows[i], nk, width);
		s.values[f] = now_us() - t0;
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("cold_measure", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_lookup(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	forma_widget_measure_cache_begin();
	forma_widget_measure_constrained(t->root, nk, width);
	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	double t0 = now_us();
	for (int f = 0; f < 50; f++)
		for (size_t i = 0; i < t->row_count; i++)
			forma_widget_measure_constrained(t->rows[i], nk, width);
	double total_us = now_us() - t0;
	double lookups = 50.0 * (double)t->row_count;
	forma_widget_measure_cache_end();
	printf("scenario=per_row_lookup config=" FORMA_BENCH_CONFIG_NAME " n=%zu "
		"ns_per_lookup=%.1f total_us=%.1f hits=%.0f misses=%.0f\n",
		t->row_count, total_us * 1000.0 / lookups, total_us,
		(double)forma_measure_cache_stats.hits, (double)forma_measure_cache_stats.misses);
}

static void scenario_churn(Tree *t, struct nk_context *nk, double frac, const char *name) {
	float width = 800.0f;
	size_t replace = (size_t)((double)t->row_count * frac);
	if (!replace) replace = 1;
	Samples s = {0};
	sample_init(&s, CHURN_FRAMES);
	if (!s.values) return;
	double misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < replace; k++) {
			size_t slot = (f * replace + k) % t->row_count;
			forma_widget_delete(t->rows[slot]);
			t->labels[slot] = NULL;
			t->rows[slot] = bench_row(t->window, t->root, f * replace + k, &t->labels[slot]);
			if (!t->rows[slot]) t->rows[slot] = t->rows[0];
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result(name, t->row_count, s, 0.0, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_text_mutate(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	size_t mutate = t->row_count / 100 > 0 ? t->row_count / 100 : 1;
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		char text[64];
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < mutate; k++) {
			size_t slot = (f * mutate + k) % t->row_count;
			snprintf(text, sizeof(text), "row %zu mutated %zu", slot, f);
			if (t->labels[slot])
				forma_label_set(t->labels[slot], forma_label_config(.text = forma_string(text)));
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("text_mutate", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_layout_mutate(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	size_t mutate = t->row_count / 100 > 0 ? t->row_count / 100 : 1;
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < mutate; k++) {
			size_t slot = (f * mutate + k) % t->row_count;
			forma_widget_set_dimensions(t->rows[slot], (FormaDimensions){
				.width = forma_size_fill(),
				.height = (f & 1) ? forma_size_auto() : forma_size_fixed(20.0f)});
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("layout_mutate", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_visibility_toggle(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	size_t toggle = t->row_count / 100 > 0 ? t->row_count / 100 : 1;
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		bool hide = (f & 1) == 0;
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < toggle; k++) {
			size_t slot = (f * toggle + k) % t->row_count;
			if (hide) forma_widget_detach(t->rows[slot]);
			else forma_widget_attach(t->rows[slot]);
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("visibility_toggle", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_fifo_recycle(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	size_t recycle = t->row_count / 100 > 0 ? t->row_count / 100 : 1;
	Samples s = {0};
	sample_init(&s, CHURN_FRAMES);
	if (!s.values) return;
	double misses = 0.0;
	size_t head = 0;
	for (size_t f = 0; f < s.count; f++) {
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < recycle; k++) {
			forma_widget_delete(t->rows[head % t->row_count]);
			t->rows[head % t->row_count] = bench_row(t->window, t->root, head, &t->labels[head % t->row_count]);
			head++;
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("fifo_recycle", t->row_count, s, 0.0, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_resize_sweep(Tree *t, struct nk_context *nk) {
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		float width = 700.0f + 25.0f * (float)(f % RESIZE_WIDTHS);
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("resize_sweep", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_font_invalidate(FormaWindow *window, Tree *t, struct nk_context *nk,
	FormaFont *a, FormaFont *b) {
	float width = 800.0f;
	Samples s = {0};
	sample_init(&s, 20);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_window_set_font(window, (f & 1) ? a : b);
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	forma_window_set_font(window, a);
	print_result("font_invalidate", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_touch_storm(Tree *t, struct nk_context *nk) {
	float width = 800.0f;
	size_t storm = t->row_count / 100 > 0 ? t->row_count / 100 : 1;
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		for (size_t k = 0; k < storm; k++) {
			size_t slot = (f * storm + k) % t->row_count;
			forma_widget_measure_cache_touch(t->rows[slot]);
		}
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("touch_storm", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_render(Tree *t) {
	for (int f = 0; f < 3; f++) forma_window_render(t->window);
	Samples s = {0};
	sample_init(&s, 20);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		double t0 = now_us();
		forma_window_render(t->window);
		s.values[f] = now_us() - t0;
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("render_frames", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_wide_steady(FlatTree *t, struct nk_context *nk) {
	float width = 800.0f;
	FormaWidget *root = forma_window_get_root(t->window);
	for (size_t f = 0; f < WARMUP_FRAMES; f++) {
		forma_widget_measure_cache_begin();
		forma_widget_measure_constrained(root, nk, width);
		forma_widget_measure_cache_end();
	}
	Samples s = {0};
	sample_init(&s, STEADY_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("wide_steady", t->count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static void scenario_mixed_steady(MixedTree *t, struct nk_context *nk) {
	float width = 800.0f;
	FormaWidget *root = forma_window_get_root(t->window);
	for (size_t f = 0; f < WARMUP_FRAMES; f++) {
		forma_widget_measure_cache_begin();
		forma_widget_measure_constrained(root, nk, width);
		forma_widget_measure_cache_end();
	}
	Samples s = {0};
	sample_init(&s, STEADY_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("mixed_steady", t->count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

/* Глубокая цепочка Box: depth=min(n,400) (граница FORMA_TREE_MAX_DEPTH=512). */
static void scenario_deep_steady(FormaWindow *window, struct nk_context *nk, size_t n) {
	size_t depth = n < 400 ? n : 400;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *top = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	if (!top || !forma_widget_add(root, top)) return;
	FormaWidget *chain = top;
	for (size_t i = 1; i < depth; i++) {
		FormaWidget *next = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_auto(),
			.direction = FORMA_DIRECTION_VERTICAL));
		if (!next || !forma_widget_add(chain, next)) { depth = i; break; }
		chain = next;
	}
	FormaWidget *leaf = forma_label_create(window, forma_label_config(.text = forma_string("deep leaf")));
	if (leaf) forma_widget_add(chain, leaf);

	Samples s = {0};
	sample_init(&s, STEADY_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	for (size_t f = 0; f < s.count; f++) {
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(root, nk, 800.0f);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("deep_steady", depth, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);

	forma_tree_mutation_scope_begin(&window->tree);
	forma_widget_delete(top);
	forma_tree_mutation_scope_end(&window->tree);
}

static void scenario_reparent(SplitTree *st, struct nk_context *nk) {
	Tree *t = &st->base;
	float width = 800.0f;
	size_t move = t->row_count / 50 > 0 ? t->row_count / 50 : 1;
	Samples s = {0};
	sample_init(&s, MUTATE_FRAMES);
	if (!s.values) return;
	double hits = 0.0, misses = 0.0;
	size_t cursor = 0;
	bool to_b = true;
	for (size_t f = 0; f < s.count; f++) {
		forma_tree_mutation_scope_begin(&t->window->tree);
		for (size_t k = 0; k < move; k++) {
			size_t slot = cursor % t->row_count;
			cursor++;
			bool want_b = to_b;
			if (st->in_b[slot] != want_b) {
				if (forma_widget_reparent(t->rows[slot], want_b ? st->box_b : st->box_a))
					st->in_b[slot] = want_b;
			}
		}
		forma_tree_mutation_scope_end(&t->window->tree);
		if (cursor >= t->row_count) { cursor = 0; to_b = !to_b; }
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		forma_widget_measure_cache_begin();
		double t0 = now_us();
		forma_widget_measure_constrained(t->root, nk, width);
		s.values[f] = now_us() - t0;
		forma_widget_measure_cache_end();
		hits += (double)forma_measure_cache_stats.hits;
		misses += (double)forma_measure_cache_stats.misses;
	}
	print_result("reparent", t->row_count, s, hits / (double)s.count, misses / (double)s.count);
	sample_free(&s);
}

static bool scenario_selected(const unsigned char *sel, size_t id) {
	return sel[id] != 0;
}

static int run_size(FormaWindow *window, struct nk_context *nk, size_t n,
	const unsigned char *sel, FormaFont *font_a, FormaFont *font_b) {
	printf("--- N=%zu config=" FORMA_BENCH_CONFIG_NAME " cache_memory_mb=%.2f ---\n",
		n, cache_memory_mb());

	if (scenario_selected(sel, 12)) scenario_deep_steady(window, nk, n);

	if (scenario_selected(sel, 11)) {
		FlatTree ft = bench_flat_tree(window, n);
		if (ft.items && ft.count == n) scenario_wide_steady(&ft, nk);
		bench_flat_destroy(ft);
	}

	if (scenario_selected(sel, 13)) {
		MixedTree mt = bench_mixed_tree(window, n);
		if (mt.rows && mt.count == n) scenario_mixed_steady(&mt, nk);
		bench_mixed_destroy(mt);
	}

	Tree t = bench_tree(window, n);
	if (!t.rows || t.row_count != n) {
		fprintf(stderr, "bench: rows tree build failed at N=%zu\n", n);
		bench_tree_destroy(t);
		return (int)n;
	}

	if (scenario_selected(sel, 0)) scenario_steady(&t, nk);
	if (scenario_selected(sel, 1)) scenario_cold(&t, nk);
	if (scenario_selected(sel, 2)) scenario_lookup(&t, nk);
	if (scenario_selected(sel, 3)) scenario_churn(&t, nk, 0.01, "churn_1pct");
	if (scenario_selected(sel, 4)) scenario_churn(&t, nk, 0.10, "churn_10pct");
	if (scenario_selected(sel, 5)) scenario_churn(&t, nk, 0.50, "churn_50pct");
	if (scenario_selected(sel, 6)) scenario_text_mutate(&t, nk);
	if (scenario_selected(sel, 7)) scenario_layout_mutate(&t, nk);
	if (scenario_selected(sel, 8)) scenario_visibility_toggle(&t, nk);
	if (scenario_selected(sel, 10)) scenario_fifo_recycle(&t, nk);
	if (scenario_selected(sel, 14)) scenario_resize_sweep(&t, nk);
	if (scenario_selected(sel, 15)) scenario_font_invalidate(window, &t, nk, font_a, font_b);
	if (scenario_selected(sel, 16)) scenario_touch_storm(&t, nk);
	if (scenario_selected(sel, 17)) scenario_render(&t);

	bench_tree_destroy(t);

	if (scenario_selected(sel, 9)) {
		SplitTree st = bench_split_tree(window, n);
		if (st.base.rows && st.base.row_count == n) scenario_reparent(&st, nk);
		bench_split_destroy(st);
	}

	printf("cache_memory_after_n=%zu mb=%.2f\n", n, cache_memory_mb());
	return 0;
}

int main(int argc, char **argv) {
	static const size_t default_n[] = {10, 50, 100, 200, 500, 1000, 2000, 4000,
		8000, 16000, 32000, 65000, 100000};
	size_t ns[16];
	size_t n_count = 0;
	unsigned char sel[SCENARIO_COUNT];
	memset(sel, 1, sizeof(sel));
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--scenarios") == 0 && i + 1 < argc) {
			memset(sel, 0, sizeof(sel));
			const char *p = argv[++i];
			while (*p) {
				size_t id = (size_t)strtoul(p, (char **)&p, 10);
				if (id < SCENARIO_COUNT) sel[id] = 1;
				if (*p == '-') {
					size_t hi = (size_t)strtoul(p + 1, (char **)&p, 10);
					for (size_t k = id; k <= hi && k < SCENARIO_COUNT; k++) sel[k] = 1;
				}
				if (*p == ',') p++;
			}
			continue;
		}
		if (n_count < 16) ns[n_count++] = (size_t)strtoull(argv[i], NULL, 10);
	}
	if (!n_count) {
		for (size_t i = 0; i < sizeof(default_n) / sizeof(default_n[0]); i++)
			ns[n_count++] = default_n[i];
	}

	printf("matrix config=" FORMA_BENCH_CONFIG_NAME " scenarios=");
	for (size_t i = 0; i < SCENARIO_COUNT; i++)
		if (sel[i]) printf("%zu:%s ", i, scenario_names[i]);
	printf("\n");

	FormaWindow *window = bench_window();
	if (!window) {
		fprintf(stderr, "bench: window create failed\n");
		return 1;
	}
	FormaFont *font_a = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	FormaFont *font_b = forma_font_load(window, "fonts/sharetech.otf", 17.0f);
	if (!font_a || !font_b || !forma_window_set_font(window, font_a)) {
		fprintf(stderr, "bench: fonts load failed\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) {
		fprintf(stderr, "bench: frame_begin failed\n");
		forma_window_destroy(window);
		return 2;
	}

	for (size_t i = 0; i < n_count; i++) {
		int rc = run_size(window, nk, ns[i], sel, font_a, font_b);
		if (rc) {
			fprintf(stderr, "bench: N=%zu failed\n", ns[i]);
			break;
		}
	}

	forma_platform_frame_end(window->platform);
	forma_window_destroy(window);
	printf("matrix done: %s\n", FORMA_BENCH_CONFIG_NAME);
	return 0;
}
