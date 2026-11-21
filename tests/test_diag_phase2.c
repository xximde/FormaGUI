#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>
#include "core/diag/forma_diag_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "platform/platform.h"

/*
 * Phase 2: интеграция Diagnostic Journal с реальными сценариями отказа.
 *
 * - Pre-runtime/shutdown: ERROR вне кольца попадает в per-thread курсор,
 *   читается error_last/error_describe без runtime; detail_available=false.
 * - OFF: выработка отключена, счётчики и курсор не двигаются.
 * - Thread-affinity (2.1): отказ из worker'а пишет WRONG_THREAD в журнал
 *   с id потока-нарушителя; error_last изолирован по потокам; успешные
 *   вызовы не пишут.
 * - Структурные операции (2.2): WIDGET_*_FAILED с FormaDiagCause в value;
 *   успешные немедленные операции не пишут; deferred-мутации коррелируют
 *   QUEUED -> APPLIED через op постановщика.
 * - post (2.3): POST_SUBMITTED (op постановщика) -> POST_EXECUTION_BEGIN
 *   (дочерняя op в UI-потоке, parent = op постановщика) -> записи
 *   callback'а -> POST_EXECUTION_END; вложенные post, отказы постановки,
 *   drop при destroy_pending, ошибка callback'а, отсутствие утечки ambient.
 * - Shutdown/restart: курсор переживает stop; op_report/snapshot требуют
 *   живое кольцо.
 * - Независимый OOM per-thread состояния (Windows): один worker деградирует,
 *   остальные потоки не затронуты; POSIX-шов инертен.
 *
 * usage: test_diag_phase2
 * exit: 0 = pass, >=100 = assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)
#define CHECKW(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "worker: %s [%d]\n", (msg), (code)); return (code); } } while (0)

#define SNAP_CAP 256

static FormaDiagRecord g_snap[SNAP_CAP];
static size_t g_snap_count;

static size_t snap(void) {
	g_snap_count = forma_diag_journal_snapshot(g_snap, SNAP_CAP);
	return g_snap_count;
}

/* Первая/последняя запись с reason (и op_id, если op_id != 0). */
static bool snap_find_reason(uint16_t reason, uint64_t op_id, FormaDiagRecord *out) {
	for (size_t i = 0; i < g_snap_count; i++) {
		if (g_snap[i].reason != reason) continue;
		if (op_id && g_snap[i].op_id != op_id) continue;
		*out = g_snap[i];
		return true;
	}
	return false;
}

static bool snap_find_last_reason(uint16_t reason, uint64_t op_id, FormaDiagRecord *out) {
	for (size_t i = g_snap_count; i > 0; i--) {
		const FormaDiagRecord *rec = &g_snap[i - 1];
		if (rec->reason != reason) continue;
		if (op_id && rec->op_id != op_id) continue;
		*out = *rec;
		return true;
	}
	return false;
}

static size_t snap_count(uint16_t reason, uint64_t op_id) {
	size_t n = 0;
	for (size_t i = 0; i < g_snap_count; i++) {
		if (g_snap[i].reason != reason) continue;
		if (op_id && g_snap[i].op_id != op_id) continue;
		n++;
	}
	return n;
}

/* Запись с parent_op_id == parent (для child-записей: op_id у них свой). */
static bool snap_find_parent(uint16_t reason, uint64_t parent_id, FormaDiagRecord *out) {
	for (size_t i = 0; i < g_snap_count; i++) {
		if (g_snap[i].reason != reason) continue;
		if (parent_id && g_snap[i].parent_op_id != parent_id) continue;
		*out = g_snap[i];
		return true;
	}
	return false;
}

static size_t snap_count_parent(uint16_t reason, uint64_t parent_id) {
	size_t n = 0;
	for (size_t i = 0; i < g_snap_count; i++) {
		if (g_snap[i].reason != reason) continue;
		if (parent_id && g_snap[i].parent_op_id != parent_id) continue;
		n++;
	}
	return n;
}

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = title, .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWindow *g_window;
static FormaWidget *g_root;

static void wait_task_queued(FormaWindow *window) {
	for (int i = 0; i < 500 && !window->task_head; i++) SDL_Delay(10);
}

/* ---------- 1. Pre-runtime: курсор без кольца + error_describe ---------- */

static int test_pre_runtime_cursor(void) {
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	forma_diag_error_clear();

	/* ERROR вне runtime: кольца нет, запись попадает в per-thread курсор. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 42);

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 101, "pre-runtime error lost");
	CHECK(err.record.reason == FORMA_DIAG_REASON_TEST_A && err.record.value == 42, 102, "record intact");
	CHECK(err.record.op_id == 0 && err.record.parent_op_id == 0, 103, "no ambient pre-runtime");
	CHECK(!err.detail_available, 104, "detail must be false without ring");

	size_t need = forma_diag_error_describe(NULL, 0);
	CHECK(need > 0, 105, "size query");

	char buf[512];
	size_t ret = forma_diag_error_describe(buf, sizeof buf);
	CHECK(ret == need, 106, "size contract mismatch");
	CHECK(strlen(buf) == ret, 107, "NUL-terminated at reported size");
	CHECK(strstr(buf, "FormaGUI Error Report") && strstr(buf, "TEST_A"), 108, "reason name missing");
	CHECK(strstr(buf, "NO_DETAIL"), 109, "NO_DETAIL marker missing");
	CHECK(strstr(buf, "value=42"), 110, "value missing");

	/* Усечение: крошечный буфер - размер тот же, содержимое обрезано и
	 * NUL-терминировано. */
	char tiny[8];
	ret = forma_diag_error_describe(tiny, sizeof tiny);
	CHECK(ret == need, 111, "size stable under truncation");
	CHECK(strlen(tiny) == sizeof tiny - 1, 112, "tiny buffer NUL-terminated");

	/* error_clear. */
	forma_diag_error_clear();
	CHECK(!forma_diag_error_last(&err), 113, "clear failed");
	return 0;
}

/* ---------- 2. OFF: ноль побочных эффектов ---------- */

static int test_off_no_side_effects(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_B, 0, 9);
	FormaDiagError baseline;
	CHECK(forma_diag_error_last(&baseline), 120, "baseline error missing");

	FormaDiagStats before;
	forma_diag_stats_get(&before);

	forma_diag_set_level(FORMA_DIAG_OFF);

	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 1);
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 1);
	CHECK(forma_diag_op_begin() == 0, 121, "OFF must not allocate op");
	CHECK(forma_diag_op_begin_child(7) == 0, 122, "OFF must not allocate child op");
	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 123, "OFF ambient zero");

	FormaDiagStats after;
	forma_diag_stats_get(&after);
	CHECK(after.seq == before.seq, 124, "OFF moved seq counter");
	CHECK(after.written == before.written && after.rejected == before.rejected, 125, "OFF moved stats");

	/* Курсор обслуживает накопленное до OFF. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 126, "cursor lost at OFF");
	CHECK(err.record.reason == FORMA_DIAG_REASON_TEST_B, 127, "cursor changed at OFF");

	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

/* ---------- 3. Thread-affinity: worker-отказ в журнале, изоляция курсора ---------- */

static uint64_t g_worker_thread_id;

static int SDLCALL worker_violation(void *userdata) {
	(void)userdata;
	g_worker_thread_id = forma_platform_current_thread_id();

	CHECKW(forma_widget_delete(g_root) == false, 130, "delete accepted on worker");
	CHECKW(forma_box_create(g_window, forma_box_config(
		.width = forma_size_fixed(10.0f), .height = forma_size_fixed(10.0f)
	)) == NULL, 131, "box_create accepted on worker");

	FormaDiagError err;
	CHECKW(forma_diag_error_last(&err), 132, "worker cursor empty after violation");
	CHECKW(err.record.reason == FORMA_DIAG_REASON_WRONG_THREAD, 133, "wrong reason in worker cursor");
	CHECKW(err.record.object_id == g_worker_thread_id, 134, "violator id missing");
	CHECKW(err.record.category == FORMA_DIAG_CAT_THREAD, 135, "wrong category");

	char buf[256];
	CHECKW(forma_diag_error_describe(buf, sizeof buf) > 0, 136, "describe failed");
	CHECKW(strstr(buf, "WRONG_THREAD") != NULL, 137, "describe reason missing");

	/* Второй отказ перезаписывает курсор того же потока. */
	CHECKW(forma_widget_delete(g_root) == false, 138, "second delete accepted");
	CHECKW(forma_diag_error_last(&err) && err.record.object_id == g_worker_thread_id, 139, "cursor overwrite");
	return 0;
}

static int test_thread_violation(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	g_window = forma_test_window("diag violation");
	CHECK(g_window != NULL, 140, "window create");
	g_root = forma_window_get_root(g_window);
	CHECK(g_root != NULL, 141, "root");

	forma_diag_error_clear();
	SDL_Thread *worker = SDL_CreateThread(worker_violation, "diag-violator", NULL);
	CHECK(worker != NULL, 142, "thread create");
	int status = -1;
	SDL_WaitThread(worker, &status);
	CHECK(status == 0, 143, "worker failed");

	/* Курсор UI-потока не содержит ошибку worker'а. */
	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 144, "worker error leaked to UI thread");

	/* Журнал содержит записи нарушителя с его id. */
	snap();
	CHECK(snap_count(FORMA_DIAG_REASON_WRONG_THREAD, 0) >= 2, 145, "journal lacks WRONG_THREAD records");
	FormaDiagRecord rec;
	CHECK(snap_find_reason(FORMA_DIAG_REASON_WRONG_THREAD, 0, &rec), 146, "find");
	CHECK(rec.object_id == g_worker_thread_id, 147, "journal violator id");
	CHECK(rec.op_id == 0, 148, "violation outside any op");

	/* Успешный вызов UI-потока не пишет. */
	FormaWidget *box = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fixed(10.0f), .height = forma_size_fixed(10.0f)
	));
	CHECK(box != NULL, 149, "box_create UI");
	CHECK(forma_widget_add(g_root, box), 150, "widget_add UI");
	CHECK(!forma_diag_error_last(&err), 151, "success wrote error");
	return 0;
}

/* ---------- 4. Структурные операции: причины и deferred-корреляция ---------- */

static int test_structural_ops(void) {
	forma_diag_error_clear();

	uint64_t op = forma_diag_op_begin();
	CHECK(op != 0, 160, "op_begin");

	/* Успешное создание+добавление не пишет. */
	FormaWidget *child = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fixed(10.0f), .height = forma_size_fixed(10.0f)
	));
	CHECK(child != NULL, 161, "box_create");
	CHECK(forma_widget_add(g_root, child), 162, "widget_add");
	snap();
	CHECK(snap_count(0, op) == 0, 163, "success wrote records");

	/* NULL-child: WIDGET_ADD_FAILED / INVALID_ARGS, ambient-op наследуется. */
	CHECK(!forma_widget_add(g_root, NULL), 164, "NULL child accepted");
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 165, "cursor empty after add failure");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 166, "reason");
	CHECK(err.record.value == FORMA_DIAG_CAUSE_INVALID_ARGS, 167, "cause value");
	CHECK(err.record.op_id == op, 168, "ambient op not inherited");
	CHECK(err.detail_available, 169, "detail lost");
	char buf[512];
	CHECK(forma_diag_error_describe(buf, sizeof buf) > 0, 170, "describe");
	CHECK(strstr(buf, "cause=INVALID_ARGS") != NULL, 171, "cause name missing");
	CHECK(forma_diag_op_report(op, NULL, 0) > 0, 172, "op_report empty");

	/* Цикл: parent в собственное поддерево. */
	FormaWidget *grand = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fixed(5.0f), .height = forma_size_fixed(5.0f)
	));
	CHECK(grand != NULL && forma_widget_add(child, grand), 173, "grand setup");
	forma_diag_error_clear();
	CHECK(!forma_widget_reparent(child, grand), 174, "cycle accepted");
	CHECK(forma_diag_error_last(&err), 175, "cycle error missing");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED, 176, "cycle reason");
	CHECK(err.record.value == FORMA_DIAG_CAUSE_CYCLE, 177, "cycle cause");
	forma_diag_error_describe(buf, sizeof buf);
	CHECK(strstr(buf, "cause=CYCLE") != NULL, 178, "CYCLE name missing");

	/* Deferred: мутация внутри mutation scope - QUEUED при постановке,
	 * APPLIED при commit, обе с op постановщика. */
	uint64_t grand_id = forma_object_id(&grand->object);
	forma_diag_error_clear();
	forma_tree_mutation_scope_begin(&g_window->tree);
	CHECK(forma_widget_delete(grand), 179, "deferred delete rejected");
	snap();
	CHECK(snap_count(FORMA_DIAG_REASON_TREE_MUTATION_QUEUED, op) == 1, 180, "QUEUED missing");
	FormaDiagRecord queued;
	CHECK(snap_find_reason(FORMA_DIAG_REASON_TREE_MUTATION_QUEUED, op, &queued), 181, "queued find");
	CHECK(queued.value == 1 && queued.object_id == grand_id, 182, "queued delete code");
	CHECK(snap_count(FORMA_DIAG_REASON_TREE_MUTATION_APPLIED, op) == 0, 183, "APPLIED before commit");

	forma_tree_mutation_scope_end(&g_window->tree);
	snap();
	CHECK(snap_count(FORMA_DIAG_REASON_TREE_MUTATION_APPLIED, op) == 1, 184, "APPLIED missing after commit");
	FormaDiagRecord applied;
	CHECK(snap_find_reason(FORMA_DIAG_REASON_TREE_MUTATION_APPLIED, op, &applied), 185, "applied find");
	CHECK(applied.value == 1 && applied.object_id == grand_id, 186, "applied fields");
	CHECK(applied.parent_op_id == 0, 187, "op was top-level");

	/* Виджет действительно удалён commit'ом. */
	CHECK(forma_tree_find(&g_window->tree, grand_id) == FORMA_NODE_INVALID, 188, "widget survived");

	/* Цепочка операции: отчёт собирает все записи op. Последняя запись
	 * цепочки - STEP (APPLIED), поэтому Result по контракту INCOMPLETE;
	 * сами ERROR-записи присутствуют в теле отчёта. */
	char report[2048];
	size_t r = forma_diag_op_report(op, report, sizeof report);
	CHECK(r > 0 && r < sizeof report, 189, "report size");
	CHECK(strstr(report, "WIDGET_ADD_FAILED") && strstr(report, "WIDGET_REPARENT_FAILED"), 190, "report errors missing");
	CHECK(strstr(report, "TREE_MUTATION_QUEUED") && strstr(report, "TREE_MUTATION_APPLIED"), 191, "report mutations missing");
	CHECK(strstr(report, "Result: INCOMPLETE"), 192, "report result wrong");

	forma_diag_op_ctx_restore((FormaDiagOpCtx){0, 0});
	return 0;
}

/* ---------- 5. post-корреляция ---------- */

static atomic_int g_flushed;

static void task_mark(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_B, 0, 77);
	atomic_store(&g_flushed, 1);
}

static int SDLCALL worker_post_corr(void *userdata) {
	(void)userdata;
	FormaDiagOpCtx saved = forma_diag_op_ctx();
	uint64_t op = forma_diag_op_begin();
	CHECKW(op != 0, 200, "worker op_begin");
	if (!forma_window_post(g_window, task_mark, NULL)) return 201;
	forma_diag_op_ctx_restore(saved);

	/* Ждём исполнения задачи в UI-потоке. */
	for (int i = 0; i < 500 && !atomic_load(&g_flushed); i++) SDL_Delay(10);
	CHECKW(atomic_load(&g_flushed) == 1, 202, "task never flushed");

	/* Ошибки UI-потока не видны через error_last worker'а: post - механизм
	 * переноса исполнения, не переноса last_error. */
	FormaDiagError err;
	CHECKW(!forma_diag_error_last(&err), 203, "UI error leaked into worker cursor");
	return 0;
}

static int test_post_correlation(void) {
	forma_diag_error_clear();
	atomic_store(&g_flushed, 0);

	SDL_Thread *worker = SDL_CreateThread(worker_post_corr, "diag-poster", NULL);
	CHECK(worker != NULL, 210, "thread create");
	wait_task_queued(g_window);
	CHECK(g_window->task_head != NULL, 211, "task not queued");
	forma_window_render(g_window);
	int status = -1;
	SDL_WaitThread(worker, &status);
	CHECK(status == 0, 212, "worker failed");

	snap();
	FormaDiagRecord submitted, begin, mark, end;
	CHECK(snap_find_reason(FORMA_DIAG_REASON_POST_SUBMITTED, 0, &submitted), 220, "POST_SUBMITTED missing");
	uint64_t w = submitted.op_id;
	CHECK(w != 0, 221, "submitter op zero");
	CHECK(snap_find_parent(FORMA_DIAG_REASON_POST_EXECUTION_BEGIN, w, &begin), 222, "BEGIN not correlated");
	uint64_t c = begin.op_id;
	CHECK(c != 0 && c != w, 223, "child op");
	CHECK(begin.parent_op_id == w, 224, "BEGIN parent mismatch");
	CHECK(snap_find_reason(FORMA_DIAG_REASON_TEST_B, c, &mark), 225, "callback record outside child op");
	CHECK(mark.parent_op_id == w, 226, "callback record parent");
	CHECK(mark.value == 77, 227, "callback value");
	CHECK(snap_find_parent(FORMA_DIAG_REASON_POST_EXECUTION_END, w, &end), 228, "END missing");
	CHECK(end.op_id == c, 229, "END op mismatch");

	/* Отчёт по op постановщика содержит всю цепочку. */
	char report[2048];
	size_t r = forma_diag_op_report(w, report, sizeof report);
	CHECK(r > 0 && r < sizeof report, 230, "report");
	CHECK(strstr(report, "POST_SUBMITTED") && strstr(report, "POST_EXECUTION_BEGIN")
		&& strstr(report, "POST_EXECUTION_END") && strstr(report, "TEST_B"), 231, "chain incomplete");
	CHECK(strstr(report, "Result: INCOMPLETE"), 232, "step-only chain must be INCOMPLETE");

	/* Ambient UI-потока восстановлен после flush. */
	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 233, "ambient leak after flush");
	return 0;
}

/* Вложенный post: задача A постит задачу B внутри исполнения. */
static void task_nested_b(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_C, 0, 3);
}

static void task_nested_a(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_C, 0, 1);
	/* ambient = дочерняя op исполнения A: POST_SUBMITTED коррелирует с ней. */
	forma_window_post(window, task_nested_b, NULL);
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_C, 0, 2);
}

static int SDLCALL worker_nested(void *userdata) {
	(void)userdata;
	FormaDiagOpCtx saved = forma_diag_op_ctx();
	uint64_t op = forma_diag_op_begin();
	CHECKW(op != 0, 240, "worker op_begin");
	if (!forma_window_post(g_window, task_nested_a, NULL)) return 241;
	forma_diag_op_ctx_restore(saved);
	return 0;
}

static int test_post_nested(void) {
	SDL_Thread *worker = SDL_CreateThread(worker_nested, "diag-nested", NULL);
	CHECK(worker != NULL, 250, "thread create");
	wait_task_queued(g_window);
	forma_window_render(g_window);
	/* Задача A постит B: второй кадр. */
	wait_task_queued(g_window);
	forma_window_render(g_window);
	int status = -1;
	SDL_WaitThread(worker, &status);
	CHECK(status == 0, 251, "worker failed");

	snap();
	FormaDiagRecord v1, v3, submitted2, begin2;
	CHECK(snap_find_reason(FORMA_DIAG_REASON_TEST_C, 0, &v1), 252, "v1 missing");
	CHECK(v1.value == 1, 253, "wrong record");
	uint64_t c1 = v1.op_id;
	CHECK(c1 != 0, 254, "v1 outside op");
	CHECK(snap_find_reason(FORMA_DIAG_REASON_POST_SUBMITTED, c1, &submitted2), 255, "nested submit missing");
	CHECK(snap_find_last_reason(FORMA_DIAG_REASON_TEST_C, 0, &v3), 256, "v3 missing");
	CHECK(v3.value == 3, 257, "wrong v3");
	uint64_t c2 = v3.op_id;
	CHECK(c2 != 0 && c2 != c1, 258, "nested child op");
	CHECK(snap_find_reason(FORMA_DIAG_REASON_POST_EXECUTION_BEGIN, c2, &begin2), 259, "nested BEGIN");
	CHECK(begin2.parent_op_id == c1, 260, "nested parent mismatch");

	/* Отчёт по дочерней op исполнения A: её записи + POST_SUBMITTED B. */
	char report[2048];
	CHECK(forma_diag_op_report(c1, report, sizeof report) > 0, 261, "c1 report");
	CHECK(strstr(report, "POST_SUBMITTED") != NULL, 262, "nested submit not in c1 report");
	return 0;
}

/* Отказы постановки: аргументы, OOM узла очереди. */
static void *fail_alloc(size_t size) {
	(void)size;
	return NULL;
}

static int test_post_submit_failures(void) {
	forma_diag_error_clear();

	CHECK(!forma_window_post(NULL, task_mark, NULL), 270, "NULL window accepted");
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 271, "no error for NULL window");
	CHECK(err.record.reason == FORMA_DIAG_REASON_POST_SUBMIT_FAILED, 272, "reason");
	CHECK(err.record.value == FORMA_DIAG_CAUSE_INVALID_ARGS, 273, "cause");

	forma_diag_error_clear();
	CHECK(!forma_window_post(g_window, NULL, NULL), 274, "NULL task accepted");
	CHECK(forma_diag_error_last(&err) && err.record.value == FORMA_DIAG_CAUSE_INVALID_ARGS, 275, "NULL task cause");

	forma_diag_error_clear();
	forma_window_task_alloc_hook = fail_alloc;
	bool posted = forma_window_post(g_window, task_mark, NULL);
	forma_window_task_alloc_hook = NULL;
	CHECK(!posted, 276, "OOM post accepted");
	CHECK(forma_diag_error_last(&err), 277, "no error for OOM post");
	CHECK(err.record.reason == FORMA_DIAG_REASON_POST_SUBMIT_FAILED, 278, "OOM reason");
	CHECK(err.record.value == FORMA_DIAG_CAUSE_OOM, 279, "OOM cause");

	char buf[256];
	CHECK(forma_diag_error_describe(buf, sizeof buf) > 0, 280, "describe");
	CHECK(strstr(buf, "cause=OOM") != NULL, 281, "OOM cause name missing");
	return 0;
}

/* Ошибка внутри UI-callback: попадает в курсор UI-потока с дочерней op. */
static void task_failing(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	forma_widget_add(g_root, NULL);
	atomic_store(&g_flushed, 1);
}

static int SDLCALL worker_post_failing(void *userdata) {
	(void)userdata;
	FormaDiagOpCtx saved = forma_diag_op_ctx();
	uint64_t op = forma_diag_op_begin();
	CHECKW(op != 0, 290, "worker op_begin");
	if (!forma_window_post(g_window, task_failing, NULL)) return 291;
	forma_diag_op_ctx_restore(saved);

	for (int i = 0; i < 500 && !atomic_load(&g_flushed); i++) SDL_Delay(10);
	CHECKW(atomic_load(&g_flushed) == 1, 292, "task never flushed");
	/* Ошибка callback'а UI-потока не транспортируется в worker. */
	FormaDiagError err;
	CHECKW(!forma_diag_error_last(&err), 293, "callback error leaked into worker");
	return 0;
}

static int test_post_callback_error(void) {
	forma_diag_error_clear();
	atomic_store(&g_flushed, 0);

	SDL_Thread *worker = SDL_CreateThread(worker_post_failing, "diag-failer", NULL);
	CHECK(worker != NULL, 300, "thread create");
	wait_task_queued(g_window);
	forma_window_render(g_window);
	int status = -1;
	SDL_WaitThread(worker, &status);
	CHECK(status == 0, 301, "worker failed");

	/* Курсор UI-потока: ошибка callback'а с op дочерней операции. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 302, "callback error missing in UI cursor");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 303, "callback reason");
	CHECK(err.detail_available, 304, "detail lost");

	snap();
	FormaDiagRecord submitted, begin;
	CHECK(snap_find_last_reason(FORMA_DIAG_REASON_POST_SUBMITTED, 0, &submitted), 305, "submit missing");
	CHECK(snap_find_parent(FORMA_DIAG_REASON_POST_EXECUTION_BEGIN, submitted.op_id, &begin), 306, "BEGIN missing");
	CHECK(err.record.op_id == begin.op_id, 307, "callback error op not child op");

	char report[1024];
	size_t r = forma_diag_op_report(begin.op_id, report, sizeof report);
	CHECK(r > 0 && r < sizeof report, 308, "child op report");
	/* Контракт Result: последняя запись цепочки END (STEP) -> INCOMPLETE;
	 * ERROR-запись callback'а присутствует в теле отчёта. */
	CHECK(strstr(report, "WIDGET_ADD_FAILED") != NULL, 309, "report error body missing");
	CHECK(strstr(report, "Result: INCOMPLETE") != NULL, 310, "report result");
	return 0;
}

/* Задача-разрушитель + следующая за ней задача: drop с op постановщика. */
static void task_destroy_window(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
}

static void task_marker(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_B, 0, 88);
}

static uint64_t g_dropped_op;
static atomic_int g_dropped_flag;

static int SDLCALL worker_post_drop(void *userdata) {
	(void)userdata;
	if (!forma_window_post(g_window, task_destroy_window, NULL)) return 310;
	FormaDiagOpCtx saved = forma_diag_op_ctx();
	uint64_t op = forma_diag_op_begin();
	CHECKW(op != 0, 311, "worker op_begin");
	g_dropped_op = op;
	if (!forma_window_post(g_window, task_marker, NULL)) return 312;
	forma_diag_op_ctx_restore(saved);
	/* Флаг только после постановки ОБЕИХ задач: main видит его - значит,
	 * flush не может разминуться с маркером. */
	atomic_store(&g_dropped_flag, 1);
	return 0;
}

static int test_post_dropped_task(void) {
	forma_diag_error_clear();
	atomic_store(&g_dropped_flag, 0);

	SDL_Thread *worker = SDL_CreateThread(worker_post_drop, "diag-dropper", NULL);
	CHECK(worker != NULL, 320, "thread create");
	for (int i = 0; i < 500 && !atomic_load(&g_dropped_flag); i++) SDL_Delay(10);
	CHECK(atomic_load(&g_dropped_flag) == 1, 321, "posts never landed");
	SDL_Delay(20);
	forma_window_render(g_window);
	int status = -1;
	SDL_WaitThread(worker, &status);
	CHECK(status == 0, 322, "worker failed");

	/* destroy_pending: окно освобождается повторным destroy; journal ещё
	 * активен - drop-запись читается. */
	CHECK(forma_window_is_open(g_window) == false, 323, "window must be closing");

	snap();
	FormaDiagRecord dropped;
	CHECK(snap_find_last_reason(FORMA_DIAG_REASON_POST_TASK_DROPPED, g_dropped_op, &dropped), 324, "DROP record missing");
	/* Задача не исполнялась: её дочерней op не существует. */
	CHECK(snap_count_parent(FORMA_DIAG_REASON_POST_EXECUTION_BEGIN, g_dropped_op) == 0, 326, "dropped task executed");

	/* Ошибка курсора перед shutdown (проверка переживания ниже). */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 99);

	/* Финальное освобождение окна (deferred-контракт). */
	forma_window_destroy(g_window);
	g_window = NULL;
	g_root = NULL;
	return 0;
}

/* ---------- 6. Shutdown/restart: курсор переживает, кольцо - нет ---------- */

static int test_shutdown_restart(void) {
	/* После shutdown последнего окна: курсор жив, кольцо нет. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 340, "cursor lost after shutdown");
	CHECK(err.record.reason == FORMA_DIAG_REASON_TEST_A && err.record.value == 99, 341, "cursor reason");
	CHECK(!err.detail_available, 342, "detail must be false post-shutdown");

	char buf[512];
	CHECK(forma_diag_error_describe(buf, sizeof buf) > 0, 343, "describe post-shutdown");
	CHECK(strstr(buf, "TEST_A") && strstr(buf, "NO_DETAIL"), 344, "describe content");

	CHECK(forma_diag_journal_snapshot(g_snap, SNAP_CAP) == 0, 345, "snapshot without ring");
	CHECK(forma_diag_op_report(999, NULL, 0) == 0, 346, "op_report without ring");

	/* Restart: кольцо новое, курсор сохранён. */
	g_window = forma_test_window("diag restart");
	CHECK(g_window != NULL, 347, "restart window");
	g_root = forma_window_get_root(g_window);
	CHECK(g_root != NULL, 348, "restart root");

	CHECK(forma_diag_error_last(&err), 349, "cursor lost across restart");
	CHECK(err.record.reason == FORMA_DIAG_REASON_TEST_A, 350, "cursor reason restart");
	CHECK(!err.detail_available, 351, "old record not in new generation");

	snap();
	CHECK(g_snap_count > 0, 352, "journal dead after restart");

	/* Новая ошибка перезаписывает курсор с деталями нового поколения. */
	CHECK(!forma_widget_add(g_root, NULL), 353, "failure expected");
	CHECK(forma_diag_error_last(&err) && err.detail_available, 354, "new detail lost");
	forma_diag_error_describe(buf, sizeof buf);
	CHECK(strstr(buf, "NO_DETAIL") == NULL, 355, "NO_DETAIL on live record");

	forma_window_destroy(g_window);
	g_window = NULL;
	g_root = NULL;
	forma_diag_error_clear();
	return 0;
}

/* ---------- 7. Независимый OOM per-thread состояния ---------- */

static atomic_int g_state_hook_fail;
static atomic_int g_worker_stage;

static void *state_alloc_hook(size_t size) {
	if (atomic_load(&g_state_hook_fail) > 0) return NULL;
	return calloc(1, size);
}

static int SDLCALL worker_state_oom(void *userdata) {
	(void)userdata;
	FormaDiagError err;
#if defined(_WIN32)
	/* Первая попытка аллокации состояния отклонена хуком: деградация
	 * только этого потока. */
	CHECKW(!forma_diag_error_last(&err), 360, "degraded worker reported error");
	atomic_store(&g_worker_stage, 1);

	/* ERROR уходит в кольцо и без per-thread состояния. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_B, 0, 1);
	CHECKW(!forma_diag_error_last(&err), 361, "cursor captured without state");

	/* Хук снят: следующее обращение восстанавливает состояние. */
	for (int i = 0; i < 500 && atomic_load(&g_state_hook_fail) != 0; i++) SDL_Delay(10);
	CHECKW(!forma_diag_error_last(&err), 362, "fresh cursor must be empty");
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_C, 0, 2);
	CHECKW(forma_diag_error_last(&err) && err.record.reason == FORMA_DIAG_REASON_TEST_C, 363, "cursor dead after recovery");
#else
	/* POSIX: шов state-аллокации инертен (_Thread_local); проверяем,
	 * что запись и курсор работают из worker'а. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_C, 0, 2);
	CHECKW(forma_diag_error_last(&err) && err.record.reason == FORMA_DIAG_REASON_TEST_C, 364, "POSIX worker cursor");
#endif
	atomic_store(&g_worker_stage, 2);
	return 0;
}

static int test_state_oom_isolation(void) {
	g_window = forma_test_window("diag state oom");
	CHECK(g_window != NULL, 370, "window create");
	g_root = forma_window_get_root(g_window);

	/* Состояние main-потока создаётся ДО установки хука - хук затрагивает
	 * только worker'а. */
	FormaDiagError main_err;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 5);
	CHECK(forma_diag_error_last(&main_err), 371, "main cursor");

	atomic_store(&g_state_hook_fail, 0);
	atomic_store(&g_worker_stage, 0);
#if defined(_WIN32)
	atomic_store(&g_state_hook_fail, 1);
	forma_diag_state_alloc_hook = state_alloc_hook;
#endif

	SDL_Thread *worker = SDL_CreateThread(worker_state_oom, "diag-oomer", NULL);
	CHECK(worker != NULL, 372, "thread create");

#if defined(_WIN32)
	/* Main продолжает работать, пока worker деградирован. */
	SDL_Delay(50);
	CHECK(atomic_load(&g_worker_stage) == 1, 373, "worker did not reach degraded stage");
	CHECK(forma_diag_error_last(&main_err) && main_err.record.reason == FORMA_DIAG_REASON_TEST_A, 374, "main cursor hit by worker OOM");
	atomic_store(&g_state_hook_fail, 0);
#endif

	int status = -1;
	SDL_WaitThread(worker, &status);
#if defined(_WIN32)
	forma_diag_state_alloc_hook = NULL;
#endif
	CHECK(status == 0, 375, "worker failed");
	CHECK(atomic_load(&g_worker_stage) == 2, 376, "worker did not finish");

	/* Кольцо содержит записи worker'а. */
	snap();
	CHECK(snap_count(FORMA_DIAG_REASON_TEST_C, 0) >= 1, 377, "worker TEST_C missing");

	forma_window_destroy(g_window);
	g_window = NULL;
	g_root = NULL;
	forma_diag_error_clear();
	return 0;
}

int main(void) {
	int code;
	if ((code = test_pre_runtime_cursor())) { fprintf(stderr, "test_diag_phase2: pre_runtime FAIL %d\n", code); return code; }
	if ((code = test_off_no_side_effects())) { fprintf(stderr, "test_diag_phase2: off FAIL %d\n", code); return code; }
	if ((code = test_thread_violation())) { fprintf(stderr, "test_diag_phase2: thread_violation FAIL %d\n", code); return code; }
	if ((code = test_structural_ops())) { fprintf(stderr, "test_diag_phase2: structural FAIL %d\n", code); return code; }
	if ((code = test_post_correlation())) { fprintf(stderr, "test_diag_phase2: post_corr FAIL %d\n", code); return code; }
	if ((code = test_post_nested())) { fprintf(stderr, "test_diag_phase2: post_nested FAIL %d\n", code); return code; }
	if ((code = test_post_submit_failures())) { fprintf(stderr, "test_diag_phase2: submit_fail FAIL %d\n", code); return code; }
	if ((code = test_post_callback_error())) { fprintf(stderr, "test_diag_phase2: callback_err FAIL %d\n", code); return code; }
	if ((code = test_post_dropped_task())) { fprintf(stderr, "test_diag_phase2: dropped FAIL %d\n", code); return code; }
	if ((code = test_shutdown_restart())) { fprintf(stderr, "test_diag_phase2: shutdown_restart FAIL %d\n", code); return code; }
	if ((code = test_state_oom_isolation())) { fprintf(stderr, "test_diag_phase2: state_oom FAIL %d\n", code); return code; }
	printf("test_diag_phase2: OK\n");
	return 0;
}
