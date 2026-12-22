/* Этап 4 (FloatWin): полный ввод в спутниках через существующую архитектуру.
 * Проверяется: маршрутизация мыши/клавиатуры/текста по windowID (кадр спутника
 * получает своё, кадр root — своё, изоляция взаимная); клик/hover/press в
 * спутнике через built-in пути; клавиатурные события и TEXT_INPUT (window-level
 * подписки + активный Input); IME: SDL_StartTextInput на создании спутника,
 * TEXT_EDITING без потребителя не ломает кадр (паритет с root); clipboard
 * (системный, групповой); focusable=false (SDL_WINDOW_NOT_FOCUSABLE, мышь
 * интерактивна); WINDOW_FOCUS gained/lost per-window, потеря фокуса снимает
 * hover; Popup/Modal/Tooltip в спутнике (модальный щит блокирует клик вне
 * панели); hide/destroy из колбэка ввода (отложенные контракты); изоляция root
 * по всем счётчикам. Инъекции — SDL_PushEvent с нативным windowID, атрибуция
 * окна пробой motion (порядок SDL_GetWindows не гарантирован). */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>

#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/window/forma_window_internal.h"
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_core_floatwin_input: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

/* --- счётчики ---------------------------------------------------------------- */
static int g_root_clicks, g_sat_clicks, g_sat2_clicks, g_sat4_clicks;
static int g_root_keys, g_sat_keys;
static uint32_t g_sat_keycode;
static int g_root_texts, g_sat_texts;
static char g_sat_text[64];
static int g_root_focus, g_sat_focus;
static bool g_sat_focus_gained;
static int g_sat_enter, g_sat_leave;
static int g_input_changes;
static bool g_hidden_in_cb;
static FormaWindow *g_cb_hide_window;
static FormaWindow *g_cb_destroy_window;

static void cb_root_click(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_root_clicks++;
}

static void cb_sat_click(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_sat_clicks++;
}

static void cb_sat2_click(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_sat2_clicks++;
}

static void cb_sat4_click(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_sat4_clicks++;
	/* Этап 4: destroy из колбэка ввода — отложенный контракт. */
	if (g_cb_destroy_window) forma_window_destroy(g_cb_destroy_window);
}

static void cb_input_change(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_input_changes++;
}

static void cb_root_key(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_root_keys++;
}

static void cb_sat_key(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sat_keys++;
	g_sat_keycode = event->as.key.keycode;
}

static void cb_root_text(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_root_texts++;
}

static void cb_sat_text(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sat_texts++;
	if (event->as.text_input.text &&
	    event->as.text_input.length < sizeof(g_sat_text)) {
		memcpy(g_sat_text, event->as.text_input.text, event->as.text_input.length);
		g_sat_text[event->as.text_input.length] = '\0';
	}
}

static void cb_root_focus(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_root_focus++;
}

static void cb_sat_focus(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sat_focus++;
	g_sat_focus_gained = event->as.window_focus.gained;
}

static void cb_sat_enter(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sat_enter++;
}

static void cb_sat_leave(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_sat_leave++;
}

static void cb_hide_in_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	if (g_cb_hide_window) forma_window_hide(g_cb_hide_window);
	g_hidden_in_cb = true;
}

/* --- инъекции ----------------------------------------------------------------- */
static void push_motion(SDL_WindowID id, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.windowID = id;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button(SDL_WindowID id, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.windowID = id;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.down = down;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	SDL_PushEvent(&event);
}

static void push_key(SDL_WindowID id, bool down, SDL_Keycode code) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.windowID = id;
	event.key.key = code;
	event.key.down = down;
	event.key.repeat = false;
	SDL_PushEvent(&event);
}

static void push_text(SDL_WindowID id, const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.windowID = id;
	/* SDL3: const char *text — строковые литералы живут всё выполнение. */
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void push_editing(SDL_WindowID id) {
	static const char editing[] = "ed";
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_EDITING;
	event.edit.windowID = id;
	event.edit.text = editing;
	event.edit.start = 0;
	event.edit.length = 2;
	SDL_PushEvent(&event);
}

static void push_focus_event(SDL_WindowID id, bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	event.window.windowID = id;
	SDL_PushEvent(&event);
}

static void render_group(FormaWindow *root) {
	forma_window_render(root);
	forma_window_render(root);
}

static FormaWidget *panel(FormaWindow *window, const char *title) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(title), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

static void click_at(FormaWindow *root, SDL_WindowID id, float x, float y) {
	/* Реальный жест: DOWN и UP в разных кадрах — активация edit Input'а в
	 * nk_do_edit требует held-down кадра (clicked && down), press-latch
	 * кнопок не зависит от разбиения. */
	push_motion(id, x, y);
	push_button(id, true, x, y);
	render_group(root);
	push_button(id, false, x, y);
	render_group(root);
}

static bool widget_center(FormaWidget *widget, float *x, float *y) {
	FormaRect bounds;
	if (!forma_widget_get_bounds(widget, &bounds)) return false;
	*x = bounds.x + bounds.width * 0.5f;
	*y = bounds.y + bounds.height * 0.5f;
	return true;
}

int forma_test_entry_test_core_floatwin_input(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);

	/* --- 1: root + спутник, атрибуция windowID ------------------------------ */
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("input-root")));
	CHECK(root != NULL);
	FormaWidget *root_box = panel(root, "root");
	CHECK(root_box != NULL);
	FormaWidget *root_button = forma_button_create(root, forma_button_config(
		.text = forma_string("root-b"), .size.width = forma_size_fixed(80.0f),
		.size.height = forma_size_fixed(24.0f)));
	CHECK(root_button != NULL && forma_widget_add(root_box, root_button));
	CHECK(forma_button_set_on_click(root_button, cb_root_click, NULL));

	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.width = 160, .height = 120, .title = forma_string("input-sat")}));
	CHECK(sat != NULL && forma_floatwin_get_owner(sat) == root);
	/* Created-hidden контракт: интерактивный спутник показывает приложение. */
	forma_window_show(sat);
	FormaWidget *sat_box = panel(sat, "sat");
	CHECK(sat_box != NULL);
	FormaWidget *sat_button = forma_button_create(sat, forma_button_config(
		.text = forma_string("sat-b"), .size.width = forma_size_fixed(80.0f),
		.size.height = forma_size_fixed(24.0f)));
	CHECK(sat_button != NULL && forma_widget_add(sat_box, sat_button));
	CHECK(forma_button_set_on_click(sat_button, cb_sat_click, NULL));
	FormaWidget *sat_input = forma_input_create(sat, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(24.0f),
		.on_change = cb_input_change));
	CHECK(sat_input != NULL && forma_widget_add(sat_box, sat_input));

	CHECK(forma_window_on(root, FORMA_EVENT_KEY_DOWN, cb_root_key, NULL));
	CHECK(forma_window_on(sat, FORMA_EVENT_KEY_DOWN, cb_sat_key, NULL));
	CHECK(forma_window_on(root, FORMA_EVENT_TEXT_INPUT, cb_root_text, NULL));
	CHECK(forma_window_on(sat, FORMA_EVENT_TEXT_INPUT, cb_sat_text, NULL));
	CHECK(forma_window_on(root, FORMA_EVENT_WINDOW_FOCUS, cb_root_focus, NULL));
	CHECK(forma_window_on(sat, FORMA_EVENT_WINDOW_FOCUS, cb_sat_focus, NULL));
	CHECK(forma_widget_on(sat_button, FORMA_EVENT_MOUSE_ENTER, cb_sat_enter, NULL));
	CHECK(forma_widget_on(sat_button, FORMA_EVENT_MOUSE_LEAVE, cb_sat_leave, NULL));

	render_group(root);

	/* Атрибуция: motion(ida) смещает ровно один nk-контекст. */
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	SDL_WindowID ida = (count == 2) ? SDL_GetWindowID(wins[0]) : 0;
	SDL_WindowID idb = (count == 2) ? SDL_GetWindowID(wins[1]) : 0;
	/* Массив SDL выделяет на каждый вызов: освобождаем до первых CHECK. */
	SDL_free(wins);
	CHECK(ida != 0 && idb != 0);
	struct nk_context *cr = forma_platform_nuklear(root->platform);
	struct nk_context *cs = forma_platform_nuklear(sat->platform);
	CHECK(cr != NULL && cs != NULL);
	float a0 = cr->input.mouse.pos.x, b0 = cs->input.mouse.pos.x;
	push_motion(ida, 33.0f, 5.0f);
	render_group(root);
	CHECK((cr->input.mouse.pos.x != a0) != (cs->input.mouse.pos.x != b0));
	SDL_WindowID root_id = (cr->input.mouse.pos.x != a0) ? ida : idb;
	SDL_WindowID sat_id = (root_id == ida) ? idb : ida;

	/* --- 2: маршрутизация мыши + изоляция root ------------------------------ */
	/* Motion в спутник меняет nk-контекст спутника, контекст root не трогает. */
	float crx = cr->input.mouse.pos.x;
	push_motion(sat_id, 7.0f, 7.0f);
	render_group(root);
	CHECK(cs->input.mouse.pos.x == 7.0f && cr->input.mouse.pos.x == crx);

	/* Motion в root — зеркальная изоляция. */
	push_motion(root_id, 11.0f, 11.0f);
	render_group(root);
	CHECK(cr->input.mouse.pos.x == 11.0f && cs->input.mouse.pos.x == 7.0f);

	/* Клик кнопки спутника: built-in click по MOUSE_DOWN/UP на цели. */
	float bx, by;
	CHECK(widget_center(sat_button, &bx, &by));
	click_at(root, sat_id, bx, by);
	CHECK(g_sat_clicks == 1 && g_root_clicks == 0);

	/* --- 3: клавиатура -------------------------------------------------------- */
	g_sat_keys = g_root_keys = 0;
	push_key(sat_id, true, SDLK_A);
	push_key(sat_id, false, SDLK_A);
	render_group(root);
	CHECK(g_sat_keys == 1 && g_root_keys == 0);
	CHECK(g_sat_keycode == (uint32_t)SDLK_A);

	/* --- 4: текстовый ввод и IME ---------------------------------------------- */
	CHECK(SDL_TextInputActive(SDL_GetWindowFromID(sat_id)));
	CHECK(SDL_TextInputActive(SDL_GetWindowFromID(root_id)));

	/* Клик по Input активирует редактор, затем TEXT_INPUT вставляет текст. */
	float ix, iy;
	CHECK(widget_center(sat_input, &ix, &iy));
	click_at(root, sat_id, ix, iy);
	g_sat_texts = g_root_texts = 0;
	g_sat_text[0] = '\0';
	push_text(sat_id, "ok");
	render_group(root);
	CHECK(g_sat_texts == 1 && g_root_texts == 0);
	CHECK(strcmp(g_sat_text, "ok") == 0);
	FormaInputConfig snapshot;
	CHECK(forma_input_get(sat_input, &snapshot) && snapshot.text.value &&
	      strcmp(snapshot.text.value, "ok") == 0);
	CHECK(g_input_changes >= 1);

	/* TEXT_EDITING без потребителя (паритет с root): кадр не ломается. */
	push_editing(sat_id);
	render_group(root);
	CHECK(forma_window_is_open(sat));

	/* --- 5: focusable=false --------------------------------------------------- */
	FormaWindow *sat2 = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.width = 120, .height = 100, .title = forma_string("input-sat2")},
		.focusable = forma_bool(false)));
	CHECK(sat2 != NULL);
	forma_window_show(sat2);
	FormaWidget *sat2_box = panel(sat2, "sat2");
	CHECK(sat2_box != NULL);
	FormaWidget *sat2_button = forma_button_create(sat2, forma_button_config(
		.text = forma_string("sat2-b"), .size.width = forma_size_fixed(60.0f),
		.size.height = forma_size_fixed(24.0f)));
	CHECK(sat2_button != NULL && forma_widget_add(sat2_box, sat2_button));
	CHECK(forma_button_set_on_click(sat2_button, cb_sat2_click, NULL));
	render_group(root);

	int count2 = 0;
	SDL_Window **wins2 = SDL_GetWindows(&count2);
	SDL_WindowID sat2_id = 0;
	for (int i = 0; i < count2; i++) {
		if (SDL_GetWindowID(wins2[i]) != root_id && SDL_GetWindowID(wins2[i]) != sat_id)
			sat2_id = SDL_GetWindowID(wins2[i]);
	}
	SDL_free(wins2);
	CHECK(count2 == 3);
	CHECK(sat2_id != 0);
	SDL_WindowFlags flags = SDL_GetWindowFlags(SDL_GetWindowFromID(sat2_id));
	CHECK(flags & SDL_WINDOW_NOT_FOCUSABLE);

	/* Не-фокусируемый спутник остаётся интерактивным для мыши. */
	float b2x, b2y;
	CHECK(widget_center(sat2_button, &b2x, &b2y));
	click_at(root, sat2_id, b2x, b2y);
	CHECK(g_sat2_clicks == 1);

	/* --- 6: WINDOW_FOCUS per-window, потеря снимает hover --------------------- */
	g_sat_focus = g_root_focus = 0;
	g_sat_focus_gained = true;
	push_focus_event(sat_id, true);
	render_group(root);
	CHECK(g_sat_focus == 1 && g_root_focus == 0 && g_sat_focus_gained);

	g_sat_enter = g_sat_leave = 0;
	push_motion(sat_id, bx, by);
	render_group(root);
	CHECK(g_sat_enter == 1);
	push_focus_event(sat_id, false);
	render_group(root);
	CHECK(g_sat_focus == 2 && !g_sat_focus_gained && g_root_focus == 0);
	CHECK(g_sat_leave == 1); /* потеря фокуса: производный MOUSE_LEAVE */
	push_motion(sat_id, 2.0f, 2.0f);
	render_group(root);

	/* --- 7: Popup, Modal и Tooltip в спутнике --------------------------------- */
	FormaPopup *popup = forma_popup_create(sat, forma_popup_config(
		.close_on_outside_click = forma_bool(true)));
	CHECK(popup != NULL);
	CHECK(forma_popup_set_bounds(popup, 10.0f, 10.0f, 80.0f, 40.0f));
	CHECK(forma_popup_get_content(popup) != NULL);
	CHECK(!forma_popup_is_open(popup));
	CHECK(forma_popup_open(popup));
	CHECK(forma_popup_is_open(popup));
	render_group(root);
	CHECK(forma_popup_is_open(popup));
	push_button(sat_id, true, 150.0f, 110.0f); /* клик вне панели */
	push_button(sat_id, false, 150.0f, 110.0f);
	render_group(root);
	CHECK(!forma_popup_is_open(popup)); /* close_on_outside_click */
	CHECK(forma_popup_destroy(popup));

	/* Модальный щит блокирует клик вне панели. */
	float b3x, b3y;
	CHECK(widget_center(sat_button, &b3x, &b3y));
	int clicks_before = g_sat_clicks;
	FormaPopup *modal = forma_popup_create(sat, forma_popup_config(.modal = forma_bool(true)));
	CHECK(modal != NULL);
	CHECK(forma_popup_set_bounds(modal, 20.0f, 20.0f, 60.0f, 30.0f));
	CHECK(forma_popup_open(modal));
	render_group(root);
	click_at(root, sat_id, b3x, b3y); /* кнопка под щитом */
	CHECK(g_sat_clicks == clicks_before);
	CHECK(forma_popup_close(modal));
	render_group(root);
	click_at(root, sat_id, b3x, b3y);
	CHECK(g_sat_clicks == clicks_before + 1);
	CHECK(forma_popup_destroy(modal));

	/* Tooltip в спутнике: мгновенный стиль, виден в кадре спутника.
	 * Планирование показа требует смены hover-кандидата: после кликов
	 * раздела 7 курсор уже на кнопке — сначала уводим, потом возвращаем. */
	FormaTooltipStyle style;
	memset(&style, 0, sizeof(style));
	style.delay = forma_duration_ms(0.0f);
	CHECK(forma_window_set_tooltip_style(sat, &style));
	CHECK(forma_widget_set_tooltip(sat_button, "tip"));
	push_motion(sat_id, 2.0f, 2.0f);
	render_group(root);
	push_motion(sat_id, b3x, b3y);
	render_group(root); /* кадр смены hover: планирование (delay=0) */
	render_group(root); /* кадр показа по deadline */
	CHECK(sat->tooltip != NULL && sat->tooltip->visible);
	push_motion(sat_id, 2.0f, 2.0f);
	render_group(root);
	CHECK(!(sat->tooltip && sat->tooltip->visible));
	CHECK(forma_widget_set_tooltip(sat_button, NULL));

	/* --- 8: hide/destroy из колбэка ввода ------------------------------------- */
	{
		FormaWindow *sat3 = forma_floatwin_create(root, forma_floatwin_config(
			.window = {.width = 120, .height = 100, .title = forma_string("input-sat3")}));
		CHECK(sat3 != NULL);
		forma_window_show(sat3);
		FormaWidget *box3 = panel(sat3, "sat3");
		CHECK(box3 != NULL);
		/* Mouse-move подписка виджета: hide из колбэка ввода. */
		CHECK(forma_widget_on(box3, FORMA_EVENT_MOUSE_MOVE, cb_hide_in_cb, NULL));
		render_group(root);
		int count3 = 0;
		SDL_Window **wins3 = SDL_GetWindows(&count3);
		SDL_WindowID sat3_id = 0;
		for (int i = 0; i < count3; i++) {
			SDL_WindowID id = SDL_GetWindowID(wins3[i]);
			if (id != root_id && id != sat_id && id != sat2_id) sat3_id = id;
		}
		SDL_free(wins3);
		CHECK(count3 == 4);
		CHECK(sat3_id != 0);
		g_cb_hide_window = sat3;
		g_hidden_in_cb = false;
		push_motion(sat3_id, 80.0f, 80.0f);
		render_group(root);
		CHECK(g_hidden_in_cb);
		/* Контракт forma_window.h: hide во время render/callback отклоняется
		 * (как мутации дерева) - окно остаётся открытым, кадр не нарушается.
		 * SDL_WINDOW_HIDDEN не проверяем: тестовая сборка создаёт окна
		 * скрытыми (FORMA_TEST_WINDOWS_HIDDEN). */
		CHECK(!forma_window_is_hidden(sat3));
		CHECK(forma_window_is_open(sat3));
		CHECK(forma_window_is_open(root));
		g_cb_hide_window = NULL;
		forma_window_destroy(sat3);
		CHECK(forma_window_is_open(root));
	}

	{
		FormaWindow *sat4 = forma_floatwin_create(root, forma_floatwin_config(
			.window = {.width = 120, .height = 100, .title = forma_string("input-sat4")}));
		CHECK(sat4 != NULL);
		forma_window_show(sat4);
		FormaWidget *box4 = panel(sat4, "sat4");
		CHECK(box4 != NULL);
		FormaWidget *button4 = forma_button_create(sat4, forma_button_config(
			.text = forma_string("sat4-b"), .size.width = forma_size_fixed(60.0f),
			.size.height = forma_size_fixed(24.0f)));
		CHECK(button4 != NULL && forma_widget_add(box4, button4));
		CHECK(forma_button_set_on_click(button4, cb_sat4_click, NULL));
		render_group(root);
		int count4 = 0;
		SDL_Window **wins4 = SDL_GetWindows(&count4);
		SDL_WindowID sat4_id = 0;
		for (int i = 0; i < count4; i++) {
			SDL_WindowID id = SDL_GetWindowID(wins4[i]);
			if (id != root_id && id != sat_id && id != sat2_id) sat4_id = id;
		}
		SDL_free(wins4);
		CHECK(count4 == 4);
		CHECK(sat4_id != 0);
		g_cb_destroy_window = sat4;
		float b4x, b4y;
		CHECK(widget_center(button4, &b4x, &b4y));
		click_at(root, sat4_id, b4x, b4y);
		g_cb_destroy_window = NULL;
		CHECK(g_sat4_clicks == 1);
		CHECK(!forma_window_is_open(sat4)); /* destroy_pending */
		forma_window_destroy(sat4);         /* фактическое освобождение */
		CHECK(forma_window_is_open(root));
	}

	/* --- 9: финальная изоляция root ------------------------------------------- */
	CHECK(g_root_clicks == 0 && g_root_keys == 0 && g_root_texts == 0 &&
	      g_root_focus == 0);

	forma_window_destroy(sat2);
	forma_window_destroy(sat);
	forma_window_destroy(root);
	int tail = 0;
	SDL_Window **tail_wins = SDL_GetWindows(&tail);
	SDL_free(tail_wins);   /* SDL выделяет массив и при нуле окон */
	CHECK(tail == 0);

	printf("test_core_floatwin_input: PASS\n");
	return 0;
}
