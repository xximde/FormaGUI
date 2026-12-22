#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Runtime ownership: admission, закрепление владельца, reset после shutdown.
 *
 * Форма допуска: CAS(IDLE->BOOTSTRAP) — единственная точка старта. К windows-
 * create из конкурентных потоков успешен ровно один, остальные получают
 * отказ без ожидания и без обращения к platform-состоянию. Владелец
 * закрепляется при успешном создании окна, сбрасывается только полным
 * shutdown; перенос владельца отсутствует.
 */

#define ROUNDS 8
#define THREADS 8

typedef struct {
	SDL_Mutex *mutex;
	SDL_Condition *arrived;
	SDL_Condition *release;
	int arrived_count;
	int release_flag;
} RaceSync;

typedef struct {
	atomic_int result;      /* 0 — отказ, 1 — создано */
	atomic_int destroyed;   /* окно уничтожено из потока-владельца */
	RaceSync *sync;
	FormaWindow *window;
} Attempt;

static int attempt_fn(void *data) {
	Attempt *attempt = (Attempt *)data;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("race"), .width = 120, .height = 100
	));
	if (!window) return 0;
	atomic_store(&attempt->result, 1);
	/* Владелец окна — этот поток: destroy отсюда же. */
	forma_window_destroy(window);
	atomic_store(&attempt->destroyed, 1);
	return 0;
}

/* Барьерная гонка: окно победителя живёт до release — runtime активен на
 * протяжении всей гонки, отказы лузеров происходят против ACTIVE, а не
 * против IDLE после мгновенного shutdown победителя (Astra finding 7). */
static int attempt_hold_fn(void *data) {
	Attempt *attempt = (Attempt *)data;
	RaceSync *sync = attempt->sync;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("race"), .width = 120, .height = 100
	));
	SDL_LockMutex(sync->mutex);
	if (window) {
		atomic_store(&attempt->result, 1);
		attempt->window = window;
	}
	sync->arrived_count++;
	SDL_BroadcastCondition(sync->arrived);
	while (!sync->release_flag)
		SDL_WaitCondition(sync->release, sync->mutex);
	SDL_UnlockMutex(sync->mutex);
	if (window) {
		forma_window_destroy(window);
		atomic_store(&attempt->destroyed, 1);
	}
	return 0;
}

static int owner_probe_fn(void *data) {
	int *seen = (int *)data;
	*seen = forma_runtime_is_owner_thread() ? 1 : 0;
	return 0;
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

/* До создания окна runtime неактивен и владельца нет. */
static int test_owner_before_runtime(void) {
	CHECK(forma_runtime_is_owner_thread() == false, 1, "owner before runtime");

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("owner"), .width = 200, .height = 150
	));
	CHECK(window != NULL, 2, "window create");
	CHECK(forma_runtime_is_owner_thread() == true, 3, "owner not pinned after create");

	/* Чужой поток не владелец. */
	int seen = -1;
	SDL_Thread *probe = SDL_CreateThread(owner_probe_fn, "owner-probe", &seen);
	CHECK(probe != NULL, 4, "thread create");
	SDL_WaitThread(probe, NULL);
	CHECK(seen == 0, 5, "foreign thread reported as owner");

	forma_window_destroy(window);
	CHECK(forma_runtime_is_owner_thread() == false, 6, "owner not reset after shutdown");
	printf("OK owner pinned at create, foreign thread rejected, reset at shutdown\n");
	return 0;
}

/* Повторное создание runtime после полного shutdown предыдущего. */
static int test_runtime_recreation(void) {
	for (int round = 0; round < 3; round++) {
		FormaWindow *window = forma_window_create(forma_window_config(
			.title = forma_string("recreate"), .width = 200, .height = 150
		));
		CHECK(window != NULL, 1, "window create");
		CHECK(forma_runtime_is_owner_thread() == true, 2, "owner not pinned");
		forma_window_destroy(window);
		CHECK(forma_runtime_is_owner_thread() == false, 3, "runtime not reset");
	}
	printf("OK runtime recreated after shutdown\n");
	return 0;
}

/* Конкурентный bootstrap: из THREADS одновременных forma_window_create
 * успешен ровно один, остальные отклонены без ожидания; все попытки
 * фиксируются до release (runtime активен), shutdown — после. */
static int test_concurrent_admission(void) {
	Attempt attempts[THREADS];
	SDL_Thread *threads[THREADS];
	RaceSync sync = {0};

	sync.mutex = SDL_CreateMutex();
	sync.arrived = SDL_CreateCondition();
	sync.release = SDL_CreateCondition();
	CHECK(sync.mutex != NULL && sync.arrived != NULL && sync.release != NULL, 5, "sync primitives");

	for (int round = 0; round < ROUNDS; round++) {
		SDL_LockMutex(sync.mutex);
		sync.arrived_count = 0;
		sync.release_flag = 0;
		SDL_UnlockMutex(sync.mutex);
		for (int i = 0; i < THREADS; i++) {
			atomic_init(&attempts[i].result, 0);
			atomic_init(&attempts[i].destroyed, 0);
			attempts[i].sync = &sync;
			attempts[i].window = NULL;
		}
		for (int i = 0; i < THREADS; i++) {
			threads[i] = SDL_CreateThread(attempt_hold_fn, "admission", &attempts[i]);
			CHECK(threads[i] != NULL, 1, "thread create");
		}

		SDL_LockMutex(sync.mutex);
		while (sync.arrived_count < THREADS)
			SDL_WaitCondition(sync.arrived, sync.mutex);
		SDL_UnlockMutex(sync.mutex);

		int created = 0;
		FormaWindow *winner = NULL;
		for (int i = 0; i < THREADS; i++) {
			if (atomic_load(&attempts[i].result)) {
				created++;
				winner = attempts[i].window;
			}
		}
		CHECK(created == 1, 2, "more than one runtime admitted");
		/* is_open — guarded API: from the main thread it is forbidden; the open flag is read directly
		 * (synchronized by the barrier mutex, the write happened before arrived). */
		CHECK(winner != NULL && winner->open, 3, "winner window closed before release");

		SDL_LockMutex(sync.mutex);
		sync.release_flag = 1;
		SDL_BroadcastCondition(sync.release);
		SDL_UnlockMutex(sync.mutex);

		int destroyed = 0;
		for (int i = 0; i < THREADS; i++) {
			SDL_WaitThread(threads[i], NULL);
			destroyed += atomic_load(&attempts[i].destroyed);
		}
		CHECK(destroyed == 1, 4, "winner window not destroyed by owner thread");
		CHECK(forma_runtime_is_owner_thread() == false, 5, "runtime not idle after round");
	}
	SDL_DestroyCondition(sync.arrived);
	SDL_DestroyCondition(sync.release);
	SDL_DestroyMutex(sync.mutex);
	printf("OK concurrent admission: exactly one winner per round, active until release\n");
	return 0;
}

/* Конкурентный bootstrap при живом окне: активный runtime не даёт пере-допуск. */
static int test_concurrent_admission_while_active(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("active"), .width = 200, .height = 150
	));
	CHECK(window != NULL, 1, "window create");

	Attempt attempts[THREADS];
	SDL_Thread *threads[THREADS];
	for (int i = 0; i < THREADS; i++) {
		atomic_init(&attempts[i].result, 0);
		atomic_init(&attempts[i].destroyed, 0);
		threads[i] = SDL_CreateThread(attempt_fn, "admission-active", &attempts[i]);
		CHECK(threads[i] != NULL, 2, "thread create");
	}
	int created = 0;
	for (int i = 0; i < THREADS; i++) {
		SDL_WaitThread(threads[i], NULL);
		created += atomic_load(&attempts[i].result);
	}
	CHECK(created == 0, 3, "second runtime admitted while active");
	CHECK(forma_window_is_open(window) == true, 4, "active window broken by admission race");

	forma_window_destroy(window);
	printf("OK no admission while runtime active\n");
	return 0;
}

int forma_test_entry_test_runtime_ownership(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_owner_before_runtime())) return code;
	if ((code = test_runtime_recreation())) return code;
	if ((code = test_concurrent_admission())) return code;
	if ((code = test_concurrent_admission_while_active())) return code;
	printf("test_runtime_ownership: OK\n");
	return 0;
}
