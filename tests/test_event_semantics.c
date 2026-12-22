#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/events/forma_event_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Семантика handled / default_prevented (0.9.1 §3) - два разных механизма.
 *
 * handled останавливает доставку оставшимся подписчикам ТОГО ЖЕ уровня;
 * default_prevented отменяет built-in действие кадра и доставку не
 * останавливает. Гейты built-in путей (forma_widget_input_allowed /
 * release_allowed, scrollbar press-intercept, scroll routing) читают
 * prevent-записи Event Core в кадре события:
 * - MOUSE_DOWN prevent: нажатие кнопки (on_click), toggle-arm, старт drag
 *   slider'а, scrollbar press-intercept;
 * - MOUSE_UP prevent: release-пути (toggle активация);
 * - MOUSE_WHEEL prevent: вклад вычитается из scroll_delta - маршрутизация
 *   прокрутки Forma не выполняется;
 * - KEY_DOWN PageUp/PageDown/Home/End prevent: keyboard scroll routing;
 * - KEY_DOWN Enter prevent: клавиатурная активация focused виджета;
 * - KEY_DOWN Tab prevent НЕ отменяется: фокус-навигация не отключаема.
 *
 * Проверки через публичные наблюдаемые (on_click/on_change/значения/offset),
 * не только внутренние флаги.
 */

#define FORMA_TEST_CALLS_MAX 256
#define EPS 0.02f
#define WINDOW_W 800.0f
#define SCROLLER_H 200.0f
#define ROW_H 60.0f

typedef struct {
	FormaEvent event;
	void *userdata;
} CallRecord;

static CallRecord g_calls[FORMA_TEST_CALLS_MAX];
static size_t g_call_count;
/* Режим flag_cb: бит 1 - handled, бит 2 - default_prevented. */
static unsigned g_flag_mode;

static void forma_test_record_cb(FormaEvent *event, void *userdata) {
	if (g_call_count < FORMA_TEST_CALLS_MAX) {
		g_calls[g_call_count].event = *event;
		g_calls[g_call_count].userdata = userdata;
		g_call_count++;
	}
}

static void forma_test_flag_cb(FormaEvent *event, void *userdata) {
	if (g_flag_mode & 1) event->handled = true;
	if (g_flag_mode & 2) event->default_prevented = true;
	forma_test_record_cb(event, userdata);
}

static void forma_test_calls_reset(void) {
	g_call_count = 0;
	g_flag_mode = 0;
}

static size_t forma_test_calls_for(const FormaWidget *widget, FormaEventType type) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].event.type == type && g_calls[i].event.target == widget) count++;
	return count;
}

static size_t forma_test_calls_marker(void *marker) {
	size_t count = 0;
	for (size_t i = 0; i < g_call_count; i++)
		if (g_calls[i].userdata == marker) count++;
	return count;
}

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down, bool repeat) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = repeat;
	SDL_PushEvent(&event);
}

static void forma_test_push_wheel(float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.y = y;
	SDL_PushEvent(&event);
}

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

/* Стакан виджетов высотой 60: row0 y 0..60, row1 y 60..120. */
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

/* ---------- клик-счётчики ---------- */

static int g_click_count;
static int g_change_count;
static bool g_last_checked;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_click_count++;
}

static void forma_test_change_cb(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget; (void)userdata;
	g_change_count++;
	g_last_checked = checked;
}

/* ---------- 1. handled vs prevent_default: доставка на уровне виджета ---------- */

static size_t g_sink_count;

static void forma_test_sink(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sink_count++;
}

static int test_handled_vs_prevent_delivery(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem flags");
	if (!window) return 1;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 2; }

	forma_window_render(window);
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	if (!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_flag_cb, (void *)1) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_record_cb, (void *)2)) {
		forma_window_destroy(window);
		return 3;
	}

	/* handled: второй подписчик не вызван, sink получил (DOWN - единственное
	 * событие кадра: hit-test кнопки не требует предварительного MOVE). */
	forma_test_calls_reset();
	g_flag_mode = 1;
	g_sink_count = 0;
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_marker((void *)1) != 1 || forma_test_calls_marker((void *)2) != 0 ||
		g_sink_count != 1) { forma_window_destroy(window); return 4; }

	/* default_prevented: доставку не останавливает - оба подписчика DOWN
	 * вызваны на новом нажатии. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	g_sink_count = 0;
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 2 || g_sink_count != 1) {
		forma_window_destroy(window);
		return 5;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. MOUSE_DOWN prevent: on_click не срабатывает ---------- */

static int test_prevent_down_blocks_button_click(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem click");
	if (!window) return 10;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 11; }

	forma_window_render(window);
	g_click_count = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_cb, NULL) ||
		!forma_widget_on(rows[0], FORMA_EVENT_MOUSE_DOWN, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(window);
		return 12;
	}

	/* DOWN с prevent: подписка получила событие, press-путь отменён. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_motion(400, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	if (forma_test_calls_for(rows[0], FORMA_EVENT_MOUSE_DOWN) != 1 || g_click_count != 0) {
		forma_window_destroy(window);
		return 13;
	}

	/* UP отдельно: клик в том же кадре не дублируется. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (g_click_count != 0) { forma_window_destroy(window); return 14; }

	/* Контроль: DOWN без prevent - on_click ровно один. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 30);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 30);
	forma_window_render(window);
	if (g_click_count != 1) { forma_window_destroy(window); return 15; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. MOUSE_DOWN prevent: toggle-arm заблокирован ---------- */

static int test_prevent_down_blocks_toggle_arm(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem arm");
	if (!window) return 20;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 21; }

	/* Checkbox ниже кнопок: y 120..160. */
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!checkbox || !root || !forma_widget_add(root, checkbox)) { forma_window_destroy(window); return 22; }

	forma_window_render(window);
	g_change_count = 0;
	if (!forma_checkbox_set_on_change(checkbox, forma_test_change_cb, NULL) ||
		!forma_widget_on(checkbox, FORMA_EVENT_MOUSE_DOWN, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(window);
		return 23;
	}

	/* DOWN с prevent: arm не выполняется, UP не активирует. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_motion(400, 80);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 80);
	forma_window_render(window);
	FormaCheckboxConfig cfg;
	if (forma_test_calls_for(checkbox, FORMA_EVENT_MOUSE_DOWN) != 1 || g_change_count != 0 ||
		!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 24;
	}

	/* Контроль: обычный клик переключает. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 80);
	forma_window_render(window);
	if (g_change_count != 1 || !g_last_checked) { forma_window_destroy(window); return 25; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. MOUSE_UP prevent: release-активация toggle заблокирована ---------- */

static int test_prevent_up_blocks_toggle_activation(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem release");
	if (!window) return 30;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 31; }

	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!checkbox || !root || !forma_widget_add(root, checkbox)) { forma_window_destroy(window); return 32; }

	forma_window_render(window);
	g_change_count = 0;
	if (!forma_checkbox_set_on_change(checkbox, forma_test_change_cb, NULL) ||
		!forma_widget_on(checkbox, FORMA_EVENT_MOUSE_UP, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(window);
		return 33;
	}

	/* DOWN без prevent (arm выполнен), UP с prevent: активация отменена. */
	forma_test_calls_reset();
	forma_test_push_motion(400, 80);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	g_flag_mode = 2;
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 80);
	forma_window_render(window);
	FormaCheckboxConfig cfg;
	if (forma_test_calls_for(checkbox, FORMA_EVENT_MOUSE_UP) != 1 || g_change_count != 0 ||
		!forma_checkbox_get(checkbox, &cfg) || cfg.checked.value) {
		forma_window_destroy(window);
		return 34;
	}

	/* Контроль: обычный DOWN+UP переключает. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 400, 80);
	forma_window_render(window);
	if (g_change_count != 1 || !g_last_checked) { forma_window_destroy(window); return 35; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. MOUSE_DOWN prevent: старт drag slider'а заблокирован ---------- */

static int test_prevent_down_blocks_slider_drag(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem slider");
	if (!window) return 40;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 41; }

	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(50.0f)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!slider || !root || !forma_widget_add(root, slider)) { forma_window_destroy(window); return 42; }

	forma_window_render(window);
	if (!forma_widget_on(slider, FORMA_EVENT_MOUSE_DOWN, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(window);
		return 43;
	}

	/* DOWN с prevent (курсор на thumb центра), движение: drag не стартовал,
	 * значение не менялось. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_motion(400, 80);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	forma_test_push_motion(500, 80);
	forma_window_render(window);
	FormaSliderConfig cfg;
	if (forma_test_calls_for(slider, FORMA_EVENT_MOUSE_DOWN) != 1 ||
		!forma_slider_get(slider, &cfg) || !forma_float_is_set(cfg.value) ||
		cfg.value.value != 50.0f) {
		forma_window_destroy(window);
		return 44;
	}

	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 500, 80);
	forma_window_render(window);

	/* Контроль: press на thumb без prevent, движение вправо - drag идёт. */
	forma_test_calls_reset();
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 80);
	forma_window_render(window);
	forma_test_push_motion(500, 80);
	forma_window_render(window);
	if (!forma_slider_get(slider, &cfg) || !forma_float_is_set(cfg.value) ||
		cfg.value.value <= 50.0f) { forma_window_destroy(window); return 45; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. MOUSE_WHEEL prevent: маршрутизация прокрутки отменена ---------- */

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *scroller;
	FormaWidget *rows[4];
} WheelScene;

static bool forma_test_wheel_scene(WheelScene *scene, const char *title) {
	*scene = (WheelScene){0};
	scene->window = forma_test_window(title);
	if (!scene->window) return false;
	scene->root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!scene->root || !scene->scroller ||
		!forma_window_set_root(scene->window, scene->root) ||
		!forma_widget_add(scene->root, scene->scroller)) return false;
	for (int i = 0; i < 4; i++) {
		scene->rows[i] = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene->rows[i] || !forma_widget_add(scene->scroller, scene->rows[i])) return false;
	}
	return true;
}

static bool forma_test_near(float a, float b) { return fabsf(a - b) <= EPS; }

static int test_prevent_wheel_blocks_routing(void) {
	WheelScene scene;
	if (!forma_test_wheel_scene(&scene, "FormaGUI sem wheel")) return 50;

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	if (!forma_test_near(state->scroll_max.y, 40.0f) || !forma_test_near(state->offset.y, 0.0f)) {
		forma_window_destroy(scene.window);
		return 51;
	}

	/* Подписка prevent на строке под курсором: wheel target = hit-тест. */
	if (!forma_widget_on(scene.rows[1], FORMA_EVENT_MOUSE_WHEEL, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(scene.window);
		return 52;
	}

	/* Кручение с prevent: offset не изменился. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_motion(400, 100);
	forma_test_push_wheel(-1.0f);
	forma_window_render(scene.window);
	if (forma_test_calls_for(scene.rows[1], FORMA_EVENT_MOUSE_WHEEL) != 1 ||
		!forma_test_near(state->offset.y, 0.0f)) { forma_window_destroy(scene.window); return 53; }

	/* Без prevent: шаг применён. */
	forma_test_calls_reset();
	forma_test_push_wheel(-1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) { forma_window_destroy(scene.window); return 54; }

	/* Снова prevent: offset на месте (20). */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_wheel(-1.0f);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 20.0f)) { forma_window_destroy(scene.window); return 55; }

	forma_window_destroy(scene.window);
	return 0;
}

/* ---------- 7. KEY_DOWN scroll-клавиш prevent: keyboard routing отменён ---------- */

static int test_prevent_key_blocks_keyboard_scroll(void) {
	WheelScene scene;
	if (!forma_test_wheel_scene(&scene, "FormaGUI sem keyscroll")) return 60;

	forma_window_render(scene.window);
	FormaScrollState *state = forma_box_scroll(scene.scroller);
	if (!forma_test_near(state->offset.y, 0.0f)) {
		forma_window_destroy(scene.window);
		return 61;
	}

	if (!forma_window_on(scene.window, FORMA_EVENT_KEY_DOWN, forma_test_flag_cb, (void *)1)) {
		forma_window_destroy(scene.window);
		return 62;
	}

	/* PageDown с prevent: routing не выполнен. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_motion(400, 100);
	forma_test_push_key(SDLK_PAGEDOWN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_PAGEDOWN, SDL_KMOD_NONE, false, false);
	forma_window_render(scene.window);
	if (g_call_count == 0 || !forma_test_near(state->offset.y, 0.0f)) {
		forma_window_destroy(scene.window);
		return 63;
	}

	/* Без prevent: PageDown клампится к scroll_max (4 строки: 40). */
	forma_test_calls_reset();
	forma_test_push_key(SDLK_PAGEDOWN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_PAGEDOWN, SDL_KMOD_NONE, false, false);
	forma_window_render(scene.window);
	if (!forma_test_near(state->offset.y, 40.0f)) { forma_window_destroy(scene.window); return 64; }

	forma_window_destroy(scene.window);
	return 0;
}

/* ---------- 8. KEY_DOWN Enter prevent: клавиатурная активация отменена ---------- */

static int test_prevent_enter_blocks_activation(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem enter");
	if (!window) return 70;
	FormaWidget *rows[1] = {0};
	if (!forma_test_rows(window, rows, 1)) { forma_window_destroy(window); return 71; }

	forma_window_render(window);
	g_click_count = 0;
	if (!forma_button_set_on_click(rows[0], forma_test_click_cb, NULL) ||
		!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_flag_cb, (void *)1) ||
		!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 72; }

	/* Enter с prevent: активации нет. */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count != 0) { forma_window_destroy(window); return 73; }

	/* Enter без prevent: активация ровно один. */
	forma_test_calls_reset();
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_click_count != 1) { forma_window_destroy(window); return 74; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. Tab prevent отменяет обход фокуса (0.9.1 §2) ---------- */

static int test_tab_prevent_cancels(void) {
	FormaWindow *window = forma_test_window("FormaGUI sem tab");
	if (!window) return 80;
	FormaWidget *rows[2] = {0};
	if (!forma_test_rows(window, rows, 2)) { forma_window_destroy(window); return 81; }

	forma_window_render(window);
	if (!forma_window_on(window, FORMA_EVENT_KEY_DOWN, forma_test_flag_cb, (void *)1) ||
		!forma_widget_set_focus(rows[0])) { forma_window_destroy(window); return 82; }

	/* Tab с prevent: подписчик получила событие, обход фокуса отменён -
	 * фокус остался на rows[0] (подписчик берёт порядок на себя). */
	forma_test_calls_reset();
	g_flag_mode = 2;
	forma_test_push_key(SDLK_TAB, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_TAB, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (forma_test_calls_marker((void *)1) == 0 ||
		!forma_widget_is_focused(rows[0]) || forma_widget_is_focused(rows[1])) {
		forma_window_destroy(window);
		return 83;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_event_semantics(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_handled_vs_prevent_delivery())) { fprintf(stderr, "test_handled_vs_prevent_delivery: FAIL %d\n", code); return code; }
	if ((code = test_prevent_down_blocks_button_click())) { fprintf(stderr, "test_prevent_down_blocks_button_click: FAIL %d\n", code); return code; }
	if ((code = test_prevent_down_blocks_toggle_arm())) { fprintf(stderr, "test_prevent_down_blocks_toggle_arm: FAIL %d\n", code); return code; }
	if ((code = test_prevent_up_blocks_toggle_activation())) { fprintf(stderr, "test_prevent_up_blocks_toggle_activation: FAIL %d\n", code); return code; }
	if ((code = test_prevent_down_blocks_slider_drag())) { fprintf(stderr, "test_prevent_down_blocks_slider_drag: FAIL %d\n", code); return code; }
	if ((code = test_prevent_wheel_blocks_routing())) { fprintf(stderr, "test_prevent_wheel_blocks_routing: FAIL %d\n", code); return code; }
	if ((code = test_prevent_key_blocks_keyboard_scroll())) { fprintf(stderr, "test_prevent_key_blocks_keyboard_scroll: FAIL %d\n", code); return code; }
	if ((code = test_prevent_enter_blocks_activation())) { fprintf(stderr, "test_prevent_enter_blocks_activation: FAIL %d\n", code); return code; }
	if ((code = test_tab_prevent_cancels())) { fprintf(stderr, "test_tab_prevent_cancels: FAIL %d\n", code); return code; }
	printf("test_event_semantics: OK\n");
	return 0;
}
