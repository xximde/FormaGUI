/*
 * twin_ex22_window_lifecycle.c — C-двойник примера 22 (жизненный цикл окна).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex22_window_lifecycle.rs: forma_window_create ->
 * forma_window_is_open -> forma_window_get_state -> forma_ui_build ->
 * forma_window_get_root + forma_widget_get_bounds -> forma_window_set_title ->
 * forma_window_set_progress_value/_state + forma_window_flash ->
 * forma_window_on x4 (MINIMIZED/MAXIMIZED/RESTORED/CLOSE_REQUESTED) ->
 * forma_window_minimize/maximize/restore + get_state ->
 * forma_window_post_with_dtor x2 -> <=6 кадров -> forma_window_request_close ->
 * дрейн <=8 кадров до is_open == false -> forma_window_destroy.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Трамплин замыкания. `window.post(move || h.set(h.get()+1))` в Rust —
 *     Box<dyn FnOnce()>, поставленный через forma_window_post_with_dtor с
 *     деструктором-снятием коробки (window.rs:300-313). В C захвата нет,
 *     поэтому здесь воспроизведён тот же механизм вручную: malloc-контекст,
 *     тело забирает задачу флагом, деструктор освобождает коробку и считает
 *     снятия. Проверен контракт ядра «исполнить ровно один раз либо отменить,
 *     никогда оба»: runs == posts и dtors == posts на выполненном пути.
 *  2) `Option<FormaWindowState>` в Rust различает «вне перечисления» (None).
 *     C возвращает голый enum — двойник печатает сырое число, если оно вышло
 *     за пределы перечисления (эквивалент None в наблюдаемой форме).
 *  3) `forma::handle_count()` в публичном C API нет (реестр безопасного слоя,
 *     handle.rs:192), поэтому проверка «реестр вернулся к базе» невоспроизводима.
 *     Вместо неё — контракт teardown-порядка: подписки и posted-контексты
 *     закрыты до forma_window_destroy, очередь задач пуста (dtor посчитан).
 *  4) `window.post` возвращает bool; при отказе Rust освобождает коробку сам.
 *     Двойник повторяет и этот путь (free при false), иначе утечка.
 *
 * Переходы minimize/maximize/restore на headless-сеаме (FORMA_TEST_WINDOWS_HIDDEN)
 * вправе отклоняться — их результат ПЕЧАТАЕТСЯ, но не ассертится; ассертятся
 * контракты, не зависящие от оконного менеджера. Окно не показывается,
 * кадров <= 6 + 8.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex22_window_lifecycle.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex22_window_lifecycle.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

/* --- ручная версия Box<dyn FnOnce()> --------------------------------------- */
typedef struct Task {
	int *counter;   /* «захват»: счётчик из Rc<Cell<u32>> в Rust */
	int consumed;   /* тело забрало задачу:execution/dtor взаимоисключающи */
} Task;

static int g_runs, g_dtors, g_uncancelled, g_double_run;
static int g_close_requested, g_state_events;

/* Тело задачи: void-контекст, поэтому нарушения контракта пишутся в флаг,
 * а проверяются в main (из posted-задачи fprintf/exit запрещён). */
static void task_run(FormaWindow *win, void *userdata) {
	(void)win;
	Task *t = (Task *)userdata;
	if (!t) { g_double_run = -1; return; }
	if (t->consumed) { g_double_run = 1; return; }   /* тело дважды = нарушение */
	t->consumed = 1;
	(*t->counter)++;          /* «захват» Rc<Cell<u32>>: общий счётчик */
}

static void task_dtor(void *userdata) {
	Task *t = (Task *)userdata;
	if (!t) return;
	g_dtors++;
	if (!t->consumed) g_uncancelled++;   /* отменённая задача не исполнилась */
	free(t);
}

/* Ставка как у безопасного слоя: post_with_dtor + отказ = освобождать самому. */
static int post_increment(FormaWindow *win) {
	Task *t = (Task *)malloc(sizeof *t);
	if (!t) return 0;
	t->counter = &g_runs;
	t->consumed = 0;
	if (!forma_window_post_with_dtor(win, task_run, task_dtor, t)) {
		free(t);
		return 0;
	}
	return 1;
}

static void on_lifecycle(FormaEvent *ev, void *ud) {
	int *slot = (int *)ud;
	if (ev && slot) (*slot)++;
}

static const char *state_name(FormaWindowState s) {
	switch (s) {
	case FORMA_WINDOW_STATE_NORMAL: return "Normal";
	case FORMA_WINDOW_STATE_MINIMIZED: return "Minimized";
	case FORMA_WINDOW_STATE_MAXIMIZED: return "Maximized";
	default: return "<вне перечисления>";
	}
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — lifecycle"),
		.width = 500, .height = 380,
		.resizable = forma_bool(true),
		.root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	CHECK(forma_window_is_open(win), "новое окно закрыто");
	printf("[ok] state after create = %s\n", state_name(forma_window_get_state(win)));

	FormaWidget *status = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		FuiChildren(FuiLabel(.name = forma_string("status"), .text = forma_string("nominal"),
			.size.width = forma_size_fill(), .out = &status))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));

	FormaWidget *root = forma_window_get_root(win);
	CHECK(root, "forma_window_get_root");
	/* bounds до первого завершённого кадра отсутствует по контракту LAY-38
	 * (forma_widget.h:189-196): форма_widget_get_bounds возвращает false. */
	FormaRect rb = {0};
	CHECK(!forma_widget_get_bounds(root, &rb), "bounds(root) до первого кадра обязан отсутствовать");
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
	CHECK(forma_widget_get_bounds(root, &rb), "bounds(root)");
	printf("[ok] root client rect = %.0fx%.0f\n", rb.width, rb.height);
	CHECK(rb.width > 100.0f && rb.height > 100.0f, "root не разложен на клиентскую область");

	/* Заголовок/прогресс/флеш: канал обязан принять вызов на живом окне. */
	CHECK(forma_window_set_title(win, "Andromeda — lifecycle (renamed)"), "forma_window_set_title");
	int pr = forma_window_set_progress_value(win, 0.5f);
	int ps = forma_window_set_progress_state(win, FORMA_PROGRESS_NORMAL);
	int fl = forma_window_flash(win, FORMA_FLASH_CANCEL);
	printf("[ok] progress_value(0.5)=%d progress_state(Normal)=%d flash(Cancel)=%d\n", pr, ps, fl);
	/* Диапазон клампится/отвергается, а не принимается «как есть». */
	CHECK(!forma_window_set_progress_value(win, 1.5f), "progress_value вне [0..1] принят");
	CHECK(!forma_window_set_progress_value(win, -0.1f), "отрицательный progress_value принят");

	/* Подписки на lifecycle-события (4 из 21 типов). */
	FormaSubscription s_min = forma_window_on(win, FORMA_EVENT_WINDOW_MINIMIZED,
		on_lifecycle, &g_state_events);
	FormaSubscription s_max = forma_window_on(win, FORMA_EVENT_WINDOW_MAXIMIZED,
		on_lifecycle, &g_state_events);
	FormaSubscription s_res = forma_window_on(win, FORMA_EVENT_WINDOW_RESTORED,
		on_lifecycle, &g_state_events);
	FormaSubscription s_close = forma_window_on(win, FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
		on_lifecycle, &g_close_requested);
	printf("[ok] on(minimized=%llu maximized=%llu restored=%llu close=%llu)\n",
		(unsigned long long)s_min, (unsigned long long)s_max,
		(unsigned long long)s_res, (unsigned long long)s_close);
	CHECK(s_min && s_max && s_res && s_close, "forma_window_on отказал на lifecycle-типе");

	/* Переходы состояний: печатаются, не ассертятся (WM вправе отказать). */
	int m = forma_window_minimize(win);
	FormaWindowState s_min_st = forma_window_get_state(win);
	int x = forma_window_maximize(win);
	FormaWindowState s_max_st = forma_window_get_state(win);
	int r = forma_window_restore(win);
	FormaWindowState s_res_st = forma_window_get_state(win);
	printf("[ok] minimize=%d state=%s; maximize=%d state=%s; restore=%d state=%s\n",
		m, state_name(s_min_st), x, state_name(s_max_st), r, state_name(s_res_st));
	CHECK(forma_window_is_open(win), "переходы состояний закрыли окно");

	/* post с dtor: ровно одно исполнение либо отмена, никогда оба. */
	CHECK(post_increment(win), "forma_window_post_with_dtor отказал");
	CHECK(post_increment(win), "второй post отказал");
	for (int i = 0; i < 6 && g_runs < 2; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	printf("[ok] posted tasks executed = %d, dtor calls = %d (постили 2)\n", g_runs, g_dtors);
	CHECK(g_double_run == 0, "тело задачи исполнено повторно (контракт нарушен)");
	CHECK(g_runs == 2, "задачи post не исполнились в цикле рендера ровно по разу");
	CHECK(g_dtors == 2, "деструктор не вызван ровно один раз на выполненную задачу");
	CHECK(g_uncancelled == 0, "dtor посчитал выполненную задачу как отменённую");

	/* request_close: флаг open гаснет детерминированно внутри wait_event/render. */
	forma_window_request_close(win);
	int frames_to_close = 0;
	while (forma_window_is_open(win) && frames_to_close < 8) {
		(void)forma_window_wait_event(win, 10);
		forma_window_render(win);
		frames_to_close++;
	}
	printf("[ok] is_open=false через %d кадров после request_close (close-requested = %d)\n",
		frames_to_close, g_close_requested);
	CHECK(!forma_window_is_open(win), "окно не умерло за 8 кадров после request_close");
	CHECK(g_close_requested == 1, "WINDOW_CLOSE_REQUESTED доставлен не ровно один раз");
	/* События состояния НЕ ассертятся: на hidden-сеаме WM вправе и принять, и
	 * отклонить переход — печатаем как есть (тот же контракт, что у Rust). */
	printf("[ok] state events = %d (переходы могли быть отклонены WM)\n", g_state_events);

	/* Teardown-порядок: подписки сняты явно до destroy, очередь задач пуста. */
	CHECK(forma_window_off(win, s_min) && forma_window_off(win, s_max)
		&& forma_window_off(win, s_res) && forma_window_off(win, s_close),
		"forma_window_off отказал на живом окне");
	printf("[ok] 4 подписки сняты, dtors = %d == posts (реестр слоя в C недоступен)\n", g_dtors);
	/* Форму не грузят шрифтом — как в Rust-примере: у status нет font_size,
	 * контракт «шрифт нужен до font_size» здесь не наступает. */

	forma_window_destroy(win);
	printf("PASS twin_ex22_window_lifecycle\n");
	return 0;
}
