/* MC6: дифференциальная проверка measure-кэша. Для каждого сценария:
 *   1) окно A: дерево T1, кадр с активным кэшем (begin/pass/end) — прогрев;
 *   2) мутация measure-входа;
 *   3) кадр с кэшем: значения, которые кадр реально потребляет
 *      (per-widget measure внутри cache-окна), записываются;
 *   4) окно B: эталон — свежее дерево в мутированном состоянии, измерение
 *      БЕЗ кэша (forma_measure_cache_active == false вне begin/end);
 *   5) бит-в-бит сравнение (memcmp) — stale-hit любой давности запрещён:
 *      «Не допускай даже однокадрового использования устаревшего результата».
 *
 * Эталон требует собственного окна: forma_window_set_root уничтожает
 * поддерево прежнего root (два дерева в одном окне — UAF), а FormaGUI
 * допускает одно активное окно на процесс (forma_runtime_start →
 * ALREADY_ACTIVE). Поэтому фазы последовательны: окно A уничтожается до
 * создания окна B; уничтожение окна сбрасывает кэш (forma_window_cleanup).
 *
 * Тест собирается против production-конфигурации (persistent-вариант);
 * различия геометрии означают дефект.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static int tests_run;
static int tests_failed;

#define CHECK(cond, msg) do { \
	if (!(cond)) { \
		printf("FAIL %s:%d %s\n", __func__, __LINE__, msg); \
		tests_failed++; \
	} \
} while (0)

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget **rows;
	FormaWidget **labels;
	size_t row_count;
} Tree;

typedef struct {
	FormaWidgetSize root_constrained;
	FormaWidgetSize *row_unconstrained;
	FormaWidgetSize *row_constrained;
	size_t count;
} Sizes;

static FormaWindow *diff_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("measure differential"), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Кадр с кэшем или эталонный кадр окна window; возвращает NULL при отказе. */
static struct nk_context *diff_frame(FormaWindow *window) {
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) {
		CHECK(false, "frame begin");
		forma_window_destroy(window);
		return NULL;
	}
	return nk;
}

static void diff_frame_end(FormaWindow *window) {
	forma_platform_frame_end(window->platform);
	forma_window_destroy(window);
}

/* Ряд: Box + WRAP label (переносится при ширине ~300) + короткий label. */
static FormaWidget *diff_row(Tree *t, FormaWidget *parent, size_t i) {
	char text[160];
	FormaWidget *row = forma_box_create(t->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	snprintf(text, sizeof(text),
		"row %zu long wrap text that should break across several lines "
		"when constrained to three hundred pixels wide box %zu", i, i);
	FormaWidget *wrap = forma_label_create(t->window, forma_label_config(
		.text = forma_string(text), .overflow = FORMA_TEXT_OVERFLOW_WRAP));
	snprintf(text, sizeof(text), "row %zu short", i);
	FormaWidget *short_label = forma_label_create(t->window, forma_label_config(.text = forma_string(text)));
	if (!row || !wrap || !short_label ||
		!forma_widget_add(parent, row) ||
		!forma_widget_add(row, wrap) || !forma_widget_add(row, short_label)) return NULL;
	if (t->labels && i < t->row_count) t->labels[i] = wrap;
	return row;
}

static Tree tree_make(FormaWindow *window, size_t n, bool detached_last) {
	Tree t = {0};
	t.window = window;
	t.rows = calloc(n, sizeof(FormaWidget *));
	t.labels = calloc(n, sizeof(FormaWidget *));
	t.root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL));
	if (!t.rows || !t.labels || !t.root || !forma_window_set_root(window, t.root)) {
		free(t.rows); free(t.labels);
		t.rows = NULL;
		return t;
	}
	for (size_t i = 0; i < n; i++) {
		t.rows[i] = diff_row(&t, t.root, i);
		if (!t.rows[i]) { t.row_count = i; return t; }
	}
	t.row_count = n;
	if (detached_last && n) forma_widget_detach(t.rows[n - 1]);
	return t;
}

static void tree_destroy(Tree *t) {
	if (!t->rows) return;
	forma_tree_mutation_scope_begin(&t->window->tree);
	for (size_t i = 0; i < t->row_count; i++)
		if (t->rows[i]) forma_widget_delete(t->rows[i]);
	forma_tree_mutation_scope_end(&t->window->tree);
	free(t->rows);
	free(t->labels);
	t->rows = NULL;
	t->labels = NULL;
	t->row_count = 0;
}

/* Кадр с активным кэшем: root-проход + запись per-row значений,
 * которые кадр реально потребил. */
static Sizes frame_cached(Tree *t, struct nk_context *nk, float width) {
	Sizes s = {0};
	s.count = t->row_count;
	s.row_unconstrained = calloc(t->row_count ? t->row_count : 1, sizeof(FormaWidgetSize));
	s.row_constrained = calloc(t->row_count ? t->row_count : 1, sizeof(FormaWidgetSize));
	if (!s.row_unconstrained || !s.row_constrained) {
		free(s.row_unconstrained); free(s.row_constrained);
		s.row_unconstrained = s.row_constrained = NULL;
		return s;
	}
	forma_widget_measure_cache_begin();
	s.root_constrained = forma_widget_measure_constrained(t->root, nk, width);
	for (size_t i = 0; i < t->row_count; i++) {
		s.row_unconstrained[i] = forma_widget_measure(t->rows[i], nk);
		s.row_constrained[i] = forma_widget_measure_constrained(t->rows[i], nk, width);
	}
	forma_widget_measure_cache_end();
	return s;
}

/* Эталонный кадр окна t->window: измерение БЕЗ кэша. Шрифты окон A и B
 * построены из одного TTF одинаковых размеров — значения совпадают
 * бит-в-бит. */
static Sizes frame_reference(Tree *t, float width) {
	Sizes s = {0};
	s.count = t->row_count;
	s.row_unconstrained = calloc(t->row_count ? t->row_count : 1, sizeof(FormaWidgetSize));
	s.row_constrained = calloc(t->row_count ? t->row_count : 1, sizeof(FormaWidgetSize));
	if (!s.row_unconstrained || !s.row_constrained) {
		free(s.row_unconstrained); free(s.row_constrained);
		s.row_unconstrained = s.row_constrained = NULL;
		return s;
	}
	struct nk_context *nk = forma_platform_frame_begin(t->window->platform);
	if (!nk) {
		free(s.row_unconstrained); free(s.row_constrained);
		s.row_unconstrained = s.row_constrained = NULL;
		return s;
	}
	s.root_constrained = forma_widget_measure_constrained(t->root, nk, width);
	for (size_t i = 0; i < t->row_count; i++) {
		s.row_unconstrained[i] = forma_widget_measure(t->rows[i], nk);
		s.row_constrained[i] = forma_widget_measure_constrained(t->rows[i], nk, width);
	}
	forma_platform_frame_end(t->window->platform);
	return s;
}

static bool sizes_equal(const Sizes *a, const Sizes *b, const char *scenario) {
	if (a->count != b->count) {
		printf("  [%s] count mismatch: %zu vs %zu\n", scenario, a->count, b->count);
		return false;
	}
	if (memcmp(&a->root_constrained, &b->root_constrained, sizeof(FormaWidgetSize)) != 0)
		printf("  [%s] root mismatch: got %.3fx%.3f want %.3fx%.3f\n", scenario,
			a->root_constrained.width, a->root_constrained.height,
			b->root_constrained.width, b->root_constrained.height);
	for (size_t i = 0; i < a->count; i++) {
		if (memcmp(&a->row_unconstrained[i], &b->row_unconstrained[i], sizeof(FormaWidgetSize)) != 0)
			printf("  [%s] row %zu unconstrained: got %.3fx%.3f want %.3fx%.3f\n", scenario, i,
				a->row_unconstrained[i].width, a->row_unconstrained[i].height,
				b->row_unconstrained[i].width, b->row_unconstrained[i].height);
		if (memcmp(&a->row_constrained[i], &b->row_constrained[i], sizeof(FormaWidgetSize)) != 0)
			printf("  [%s] row %zu constrained(800): got %.3fx%.3f want %.3fx%.3f\n", scenario, i,
				a->row_constrained[i].width, a->row_constrained[i].height,
				b->row_constrained[i].width, b->row_constrained[i].height);
	}
	return memcmp(&a->root_constrained, &b->root_constrained, sizeof(FormaWidgetSize)) == 0 &&
		memcmp(a->row_unconstrained, b->row_unconstrained,
			a->count * sizeof(FormaWidgetSize)) == 0 &&
		memcmp(a->row_constrained, b->row_constrained,
			a->count * sizeof(FormaWidgetSize)) == 0;
}

static void sizes_free(Sizes *s) {
	free(s->row_unconstrained);
	free(s->row_constrained);
	s->row_unconstrained = s->row_constrained = NULL;
}

/* --- сценарии --- */

/* Прогрев + мутация текста (mutator-touch) + кадр. */
static void scenario_text(void) {
	const size_t n = 24;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	char text[64];
	for (size_t i = 0; i < n; i++) {
		snprintf(text, sizeof(text), "row %zu REPLACED much longer text line", i);
		forma_label_set(t.labels[i], forma_label_config(.text = forma_string(text)));
	}
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	for (size_t i = 0; i < n; i++) {
		snprintf(text, sizeof(text), "row %zu REPLACED much longer text line", i);
		forma_label_set(ref.labels[i], forma_label_config(.text = forma_string(text)));
	}
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "text"), "text mutate: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* Смена layout (AUTO <-> FIXED height) на части рядов. */
static void scenario_layout(void) {
	const size_t n = 24;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	for (size_t i = 0; i < n; i += 3)
		forma_widget_set_dimensions(t.rows[i], (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(40.0f)});
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	for (size_t i = 0; i < n; i += 3)
		forma_widget_set_dimensions(ref.rows[i], (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(40.0f)});
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "layout"), "layout mutate: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* Перенос WRAP-ряда между контейнерами разной ширины: measure ряда
 * зависит от constrained width, кэш обязан различать родителя. */
static void scenario_reparent(void) {
	const size_t n = 16;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	FormaWidget *narrow = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	FormaWidget *wide = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(700.0f), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	CHECK(narrow && wide && forma_widget_add(t.root, narrow) &&
		forma_widget_add(t.root, wide), "containers");
	for (size_t i = 0; i < n; i++)
		forma_widget_reparent(t.rows[i], i < n / 2 ? narrow : wide);
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	for (size_t i = 0; i < n / 2; i++)
		forma_widget_reparent(t.rows[i], wide);
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	FormaWidget *rnarrow = forma_box_create(ref_window, forma_box_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	FormaWidget *rwide = forma_box_create(ref_window, forma_box_config(
		.size.width = forma_size_fixed(700.0f), .size.height = forma_size_auto(),
		.direction = FORMA_DIRECTION_VERTICAL));
	CHECK(rnarrow && rwide && forma_widget_add(ref.root, rnarrow) &&
		forma_widget_add(ref.root, rwide), "ref containers");
	for (size_t i = 0; i < n; i++)
		forma_widget_reparent(ref.rows[i], i < n / 2 ? rnarrow : rwide);
	for (size_t i = 0; i < n / 2; i++)
		forma_widget_reparent(ref.rows[i], rwide);
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "reparent"), "reparent: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* Detach/attach ряда: агрегат root обязан пересчитаться, записи самого
 * ряда и его потомков не должны переживать скрытие. */
static void scenario_visibility(void) {
	const size_t n = 16;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	forma_widget_detach(t.rows[3]);
	forma_widget_detach(t.rows[7]);
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	forma_widget_detach(ref.rows[3]);
	forma_widget_detach(ref.rows[7]);
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "detach"), "detach: cached != reference");

	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);

	/* Обратное включение: отдельный runtime-lifetime — attach после
	 * скрытия в кадре с кэшем. */
	FormaWindow *window2 = diff_window();
	if (!window2) { CHECK(false, "window2"); return; }
	struct nk_context *nk2 = diff_frame(window2);
	if (!nk2) return;
	Tree t2 = tree_make(window2, n, false);
	if (!t2.rows) { CHECK(false, "tree build 2"); diff_frame_end(window2); return; }
	forma_widget_detach(t2.rows[3]);
	forma_widget_detach(t2.rows[7]);
	Sizes warm2 = frame_cached(&t2, nk2, 800.0f);
	sizes_free(&warm2);
	forma_widget_attach(t2.rows[3]);
	Sizes after2 = frame_cached(&t2, nk2, 800.0f);
	tree_destroy(&t2);
	diff_frame_end(window2);

	FormaWindow *ref_window2 = diff_window();
	if (!ref_window2) { CHECK(false, "ref window2"); sizes_free(&after2); return; }
	Tree ref2 = tree_make(ref_window2, n, false);
	forma_widget_detach(ref2.rows[3]);
	forma_widget_detach(ref2.rows[7]);
	forma_widget_attach(ref2.rows[3]);
	Sizes expect2 = frame_reference(&ref2, 800.0f);
	CHECK(sizes_equal(&after2, &expect2, "attach"), "attach: cached != reference");
	sizes_free(&after2);
	sizes_free(&expect2);
	tree_destroy(&ref2);
	forma_window_destroy(ref_window2);
	tests_run++;
}

/* Смена шрифта окна — глобальное font-событие (forma_measure_font_revision). */
static void scenario_font(void) {
	const size_t n = 16;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	FormaFont *bigger = forma_font_load(window, "fonts/sharetech.otf", 20.0f);
	CHECK(bigger && forma_window_set_font(window, bigger), "font swap");
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	FormaFont *ref_bigger = forma_font_load(ref_window, "fonts/sharetech.otf", 20.0f);
	CHECK(ref_bigger && forma_window_set_font(ref_window, ref_bigger), "ref font swap");
	Tree ref = tree_make(ref_window, n, false);
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "font"), "font swap: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* ABA: destroy+create по тому же пулу аллокаций; новый виджет с новым
 * object_id не должен получить запись прежнего. */
static void scenario_aba(void) {
	const size_t n = 8;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	size_t victim = 3;
	FormaWidget *old = t.rows[victim];
	forma_tree_mutation_scope_begin(&window->tree);
	forma_widget_delete(old);
	forma_tree_mutation_scope_end(&window->tree);
	t.rows[victim] = diff_row(&t, t.root, victim);
	CHECK(t.rows[victim] != NULL, "recreate row");
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "ABA"), "ABA recreate: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* Churn: удаление и создание половины рядов, кадр с кэшем. */
static void scenario_churn(void) {
	const size_t n = 32;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes warm = frame_cached(&t, nk, 800.0f);
	sizes_free(&warm);
	forma_tree_mutation_scope_begin(&window->tree);
	for (size_t i = 0; i < n; i += 2) {
		forma_widget_delete(t.rows[i]);
		t.rows[i] = diff_row(&t, t.root, 1000 + i);
	}
	forma_tree_mutation_scope_end(&window->tree);
	Sizes after = frame_cached(&t, nk, 800.0f);
	tree_destroy(&t);
	diff_frame_end(window);

	FormaWindow *ref_window = diff_window();
	if (!ref_window) { CHECK(false, "ref window"); sizes_free(&after); return; }
	Tree ref = tree_make(ref_window, n, false);
	forma_tree_mutation_scope_begin(&ref_window->tree);
	for (size_t i = 0; i < n; i += 2) {
		forma_widget_delete(ref.rows[i]);
		ref.rows[i] = diff_row(&ref, ref.root, 1000 + i);
	}
	forma_tree_mutation_scope_end(&ref_window->tree);
	Sizes expect = frame_reference(&ref, 800.0f);
	CHECK(sizes_equal(&after, &expect, "churn"), "churn: cached != reference");
	sizes_free(&after);
	sizes_free(&expect);
	tree_destroy(&ref);
	forma_window_destroy(ref_window);
	tests_run++;
}

/* Межкадровая стабильность: два кадра без мутаций — второй обязан вернуть
 * те же значения (persistent-семантика). */
static void scenario_steady(void) {
	const size_t n = 16;
	FormaWindow *window = diff_window();
	if (!window) { CHECK(false, "window"); return; }
	struct nk_context *nk = diff_frame(window);
	if (!nk) return;
	Tree t = tree_make(window, n, false);
	if (!t.rows) { CHECK(false, "tree build"); diff_frame_end(window); return; }
	Sizes f1 = frame_cached(&t, nk, 800.0f);
	Sizes f2 = frame_cached(&t, nk, 800.0f);
	CHECK(sizes_equal(&f1, &f2, "steady"), "steady: frame2 != frame1");
	sizes_free(&f1);
	sizes_free(&f2);
	tree_destroy(&t);
	diff_frame_end(window);
	tests_run++;
}

int forma_test_entry_test_measure_differential(int argc, char **argv) {
    (void)argc; (void)argv;
	printf("measure differential: config build\n");
	scenario_steady();
	scenario_text();
	scenario_layout();
	scenario_reparent();
	scenario_visibility();
	scenario_font();
	scenario_aba();
	scenario_churn();
	printf("measure differential: %d scenarios, %d failures\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
