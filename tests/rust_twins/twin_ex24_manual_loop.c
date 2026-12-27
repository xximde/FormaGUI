/*
 * twin_ex24_manual_loop.c — C-двойник примера 24 (ручной цикл без window.run()).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex24_manual_loop.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (root + tick) ->
 * 4 итерации { forma_window_invalidate -> forma_window_wait_event(5) ->
 * forma_window_post -> forma_window_render } -> forma_window_wait_event(5) без
 * invalidate -> forma_window_is_open -> forma_window_get_root +
 * forma_widget_get_bounds -> forma_window_request_close -> дрейн <=8
 * { wait_event(10) + render } -> forma_window_destroy.
 *
 * `forma_window_poll_events` из плана  в ядре нет — тот же гэп, что отмечает
 * Rust-пример: единственный примитив опроса это forma_window_wait_event.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Трамплин замыкания. `window.post(move || h.set(h.get()+1))` — Rc<Cell<u32>>
 *     в захвате, упакованный безопасным слоем в пару (fn, dtor). В C захвата
 *     нет: userdata = указатель на статический счётчик, а forma_window_post
 *     деструктора не имеет вовсе («userdata весь срок остаётся собственностью
 *     вызывающего кода») — с malloc-контекстом непроигранная очередь означает
 *     утечку, поэтому здесь передано только невладеющее ядро. Это и есть цена
 *     абстракции: Rust освобождает коробку и на пути отмены, C — нет.
 *  2) Добавлен контракт партии, который Rust не проверяет: очередь исполняется
 *     одной партией за render — задача, поставленная из задачи, уходит на
 *     следующий кадр (forma_window.h:168-172). Проверяется связкой
 *     post(chain) -> post(mark) из chain: после первого render mark == 0,
 *     после второго mark == 1.
 *  3) `forma::handle_count()` в C API нет, поэтому финальная проверка
 *     «реестр вернулся к базе» заменена наблюдаемой: после дрейна
 *     is_open == false без run(), а destroy выполняется над живым окном.
 *
 * Окно не показывается; кадров 4 + 2 + <=8.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex24_manual_loop.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex24_manual_loop.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

/* --- ручные «замыкания» ---------------------------------------------------- */
static int g_ticks;      /* счётчик-захват (Rc<Cell<u32>> в Rust) */
static int g_chain_ran;
static int g_marked;

static void task_tick(FormaWindow *win, void *userdata) {
	(void)win;
	int *counter = (int *)userdata;
	if (counter) (*counter)++;
}

/* Ставит задачу из задачи: партия уже разобрана, новая уходит на след. кадр. */
static void task_chain(FormaWindow *win, void *userdata) {
	(void)userdata;
	g_chain_ran++;
	if (!forma_window_post(win, task_tick, &g_marked)) g_chain_ran = -1000;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — manual loop"),
		.width = 420,
		.height = 300,
		.root_color = forma_color_hex("#070b18")));
	CHECK(win, "forma_window_create отказал");

	char fontpath[1024];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		CHECK(forma_window_set_font(win, font), "forma_window_set_font отказал");
		printf("[ok] шрифт загружен и назначен\n");
	} else {
		printf("[skip] шрифт не найден: %s\n", fontpath);
	}

	FormaUIResult rb = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		FuiChildren(
			FuiLabel(
				.name = forma_string("tick"),
				.text = forma_string("manual"),
				.size = { .width = forma_size_fill() })
		)));
	CHECK(forma_ui_ok(rb), "forma_ui_build отказал");

	/* --- ровно четыре итерации ручного цикла ---------------------------- */
	int woke = 0, timed_out = 0;
	for (int frame = 0; frame < 4; frame++) {
		forma_window_invalidate(win);
		/* Контракт invalidate: следующий wait_event обязан вернуть true. */
		if (forma_window_wait_event(win, 5)) woke++;
		else timed_out++;
		CHECK(forma_window_post(win, task_tick, &g_ticks), "forma_window_post отказал");
		forma_window_render(win);
	}
	printf("[ok] manual cycle: 4 frame(s), wait_event woke=%d timeout=%d\n", woke, timed_out);
	CHECK(woke == 4, "invalidate не будит wait_event — контракт нарушен");
	CHECK(g_ticks == 4, "задачи post исполнились не в render-цикле");
	printf("[ok] posted задач исполнено = %d (постов было 4)\n", g_ticks);

	/* --- опрос без invalidate: чистое окно не будит poll ---------------- */
	int idle = forma_window_wait_event(win, 5) ? 1 : 0;
	printf("[ok] idle wait_event(5) = %d (без invalidate)\n", idle);
	CHECK(!idle, "чистое окно разбудило poll без причины");

	/* --- окно живо без run(): open и layout не зависят от главного цикла */
	CHECK(forma_window_is_open(win), "окно закрылось без request_close");
	FormaWidget *root = forma_window_get_root(win);
	CHECK(root, "forma_window_get_root вернул NULL");
	FormaRect bounds = {0};
	CHECK(forma_widget_get_bounds(root, &bounds), "forma_widget_get_bounds отказал");
	printf("[ok] root без run(): %.0fx%.0f\n", (double)bounds.width, (double)bounds.height);
	CHECK(bounds.width > 100.0f, "root не разложен без run()");

	/* --- [twin] контракт одной партии за render ------------------------- */
	CHECK(forma_window_post(win, task_chain, NULL), "post цепочки отказал");
	forma_window_render(win);
	int chain_after_first = g_chain_ran;
	int mark_after_first = g_marked;
	forma_window_render(win);
	printf("[ok] партия: после render#1 chain=%d mark=%d, после render#2 mark=%d\n",
		chain_after_first, mark_after_first, g_marked);
	CHECK(chain_after_first == 1, "цепочка не исполнилась в своей партии");
	CHECK(mark_after_first == 0, "задача из задачи исполнена в той же партии (contract break)");
	CHECK(g_marked == 1, "задача из задачи не дошла до следующего кадра");

	/* --- дрейн после request_close -------------------------------------- */
	forma_window_request_close(win);
	int drained = 0;
	while (forma_window_is_open(win) && drained < 8) {
		(void)forma_window_wait_event(win, 10);
		forma_window_render(win);
		drained++;
	}
	printf("[ok] дрейн до закрытия за %d итераций\n", drained);
	CHECK(!forma_window_is_open(win), "ручной дрейн не закрыл окно после request_close");

	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);

	printf("[gap] forma_window_post не имеет деструктора: отказ/непроигранная очередь "
		"оставляет userdata владельцу (Rc-коробка Rust освобождается и на отмене)\n");
	printf("[gap] forma::handle_count() недоступен — проверка «реестр вернулся к базе» невоспроизводима\n");
	printf("PASS twin_ex24_manual_loop\n");
	return 0;
}
