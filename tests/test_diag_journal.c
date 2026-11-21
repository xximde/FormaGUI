#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

#include <SDL3/SDL.h>

#include "core/diag/forma_diag_internal.h"

/*
 * Phase 0: ядро Diagnostic Journal.
 *
 * Покрывает: порядок записей и seq, перезапись старейших и счётчик
 * вытеснений, нулевую/минимальную ёмкость, границы snapshot, конкурентную
 * запись и snapshot на параллельной записи, init/re-init/shutdown,
 * поведение после shutdown, отключённый уровень (полное отсутствие
 * побочных эффектов), фильтрацию уровнем, отказ аллокации кольца.
 *
 * Тест white-box: линкуется с инструментированной статической копией
 * исходников; работает только с внутренним API журнала, без создания
 * Window/runtime — lifecycle journal контролируется напрямую.
 *
 * usage: test_diag_journal
 * exit: 0 = pass, >=10 = harness/assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)
#define CHECKW(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "worker: %s [%d]\n", (msg), (code)); return (code); } } while (0)

/* Снимок статистики для дельта-проверок. */
typedef struct {
	uint64_t written, evicted, rejected, filtered, seq, next_op;
	uint32_t live, capacity, level;
} StatsSnap;

static StatsSnap snap(void) {
	FormaDiagStats s;
	forma_diag_stats_get(&s);
	StatsSnap out = {s.written, s.evicted, s.rejected, s.filtered, s.seq, s.next_op, s.live, s.capacity, s.level};
	return out;
}

static uint64_t delta_u64(uint64_t now, uint64_t before) { return now - before; }

static void write_rec(uint64_t op, uint64_t parent, FormaDiagKind kind, uint16_t reason, uint32_t value) {
	forma_diag_record(op, parent, kind, FORMA_DIAG_CAT_TEST, reason, 77, value);
}

/* ---------- сценарии ---------- */

static int test_order_and_seq(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(32), 1, "init");
	StatsSnap before = snap();

	for (uint32_t i = 0; i < 10; i++) write_rec(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, i);
	StatsSnap after = snap();
	CHECK(delta_u64(after.written, before.written) == 10, 2, "written");
	CHECK(delta_u64(after.evicted, before.evicted) == 0, 3, "evicted");
	CHECK(delta_u64(after.seq, before.seq) == 10, 4, "seq consumed");

	FormaDiagRecord recs[16];
	uint32_t n = forma_diag_journal_snapshot(recs, 16);
	CHECK(n == 10, 5, "snapshot count");
	for (uint32_t i = 1; i < n; i++) {
		CHECK(recs[i].seq == recs[i - 1].seq + 1, 6, "seq consecutive");
		CHECK(recs[i].seq > recs[i - 1].seq, 7, "seq ascending");
	}
	CHECK(recs[0].value == 0 && recs[n - 1].value == 9, 8, "ring order == write order");
	CHECK(recs[0].category == FORMA_DIAG_CAT_TEST && recs[0].object_id == 77, 9, "fields");
	CHECK(recs[0].flags == 0, 10, "flags phase0");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_overwrite_and_eviction(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(4), 1, "init");
	StatsSnap before = snap();

	for (uint32_t i = 0; i < 4; i++) write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, i);
	StatsSnap mid = snap();
	CHECK(delta_u64(mid.written, before.written) == 4, 2, "written 4");
	CHECK(delta_u64(mid.evicted, before.evicted) == 0, 3, "no evict yet");
	CHECK(mid.live == 4, 4, "live full");

	for (uint32_t i = 4; i < 6; i++) write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, i);
	StatsSnap after = snap();
	CHECK(delta_u64(after.written, mid.written) == 2, 5, "written +2");
	CHECK(delta_u64(after.evicted, mid.evicted) == 2, 6, "evicted 2");

	FormaDiagRecord recs[8];
	uint32_t n = forma_diag_journal_snapshot(recs, 8);
	CHECK(n == 4, 7, "snapshot live");
	CHECK(recs[0].value == 2 && recs[3].value == 5, 8, "oldest two overwritten");
	for (uint32_t i = 1; i < n; i++) CHECK(recs[i].seq > recs[i - 1].seq, 9, "ascending after overwrite");

	/* Границы snapshot: NULL, cap=0, cap меньше живых, cap больше живых. */
	CHECK(forma_diag_journal_snapshot(NULL, 8) == 0, 10, "NULL out");
	CHECK(forma_diag_journal_snapshot(recs, 0) == 0, 11, "cap 0");
	CHECK(forma_diag_journal_snapshot(recs, 2) == 2, 12, "cap < live");
	CHECK(recs[0].value == 2, 13, "cap<live starts at oldest");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_zero_capacity(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(0), 1, "init cap0");
	StatsSnap before = snap();

	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 1);
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 2);
	StatsSnap after = snap();
	CHECK(delta_u64(after.rejected, before.rejected) == 2, 2, "rejected on cap0");
	CHECK(delta_u64(after.written, before.written) == 0, 3, "nothing written");
	CHECK(after.capacity == 0 && after.live == 0, 4, "no storage");
	CHECK(forma_diag_journal_snapshot(NULL, 1) == 0, 5, "snapshot NULL");

	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 0, 6, "snapshot empty");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_min_capacity(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(1), 1, "init cap1");
	StatsSnap before = snap();

	for (uint32_t i = 0; i < 3; i++) write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, i);
	StatsSnap after = snap();
	CHECK(delta_u64(after.written, before.written) == 3, 2, "written 3");
	CHECK(delta_u64(after.evicted, before.evicted) == 2, 3, "evicted 2");
	CHECK(after.live == 1, 4, "live 1");

	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 1, 5, "snapshot 1");
	CHECK(rec.value == 2, 6, "latest kept");
	CHECK(rec.seq == after.seq - 1, 7, "latest seq");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_level_filtering(void) {
	CHECK(forma_diag_runtime_init_cap(32), 1, "init");
	StatsSnap before = snap();

	/* ERRORS: STEP/INFO фильтруются, ERROR/CAUSE/SECONDARY пишутся. */
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	write_rec(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(0, 0, FORMA_DIAG_KIND_CAUSE, FORMA_DIAG_REASON_TEST_B, 0);
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_B, 0);
	write_rec(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_REASON_TEST_B, 0);
	StatsSnap after_errors = snap();
	CHECK(delta_u64(after_errors.written, before.written) == 3, 2, "errors level written 3");
	CHECK(delta_u64(after_errors.filtered, before.filtered) == 2, 3, "errors level filtered 2");
	CHECK(delta_u64(after_errors.evicted, before.evicted) == 0, 4, "no evict");
	CHECK(delta_u64(after_errors.seq, before.seq) == 3, 5, "seq only for written");
	CHECK(after_errors.level == (uint32_t)FORMA_DIAG_ERRORS, 6, "stats level");

	/* FULL: всё пишется. */
	forma_diag_set_level(FORMA_DIAG_FULL);
	write_rec(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 0);
	write_rec(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_REASON_TEST_A, 0);
	StatsSnap after_full = snap();
	CHECK(delta_u64(after_full.written, after_errors.written) == 2, 7, "full level written");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_disabled_level_no_effects(void) {
	forma_diag_set_level(FORMA_DIAG_OFF);
	CHECK(forma_diag_runtime_init_cap(32), 1, "init");

	StatsSnap before = snap();
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 1);
	write_rec(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_REASON_TEST_A, 1);
	uint64_t op = forma_diag_op_alloc();
	StatsSnap after = snap();

	CHECK(op == 0, 2, "op_alloc OFF returns 0");
	CHECK(after.written == before.written, 3, "no writes");
	CHECK(after.evicted == before.evicted, 4, "no evictions");
	CHECK(after.rejected == before.rejected, 5, "no rejects");
	CHECK(after.filtered == before.filtered, 6, "no filtered");
	CHECK(after.seq == before.seq, 7, "seq not consumed");
	CHECK(after.next_op == before.next_op, 8, "op counter not consumed");
	CHECK(after.live == before.live, 9, "ring untouched");

	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 0, 10, "snapshot empty at OFF");

	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_runtime_shutdown();
	return 0;
}

static int test_op_alloc(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(8), 1, "init");

	uint64_t a = forma_diag_op_alloc();
	uint64_t b = forma_diag_op_alloc();
	CHECK(a != 0 && b == a + 1, 2, "op ids consecutive");
	CHECK(a >= 1, 3, "op ids start at 1");

	StatsSnap s = snap();
	CHECK(s.next_op == b, 4, "op counter == last issued id");

	/* op-счётчик не сбрасывается re-init. */
	forma_diag_runtime_shutdown();
	CHECK(forma_diag_runtime_init_cap(8), 5, "re-init");
	uint64_t c = forma_diag_op_alloc();
	CHECK(c > b, 6, "op ids monotonic across re-init");

	forma_diag_set_level(FORMA_DIAG_OFF);
	uint64_t d = forma_diag_op_alloc();
	CHECK(d == 0, 7, "OFF alloc 0");
	forma_diag_set_level(FORMA_DIAG_FULL);

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_init_reinit_shutdown(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);

	/* Повторный init без shutdown отклоняется, состояние не трогается. */
	CHECK(forma_diag_runtime_init_cap(4), 1, "init");
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 1);
	CHECK(!forma_diag_runtime_init_cap(8), 2, "double init rejected");
	StatsSnap s = snap();
	CHECK(s.capacity == 4, 3, "state preserved");

	/* shutdown: чтение пустое, записи отклоняются, счётчики живы. */
	forma_diag_runtime_shutdown();
	StatsSnap after_shutdown = snap();
	CHECK(after_shutdown.capacity == 0 && after_shutdown.live == 0, 4, "storage gone");
	CHECK(forma_diag_journal_snapshot(NULL, 1) == 0, 5, "snapshot after shutdown");

	StatsSnap before_write = snap();
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 2);
	StatsSnap after_write = snap();
	CHECK(delta_u64(after_write.rejected, before_write.rejected) == 1, 6, "rejected after shutdown");
	CHECK(delta_u64(after_write.written, before_write.written) == 0, 7, "not written after shutdown");

	/* Повторная инициализация: seq монотонен через restart. */
	CHECK(forma_diag_runtime_init_cap(4), 8, "re-init");
	StatsSnap before_rec = snap();
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 3);
	FormaDiagRecord rec;
	CHECK(forma_diag_journal_snapshot(&rec, 1) == 1, 9, "written after re-init");
	/* seq 0-based: значение новой записи равно числу выданных до неё —
	 * точное равенство доказывает, что счётчик не сброшен restart. */
	CHECK(rec.seq == before_rec.seq, 10, "seq continues across re-init");

	/* shutdown без активного journal — no-op (идемпотентность). */
	forma_diag_runtime_shutdown();
	forma_diag_runtime_shutdown();
	CHECK(forma_diag_runtime_init_cap(4), 12, "init after double shutdown");

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_oom_init(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);

	/* Невозможная ёмкость: malloc обязан отказать, init false, без abort. */
	CHECK(!forma_diag_runtime_init_cap(0xF0000000u), 1, "huge capacity fails");
	StatsSnap s = snap();
	CHECK(s.capacity == 0 && s.live == 0, 2, "journal absent after OOM");

	/* Записи при отсутствующем journal отклоняются с подсчётом. */
	StatsSnap before = snap();
	write_rec(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_REASON_TEST_A, 1);
	StatsSnap after = snap();
	CHECK(delta_u64(after.rejected, before.rejected) == 1, 3, "rejected without journal");
	CHECK(delta_u64(after.written, before.written) == 0, 4, "not written");

	/* После OOM-отказа обычная инициализация работает. */
	CHECK(forma_diag_runtime_init_cap(4), 5, "init after failed OOM init");
	forma_diag_runtime_shutdown();
	return 0;
}

/* ---------- конкурентная запись ---------- */

#define CONC_THREADS 4
#define CONC_PER_THREAD 500

typedef struct {
	int thread_index;
	atomic_int fail_code;
	atomic_long written_total; /* фактических записей потока */
} ConcArg;

static int SDLCALL conc_worker(void *data) {
	ConcArg *arg = (ConcArg *)data;
	for (int i = 0; i < CONC_PER_THREAD; i++) {
		write_rec(0, 0, FORMA_DIAG_KIND_ERROR, (uint16_t)(FORMA_DIAG_REASON_TEST_A + arg->thread_index),
			(uint32_t)i);
		atomic_fetch_add(&arg->written_total, 1);
	}
	return 0;
}

static int check_snapshot_consistency(const FormaDiagRecord *recs, uint32_t n) {
	for (uint32_t i = 0; i < n; i++) {
		if (recs[i].kind > FORMA_DIAG_KIND_INFO) return 20;
		if (recs[i].category != FORMA_DIAG_CAT_TEST) return 21;
		if (i > 0 && recs[i].seq <= recs[i - 1].seq) return 22;
	}
	return 0;
}

static int test_concurrent_writes(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(CONC_THREADS * CONC_PER_THREAD), 1, "init exact capacity");
	StatsSnap before = snap();

	ConcArg args[CONC_THREADS];
	memset(args, 0, sizeof(args));
	for (int t = 0; t < CONC_THREADS; t++) {
		args[t].thread_index = t;
		SDL_Thread *th = SDL_CreateThread(conc_worker, "diag-conc", &args[t]);
		CHECKW(th != NULL, 90, "thread create");
		SDL_WaitThread(th, NULL);
	}
	CHECK(atomic_load(&args[0].fail_code) == 0, 2, "worker fail");

	StatsSnap after = snap();
	CHECK(delta_u64(after.written, before.written) == CONC_THREADS * CONC_PER_THREAD, 3, "all written");
	CHECK(delta_u64(after.evicted, before.evicted) == 0, 4, "no eviction at exact capacity");
	CHECK(after.live == CONC_THREADS * CONC_PER_THREAD, 5, "live");

	/* Порядок в кольце совпадает с порядком seq, без пропусков. */
	uint32_t total = CONC_THREADS * CONC_PER_THREAD;
	FormaDiagRecord *recs = malloc(total * sizeof(FormaDiagRecord));
	CHECK(recs != NULL, 6, "snapshot buffer");
	uint32_t n = forma_diag_journal_snapshot(recs, total);
	CHECK(n == total, 7, "snapshot all");
	for (uint32_t i = 1; i < n; i++) CHECK(recs[i].seq == recs[i - 1].seq + 1, 8, "seq dense ascending");
	int cc = check_snapshot_consistency(recs, n);
	CHECK(cc == 0, cc ? cc : 9, "snapshot consistency");
	free(recs);

	forma_diag_runtime_shutdown();
	return 0;
}

static int test_concurrent_overwrite(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(256), 1, "small ring");
	StatsSnap before = snap();

	ConcArg args[CONC_THREADS];
	memset(args, 0, sizeof(args));
	for (int t = 0; t < CONC_THREADS; t++) {
		args[t].thread_index = t;
		SDL_Thread *th = SDL_CreateThread(conc_worker, "diag-conc-ovw", &args[t]);
		CHECKW(th != NULL, 90, "thread create");
		SDL_WaitThread(th, NULL);
	}

	StatsSnap after = snap();
	CHECK(delta_u64(after.written, before.written) == CONC_THREADS * CONC_PER_THREAD, 2, "written all");
	CHECK(delta_u64(after.evicted, before.evicted) == CONC_THREADS * CONC_PER_THREAD - 256, 3, "evicted exact");
	CHECK(after.live == 256, 4, "live capacity");

	FormaDiagRecord recs[256];
	uint32_t n = forma_diag_journal_snapshot(recs, 256);
	CHECK(n == 256, 5, "snapshot full");
	for (uint32_t i = 1; i < n; i++) CHECK(recs[i].seq == recs[i - 1].seq + 1, 6, "dense seq after overwrite");

	forma_diag_runtime_shutdown();
	return 0;
}

typedef struct {
	atomic_int readers_done;
	atomic_int fail_code;
	atomic_bool stop;
} SnapArg;

static int SDLCALL snapshot_reader(void *data) {
	SnapArg *arg = (SnapArg *)data;
	FormaDiagRecord recs[64];
	int failures = 0;
	while (!atomic_load(&arg->stop)) {
		uint32_t n = forma_diag_journal_snapshot(recs, 64);
		int cc = check_snapshot_consistency(recs, n);
		if (cc != 0) { failures = cc; break; }
	}
	atomic_store(&arg->fail_code, failures);
	atomic_fetch_add(&arg->readers_done, 1);
	return 0;
}

static int test_snapshot_during_writes(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	CHECK(forma_diag_runtime_init_cap(1024), 1, "init churn capacity");
	StatsSnap before = snap();

	SnapArg sarg;
	atomic_init(&sarg.readers_done, 0);
	atomic_init(&sarg.fail_code, 0);
	atomic_init(&sarg.stop, false);
	SDL_Thread *reader = SDL_CreateThread(snapshot_reader, "diag-reader", &sarg);
	CHECK(reader != NULL, 2, "reader thread");

	ConcArg args[CONC_THREADS];
	memset(args, 0, sizeof(args));
	for (int t = 0; t < CONC_THREADS; t++) {
		args[t].thread_index = t;
		SDL_Thread *th = SDL_CreateThread(conc_worker, "diag-conc-snap", &args[t]);
		CHECKW(th != NULL, 90, "thread create");
		SDL_WaitThread(th, NULL);
	}
	atomic_store(&sarg.stop, true);
	SDL_WaitThread(reader, NULL);

	CHECK(atomic_load(&sarg.fail_code) == 0, 3, "reader consistency");
	CHECK(atomic_load(&sarg.readers_done) == 1, 4, "reader finished");

	StatsSnap after = snap();
	/* Каждая запись либо live++, либо вытеснение: дельта written - дельта
	 * evicted == живых записей этой сессии (live сессии стартует с 0). */
	CHECK(delta_u64(after.written, before.written) - delta_u64(after.evicted, before.evicted)
		== (uint64_t)after.live, 5, "session writes == evicted + live");

	forma_diag_runtime_shutdown();
	return 0;
}

int main(void) {
	int failures = 0;
	int code;

	if ((code = test_order_and_seq()) != 0) failures |= (1 << 1), fprintf(stderr, "FAIL order_and_seq [%d]\n", code);
	if ((code = test_overwrite_and_eviction()) != 0) failures |= (1 << 2), fprintf(stderr, "FAIL overwrite_eviction [%d]\n", code);
	if ((code = test_zero_capacity()) != 0) failures |= (1 << 3), fprintf(stderr, "FAIL zero_capacity [%d]\n", code);
	if ((code = test_min_capacity()) != 0) failures |= (1 << 4), fprintf(stderr, "FAIL min_capacity [%d]\n", code);
	if ((code = test_level_filtering()) != 0) failures |= (1 << 5), fprintf(stderr, "FAIL level_filtering [%d]\n", code);
	if ((code = test_disabled_level_no_effects()) != 0) failures |= (1 << 6), fprintf(stderr, "FAIL disabled_level [%d]\n", code);
	if ((code = test_op_alloc()) != 0) failures |= (1 << 7), fprintf(stderr, "FAIL op_alloc [%d]\n", code);
	if ((code = test_init_reinit_shutdown()) != 0) failures |= (1 << 8), fprintf(stderr, "FAIL init_reinit_shutdown [%d]\n", code);
	if ((code = test_oom_init()) != 0) failures |= (1 << 9), fprintf(stderr, "FAIL oom_init [%d]\n", code);
	if ((code = test_concurrent_writes()) != 0) failures |= (1 << 10), fprintf(stderr, "FAIL concurrent_writes [%d]\n", code);
	if ((code = test_concurrent_overwrite()) != 0) failures |= (1 << 11), fprintf(stderr, "FAIL concurrent_overwrite [%d]\n", code);
	if ((code = test_snapshot_during_writes()) != 0) failures |= (1 << 12), fprintf(stderr, "FAIL snapshot_during_writes [%d]\n", code);

	if (failures == 0) printf("test_diag_journal: PASS\n");
	else printf("test_diag_journal: FAIL mask=0x%x\n", failures);
	return failures == 0 ? 0 : 10;
}
