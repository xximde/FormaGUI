/*
 * twin_ex05_progress_tasks.c — C-двойник примера 05 (индикатор + posted-задачи).
 *
 * Те же вызовы ядра, что в rust/examples/ex05_progress_tasks.rs:
 * forma_window_create -> forma_font_load/forma_window_set_font -> forma_ui_build
 * (FuiProgress + FuiLabel) -> forma_progress_get/forma_progress_set (частичный set,
 * clamp значения) -> forma_label_create (detached) ->
 * forma_window_post_with_dtor (add к живому корню до открытия кадра) ->
 * forma_window_render -> forma_window_find_widget/forma_widget_get_bounds ->
 * отмена флагом -> снятие очереди на forma_window_destroy (dtor ровно один раз) ->
 * forma_window_request_close -> forma_window_destroy.
 *
 * Плюс наблюдения, недоступные безопасному слою: отказа forma_window_post при
 * NULL-окне и NULL-задаче (документированный путь, POST_SUBMIT_FAILED).
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex05_progress_tasks.c -I libs/include \
 *       -L libs -lforma_test_shared -o ../c/twin_ex05_progress_tasks.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int g_drops;  /* сколько раз отработал dtor payload'а */
static int g_runs;   /* сколько тел реально исполнилось */
static int g_added_ok = -1;

typedef struct {
	FormaWidget *root;
	FormaWidget *row;
} AddCtx;

typedef struct {
	FormaWidget *stage;
	int *work;
	int *cancelled;
} WorkCtx;

static void task_add(FormaWindow *w, void *ud) {
	(void)w;
	AddCtx *c = ud;
	g_runs++;
	g_added_ok = forma_widget_add(c->root, c->row) ? 1 : 0;
}

/* D13: тело обязано освободить только своё; payload снимает dtor. */
static void dtor_add(void *ud) {
	g_drops++;
	free(ud);
}

static void task_work(FormaWindow *w, void *ud) {
	(void)w;
	WorkCtx *c = ud;
	g_runs++;
	if (*c->cancelled) return; /* отмена флагом: действие пропускается */
	*c->work += 1;
	forma_label_set(c->stage, &(FormaLabelConfig){ .text = forma_string("работа выполнена") });
}

static void dtor_work(void *ud) {
	g_drops++;
	free(ud);
}

/* Задача, которая не должна исполниться: очередь снимается на destroy окна.
 * Тело не владеет payload'ом — освобождение только за dtor (иначе двойной free). */
static void task_never(FormaWindow *w, void *ud) {
	(void)w; (void)ud;
	g_runs++;
}

static void dtor_never(void *ud) {
	g_drops++;
	free(ud);
}

static int g_work;
static int g_cancelled;

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Build task"),
		.width = 460,
		.height = 280,
		.root_color = forma_color_hex("#0d1117")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	}

	FormaWidget *root_slot = NULL, *pg_slot = NULL, *stage_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(8.0f),
		.out = &root_slot,
		FuiChildren(
			FuiProgress(.name = forma_string("pg"),
				.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(0.0f),
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(10.0f),
				.fill_color = forma_color_rgb((uint8_t)40, (uint8_t)160, (uint8_t)90),
				.rounding = forma_rounding(5.0f), .out = &pg_slot),
			FuiLabel(.name = forma_string("stage"), .text = forma_string("idle"),
				.out = &stage_slot))));
	if (built.error != FORMA_UI_OK) return fail(forma_ui_error_name(built.error));

	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);

	if (pg_slot != forma_window_find_widget(win, "pg")) return fail("find_widget(pg) != out");

	/* 1. Эхо декларации, частичный set, clamp значения. */
	FormaProgressConfig pc = {0};
	if (!forma_progress_get(pg_slot, &pc) || !pc.min.set || pc.min.value != 0.0f
		|| pc.max.value != 100.0f || pc.value.value != 0.0f)
		return fail("forma_progress_get: декларация прочитана не та");
	if (!forma_progress_set(pg_slot, &(FormaProgressConfig){ .value = forma_float(40.0f) }))
		return fail("forma_progress_set(40)");
	pc = (FormaProgressConfig){0};
	if (!forma_progress_get(pg_slot, &pc) || pc.value.value != 40.0f
		|| pc.min.value != 0.0f || pc.max.value != 100.0f)
		return fail("частичный set задел границы");
	if (!forma_progress_set(pg_slot, &(FormaProgressConfig){ .value = forma_float(150.0f) }))
		return fail("forma_progress_set(150)");
	forma_progress_get(pg_slot, &pc);
	if (pc.value.value != 100.0f) return fail("верхний clamp не сработал");
	if (!forma_progress_set(pg_slot, &(FormaProgressConfig){ .value = forma_float(-5.0f) }))
		return fail("forma_progress_set(-5)");
	forma_progress_get(pg_slot, &pc);
	if (pc.value.value != 0.0f) return fail("нижний clamp не сработал");
	printf("[ok] progress: декларация 0 в [0..100], set -> 40, clamp(150) -> 100, clamp(-5) -> 0\n");

	/* 2. Структурная мутация из posted-задачи. */
	FormaWidget *row = forma_label_create(win, &(FormaLabelConfig){
		.name = forma_string("from_task"), .text = forma_string("строка из задачи")});
	if (!row) return fail("forma_label_create");
	/* `forma_widget_is_detached` читает СОБСТВЕННЫЙ флаг скрытия пристыкованного
	 * виджета и для widget вне дерева даёт false (forma_widget.h:88-97,
	 * forma_widget.c:568-575). «Ещё не пристёгнут» различается отсутствием
	 * геометрии, а не detached-флагом. */
	if (forma_widget_is_detached(row)) return fail("вне дерева is_detached обязан быть false");
	FormaRect rb0 = {0};
	if (forma_widget_get_bounds(row, &rb0)) return fail("непристыкованный виджет имеет геометрию");
	AddCtx *ac = malloc(sizeof *ac);
	if (!ac) return fail("malloc");
	ac->root = root_slot;
	ac->row = row;
	g_runs = 0;
	g_drops = 0;
	if (!forma_window_post_with_dtor(win, task_add, dtor_add, ac)) {
		/* При отказе постановки ядро не принимает владение payload'ом. */
		free(ac);
		return fail("forma_window_post_with_dtor");
	}
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
	if (g_added_ok != 1) return fail("forma_widget_add из задачи отказал");
	if (g_runs != 1) return fail("задача исполнена не один раз");
	FormaWidget *live = forma_window_find_widget(win, "from_task");
	if (!live) return fail("from_task не найден после задачи");
	FormaRect rb;
	if (!forma_widget_get_bounds(live, &rb) || !(rb.width > 1.0f) || !(rb.height > 1.0f))
		return fail("мутация не попала в кадр");
	printf("[ok] post: add исполнен до открытия кадра, bounds = %gx%g\n", rb.width, rb.height);

	/* 3. Отмена флагом до начала кадра. */
	g_work = 0;
	g_cancelled = 0;
	WorkCtx *wc = malloc(sizeof *wc);
	if (!wc) return fail("malloc");
	wc->stage = stage_slot;
	wc->work = &g_work;
	wc->cancelled = &g_cancelled;
	if (!forma_window_post_with_dtor(win, task_work, dtor_work, wc)) {
		free(wc);
		return fail("forma_window_post_with_dtor (work)");
	}
	g_cancelled = 1;
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
	if (g_work != 0) return fail("отменённая флагом задача выполнила работу");
	printf("[ok] отмена флагом: задача исполнена, действие пропущено (работа = 0)\n");

	/* 4. Отказ постановки: documented refusals, недоступные безопасному слою. */
	if (forma_window_post(NULL, task_never, NULL)) return fail("post(NULL window) не отказал");
	if (forma_window_post(win, NULL, NULL)) return fail("post(NULL task) не отказал");
	printf("[ok] forma_window_post: NULL window и NULL task отклонены\n");

	/* 5. Снятие очереди: две задачи уходят в teardown, dtor ровно один раз. */
	for (int i = 0; i < 2; i++) {
		int *flag = malloc(sizeof *flag);
		if (!flag) return fail("malloc");
		if (!forma_window_post_with_dtor(win, task_never, dtor_never, flag)) {
			free(flag);
			return fail("forma_window_post_with_dtor (never)");
		}
	}
	int runs_before = g_runs;
	int drops_before = g_drops;
	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	if (g_runs != runs_before) return fail("снятая задача всё равно исполнилась");
	if (g_drops != drops_before + 2) return fail("dtor вызван не ровно один раз на задачу");
	printf("[ok] teardown очереди: исполнено = %d, dtor = %d (по одному на задачу)\n",
		g_runs - runs_before, g_drops - drops_before);
	printf("PASS twin_ex05_progress_tasks\n");
	return 0;
}
