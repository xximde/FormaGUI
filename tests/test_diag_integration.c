#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

#include "core/diag/forma_diag_internal.h"

/*
 * Phase 1: интеграция Diagnostic Journal с реальными публичными API.
 *
 * Покрывает: forma_window_create (успех и отказ "runtime уже активен"),
 * forma_popup_open (реальный отказ без bounds), forma_ui_build (отказы
 * валидации и компонент-функции с откатом — primary+secondary), корреляцию
 * op_id, per-thread error_last владельца, формат/размер/усечение
 * forma_diag_op_report, детекцию TRUNCATED, forma_diag_print, поведение
 * после shutdown/restart (включая false-положительную защиту
 * detail_available) и работу уровня OFF в реальном сценарии.
 *
 * Тест white-box: линкуется с инструментированной статической копией
 * исходников (внутренний доступ к счётчикам и прямыми записями TEST для
 * управления вытеснением), но сценарии приводятся в действие публичными
 * вызовами с настоящим окном/platform backend.
 *
 * usage: test_diag_integration
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static void write_test_rec(FormaDiagKind kind, uint32_t value) {
	forma_diag_record(0, 0, kind, FORMA_DIAG_CAT_TEST, FORMA_DIAG_REASON_TEST_A, 0, value);
}

/* Записи операции op в снимке: число, первая, последняя. */
typedef struct {
	size_t count;
	const FormaDiagRecord *first;
	const FormaDiagRecord *last;
} OpRecords;

static OpRecords op_in_snapshot(const FormaDiagRecord *recs, size_t n, uint64_t op) {
	OpRecords out = {0, NULL, NULL};
	for (size_t i = 0; i < n; i++) {
		if (recs[i].op_id != op) continue;
		if (!out.first) out.first = &recs[i];
		out.last = &recs[i];
		out.count++;
	}
	return out;
}

static int snapshot_has_reason(const FormaDiagRecord *recs, size_t n, uint64_t op, uint16_t reason) {
	for (size_t i = 0; i < n; i++)
		if (recs[i].op_id == op && recs[i].reason == reason) return 1;
	return 0;
}

/* Ближайшая живая запись: seq старейшей записи кольца этой генерации.
 * Корректно, пока не было restart в течение генерации (в сценариях ниже
 * вызывается до restart'ов). */
static uint64_t oldest_live_seq(void) {
	FormaDiagStats s;
	forma_diag_stats_get(&s);
	return s.seq - s.live;
}

static FormaWindow *test_window(const char *title) {
	return forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
}

/* Снимок всех живых записей (кольцо может быть заполнено ранее). */
static size_t snapshot_all(FormaDiagRecord **out) {
	FormaDiagStats s;
	forma_diag_stats_get(&s);
	*out = malloc((s.live ? s.live : 1) * sizeof(**out));
	if (!*out) return 0;
	return forma_diag_journal_snapshot(*out, s.live);
}

/* ---------- сценарии ---------- */

static int test_pre_runtime(void) {
	/* Свежий процесс: уровень по умолчанию ERRORS, хранилища нет. */
	CHECK(forma_diag_get_level() == FORMA_DIAG_ERRORS, 1, "default ERRORS");
	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 2, "no error");
	CHECK(forma_diag_journal_snapshot(NULL, 4) == 0, 3, "snapshot no journal");
	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 0, 4, "snapshot empty");
	CHECK(forma_diag_op_report(12345, NULL, 0) == 0, 5, "report no journal");
	forma_diag_error_clear();
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_get_level() == FORMA_DIAG_FULL, 6, "set FULL");
	return 0;
}

static FormaWindow *g_window;

static int test_window_create_success(void) {
	FormaWindow *window = test_window("diag-success");
	CHECK(window != NULL, 1, "window created");
	CHECK(forma_window_is_open(window), 2, "window open");
	g_window = window;

	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n >= 1, 3, "journal alive after runtime start");

	/* STEP начала операции окна: op != 0, маркер первой записи. */
	int wi = -1;
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN) wi = (int)i;
	CHECK(wi >= 0, 4, "WINDOW_CREATE_BEGIN recorded");
	CHECK(recs[wi].op_id != 0, 5, "window op id");
	CHECK(recs[wi].category == FORMA_DIAG_CAT_LIFECYCLE, 6, "lifecycle category");
	CHECK((recs[wi].flags & FORMA_DIAG_FLAG_FIRST_OF_OP) != 0, 7, "first of op");

	/* Успешная операция не пишет ERROR. */
	for (size_t i = 0; i < n; i++)
		CHECK(recs[i].kind != FORMA_DIAG_KIND_ERROR, 8, "no errors on success");

	/* Обязательный пер-сценарий teardown невозможен (runtime один) — окно
	 * живёт до конца основного потока сценариев. */
	return 0;
}

static int test_popup_open_failure(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	FormaPopup *popup = forma_popup_create(g_window, forma_popup_config());
	CHECK(popup != NULL, 1, "popup created");
	/* bounds не заданы: реальный отказ валидации. */
	CHECK(!forma_popup_open(popup), 2, "open rejected");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 3, "error_last owner thread");
	CHECK(err.record.reason == FORMA_DIAG_REASON_POPUP_INVALID_ARGS, 4, "reason");
	CHECK(err.record.kind == FORMA_DIAG_KIND_ERROR, 5, "kind");
	CHECK(err.record.category == FORMA_DIAG_CAT_POPUP, 6, "category");
	CHECK(err.record.op_id != 0, 7, "popup op id");
	CHECK(err.detail_available, 8, "detail live");
	uint64_t op = err.record.op_id;

	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	OpRecords chain = op_in_snapshot(recs, n, op);
	CHECK(chain.count == 2, 9, "two chain records");
	CHECK(chain.first->reason == FORMA_DIAG_REASON_POPUP_OPEN_BEGIN, 10, "begin step");
	CHECK(chain.first->kind == FORMA_DIAG_KIND_STEP, 11, "step kind");
	CHECK((chain.first->flags & FORMA_DIAG_FLAG_FIRST_OF_OP) != 0, 12, "begin flagged");
	CHECK(chain.last->seq == err.record.seq, 13, "error is chain tail");

	/* Отчёт операции: полный текст, размер, согласованность. */
	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	CHECK(ret0 > 0, 14, "size query");
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 15, "report buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 16, "full write ret");
	CHECK(strlen(buf) == ret0, 17, "NUL just past data");
	CHECK(buf[ret0 - 1] == '\n', 18, "ends with newline");
	const char *expect[] = {
		"FormaGUI Diagnostic Report\n",
		"Result: POPUP_INVALID_ARGS\n",
		"  POPUP_OPEN_BEGIN\n",
		"  POPUP_INVALID_ARGS\n",
	};
	for (size_t i = 0; i < 4; i++)
		CHECK(strstr(buf, expect[i]) != NULL, (int)(20 + i), expect[i]);
	CHECK(strstr(buf, expect[2]) < strstr(buf, expect[3]), 25, "seq order");
	CHECK(strstr(buf, "(TRUNCATED)") == NULL, 26, "no truncation marker");

	/* Усечение: ret advisory, буфер всегда NUL-терминирован. */
	CHECK(forma_diag_op_report(op, buf, ret0) == ret0, 27, "small cap ret");
	CHECK(strlen(buf) == ret0 - 1 && buf[ret0 - 1] == '\0', 28, "truncated NUL-terminated");
	char one[1];
	CHECK(forma_diag_op_report(op, one, 1) == ret0, 29, "cap 1 ret");
	CHECK(one[0] == '\0', 30, "cap 1 empty");
	free(buf);

	/* Неизвестная операция — 0. */
	CHECK(forma_diag_op_report(0, NULL, 0) == 0, 31, "op 0");
	CHECK(forma_diag_op_report(0x7fffffffdeadbeefull, NULL, 0) == 0, 32, "unknown op");

	CHECK(forma_popup_destroy(popup), 33, "popup destroyed");
	return 0;
}

static int test_popup_step_filtered_at_errors(void) {
	/* Уровень ERRORS (по умолчанию production): STEP фильтруется, ERROR
	 * пишется; отчёт строится без STEP-строки. */
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	forma_diag_error_clear();

	FormaPopup *popup = forma_popup_create(g_window, forma_popup_config());
	CHECK(popup != NULL, 1, "popup created");
	CHECK(!forma_popup_open(popup), 2, "open rejected");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 3, "error_last");
	CHECK(err.record.reason == FORMA_DIAG_REASON_POPUP_INVALID_ARGS, 4, "reason");
	uint64_t op = err.record.op_id;
	CHECK(op != 0, 5, "op id still allocated at ERRORS");

	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	OpRecords chain = op_in_snapshot(recs, n, op);
	CHECK(chain.count == 1, 6, "only ERROR survives filtering");
	CHECK(chain.first->reason == FORMA_DIAG_REASON_POPUP_INVALID_ARGS, 7, "reason");

	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	CHECK(ret0 > 0, 8, "size query");
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 9, "buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 10, "report ret");
	CHECK(strstr(buf, "Result: POPUP_INVALID_ARGS\n") != NULL, 11, "result line");
	CHECK(strstr(buf, "  POPUP_OPEN_BEGIN\n") == NULL, 12, "STEP filtered from report");
	free(buf);

	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_popup_destroy(popup), 13, "popup destroyed");
	return 0;
}

static int test_truncated_after_eviction(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	FormaPopup *popup = forma_popup_create(g_window, forma_popup_config());
	CHECK(popup != NULL, 1, "popup created");
	CHECK(!forma_popup_open(popup), 2, "open rejected");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 3, "error_last");
	uint64_t op = err.record.op_id;
	uint64_t error_seq = err.record.seq;

	/* Вытесняем всё старше ERROR-записи операции (включая её BEGIN-шаг),
	 * оставляя ERROR-запись живой, но без флага FIRST_OF_OP. */
	FormaDiagStats before;
	forma_diag_stats_get(&before);
	int guard = 0;
	while (guard++ < 1000000 && oldest_live_seq() < error_seq)
		write_test_rec(FORMA_DIAG_KIND_STEP, 300);
	CHECK(guard <= 1000000, 4, "eviction loop terminated");

	FormaDiagStats after;
	forma_diag_stats_get(&after);
	CHECK(after.evicted - before.evicted == error_seq - (before.seq - before.live), 5, "exact evictions");

	/* ERROR-запись жива — курсор остаётся полным, detail доступен. */
	FormaDiagError err2;
	CHECK(forma_diag_error_last(&err2), 6, "cursor intact");
	CHECK(err2.record.seq == error_seq && err2.detail_available, 7, "detail still live");

	FormaDiagRecord *recs = malloc(FORMA_DIAG_JOURNAL_CAPACITY * sizeof(*recs));
	CHECK(recs != NULL, 8, "snapshot buffer");
	size_t n = forma_diag_journal_snapshot(recs, FORMA_DIAG_JOURNAL_CAPACITY);
	CHECK(n == FORMA_DIAG_JOURNAL_CAPACITY, 9, "ring full");
	OpRecords chain = op_in_snapshot(recs, n, op);
	CHECK(chain.count == 1, 10, "BEGIN evicted, ERROR kept");
	CHECK(chain.first->reason == FORMA_DIAG_REASON_POPUP_INVALID_ARGS, 11, "kept record");
	CHECK((chain.first->flags & FORMA_DIAG_FLAG_FIRST_OF_OP) == 0, 12, "first-of-op flag evicted");

	/* Отчёт помечает усечённую цепочку. */
	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	CHECK(ret0 > 0, 13, "size query");
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 14, "buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 15, "report ret");
	CHECK(strstr(buf, "Operation:") != NULL, 16, "operation line");
	CHECK(strstr(buf, "(TRUNCATED)") != NULL, 17, "TRUNCATED marker");
	CHECK(strstr(buf, "Result: POPUP_INVALID_ARGS\n") != NULL, 18, "result from kept record");
	CHECK(strstr(buf, "  POPUP_OPEN_BEGIN\n") == NULL, 19, "evicted step absent");
	free(buf);

	CHECK(forma_popup_destroy(popup), 20, "popup destroyed");
	free(recs);
	return 0;
}

static int test_window_create_already_active(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	/* Вторая форма при живом runtime: реальный отказ с терминальной
	 * ошибкой; исходное окно не затронуто. */
	FormaWindowConfig cfg = {.title = forma_string("diag-second"), .width = 400, .height = 300};
	FormaWindow *second = forma_window_create(&cfg);
	CHECK(second == NULL, 1, "second window rejected");
	CHECK(forma_window_is_open(g_window), 2, "first window intact");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 3, "error_last");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE, 4, "reason");
	CHECK(err.record.category == FORMA_DIAG_CAT_LIFECYCLE, 5, "category");
	CHECK(err.detail_available, 6, "detail live");
	uint64_t op = err.record.op_id;

	FormaDiagRecord *recs;
	size_t n = snapshot_all(&recs);
	CHECK(recs != NULL && n >= 2, 7, "snapshot");
	OpRecords chain = op_in_snapshot(recs, n, op);
	CHECK(chain.count == 2, 8, "begin + error");
	CHECK(chain.first->reason == FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN, 9, "begin");
	CHECK(chain.last->reason == FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE, 10, "terminal");

	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 11, "buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 12, "report ret");
	CHECK(strstr(buf, "Result: WINDOW_RUNTIME_ALREADY_ACTIVE\n") != NULL, 13, "result line");
	free(buf);
	free(recs);
	return 0;
}

static int test_ui_build_validation_failures(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	FormaUIResult result = forma_ui_build(g_window, NULL);
	CHECK(!forma_ui_ok(result), 1, "build rejected");
	CHECK(result.error == FORMA_UI_ERR_NULL, 2, "ERR_NULL");
	CHECK(result.root == NULL, 3, "no root");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 4, "error_last");
	CHECK(err.record.reason == FORMA_DIAG_REASON_UI_ERR_NULL, 5, "reason");
	CHECK(err.record.category == FORMA_DIAG_CAT_UI, 6, "category");
	CHECK(err.detail_available, 7, "detail live");
	uint64_t op = err.record.op_id;

	FormaDiagRecord *recs;
	size_t n = snapshot_all(&recs);
	CHECK(recs != NULL && n >= 2, 8, "snapshot");
	OpRecords chain = op_in_snapshot(recs, n, op);
	CHECK(chain.count == 2, 9, "begin + error");
	CHECK(chain.first->reason == FORMA_DIAG_REASON_UI_BUILD_BEGIN, 10, "begin step");
	CHECK(chain.last->reason == FORMA_DIAG_REASON_UI_ERR_NULL, 11, "terminal");

	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 12, "buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 13, "report ret");
	CHECK(strstr(buf, "Result: UI_ERR_NULL\n") != NULL, 14, "result line");
	free(buf);
	free(recs);

	/* Корень не Box/Float: отказ до создания виджетов. */
	forma_diag_error_clear();
	result = forma_ui_build(g_window, FuiLabel(.text = forma_string("not a root")));
	CHECK(!forma_ui_ok(result) && result.error == FORMA_UI_ERR_ROOT_KIND, 14, "ROOT_KIND");
	CHECK(forma_diag_error_last(&err), 15, "error_last");
	CHECK(err.record.reason == FORMA_DIAG_REASON_UI_ERR_ROOT_KIND, 16, "reason");
	CHECK(err.record.op_id != op, 17, "distinct op per build call");
	return 0;
}

static FormaUIResult diag_fail_component(FormaWidget *parent, void *userdata) {
	(void)userdata;
	return forma_ui_add(parent, NULL);
}

static const FormaUIComponent diag_fail_component_def = {diag_fail_component, NULL};

static int test_ui_build_component_rollback(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	/* Primary: отказ внутри компонент-функции; secondary: запись отката;
	 * терминальный итог операции — UI_BUILD_FAILED. */
	FormaUIResult result = forma_ui_build(g_window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		FuiChildren(FuiComponent(&diag_fail_component_def))
	));
	CHECK(!forma_ui_ok(result), 1, "build failed");
	CHECK(result.error == FORMA_UI_ERR_COMPONENT, 2, "ERR_COMPONENT");
	CHECK(result.kind == FORMA_UI_COMPONENT, 3, "kind of failed node");
	CHECK(result.root == NULL, 4, "rollback cleared root");
	CHECK(forma_window_is_open(g_window), 5, "window unaffected");

	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 6, "error_last");
	CHECK(err.record.reason == FORMA_DIAG_REASON_UI_BUILD_FAILED, 7, "terminal reason");
	CHECK(err.detail_available, 8, "detail live");
	uint64_t op = err.record.op_id;

	FormaDiagRecord *recs;
	size_t n = snapshot_all(&recs);
	CHECK(recs != NULL && n >= 5, 9, "snapshot");
	OpRecords chain = op_in_snapshot(recs, n, op);
	/* FUI-19: вложенный add — самостоятельная op с parent=сессия build;
	 * outer-цепочка: begin + component + rollback + failed. */
	CHECK(chain.count == 4, 10, "begin + component + rollback + failed");
	int inner_null = 0;
	for (size_t i = 0; i < n; i++)
		if (recs[i].reason == FORMA_DIAG_REASON_UI_ERR_NULL &&
			recs[i].parent_op_id == op && recs[i].op_id != op) { inner_null = 1; break; }
	CHECK(inner_null, 10, "inner forma_ui_add error under child op (FUI-19)");
	CHECK(snapshot_has_reason(recs, n, op, FORMA_DIAG_REASON_UI_ERR_COMPONENT), 11, "component failure");
	CHECK(snapshot_has_reason(recs, n, op, FORMA_DIAG_REASON_UI_BUILD_ROLLBACK), 12, "rollback secondary");

	/* SECONDARY — предпоследняя запись; последний ERROR — итог. */
	CHECK(chain.last->reason == FORMA_DIAG_REASON_UI_BUILD_FAILED, 13, "chain tail");
	CHECK(chain.last->kind == FORMA_DIAG_KIND_ERROR, 14, "tail kind");
	const FormaDiagRecord *rollback = chain.last - 1;
	CHECK(rollback->kind == FORMA_DIAG_KIND_SECONDARY &&
		rollback->reason == FORMA_DIAG_REASON_UI_BUILD_ROLLBACK, 15, "rollback before terminal");

	size_t ret0 = forma_diag_op_report(op, NULL, 0);
	char *buf = malloc(ret0 + 1);
	CHECK(buf != NULL, 16, "buffer");
	CHECK(forma_diag_op_report(op, buf, ret0 + 1) == ret0, 17, "report ret");
	CHECK(strstr(buf, "Result: UI_BUILD_FAILED\n") != NULL, 18, "result line");
	CHECK(strstr(buf, "  UI_BUILD_ROLLBACK") != NULL, 19, "rollback line");
	CHECK(strstr(buf, "  UI_ERR_COMPONENT") != NULL, 20, "component line");
	free(buf);
	free(recs);
	return 0;
}

static int test_diag_print(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	FILE *f = tmpfile();
	CHECK(f != NULL, 1, "tmpfile");
	forma_diag_print(f);
	rewind(f);
	char text[4096];
	size_t got = fread(text, 1, sizeof(text) - 1, f);
	text[got] = '\0';
	fclose(f);
	CHECK(got > 0, 2, "printed something");
	CHECK(strstr(text, "FormaGUI Diagnostic Journal: level=") != NULL, 3, "stats header");
	CHECK(strstr(text, "written=") != NULL, 4, "counters");
	CHECK(strstr(text, "reason=") != NULL, 5, "record lines");

	forma_diag_print(NULL); /* no-op, не падает */
	return 0;
}

static int test_shutdown_restart_integration(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 1, "cursor before destroy");
	CHECK(err.record.reason == FORMA_DIAG_REASON_UI_BUILD_FAILED, 2, "last error");
	uint64_t old_op = err.record.op_id;
	uint64_t old_seq = err.record.seq;

	/* Окно разрушено: runtime stop -> journal shutdown. */
	forma_window_destroy(g_window);
	g_window = NULL;

	/* Курсор переживает shutdown; кольцо исчезло. */
	CHECK(forma_diag_error_last(&err), 3, "cursor survives shutdown");
	CHECK(err.record.seq == old_seq && err.record.op_id == old_op, 4, "same error");
	CHECK(!err.detail_available, 5, "detail gone with ring");
	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 0, 6, "ring gone");
	CHECK(forma_diag_op_report(old_op, NULL, 0) == 0, 7, "report gone");

	/* Restart: новое окно поднимает новый journal. */
	g_window = test_window("diag-restart");
	CHECK(g_window != NULL, 8, "window re-created");

	/* Защита от ложного detail: наполняем кольцо так, чтобы наивная
	 * per-gen проверка диапазона численно накрыла old_seq; база поколения
	 * обязана отвергнуть seq чужого поколения. */
	FormaDiagStats s0;
	forma_diag_stats_get(&s0);
	uint64_t w0 = s0.written;
	int guard = 0;
	while (guard++ < 1000000) {
		forma_diag_stats_get(&s0);
		uint64_t wdelta = s0.written - w0;
		if (wdelta > old_seq && wdelta - s0.live <= old_seq) break;
		write_test_rec(FORMA_DIAG_KIND_STEP, 400);
	}
	CHECK(guard <= 1000000, 9, "range cover loop terminated");
	CHECK(forma_diag_error_last(&err) && err.record.seq == old_seq, 10, "cursor across restart");
	CHECK(!err.detail_available, 11, "no false positive across restart");

	/* Позитивный контроль: свежая ошибка жива в новом кольце. */
	write_test_rec(FORMA_DIAG_KIND_ERROR, 500);
	CHECK(forma_diag_error_last(&err), 12, "new error");
	CHECK(err.record.value == 500 && err.detail_available, 13, "fresh detail");
	forma_diag_error_clear();
	return 0;
}

static int test_off_real_scenario(void) {
	forma_diag_set_level(FORMA_DIAG_OFF);
	FormaDiagStats before;
	forma_diag_stats_get(&before);

	/* Окно при OFF создаётся и работает; диагностика не производит
	 * записей и не расходует op_id. */
	forma_window_destroy(g_window);
	g_window = test_window("diag-off");
	CHECK(g_window != NULL, 1, "window at OFF");

	FormaPopup *popup = forma_popup_create(g_window, forma_popup_config());
	CHECK(popup != NULL, 2, "popup at OFF");
	CHECK(!forma_popup_open(popup), 3, "open rejected as usual");

	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 4, "no cursor production at OFF");
	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 0, 5, "no records at OFF");
	CHECK(forma_diag_op_report(1, NULL, 0) == 0, 6, "no reports at OFF");
	FormaDiagStats after;
	forma_diag_stats_get(&after);
	CHECK(after.written == before.written && after.next_op == before.next_op, 7, "counters frozen");

	CHECK(forma_popup_destroy(popup), 8, "popup destroyed");
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_window_destroy(g_window);
	g_window = NULL;
	return 0;
}

int forma_test_entry_test_diag_integration(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int code;

	if ((code = test_pre_runtime()) != 0) failures |= (1 << 1), fprintf(stderr, "FAIL pre_runtime [%d]\n", code);
	if ((code = test_window_create_success()) != 0) failures |= (1 << 2), fprintf(stderr, "FAIL window_create_success [%d]\n", code);
	if ((code = test_popup_open_failure()) != 0) failures |= (1 << 3), fprintf(stderr, "FAIL popup_open_failure [%d]\n", code);
	if ((code = test_popup_step_filtered_at_errors()) != 0) failures |= (1 << 4), fprintf(stderr, "FAIL popup_filtered_errors [%d]\n", code);
	if ((code = test_truncated_after_eviction()) != 0) failures |= (1 << 5), fprintf(stderr, "FAIL truncated_after_eviction [%d]\n", code);
	if ((code = test_window_create_already_active()) != 0) failures |= (1 << 6), fprintf(stderr, "FAIL window_already_active [%d]\n", code);
	if ((code = test_ui_build_validation_failures()) != 0) failures |= (1 << 7), fprintf(stderr, "FAIL ui_build_validation [%d]\n", code);
	if ((code = test_ui_build_component_rollback()) != 0) failures |= (1 << 8), fprintf(stderr, "FAIL ui_build_rollback [%d]\n", code);
	if ((code = test_diag_print()) != 0) failures |= (1 << 9), fprintf(stderr, "FAIL diag_print [%d]\n", code);
	if ((code = test_shutdown_restart_integration()) != 0) failures |= (1 << 10), fprintf(stderr, "FAIL shutdown_restart [%d]\n", code);
	if ((code = test_off_real_scenario()) != 0) failures |= (1 << 11), fprintf(stderr, "FAIL off_real_scenario [%d]\n", code);

	if (failures == 0) printf("test_diag_integration: PASS\n");
	else printf("test_diag_integration: FAIL mask=0x%x\n", failures);
	return failures == 0 ? 0 : 10;
}
