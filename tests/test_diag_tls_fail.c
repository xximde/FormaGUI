#include <stdio.h>
#include <stdlib.h>

#include <forma/forma_diag.h>
#include "core/diag/forma_diag_internal.h"

/*
 * Phase 2 (2.0.2): деградация при недоступном per-thread состоянии и
 * повторная попытка в следующей генерации runtime.
 *
 * Отказ аллокации TLS-слота (FLS на Windows) latch'ится ВНУТРИ ОДНОЙ
 * генерации runtime (без syscall-шторма на каждый вызов) и сбрасывается
 * forma_diag_runtime_init_cap — следующее поколение получает новую попытку.
 * Поэтому процесс больше не обязан завершаться после сценария отказа:
 * после shutdown + повторной init (шов снят) per-thread состояние
 * восстанавливается: error_last/error_clear/ambient работают.
 *
 * POSIX: шов TLS-аллокации инертен (_Thread_local без аллокации) —
 * Windows-ветка утверждений собрана под #if; POSIX-ветка проверяет, что
 * шов действительно ничего не ломает.
 *
 * usage: test_diag_tls_fail
 * exit: 0 = pass, >=10 = assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaPlatformTlsSlot failing_alloc(FormaPlatformTlsDtor dtor) {
	(void)dtor;
	return 0;
}

int main(void) {
	/* Шов устанавливается до первого diag-вызова процесса. */
	forma_diag_tls_alloc_hook = failing_alloc;

	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(8), 1, "init");

#if defined(_WIN32)
	/* Генерация 1: слот недоступен. Записи продолжают писаться в кольцо. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 7);
	FormaDiagRecord recs[8];
	size_t n = forma_diag_journal_snapshot(recs, 8);
	CHECK(n == 1, 2, "record written without TLS state");
	CHECK(recs[0].value == 7 && recs[0].reason == FORMA_DIAG_REASON_TEST_A, 3, "record intact");

	/* error_last/error_clear недоступны, без abort. */
	FormaDiagError err;
	CHECK(!forma_diag_error_last(&err), 4, "error_last degraded");
	forma_diag_error_clear();
	CHECK(!forma_diag_error_last(&err), 5, "clear no-op");

	/* ambient недоступен: записи остаются вне операции. */
	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 6, "ambient degraded");
	uint64_t op = forma_diag_op_begin();
	CHECK(op != 0, 7, "op id still allocated");
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 8);
	n = forma_diag_journal_snapshot(recs, 8);
	CHECK(n == 2, 8, "second record written");
	CHECK(recs[1].op_id == 0, 9, "record outside operation without ambient");
	CHECK(forma_diag_op_report(op, NULL, 0) == 0, 10, "report finds nothing for orphan op");

	forma_diag_runtime_shutdown();

	/* Генерация 2: шов снят — реальная FLS-аллокация, состояние восстанав-
	 * ливается (per-generation latch: init_cap сбрасывает отказ). */
	forma_diag_tls_alloc_hook = NULL;
	CHECK(forma_diag_runtime_init_cap(8), 11, "re-init");

	FormaDiagError err2;
	CHECK(!forma_diag_error_last(&err2), 12, "fresh generation cursor empty");

	ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 13, "ambient available again");
	uint64_t op2 = forma_diag_op_begin();
	CHECK(op2 != 0, 14, "op allocated");
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_B, 0, 3);
	CHECK(forma_diag_error_last(&err2) && err2.record.reason == FORMA_DIAG_REASON_TEST_B, 15, "cursor works after recovery");
	CHECK(err2.record.op_id == op2, 16, "ambient inherited after recovery");
	CHECK(forma_diag_op_report(op2, NULL, 0) > 0, 17, "report works after recovery");
	forma_diag_op_ctx_restore((FormaDiagOpCtx){0, 0});
#else
	/* POSIX: шов инертен — состояние доступно и с установленным швом. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TEST,
		FORMA_DIAG_REASON_TEST_A, 0, 7);
	FormaDiagRecord recs[8];
	CHECK(forma_diag_journal_snapshot(recs, 8) == 1, 2, "record written");
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err) && err.record.reason == FORMA_DIAG_REASON_TEST_A, 4, "cursor works (hook inert)");
	FormaDiagOpCtx ctx = forma_diag_op_ctx();
	CHECK(ctx.op == 0 && ctx.parent == 0, 6, "ambient works (hook inert)");
	forma_diag_runtime_shutdown();
	forma_diag_runtime_init_cap(8);
	forma_diag_error_clear();
#endif

	forma_diag_tls_alloc_hook = NULL;
	forma_diag_runtime_shutdown();
	printf("test_diag_tls_fail: PASS\n");
	return 0;
}
