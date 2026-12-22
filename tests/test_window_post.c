#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * T1/E1 (этап II): потокобезопасная очередь задач и блокирующее ожидание.
 *
 * - forma_window_post из рабочего потока ставит задачу; задача выполняется
 *   в UI-потоке в начале следующего render, FIFO-порядок сохраняется.
 * - post без render НЕ выполняет задачу (очередь ждёт кадра).
 * - post будит forma_window_wait_event: блокирующее ожидание (без
 *   регулярных просыпающихся) завершается по задаче из другого потока
 *   значительно раньше timeout; пост в том же потоке будит мгновенно.
 * - Отказы: NULL-аргументы, пост в окно с destroy_pending.
 * - Пустая очередь + отсутствие событий: wait_event с коротким таймаутом
 *   возвращает false, не крутится (по времени замера).
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render.
 */

static int g_task_order[8];
static int g_task_count;

static void forma_test_task_record(FormaWindow *window, void *userdata) {
	(void)window;
	g_task_order[g_task_count] = (int)(intptr_t)userdata;
	g_task_count++;
}

/* Задача, закрывающая окно: destroy_pending, освобождение — повторным
 * forma_window_destroy после возврата из render. */
static void forma_test_task_destroy(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
}

/* Задача, выполняемая из worker-потока через post. */
static int SDLCALL forma_test_worker_post(void *userdata) {
	FormaWindow *window = userdata;
	SDL_Delay(100);
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)7)) return 1;
	return 0;
}

static FormaWindow *forma_test_window(const char *title) {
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

/* ---------- 1. FIFO-порядок и привязка к кадру ---------- */

static int test_post_fifo_frame_bound(void) {
	FormaWindow *window = forma_test_window("post fifo");
	if (!window) return 1;

	g_task_count = 0;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1) ||
		!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)2) ||
		!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)3)) {
		forma_window_destroy(window);
		return 2;
	}

	/* Без render задача не выполняется. */
	if (g_task_count != 0) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	if (g_task_count != 3) { forma_window_destroy(window); return 4; }
	if (g_task_order[0] != 1 || g_task_order[1] != 2 || g_task_order[2] != 3) {
		forma_window_destroy(window);
		return 5;
	}

	/* Очередь пуста: следующий render задач не добавляет. */
	forma_window_render(window);
	if (g_task_count != 3) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. post из рабочего потока будит блокирующее ожидание ---------- */

static int test_post_wakes_wait(void) {
	FormaWindow *window = forma_test_window("post wake");
	if (!window) return 10;

	/* Кадры до ожидания: сливаем события инициализации окна. P12 держит
	 * needs_render у кадров с raw-событиями — wait_event вернул бы true
	 * мгновенно по флагу control-frame, а не по задаче worker'а. */
	for (int i = 0; i < 64; i++) {
		forma_window_render(window);
		if (!window->needs_render) break;
	}
	if (window->needs_render) { forma_window_destroy(window); return 11; }

	g_task_count = 0;
	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_post, "forma-test-worker", window);
	if (!worker) { forma_window_destroy(window); return 12; }

	/* Блокирующее ожидание без регулярных просыпающихся: FOREVER-вызов
	 * завершается по wakeup задачи либо (недетерминированно) по фоновым
	 * событиям ОС — потому цикл до наблюдения задачи, замер общий.
	 * Таймаут 5 с на вызов — предохранитель вместо зависания, если
	 * wakeup сломан; подчинённый, слабый wakeup дал бы либо false
	 * (code 13), либо возврат заметно позже 100 мс сна worker'а. */
	Uint64 start = SDL_GetPerformanceCounter();
	bool task_seen = false;
	int code = 0;
	for (;;) {
		if (!forma_window_wait_event(window, 5000)) { code = 13; break; }
		forma_window_render(window);
		if (g_task_count == 1 && g_task_order[0] == 7) { task_seen = true; break; }
		Uint64 iter_ms = (Uint64)((double)(SDL_GetPerformanceCounter() - start) *
			1000.0 / (double)SDL_GetPerformanceFrequency());
		if (iter_ms > 4000) { code = 14; break; }
	}
	Uint64 elapsed_ms = (Uint64)((double)(SDL_GetPerformanceCounter() - start) *
		1000.0 / (double)SDL_GetPerformanceFrequency());

	if (!code && !task_seen) code = 15;
	/* Задача постится после 100 мс сна worker'а — наблюдение раньше
	 * невозможно; без будящего wakeup'а тест ловил бы таймаут (13) или
	 * многосекундную задержку опроса (14). */
	if (!code && elapsed_ms < 50) code = 16;
	if (!code && elapsed_ms > 5000) code = 17;

	if (code) { SDL_WaitThread(worker, NULL); forma_window_destroy(window); return code; }

	int worker_status = 0;
	SDL_WaitThread(worker, &worker_status);
	if (worker_status != 0) { forma_window_destroy(window); return 18; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. post в своём потоке будит wait немедленно ---------- */

static int test_post_same_thread_wakes(void) {
	FormaWindow *window = forma_test_window("post same thread");
	if (!window) return 20;

	g_task_count = 0;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)5)) {
		forma_window_destroy(window);
		return 21;
	}

	/* Задача в очереди будит ожидание без таймаута. */
	if (!forma_window_wait_event(window, FORMA_WINDOW_WAIT_FOREVER)) {
		forma_window_destroy(window);
		return 22;
	}
	forma_window_render(window);
	if (g_task_count != 1 || g_task_order[0] != 5) { forma_window_destroy(window); return 23; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. тихое окно: wait_event не крутится ---------- */

static int test_wait_quiet_timeout(void) {
	FormaWindow *window = forma_test_window("post quiet");
	if (!window) return 30;
	/* Слив кадра инициализации до чистого кадра (P12 control-frame). */
	for (int i = 0; i < 64; i++) {
		forma_window_render(window);
		if (!window->needs_render) break;
	}
	if (window->needs_render) { forma_window_destroy(window); return 34; }

	Uint64 start = SDL_GetPerformanceCounter();
	bool woke = forma_window_wait_event(window, 120);
	Uint64 elapsed_ms = (Uint64)((double)(SDL_GetPerformanceCounter() - start) *
		1000.0 / (double)SDL_GetPerformanceFrequency());

	if (woke) { forma_window_destroy(window); return 31; }
	/* Ожидание реально спит: возврат не раньше ~половины таймаута и без
	 * длительного перегруза. */
	if (elapsed_ms < 60) { forma_window_destroy(window); return 32; }
	if (elapsed_ms > 2000) { forma_window_destroy(window); return 33; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. отказы: NULL-аргументы и destroy_pending ---------- */

static int test_post_rejections(void) {
	FormaWindow *window = forma_test_window("post reject");
	if (!window) return 40;

	if (forma_window_post(NULL, forma_test_task_record, NULL)) { forma_window_destroy(window); return 41; }
	if (forma_window_post(window, NULL, NULL)) { forma_window_destroy(window); return 42; }

	/* destroy_pending: задача уничтожает окно из кадра (отложенно),
	 * пост в закрывающееся окно отклоняется. */
	if (!forma_window_post(window, forma_test_task_destroy, NULL)) { forma_window_destroy(window); return 43; }
	forma_window_render(window);
	if (forma_window_is_open(window)) return 44;
	if (forma_window_post(window, forma_test_task_record, NULL)) return 45;
	/* Повторный destroy освобождает ресурсы (deferred-контракт). */
	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. несколько producers: per-producer FIFO ---------- */

#define FORMA_TEST_PRODUCERS 3
#define FORMA_TEST_PRODUCER_POSTS 20

typedef struct {
	FormaWindow *window;
	int producer;
} FormaTestWorker;

static int g_producer_seen[FORMA_TEST_PRODUCERS + 1];

static void forma_test_task_sequenced(FormaWindow *window, void *userdata) {
	(void)window;
	int tag = (int)(intptr_t)userdata;
	int producer = tag / 10000;
	int seq = tag % 10000;
	/* FIFO в пределах producer: seq строго растёт. */
	if (g_producer_seen[producer] >= seq) g_task_count = -1000000; /* флаг нарушения */
	g_producer_seen[producer] = seq;
	g_task_count++;
}

static int SDLCALL forma_test_worker_sequenced(void *userdata) {
	FormaTestWorker *w = userdata;
	for (int i = 1; i <= FORMA_TEST_PRODUCER_POSTS; i++)
		if (!forma_window_post(w->window, forma_test_task_sequenced,
			(void *)(intptr_t)(w->producer * 10000 + i))) return 1;
	return 0;
}

static int test_post_multi_producer_fifo(void) {
	FormaWindow *window = forma_test_window("post multi producer");
	if (!window) return 50;

	g_task_count = 0;
	memset(g_producer_seen, 0, sizeof(g_producer_seen));
	SDL_Thread *workers[FORMA_TEST_PRODUCERS];
	FormaTestWorker args[FORMA_TEST_PRODUCERS];
	for (int i = 0; i < FORMA_TEST_PRODUCERS; i++) {
		args[i].window = window;
		args[i].producer = i + 1;
		workers[i] = SDL_CreateThread(forma_test_worker_sequenced, "forma-test-producer", &args[i]);
		if (!workers[i]) {
			for (int j = 0; j < i; j++) SDL_WaitThread(workers[j], NULL);
			forma_window_destroy(window);
			return 51;
		}
	}
	for (int i = 0; i < FORMA_TEST_PRODUCERS; i++) {
		int status = -1;
		SDL_WaitThread(workers[i], &status);
		if (status != 0) { forma_window_destroy(window); return 52; }
	}
	/* Все посты завершены до render: очередь содержит все задачи. */
	forma_window_render(window);
	if (g_task_count != FORMA_TEST_PRODUCERS * FORMA_TEST_PRODUCER_POSTS) {
		forma_window_destroy(window);
		return 53;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. стресс: producers постят во время активного render ---------- */

#define FORMA_TEST_STRESS_POSTS 500

static int SDLCALL forma_test_worker_stress(void *userdata) {
	FormaTestWorker *w = userdata;
	for (int i = 1; i <= FORMA_TEST_STRESS_POSTS; i++) {
		if (!forma_window_post(w->window, forma_test_task_sequenced,
			(void *)(intptr_t)(w->producer * 10000 + i))) return 1;
		if (i % 25 == 0) SDL_Delay(1);
	}
	return 0;
}

static int test_post_stress_concurrent_render(void) {
	FormaWindow *window = forma_test_window("post stress");
	if (!window) return 60;

	g_task_count = 0;
	memset(g_producer_seen, 0, sizeof(g_producer_seen));
	SDL_Thread *workers[2];
	FormaTestWorker args[2];
	for (int i = 0; i < 2; i++) {
		args[i].window = window;
		args[i].producer = i + 1;
		workers[i] = SDL_CreateThread(forma_test_worker_stress, "forma-test-stress", &args[i]);
		if (!workers[i]) {
			for (int j = 0; j < i; j++) SDL_WaitThread(workers[j], NULL);
			forma_window_destroy(window);
			return 61;
		}
	}

	/* UI-поток рендерит непрерывно, пока producers постят: пары
	 * post/render и post/flush под нагрузкой. */
	const int total_expected = 2 * FORMA_TEST_STRESS_POSTS;
	Uint64 start = SDL_GetTicks();
	int code = 0;
	while (g_task_count < total_expected) {
		forma_window_render(window);
		if (g_task_count < 0) { code = 62; break; } /* нарушение per-producer FIFO */
		if (SDL_GetTicks() - start > 30000) { code = 63; break; }
	}
	for (int i = 0; i < 2; i++) {
		int status = -1;
		SDL_WaitThread(workers[i], &status);
		if (!code && status != 0) code = 64;
	}
	/* Досливаем хвост после join. */
	while (!code && g_task_count < total_expected) {
		forma_window_render(window);
		if (g_task_count < 0) { code = 62; break; }
		if (SDL_GetTicks() - start > 30000) { code = 63; break; }
	}
	if (!code && g_task_count != total_expected) code = 65;

	forma_window_destroy(window);
	return code;
}

/* ---------- 8. shutdown с отложенными задачами и повторное окно ---------- */

static int test_post_shutdown_pending(void) {
	g_task_count = 0;
	FormaWindow *window = forma_test_window("post shutdown");
	if (!window) return 70;

	/* Пять задач без render: destroy без выполнения, без утечки узлов. */
	for (int i = 0; i < 5; i++)
		if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)(i + 1))) {
			forma_window_destroy(window);
			return 71;
		}
	forma_window_destroy(window);
	if (g_task_count != 0) return 72;

	/* Runtime единственный: после destroy новое окно работает штатно. */
	window = forma_test_window("post shutdown 2");
	if (!window) return 73;
	g_task_count = 0;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1)) {
		forma_window_destroy(window);
		return 74;
	}
	forma_window_render(window);
	if (g_task_count != 1 || g_task_order[0] != 1) { forma_window_destroy(window); return 75; }
	forma_window_destroy(window);

	/* Повторные циклы create/post/render/destroy. Runtime допускает
	 * единственное живое окно — предыдущее уже уничтожено. */
	for (int cycle = 0; cycle < 8; cycle++) {
		FormaWindow *w = forma_test_window("post repeat");
		if (!w) return 76;
		g_task_count = 0;
		if (!forma_window_post(w, forma_test_task_record, (void *)(intptr_t)(cycle + 1))) {
			forma_window_destroy(w);
			return 77;
		}
		forma_window_render(w);
		if (g_task_count != 1 || g_task_order[0] != cycle + 1) { forma_window_destroy(w); return 78; }
		forma_window_destroy(w);
	}

	return 0;
}

/* ---------- 9. задача в render-фазе: цепочка и подписка ---------- */

static FormaWindow *g_chain_window;
static void forma_test_task_chained(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_task_count++;
	/* Пост из выполняющейся задачи: flush уже снял очередь, задача
	 * уходит на следующий кадр. */
	(void)forma_window_post(window, forma_test_task_record, (void *)(intptr_t)99);
}

static FormaSubscription g_sub;
static void forma_test_handler_post(FormaEvent *event, void *userdata) {
	(void)event;
	(void)forma_window_post(g_chain_window, forma_test_task_record, userdata);
}

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = false;
	SDL_PushEvent(&event);
}

static int test_post_during_render(void) {
	FormaWindow *window = forma_test_window("post during render");
	if (!window) return 80;

	/* Цепочка: задача A постит B; B не выполняется в том же flush. */
	g_task_count = 0;
	if (!forma_window_post(window, forma_test_task_chained, NULL)) { forma_window_destroy(window); return 81; }
	forma_window_render(window);
	if (g_task_count != 1) { forma_window_destroy(window); return 82; }
	forma_window_render(window);
	/* chained не пишет order; record(99) записан вторым элементом. */
	if (g_task_count != 2 || g_task_order[1] != 99) { forma_window_destroy(window); return 83; }

	/* Пост из колбэка dispatch (window-level KEY_DOWN): flush этого кадра
	 * уже прошёл, задача выполняется в следующем. */
	g_task_count = 0;
	g_chain_window = window;
	g_sub = forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_handler_post, (void *)(intptr_t)7);
	if (!g_sub) { forma_window_destroy(window); return 84; }
	forma_test_push_key(SDLK_A, SDL_KMOD_NONE, true);
	forma_test_push_key(SDLK_A, SDL_KMOD_NONE, false);
	forma_window_render(window);
	if (g_task_count != 0) { forma_window_destroy(window); return 85; }
	forma_window_render(window);
	if (g_task_count != 1 || g_task_order[0] != 7) { forma_window_destroy(window); return 86; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. задача видит удалённый виджет ---------- */

static void forma_test_task_delete(FormaWindow *window, void *userdata) {
	(void)window;
	forma_widget_delete((FormaWidget *)userdata);
}

static FormaWidget *g_found_widget;
static void forma_test_task_find(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_found_widget = forma_window_find_widget(window, "victim");
	g_task_count++;
}

static int test_post_destroyed_widget_target(void) {
	FormaWindow *window = forma_test_window("post dead widget");
	if (!window) return 90;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *victim = forma_input_create(window, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f), .name = forma_string("victim")
	));
	if (!victim || !forma_widget_add(root, victim)) { forma_window_destroy(window); return 91; }
	forma_window_render(window);

	g_task_count = 0;
	g_found_widget = NULL;
	if (!forma_window_post(window, forma_test_task_delete, victim) ||
		!forma_window_post(window, forma_test_task_find, NULL)) {
		forma_window_destroy(window);
		return 92;
	}
	forma_window_render(window);
	if (g_task_count != 1) { forma_window_destroy(window); return 93; }
	/* T3: задачи исполняются до открытия кадра, вне mutation scope -
	 * delete из задачи немедленный, как мутация между кадрами: имя снято,
	 * find второй задачи возвращает NULL (вторая задача обращается только
	 * по имени - UAF на освободившийся указатель нет). */
	if (g_found_widget != NULL) { forma_window_destroy(window); return 94; }
	/* Имя отсутствует и после возврата из render. */
	if (forma_window_find_widget(window, "victim")) { forma_window_destroy(window); return 95; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. отказ выделения узла очереди ---------- */

static void *forma_test_alloc_fail(size_t size) {
	(void)size;
	return NULL;
}

static int test_post_failed_alloc(void) {
	FormaWindow *window = forma_test_window("post alloc fail");
	if (!window) return 100;

	g_task_count = 0;
	forma_window_task_alloc_hook = forma_test_alloc_fail;
	bool posted = forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1);
	forma_window_task_alloc_hook = NULL;
	if (posted) { forma_window_destroy(window); return 101; }

	/* Очередь не затронута: штатный пост работает. */
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1)) {
		forma_window_destroy(window);
		return 102;
	}
	forma_window_render(window);
	if (g_task_count != 1 || g_task_order[0] != 1) { forma_window_destroy(window); return 103; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_window_post(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_post_fifo_frame_bound())) { fprintf(stderr, "test_post_fifo_frame_bound: FAIL %d\n", code); return code; }
	if ((code = test_post_wakes_wait())) { fprintf(stderr, "test_post_wakes_wait: FAIL %d\n", code); return code; }
	if ((code = test_post_same_thread_wakes())) { fprintf(stderr, "test_post_same_thread_wakes: FAIL %d\n", code); return code; }
	if ((code = test_wait_quiet_timeout())) { fprintf(stderr, "test_wait_quiet_timeout: FAIL %d\n", code); return code; }
	if ((code = test_post_rejections())) { fprintf(stderr, "test_post_rejections: FAIL %d\n", code); return code; }
	if ((code = test_post_multi_producer_fifo())) { fprintf(stderr, "test_post_multi_producer_fifo: FAIL %d\n", code); return code; }
	if ((code = test_post_stress_concurrent_render())) { fprintf(stderr, "test_post_stress_concurrent_render: FAIL %d\n", code); return code; }
	if ((code = test_post_shutdown_pending())) { fprintf(stderr, "test_post_shutdown_pending: FAIL %d\n", code); return code; }
	if ((code = test_post_during_render())) { fprintf(stderr, "test_post_during_render: FAIL %d\n", code); return code; }
	if ((code = test_post_destroyed_widget_target())) { fprintf(stderr, "test_post_destroyed_widget_target: FAIL %d\n", code); return code; }
	if ((code = test_post_failed_alloc())) { fprintf(stderr, "test_post_failed_alloc: FAIL %d\n", code); return code; }
	printf("test_window_post: OK\n");
	return 0;
}
