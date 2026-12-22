/*
 * R3 (аудит 2026-12-04): событийная подсистема и жизненный цикл окон.
 *
 *  - EVT-04/EVT-16: неповиновённые wheel-вклады стаджатся per-record и
 *    применяются к контейнеру под позицией СОБСТВЕННОЙ записи (не по
 *    курсору хвоста батча): два колеса над двумя скроллерами в одном
 *    кадре скроллят оба.
 *  - EVT-12: forma_window_wait_event из callback кадра -> false +
 *    WINDOW_PHASE_REFUSED (value=2).
 *  - EVT-14: DOWN, не берущий захват (фон), закрывает старый жест без
 *    DRAG_END (отмена, прецедент disabled-владельца).
 *  - EVT-03 (промежуточное last-wins): несколько DOWN/UP-edge одной
 *    кнопки в батче -> одна INFO EVENT_EDGES_SUPERSEDED на кадр,
 *    value = число замещённых edge'ов.
 *  - EVT-30: widget-подписки KEY_DOWN/TEXT_INPUT принимаются и
 *    доставляются виджету с keyboard-фокусом ПОСЛЕ window-подписок;
 *    handled на window-уровне гасит fan-out; DROP_FILE/WINDOW_FOCUS на
 *    виджет не подписываются (id 0).
 *  - WIN-09: show/hide из callback -> отказ WINDOW_PHASE_REFUSED
 *    (value=1), состояние не изменено.
 *  - WIN-11: активность владельца (needs_render root) будит
 *    wait_event спутника FloatWin.
 *  - WIN-10: мёртвый wakeup-канал не вешает блокирующий wait
 *    (polling-кламп WAIT_FOREVER; швы
 *    forma_platform_wakeup_dead_hook/_push_fail_hook); отказ push
 *    SIGNALIZED: WINDOW_WAKEUP_UNAVAILABLE вместо тишины.
 *  - WIN-17: overlay, добавленный и открытый из render-колбэка другого
 *    overlay, дорисовывается в том же проходе (round-обход с epoch).
 *  - WIN-28: root-only show_file_dialog/tray_create на спутнике ->
 *    deterministic false/NULL + WINDOW_ROLE_UNSUPPORTED.
 *  - WIN-06: внешняя смена нативной видимости спутника примиряется
 *    sync-проходом владельца (get_visible восстанавливается).
 *  - EVT-19: уничтожение виджета-цели и создание заменителя внутри
 *    callback не ломает доставку следующего кадра.
 *  - EVT-07: TEXT_INPUT длиннее единого капа FORMA_RAW_EVENT_TEXT_MAX
 *    (256 с NUL) доставляется UTF-8-префиксом 255 байт, усечение
 *    SIGNALIZED: EVENT_TEXT_TRUNCATED (SECONDARY) вместо тихого выброса.
 *
 * Не покрыто runtime-пробами (детерминизм): EVT-05 (DPI-edge —
 * sequencer-зависимое время), EVT-28 (_Static_assert в forma_event.c),
 * WIN-26 (test_popup_focus).
 *
 * usage: test_r3_events
 * exit: 0 = pass, иначе число упавших проверок
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>
#include <forma/forma_floatwin.h>

#include "core/window/forma_window_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "platform/platform.h"

extern bool (*forma_platform_wakeup_dead_hook)(FormaPlatformWindow *window);
extern bool (*forma_platform_wakeup_push_fail_hook)(void);

#define CHECK(cond, tag) do { if (!(cond)) { \
	printf("r3-events: FAIL %s (line %d)\n", tag, __LINE__); failures++; } } while (0)

static int failures;

/* --- diag helpers ------------------------------------------------------- */

#define JOURNAL_CAP 8192
static FormaDiagRecord journal[JOURNAL_CAP];

static uint64_t journal_last_seq(void) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	return n ? journal[n - 1].seq : 0;
}

static size_t journal_count_after(uint64_t base_seq, uint16_t reason, uint8_t kind, uint32_t *last_value) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	size_t hits = 0;
	for (size_t i = 0; i < n; i++) {
		if (journal[i].seq <= base_seq) continue;
		if (journal[i].reason != reason) continue;
		if (kind && journal[i].kind != kind) continue;
		hits++;
		if (last_value) *last_value = (uint32_t)journal[i].value;
	}
	return hits;
}

/* --- input injection ---------------------------------------------------- */

static void push_motion(float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION; e.motion.x = x; e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_wheel(float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_WHEEL;
	e.wheel.y = -1.0f; e.wheel.integer_y = -1;
	e.wheel.mouse_x = x; e.wheel.mouse_y = y;
	SDL_PushEvent(&e);
}

static void push_button(float x, float y, bool down, uint32_t clicks) {
	push_motion(x, y);
	SDL_Event e; SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.button = SDL_BUTTON_LEFT;
	e.button.x = x; e.button.y = y;
	e.button.clicks = clicks;
	SDL_PushEvent(&e);
}

static void push_key(bool down) {
	SDL_Event e; SDL_zero(e);
	e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	e.key.scancode = SDL_SCANCODE_F7;
	e.key.key = SDLK_F7;
	SDL_PushEvent(&e);
}

static void push_text(const char *utf8) {
	/* SDL3 несёт text как указатель (копируется при decode) — вызывающий
	 * держит строку живой до pump: все источники в этом тесте static. */
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_TEXT_INPUT;
	e.text.text = utf8;
	SDL_PushEvent(&e);
}

static void pump(FormaWindow *window, int frames) {
	for (int i = 0; i < frames; i++) {
		forma_window_wait_event(window, 50);
		forma_window_render(window);
	}
}

/* --- scroll scene --------------------------------------------------------
 * 8 rows x 60px в контейнере 250px -> контент 480, max 230, шаг 20/tick.
 * Ряды — кнопки; хит под курсором 100/400 — ряды 1 и 2 соответственно. */

#define ROWS 8
static FormaWidget *a_rows[ROWS];
static char g_labels[2][ROWS][16];
static int g_labels_next;

static FormaWidget *make_scroller(FormaWindow *window, FormaWidget **rows_out, const char *prefix) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(250),
		.scrollable = forma_bool(true)));
	int pool = g_labels_next++ % 2;
	for (int i = 0; i < ROWS; i++) {
		snprintf(g_labels[pool][i], sizeof g_labels[pool][i], "%s%d", prefix, i);
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string(g_labels[pool][i]), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60)));
		if (rows_out) rows_out[i] = row;
		if (row) forma_widget_add(box, row);
	}
	return box;
}

/* EVT-04: prevent-подписка на ряд контейнера A. */
static bool prevent_a_wheel;
static void on_wheel_prevent_set(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (prevent_a_wheel && event->type == FORMA_EVENT_MOUSE_WHEEL)
		event->default_prevented = true;
}

/* --- EVT-14 drag capture ------------------------------------------------ */

static int drag_start_count, drag_end_count;
static void on_drag(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->type == FORMA_EVENT_DRAG_START) drag_start_count++;
	else if (event->type == FORMA_EVENT_DRAG_END) drag_end_count++;
}

/* --- EVT-12/WIN-09 phase probe: вызывается из DOWN-callback -------------- */

static FormaWindow *g_window;
static bool phase_wait_result;
static void on_dialog_noop(const char *const *files, void *userdata) { (void)files; (void)userdata; }

static void on_phase_probe(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	phase_wait_result = forma_window_wait_event(g_window, 10);
	forma_window_hide(g_window);
	forma_window_show(g_window);
}

/* --- EVT-30 матрица ------------------------------------------------------ */

static int wkey_count, wkey2_count, skey_count, stext_count;
static int order_seq[64];
static size_t order_n;

static void on_key_window(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	wkey_count++;
	if (order_n < 64) order_seq[order_n++] = 1;
}

static void on_key_window_handled(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	wkey2_count++;
	event->handled = true;
}

static void on_key_widget(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	skey_count++;
	if (order_n < 64) order_seq[order_n++] = 2;
}

static void on_text_widget(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	stext_count++;
}

/* --- EVT-07 окно: cap/length capture ------------------------------------- */

static int text_n;
static uint32_t text_len;

static void on_text_cap(FormaEvent *event, void *userdata) {
	(void)userdata;
	text_n++;
	text_len = event->as.text_input.length;
}

/* --- WIN-17 overlay ------------------------------------------------------ */

static FormaOverlayId o2_id;
static int o1_count, o2_count;

static void o2_render(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window; (void)nk; (void)userdata;
	o2_count++;
}

static void o1_render(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)nk; (void)userdata;
	o1_count++;
	if (o1_count == 1) {
		FormaOverlayBounds b = { 200.0f, 200.0f, 120.0f, 120.0f };
		o2_id = forma_overlay_add(&window->overlays, 0, b, o2_render, NULL);
		forma_overlay_set_open(&window->overlays, o2_id, true);
	}
}

/* --- EVT-19 destroy+rebuild in callback ---------------------------------- */

static FormaWidget *g_btn3_replacement;
static int btn3_replacement_downs;

static void on_replacement_down(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	btn3_replacement_downs++;
}

static void attach_replacement_task(FormaWindow *window, void *userdata) {
	(void)userdata;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *replacement = forma_button_create(window, forma_button_config(
		.text = forma_string("repl"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40)));
	if (!replacement) { failures++; return; }
	if (!forma_widget_add(root, replacement)) { failures++; return; }
	forma_widget_on(replacement, FORMA_EVENT_MOUSE_DOWN, on_replacement_down, NULL);
	g_btn3_replacement = replacement;
}

/* Внутри callback активный виджет снимается отложенным forma_widget_delete;
 * attach заменителя — задачей (drain-фаза, render_depth == 0), add под
 * активный parent в render-фазе запрещён контрактом S2/R2/F2. */
static void on_btn3_down(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	CHECK(forma_widget_delete((FormaWidget *)userdata), "EVT-19 delete in callback");
	CHECK(forma_window_post(g_window, attach_replacement_task, NULL), "EVT-19 replacement task posted");
}

/* --- WIN-10 hooks -------------------------------------------------------- */

static bool always_true(void) { return true; }
static bool dead_wakeup(FormaPlatformWindow *window) { (void)window; return true; }

/* --- main ---------------------------------------------------------------- */

int forma_test_entry_test_r3_events(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	uint32_t value = 0;
	uint64_t base = 0;
	size_t hits = 0;
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI R3 events"), .width = 800, .height = 640,
		.min_width = 200, .min_height = 150));
	CHECK(window != NULL, "window create");
	if (!window) return 1;
	g_window = window;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(600)));
	CHECK(root && forma_window_set_root(window, root), "set root");
	FormaWidget *sc_a = make_scroller(window, a_rows, "a");
	FormaWidget *sc_b = make_scroller(window, NULL, "b");
	FormaWidget *btn1 = forma_button_create(window, forma_button_config(
		.text = forma_string("btn1"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40)));
	FormaWidget *btn3 = forma_button_create(window, forma_button_config(
		.text = forma_string("btn3"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40)));
	if (sc_a) forma_widget_add(root, sc_a);
	if (sc_b) forma_widget_add(root, sc_b);
	if (btn1) forma_widget_add(root, btn1);
	if (btn3) forma_widget_add(root, btn3);
	/* Инструментированная сборка: окна создаются SDL-скрытыми при core
	 * hidden=false — hide() синхронизирует ledger, show() выполняет реальный
	 * переход (тот же идиом, что test_floatwin_geometry). */
	forma_window_hide(window);
	forma_window_show(window);
	pump(window, 2);
	forma_diag_error_clear();

	/* ---- T4: EVT-03 замещённые edge'ы (до drag-сценария) ---- */
	base = journal_last_seq();
	push_button(400.0f, 520.0f, true, 1);
	push_button(400.0f, 520.0f, false, 1);
	push_button(400.0f, 520.0f, true, 2);
	push_button(400.0f, 520.0f, false, 2);
	pump(window, 1);
	hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED, FORMA_DIAG_KIND_INFO, &value);
	CHECK(hits == 1, "EVT-03 single frame record");
	CHECK(value == 2, "EVT-03 value counts superseded edges");
	forma_diag_error_clear();

	/* ---- T3: EVT-14 фоновый DOWN отменяет захват без DRAG_END ---- */
	forma_widget_on(btn1, FORMA_EVENT_DRAG_START, on_drag, NULL);
	forma_widget_on(btn1, FORMA_EVENT_DRAG_END, on_drag, NULL);
	drag_start_count = drag_end_count = 0;
	push_button(400.0f, 520.0f, true, 1);
	push_motion(400.0f, 300.0f); /* внутри захвата -> DRAG_START */
	push_motion(400.0f, 620.0f); /* вне регионов (root до 600px) -> фон */
	push_button(400.0f, 620.0f, true, 1); /* DOWN без захвата -> отмена жеста */
	push_motion(400.0f, 630.0f);
	push_button(400.0f, 630.0f, false, 1);
	pump(window, 1);
	CHECK(drag_start_count >= 1, "EVT-14 drag started");
	CHECK(drag_end_count == 0, "EVT-14 cancelled drag has no DRAG_END");
	CHECK(window->event_core.press_capture[0] == 0, "EVT-14 capture cleared");

	/* ---- T1: EVT-04/16 per-record wheel routing ---- */
	FormaScrollState *sa = sc_a ? forma_box_scroll(sc_a) : NULL;
	FormaScrollState *sb = sc_b ? forma_box_scroll(sc_b) : NULL;
	CHECK(sa && sb, "scroller states");
	if (sa && sb) {
		sa->offset.y = 0.0f; sb->offset.y = 0.0f;
		forma_scroll_update_steps(sa); forma_scroll_update_steps(sb);
		float step_a = sa->step.y, step_b = sb->step.y;
		CHECK(step_a > 0.0f && step_b > 0.0f, "wheel step positive");
		push_wheel(400.0f, 100.0f); /* над рядом A */
		push_wheel(400.0f, 400.0f); /* над рядом B */
		pump(window, 1);
		CHECK(fabsf(sa->offset.y - step_a) < 0.5f, "EVT-16 A scrolled from own record");
		CHECK(fabsf(sb->offset.y - step_b) < 0.5f, "EVT-16 B scrolled from own record");

		/* ---- T2: default_prevented исключает запись из стадии ---- */
		FormaWidget *row_a = a_rows[1];
		FormaSubscription sub = row_a
			? forma_widget_on(row_a, FORMA_EVENT_MOUSE_WHEEL, on_wheel_prevent_set, NULL) : 0;
		CHECK(sub != 0, "wheel prevent subscription");
		prevent_a_wheel = true;
		sa->offset.y = 0.0f; sb->offset.y = 0.0f;
		push_wheel(400.0f, 100.0f);
		push_wheel(400.0f, 400.0f);
		pump(window, 1);
		CHECK(sa->offset.y == 0.0f, "EVT-04 prevented record not staged");
		CHECK(fabsf(sb->offset.y - step_b) < 0.5f, "EVT-04 sibling record unaffected");
		prevent_a_wheel = false;
		CHECK(forma_widget_off(row_a, sub), "prevent unsubscribe");
		sa->offset.y = 0.0f; sb->offset.y = 0.0f;
		push_wheel(400.0f, 100.0f);
		pump(window, 1);
		CHECK(fabsf(sa->offset.y - step_a) < 0.5f, "EVT-04 routing restored after off");
		sa->offset.y = 0.0f; sb->offset.y = 0.0f;
	}

	/* ---- T6: EVT-30 матрица focus fan-out ---- */
	{
		FormaSubscription sk_down = forma_widget_on(btn1, FORMA_EVENT_KEY_DOWN, on_key_widget, NULL);
		FormaSubscription st_text = forma_widget_on(btn1, FORMA_EVENT_TEXT_INPUT, on_text_widget, NULL);
		FormaSubscription bad_drop = forma_widget_on(btn1, FORMA_EVENT_DROP_FILE, on_key_widget, NULL);
		FormaSubscription bad_focus = forma_widget_on(btn1, FORMA_EVENT_WINDOW_FOCUS, on_key_widget, NULL);
		CHECK(sk_down != 0, "EVT-30 widget KEY_DOWN subscription allowed");
		CHECK(st_text != 0, "EVT-30 widget TEXT_INPUT subscription allowed");
		CHECK(bad_drop == 0, "EVT-30 widget DROP_FILE rejected");
		CHECK(bad_focus == 0, "EVT-30 widget WINDOW_FOCUS rejected");

		FormaSubscription sw = forma_window_on(window, FORMA_EVENT_KEY_DOWN, on_key_window, NULL);
		CHECK(sw != 0, "EVT-30 window KEY_DOWN subscription");
		CHECK(forma_widget_set_focus(btn1), "EVT-30 focus button");

		wkey_count = skey_count = order_n = 0;
		push_key(true);
		push_key(false);
		pump(window, 1);
		CHECK(wkey_count == 1, "EVT-30 window sub saw only KEY_DOWN");
		CHECK(skey_count == 1, "EVT-30 focused widget fan-out saw KEY_DOWN");
		CHECK(order_n == 2 && order_seq[0] == 1 && order_seq[1] == 2,
			"EVT-30 window subscription precedes widget fan-out");

		stext_count = 0;
		push_text("q");
		pump(window, 1);
		CHECK(stext_count == 1, "EVT-30 TEXT_INPUT delivered to focused widget");

		/* фокус снят — fan-out молчит, window-подписка живая */
		CHECK(forma_widget_clear_focus(btn1), "EVT-30 clear focus");
		skey_count = wkey_count = 0;
		push_key(true);
		pump(window, 1);
		CHECK(wkey_count == 1, "EVT-30 window sub without focus");
		CHECK(skey_count == 0, "EVT-30 no fan-out without focus");

		/* handled на window-уровне гасит fan-out */
		CHECK(forma_widget_set_focus(btn1), "EVT-30 refocus");
		FormaSubscription sw2 = forma_window_on(window, FORMA_EVENT_KEY_DOWN, on_key_window_handled, NULL);
		CHECK(sw2 != 0, "EVT-30 second window sub");
		skey_count = wkey2_count = 0;
		push_key(true);
		pump(window, 1);
		CHECK(wkey2_count == 1, "EVT-30 handled subscriber ran");
		CHECK(skey_count == 0, "EVT-30 handled stops widget fan-out");
		forma_window_off(window, sw2);
		forma_window_off(window, sw);
		forma_widget_off(btn1, sk_down);
		forma_widget_off(btn1, st_text);
		forma_diag_error_clear();
	}

	/* ---- T10: WIN-17 overlay, добавленный из render-колбэка ---- */
	{
		FormaOverlayBounds b1 = { 50.0f, 50.0f, 120.0f, 120.0f };
		FormaOverlayId o1 = forma_overlay_add(&window->overlays, 0, b1, o1_render, NULL);
		CHECK(o1 != 0, "overlay O1 add");
		base = journal_last_seq();
		o1_count = o2_count = 0; o2_id = 0;
		forma_overlay_set_open(&window->overlays, o1, true);
		pump(window, 1);
		CHECK(o1_count == 1, "WIN-17 O1 rendered once per frame");
		CHECK(o2_id != 0 && forma_overlay_exists(&window->overlays, o2_id), "WIN-17 O2 registered");
		CHECK(o2_count >= 1, "WIN-17 O2 rendered in the same pass");
		hits = journal_count_after(base, FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED, FORMA_DIAG_KIND_ERROR, NULL);
		CHECK(hits == 0, "WIN-17 single addition stays under round cap");
		forma_overlay_remove(&window->overlays, o1);
		if (o2_id) forma_overlay_remove(&window->overlays, o2_id);
		pump(window, 1);
		forma_diag_error_clear();
	}

	/* ---- T5: EVT-12 + WIN-09 из callback ---- */
	{
		FormaSubscription s = forma_widget_on(btn1, FORMA_EVENT_MOUSE_DOWN, on_phase_probe, NULL);
		CHECK(s != 0, "phase probe subscription");
		base = journal_last_seq();
		phase_wait_result = true;
		push_button(400.0f, 520.0f, true, 1);
		push_button(400.0f, 520.0f, false, 1);
		pump(window, 1);
		CHECK(!phase_wait_result, "EVT-12 wait from callback returns false");
		CHECK(!window->hidden, "WIN-09 hide from callback left state unchanged");
		hits = journal_count_after(base, FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED, FORMA_DIAG_KIND_ERROR, NULL);
		CHECK(hits == 3, "EVT-12/WIN-09 refusal records (wait=2, hide=1, show=1)");
		size_t wait_hits = 0, hide_hits = 0;
		size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
		for (size_t i = 0; i < n; i++) {
			if (journal[i].seq <= base || journal[i].reason != FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED) continue;
			if (journal[i].value == 2) wait_hits++;
			else if (journal[i].value == 1) hide_hits++;
		}
		CHECK(wait_hits == 1, "EVT-12 wait refusal value=2");
		CHECK(hide_hits == 2, "WIN-09 show/hide refusals value=1");
		forma_widget_off(btn1, s);
		forma_diag_error_clear();
	}

	/* ---- T7/T8/T13: FloatWin спутник (WIN-28 / WIN-11 / WIN-06) ---- */
	{
		FormaWindow *sat = forma_floatwin_create(window, forma_floatwin_config(
			.window = { .width = 120, .height = 60 }));
		CHECK(sat != NULL, "satellite create");
		if (sat) {
			FormaWidget *sat_box = forma_box_create(sat, forma_box_config(
				.size.width = forma_size_fill(), .size.height = forma_size_fill()));
			CHECK(sat_box && forma_window_set_root(sat, sat_box), "sat root");
			forma_window_show(sat);
			pump(window, 2);
			forma_diag_error_clear();

			/* WIN-28: root-only API */
			base = journal_last_seq();
			CHECK(!forma_window_show_file_dialog(sat, forma_file_dialog_config(
				.kind = FORMA_FILE_DIALOG_OPEN, .title = forma_string("t"), .callback = on_dialog_noop)),
				"WIN-28 file dialog refused on satellite");
			hits = journal_count_after(base, FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, FORMA_DIAG_KIND_ERROR, NULL);
			CHECK(hits == 1, "WIN-28 file dialog journal record");
			FormaTrayEntryConfig entry;
			memset(&entry, 0, sizeof entry);
			entry.type = FORMA_TRAY_BUTTON;
			entry.label = forma_string("x");
			CHECK(forma_window_tray_create(sat, forma_tray_config(
				.entries = &entry, .entry_count = 1)) == NULL, "WIN-28 tray refused on satellite");
			hits = journal_count_after(base, FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, FORMA_DIAG_KIND_ERROR, NULL);
			CHECK(hits == 2, "WIN-28 tray journal record");
			forma_diag_error_clear();

			/* WIN-11: needs_render владельца будит wait спутника */
			window->needs_render = true;
			CHECK(forma_window_wait_event(sat, 50), "WIN-11 owner dirty wakes satellite wait");
			window->needs_render = false;
			sat->needs_render = true;
			CHECK(forma_window_wait_event(sat, 50), "WIN-11 own dirty wakes wait");
			sat->needs_render = false;
			forma_window_render(sat); /* съесть pending-маркеры до следующих проб */

			/* WIN-06: внешняя потеря видимости примиряется кадром владельца */
			forma_platform_window_set_visible(sat->platform, false);
			CHECK(!forma_platform_window_get_visible(sat->platform), "WIN-06 externally hidden");
			window->needs_render = true;
			forma_window_render(window);
			CHECK(forma_platform_window_get_visible(sat->platform), "WIN-06 owner frame reconciles visibility");
			forma_window_destroy(sat);
		}
		forma_diag_error_clear();
	}

	/* ---- T9: WIN-10 мёртвый wakeup-канал ---- */
	{
		base = journal_last_seq();
		forma_platform_wakeup_push_fail_hook = always_true;
		forma_platform_wakeup(window->platform);
		hits = journal_count_after(base, FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE, FORMA_DIAG_KIND_ERROR, &value);
		CHECK(hits == 1, "WIN-10 push failure journalled");
		CHECK(value == FORMA_DIAG_CAUSE_OOM, "WIN-10 push failure cause OOM");
		forma_platform_wakeup_push_fail_hook = NULL;
		forma_diag_error_clear();

		/* WAIT_FOREVER при мёртвом канале ограничен polling-клампом */
		forma_platform_wakeup_dead_hook = dead_wakeup;
		window->needs_render = false;
		Uint64 t0 = SDL_GetTicks();
		forma_window_wait_event(window, UINT32_MAX);
		Uint64 elapsed = SDL_GetTicks() - t0;
		CHECK(elapsed < 1500, "WIN-10 dead wakeup does not hang WAIT_FOREVER");
		forma_platform_wakeup_dead_hook = NULL;
		forma_window_render(window); /* добрать события, поднятые во время ожидания */
	}

	/* ---- T11: EVT-19 destroy + rebuild внутри callback ---- */
	{
		FormaSubscription s = forma_widget_on(btn3, FORMA_EVENT_MOUSE_DOWN, on_btn3_down, btn3);
		CHECK(s != 0, "EVT-19 source subscription");
		push_button(400.0f, 560.0f, true, 1);
		push_button(400.0f, 560.0f, false, 1);
		pump(window, 1);
		btn3_replacement_downs = 0;
		pump(window, 3); /* задача-drain + публикация регионов заменителя */
		CHECK(g_btn3_replacement != NULL, "EVT-19 replacement created via task");
		push_button(400.0f, 560.0f, true, 1);
		push_button(400.0f, 560.0f, false, 1);
		pump(window, 1);
		CHECK(btn3_replacement_downs >= 1, "EVT-19 replacement receives next-frame click");
		forma_diag_error_clear();
	}

	/* ---- T12: EVT-07 единый кап текста ---- */
	{
		static char big[300];
		for (int i = 0; i < 299; i++) big[i] = 'q';
		big[299] = '\0';
		base = journal_last_seq();
		FormaSubscription st = forma_window_on(window, FORMA_EVENT_TEXT_INPUT, on_text_cap, NULL);
		CHECK(st != 0, "EVT-07 window TEXT subscription");
		text_n = 0; text_len = 0;
		push_text(big);
		pump(window, 1);
		CHECK(text_n == 1, "EVT-07 oversized text delivered as prefix");
		CHECK(text_len == 255, "EVT-07 delivered prefix length 255");
		hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED,
			FORMA_DIAG_KIND_SECONDARY, &value);
		CHECK(hits == 1 && value == 44, "EVT-07 truncation journalled once (44 bytes)");
		forma_window_off(window, st);
	}

	forma_window_destroy(window);
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	printf("r3-events: %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
	return failures;
}
