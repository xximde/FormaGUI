#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * B02: бенчмарк-харнес W01-W14. Не CTest-тест: времена осмысленны только в
 * Release-сборке (BENCH_BUILD_TYPE печатается в шапке). Служит инструментом
 * измерения до/после для фаз P01-P12 и G-оптимизаций.
 *
 * Формат вывода: "BENCH <workload> <mode> <param> <metrics...>" — по строке на
 * каждую конфигурацию, пригоден для diff между запусками.
 *
 * Счётчики аллокаций библиотеки на секцию измерения получены через shim-хуки
 * forma_test_instrumented_oom (см. forma_alloc_shim.h); вне секций счётчики
 * не пишутся, отказы не вводятся — только наблюдение.
 */

#include "forma_alloc_hooks.h"

static bool g_counting;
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
	if (g_counting && p) {
		g_allocs++;
		g_bytes += size;
	}
	return p;
}

void *forma_test_calloc(size_t nmemb, size_t size) {
	void *p = calloc(nmemb, size);
	if (g_counting && p) {
		g_allocs++;
		g_bytes += nmemb * size;
	}
	return p;
}

void *forma_test_realloc(void *ptr, size_t size) {
	void *p = realloc(ptr, size);
	if (!g_counting) return p;
	if (p && !ptr) {
		g_allocs++;
		g_bytes += size;
	} else if (p && ptr && p != ptr) {
		g_frees++;
		g_allocs++;
		g_bytes += size;
	}
	return p;
}

void forma_test_free(void *ptr) {
	if (g_counting && ptr) g_frees++;
	free(ptr);
}

/* ---------- измерение ---------- */

static double now_ms(void) {
	return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

/* p в [0,1]; массив сортируется на месте. */
static double pct(double *v, size_t n, double p) {
	qsort(v, n, sizeof(double), cmp_double);
	size_t i = (size_t)(p * (double)(n - 1) + 0.5);
	return v[i];
}

/* ---------- общая часть ---------- */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f

static FormaWindow *bench_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (int)WINDOW_W, .height = (int)WINDOW_H));
	if (window) {
		/* Vsync-по-умолчанию драйвера даёт floor ~10мс на кадр и маскирует
		 * CPU-разницу меньше порога: измеряем чистую CPU-стоимость. */
		SDL_GL_SetSwapInterval(0);
		FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
		if (font) forma_window_set_font(window, font);
	}
	return window;
}

static const FormaBoxConfig *bench_box_cfg(void) {
	static FormaBoxConfig cfg;
	static bool init;
	if (!init) {
		cfg = *forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
		init = true;
	}
	return &cfg;
}

static const FormaLabelConfig *bench_label_cfg(void) {
	static FormaLabelConfig cfg;
	static bool init;
	if (!init) {
		cfg = *forma_label_config(
			.text = forma_string("row"), .size.height = forma_size_fixed(20.0f));
		init = true;
	}
	return &cfg;
}

/* ---------- W02: широкая конструкция (P01: квадратичное добавление сиблингов) ---------- */

/* 10/100/1000/10000 сиблингов; отдельно начальная сборка и teardown.
 * Квадратичность видна по росту ns_per_child с N; allocs должны расти O(N). */
static int bench_w02(void) {
	static const size_t sizes[] = {10, 100, 1000, 10000};
	FormaWindow *window = bench_window("w02 wide construction");
	if (!window) return 1;

	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		size_t reps = n >= 10000 ? 3 : 5;
		double build[8], tdown[8];
		size_t allocs = 0, bytes = 0, frees = 0;
		for (size_t r = 0; r < reps; r++) {
			FormaWidget *root = forma_box_create(window, bench_box_cfg());
			if (!root || !forma_window_set_root(window, root)) return 2;
			double t0 = now_ms();
			allocs_begin();
			for (size_t i = 0; i < n; i++) {
				FormaWidget *child = forma_label_create(window, bench_label_cfg());
				if (!child || !forma_widget_add(root, child)) return 3;
			}
			allocs_end();
			double t1 = now_ms();
			(void)forma_window_set_root(window, NULL);
			double t2 = now_ms();
			build[r] = t1 - t0;
			tdown[r] = t2 - t1;
			allocs = g_allocs;
			bytes = g_bytes;
			frees = g_frees;
		}
		printf("BENCH w02 imperative n=%zu build_ms=%.3f ns_per_child=%.1f "
		       "allocs=%zu bytes=%zu frees=%zu teardown_ms=%.3f reps=%zu\n",
		       n, pct(build, reps, 0.5), pct(build, reps, 0.5) * 1e6 / (double)n,
		       allocs, bytes, frees, pct(tdown, reps, 0.5), reps);
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W05: насыщение measurement-кэша (P02) ---------- */

/* Один широкий вертикальный Box с N метками AUTO-высоты: дети измеряются в
 * children_begin одним batch без invalidate между ними, кэш (4096 записей)
 * переполняется на границе, дальнейшие lookup'ы сканируют всю таблицу.
 * ns_per_label выявляет скачок на N > 4096. */
static int bench_w05(void) {
	static const size_t sizes[] = {2000, 4095, 4096, 4097, 8000};
	FormaWindow *window = bench_window("w05 measurement saturation");
	if (!window) return 1;

	static FormaLabelConfig auto_cfg;
	static bool init;
	if (!init) {
		auto_cfg = *forma_label_config(.text = forma_string("row"), .size.height = forma_size_auto());
		init = true;
	}

	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		FormaWidget *root = forma_box_create(window, bench_box_cfg());
		if (!root || !forma_window_set_root(window, root)) return 2;
		for (size_t i = 0; i < n; i++) {
			FormaWidget *child = forma_label_create(window, &auto_cfg);
			if (!child || !forma_widget_add(root, child)) return 3;
		}

		double frames[128];
		const int warmup = 30, measure = 120;
		forma_measure_cache_stats.hits = 0;
		forma_measure_cache_stats.misses = 0;
		for (int f = 0; f < warmup + measure; f++) {
			double t0 = now_ms();
			forma_window_render(window);
			double t1 = now_ms();
			if (f >= warmup) frames[f - warmup] = t1 - t0;
		}
		double p50 = pct(frames, measure, 0.5);
		double p95 = pct(frames, measure, 0.95);
		printf("BENCH w05 wide-box n=%zu frame_p50_ms=%.3f frame_p95_ms=%.3f ns_per_label=%.1f "
		       "hits=%zu misses=%zu\n",
		       n, p50, p95, p50 * 1e6 / (double)n,
		       forma_measure_cache_stats.hits, forma_measure_cache_stats.misses);

		(void)forma_window_set_root(window, NULL);
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W04: FILL-solver children_begin (P03) ---------- */

/* Горизонтальный Box с N FILL-children ширины: unconstrained-вариант (без
 * min/max) после P03 решается точной формулой без бисекции; constrained
 * (минимумы/максимумы у каждого 4-го child) остаётся на бисекции —
 * контролирует, что ретен-путь не деградировал. */
static int bench_w04(void) {
	static const size_t sizes[] = {100, 1000, 10000};
	static FormaBoxConfig fill_cfg;
	static FormaLabelConfig fill_child_cfg, constrained_child_cfg;
	static bool init;
	if (!init) {
		fill_cfg = *forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
		fill_child_cfg = *forma_label_config(
			.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f));
		constrained_child_cfg = fill_child_cfg;
		/* Σmin = 0.2·n/4 < 800 доступной ширины при всех n: бисекция реально
		 * выполняется (min=2 давал бы Σmin > remaining и MIN_FLOOR). */
		constrained_child_cfg.constraints.min_width = forma_metric(0.2f);
		constrained_child_cfg.constraints.max_width = forma_metric(100000.0f);
		init = true;
	}

	FormaWindow *window = bench_window("w04 fill solver");
	if (!window) return 1;

	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		int warmup = n >= 10000 ? 10 : 30, measure = n >= 10000 ? 40 : 120;
		for (int variant = 0; variant < 2; variant++) {
			FormaWidget *root = forma_box_create(window, &fill_cfg);
			if (!root || !forma_window_set_root(window, root)) return 2;
			for (size_t i = 0; i < n; i++) {
				FormaWidget *child = forma_label_create(window,
					(variant == 1 && (i % 4) == 0) ? &constrained_child_cfg : &fill_child_cfg);
				if (!child || !forma_widget_add(root, child)) return 3;
			}

			double frames[128];
			for (int f = 0; f < warmup + measure; f++) {
				double t0 = now_ms();
				forma_window_render(window);
				double t1 = now_ms();
				if (f >= warmup) frames[f - warmup] = t1 - t0;
			}
			double p50 = pct(frames, measure, 0.5);
			printf("BENCH w04 %s n=%zu frame_p50_ms=%.3f ns_per_child=%.1f\n",
			       variant == 0 ? "unconstrained" : "constrained", n,
			       p50, p50 * 1e6 / (double)n);

			(void)forma_window_set_root(window, NULL);
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W08: recycler sync на прыжках scroll_to (P04) ---------- */

static FormaWidget *w08_create(unsigned template_id, void *userdata) {
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f)));
}

static void w08_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static unsigned w08_template_for(uint64_t index, void *userdata) {
	(void)userdata;
	return (unsigned)(index % 4u) + 1u;
}

/* Равномерная высота 1px: V ≈ 600 видимых экземпляров; каждый прыжок дальше
 * viewport пере-биндит все V. Прежний код на каждый index сканировал весь
 * instance-массив дважды — O(V × P); indexed-путь — O(P + V). */
static int bench_w08(void) {
	FormaWindow *window = bench_window("w08 recycler jump sync");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, bench_box_cfg());
	FormaWidget *recycler = forma_recycler_create(window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(1.0f),
		.template_fn = w08_template_for));
	if (!root || !recycler || !forma_window_set_root(window, root) || !forma_widget_add(root, recycler))
		return 2;
	for (unsigned t = 1; t <= 4; t++) {
		FormaRecyclerTemplate tpl = {
			.template_id = t,
			.create = w08_create,
			.bind = w08_bind,
			.userdata = window
		};
		if (!forma_recycler_add_template(recycler, &tpl)) return 3;
	}
	if (!forma_recycler_set_count(recycler, 100000)) return 4;

	forma_recycler_scroll_to(recycler, 0);
	forma_window_render(window);

	const int warmup = 5, measure = 40;
	double frames[64];
	for (int f = 0; f < warmup + measure; f++) {
		uint64_t index = (uint64_t)(1000 + f * 997) % 99000u;
		forma_recycler_scroll_to(recycler, index);
		double t0 = now_ms();
		forma_window_render(window);
		double t1 = now_ms();
		if (f >= warmup) frames[f - warmup] = t1 - t0;
	}
	double p50 = pct(frames, measure, 0.5);
	printf("BENCH w08 recycler-jump n=100000 templates=4 frame_p50_ms=%.3f ns_per_visible=%.1f\n",
	       p50, p50 * 1e6 / 600.0);

	forma_window_destroy(window);
	return 0;
}

/* ---------- общие helpers W-набора ---------- */

static double bench_frames[1024];

/* p50 длительности кадра по warmup+measure рендерам; p95 через
 * bench_frame_p95 после того же вызова. */
static double bench_frame_p50(FormaWindow *window, int warmup, int measure) {
	if (measure < 1 || measure > 1024) return -1.0;
	for (int f = 0; f < warmup + measure; f++) {
		double t0 = now_ms();
		forma_window_render(window);
		double t1 = now_ms();
		if (f >= warmup) bench_frames[f - warmup] = t1 - t0;
	}
	return pct(bench_frames, (size_t)measure, 0.5);
}

static double bench_frame_p95(size_t measure) {
	return pct(bench_frames, measure, 0.95);
}

/* windowID=0 проходит чужой-фильтр frame_begin и захватывается raw-потоком,
 * как в whitebox-тестах. */
static void bench_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void bench_push_button(float x, float y, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.x = x;
	event.button.y = y;
	event.button.down = down;
	event.button.clicks = 1;
	SDL_PushEvent(&event);
}

static void bench_push_click(float x, float y) {
	bench_push_motion(x, y);
	bench_push_button(x, y, true);
	bench_push_button(x, y, false);
}

static void bench_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void bench_drain_sdl(void) {
	SDL_Event event;
	SDL_PumpEvents();
	while (SDL_PollEvent(&event)) {}
}

/* Многоязычная (латиница/кириллица/CJK) UTF-8 строка ровно bytes байт + NUL;
 * хвост добивается однобайтовыми 'a', последовательности не рвутся. */
static void bench_fill_multilingual(char *buf, size_t bytes) {
	static const char chunk[] = "A\xC3\x9F\xD0\x96\xE6\xBC\xA2\xE5\xAD\x97"; /* 11 байт, 5 глифов */
	size_t pos = 0;
	while (pos + sizeof(chunk) - 1 <= bytes) {
		memcpy(buf + pos, chunk, sizeof(chunk) - 1);
		pos += sizeof(chunk) - 1;
	}
	while (pos < bytes) buf[pos++] = 'a';
	buf[bytes] = 0;
}

/* ---------- W01: статичная форма (P12: continuous vs event-driven) ---------- */

/* 100/1000 виджетов. Continuous — uncapped renders (стоимость кадра покоя);
 * event_idle — duty cycle forma_window_wait_event без событий (renders ~ 0);
 * event_activity — synthetic motion каждые 200ms (renders отслеживает
 * батчи ввода, не кадры). */
static int bench_w01(void) {
	static const size_t sizes[] = {100, 1000};
	FormaWindow *window = bench_window("w01 static idle");
	if (!window) return 1;

	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		FormaWidget *root = forma_box_create(window, bench_box_cfg());
		if (!root || !forma_window_set_root(window, root)) return 2;
		for (size_t i = 0; i < n; i++) {
			FormaWidget *child = forma_label_create(window, bench_label_cfg());
			if (!child || !forma_widget_add(root, child)) return 3;
		}

		double p50 = bench_frame_p50(window, 30, 300);
		printf("BENCH w01 continuous n=%zu frame_p50_ms=%.3f\n", n, p50);

		bench_drain_sdl();
		int renders = 0;
		long wait_cycles = 0;
		double start = now_ms();
		while (now_ms() - start < 1500.0) {
			if (forma_window_wait_event(window, 16)) {
				forma_window_render(window);
				renders++;
			}
			wait_cycles++;
		}
		printf("BENCH w01 event_idle n=%zu wall_ms=1500 renders=%d wait_cycles=%ld\n",
		       n, renders, wait_cycles);

		renders = 0;
		int motions = 0;
		double last_push = now_ms();
		start = now_ms();
		while (now_ms() - start < 1500.0) {
			double t = now_ms();
			if (t - last_push >= 200.0) {
				bench_push_motion(200.0f, 150.0f);
				motions++;
				last_push = t;
			}
			if (forma_window_wait_event(window, 16)) {
				forma_window_render(window);
				renders++;
			}
			wait_cycles++;
		}
		printf("BENCH w01 event_activity n=%zu wall_ms=1500 renders=%d motions=%d wait_cycles=%ld\n",
		       n, renders, motions, wait_cycles);

		(void)forma_window_set_root(window, NULL);
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W03: глубокое дерево (S06: итеративный traversal) ---------- */

/* Depth 16/64/256/1024: цепочка контейнеров фиксированного размера (Box либо
 * попеременно Box/Float) с leaf-меткой. Build/render/teardown раздельно. */
static int bench_w03(void) {
	static const size_t depths[] = {16, 64, 256, 1024};
	FormaWindow *window = bench_window("w03 deep tree");
	if (!window) return 1;

	static FormaBoxConfig box_cfg_s;
	static FormaFloatConfig float_cfg_s;
	static bool init;
	if (!init) {
		box_cfg_s = *forma_box_config(
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
		float_cfg_s = *forma_float_config(
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f));
		init = true;
	}

	for (size_t d = 0; d < sizeof(depths) / sizeof(depths[0]); d++) {
		size_t depth = depths[d];
		/* Глубины выше FORMA_TREE_MAX_DEPTH (512) не поддержаны: attach обязан
		 * отказать чисто (S06) — probe фиксирует точку отказа и живость окна. */
		if (depth > 512) {
			for (int variant = 0; variant < 2; variant++) {
				FormaWidget *root = forma_box_create(window, bench_box_cfg());
				if (!root || !forma_window_set_root(window, root)) return 2;
				FormaWidget *parent = root;
				size_t attached = 0;
				for (size_t lvl = 0; lvl < depth; lvl++) {
					bool as_float = variant == 1 && (lvl % 2) == 1;
					FormaWidget *node = as_float
						? forma_float_create(window, &float_cfg_s)
						: (FormaWidget *)forma_box_create(window, &box_cfg_s);
					if (!node) return 3;
					if (!forma_widget_add(parent, node)) break;
					if (as_float)
						forma_widget_set_position(node, forma_pos_px(1.0f), forma_pos_px(1.0f));
					parent = node;
					attached++;
				}
				printf("BENCH w03 %s depth=%zu rejected=clean attached=%zu cap=512\n",
				       variant == 0 ? "box" : "mixed", depth, attached);
				(void)forma_window_set_root(window, NULL);
			}
			continue;
		}

		for (int variant = 0; variant < 2; variant++) {
			double build[5], tdown[5];
			for (size_t r = 0; r < 5; r++) {
				FormaWidget *root = forma_box_create(window, bench_box_cfg());
				if (!root || !forma_window_set_root(window, root)) return 2;
				double t0 = now_ms();
				FormaWidget *parent = root;
				for (size_t lvl = 0; lvl < depth; lvl++) {
					bool as_float = variant == 1 && (lvl % 2) == 1;
					FormaWidget *node = as_float
						? forma_float_create(window, &float_cfg_s)
						: (FormaWidget *)forma_box_create(window, &box_cfg_s);
					if (!node || !forma_widget_add(parent, node)) return 3;
					if (as_float)
						forma_widget_set_position(node, forma_pos_px(1.0f), forma_pos_px(1.0f));
					parent = node;
				}
				FormaWidget *leaf = forma_label_create(window, bench_label_cfg());
				if (!leaf || !forma_widget_add(parent, leaf)) return 3;
				double t1 = now_ms();
				(void)forma_window_set_root(window, NULL);
				double t2 = now_ms();
				build[r] = t1 - t0;
				tdown[r] = t2 - t1;
			}

			FormaWidget *root = forma_box_create(window, bench_box_cfg());
			if (!root || !forma_window_set_root(window, root)) return 2;
			FormaWidget *parent = root;
			for (size_t lvl = 0; lvl < depth; lvl++) {
				bool as_float = variant == 1 && (lvl % 2) == 1;
				FormaWidget *node = as_float
					? forma_float_create(window, &float_cfg_s)
					: (FormaWidget *)forma_box_create(window, &box_cfg_s);
				if (!node || !forma_widget_add(parent, node)) return 3;
				if (as_float)
					forma_widget_set_position(node, forma_pos_px(1.0f), forma_pos_px(1.0f));
				parent = node;
			}
			FormaWidget *leaf = forma_label_create(window, bench_label_cfg());
			if (!leaf || !forma_widget_add(parent, leaf)) return 3;
			double p50 = bench_frame_p50(window, 10, 30);
			(void)forma_window_set_root(window, NULL);

			printf("BENCH w03 %s depth=%zu build_ms=%.3f frame_p50_ms=%.3f teardown_ms=%.3f\n",
			       variant == 0 ? "box" : "mixed", depth,
			       pct(build, 5, 0.5), p50, pct(tdown, 5, 0.5));
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W06: text layout (P06/P07: ellipsis, buffer churn) ---------- */

/* 100/1000 меток × 32/256/4096-байтные многоязычные строки ×
 * CLIP/ELLIPSIS/WRAP; затем волна изменения ширины (re-measure). */
static int bench_w06(void) {
	static const size_t sizes[] = {100, 1000};
	static const size_t byte_sizes[] = {32, 256, 4096};
	static const FormaTextOverflow overflows[] = {
		FORMA_TEXT_OVERFLOW_CLIP, FORMA_TEXT_OVERFLOW_ELLIPSIS, FORMA_TEXT_OVERFLOW_WRAP};
	static char texts[3][4097];
	static bool init;
	if (!init) {
		for (size_t b = 0; b < 3; b++) bench_fill_multilingual(texts[b], byte_sizes[b]);
		init = true;
	}

	FormaWindow *window = bench_window("w06 text layout");
	if (!window) return 1;

	static FormaWidget *labels[1000];
	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		for (size_t b = 0; b < 3; b++) {
			for (size_t ov = 0; ov < 3; ov++) {
				FormaWidget *root = forma_box_create(window, bench_box_cfg());
				if (!root || !forma_window_set_root(window, root)) return 2;
				FormaLabelConfig cfg = *forma_label_config(
					.text = forma_string(texts[b]), .size.width = forma_size_fixed(200.0f),
					.size.height = forma_size_fixed(24.0f), .overflow = overflows[ov]);
				for (size_t i = 0; i < n; i++) {
					labels[i] = forma_label_create(window, &cfg);
					if (!labels[i] || !forma_widget_add(root, labels[i])) return 3;
				}
				double p50 = bench_frame_p50(window, 3, 10);
				printf("BENCH w06 %s n=%zu bytes=%zu frame_p50_ms=%.3f ns_per_label=%.1f\n",
				       ov == 0 ? "clip" : ov == 1 ? "ellipsis" : "wrap",
				       n, byte_sizes[b], p50, p50 * 1e6 / (double)n);

				/* волна re-measure: setter на всех детях + один кадр */
				FormaLabelConfig wide = *forma_label_config(.size.width = forma_size_fixed(260.0f));
				double t0 = now_ms();
				for (size_t i = 0; i < n; i++) forma_label_set(labels[i], &wide);
				double t1 = now_ms();
				double u0 = now_ms();
				forma_window_render(window);
				double u1 = now_ms();
				printf("BENCH w06 width-change n=%zu bytes=%zu set_ms=%.3f rebuild_frame_ms=%.3f\n",
				       n, byte_sizes[b], t1 - t0, u1 - u0);
				(void)forma_window_set_root(window, NULL);
			}
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W07: input editing (P08: инкрементальная работа с текстом) ---------- */

/* 1/100 Input'ов, короткий/длинный текст: неактивные кадры, same-text
 * setter, набор TEXT_INPUT по кадру (фокус кликом по первому Input),
 * UTF-8 commit одним setter'ом. */
static int g_w07_changes;
static void bench_w07_on_change(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_w07_changes++;
}

static int bench_w07(void) {
	static const size_t sizes[] = {1, 100};
	static char longbuf[2049];
	static bool init;
	if (!init) {
		bench_fill_multilingual(longbuf, 2048);
		init = true;
	}

	FormaWindow *window = bench_window("w07 input editing");
	if (!window) return 1;

	static FormaWidget *inputs[100];
	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		size_t n = sizes[s];
		for (int len = 0; len < 2; len++) {
			const char *text = len == 0 ? "seed 123" : longbuf;
			FormaWidget *root = forma_box_create(window, bench_box_cfg());
			if (!root || !forma_window_set_root(window, root)) return 2;
			FormaInputConfig cfg = *forma_input_config(
				.text = forma_string(text), .size.width = forma_size_fixed(300.0f),
				.size.height = forma_size_fixed(24.0f), .max_length = forma_count(4096),
				.on_change = bench_w07_on_change);
			for (size_t i = 0; i < n; i++) {
				inputs[i] = forma_input_create(window, &cfg);
				if (!inputs[i] || !forma_widget_add(root, inputs[i])) return 3;
			}

			double inactive = bench_frame_p50(window, 10, 60);
			printf("BENCH w07 inactive n=%zu len=%d frame_p50_ms=%.3f\n",
			       n, len == 0 ? 8 : 2048, inactive);

			double t0 = now_ms();
			for (size_t r = 0; r < 100; r++)
				for (size_t i = 0; i < n; i++)
					forma_input_set(inputs[i], &cfg);
			double setter_us = (now_ms() - t0) * 1000.0 / (double)(100 * n);
			printf("BENCH w07 same-text-set n=%zu len=%d us_per_call=%.3f\n",
			       n, len == 0 ? 8 : 2048, setter_us);

			g_w07_changes = 0;
			if (!forma_widget_set_focus(inputs[0])) return 6;
			forma_window_render(window);

			static char ch[2] = "x";
			for (int f = 0; f < 60; f++) {
				ch[0] = (char)('a' + (f % 26));
				bench_push_text(ch);
				double u0 = now_ms();
				forma_window_render(window);
				double u1 = now_ms();
				bench_frames[f] = u1 - u0;
			}
			printf("BENCH w07 typing n=%zu len=%d frame_p50_ms=%.3f changes=%d\n",
			       n, len == 0 ? 8 : 2048, pct(bench_frames, 60, 0.5), g_w07_changes);

			(void)forma_window_set_root(window, NULL);
		}
	}

	FormaWidget *root = forma_box_create(window, bench_box_cfg());
	if (!root || !forma_window_set_root(window, root)) return 2;
	static char utf8buf[65];
	bench_fill_multilingual(utf8buf, 64);
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.text = forma_string("x"), .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(24.0f)));
	if (!input || !forma_widget_add(root, input)) return 3;
	forma_window_render(window);
	bool utf8_ok = forma_input_set(input, forma_input_config(.text = forma_string(utf8buf)));
	forma_window_render(window);
	printf("BENCH w07 utf8-commit set=%d\n", (int)utf8_ok);

	forma_window_destroy(window);
	return 0;
}

/* ---------- W09: recycler variable heights + update ops (P04/P05/R05) ---------- */

static float bench_w09_height(uint64_t index, void *userdata) {
	(void)userdata;
	if (index % 97u == 0) return 0.0f; /* нулевые высоты в фиксированных позициях */
	uint64_t x = (index + 0x9E3779B97F4A7C15ULL) * 0xC2B2AE3D27D4EB4FULL;
	x ^= x >> 29;
	return (float)(x % 25u) * 2.0f; /* 0..48 */
}

static FormaWidget *bench_w09_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f)));
}

static void bench_w09_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static int bench_w09(void) {
	FormaWindow *window = bench_window("w09 recycler variable");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, bench_box_cfg());
	FormaRecyclerConfig rcfg = *forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(24.0f),
		.height_fn = bench_w09_height);
	FormaWidget *recycler = forma_recycler_create(window, &rcfg);
	if (!root || !recycler || !forma_window_set_root(window, root) || !forma_widget_add(root, recycler))
		return 2;
	FormaRecyclerTemplate tpl = {
		.template_id = 1, .create = bench_w09_create, .bind = bench_w09_bind, .userdata = window};
	if (!forma_recycler_add_template(recycler, &tpl)) return 3;

	double t0 = now_ms();
	if (!forma_recycler_set_count(recycler, 100000)) return 4;
	double set_count_ms = now_ms() - t0;
	forma_window_render(window);
	printf("BENCH w09 set-count n=100000 ms=%.3f\n", set_count_ms);

	/* дальние прыжки (R05: точность высоких offset'ов) */
	const int warmup = 5, measure = 40;
	for (int f = 0; f < warmup + measure; f++) {
		uint64_t index = ((uint64_t)(f + 1) * 2449u) % 99500u;
		forma_recycler_scroll_to(recycler, index);
		double u0 = now_ms();
		forma_window_render(window);
		double u1 = now_ms();
		if (f >= warmup) bench_frames[f - warmup] = u1 - u0;
	}
	printf("BENCH w09 far-jump n=100000 frame_p50_ms=%.3f\n", pct(bench_frames, measure, 0.5));

	/* update-операции: префиксная перестройка O(n) — время на вызов */
	static const uint64_t op_counts[] = {1, 100, 10000};
	for (size_t c = 0; c < sizeof(op_counts) / sizeof(op_counts[0]); c++) {
		uint64_t k = op_counts[c];
		t0 = now_ms();
		forma_recycler_notify_changed(recycler, 50000, k);
		printf("BENCH w09 changed k=%llu us=%.1f\n", (unsigned long long)k, (now_ms() - t0) * 1000.0);

		t0 = now_ms();
		forma_recycler_notify_inserted(recycler, 50000, k);
		printf("BENCH w09 inserted k=%llu us=%.1f\n", (unsigned long long)k, (now_ms() - t0) * 1000.0);
		t0 = now_ms();
		forma_recycler_notify_removed(recycler, 50000, k);
		printf("BENCH w09 removed k=%llu us=%.1f\n", (unsigned long long)k, (now_ms() - t0) * 1000.0);
	}

	t0 = now_ms();
	forma_recycler_refresh(recycler);
	printf("BENCH w09 refresh us=%.1f\n", (now_ms() - t0) * 1000.0);

	/* pool-cap: константные высоты → другой размер пула инстансов */
	FormaRecyclerConfig flat = rcfg;
	flat.height_fn = NULL;
	forma_recycler_set(recycler, &flat);
	t0 = now_ms();
	forma_recycler_refresh(recycler);
	double flat_refresh_us = (now_ms() - t0) * 1000.0;
	double flat_frame = bench_frame_p50(window, 2, 20);
	forma_recycler_set(recycler, &rcfg);
	t0 = now_ms();
	forma_recycler_refresh(recycler);
	double var_refresh_us = (now_ms() - t0) * 1000.0;
	double var_frame = bench_frame_p50(window, 2, 20);
	printf("BENCH w09 pool-cap flat_refresh_us=%.1f flat_frame_ms=%.3f "
	       "var_refresh_us=%.1f var_frame_ms=%.3f\n",
	       flat_refresh_us, flat_frame, var_refresh_us, var_frame);

	forma_window_destroy(window);
	return 0;
}

/* ---------- W10: overlays + spinner (P10 interest index, P09 popup virtualization) ---------- */

/* Закрытые popups 0/10/100/1000, каждый привязан к собственной метке
 * (capture interest index на кадр); 4 открытые панели; Spinner с
 * 10/1000/100000 значениями — закрытый кадр и открытый кликом popup. */
static int bench_w10(void) {
	static const size_t closed_counts[] = {0, 10, 100, 1000};
	for (size_t c = 0; c < sizeof(closed_counts) / sizeof(closed_counts[0]); c++) {
		size_t n = closed_counts[c];
		FormaWindow *window = bench_window("w10 closed overlays");
		if (!window) return 1;
		FormaWidget *root = forma_box_create(window, bench_box_cfg());
		if (!root || !forma_window_set_root(window, root)) return 2;
		static FormaWidget *labels[1000];
		FormaLabelConfig lcfg = *forma_label_config(.text = forma_string("row"), .size.height = forma_size_fixed(20.0f));
		for (size_t i = 0; i < n; i++) {
			labels[i] = forma_label_create(window, &lcfg);
			if (!labels[i] || !forma_widget_add(root, labels[i])) return 3;
		}
		FormaPopupConfig pcfg = *forma_popup_config(.rounding = forma_rounding(4.0f));
		for (size_t i = 0; i < n; i++) {
			FormaPopup *popup = forma_popup_create(window, &pcfg);
			if (!popup) return 3;
			if (!forma_popup_set_bounds(popup, 10.0f, 10.0f, 120.0f, 80.0f) ||
			    !forma_popup_set_anchor(popup, labels[i])) return 4;
			FormaWidget *host = forma_popup_get_content(popup);
			if (!host || !forma_widget_add(host,
			    forma_label_create(window, forma_label_config(.text = forma_string("p"))))) return 3;
		}
		double p50 = bench_frame_p50(window, 20, 60);
		printf("BENCH w10 closed n=%zu frame_p50_ms=%.3f\n", n, p50);
		forma_window_destroy(window);
	}

	{
		FormaWindow *window = bench_window("w10 open panels");
		if (!window) return 1;
		FormaWidget *root = forma_box_create(window, bench_box_cfg());
		if (!root || !forma_window_set_root(window, root)) return 2;
		FormaPopupConfig pcfg = *forma_popup_config(.rounding = forma_rounding(4.0f));
		for (int i = 0; i < 4; i++) {
			FormaPopup *popup = forma_popup_create(window, &pcfg);
			if (!popup) return 3;
			if (!forma_popup_set_bounds(popup,
			    40.0f + (float)i * 30.0f, 40.0f + (float)i * 30.0f, 200.0f, 150.0f)) return 4;
			FormaWidget *host = forma_popup_get_content(popup);
			if (!host || !forma_widget_add(host,
			    forma_label_create(window, forma_label_config(.text = forma_string("panel"))))) return 3;
			if (!forma_popup_open_at(popup, 40.0f + (float)i * 30.0f, 40.0f + (float)i * 30.0f)) return 5;
		}
		double p50 = bench_frame_p50(window, 20, 60);
		printf("BENCH w10 open-panels count=4 frame_p50_ms=%.3f\n", p50);
		forma_window_destroy(window);
	}

	static const size_t value_counts[] = {10, 1000, 100000};
	for (size_t c = 0; c < sizeof(value_counts) / sizeof(value_counts[0]); c++) {
		size_t n = value_counts[c];
		FormaWindow *window = bench_window("w10 spinner");
		if (!window) return 1;
		FormaWidget *root = forma_box_create(window, bench_box_cfg());
		if (!root || !forma_window_set_root(window, root)) return 2;

		char *storage = malloc(n * 8);
		const char **items = malloc(n * sizeof(char *));
		if (!storage || !items) return 5;
		for (size_t i = 0; i < n; i++) {
			snprintf(&storage[i * 8], 8, "v%zu", i);
			items[i] = &storage[i * 8];
		}
		FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
			.values = forma_spinner_values(items, n),
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(24.0f)));
		if (!spinner || !forma_widget_add(root, spinner)) return 3;
		forma_window_render(window);

		double closed = bench_frame_p50(window, 20, 60);
		bench_push_click(30.0f, 12.0f);
		forma_window_render(window);
		double open = bench_frame_p50(window, 2, 30);
		printf("BENCH w10 spinner values=%zu closed_p50_ms=%.3f open_p50_ms=%.3f\n", n, closed, open);

		free(items);
		free(storage);
		forma_window_destroy(window);
	}
	return 0;
}

/* ---------- W11: geometry/upload пределы (G01/G02) ---------- */

/* Перекрывающиеся метки в Float: bg + 3 глифа ≈ 4 квада = 16 вершин на
 * метку; 3000/4096/6000 — ниже/на/выше 16-bit индексной границы (65536
 * вершин, G02: conversion failure). Затем кадр 6000-меточной сцены и
 * 1000 маленьких кадров (поведение буферов после большого upload, G01). */
static int bench_w11(void) {
	static const size_t counts[] = {3000, 4096, 6000};
	FormaWindow *window = bench_window("w11 geometry limits");
	if (!window) return 1;

	static const FormaFloatConfig *float_cfg;
	static const FormaLabelConfig *label_cfg;
	static bool init;
	if (!init) {
		static FormaLabelConfig label_cfg_s;
		label_cfg_s = *forma_label_config(
			.text = forma_string("row"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f),
			.background = forma_color_rgb(40, 40, 48));
		static FormaFloatConfig float_cfg_s;
		float_cfg_s = *forma_float_config(.size.width = forma_size_fill(), .size.height = forma_size_fill());
		float_cfg = &float_cfg_s;
		label_cfg = &label_cfg_s;
		init = true;
	}

	for (size_t c = 0; c < sizeof(counts) / sizeof(counts[0]); c++) {
		size_t n = counts[c];
		FormaWidget *root = forma_float_create(window, float_cfg);
		if (!root || !forma_window_set_root(window, root)) return 2;
		for (size_t i = 0; i < n; i++) {
			FormaWidget *child = forma_label_create(window, label_cfg);
			if (!child || !forma_widget_add(root, child)) return 3;
			forma_widget_set_position(child,
				forma_pos_px((float)(i % 40) * 2.0f), forma_pos_px((float)(i % 30) * 2.0f));
		}
		double p50 = bench_frame_p50(window, 5, 30);
		printf("BENCH w11 vertices~%llu n=%zu frame_p50_ms=%.3f\n",
		       (unsigned long long)(n * 16), n, p50);
		(void)forma_window_set_root(window, NULL);
	}

	{
		FormaWidget *root = forma_float_create(window, float_cfg);
		if (!root || !forma_window_set_root(window, root)) return 2;
		for (size_t i = 0; i < 6000; i++) {
			FormaWidget *child = forma_label_create(window, label_cfg);
			if (!child || !forma_widget_add(root, child)) return 3;
			forma_widget_set_position(child,
				forma_pos_px((float)(i % 40) * 2.0f), forma_pos_px((float)(i % 30) * 2.0f));
		}
		forma_window_render(window);
		(void)forma_window_set_root(window, NULL);

		FormaWidget *small = forma_box_create(window, bench_box_cfg());
		if (!small || !forma_window_set_root(window, small)) return 2;
		for (size_t i = 0; i < 10; i++) {
			FormaWidget *child = forma_label_create(window, bench_label_cfg());
			if (!child || !forma_widget_add(small, child)) return 3;
		}
		for (int f = 0; f < 1000; f++) {
			double u0 = now_ms();
			forma_window_render(window);
			double u1 = now_ms();
			bench_frames[f] = u1 - u0;
		}
		printf("BENCH w11 after-large small_frames=1000 p50_ms=%.3f p95_ms=%.3f\n",
		       pct(bench_frames, 1000, 0.5), bench_frame_p95(1000));
		(void)forma_window_set_root(window, NULL);
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W12: gaussian backdrop (G03/G04/G05) ---------- */

/* 1/4/16 перекрывающихся Box'ов с gauss backdrop на малых/больших областях;
 * sweep радиуса через физический лимит 64 (G04: за лимитом эффект
 * пропускается целиком). */
static int bench_w12(void) {
	static const size_t counts[] = {1, 4, 16};
	static const float region_sizes[][2] = {{100.0f, 100.0f}, {600.0f, 400.0f}};
	FormaWindow *window = bench_window("w12 gaussian");
	if (!window) return 1;

	for (size_t c = 0; c < sizeof(counts) / sizeof(counts[0]); c++) {
		size_t n = counts[c];
		for (size_t s = 0; s < 2; s++) {
			FormaBoxConfig box_cfg = *forma_box_config(
				.size.width = forma_size_fixed(region_sizes[s][0]),
				.size.height = forma_size_fixed(region_sizes[s][1]),
				.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(32.0f))));
			FormaWidget *root = forma_float_create(window, forma_float_config(
				.size.width = forma_size_fill(), .size.height = forma_size_fill()));
			if (!root || !forma_window_set_root(window, root)) return 2;
			for (size_t i = 0; i < n; i++) {
				FormaWidget *child = forma_box_create(window, &box_cfg);
				if (!child || !forma_widget_add(root, child)) return 3;
				forma_widget_set_position(child,
					forma_pos_px((float)i * 20.0f), forma_pos_px((float)i * 20.0f));
			}
			double p50 = bench_frame_p50(window, 10, 40);
			printf("BENCH w12 %s count=%zu radius=32.0 frame_p50_ms=%.3f ns_per_effect=%.1f\n",
			       s == 0 ? "small" : "large", n, p50, p50 * 1e6 / (double)n);
			(void)forma_window_set_root(window, NULL);
		}
	}

	/* sweep радиуса до лимита 64; выше — create обязан отказать чисто
	 * (формально crossing лимита достижим только через DPI-масштаб, который
	 * в одиночном окне не меняется в рантайме: там эффект пропускается). */
	static const float sweep[] = {2.0f, 16.0f, 32.0f, 48.0f, 64.0f};
	for (size_t ri = 0; ri < sizeof(sweep) / sizeof(sweep[0]); ri++) {
		FormaBoxConfig box_cfg = *forma_box_config(
			.size.width = forma_size_fixed(600.0f), .size.height = forma_size_fixed(400.0f),
			.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(sweep[ri]))));
		FormaWidget *root = forma_float_create(window, forma_float_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill()));
		if (!root || !forma_window_set_root(window, root)) return 2;
		for (size_t i = 0; i < 4; i++) {
			FormaWidget *child = forma_box_create(window, &box_cfg);
			if (!child || !forma_widget_add(root, child)) return 3;
			forma_widget_set_position(child,
				forma_pos_px((float)i * 20.0f), forma_pos_px((float)i * 20.0f));
		}
		double p50 = bench_frame_p50(window, 10, 40);
		printf("BENCH w12 radius-sweep radius=%.0f count=4 frame_p50_ms=%.3f\n", sweep[ri], p50);
		(void)forma_window_set_root(window, NULL);
	}

	{
		FormaBoxConfig beyond = *forma_box_config(
			.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
			.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(96.0f))));
		FormaWidget *rejected = forma_box_create(window, &beyond);
		printf("BENCH w12 beyond-limit radius=96.0 rejected_clean=%d\n", rejected == NULL);
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- W13: resource lifecycle (P11: batched fonts) ---------- */

extern void (*forma_platform_fonts_build_hook)(void);
static size_t g_w13_builds;
static void bench_w13_build_count(void) { g_w13_builds++; }

/* Sequential 12 шрифтов (12 atlas rebuild) vs forma_font_load_many (1);
 * image load/destroy ×20; смена сцен ×100. */
static int bench_w13(void) {
	FormaWindow *window = bench_window("w13 resources");
	if (!window) return 1;

	static FormaFontDesc descs[12];
	for (size_t i = 0; i < 12; i++)
		descs[i] = (FormaFontDesc){.path = "fonts/sharetech.otf", .size = 12.0f + (float)i * 2.0f};

	FormaFont *fonts[12];
	g_w13_builds = 0;
	forma_platform_fonts_build_hook = bench_w13_build_count;
	double t0 = now_ms();
	for (size_t i = 0; i < 12; i++) {
		fonts[i] = forma_font_load(window, "fonts/sharetech.otf", 12.0f + (float)i * 2.0f);
		if (!fonts[i]) return 3;
	}
	double seq_ms = now_ms() - t0;
	size_t seq_builds = g_w13_builds;
	t0 = now_ms();
	for (size_t i = 0; i < 12; i++) forma_font_destroy(fonts[i]);
	double seq_destroy_ms = now_ms() - t0;

	FormaFont *batch_fonts[12];
	g_w13_builds = 0;
	t0 = now_ms();
	bool batch_ok = forma_font_load_many(window, descs, 12, batch_fonts);
	double batch_ms = now_ms() - t0;
	size_t batch_builds = g_w13_builds;
	t0 = now_ms();
	for (size_t i = 0; i < 12; i++) forma_font_destroy(batch_fonts[i]);
	double batch_destroy_ms = now_ms() - t0;
	forma_platform_fonts_build_hook = NULL;

	printf("BENCH w13 fonts sequential_ms=%.3f builds=%zu destroy_ms=%.3f "
	       "batch_ok=%d batch_ms=%.3f builds=%zu destroy_ms=%.3f\n",
	       seq_ms, seq_builds, seq_destroy_ms, (int)batch_ok, batch_ms, batch_builds, batch_destroy_ms);

	double img_total = 0.0;
	int img_ok = 0;
	for (int i = 0; i < 20; i++) {
		double u0 = now_ms();
		FormaImage *image = forma_image_load(window, "demos/assets/studio_image.png");
		double u1 = now_ms();
		if (image) {
			img_ok++;
			forma_image_destroy(image);
		}
		img_total += u1 - u0;
	}
	printf("BENCH w13 images cycles=20 ok=%d ms_per_load_destroy=%.3f\n", img_ok, img_total / 20.0);

	/* Смена сцен через screen manager: сцены — sibling'и под постоянным
	 * root (forma_window_set_root уничтожает прежний root, manager —
	 * только detach/attach). */
	FormaWidget *root = forma_box_create(window, bench_box_cfg());
	FormaWidget *screen_a = forma_box_create(window, bench_box_cfg());
	FormaWidget *screen_b = forma_box_create(window, bench_box_cfg());
	if (!root || !screen_a || !screen_b || !forma_window_set_root(window, root) ||
	    !forma_widget_add(root, screen_a) || !forma_widget_add(root, screen_b)) return 3;
	for (size_t i = 0; i < 50; i++) {
		FormaWidget *la = forma_label_create(window, bench_label_cfg());
		FormaWidget *lb = forma_button_create(window, forma_button_config(
			.text = forma_string("b"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(20.0f)));
		if (!la || !forma_widget_add(screen_a, la)) return 3;
		if (!lb || !forma_widget_add(screen_b, lb)) return 3;
	}
	FormaScreenManager *screens = forma_screen_manager_create(window);
	if (!screens || !forma_screen_manager_register(screens, "a", screen_a) ||
	    !forma_screen_manager_register(screens, "b", screen_b)) return 5;
	forma_window_render(window);
	double swap_total = 0.0;
	for (int i = 0; i < 100; i++) {
		double u0 = now_ms();
		if (!forma_screen_manager_switch(screens, i % 2 ? "a" : "b")) {
			fprintf(stderr, "w13 dbg: switch i=%d failed\n", i);
			return 4;
		}
		forma_window_render(window);
		double u1 = now_ms();
		swap_total += u1 - u0;
	}
	printf("BENCH w13 scene-swaps count=100 ms_per_swap=%.3f\n", swap_total / 100.0);

	forma_screen_manager_destroy(screens);
	(void)forma_window_set_root(window, NULL);
	forma_window_destroy(window);
	return 0;
}

/* ---------- W14: reliability endurance ---------- */

/* 10000 циклов build/update/destroy с аллокационным балансом; разрушение
 * в колбэке (200 кликов); rebind подписок ×50000. OOM-свипы — домен
 * санитайзеров, resize/DPI требуют второго окна: печатаются как skipped. */
static int g_w14_deleted;
static void bench_w14_self_delete(FormaWidget *widget, void *userdata) {
	(void)userdata;
	forma_widget_delete(widget);
	g_w14_deleted++;
}

static void bench_w14_event_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
}

static int bench_w14(void) {
	FormaWindow *window = bench_window("w14 endurance");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, bench_box_cfg());
	if (!root || !forma_window_set_root(window, root)) return 2;

	static FormaLabelConfig update_cfg_s;
	static bool update_init;
	if (!update_init) {
		update_cfg_s = *forma_label_config(.text = forma_string("xyz"));
		update_init = true;
	}

	allocs_begin();
	double t0 = now_ms();
	for (int c = 0; c < 10000; c++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
		if (!box || !forma_widget_add(root, box)) return 3;
		for (size_t j = 0; j < 10; j++) {
			FormaWidget *label = forma_label_create(window, bench_label_cfg());
			if (!label || !forma_widget_add(box, label)) return 3;
			forma_label_set(label, &update_cfg_s);
		}
		if (!forma_widget_delete(box)) return 4;
		if (c % 500 == 499) forma_window_render(window);
	}
	double total_ms = now_ms() - t0;
	allocs_end();
	printf("BENCH w14 cycles n=10000 ms_total=%.1f us_per_cycle=%.2f "
	       "allocs=%zu bytes=%zu frees=%zu live=%zd\n",
	       total_ms, total_ms * 1000.0 / 10000.0,
	       g_allocs, g_bytes, g_frees, (ptrdiff_t)(g_allocs - g_frees));

	/* разрушение в колбэке: on_click удаляет кнопку из диспетча */
	g_w14_deleted = 0;
	for (int c = 0; c < 200; c++) {
		FormaWidget *button = forma_button_create(window, forma_button_config(
			.text = forma_string("del"), .size.width = forma_size_fixed(60.0f), .size.height = forma_size_fixed(24.0f),
			.on_click = bench_w14_self_delete));
		if (!button || !forma_widget_add(root, button)) return 3;
		forma_window_render(window);
		/* motion+DOWN одним батчем (позиция мыши ставится тем же кадром,
		 * как в test_window_wait), UP — следующим кадром; координаты —
		 * фактические bounds (Box центрирует детей). */
		float bx = button->bounds_x + button->bounds_w / 2.0f;
		float by = button->bounds_y + button->bounds_h / 2.0f;
		bench_push_motion(bx, by);
		bench_push_button(bx, by, true);
		forma_window_render(window);
		bench_push_button(bx, by, false);
		forma_window_render(window);
	}
	printf("BENCH w14 callback-delete count=200 deleted=%d\n", g_w14_deleted);

	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("sub"), .size.width = forma_size_fixed(60.0f), .size.height = forma_size_fixed(24.0f)));
	if (!button || !forma_widget_add(root, button)) return 3;
	forma_window_render(window);
	t0 = now_ms();
	for (int i = 0; i < 50000; i++) {
		FormaSubscription sub = forma_widget_on(button, FORMA_EVENT_MOUSE_MOVE, bench_w14_event_cb, NULL);
		if (!sub) return 5;
		if (!forma_widget_off(button, sub)) return 5;
	}
	printf("BENCH w14 subscription-rebind count=50000 us_per_1000=%.1f\n",
	       (now_ms() - t0) * 1000.0 / 50.0);
	printf("BENCH w14 notes oom_sweeps=skipped(sanitizer-domain) resize_dpi=skipped(single-window)\n");

	(void)forma_window_set_root(window, NULL);
	forma_window_destroy(window);
	return 0;
}

/* ---------- реестр ---------- */

typedef struct {
	const char *name;
	int (*fn)(void);
} BenchEntry;

static const BenchEntry g_benches[] = {
	{"w01", bench_w01},
	{"w02", bench_w02},
	{"w03", bench_w03},
	{"w04", bench_w04},
	{"w05", bench_w05},
	{"w06", bench_w06},
	{"w07", bench_w07},
	{"w08", bench_w08},
	{"w09", bench_w09},
	{"w10", bench_w10},
	{"w11", bench_w11},
	{"w12", bench_w12},
	{"w13", bench_w13},
	{"w14", bench_w14},
};

int main(int argc, char **argv) {
	printf("# bench_forma build=%s compiler=%s\n", BENCH_BUILD_TYPE, BENCH_COMPILER);
	printf("# %s\n", SDL_GetPlatform());

	for (size_t i = 0; i < sizeof(g_benches) / sizeof(g_benches[0]); i++) {
		if (argc > 1) {
			bool match = false;
			for (int a = 1; a < argc; a++)
				if (strcmp(argv[a], g_benches[i].name) == 0) { match = true; break; }
			if (!match) continue;
		}
		int rc = g_benches[i].fn();
		if (rc) {
			fprintf(stderr, "%s: FAIL [%d]\n", g_benches[i].name, rc);
			return rc;
		}
	}
	return 0;
}
