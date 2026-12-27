/*
 * twin_ex09_dynamic_children.c — C-двойник примера 09 (дети из обработчика).
 *
 * Та же последовательность ядра, что в
 * rust/examples/ex09_dynamic_children.rs, но с главной разницей,
 * которую и показывает двойник: C-callback получает контекст (userdata) и может
 * звать forma_window_post ПРЯМО из обработчика — контракт реентерабельности ядра это
 * разрешает. Безопасный слой так умеет только из основного потока (у колбэка
 * нет &FormaWindow), поэтому в Rust он же исполняется флагом между кадрами.
 *
 * Контракт реентерабельности (dispatch, render_depth > 0):
 *   A) forma_widget_add к активному родителю — false, в журнале
 *      FORMA_DIAG_REASON_WIDGET_ADD_FAILED (51) + cause LIFECYCLE (2);
 *   B) forma_widget_delete — true, отложенный commit в конце кадра;
 *   C) forma_window_post_with_dtor — true, задача исполнится в drain-фазе
 *      следующего кадра (render_depth == 0), где add уже законен.
 * Владение payload: деструктор освобождает структуру ровно один раз — либо
 * после тела, либо при снятии очереди; здесь тело исполняется, dtor фиксирует.
 *
 * Перечисления детей в C API нет — счёт зондом forma_window_find_widget по
 * уникальным именам (как в Rust-примере).
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex09_dynamic_children.c \
 *       -I src/includes -L build/windows-release/tests -lforma_test_shared \
 *       -o tests/rust_twins/twin_ex09_dynamic_children.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}
#define CHECK(cond, what) do { if (!(cond)) return fail(what); } while (0)

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static void frame(FormaWindow *win) {
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);
}

/* --- контекст обработчика: в Rust это перехват замыкания (Rc/Cell), здесь —
 * статические слоты, заполняемые main'ом до подписки. */
static FormaWindow *g_win_ref;  /* только для счётчика детей (find-зонд) */
static FormaWidget *g_host;     /* box "list" */
static FormaWidget *g_victim;   /* label "dyn_child_2" */
static FormaWidget *g_spare;    /* label "dyn_child_3", detached */
static int g_deliveries, g_clicks;
static int g_add_result = -1;   /* результат add из callback: ждём 0 (false) */
static int g_delete_result = -1;
static int g_post_accepted = -1;
static int g_oom = 0;
static int g_dtor_violation;    /* dtor posted-задачи обязан отработать ровно раз */
static int g_task_runs = -1;    /* сколько раз исполнилось тело задачи */
static int g_task_add_ok = -1;  /* результат add внутри drain-фазы следующего кадра */

/* Payload posted-задачи: manual-аналог Rc<Box<dyn FnOnce>> безопасного слоя. */
typedef struct { int runs; int dtors; int add_ok; } TaskCtx;

static void add_task(FormaWindow *win, void *ud) {
	TaskCtx *t = (TaskCtx *)ud;
	(void)win;
	t->runs++;
	t->add_ok = forma_widget_add(g_host, g_spare) ? 1 : 0;
}
static void add_task_dtor(void *ud) {
	TaskCtx *t = (TaskCtx *)ud;
	t->dtors++;
	if (t->dtors != 1) g_dtor_violation++; /* контракт: ровно один раз */
	g_task_runs = t->runs;
	g_task_add_ok = t->add_ok;
	free(t); /* владение payload'ом — на стороне dtor (аналог Drop в Rust) */
}

static void on_add_click(FormaWidget *w, void *ud) {
	(void)w; (void)ud;
	g_clicks++;
}

static void on_close_requested(FormaEvent *ev, void *ud) {
	FormaWindow *win = (FormaWindow *)ud; /* C-callback знает окно: userdata */
	g_deliveries++;
	ev->default_prevented = true;

	/* A) add прямо из dispatch — отказ (render_depth > 0, родитель активен). */
	g_add_result = forma_widget_add(g_host, g_spare) ? 1 : 0;
	/* B) delete — разрешён, отложенный commit в конце кадра. */
	g_delete_result = forma_widget_delete(g_victim) ? 1 : 0;
	/* C) канонический путь: post прямо из callback (разрешён контрактом).
	 * malloc вне контракта ядра невозможен лишь при OOM — фиксируем отказ. */
	TaskCtx *t = (TaskCtx *)calloc(1, sizeof(TaskCtx));
	if (!t) { g_oom = 1; return; }
	g_post_accepted = forma_window_post_with_dtor(win, add_task, add_task_dtor, t) ? 1 : 0;
	/* Отказ post: очередь payload не приняла, dtor ядром не зовётся —
	 * освобождение остаётся на вызывающей стороне (один free, без dtor). */
	if (!g_post_accepted) free(t);
}

/* Счёт пристыкованных детей: имя + геометрия. Один лишь name_index резолвит и
 * detached-узлы (forma_window.c:1299-1310), поэтому заранее созданный
 * dyn_child_3 тоже отвечает на find — см. tests/rust_twins/probe_delframe.c. */
static int count_children(void) {
	int n = 0;
	char nm[32];
	for (int i = 0; i < 8; i++) {
		FormaRect b;
		snprintf(nm, sizeof nm, "dyn_child_%d", i);
		FormaWidget *w = forma_window_find_widget(g_win_ref, nm);
		if (w && forma_widget_get_bounds(w, &b) && b.width > 0.5f && b.height > 0.5f) n++;
	}
	return n;
}

static int count_names(void) {
	int n = 0;
	char nm[32];
	for (int i = 0; i < 8; i++) {
		snprintf(nm, sizeof nm, "dyn_child_%d", i);
		if (forma_window_find_widget(g_win_ref, nm)) n++;
	}
	return n;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Dynamic children"),
		.width = 480,
		.height = 340,
		.root_color = forma_color_hex("#12181f")));
	if (!win) return fail("forma_window_create");
	g_win_ref = win;

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");

	FormaWidget *root_slot = NULL, *btn = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(14.0f),
		.spacing = forma_spacing(6.0f),
		.out = &root_slot,
		FuiChildren(
			FuiBox(.name = forma_string("list"),
				.direction = FORMA_DIRECTION_VERTICAL,
				.spacing = forma_spacing(4.0f),
				.out = &g_host,
				FuiChildren(
					FuiLabel(.name = forma_string("dyn_child_0"), .text = forma_string("строка 0")),
					FuiLabel(.name = forma_string("dyn_child_1"), .text = forma_string("строка 1")),
					FuiLabel(.name = forma_string("dyn_child_2"), .out = &g_victim,
						.text = forma_string("строка 2")))),
			FuiButton(.name = forma_string("add_btn"), .text = forma_string("+ строка"),
				.rounding = forma_rounding(6.0f), .out = &btn))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(g_host && g_victim && btn, "out-слоты не заполнены");
	frame(win);
	CHECK(count_children() == 3, "исходное число детей != 3");

	/* Реальный обработчик клика — trampoline тот же, что у подписки ниже;
	 * без синтетического ввода не вызывается (наблюдаемая лакунa стенда). */
	CHECK(forma_button_set_on_click(btn, on_add_click, NULL), "forma_button_set_on_click");

	/* Заготовленный ребёнок — detached, создаётся вне кадра. */
	g_spare = forma_label_create(win, &(FormaLabelConfig){
		.name = forma_string("dyn_child_3"),
		.text = forma_string("строка 3 (из обработчика)") });
	CHECK(g_spare, "forma_label_create");

	FormaSubscription sub = forma_window_on(win, FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
		on_close_requested, win);
	CHECK(sub != 0, "forma_window_on вернул нулевой id");

	forma_diag_error_clear();
	forma_window_request_close(win);
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);

	/* A/B/C из dispatch-контекста. */
	CHECK(g_deliveries == 1, "доставка CLOSE_REQUESTED не единична");
	CHECK(g_add_result == 0, "add из callback не отклонён (ожидался false)");
	CHECK(g_delete_result == 1, "delete из callback отклонён (ожидан true)");
	CHECK(g_post_accepted == 1, "post из callback отклонён (разрешён контрактом)");
	FormaDiagError de = {0};
	CHECK(forma_diag_error_last(&de), "отказ add не попал в диагностику");
	CHECK(de.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, "reason != WIDGET_ADD_FAILED");
	CHECK(de.record.value == FORMA_DIAG_CAUSE_LIFECYCLE, "cause != LIFECYCLE");
	forma_diag_error_clear();
	/* Отложенный delete закоммичен в конце того же кадра (замер
	 * probe_delframe.c: APPLIED+1 сразу после render). Имена при этом
	 * резолвятся 3 — detached spare тоже в name_index. */
	CHECK(count_children() == 2, "delete не применился в конце кадра");
	CHECK(count_names() == 3, "резолвящихся имён ожидалось 3 (2 + detached spare)");
	CHECK(forma_window_find_widget(win, "dyn_child_2") == NULL, "мёртвый ребёнок резолвится");
	CHECK(g_clicks == 0, "клик пришёл без ввода");
	CHECK(forma_window_is_open(win), "prevent_default не удержал окно");
	printf("[ok] из callback: add=false (diag 51/2), delete=true (deferred), post=true; "
		"детей 3 -> 2\n");

	/* Кадр исполнения задачи: drain (render_depth == 0) -> add законен. */
	frame(win);
	CHECK(count_children() == 3, "add из posted-задачи не применился");
	FormaWidget *live = forma_window_find_widget(win, "dyn_child_3");
	CHECK(live == g_spare, "find(dyn_child_3) != созданный виджет");
	FormaRect b = {0};
	CHECK(forma_widget_get_bounds(live, &b), "forma_widget_get_bounds(dyn_child_3)");
	CHECK(b.width > 1.0f && b.height > 1.0f, "новая строка не разложена");
	printf("[ok] post из callback: задача в drain добавила строку, детей 2 -> 3, "
		"bounds %gx%g\n", b.width, b.height);

	forma_window_off(win, sub);
	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex09_dynamic_children\n");
	return 0;
}
