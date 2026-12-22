#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * 0.9.0-B: жизненный цикл и тот же-кадровый клик.
 *
 * B1: отключение владельца отменяет drag без возобновления до нового
 *     MOUSE_DOWN - ни повторного DRAG_START, ни продолжения, каким бы
 *     далёким ни оставался указатель; кнопки независимы.
 * B2: pending-delete виджет пропускается traversal'ом (встроенные действия
 *     и hit-регионы исчезают в момент пометки), слот не выталкивается -
 *     геометрия совпадает с физическим удалением, siblings живы.
 * B3: физический клик, чей DOWN и UP пришли в одном SDL-батче, активирует
 *     и press-виджеты (button/checkbox), и release-виджеты (spinner popup).
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render).
 */

/* ---------- recorder подписок ---------- */

#define FORMA_TEST_CALLS_MAX 256

typedef struct {
	FormaEvent event;
	void *userdata;
} CallRecord;

static CallRecord g_calls[FORMA_TEST_CALLS_MAX];
static size_t g_call_count;

static void forma_test_record_cb(FormaEvent *event, void *userdata) {
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static void forma_test_calls_reset(void) { g_call_count = 0; }

static size_t forma_test_calls_for(const FormaWidget *widget, FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == type && g_calls[i].event.target == widget) count++;
	return count;
}

/* ---------- sink: все события кадра в порядке обработки ---------- */

#define FORMA_TEST_CAPTURE_MAX 512

static FormaEvent g_capture[FORMA_TEST_CAPTURE_MAX];
static size_t g_capture_count;

static void forma_test_sink(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (g_capture_count < FORMA_TEST_CAPTURE_MAX) g_capture[g_capture_count++] = *event;
}

static void forma_test_sink_reset(void) { g_capture_count = 0; }

static size_t forma_test_count_type(FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == type) count++;
	return count;
}

static int forma_test_expect(const char *context, FormaEventType type, const FormaWidget *target,
	size_t *cursor, int *code) {
	for (size_t i = *cursor; i < g_capture_count; i++) {
		if (g_capture[i].type != type || g_capture[i].target != target) continue;
		*cursor = i + 1;
		*code = 0;
		return (int)i;
	}
	fprintf(stderr, "%s: не найдено type=%d target=%p после позиции %zu из %zu\n",
		context, (int)type, (const void *)target, *cursor, g_capture_count);
	*code = 1;
	return -1;
}

/* ---------- инъекция SDL-событий ---------- */

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y, int clicks) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = (Uint8)clicks;
	event.button.down = down;
	SDL_PushEvent(&event);
}

/* ---------- фикстуры ---------- */

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Стакан кнопок: row_i занимает y (i*60)..((i+1)*60). */
static FormaWidget *forma_test_rows(FormaWindow *window, FormaWidget **rows, int count) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	for (int i = 0; i < count; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!rows[i] || !forma_widget_add(root, rows[i])) return NULL;
	}
	return root;
}

static void forma_test_click_counter(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(size_t *)userdata)++;
}

static bool forma_test_subscribe_drag(FormaWidget *widget) {
	return forma_widget_on(widget, FORMA_EVENT_DRAG_START, forma_test_record_cb, (void *)1) &&
		forma_widget_on(widget, FORMA_EVENT_DRAG_MOVE, forma_test_record_cb, (void *)2) &&
		forma_widget_on(widget, FORMA_EVENT_DRAG_END, forma_test_record_cb, (void *)3);
}

/* ---------- B1.1: отключение в середине drag не возобновляется ---------- */

static int test_drag_cancel_no_resume(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag cancel no-resume");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 3; }

	/* Жест начат: DOWN, порог превышен, DRAG_START доставлен. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1) { forma_window_destroy(window); return 4; }

	/* Отключение владельца отменяет жест без callback. */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 5; }
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 6; }

	/* Возврат enabled + движение без нового DOWN: отменённый drag не
	 * возобновляется - ни DRAG_START, ни DRAG_MOVE, каким бы далёким ни был
	 * указатель (дефект 0.9.0-B1: порог считался от старой точки нажатия). */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(false)))) { forma_window_destroy(window); return 7; }
	forma_test_push_motion(460, 30);
	forma_window_render(window);
	forma_test_push_motion(500, 120);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 8; }

	/* UP завершает взаимодействие: доставлен владельцу, DRAG_END нет. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 500, 120, 1);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 9; }

	/* Новый MOUSE_DOWN начинает жест заново. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 2 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- B1.2: независимость кнопок при отмене ---------- */

static int test_drag_cancel_button_independence(void) {
	FormaWindow *window = forma_test_window("FormaGUI drag cancel per-button");
	if (!window) return 20;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 21; }

	forma_window_render(window);
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 22; }

	/* Левая и правая кнопки ведут независимые жесты на одном виджете. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 2) { forma_window_destroy(window); return 23; }

	/* Отмена отключением гасит оба слота; возврат не возобновляет ни один. */
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 24; }
	forma_test_push_motion(450, 30);
	forma_window_render(window);
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(false)))) { forma_window_destroy(window); return 25; }
	forma_test_push_motion(500, 200);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 2 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0) { forma_window_destroy(window); return 26; }

	/* Завершение обоих жестов без DRAG_END; следующий RIGHT-жест жив. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 500, 200, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, false, 500, 200, 1);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 0) { forma_window_destroy(window); return 27; }

	/* Новый MOUSE_DOWN (кнопка RIGHT) начинает жест заново на rows[0]. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_motion(420, 30);
	forma_window_render(window);
	forma_test_push_motion(440, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 3 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 1) { forma_window_destroy(window); return 28; }

	/* UP свежего жеста доставляет DRAG_END. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_RIGHT, false, 440, 30, 1);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 1) { forma_window_destroy(window); return 29; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- B2.1: pending-delete пропускает traversal ---------- */

static size_t g_click_victim;
static size_t g_click_survivor;

static void forma_test_delete_self_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	/* Счётчик доставленных подписок ведётся отдельно от on_click. */
	forma_test_record_cb(event, userdata);
	if (event->type == FORMA_EVENT_MOUSE_DOWN)
		forma_widget_delete((FormaWidget *)event->target);
}

static int test_pending_delete_no_builtin(void) {
	FormaWindow *window = forma_test_window("FormaGUI pending-delete traversal");
	if (!window) return 30;
	FormaWidget *rows[3] = {0};
	if (!forma_test_rows(window, rows, 3)) { forma_window_destroy(window); return 31; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	g_click_victim = 0;
	g_click_survivor = 0;
	if (!forma_button_set_on_click(rows[1], forma_test_click_counter, &g_click_victim)) { forma_window_destroy(window); return 32; }
	if (!forma_button_set_on_click(rows[2], forma_test_click_counter, &g_click_survivor)) { forma_window_destroy(window); return 33; }
	if (!forma_widget_on(rows[1], FORMA_EVENT_MOUSE_DOWN, forma_test_delete_self_cb, NULL)) { forma_window_destroy(window); return 34; }

	/* Клик по row1 одним батчем: DOWN доставлен подписке (диспетчер работает
	 * до traversal и до пометки), пометка pending-delete в callback; UP
	 * захвата уже нет - capture снят pending-delete. Встроенное действие
	 * (on_click через nk_button_label) в этом же кадре не выполняется:
	 * traversal пропускает pending-delete subtree. */
	forma_test_sink_reset();
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 90, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90, 1);
	forma_window_render(window);
	if (g_click_victim != 0) { forma_window_destroy(window); return 35; }
	size_t cursor = 0;
	int code = 0;
	if (forma_test_expect("victim-down", FORMA_EVENT_MOUSE_DOWN, rows[1], &cursor, &code) < 0) { forma_window_destroy(window); return 36; }
	/* UP не доставлен жертве: ни capture-путь (снят), ни геометрический
	 * (hit-регион pending-delete пропущен). */
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == FORMA_EVENT_MOUSE_UP && g_capture[i].target == rows[1]) { forma_window_destroy(window); return 37; }

	/* Слот row1 не выталкивается: row2 встаёт на место row1, как при
	 * физическом удалении. */
	FormaRect bounds = {0};
	if (!forma_widget_get_bounds(rows[2], &bounds)) { forma_window_destroy(window); return 38; }
	if (bounds.y != 60.0f || bounds.height != 60.0f) { forma_window_destroy(window); return 39; }

	/* Пресс того же батча, что пометил row1, может достаться новому
	 * occupant'у слота: Nuklear матчит клики по позиции кадра, а слот
	 * коллапсируется в кадре удаления. Когерентность цели встроенных
	 * действий - предмет этапа C2. Здесь проверяем другое: после
	 * физического освобождения свежий жест по новому месту row2
	 * срабатывает ровно один раз и не повторяется на следующем кадре. */
	size_t survivor_before = g_click_survivor;
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 90, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 90, 1);
	forma_window_render(window);
	if (g_click_survivor - survivor_before != 1) { forma_window_destroy(window); return 40; }
	forma_window_render(window);
	if (g_click_survivor - survivor_before != 1) { forma_window_destroy(window); return 41; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- B3.1: тот же-кадровый DOWN+UP активирует кнопку ---------- */

static int test_same_frame_click(void) {
	FormaWindow *window = forma_test_window("FormaGUI same-frame click");
	if (!window) return 50;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 51; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	size_t clicks = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_counter, &clicks)) { forma_window_destroy(window); return 52; }

	/* DOWN и UP в одном батче: press-edge (nk_button_behavior) не должен
	 * схлопнуться. Ровно один клик, без повтора на следующем кадре. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	if (clicks != 1) { forma_window_destroy(window); return 53; }
	forma_window_render(window);
	if (clicks != 1) { forma_window_destroy(window); return 54; }

	/* Двойной клик (clicks=2) в одном батче: FormaEvent DOUBLE_CLICK
	 * доставлен, on_click - один раз за жест. */
	forma_test_sink_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 2);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 2);
	forma_window_render(window);
	if (clicks != 2) { forma_window_destroy(window); return 55; }
	if (forma_test_count_type(FORMA_EVENT_MOUSE_DOUBLE_CLICK) != 1) { forma_window_destroy(window); return 56; }

	/* Два отдельных жеста в разных батчах: два клика. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	if (clicks != 4) { forma_window_destroy(window); return 57; }

	/* Клик вне кнопки (но внутри root): built-in не срабатывает. */
	forma_test_push_motion(400, 300);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 300, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 300, 1);
	forma_window_render(window);
	if (clicks != 4) { forma_window_destroy(window); return 58; }

	/* DOWN → MOVE → UP в разных кадрах: клик ровно один (press-кадр),
	 * движение за порогом drag'а одновременно открывает и закрывает жест. */
	if (!forma_test_subscribe_drag(rows[0])) { forma_window_destroy(window); return 66; }
	forma_test_calls_reset();
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	forma_test_push_motion(410, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 410, 30, 1);
	forma_window_render(window);
	if (clicks != 5) { forma_window_destroy(window); return 64; }
	if (forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_START) != 1 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_MOVE) != 0 ||
		forma_test_calls_for(rows[0], FORMA_EVENT_DRAG_END) != 1) { forma_window_destroy(window); return 65; }

	/* Disable между кадрами: DOWN-кадр уже активировал (press-семантика),
	 * UP доставляется с enabled=false, повторного клика нет. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_window_render(window);
	if (clicks != 6) { forma_window_destroy(window); return 59; }
	if (!forma_button_set(rows[0], forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 60; }
	forma_test_sink_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);
	if (clicks != 6) { forma_window_destroy(window); return 61; }
	{
		size_t cursor = 0;
		int code = 0;
		int index = forma_test_expect("disabled-up", FORMA_EVENT_MOUSE_UP, rows[0], &cursor, &code);
		if (index < 0) { forma_window_destroy(window); return 62; }
		if (g_capture[index].target_enabled) { forma_window_destroy(window); return 63; }
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- B3.2: checkbox переключается тем же-кадровым кликом ---------- */

static int test_same_frame_checkbox(void) {
	FormaWindow *window = forma_test_window("FormaGUI same-frame checkbox");
	if (!window) return 70;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 71; }
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!checkbox || !forma_widget_add(root, checkbox)) { forma_window_destroy(window); return 72; }

	forma_window_render(window);

	/* Тот же-кадровый клик: ровно одно переключение за жест. x=200: внутри
	 * виджета (0..400), границы half-open. */
	forma_test_push_motion(200, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 200, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 200, 30, 1);
	forma_window_render(window);
	FormaCheckboxConfig state;
	if (!forma_checkbox_get(checkbox, &state)) { forma_window_destroy(window); return 73; }
	if (!forma_bool_is_set(state.checked) || !state.checked.value) { forma_window_destroy(window); return 74; }
	forma_window_render(window);
	/* Пустой кадр не должен повторно переключить: отметка остаётся. */
	if (!forma_checkbox_get(checkbox, &state) || !state.checked.value) { forma_window_destroy(window); return 75; }

	/* Второй жест снимает отметку. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 200, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 200, 30, 1);
	forma_window_render(window);
	if (!forma_checkbox_get(checkbox, &state) || state.checked.value) { forma_window_destroy(window); return 76; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- B3.3: spinner popup открывается тем же-кадровым кликом ---------- */

static int test_same_frame_spinner_popup(void) {
	FormaWindow *window = forma_test_window("FormaGUI same-frame spinner");
	if (!window) return 80;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 81; }
	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!spinner || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 82; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);

	/* Открытие тем же-кадровым кликом: release-семантика (is_mouse_click_in_rect)
	 * сохраняется - popup открыт уже в кадре клика. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);

	/* Зона popup перекрыта overlay: MOVE даёт BLOCKED. */
	forma_test_sink_reset();
	forma_test_push_motion(400, 80);
	forma_window_render(window);
	{
		bool blocked_seen = false;
		for (size_t i = 0; i < g_capture_count; i++)
			if (g_capture[i].type == FORMA_EVENT_MOUSE_MOVE &&
				g_capture[i].target_kind == FORMA_EVENT_TARGET_BLOCKED) blocked_seen = true;
		if (!blocked_seen) { forma_window_destroy(window); return 83; }
	}

	/* Тот же-кадровый клик по спиннеру закрывает popup. */
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30, 1);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30, 1);
	forma_window_render(window);

	forma_test_sink_reset();
	forma_test_push_motion(400, 80);
	forma_window_render(window);
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == FORMA_EVENT_MOUSE_MOVE &&
			g_capture[i].target_kind == FORMA_EVENT_TARGET_BLOCKED) { forma_window_destroy(window); return 84; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_event_lifetime(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_drag_cancel_no_resume())) { fprintf(stderr, "test_drag_cancel_no_resume: FAIL %d\n", code); return code; }
	printf("OK B1: disabled owner cancels drag, no resume before new DOWN\n");
	if ((code = test_drag_cancel_button_independence())) { fprintf(stderr, "test_drag_cancel_button_independence: FAIL %d\n", code); return code; }
	printf("OK B1: cancel is per-button, new gestures stay alive\n");
	if ((code = test_pending_delete_no_builtin())) { fprintf(stderr, "test_pending_delete_no_builtin: FAIL %d\n", code); return code; }
	printf("OK B2: pending-delete skips traversal, slot released, siblings alive\n");
	if ((code = test_same_frame_click())) { fprintf(stderr, "test_same_frame_click: FAIL %d\n", code); return code; }
	printf("OK B3: same-frame DOWN+UP clicks once, double-click delivered, disable honored\n");
	if ((code = test_same_frame_checkbox())) { fprintf(stderr, "test_same_frame_checkbox: FAIL %d\n", code); return code; }
	printf("OK B3: checkbox toggles exactly once on same-frame click\n");
	if ((code = test_same_frame_spinner_popup())) { fprintf(stderr, "test_same_frame_spinner_popup: FAIL %d\n", code); return code; }
	printf("OK B3: spinner popup opens and closes on same-frame click\n");

	printf("event lifetime: OK\n");
	return 0;
}
