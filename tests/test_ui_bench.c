#include <stdio.h>
#include <time.h>

#include <forma/forma.h>

/*
 * Измерение стоимости декларативной материализации forma_ui_build против
 * эквивалентного императивного построения тем же публичным API.
 *
 * Форма дерева: корневой вертикальный Box (fill/fill) с N прямыми
 * label-children высотой 20 px; N = 10, 100, 1000. Отдельно — цепочка
 * из 64 Box (глубина FORMA_UI_MAX_DEPTH).
 *
 * Каждая итерация измерения заменяет корень окна целиком: декларативно —
 * forma_ui_build (замена и уничтожение старого дерева внутри set_root),
 * императивно — forma_box_create + forma_window_set_root + цикл
 * forma_label_create/forma_widget_add. Обе стороны включают одинаковый
 * teardown предыдущего дерева, конфигурации идентичны.
 *
 * clock(): повторения подобраны так, чтобы окно измерения было >= 100 мс
 * (гранулярность clock() на Windows ~1 мс). Печатается лучшее из 3 повторов.
 * Тест завершается 0 при прохождении контрольной сборки; числа — для отчёта.
 */

static double ms_since(clock_t start) {
	return (double)(clock() - start) * 1000.0 / (double)CLOCKS_PER_SEC;
}

#define BENCH_MAX 1000

static FormaBoxConfig bench_root_cfg;         /* императивная сторона */
static FormaUIBoxNode bench_root_desc;        /* декларативная сторона */
static FormaLabelConfig bench_label_cfg;
static FormaUILabelNode bench_label_desc;
static FormaUINode bench_nodes[BENCH_MAX];
static const FormaUINode *bench_items[BENCH_MAX];

static FormaBoxConfig bench_deep_cfg;
static FormaUIBoxNode bench_deep_descs[64];
static FormaUINode bench_deep_nodes[64];
static const FormaUINode *bench_deep_items[64][1];
static FormaUIChildren bench_deep_children[64];

static void bench_descriptors_init(void) {
	bench_root_cfg = *forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
	bench_root_desc = (FormaUIBoxNode){
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)};
	bench_label_cfg = *forma_label_config(
		.text = forma_string("row"), .size.height = forma_size_fixed(20.0f));
	bench_label_desc = (FormaUILabelNode){
		.text = forma_string("row"), .size.height = forma_size_fixed(20.0f)};
	for (size_t i = 0; i < BENCH_MAX; i++) {
		bench_nodes[i].kind = FORMA_UI_LABEL;
		bench_nodes[i].label = &bench_label_desc;
		bench_items[i] = &bench_nodes[i];
	}

	bench_deep_cfg = *forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
	for (size_t i = 0; i < 64; i++) {
		bench_deep_descs[i] = (FormaUIBoxNode){
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)};
		bench_deep_nodes[i].kind = FORMA_UI_BOX;
		bench_deep_nodes[i].box = &bench_deep_descs[i];
		if (i < 63) {
			bench_deep_items[i][0] = &bench_deep_nodes[i + 1];
			bench_deep_children[i].items = bench_deep_items[i];
			bench_deep_children[i].count = 1;
			bench_deep_descs[i].children = &bench_deep_children[i];
		}
	}
}

/* Декларативная материализация N label под корнем Box; replaces root. */
static FormaWidget *bench_build_declarative(FormaWindow *window, size_t n) {
	/* дети лежат в дескрипторе корня; count меняется между замерами */
	bench_root_desc.children = &(const FormaUIChildren){.items = bench_items, .count = n};
	const FormaUINode node = {.kind = FORMA_UI_BOX, .box = &bench_root_desc};
	FormaUIResult result = forma_ui_build(window, &node);
	return forma_ui_ok(result) ? result.root : NULL;
}

/* Императивное построение того же дерева; replaces root. */
static FormaWidget *bench_build_imperative(FormaWindow *window, size_t n) {
	FormaWidget *root = forma_box_create(window, &bench_root_cfg);
	if (!root || !forma_window_set_root(window, root)) return NULL;
	for (size_t i = 0; i < n; i++) {
		FormaWidget *label = forma_label_create(window, &bench_label_cfg);
		if (!label || !forma_widget_add(root, label)) return NULL;
	}
	return root;
}

static FormaWidget *bench_build_deep_imperative(FormaWindow *window) {
	FormaWidget *parent = NULL;
	for (int i = 0; i < 64; i++) {
		FormaWidget *box = forma_box_create(window, &bench_deep_cfg);
		if (!box) return NULL;
		if (i == 0) {
			if (!forma_window_set_root(window, box)) return NULL;
		} else {
			if (!forma_widget_add(parent, box)) return NULL;
		}
		parent = box;
	}
	return parent;
}

/* Лучший из repeats замеров: reps сборок на замер, результат в us за сборку. */
static double bench_time_us(FormaWidget *(*build)(FormaWindow *, size_t), FormaWindow *window,
	size_t n, int repeats, int reps) {
	if (!build(window, n)) return -1.0; /* прогрев */
	double best_ms = -1.0;
	for (int r = 0; r < repeats; r++) {
		clock_t start = clock();
		for (int i = 0; i < reps; i++) {
			if (!build(window, n)) return -1.0;
		}
		double elapsed = ms_since(start);
		if (best_ms < 0.0 || elapsed < best_ms) best_ms = elapsed;
	}
	return best_ms * 1000.0 / (double)reps;
}

static double bench_deep_time_us(FormaWidget *(*build)(FormaWindow *), FormaWindow *window,
	int repeats, int reps) {
	if (!build(window)) return -1.0;
	double best_ms = -1.0;
	for (int r = 0; r < repeats; r++) {
		clock_t start = clock();
		for (int i = 0; i < reps; i++) {
			if (!build(window)) return -1.0;
		}
		double elapsed = ms_since(start);
		if (best_ms < 0.0 || elapsed < best_ms) best_ms = elapsed;
	}
	return best_ms * 1000.0 / (double)reps;
}

static FormaWidget *bench_deep_declarative(FormaWindow *window) {
	FormaUIResult result = forma_ui_build(window, &bench_deep_nodes[0]);
	return forma_ui_ok(result) ? result.root : NULL;
}

static void bench_report(const char *label, double decl_us, double impl_us) {
	double overhead = impl_us > 0.0 ? (decl_us - impl_us) * 100.0 / impl_us : 0.0;
	printf("%-9s declarative=%8.2f us  imperative=%8.2f us  overhead=%+6.1f%%\n",
		label, decl_us, impl_us, overhead);
}

int forma_test_entry_test_ui_bench(int argc, char **argv) {
    (void)argc; (void)argv;
	bench_descriptors_init();

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("ui bench"), .width = 800, .height = 600));
	if (!window) {
		fprintf(stderr, "bench: create window\n");
		return 10;
	}
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		fprintf(stderr, "bench: font\n");
		forma_window_destroy(window);
		return 11;
	}

	static const size_t sizes[] = {10, 100, 1000};
	static const int reps[] = {20000, 4000, 400};
	int failed = 0;

	for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
		double decl_us = bench_time_us(bench_build_declarative, window, sizes[s], 3, reps[s]);
		double impl_us = bench_time_us(bench_build_imperative, window, sizes[s], 3, reps[s]);
		if (decl_us < 0.0 || impl_us < 0.0) {
			fprintf(stderr, "bench: сборка n=%zu не удалась\n", sizes[s]);
			failed = 1;
			continue;
		}
		char label[16];
		snprintf(label, sizeof label, "n=%zu", sizes[s]);
		bench_report(label, decl_us, impl_us);
	}

	double deep_decl_us = bench_deep_time_us(bench_deep_declarative, window, 3, 4000);
	double deep_impl_us = bench_deep_time_us(bench_build_deep_imperative, window, 3, 4000);
	if (deep_decl_us < 0.0 || deep_impl_us < 0.0) {
		fprintf(stderr, "bench: цепочка 64 Box не удалась\n");
		failed = 1;
	} else {
		bench_report("depth=64", deep_decl_us, deep_impl_us);
	}

	/* Контрольная сборка: API жив после всех замен корня. */
	FormaWidget *check_root = bench_build_declarative(window, 10);
	if (!check_root) {
		fprintf(stderr, "bench: контрольная сборка\n");
		failed = 1;
	} else if (forma_window_get_root(window) != check_root) {
		fprintf(stderr, "bench: контрольная сборка, root mismatch\n");
		failed = 1;
	}

	forma_window_destroy(window);
	if (!failed) printf("test_ui_bench: PASSED\n");
	return failed ? 20 : 0;
}
