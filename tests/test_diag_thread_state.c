#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

#include <SDL3/SDL.h>

#include <forma/forma_diag.h>
#include "core/diag/forma_diag_internal.h"

/*
 * Phase 1: per-thread состояние диагностики и ambient-операции.
 *
 * Покрывает: независимость error_last потоков, перезапись курсора только
 * ERROR-записями своего потока, error_clear, переживание вытеснения и
 * shutdown/restart (включая защиту от false-положительного detail_available
 * через restart), begin/restore ambient-контекста с вложенностью и
 * реентерабельным колбэком, поведение OFF, деградацию при недоступном
 * TLS-состоянии (отдельный exe test_diag_tls_fail).
 *
 * Тест white-box: линкуется с инструментированной статической копией
 * исходников; journal lifecycle контролируется напрямую, окно не создаётся.
 *
 * usage: test_diag_thread_state
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)
#define CHECKW(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "worker: %s [%d]\n", (msg), (code)); return (code); } } while (0)

static void write_rec(FormaDiagKind kind, uint16_t reason, uint32_t value) {
	forma_diag_record(0, 0, kind, FORMA_DIAG_CAT_TEST, reason, 0, value);
}

/* Индекс записи со значением value в снимке; -1 — нет. */
static int find_by_value(const FormaDiagRecord *recs, size_t n, uint32_t value) {
	for (size_t i = 0; i < n; i++)
		if (recs[i].value == value) return (int)i;
	return -1;
}

/* ---------- сценарии ---------- */

static int test_fresh_state(void) {
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	CHECK(forma_diag_get_level() == FORMA_DIAG_ERRORS, 1, "default level ERRORS");
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_get_level() == FORMA_DIAG_FULL, 2, "roundtrip FULL");

	/* Ошибки ещё не было: error_last false, clear безопасен. */
	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 4, "no error initially");
	CHECK(!forma_diag_error_last(NULL), 5, "NULL out");
	forma_diag_error_clear();
	CHECK(!forma_diag_error_last(&err), 6, "clear without error");

	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 7, "ambient empty initially");

	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

typedef struct {
	int index;
	atomic_int fail_code;
} WorkerArg;

static int SDLCALL error_worker(void *data) {
	WorkerArg *arg = (WorkerArg *)data;
	FormaDiagOpCtx saved = forma_diag_op_ctx();
	uint64_t op = forma_diag_op_begin();
	if (!op) {
		atomic_store(&arg->fail_code, 1);
		return 1;
	}
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, (uint32_t)arg->index);

	FormaDiagError err;
	if (!forma_diag_error_last(&err)) {
		atomic_store(&arg->fail_code, 2);
		return 2;
	}
	if (err.record.reason != FORMA_DIAG_REASON_TEST_A) {
		atomic_store(&arg->fail_code, 3);
		return 3;
	}
	if (err.record.value != (uint32_t)arg->index) {
		atomic_store(&arg->fail_code, 4);
		return 4;
	}
	if (err.record.op_id != op || err.record.parent_op_id != 0) {
		atomic_store(&arg->fail_code, 5);
		return 5;
	}
	if (!err.detail_available) {
		atomic_store(&arg->fail_code, 6);
		return 6;
	}
	forma_diag_op_ctx_restore(saved);
	atomic_store(&arg->fail_code, 0);
	return 0;
}

static int test_worker_error_independence(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	enum { N = 3 };
	WorkerArg args[N];
	memset(args, 0, sizeof(args));
	for (int i = 0; i < N; i++) {
		args[i].index = 10 + i;
		SDL_Thread *th = SDL_CreateThread(error_worker, "diag-worker", &args[i]);
		CHECK(th != NULL, 2, "thread create");
		SDL_WaitThread(th, NULL);
		CHECK(atomic_load(&args[i].fail_code) == 0, 3, "worker own error_last");
	}

	/* Ошибки workers не попали в курсор main-потока. */
	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 4, "main cursor untouched by workers");

	/* Op-ids workers различны и записаны в журнал. */
	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n == (size_t)N, 5, "snapshot worker records");
	for (size_t i = 0; i < n; i++)
		for (size_t j = i + 1; j < n; j++)
			CHECK(recs[i].op_id != recs[j].op_id, 6, "worker ops distinct");

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_error_overwrite_and_persist(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 10);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 2, "first error");
	CHECK(err.record.value == 10, 3, "value 10");

	/* Повторная ошибка того же потока перезаписывает курсор. */
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 11);
	CHECK(forma_diag_error_last(&err), 4, "second error");
	CHECK(err.record.value == 11, 5, "value overwritten");

	/* Не-ERROR записи курсор не трогают (успех после ошибки не очищает). */
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(FORMA_DIAG_KIND_CAUSE, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(FORMA_DIAG_KIND_INFO, FORMA_DIAG_REASON_TEST_A, 0);
	CHECK(forma_diag_error_last(&err), 6, "error persists");
	CHECK(err.record.value == 11, 7, "still value 11");

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_error_clear(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 12);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err) && err.record.value == 12, 2, "error 12");

	forma_diag_error_clear();
	CHECK(!forma_diag_error_last(&err), 3, "cleared");

	/* После clear новые ошибки работают. */
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 13);
	CHECK(forma_diag_error_last(&err) && err.record.value == 13, 4, "error after clear");

	forma_diag_error_clear();
	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_eviction_survival(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(4), 1, "init cap 4");

	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 20);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 2, "error 20");
	CHECK(err.detail_available, 3, "record live");
	uint64_t error_seq = err.record.seq;

	/* Четыре STEP-записи вытесняют ERROR (старейшую). */
	for (uint32_t i = 0; i < 4; i++) write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 100 + i);

	CHECK(forma_diag_error_last(&err), 4, "cursor survives eviction");
	CHECK(err.record.value == 20 && err.record.seq == error_seq, 5, "full copy intact");
	CHECK(!err.detail_available, 6, "detail gone after eviction");

	/* В кольце записи больше нет. */
	FormaDiagRecord recs[8];
	size_t n = forma_diag_journal_snapshot(recs, 8);
	CHECK(n == 4, 7, "ring holds 4 steps");
	CHECK(find_by_value(recs, n, 20) < 0, 8, "error record evicted");

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_shutdown_restart_cursor(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);

	/* Курсор от предыдущего сценария (value 20, вытеснен) доступен после
	 * shutdown. */
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 1, "cursor survives shutdown");
	CHECK(err.record.value == 20, 2, "same error");
	CHECK(!err.detail_available, 3, "no ring after shutdown");

	CHECK(forma_diag_runtime_init_cap(4), 4, "restart");
	CHECK(forma_diag_error_last(&err), 5, "cursor survives restart");
	CHECK(!err.detail_available, 6, "detail still false");
	uint64_t old_seq = err.record.seq;

	/* Защита от ложного detail: заполняем кольцо так, чтобы наивная
	 * per-gen проверка диапазона численно накрыла old_seq (кумулятивный
	 * seq прошлого поколения); база поколения обязана отвергнуть его. */
	FormaDiagStats s0;
	forma_diag_stats_get(&s0);
	uint64_t w0 = s0.written;
	int guard = 0;
	while (guard++ < 1000000) {
		forma_diag_stats_get(&s0);
		uint64_t wdelta = s0.written - w0; /* записей с момента re-init */
		if (wdelta > old_seq && wdelta - s0.live <= old_seq) break;
		write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 200);
	}
	CHECK(guard <= 1000000, 7, "range cover loop terminated");
	CHECK(forma_diag_error_last(&err) && err.record.seq == old_seq, 8, "cursor intact");
	CHECK(!err.detail_available, 9, "slot check rejects foreign-generation seq");

	/* Позитивный контроль: свежая ошибка жива в кольце. */
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 21);
	CHECK(forma_diag_error_last(&err), 10, "new error");
	CHECK(err.record.value == 21 && err.detail_available, 11, "fresh detail available");

	forma_diag_error_clear();
	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_ambient_ops(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	/* Вне операции записи имеют op_id == 0. */
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 1);

	FormaDiagOpCtx saved0 = forma_diag_op_ctx();
	CHECK(saved0.op == 0 && saved0.parent == 0, 2, "ambient empty");
	uint64_t op_a = forma_diag_op_begin();
	CHECK(op_a != 0, 3, "op A allocated");
	FormaDiagOpCtx saved_a = forma_diag_op_ctx();
	CHECK(saved_a.op == op_a && saved_a.parent == 0, 4, "ambient (A, 0)");
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 2);

	/* Реентерабельный колбэк: собственная операция B под родителем A. */
	uint64_t op_b = forma_diag_op_begin();
	CHECK(op_b != 0 && op_b != op_a, 5, "op B allocated");
	FormaDiagOpCtx saved_b = forma_diag_op_ctx();
	CHECK(saved_b.op == op_b && saved_b.parent == op_a, 6, "ambient (B, A)");
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 3);

	/* Восстановление на уровень A: записи колбэка не уносят ambient. */
	forma_diag_op_ctx_restore(saved_a);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 4);

	forma_diag_op_ctx_restore(saved0);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 5);

	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n == 5, 7, "five records");
	int r1 = find_by_value(recs, n, 2);
	int r2 = find_by_value(recs, n, 3);
	int r3 = find_by_value(recs, n, 4);
	int r4 = find_by_value(recs, n, 5);
	CHECK(r1 >= 0 && r2 >= 0 && r3 >= 0 && r4 >= 0, 8, "markers found");
	CHECK(recs[r1].op_id == op_a && recs[r1].parent_op_id == 0, 9, "R1 op A");
	CHECK((recs[r1].flags & FORMA_DIAG_FLAG_FIRST_OF_OP) != 0, 10, "R1 first of op");
	CHECK(recs[r2].op_id == op_b && recs[r2].parent_op_id == op_a, 11, "R2 child of A");
	CHECK((recs[r2].flags & FORMA_DIAG_FLAG_FIRST_OF_OP) != 0, 12, "R2 first of B");
	CHECK(recs[r3].op_id == op_a && recs[r3].parent_op_id == 0, 13, "R3 back on A");
	CHECK(recs[r4].op_id == 0 && recs[r4].parent_op_id == 0, 14, "R4 outside ops");

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_wrapper_early_return(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	/* Обёртка с ранним отказом impl: ERROR наследует op, restore в
	 * единственной точке возвращает прежний ambient. */
	FormaDiagOpCtx saved0 = forma_diag_op_ctx();
	uint64_t op_c = forma_diag_op_begin();
	CHECK(op_c != 0, 2, "op C allocated");
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 30);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 3, "error recorded");
	CHECK(err.record.op_id == op_c, 4, "cursor carries op C");
	forma_diag_op_ctx_restore(saved0);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 31);

	/* Частичная вложенность: begin D, begin E, откат к уровню D. */
	uint64_t op_d = forma_diag_op_begin();
	CHECK(op_d != 0, 5, "op D allocated");
	FormaDiagOpCtx saved_d = forma_diag_op_ctx();
	uint64_t op_e = forma_diag_op_begin();
	CHECK(op_e != 0 && op_e != op_d, 6, "op E allocated");
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 32);
	forma_diag_op_ctx_restore(saved_d);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 33);
	forma_diag_op_ctx_restore(saved0);

	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n == 4, 7, "four records");
	int r31 = find_by_value(recs, n, 31);
	int r32 = find_by_value(recs, n, 32);
	int r33 = find_by_value(recs, n, 33);
	CHECK(r31 >= 0 && r32 >= 0 && r33 >= 0, 8, "markers found");
	CHECK(recs[r31].op_id == 0, 9, "post-restore record outside ops");
	CHECK(recs[r32].op_id == op_e && recs[r32].parent_op_id == op_d, 10, "R32 op E child of D");
	CHECK(recs[r33].op_id == op_d && recs[r33].parent_op_id == 0, 11, "R33 op D");

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

static int test_off_thread_state(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(64), 1, "init");

	/* Курсор и кольцо, накопленные до OFF. */
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 30);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 42);
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err) && err.record.value == 30, 2, "cursor pre-OFF");

	forma_diag_set_level(FORMA_DIAG_OFF);
	FormaDiagStats before;
	forma_diag_stats_get(&before);

	/* OFF: записи не создаются, op_id не расходуются, ambient не трогается. */
	CHECK(forma_diag_op_begin() == 0, 3, "OFF begin 0");
	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 4, "OFF ctx empty");
	forma_diag_op_ctx_restore(ctx);
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 40);
	write_rec(FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 41);

	FormaDiagStats after;
	forma_diag_stats_get(&after);
	CHECK(after.written == before.written && after.seq == before.seq, 5, "no production at OFF");
	CHECK(after.next_op == before.next_op, 6, "op counter untouched");

	/* error_last/error_clear обслуживают состояние, накопленное до OFF. */
	CHECK(forma_diag_error_last(&err) && err.record.value == 30, 7, "pre-OFF cursor served");
	forma_diag_error_clear();
	CHECK(!forma_diag_error_last(&err), 8, "clear works at OFF");

	/* Чтение кольца, накопленного до OFF, работает. */
	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(find_by_value(recs, n, 42) >= 0, 9, "pre-OFF ring readable");

	forma_diag_set_level(FORMA_DIAG_FULL);
	write_rec(FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 50);
	CHECK(forma_diag_error_last(&err) && err.record.value == 50, 10, "production resumed");
	forma_diag_error_clear();

	forma_diag_runtime_shutdown();
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	return 0;
}

int forma_test_entry_test_diag_thread_state(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int code;

	if ((code = test_fresh_state()) != 0) failures |= (1 << 1), fprintf(stderr, "FAIL fresh_state [%d]\n", code);
	if ((code = test_worker_error_independence()) != 0) failures |= (1 << 2), fprintf(stderr, "FAIL worker_independence [%d]\n", code);
	if ((code = test_error_overwrite_and_persist()) != 0) failures |= (1 << 3), fprintf(stderr, "FAIL overwrite_persist [%d]\n", code);
	if ((code = test_error_clear()) != 0) failures |= (1 << 4), fprintf(stderr, "FAIL error_clear [%d]\n", code);
	if ((code = test_eviction_survival()) != 0) failures |= (1 << 5), fprintf(stderr, "FAIL eviction_survival [%d]\n", code);
	if ((code = test_shutdown_restart_cursor()) != 0) failures |= (1 << 6), fprintf(stderr, "FAIL shutdown_restart_cursor [%d]\n", code);
	if ((code = test_ambient_ops()) != 0) failures |= (1 << 7), fprintf(stderr, "FAIL ambient_ops [%d]\n", code);
	if ((code = test_wrapper_early_return()) != 0) failures |= (1 << 8), fprintf(stderr, "FAIL wrapper_early_return [%d]\n", code);
	if ((code = test_off_thread_state()) != 0) failures |= (1 << 9), fprintf(stderr, "FAIL off_thread_state [%d]\n", code);

	if (failures == 0) printf("test_diag_thread_state: PASS\n");
	else printf("test_diag_thread_state: FAIL mask=0x%x\n", failures);
	return failures == 0 ? 0 : 10;
}
