#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * API-51: публичный контракт forma_window_post_with_dtor.
 *
 * - при успешной постановке владение userdata передаётся FormaGUI: dtor
 *   вызывается ровно один раз - после тела задачи либо при уничтожении
 *   очереди с невыполненной задачей;
 * - при отказе (false) dtor не вызывается: владение остаётся у вызывающего;
 * - forma_window_post (без dtor) семантику не меняет: userdata не
 *   освобождается фреймворком ни в каком пути;
 * - поток деструктора - UI-поток (вызывающий render), даже когда пост
 *   выполнен из worker-потока.
 *
 * Освобождение отслеживается счётчиками; двойной free/утечка ловятся ASan.
 */

static int g_alloc_count;
static int g_dtor_count;
static int g_run_count;
static int g_last_step; /* 1 = тело до dtor, 2 = dtor */

typedef struct {
	int tag;
} TestRequest;

static void test_task_run(FormaWindow *window, void *userdata) {
	(void)window;
	TestRequest *request = userdata;
	g_run_count++;
	g_last_step = request->tag * 10 + 1; /* тело */
}

static void test_request_dtor(void *userdata) {
	TestRequest *request = userdata;
	g_dtor_count++;
	g_last_step = request->tag * 10 + 2; /* dtor */
	free(request);
}

/* Задача, закрывающая окно: destroy_pending, освобождение - повторным
 * forma_window_destroy после возврата из render. */
static void test_task_destroy(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static TestRequest *test_request_alloc(int tag) {
	TestRequest *request = malloc(sizeof(*request));
	if (!request) return NULL;
	request->tag = tag;
	g_alloc_count++;
	return request;
}

static void test_counters_reset(void) {
	g_alloc_count = 0;
	g_dtor_count = 0;
	g_run_count = 0;
	g_last_step = 0;
}

/* 1. dtor ровно один раз после тела: исполнение в drain-фазе render. */
static int test_dtor_after_execution(void) {
	test_counters_reset();
	FormaWindow *window = test_window("post dtor exec");
	if (!window) return 1;

	TestRequest *request = test_request_alloc(1);
	if (!request) { forma_window_destroy(window); return 2; }
	if (!forma_window_post_with_dtor(window, test_task_run, test_request_dtor, request)) {
		free(request);
		forma_window_destroy(window);
		return 3;
	}
	/* До render ничего не исполняется. */
	if (g_run_count || g_dtor_count) { forma_window_destroy(window); return 4; }

	forma_window_render(window);
	if (g_run_count != 1 || g_dtor_count != 1) { forma_window_destroy(window); return 5; }
	/* Порядок: тело (tag*10+1) до dtor (tag*10+2). */
	if (g_last_step != 12) { forma_window_destroy(window); return 6; }

	/* Очередь пуста: повторный render не трогает счётчики. */
	forma_window_render(window);
	if (g_run_count != 1 || g_dtor_count != 1) { forma_window_destroy(window); return 7; }

	forma_window_destroy(window);
	return 0;
}

/* 2. dtor ровно один раз на отмене: destroy с невыполненной задачей. */
static int test_dtor_on_queue_teardown(void) {
	test_counters_reset();
	FormaWindow *window = test_window("post dtor drop");
	if (!window) return 10;

	TestRequest *request = test_request_alloc(2);
	if (!request) return 11;
	if (!forma_window_post_with_dtor(window, test_task_run, test_request_dtor, request)) {
		free(request);
		forma_window_destroy(window);
		return 12;
	}
	forma_window_destroy(window); /* очередь снимается без выполнения */
	if (g_run_count != 0) return 13;
	if (g_dtor_count != 1) return 14;
	return 0;
}

/* 3. Отказ постановки: dtor не вызывается, владение у вызывающего. */
static int test_dtor_on_rejection(void) {
	test_counters_reset();
	/* NULL window: отказ, вызывающий освобождает сам. */
	TestRequest *request = test_request_alloc(3);
	if (!request) return 20;
	if (forma_window_post_with_dtor(NULL, test_task_run, test_request_dtor, request)) return 21;
	if (g_dtor_count != 0) return 22;
	free(request);

	/* NULL task: отказ. */
	FormaWindow *window = test_window("post dtor reject");
	if (!window) return 23;
	request = test_request_alloc(3);
	if (!request) { forma_window_destroy(window); return 24; }
	if (forma_window_post_with_dtor(window, NULL, test_request_dtor, request)) {
		forma_window_destroy(window);
		return 25;
	}
	if (g_dtor_count != 0) { forma_window_destroy(window); return 26; }
	free(request);

	/* destroy_pending: задача закрывает окно из кадра (deferred), пост в
	 * закрывающееся окно отклоняется, владение остаётся у вызывающего. */
	request = test_request_alloc(3);
	if (!request) { forma_window_destroy(window); return 27; }
	if (!forma_window_post(window, test_task_destroy, NULL)) { forma_window_destroy(window); return 28; }
	forma_window_render(window);
	if (forma_window_is_open(window)) return 29;
	if (forma_window_post_with_dtor(window, test_task_run, test_request_dtor, request)) return 30;
	if (g_dtor_count != 0) return 31;
	free(request);
	/* Повторный destroy освобождает ресурсы (deferred-контракт). */
	forma_window_destroy(window);
	if (g_dtor_count != 0) return 32;
	return 0;
}

/* 4. Смешанная партия: задача-владелец закрывает окно - её dtor исполняется
 * после тела, остальные задачи партии отменяются со своими dtor. */
static void test_task_run_and_destroy(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_run_count++;
	forma_window_destroy(window);
}

static void test_nop_dtor(void *userdata) {
	(void)userdata;
	g_dtor_count++;
}

static int test_dtor_mixed_party(void) {
	test_counters_reset();
	FormaWindow *window = test_window("post dtor mixed");
	if (!window) return 40;

	/* Первая задача закроет окно; вторая владеет userdata - отменится. */
	if (!forma_window_post(window, test_task_run_and_destroy, NULL)) return 41;
	TestRequest *request = test_request_alloc(4);
	if (!request) return 42;
	if (!forma_window_post_with_dtor(window, test_task_run, test_request_dtor, request)) {
		free(request);
		forma_window_destroy(window);
		return 43;
	}
	/* Третья задача без dtor - отменяется без освобождения. */
	if (!forma_window_post(window, test_task_run, NULL)) { forma_window_destroy(window); return 44; }

	forma_window_render(window);
	if (g_run_count != 1) return 45;
	if (g_dtor_count != 1) return 46;
	/* deferred-контракт: повторный destroy освобождает окно. */
	forma_window_destroy(window);
	if (g_dtor_count != 1) return 47;
	return 0;
}

/* 5. forma_window_post без dtor: userdata не освобождается фреймворком. */
static int test_plain_post_ownership_unchanged(void) {
	test_counters_reset();
	FormaWindow *window = test_window("post plain");
	if (!window) return 50;

	TestRequest *request = test_request_alloc(5);
	if (!request) return 51;
	if (!forma_window_post(window, test_task_run, request)) { forma_window_destroy(window); return 52; }
	forma_window_render(window);
	if (g_run_count != 1 || g_dtor_count != 0) { forma_window_destroy(window); return 53; }
	free(request); /* вызывающий владеет userdata без dtor */

	/* И на отмене: destroy с невыполненной задачей без dtor - утечки нет,
	 * фреймворк не трогает userdata. */
	request = test_request_alloc(5);
	if (!request) return 54;
	if (!forma_window_post(window, test_task_run, request)) { forma_window_destroy(window); return 55; }
	forma_window_destroy(window);
	if (g_dtor_count != 0) return 56;
	free(request);
	return 0;
}

/* 6. Поток деструктора: пост из worker - тело и dtor исполняются в
 * UI-потоке (поток, вызывающий render), а не в постановщике. */
static SDL_ThreadID g_main_tid;
static bool g_dtor_on_main;

static void test_request_dtor_track_thread(void *userdata) {
	TestRequest *request = userdata;
	g_dtor_on_main = SDL_GetCurrentThreadID() == g_main_tid;
	g_dtor_count++;
	free(request);
}

static int worker_poster(void *arg) {
	FormaWindow *window = arg;
	TestRequest *request = test_request_alloc(6);
	if (request && !forma_window_post_with_dtor(window, test_task_run,
		test_request_dtor_track_thread, request))
		free(request);
	return 0;
}

static int test_dtor_runs_on_ui_thread(void) {
	test_counters_reset();
	g_dtor_on_main = false;
	g_main_tid = SDL_GetCurrentThreadID();
	FormaWindow *window = test_window("post dtor thread");
	if (!window) return 60;

	SDL_Thread *worker = SDL_CreateThread(worker_poster, "post-worker", window);
	if (!worker) return 61;

	bool drained = false;
	for (int i = 0; i < 2000 && !drained; i++) {
		forma_window_render(window);
		drained = g_run_count == 1 && g_dtor_count == 1;
		if (!drained) SDL_Delay(1);
	}
	int wait_result = 0;
	SDL_WaitThread(worker, &wait_result);
	if (!drained) { forma_window_destroy(window); return 62; }
	if (!g_dtor_on_main) { forma_window_destroy(window); return 63; }
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_window_post_dtor(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_dtor_after_execution())) { fprintf(stderr, "test_dtor_after_execution: FAIL %d\n", code); return code; }
	if ((code = test_dtor_on_queue_teardown())) { fprintf(stderr, "test_dtor_on_queue_teardown: FAIL %d\n", code); return code; }
	if ((code = test_dtor_on_rejection())) { fprintf(stderr, "test_dtor_on_rejection: FAIL %d\n", code); return code; }
	if ((code = test_dtor_mixed_party())) { fprintf(stderr, "test_dtor_mixed_party: FAIL %d\n", code); return code; }
	if ((code = test_plain_post_ownership_unchanged())) { fprintf(stderr, "test_plain_post_ownership_unchanged: FAIL %d\n", code); return code; }
	if ((code = test_dtor_runs_on_ui_thread())) { fprintf(stderr, "test_dtor_runs_on_ui_thread: FAIL %d\n", code); return code; }
	printf("test_window_post_dtor: OK\n");
	return 0;
}
