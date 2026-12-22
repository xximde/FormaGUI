#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/diag/forma_diag_internal.h"
#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Phase 2: стоимость диагностики в горячих путях. Ручной запуск из корня
 * репозитория в Release-сборке; в CTest не регистрируется (времена зависят
 * от машины). Сравнение с baseline Phase 1: record OFF 3.31ns, op_alloc
 * OFF 1.24ns, ERRORS filter STEP 3.26ns, ERROR write 45.32ns, FULL STEP
 * 39.03ns (gcc 16.2 -O3, uncontended).
 *
 * Секции:
 *   record OFF/ERRORS-STEP/ERRORS-ERROR/FULL-STEP - прямые forma_diag_record;
 *   op_alloc/op_begin                             - счётчик операций;
 *   guard success/violation                       - thread-affinity проверка
 *     (success: forma_runtime_is_owner_thread; violation: полный публичный
 *      отказ forma_widget_delete из worker-потока, с записью в журнал);
 *   widget mutation                               - create+add+delete (без записей);
 *   post enqueue/flush                            - постановка задачи и её
 *     исполнение на границе кадра (дельта двух render).
 *
 * usage: bench_diag_phase2 [iterations]
 * exit: 0
 */

static double ns_per_op(uint64_t iterations, Uint64 start, Uint64 end) {
	double freq = (double)SDL_GetPerformanceFrequency();
	double ns_total = ((double)end - (double)start) * 1e9 / freq;
	return ns_total / (double)iterations;
}

#define BENCH(name, iters, block) do { \
	Uint64 _s = SDL_GetPerformanceCounter(); \
	for (uint64_t _i = 0; _i < (iters); _i++) { block; } \
	Uint64 _e = SDL_GetPerformanceCounter(); \
	printf("%-42s %8.2f ns/op  (%llu iters)\n", (name), ns_per_op((iters), _s, _e), (unsigned long long)(iters)); \
} while (0)

static void no_task(FormaWindow *window, void *userdata) { (void)window; (void)userdata; }

/* Времена n последовательных кадров (мс). Flush всех задач confined в одном
 * кадре — он выделяется как max, базлайн кадра — median остальных. */
static void measure_frames(FormaWindow *window, int n, double *ns) {
	for (int i = 0; i < n; i++) {
		Uint64 s = SDL_GetPerformanceCounter();
		forma_window_render(window);
		Uint64 e = SDL_GetPerformanceCounter();
		ns[i] = ns_per_op(1, s, e);
	}
}

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

typedef struct { FormaWindow *window; uint64_t iters; double ns; } ViolationArgs;

static int SDLCALL violation_worker(void *userdata) {
	ViolationArgs *args = userdata;
	/* Полный путь публичного отказа: guard -> report -> journal ERROR.
	 * FORMA_THREAD_DIAG печатает не более 32 сообщений на процесс. */
	Uint64 s = SDL_GetPerformanceCounter();
	for (uint64_t i = 0; i < args->iters; i++) {
		(void)forma_widget_delete(NULL);
	}
	Uint64 e = SDL_GetPerformanceCounter();
	args->ns = ns_per_op(args->iters, s, e);
	return 0;
}

int main(int argc, char **argv) {
	uint64_t N = argc > 1 ? strtoull(argv[1], NULL, 10) : 3000000;
	uint64_t n_slow = 300000;

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("diag bench"), .width = 320, .height = 240
	));
	if (!window) { fprintf(stderr, "window create failed\n"); return 2; }
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) { fprintf(stderr, "font failed\n"); return 2; }
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) { fprintf(stderr, "root failed\n"); return 2; }
	forma_window_render(window);

	printf("bench_diag_phase2: N=%llu\n", (unsigned long long)N);

	/* --- record: уровни --- */
	forma_diag_set_level(FORMA_DIAG_OFF);
	BENCH("record OFF", N, forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR,
		FORMA_DIAG_CAT_TEST, FORMA_DIAG_REASON_TEST_A, 0, 1));

	forma_diag_set_level(FORMA_DIAG_ERRORS);
	BENCH("record ERRORS filter STEP", N, forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP,
		FORMA_DIAG_CAT_TEST, FORMA_DIAG_REASON_TEST_A, 0, 1));
	BENCH("record ERRORS write ERROR", n_slow, forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR,
		FORMA_DIAG_CAT_TEST, FORMA_DIAG_REASON_TEST_A, 0, 1));

	forma_diag_set_level(FORMA_DIAG_FULL);
	BENCH("record FULL write STEP", n_slow, forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP,
		FORMA_DIAG_CAT_TEST, FORMA_DIAG_REASON_TEST_A, 0, 1));

	/* --- op-счётчики --- */
	BENCH("op_alloc ERRORS", N, forma_diag_op_alloc());
	BENCH("op_begin ERRORS (ambient)", N, (void)forma_diag_op_begin());
	forma_diag_op_ctx_restore((FormaDiagOpCtx){0, 0});
	forma_diag_set_level(FORMA_DIAG_OFF);
	BENCH("op_alloc OFF", N, forma_diag_op_alloc());
	forma_diag_set_level(FORMA_DIAG_FULL);

	/* --- guard success (owner-поток, runtime активен) --- */
	BENCH("guard success is_owner_thread", N, (void)forma_runtime_is_owner_thread());

	/* --- guard violation: полный публичный отказ из worker-потока --- */
	ViolationArgs vargs = { window, 200000, 0.0 };
	SDL_Thread *vi = SDL_CreateThread(violation_worker, "diag-bench-violator", &vargs);
	if (vi) {
		int st = -1;
		SDL_WaitThread(vi, &st);
		if (st == 0) printf("%-42s %8.2f ns/op  (worker thread)\n", "guard violation forma_widget_delete", vargs.ns);
	}

	/* --- widget mutation: без записей (успешный путь) --- */
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	BENCH("widget create+add+delete ERRORS", n_slow / 10, {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(8.0f), .size.height = forma_size_fixed(8.0f)));
		if (box) {
			forma_widget_add(root, box);
			forma_widget_delete(box);
		}
	});

	/* --- post: постановка и исполнение на границе кадра ---
	 * Методика: flush всех задач происходит целиком в одном кадре (FIFO до
	 * опустошения). Два искажения убраны: (1) SDL_GL_SetSwapInterval(0) —
	 * без этого SwapWindow блокируется до DWM-композиции (~10ms), и CPU-работа
	 * flush'а прячется в бюджет present, frame-time её не показывает;
	 * (2) каждый post пушит wakeup-событие, 50000 событий попали бы в
	 * flush-кадр — они сливаются сырым SDL_PollEvent до измерения (задачи
	 * в очереди FormaGUI не тронуты: flush происходит только в render).
	 * После прогрева и постановки 50000 задач меряем 30 кадров по отдельности:
	 * flush-кадр = max, базлайн кадра = median остальных (робастно к разовым
	 * hickup'ам драйвера). */
	SDL_GL_SetSwapInterval(0);
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	BENCH("post enqueue ERRORS", 2000, forma_window_post(window, no_task, NULL));

	double frames[32];
	for (int i = 0; i < 5; i++) forma_window_render(window); /* прогрев */
	for (uint64_t i = 0; i < 50000; i++) forma_window_post(window, no_task, NULL);
	SDL_Event drained;
	while (SDL_PollEvent(&drained)) {} /* слив wakeup-событий вне измерения */
	measure_frames(window, 30, frames);
	qsort(frames, 30, sizeof(double), cmp_double);
	double flush_errors = (frames[29] - frames[14]) / 50000.0;
	printf("%-42s %8.2f ns/op  (median of 30)\n", "render baseline ERRORS", frames[14]);
	printf("%-42s %8.2f ns/op  ((max-median)/50000)\n", "post flush ERRORS", flush_errors);

	/* FULL: те же измерения с записями POST_SUBMITTED/BEGIN/END в кольцо. */
	forma_diag_set_level(FORMA_DIAG_FULL);
	BENCH("post enqueue FULL (writes submit)", 2000, forma_window_post(window, no_task, NULL));
	for (int i = 0; i < 5; i++) forma_window_render(window); /* дренаж + прогрев */
	for (uint64_t i = 0; i < 50000; i++) forma_window_post(window, no_task, NULL);
	while (SDL_PollEvent(&drained)) {} /* слив wakeup-событий вне измерения */
	measure_frames(window, 30, frames);
	qsort(frames, 30, sizeof(double), cmp_double);
	double flush_full = (frames[29] - frames[14]) / 50000.0;
	printf("%-42s %8.2f ns/op  (median of 30)\n", "render baseline FULL", frames[14]);
	printf("%-42s %8.2f ns/op  ((max-median)/50000, BEGIN/END writes)\n", "post flush FULL", flush_full);

	forma_diag_set_level(FORMA_DIAG_ERRORS);
	forma_window_destroy(window);
	SDL_Quit();
	printf("bench_diag_phase2: DONE\n");
	return 0;
}
