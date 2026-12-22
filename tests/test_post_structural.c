#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * T3: структурные мутации из posted-задач (forma_window_post).
 *
 * Задачи исполняются в начале forma_window_render до открытия кадра:
 * render_depth == 0 и mutation_scope не активен, поэтому forma_widget_add/
 * delete, forma_ui_add/build и forma_window_set_root из задач разрешены
 * штатными гейтами. Проверяется:
 *
 * - post из рабочего потока: create+add, delete, forma_ui_add, forma_ui_build;
 * - FIFO партии, включая задачи, поставленные из других posted-задач;
 * - пост из колбэка dispatch: исполнение следующей партией, без рекурсии
 *   (само-постящаяся задача ограничена одним исполнением на кадр);
 * - forma_window_destroy из задачи откладывается (destroy_pending):
 *   остаток партии пропускается, повторный destroy освобождает окно;
 * - структурные мутации из колбэков dispatch по-прежнему отклоняются;
 * - прямые структурные вызовы из чужого потока по-прежнему отклоняются.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render.
 */

static int g_order[8];
static int g_order_count;

static void forma_test_task_record(FormaWindow *window, void *userdata) {
	(void)window;
	if (g_order_count < 8) g_order[g_order_count] = (int)(intptr_t)userdata;
	g_order_count++;
}

static void forma_test_task_add_label(FormaWindow *window, void *userdata) {
	(void)userdata;
	FormaWidget *root = forma_window_get_root(window);
	if (!root) return;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("posted"), .name = forma_string("posted_label")));
	if (label) forma_widget_add(root, label);
}

static FormaWidget *g_found;
static void forma_test_task_find(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_found = forma_window_find_widget(window, "victim");
}

static void forma_test_task_delete_widget(FormaWindow *window, void *userdata) {
	(void)window;
	forma_widget_delete((FormaWidget *)userdata);
}

static bool g_ui_add_ok;
static void forma_test_task_ui_add(FormaWindow *window, void *userdata) {
	(void)userdata;
	FormaWidget *root = forma_window_get_root(window);
	if (!root) return;
	FormaUIResult r = forma_ui_add(root, FuiLabel(
		.text = forma_string("ui-added"), .name = forma_string("ui_label")));
	g_ui_add_ok = forma_ui_ok(r);
}

static bool g_ui_build_ok;
static FormaWidget *g_built_root;
static void forma_test_task_ui_build(FormaWindow *window, void *userdata) {
	(void)userdata;
	FormaUIResult r = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.name = forma_string("built_root"),
		.out = &g_built_root,
		FuiChildren(
			FuiLabel(
				.text = forma_string("built"), .name = forma_string("built_label")))));
	g_ui_build_ok = forma_ui_ok(r);
}

static void forma_test_task_poster(FormaWindow *window, void *userdata) {
	forma_test_task_record(window, userdata);
	/* Пост из выполняющейся задачи: уходит на следующую партию. */
	(void)forma_window_post(window, forma_test_task_record, (void *)(intptr_t)9);
}

static void forma_test_task_destroy(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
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

/* ---------- 1. рабочий поток: create + add виджета ---------- */

static int SDLCALL forma_test_worker_add(void *userdata) {
	FormaWindow *window = userdata;
	SDL_Delay(30);
	if (!forma_window_post(window, forma_test_task_add_label, NULL)) return 1;
	return 0;
}

static int test_post_worker_add(void) {
	FormaWindow *window = forma_test_window("post structural add");
	if (!window) return 100;

	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_add, "forma-test-add", window);
	if (!worker) { forma_window_destroy(window); return 101; }

	/* Блокирующее ожидание завершается по wakeup поста; задача исполняется
	 * UI-потоком в drain-фазе следующего render. */
	int code = 0;
	while (!code && forma_window_is_open(window)) {
		if (!forma_window_wait_event(window, 5000)) { code = 102; break; }
		forma_window_render(window);
		if (forma_window_find_widget(window, "posted_label")) break;
	}
	int status = -1;
	SDL_WaitThread(worker, &status);
	if (!code && status != 0) code = 103;
	if (!code && !forma_window_find_widget(window, "posted_label")) code = 104;
	if (!code) {
		/* Мутация видна traversal того же кадра: bounds актуальны. */
		FormaRect rect;
		if (!forma_widget_get_bounds(forma_window_find_widget(window, "posted_label"), &rect)) code = 105;
		else if (rect.width <= 0.0f || rect.height <= 0.0f) code = 106;
	}

	forma_window_destroy(window);
	return code;
}

/* ---------- 2. рабочий поток: delete виджета ---------- */

static int SDLCALL forma_test_worker_delete(void *userdata) {
	struct { FormaWindow *window; FormaWidget *widget; } *args = userdata;
	SDL_Delay(30);
	if (!forma_window_post(args->window, forma_test_task_delete_widget, args->widget)) return 1;
	return 0;
}

static int test_post_worker_delete(void) {
	FormaWindow *window = forma_test_window("post structural delete");
	if (!window) return 110;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *victim = forma_label_create(window, forma_label_config(
		.text = forma_string("victim"), .name = forma_string("victim")));
	if (!victim || !forma_widget_add(root, victim)) { forma_window_destroy(window); return 111; }
	forma_window_render(window);

	struct { FormaWindow *window; FormaWidget *widget; } args = { window, victim };
	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_delete, "forma-test-delete", &args);
	if (!worker) { forma_window_destroy(window); return 112; }
	int status = -1;
	SDL_WaitThread(worker, &status);
	if (status != 0) { forma_window_destroy(window); return 113; }

	/* Задача follow-up в той же партии обращается по имени: delete из задачи
	 * немедленный (вне mutation scope), имя снято до её исполнения. */
	g_found = (FormaWidget *)(intptr_t)1;
	if (!forma_window_post(window, forma_test_task_find, NULL)) { forma_window_destroy(window); return 114; }
	forma_window_render(window);
	if (g_found != NULL) { forma_window_destroy(window); return 115; }
	if (forma_window_find_widget(window, "victim")) { forma_window_destroy(window); return 116; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. рабочий поток: forma_ui_add ---------- */

static int SDLCALL forma_test_worker_ui_add(void *userdata) {
	FormaWindow *window = userdata;
	SDL_Delay(30);
	if (!forma_window_post(window, forma_test_task_ui_add, NULL)) return 1;
	return 0;
}

static int test_post_worker_ui_add(void) {
	FormaWindow *window = forma_test_window("post ui add");
	if (!window) return 120;

	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_ui_add, "forma-test-ui-add", window);
	if (!worker) { forma_window_destroy(window); return 121; }
	int status = -1;
	SDL_WaitThread(worker, &status);
	if (status != 0) { forma_window_destroy(window); return 122; }

	g_ui_add_ok = false;
	forma_window_render(window);
	if (!g_ui_add_ok) { forma_window_destroy(window); return 123; }
	if (!forma_window_find_widget(window, "ui_label")) { forma_window_destroy(window); return 124; }
	forma_window_render(window);
	if (!forma_window_find_widget(window, "ui_label")) { forma_window_destroy(window); return 125; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. рабочий поток: forma_ui_build (замена root) ---------- */

static int SDLCALL forma_test_worker_ui_build(void *userdata) {
	FormaWindow *window = userdata;
	SDL_Delay(30);
	if (!forma_window_post(window, forma_test_task_ui_build, NULL)) return 1;
	return 0;
}

static int test_post_worker_ui_build(void) {
	FormaWindow *window = forma_test_window("post ui build");
	if (!window) return 130;

	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_ui_build, "forma-test-ui-build", window);
	if (!worker) { forma_window_destroy(window); return 131; }
	int status = -1;
	SDL_WaitThread(worker, &status);
	if (status != 0) { forma_window_destroy(window); return 132; }

	g_ui_build_ok = false;
	g_built_root = NULL;
	forma_window_render(window);
	if (!g_ui_build_ok || !g_built_root) { forma_window_destroy(window); return 133; }
	if (forma_window_get_root(window) != g_built_root) { forma_window_destroy(window); return 134; }
	if (!forma_window_find_widget(window, "built_label")) { forma_window_destroy(window); return 135; }
	forma_window_render(window);
	if (!forma_window_find_widget(window, "built_label")) { forma_window_destroy(window); return 136; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. FIFO, включая posted-из-posted ---------- */

static int test_post_fifo_posted_from_posted(void) {
	FormaWindow *window = forma_test_window("post fifo chain");
	if (!window) return 140;

	g_order_count = 0;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1) ||
		!forma_window_post(window, forma_test_task_poster, (void *)(intptr_t)2) ||
		!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)3)) {
		forma_window_destroy(window);
		return 141;
	}

	forma_window_render(window);
	if (g_order_count != 3 || g_order[0] != 1 || g_order[1] != 2 || g_order[2] != 3) {
		forma_window_destroy(window);
		return 142;
	}
	/* Задача, поставленная из задачи, исполняется следующей партией после
	 * всех задач своей - FIFO без рекурсии. */
	forma_window_render(window);
	if (g_order_count != 4 || g_order[3] != 9) { forma_window_destroy(window); return 143; }
	forma_window_render(window);
	if (g_order_count != 4) { forma_window_destroy(window); return 144; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. пост из колбэка: следующая партия, без рекурсии ---------- */

static int g_repost_count;
static void forma_test_task_self_repost(FormaWindow *window, void *userdata) {
	(void)userdata;
	g_repost_count++;
	if (g_repost_count < 3) (void)forma_window_post(window, forma_test_task_self_repost, NULL);
}

static FormaWindow *g_cb_window;
static void forma_test_handler_post(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	(void)forma_window_post(g_cb_window, forma_test_task_add_label, NULL);
	(void)forma_window_post(g_cb_window, forma_test_task_self_repost, NULL);
}

static int test_post_from_callback_bounded(void) {
	FormaWindow *window = forma_test_window("post callback");
	if (!window) return 150;
	g_cb_window = window;
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_handler_post, NULL)) {
		forma_window_destroy(window);
		return 151;
	}

	g_repost_count = 0;
	forma_test_push_key(SDLK_B, SDL_KMOD_NONE, true);
	forma_test_push_key(SDLK_B, SDL_KMOD_NONE, false);
	forma_window_render(window);
	/* Пост из колбэка dispatch не исполняется в партии этого кадра. */
	if (g_repost_count != 0) { forma_window_destroy(window); return 152; }
	if (forma_window_find_widget(window, "posted_label")) { forma_window_destroy(window); return 153; }

	/* Следующая партия: структурная задача и первая итерация self-repost. */
	forma_window_render(window);
	if (g_repost_count != 1 || !forma_window_find_widget(window, "posted_label")) {
		forma_window_destroy(window);
		return 154;
	}
	/* Само-постящаяся задача ограничена: ровно одно исполнение на кадр -
	 * рекурсивного исполнения и бесконечного drain нет; счётчик
	 * останавливается на 3. */
	for (int frame = 2; frame <= 3; frame++) {
		forma_window_render(window);
		if (g_repost_count != frame) { forma_window_destroy(window); return 155; }
	}
	forma_window_render(window);
	if (g_repost_count != 3) { forma_window_destroy(window); return 156; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. forma_window_destroy из задачи: отложенный контракт ---------- */

static int test_post_destroy_from_task(void) {
	FormaWindow *window = forma_test_window("post destroy");
	if (!window) return 160;

	g_order_count = 0;
	/* Задача destroy идёт первой, задача-свидетель - за ней в той же партии. */
	if (!forma_window_post(window, forma_test_task_destroy, NULL) ||
		!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)5)) {
		forma_window_destroy(window);
		return 161;
	}
	forma_window_render(window);
	/* destroy_pending установлен задачей, кадр не открылся, остаток партии
	 * пропущен без исполнения. */
	if (forma_window_is_open(window)) return 162;
	if (g_order_count != 0) return 163;
	/* Пост в закрывающееся окно отклоняется. */
	if (forma_window_post(window, forma_test_task_record, NULL)) return 164;
	/* Повторный destroy освобождает окно. */
	forma_window_destroy(window);

	/* Runtime допускает новое окно после полного destroy. */
	window = forma_test_window("post destroy 2");
	if (!window) return 165;
	g_order_count = 0;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1)) {
		forma_window_destroy(window);
		return 166;
	}
	forma_window_render(window);
	if (g_order_count != 1 || g_order[0] != 1) { forma_window_destroy(window); return 167; }
	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. структурные мутации из колбэков dispatch по-прежнему запрещены ---------- */

static bool g_add_rejected;
static bool g_ui_add_rejected;
static bool g_set_root_rejected;
static FormaWidget *g_guard_label;
static FormaWidget *g_guard_box;

static void forma_test_handler_guards(FormaEvent *event, void *userdata) {
	(void)event;
	FormaWindow *window = (FormaWindow *)userdata;
	FormaWidget *root = forma_window_get_root(window);
	g_add_rejected = !forma_widget_add(root, g_guard_label);
	FormaUIResult r = forma_ui_add(root, FuiLabel(
		.text = forma_string("no")));
	g_ui_add_rejected = !forma_ui_ok(r) && r.error == FORMA_UI_ERR_ADD;
	g_set_root_rejected = !forma_window_set_root(window, g_guard_box);
}

static int test_guards_during_dispatch(void) {
	FormaWindow *window = forma_test_window("post guards");
	if (!window) return 170;
	FormaWidget *root = forma_window_get_root(window);
	g_guard_label = forma_label_create(window, forma_label_config(.text = forma_string("detached")));
	g_guard_box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_VERTICAL));
	if (!g_guard_label || !g_guard_box) { forma_window_destroy(window); return 171; }
	/* g_guard_box остаётся detached: set_root-отказ в колбэке должен
	 * происходить по render-гейту, а не по «уже в дереве». */
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_handler_guards, window)) {
		forma_window_destroy(window);
		return 172;
	}

	g_add_rejected = false;
	g_ui_add_rejected = false;
	g_set_root_rejected = false;
	forma_test_push_key(SDLK_C, SDL_KMOD_NONE, true);
	forma_test_push_key(SDLK_C, SDL_KMOD_NONE, false);
	forma_window_render(window);
	if (!g_add_rejected) { forma_window_destroy(window); return 173; }
	if (!g_ui_add_rejected) { forma_window_destroy(window); return 174; }
	if (!g_set_root_rejected) { forma_window_destroy(window); return 175; }
	/* Root не подменён, отсоединённые виджеты живы. */
	if (forma_window_get_root(window) != root) { forma_window_destroy(window); return 176; }

	forma_widget_destroy(g_guard_label);
	forma_widget_destroy(g_guard_box);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. прямые структурные вызовы из чужого потока отклоняются ---------- */

static int SDLCALL forma_test_worker_direct(void *userdata) {
	FormaWindow *window = userdata;
	/* FORMA_THREAD_REJECT: root не выдаётся, виджет не создаётся. */
	if (forma_window_get_root(window)) return 1;
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("direct")));
	if (label) return 2;
	if (!forma_window_post(window, forma_test_task_record, (void *)(intptr_t)1)) return 3;
	return 0;
}

static int test_foreign_thread_direct_rejected(void) {
	FormaWindow *window = forma_test_window("post foreign direct");
	if (!window) return 180;

	g_order_count = 0;
	SDL_Thread *worker = SDL_CreateThread(forma_test_worker_direct, "forma-test-direct", window);
	if (!worker) { forma_window_destroy(window); return 181; }
	int status = -1;
	SDL_WaitThread(worker, &status);
	if (status != 0) { forma_window_destroy(window); return 182; }
	/* post из чужого потока по-прежнему работает: witness-задача исполняется. */
	forma_window_render(window);
	if (g_order_count != 1 || g_order[0] != 1) { forma_window_destroy(window); return 183; }
	if (forma_window_find_widget(window, "posted_label")) { forma_window_destroy(window); return 184; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_post_structural(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_post_worker_add())) { fprintf(stderr, "test_post_worker_add: FAIL %d\n", code); return code; }
	if ((code = test_post_worker_delete())) { fprintf(stderr, "test_post_worker_delete: FAIL %d\n", code); return code; }
	if ((code = test_post_worker_ui_add())) { fprintf(stderr, "test_post_worker_ui_add: FAIL %d\n", code); return code; }
	if ((code = test_post_worker_ui_build())) { fprintf(stderr, "test_post_worker_ui_build: FAIL %d\n", code); return code; }
	if ((code = test_post_fifo_posted_from_posted())) { fprintf(stderr, "test_post_fifo_posted_from_posted: FAIL %d\n", code); return code; }
	if ((code = test_post_from_callback_bounded())) { fprintf(stderr, "test_post_from_callback_bounded: FAIL %d\n", code); return code; }
	if ((code = test_post_destroy_from_task())) { fprintf(stderr, "test_post_destroy_from_task: FAIL %d\n", code); return code; }
	if ((code = test_guards_during_dispatch())) { fprintf(stderr, "test_guards_during_dispatch: FAIL %d\n", code); return code; }
	if ((code = test_foreign_thread_direct_rejected())) { fprintf(stderr, "test_foreign_thread_direct_rejected: FAIL %d\n", code); return code; }
	printf("test_post_structural: OK\n");
	return 0;
}
