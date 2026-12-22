#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Popup-компонент (0.9.3): единый механизм popup/модальности.
 *
 * Открытие/закрытие (explicit/outside-click/Escape), кликабельность контента
 * поверх основного дерева, блокировка основного дерева площадью панели,
 * модальный щит + scope фокуса (Dialog), anchor-позиционирование, open_at
 * (context menu), auto-close при удалении контента, destroy с поддеревом.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render; click - split
 * по кадрам (DOWN/UP), on_click - на down-edge.
 */

static int g_main_clicks;
static int g_popup_clicks;
static int g_dialog_clicks;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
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

static bool forma_test_near(float value, float expected) {
	float diff = value - expected;
	if (diff < 0.0f) diff = -diff;
	return diff <= 1.5f;
}

/* Основное дерево: full-width кнопка высотой 60 в top-left. */
static FormaWidget *forma_test_main_tree(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("main"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.on_click = forma_test_click_cb, .userdata = &g_main_clicks
	));
	if (!button || !forma_widget_add(root, button)) return NULL;
	return root;
}

/* Popup с одной кнопкой (0,0,w,h) внутри панели. */
static FormaWidget *forma_test_popup_button(FormaWindow *window, FormaPopup *popup, int *counter, float width, float height) {
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host || !window) return NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(width), .size.height = forma_size_fixed(height),
		.on_click = forma_test_click_cb, .userdata = counter
	));
	if (!button || !forma_widget_add(host, button)) return NULL;
	return button;
}

/* ---------- 1. открытие, кликабельность, блокировка ---------- */

static int test_popup_clickability(void) {
	g_main_clicks = 0;
	g_popup_clicks = 0;
	FormaWindow *window = forma_test_window("popup clickability");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(true)));
	if (!popup) return 3;
	FormaWidget *item = forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f);
	if (!item) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 10.0f, 200.0f, 120.0f)) return 5;
	if (forma_popup_open(popup) == false) return 6;
	if (!forma_popup_is_open(popup)) return 7;
	forma_window_render(window);

	/* bounds item: панель (100,10), кнопка в (0,0) группы с padding 0 */
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 8;
	if (!forma_test_near(rect.x, 100.0f) || !forma_test_near(rect.y, 10.0f)) {
		fprintf(stderr, "DBG item bounds: %.1f %.1f %.1f %.1f\n", rect.x, rect.y, rect.width, rect.height);
		return 9;
	}

	/* клик по item (панель перекрывает main-кнопку в этой точке) */
	forma_test_push_motion(150.0f, 40.0f);
	forma_test_push_button(1, true, 150.0f, 40.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 150.0f, 40.0f);
	forma_window_render(window);
	if (g_popup_clicks != 1) return 10;
	if (g_main_clicks != 0) return 11;

	/* клик вне панели -> main-кнопка; outside-click закрывает панель;
	 * built-in press под закрывающим кликом отменён */
	forma_test_push_button(1, true, 400.0f, 30.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 30.0f);
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 12;
	if (g_main_clicks != 0) return 13;

	/* повторный клик после закрытия доходит до main-кнопки */
	forma_test_push_button(1, true, 400.0f, 30.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 30.0f);
	forma_window_render(window);
	if (g_main_clicks != 1) return 14;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Escape ---------- */

static int test_popup_escape(void) {
	FormaWindow *window = forma_test_window("popup escape");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 3;
	if (!forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f)) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);

	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 7;

	/* та же панель без опции: Escape не закрывает */
	FormaPopup *plain = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(false)));
	if (!plain || !forma_test_popup_button(window, plain, &g_popup_clicks, 200.0f, 60.0f)) return 8;
	if (!forma_popup_set_bounds(plain, 100.0f, 100.0f, 200.0f, 120.0f)) return 9;
	if (!forma_popup_open(plain)) return 10;
	forma_window_render(window);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (!forma_popup_is_open(plain)) return 11;

	forma_popup_destroy(plain);
	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 2b. EVT-25 (variant C): Escape закрывает панель и всё равно
 * доставляется window-подписчикам (observer ставит default_prevented, не
 * handled); built-in/native-потребление Escape погашено флагом. ---------- */

static int g_escape_sub_downs;
static int g_escape_sub_ups;
static int g_escape_down_prevented;
static int g_escape_up_prevented;

static void escape_delivery_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->type == FORMA_EVENT_KEY_DOWN) {
		g_escape_sub_downs++;
		if (event->default_prevented) g_escape_down_prevented++;
	} else if (event->type == FORMA_EVENT_KEY_UP) {
		g_escape_sub_ups++;
		if (event->default_prevented) g_escape_up_prevented++;
	}
}

static int test_popup_escape_delivery(void) {
	FormaWindow *window = forma_test_window("popup escape delivery");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	g_escape_sub_downs = g_escape_sub_ups = g_escape_down_prevented = g_escape_up_prevented = 0;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 5;
	if (!forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f)) return 6;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 7;
	if (!forma_popup_open(popup)) return 8;
	forma_window_render(window);

	/* Пользовательская подписка зарегистрирована ПОСЛЕ панели (подписки
	 * уровня окна идут в порядке регистрации) — variant C гарантирует, что
	 * Escape не коротится закрытием панели и доходит до подписчика; флаг
	 * default_prevented подписчик, идущий за панелью, уже видит. */
	FormaSubscription sub = forma_window_on(window, FORMA_EVENT_KEY_DOWN, escape_delivery_cb, NULL);
	if (!sub) return 9;
	FormaSubscription sub_up = forma_window_on(window, FORMA_EVENT_KEY_UP, escape_delivery_cb, NULL);
	if (!sub_up) return 10;

	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true, false);
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 11;            /* закрыта подпиской панели — ок */
	if (g_escape_sub_downs != 1) return 12;               /* подписчик получил Escape, не коротился */
	if (g_escape_down_prevented != 1 || g_escape_up_prevented != 0) return 13; /* именно KEY_DOWN помечен */

	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	/* KEY_UP не трогается попапом: доставляется без флага prevent. */
	if (g_escape_sub_ups != 1 || g_escape_up_prevented != 0) return 14;

	forma_window_off(window, sub);
	forma_window_off(window, sub_up);
	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. anchor ---------- */

static int test_popup_anchor(void) {
	FormaWindow *window = forma_test_window("popup anchor");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	/* anchor: main-кнопка, bounds (0,0,800,60). */
	FormaWidget *root = forma_window_get_root(window);
	FormaTree *tree = &window->tree;
	FormaNodeIndex root_node = forma_tree_find(tree, forma_object_id(&root->object));
	FormaWidget *anchor = forma_tree_widget(tree, forma_tree_first_child(tree, root_node));
	if (!anchor) return 3;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!popup) return 4;
	FormaWidget *item = forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f);
	if (!item) return 5;
	if (!forma_popup_set_bounds(popup, 10.0f, 70.0f, 200.0f, 120.0f)) return 6;
	if (!forma_popup_set_anchor(popup, anchor)) return 7;
	if (!forma_popup_open(popup)) return 8;
	forma_window_render(window);

	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 9;
	/* anchor (0,0) + offset (10,70) */
	if (!forma_test_near(rect.x, 10.0f) || !forma_test_near(rect.y, 70.0f)) return 10;

	/* clear_anchor: координаты становятся абсолютными (10,70 без изменений) */
	if (!forma_popup_close(popup)) return 11;
	if (!forma_popup_clear_anchor(popup)) return 12;
	if (!forma_popup_open(popup)) return 13;
	forma_window_render(window);
	if (!forma_widget_get_bounds(item, &rect)) return 14;
	if (!forma_test_near(rect.x, 10.0f) || !forma_test_near(rect.y, 70.0f)) return 15;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* SONUS D05/D15: удаление anchor собирает overlay — popup обязан
 * восстанавливаться (новый anchor + повторный open); set_anchor(NULL)
 * отвязывает по контракту заголовка. */
static int test_popup_anchor_destroy_recover(void) {
	FormaWindow *window = forma_test_window("popup anchor recover");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *anchor_a = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)));
	FormaWidget *anchor_b = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)));
	if (!anchor_a || !anchor_b ||
		!forma_widget_add(root, anchor_a) || !forma_widget_add(root, anchor_b)) return 3;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	if (!popup) return 4;
	FormaWidget *item = forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f);
	if (!item) return 5;
	if (!forma_popup_set_bounds(popup, 10.0f, 70.0f, 200.0f, 120.0f)) return 6;
	if (!forma_popup_set_anchor(popup, anchor_a)) return 7;
	if (!forma_popup_open(popup)) return 8;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 9;
	if (!forma_popup_close(popup)) return 10;

	/* D15: set_anchor(NULL) отвязывает (контракт forma_popup.h:91). */
	if (!forma_popup_set_anchor(popup, NULL)) return 11;
	if (!forma_popup_open(popup)) return 12;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 13;
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 14;
	if (!forma_test_near(rect.x, 10.0f) || !forma_test_near(rect.y, 70.0f)) return 15;
	if (!forma_popup_close(popup)) return 16;

	/* Снова anchor A, затем удаление anchor A: overlay собирается. */
	if (!forma_popup_set_anchor(popup, anchor_a)) return 17;
	if (!forma_popup_open(popup)) return 18;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 19;
	if (!forma_widget_delete(anchor_a)) return 20;
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 21; /* авто-закрытие */

	/* D05: восстановление — новый anchor B, повторное открытие. */
	if (!forma_popup_set_anchor(popup, anchor_b)) return 22;
	if (!forma_popup_open(popup)) return 23;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 24;
	if (!forma_widget_get_bounds(item, &rect)) return 25;
	/* anchor B по фактическим bounds (после удаления A список сдвинулся)
	 * + offset (10,70). */
	FormaRect brect;
	if (!forma_widget_get_bounds(anchor_b, &brect)) return 25;
	if (!forma_test_near(rect.x, brect.x + 10.0f) || !forma_test_near(rect.y, brect.y + 70.0f)) return 26;
	if (!forma_popup_close(popup)) return 27;
	if (forma_popup_is_open(popup)) return 28;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. модальный Dialog ---------- */

static int test_dialog_modality(void) {
	g_main_clicks = 0;
	g_dialog_clicks = 0;
	FormaWindow *window = forma_test_window("dialog modality");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;

	/* main Input с фокусом поверх кнопки: модальность сбрасывает фокус */
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(40.0f)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!input || !forma_widget_add(root, input)) return 3;
	forma_window_render(window);
	if (!forma_widget_set_focus(input)) return 4;
	forma_window_render(window);
	if (forma_window_get_focused(window) != input) return 5;

	FormaPopup *dialog = forma_popup_create(window, forma_popup_config(
		.modal = forma_bool(true), .close_on_escape = forma_bool(true)
	));
	if (!dialog) return 6;
	FormaWidget *host = forma_popup_get_content(dialog);
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("ok"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f),
		.on_click = forma_test_click_cb, .userdata = &g_dialog_clicks
	));
	if (!item || !forma_widget_add(host, item)) return 7;
	if (!forma_popup_set_bounds(dialog, 200.0f, 200.0f, 400.0f, 200.0f)) return 8;
	if (!forma_popup_open(dialog)) return 9;
	forma_window_render(window);

	/* фокус вне контента сброшен */
	if (forma_window_get_focused(window) != NULL) return 10;

	/* клик по main-кнопке под щитом не активирует */
	forma_test_push_motion(400.0f, 30.0f);
	forma_test_push_button(1, true, 400.0f, 30.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 30.0f);
	forma_window_render(window);
	if (g_main_clicks != 0) return 11;

	/* клик по item диалога работает: точка - центр фактических bounds
	 * (Box центрирует ребёнка по поперечной оси) */
	FormaRect irect;
	if (!forma_widget_get_bounds(item, &irect)) return 12;
	float cx = irect.x + irect.width * 0.5f;
	float cy = irect.y + irect.height * 0.5f;
	forma_test_push_motion(cx, cy);
	forma_test_push_button(1, true, cx, cy);
	forma_window_render(window);
	forma_test_push_button(1, false, cx, cy);
	forma_window_render(window);
	if (g_dialog_clicks != 1) return 12;

	/* Tab: порядок только из контента диалога */
	forma_test_push_key(SDLK_TAB, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_TAB, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (forma_window_get_focused(window) != item) return 13;

	/* Escape закрывает диалог */
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (forma_popup_is_open(dialog)) return 14;

	/* регионы кадра N-1 ещё содержат щит закрытой панели: холостой кадр
	 * коммитит регионы без щита */
	forma_window_render(window);

	/* после закрытия main-кнопка снова доступна */
	forma_test_push_motion(400.0f, 30.0f);
	forma_test_push_button(1, true, 400.0f, 30.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 400.0f, 30.0f);
	forma_window_render(window);
	if (g_main_clicks != 1) return 15;

	forma_popup_destroy(dialog);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. open_at (context menu) ---------- */

static int test_popup_open_at(void) {
	FormaWindow *window = forma_test_window("popup open_at");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *menu = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(true)));
	if (!menu) return 3;
	if (!forma_test_popup_button(window, menu, &g_popup_clicks, 180.0f, 40.0f)) return 4;
	if (!forma_popup_set_bounds(menu, 0.0f, 0.0f, 180.0f, 120.0f)) return 5;
	if (!forma_popup_open_at(menu, 310.0f, 210.0f)) return 6;
	forma_window_render(window);

	FormaWidget *host = forma_popup_get_content(menu);
	FormaWidget *item = host ? forma_tree_widget(&window->tree,
		forma_tree_first_child(&window->tree,
			forma_tree_find(&window->tree, forma_object_id(&host->object)))) : NULL;
	if (!item) return 7;
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 8;
	if (!forma_test_near(rect.x, 310.0f) || !forma_test_near(rect.y, 210.0f)) return 9;

	forma_popup_destroy(menu);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. lifecycle: удаление содержимого/хоста, destroy ---------- */

static int test_popup_lifecycle(void) {
	g_popup_clicks = 0;
	g_main_clicks = 0;
	FormaWindow *window = forma_test_window("popup lifecycle");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!popup) return 3;
	FormaWidget *item = forma_test_popup_button(window, popup, &g_popup_clicks, 200.0f, 60.0f);
	if (!item) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 5;
	if (!forma_popup_open(popup)) return 6;
	forma_window_render(window);

	/* удаление содержимого не закрывает панель: owner (content-хост) жив */
	if (!forma_widget_delete(item)) return 7;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 8;

	/* панель переоткрывается с пустым хостом */
	if (!forma_popup_close(popup)) return 9;
	if (!forma_popup_open(popup)) return 10;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 11;

	/* удаление хоста (owner) публичным API закрывает и убирает overlay */
	FormaWidget *host = forma_popup_get_content(popup);
	FormaObjectId host_id = forma_object_id(&host->object);
	if (!forma_widget_delete(host)) return 12;
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 13;

	/* destroy после внешнего удаления хоста: освобождать content нельзя,
	 * окно продолжает работать */
	if (!forma_popup_destroy(popup)) return 14;
	forma_window_render(window);
	FormaTree *tree = &window->tree;
	if (forma_tree_find(tree, host_id) != FORMA_NODE_INVALID) return 15;

	if (g_main_clicks != 0) return 16;
	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. anchored popup из on_click (same-frame flow) ----------
 *
 * Регрессия: set_anchor из on_click во время traversal сбрасывал
 * anchor_seen ПОСЛЕ захвата anchor этого кадра, и forma_overlay_render
 * закрывал панель в кадре открытия (open=false навсегда). Фикс:
 * forma_popup_sync_anchor заливает границы anchor из
 * forma_widget_get_bounds и помечает anchor_seen (forma_overlay.c
 * forma_overlay_set_anchor больше не сбрасывает handshake). */

typedef struct {
	FormaPopup *popup;
	FormaWidget *opener;
} AnchoredCtx;

static void anchored_open_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	AnchoredCtx *ctx = userdata;
	(void)forma_popup_set_anchor(ctx->popup, ctx->opener);
	(void)forma_popup_set_bounds(ctx->popup, 0.0f, 36.0f, 320.0f, 140.0f);
	(void)forma_popup_open(ctx->popup);
}

static int test_popup_anchor_from_click(void) {
	g_popup_clicks = 0;
	FormaWindow *window = forma_test_window("popup anchored click");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	/* Box вертикальный центрирует: fixed 200x34 -> (300,0,200,34). */
	AnchoredCtx ctx;
	ctx.opener = forma_button_create(window, forma_button_config(
		.text = forma_string("open"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(34.0f),
		.on_click = anchored_open_cb, .userdata = &ctx));
	if (!ctx.opener || !forma_widget_add(root, ctx.opener)) return 3;
	ctx.popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true)));
	if (!ctx.popup) return 4;
	/* FILL-ширина: bounds не зависят от cross-alignment Box'а. */
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .on_click = forma_test_click_cb, .userdata = &g_popup_clicks));
	if (!item || !forma_widget_add(forma_popup_get_content(ctx.popup), item)) return 5;
	if (!forma_widget_set_dimensions(item, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)})) return 5;

	forma_window_render(window);
	forma_window_render(window);

	/* Клик по opener: DOWN-кадр открывает панель из on_click; панель
	 * обязана пережить overlay-render этого же кадра. */
	forma_test_push_motion(400.0f, 17.0f);
	forma_test_push_button(1, true, 400.0f, 17.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(ctx.popup)) return 6;
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, ctx.popup->overlay_id, &resolved)) return 7;
	/* anchor (300,0) + offset (0,36), размер панели (320,140) */
	if (!forma_test_near(resolved.x, 300.0f) || !forma_test_near(resolved.y, 36.0f) ||
		!forma_test_near(resolved.width, 320.0f) || !forma_test_near(resolved.height, 140.0f)) return 8;
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 9;
	if (!forma_test_near(rect.x, 300.0f) || !forma_test_near(rect.y, 36.0f) ||
		!forma_test_near(rect.width, 320.0f)) return 10;

	forma_test_push_button(1, false, 400.0f, 17.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(ctx.popup)) return 11;

	/* item кликабелен поверх основного дерева, клик по item панель не
	 * закрывает (точка внутри bounds). */
	forma_test_push_motion(310.0f, 40.0f);
	forma_test_push_button(1, true, 310.0f, 40.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 310.0f, 40.0f);
	forma_window_render(window);
	if (g_popup_clicks != 1) return 12;
	if (!forma_popup_is_open(ctx.popup)) return 13;

	/* outside click закрывает; повторный клик по opener переоткрывает. */
	forma_test_push_motion(700.0f, 300.0f);
	forma_test_push_button(1, true, 700.0f, 300.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 700.0f, 300.0f);
	forma_window_render(window);
	if (forma_popup_is_open(ctx.popup)) return 14;

	forma_test_push_motion(400.0f, 17.0f);
	forma_test_push_button(1, true, 400.0f, 17.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(ctx.popup)) return 15;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, ctx.popup->overlay_id, &resolved)) return 16;
	if (!forma_test_near(resolved.x, 300.0f) || !forma_test_near(resolved.y, 36.0f)) return 17;

	forma_popup_destroy(ctx.popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. context menu по ПКМ ----------
 *
 * Регрессия Showcase: open_at без предварительного set_bounds молча
 * возвращал false. Паттерн демо: canvas подписан на MOUSE_DOWN, но весь
 * накрыт дочерним label FILLxFILL — hit-target клика label (регистрируется
 * позже родителя, bubbling нет), поэтому подписка обязана стоять и на
 * label. ПКМ (button == 3) доставляется ровно одному target, меню
 * позиционируется в точке курсора, следует за ПКМ по новым точкам
 * (outside-close наблюдатель и подписка работают в одном кадре), item
 * кликабелен, Escape закрывает. */

static int g_canvas_downs;
static int g_label_downs;
static int g_rmb_button;
static bool g_rmb_open_rc;
static FormaPopup *g_rmb_menu;

static void canvas_down_cb(FormaEvent *event, void *userdata) {
	if (event->as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) return;
	(*(int *)userdata)++;
	g_rmb_button = event->as.mouse_button.button;
	g_rmb_open_rc = forma_popup_open_at(g_rmb_menu,
		event->as.mouse_button.x, event->as.mouse_button.y);
}

static int test_popup_context_menu(void) {
	g_popup_clicks = 0;
	g_canvas_downs = 0;
	g_label_downs = 0;
	g_rmb_open_rc = false;
	FormaWindow *window = forma_test_window("popup context menu");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *canvas = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!canvas || !forma_widget_add(root, canvas)) return 3;
	/* Как в демо: подписанный canvas полностью накрыт label. */
	FormaWidget *cover = forma_label_create(window, forma_label_config(
		.text = forma_string("right-click here"), .size.width = forma_size_fill(),
		.size.height = forma_size_fill()));
	if (!cover || !forma_widget_add(canvas, cover)) return 3;

	FormaPopup *menu = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true)));
	if (!menu) return 4;
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("open"), .on_click = forma_test_click_cb, .userdata = &g_popup_clicks));
	if (!item || !forma_widget_add(forma_popup_get_content(menu), item)) return 5;
	if (!forma_widget_set_dimensions(item, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)})) return 5;
	/* Размер меню задаётся заранее (контракт open_at); x/y даёт курсор. */
	if (!forma_popup_set_bounds(menu, 0.0f, 0.0f, 160.0f, 110.0f)) return 6;
	g_rmb_menu = menu;
	if (!forma_widget_on(canvas, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_canvas_downs)) return 7;
	if (!forma_widget_on(cover, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_label_downs)) return 7;

	forma_window_render(window);
	forma_window_render(window);

	/* ПКМ по накрытому label: target — label, доставляется ровно одна
	 * подписка (canvas-подписка не вызывается: bubbling нет) + open_at. */
	forma_test_push_motion(400.0f, 130.0f);
	forma_test_push_button(3, true, 400.0f, 130.0f);
	forma_window_render(window);
	if (g_label_downs != 1 || g_canvas_downs != 0) return 8;
	if (g_rmb_button != FORMA_EVENT_MOUSE_BUTTON_RIGHT) return 8;
	if (!g_rmb_open_rc) return 9;
	if (!forma_popup_is_open(menu)) return 10;
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 11;
	if (!forma_test_near(resolved.x, 400.0f) || !forma_test_near(resolved.y, 130.0f) ||
		!forma_test_near(resolved.width, 160.0f) || !forma_test_near(resolved.height, 110.0f)) return 12;
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 14;
	if (!forma_test_near(rect.x, 400.0f) || !forma_test_near(rect.y, 130.0f) ||
		!forma_test_near(rect.width, 160.0f)) return 15;

	forma_test_push_button(3, false, 400.0f, 130.0f);
	forma_window_render(window);

	/* ПКМ в другой точке canvas: outside-close наблюдатель закрывает,
	 * подписка canvas переоткрывает меню в новой точке того же кадра. */
	forma_test_push_motion(200.0f, 100.0f);
	forma_test_push_button(3, true, 200.0f, 100.0f);
	forma_window_render(window);
	if (g_label_downs != 2 || g_canvas_downs != 0) return 16;
	if (!forma_popup_is_open(menu)) return 17;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 18;
	if (!forma_test_near(resolved.x, 200.0f) || !forma_test_near(resolved.y, 100.0f)) return 19;

	forma_test_push_button(3, false, 200.0f, 100.0f);
	forma_window_render(window);

	/* item кликабелен; клик внутри панели меню не закрывает. */
	forma_test_push_motion(210.0f, 110.0f);
	forma_test_push_button(1, true, 210.0f, 110.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 210.0f, 110.0f);
	forma_window_render(window);
	if (g_popup_clicks != 1) return 20;
	if (!forma_popup_is_open(menu)) return 21;

	/* Escape закрывает меню. */
	forma_test_push_key(SDLK_ESCAPE, (SDL_Keymod)0, true, false);
	forma_window_render(window);
	forma_test_push_key(SDLK_ESCAPE, (SDL_Keymod)0, false, false);
	forma_window_render(window);
	if (forma_popup_is_open(menu)) return 22;

	/* ПКМ у правого края: origin клампится в границы окна (800x600),
	 * панель целиком внутри окна. */
	forma_test_push_motion(790.0f, 130.0f);
	forma_test_push_button(3, true, 790.0f, 130.0f);
	forma_window_render(window);
	forma_test_push_button(3, false, 790.0f, 130.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(menu)) return 23;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 24;
	if (!forma_test_near(resolved.x, 640.0f) || !forma_test_near(resolved.y, 130.0f)) return 25;
	if (!forma_test_near(resolved.width, 160.0f) || !forma_test_near(resolved.height, 110.0f)) return 25;

	forma_test_push_motion(400.0f, 595.0f);
	forma_test_push_button(3, true, 400.0f, 595.0f);
	forma_window_render(window);
	forma_test_push_button(3, false, 400.0f, 595.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(menu)) return 26;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 26;
	if (!forma_test_near(resolved.x, 400.0f) || !forma_test_near(resolved.y, 490.0f)) return 27;

	forma_popup_destroy(menu);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. anchor следует за resize окна ---------- */

static int test_popup_anchor_resize(void) {
	FormaWindow *window = forma_test_window("popup anchor resize");
	if (!window) return 1;
	/* Горизонтальный Box: FILL-спейсер выталкивает opener к правому краю. */
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *spacer = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!spacer || !forma_widget_add(root, spacer)) return 3;
	FormaWidget *opener = forma_button_create(window, forma_button_config(
		.text = forma_string("open"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(34.0f)));
	if (!opener || !forma_widget_add(root, opener)) return 4;
	/* FILL-высота: y anchor детерминирован (Box центрирует fixed-высоту). */
	if (!forma_widget_set_dimensions(opener, (FormaDimensions){
		.width = forma_size_fixed(200.0f), .height = forma_size_fill()})) return 4;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) return 5;
	(void)forma_test_popup_button(window, popup, &g_popup_clicks, 120.0f, 30.0f);
	if (!forma_popup_set_anchor(popup, opener)) return 6;
	if (!forma_popup_set_bounds(popup, 0.0f, 36.0f, 200.0f, 80.0f)) return 7;
	if (!forma_popup_open(popup)) return 8;
	forma_window_render(window);
	forma_window_render(window);

	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 9;
	/* opener (600,0,200,600) при 800x600 */
	if (!forma_test_near(resolved.x, 600.0f) || !forma_test_near(resolved.y, 36.0f)) return 10;

	/* Реальный resize SDL-окна: событие WINDOW_RESIZED геометрию не меняет.
	 * Окно теста единственное живое в этот момент. */
	int sdl_count = 0;
	SDL_Window **sdl_windows = SDL_GetWindows(&sdl_count);
	/* SDL выделяет массив на каждый вызов: забираем хендл и освобождаем
	 * до любого выхода из теста. */
	SDL_Window *sdl_main = (sdl_count >= 1) ? sdl_windows[0] : NULL;
	SDL_free(sdl_windows);
	if (!sdl_main) return 11;
	SDL_SetWindowSize(sdl_main, 400, 600);
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 11;
	FormaRect rect;
	if (!forma_widget_get_bounds(opener, &rect)) return 12;
	if (!forma_test_near(rect.x, 200.0f)) return 13;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 14;
	/* opener (200,0) после resize: панель следует за anchor. */
	if (!forma_test_near(resolved.x, 200.0f) || !forma_test_near(resolved.y, 36.0f)) return 15;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}
/* ---------- 10. anchor прокручен за клип -> автозакрытие ----------
 * Документированная семантика: невидимый anchor закрывает панель. */

static int test_popup_anchor_scroll_out(void) {
	FormaWindow *window = forma_test_window("popup anchor scroll out");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!scroller || !forma_widget_add(root, scroller)) return 3;
	FormaWidget *rows[4];
	for (int i = 0; i < 4; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("row"), .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(60.0f)));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) return 4;
	}

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) return 5;
	(void)forma_test_popup_button(window, popup, &g_popup_clicks, 120.0f, 30.0f);
	if (!forma_popup_set_anchor(popup, rows[0])) return 6;
	if (!forma_popup_set_bounds(popup, 0.0f, 36.0f, 200.0f, 80.0f)) return 7;

	forma_window_render(window);
	forma_window_render(window);
	/* rows[0] в (0,0,150,60), видим; открытие между кадрами заливает
	 * границы anchor из forma_widget_get_bounds. */
	if (!forma_popup_open(popup)) return 8;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 9;

	/* Прокрутка rows[0] полностью за верхний клип (y -60..0): anchor
	 * невидим для traversal -> forma_overlay_render закрывает панель. */
	FormaScrollState *scroll = forma_box_scroll(scroller);
	if (!scroll) return 10;
	scroll->offset.y = 60.0f;
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 11;

	/* Обратная прокрутка: панель переоткрывается. */
	scroll->offset.y = 0.0f;
	if (!forma_popup_open(popup)) return 12;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 13;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. панель не обрезается parent clip ----------
 * Anchor внутри скроллируемого контейнера 200x100; панель 320 шириной
 * выходит за клип контейнера, item за пределами контейнера кликабелен
 * (регионы overlay регистрируются после основного traversal). */

static int test_popup_beyond_parent_clip(void) {
	g_popup_clicks = 0;
	FormaWindow *window = forma_test_window("popup beyond clip");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!scroller || !forma_widget_add(root, scroller)) return 3;
	FormaWidget *anchor = forma_button_create(window, forma_button_config(
		.text = forma_string("anchor"), .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(30.0f)));
	if (!anchor || !forma_widget_add(scroller, anchor)) return 4;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) return 5;
	FormaWidget *item = forma_test_popup_button(window, popup, &g_popup_clicks, 40.0f, 40.0f);
	if (!item) return 6;
	if (!forma_widget_set_dimensions(item, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(40.0f)})) return 7;
	if (!forma_popup_set_anchor(popup, anchor)) return 8;
	if (!forma_popup_set_bounds(popup, 0.0f, 30.0f, 320.0f, 140.0f)) return 9;

	forma_window_render(window);
	forma_window_render(window);
	if (!forma_popup_open(popup)) return 10;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 11;

	/* Панель (325,30,320,140): root Box центрирует scroller (x=300),
	 * anchor (325,0,150,30); item FILL тянется на 320 - шире клипа
	 * контейнера (300..500). Полные bounds не обрезаны. */
	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) return 12;
	if (!forma_test_near(rect.x, 325.0f) || !forma_test_near(rect.y, 30.0f) ||
		!forma_test_near(rect.width, 320.0f)) return 13;

	/* Клик в части item за пределами клипа контейнера (x > 500) доходит
	 * до item, а не к root-региону под ним. */
	forma_test_push_motion(560.0f, 50.0f);
	forma_test_push_button(1, true, 560.0f, 50.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 560.0f, 50.0f);
	forma_window_render(window);
	if (g_popup_clicks != 1) return 14;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. умное позиционирование: контекст-меню в области canvas ----------
 * set_placement_area: допустимая область — bounds canvas-виджета, а не окна.
 * ПКМ у каждого угла области: preferred origin (точка клика) у края
 * флипается (справа не влезает — слева от точки, снизу — выше), затем
 * клампится внутрь области; клик вне области клампится в ближайший угол.
 * Размер без переполнения сохраняется. */

static int test_popup_area_corners(void) {
	g_label_downs = 0;
	g_canvas_downs = 0;
	FormaWindow *window = forma_test_window("popup area corners");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.justify = FORMA_JUSTIFY_CENTER,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	/* Canvas 400x300 в центре окна: justify center даёт (200,150). */
	FormaWidget *canvas = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f)));
	if (!canvas || !forma_widget_add(root, canvas)) return 3;
	FormaWidget *cover = forma_label_create(window, forma_label_config(
		.text = forma_string("right-click here"), .size.width = forma_size_fill(),
		.size.height = forma_size_fill()));
	if (!cover || !forma_widget_add(canvas, cover)) return 3;

	FormaPopup *menu = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true)));
	if (!menu) return 4;
	(void)forma_test_popup_button(window, menu, &g_popup_clicks, 150.0f, 30.0f);
	if (!forma_popup_set_bounds(menu, 0.0f, 0.0f, 160.0f, 110.0f)) return 5;
	if (!forma_popup_set_placement_area(menu, canvas)) return 6;
	g_rmb_menu = menu;
	/* Клик по canvas доставляется label (последний регион, bubbling нет);
	 * клик ВНЕ области — root: для проверки клампа в область подписываем
	 * оба (тот же колбэк, отдельные счётчики). */
	if (!forma_widget_on(cover, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_label_downs)) return 7;
	if (!forma_widget_on(root, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_canvas_downs)) return 7;

	forma_window_render(window);
	forma_window_render(window);
	/* Геометрия области — precondition всех проверок углов. */
	FormaRect area_rect;
	if (!forma_widget_get_bounds(canvas, &area_rect)) return 8;
	if (!forma_test_near(area_rect.x, 200.0f) || !forma_test_near(area_rect.y, 150.0f) ||
		!forma_test_near(area_rect.width, 400.0f) || !forma_test_near(area_rect.height, 300.0f)) {
		fprintf(stderr, "DBG area bounds: %.1f %.1f %.1f %.1f\n",
			area_rect.x, area_rect.y, area_rect.width, area_rect.height);
		return 8;
	}

	struct { float cx, cy, rx, ry; } cases[] = {
		{205.0f, 155.0f, 205.0f, 155.0f}, /* top-left: влезает, без флипа */
		{595.0f, 155.0f, 435.0f, 155.0f}, /* top-right: не хватает справа -> слева */
		{205.0f, 445.0f, 205.0f, 335.0f}, /* bottom-left: не хватает снизу -> выше */
		{595.0f, 445.0f, 435.0f, 335.0f}, /* bottom-right: флип по обеим осям */
		{100.0f, 100.0f, 200.0f, 150.0f}, /* клик вне области: кламп внутрь */
	};
	for (int i = 0; i < 5; i++) {
		forma_test_push_motion(cases[i].cx, cases[i].cy);
		forma_test_push_button(3, true, cases[i].cx, cases[i].cy);
		forma_window_render(window);
		/* Ровно одна доставка на клик: 4 угла — label (внутри области),
		 * клик вне области — root. */
		if (i < 4 ? (g_label_downs != i + 1 || g_canvas_downs != 0)
		          : (g_label_downs != 4 || g_canvas_downs != 1)) return 9;
		if (!forma_popup_is_open(menu)) return 10;
		FormaOverlayBounds resolved;
		if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 11;
		if (!forma_test_near(resolved.x, cases[i].rx) || !forma_test_near(resolved.y, cases[i].ry) ||
			!forma_test_near(resolved.width, 160.0f) || !forma_test_near(resolved.height, 110.0f)) {
			fprintf(stderr, "DBG corner %d: %.1f %.1f %.1f %.1f\n",
				i, resolved.x, resolved.y, resolved.width, resolved.height);
			return 12;
		}
		forma_test_push_button(3, false, cases[i].cx, cases[i].cy);
		forma_window_render(window);
	}

	forma_popup_destroy(menu);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. ужим размера до области + scroll контента ----------
 * Панель 500x400 больше области 400x300: размер ужимается до области,
 * позиция клампится внутрь; переполневший контент остаётся доступным
 * прокруткой content-хоста (FormaScrollState: scroll_max по переполнению,
 * offset сдвигает bounds детей). */

static int test_popup_area_size_clamp_scroll(void) {
	g_popup_clicks = 0;
	g_label_downs = 0;
	FormaWindow *window = forma_test_window("popup area clamp scroll");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.justify = FORMA_JUSTIFY_CENTER,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *canvas = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f)));
	if (!canvas || !forma_widget_add(root, canvas)) return 3;
	FormaWidget *cover = forma_label_create(window, forma_label_config(
		.text = forma_string("right-click here"), .size.width = forma_size_fill(),
		.size.height = forma_size_fill()));
	if (!cover || !forma_widget_add(canvas, cover)) return 3;

	FormaPopup *menu = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(true)));
	if (!menu) return 4;
	FormaWidget *items[10];
	for (int i = 0; i < 10; i++) {
		items[i] = forma_test_popup_button(window, menu, &g_popup_clicks, 150.0f, 40.0f);
		if (!items[i]) return 5;
	}
	/* 10x40 = 400 контента в ужатой панели 300: scroll_max.y = 100. */
	if (!forma_popup_set_bounds(menu, 0.0f, 0.0f, 500.0f, 400.0f)) return 6;
	if (!forma_popup_set_placement_area(menu, canvas)) return 7;
	g_rmb_menu = menu;
	if (!forma_widget_on(cover, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_label_downs)) return 8;

	forma_window_render(window);
	forma_window_render(window);

	forma_test_push_motion(300.0f, 300.0f);
	forma_test_push_button(3, true, 300.0f, 300.0f);
	forma_window_render(window);
	forma_test_push_button(3, false, 300.0f, 300.0f);
	forma_window_render(window);
	if (!forma_popup_is_open(menu)) return 9;
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 10;
	/* Размер 500x400 ужимается до области 400x300; preferred (300,300)
	 * не влезает по обеим осям -> флип + кламп в угол области. */
	if (!forma_test_near(resolved.x, 200.0f) || !forma_test_near(resolved.y, 150.0f) ||
		!forma_test_near(resolved.width, 400.0f) || !forma_test_near(resolved.height, 300.0f)) {
		fprintf(stderr, "DBG clamp: %.1f %.1f %.1f %.1f\n",
			resolved.x, resolved.y, resolved.width, resolved.height);
		return 11;
	}

	FormaRect rect;
	if (!forma_widget_get_bounds(items[0], &rect)) return 12;
	/* Box центрирует fixed-ширину; прокручиваемый хост с переполнением
	 * резервирует полосу scrollbar (этап 3): inner 400-10 = 390 ->
	 * x = 200 + (390-150)/2 = 320. */
	if (!forma_test_near(rect.x, 320.0f) || !forma_test_near(rect.y, 150.0f)) {
		fprintf(stderr, "DBG item0: %.1f %.1f %.1f %.1f\n", rect.x, rect.y, rect.width, rect.height);
		return 13;
	}

	FormaScrollState *scroll = forma_box_scroll(forma_popup_get_content(menu));
	if (!scroll) return 14;
	if (!forma_test_near(scroll->scroll_max.y, 100.0f)) return 15;

	/* Прокрутка вниз на 45: дети сдвигаются вверх на 45. */
	scroll->offset.y = 45.0f;
	forma_window_render(window);
	if (!forma_widget_get_bounds(items[0], &rect)) return 16;
	if (!forma_test_near(rect.y, 105.0f)) {
		fprintf(stderr, "DBG scrolled item0: %.1f\n", rect.y);
		return 17;
	}

	forma_popup_destroy(menu);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. пересчёт позиции при resize окна ----------
 * Preferred origin хранится (точка ПКМ); после resize область и anchor
 * пересчитываются traversal нового кадра, placement даёт актуальную
 * позицию без повторного open_at. */

static int test_popup_area_resize(void) {
	g_label_downs = 0;
	FormaWindow *window = forma_test_window("popup area resize");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.justify = FORMA_JUSTIFY_CENTER,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *canvas = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f)));
	if (!canvas || !forma_widget_add(root, canvas)) return 3;
	FormaWidget *cover = forma_label_create(window, forma_label_config(
		.text = forma_string("right-click here"), .size.width = forma_size_fill(),
		.size.height = forma_size_fill()));
	if (!cover || !forma_widget_add(canvas, cover)) return 3;

	FormaPopup *menu = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(true)));
	if (!menu) return 4;
	(void)forma_test_popup_button(window, menu, &g_popup_clicks, 150.0f, 30.0f);
	if (!forma_popup_set_bounds(menu, 0.0f, 0.0f, 160.0f, 110.0f)) return 5;
	if (!forma_popup_set_placement_area(menu, canvas)) return 6;
	g_rmb_menu = menu;
	if (!forma_widget_on(cover, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, &g_label_downs)) return 7;

	forma_window_render(window);
	forma_window_render(window);

	forma_test_push_motion(595.0f, 155.0f);
	forma_test_push_button(3, true, 595.0f, 155.0f);
	forma_window_render(window);
	forma_test_push_button(3, false, 595.0f, 155.0f);
	forma_window_render(window);
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 8;
	if (!forma_test_near(resolved.x, 435.0f) || !forma_test_near(resolved.y, 155.0f)) return 9;

	/* Реальный resize SDL-окна 800x600 -> 600x800: canvas рецентрируется
	 * в (100,250); stored origin (595,155) флипается/клампится заново. */
	int sdl_count = 0;
	SDL_Window **sdl_windows = SDL_GetWindows(&sdl_count);
	/* SDL выделяет массив на каждый вызов: забираем хендл и освобождаем
	 * до любого выхода из теста. */
	SDL_Window *sdl_main = (sdl_count >= 1) ? sdl_windows[0] : NULL;
	SDL_free(sdl_windows);
	if (!sdl_main) return 10;
	SDL_SetWindowSize(sdl_main, 600, 800);
	forma_window_render(window);
	if (!forma_popup_is_open(menu)) return 11;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, menu->overlay_id, &resolved)) return 12;
	/* x: 595+160 > 500 -> флип 435 -> кламп 340; y: 155 < 250 -> кламп 250. */
	if (!forma_test_near(resolved.x, 340.0f) || !forma_test_near(resolved.y, 250.0f) ||
		!forma_test_near(resolved.width, 160.0f) || !forma_test_near(resolved.height, 110.0f)) {
		fprintf(stderr, "DBG resize: %.1f %.1f %.1f %.1f\n",
			resolved.x, resolved.y, resolved.width, resolved.height);
		return 13;
	}

	forma_popup_destroy(menu);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. anchored popup в области: флип относительно anchor ----------
 * Anchored popup с областью: preferred origin — смещения от anchor;
 * у нижнего края области панель флипается ВВЕРХ от anchor (не просто
 * клампится), у верхнего края остаётся под anchor. */

static int test_popup_area_anchored(void) {
	FormaWindow *window = forma_test_window("popup area anchored");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.justify = FORMA_JUSTIFY_CENTER,
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *canvas = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f)));
	if (!canvas || !forma_widget_add(root, canvas)) return 3;
	FormaWidget *opener_top = forma_button_create(window, forma_button_config(
		.text = forma_string("top"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(34.0f)));
	if (!opener_top || !forma_widget_add(canvas, opener_top)) return 4;
	FormaWidget *spacer = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!spacer || !forma_widget_add(canvas, spacer)) return 5;
	FormaWidget *opener_bottom = forma_button_create(window, forma_button_config(
		.text = forma_string("bottom"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(34.0f)));
	if (!opener_bottom || !forma_widget_add(canvas, opener_bottom)) return 6;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) return 7;
	(void)forma_test_popup_button(window, popup, &g_popup_clicks, 190.0f, 30.0f);
	if (!forma_popup_set_placement_area(popup, canvas)) return 8;
	if (!forma_popup_set_bounds(popup, 0.0f, 36.0f, 200.0f, 80.0f)) return 9;

	forma_window_render(window);
	forma_window_render(window);

	/* opener_bottom (300,416,200,34): preferred y 416+36+80 = 532 > 450
	 * -> флип вверх: 416+34-36-80 = 334. */
	if (!forma_popup_set_anchor(popup, opener_bottom)) return 10;
	if (!forma_popup_open(popup)) return 11;
	forma_window_render(window);
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 12;
	if (!forma_test_near(resolved.x, 300.0f) || !forma_test_near(resolved.y, 334.0f) ||
		!forma_test_near(resolved.width, 200.0f) || !forma_test_near(resolved.height, 80.0f)) {
		fprintf(stderr, "DBG anchored bottom: %.1f %.1f %.1f %.1f\n",
			resolved.x, resolved.y, resolved.width, resolved.height);
		return 13;
	}

	/* opener_top (300,150,200,34): preferred y 150+36 = 186, влезает —
	 * панель остаётся под anchor. */
	if (!forma_popup_close(popup)) return 14;
	if (!forma_popup_set_anchor(popup, opener_top)) return 15;
	if (!forma_popup_open(popup)) return 16;
	forma_window_render(window);
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 17;
	if (!forma_test_near(resolved.x, 300.0f) || !forma_test_near(resolved.y, 186.0f)) return 18;

	/* Шире правого края области: флип x зеркалит от anchor, затем кламп. */
	if (!forma_popup_close(popup)) return 19;
	if (!forma_popup_set_anchor(popup, opener_bottom)) return 20;
	if (!forma_popup_set_bounds(popup, 0.0f, 36.0f, 320.0f, 80.0f)) return 21;
	if (!forma_popup_open(popup)) return 22;
	forma_window_render(window);
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 23;
	/* x: 300+320 > 600 -> зеркальный флип 180 < левого края области 200
	 * -> кламп в 200. */
	if (!forma_test_near(resolved.x, 200.0f) || !forma_test_near(resolved.y, 334.0f) ||
		!forma_test_near(resolved.width, 320.0f)) {
		fprintf(stderr, "DBG anchored wide: %.1f %.1f %.1f %.1f\n",
			resolved.x, resolved.y, resolved.width, resolved.height);
		return 24;
	}

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 16. область прокручена за клип -> автозакрытие ----------
 * Область-виджет внутри скроллируемого контейнера: при прокрутке за клип
 * область невидима для traversal -> панель закрывается; обратная
 * прокрутка позволяет переоткрыть. Размер панели ужимается до области. */

static int test_popup_area_scroll_out(void) {
	FormaWindow *window = forma_test_window("popup area scroll out");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return 2;
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!scroller || !forma_widget_add(root, scroller)) return 3;
	FormaWidget *rows[4];
	for (int i = 0; i < 4; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("row"), .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(60.0f)));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) return 4;
	}

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) return 5;
	(void)forma_test_popup_button(window, popup, &g_popup_clicks, 140.0f, 30.0f);
	if (!forma_popup_set_anchor(popup, rows[0])) return 6;
	if (!forma_popup_set_placement_area(popup, rows[0])) return 7;
	if (!forma_popup_set_bounds(popup, 0.0f, 0.0f, 160.0f, 110.0f)) return 8;

	forma_window_render(window);
	forma_window_render(window);
	if (!forma_popup_open(popup)) return 9;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 10;
	FormaOverlayBounds resolved;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, popup->overlay_id, &resolved)) return 11;
	/* rows[0] (320,0,150,60): scroller с переполнением резервирует полосу
	 * (inner 790, cross-center 320); панель 160x110 ужимается до области
	 * 150x60, preferred x = anchor offset 0 -> 320 без флипа/клампа. */
	if (!forma_test_near(resolved.x, 320.0f) || !forma_test_near(resolved.y, 0.0f) ||
		!forma_test_near(resolved.width, 150.0f) || !forma_test_near(resolved.height, 60.0f)) {
		fprintf(stderr, "DBG area row: %.1f %.1f %.1f %.1f\n",
			resolved.x, resolved.y, resolved.width, resolved.height);
		return 12;
	}

	/* rows[0] полностью за верхний клип (offset 60): область невидима. */
	FormaScrollState *scroll = forma_box_scroll(scroller);
	if (!scroll) return 13;
	scroll->offset.y = 60.0f;
	forma_window_render(window);
	if (forma_popup_is_open(popup)) return 14;

	scroll->offset.y = 0.0f;
	if (!forma_popup_open(popup)) return 15;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) return 16;

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- S01: протухший content и destroy в render-фазе ----------
 *
 * 1) content удалён до первого открытия: ensure_overlay обязан отказать
 *    по content_id (живость проверяется деревом), не разыменовывая
 *    освобождённый хост; get_content возвращает NULL.
 * 2) destroy popup'а из built-in on_click ребёнка во время render-фазы
 *    overlay: после render панели ещё выполняются nk_end/after_end с
 *    popup как userdata — финализация откладывается до конца фазы
 *    (forma_overlay_defer_free). Регрессия была use-after-free в
 *    forma_popup_style_after_end.
 * 3) destroy ДРУГОГО открытого popup'а тем же колбэком — обе записи
 *    очищаются без обращения к освобождённому userdata. */

static FormaPopup *g_destroy_target_a;
static FormaPopup *g_destroy_target_b;
static int g_destroy_done_count;

static void forma_test_destroy_popup_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (g_destroy_target_a) {
		(void)forma_popup_destroy(g_destroy_target_a);
		g_destroy_target_a = NULL;
		g_destroy_done_count++;
	}
	if (g_destroy_target_b) {
		(void)forma_popup_destroy(g_destroy_target_b);
		g_destroy_target_b = NULL;
		g_destroy_done_count++;
	}
}

static int test_popup_content_deleted_before_open(void) {
	FormaWindow *window = forma_test_window("popup content deleted early");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!popup) return 3;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 4;
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host) return 5;
	if (!forma_widget_delete(host)) return 6;
	forma_window_render(window); /* commit: хост освобождён */

	/* Открытие обязано отказаться по живости content_id, не падая. */
	if (forma_popup_open(popup)) return 7;
	forma_window_render(window);
	if (forma_popup_get_content(popup)) return 8;
	forma_window_render(window); /* кадр без панели обязан пройти чисто */

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

static int test_popup_destroy_from_content_click(void) {
	g_destroy_done_count = 0;
	FormaWindow *window = forma_test_window("popup destroy from content");
	if (!window) return 1;
	if (!forma_test_main_tree(window)) return 2;
	forma_window_render(window);

	FormaPopup *victim = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!victim) return 3;
	if (!forma_popup_set_bounds(victim, 100.0f, 300.0f, 200.0f, 120.0f)) return 4;
	if (!forma_test_popup_button(window, victim, &g_popup_clicks, 120.0f, 40.0f)) return 5;

	FormaPopup *killer = forma_popup_create(window, forma_popup_config(.close_on_outside_click = forma_bool(false)));
	if (!killer) return 6;
	if (!forma_popup_set_bounds(killer, 100.0f, 100.0f, 200.0f, 120.0f)) return 7;
	FormaWidget *killer_button = forma_button_create(window, forma_button_config(
		.text = forma_string("kill"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f),
		.on_click = forma_test_destroy_popup_cb));
	if (!killer_button) return 8;
	FormaWidget *killer_host = forma_popup_get_content(killer);
	if (!killer_host || !forma_widget_add(killer_host, killer_button)) return 9;

	if (!forma_popup_open(victim)) return 10;
	if (!forma_popup_open(killer)) return 11;
	forma_window_render(window);

	/* Клик по кнопке killer'а: on_click срабатывает во время traversal
	 * контента killer'а (render-фаза overlay) и уничтожает ОБА popup'а.
	 * after_end текущей панели обязан выполниться с живым userdata. */
	g_destroy_target_a = victim;
	g_destroy_target_b = killer;
	forma_test_push_motion(150.0f, 120.0f);
	forma_test_push_button(1, true, 150.0f, 120.0f);
	forma_window_render(window);
	forma_test_push_button(1, false, 150.0f, 120.0f);
	forma_window_render(window);
	if (g_destroy_done_count != 2) return 12;

	/* Следующие кадры обязаны пройти без обращений к освобождённым popup. */
	forma_window_render(window);
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_popup(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_popup_clickability())) { fprintf(stderr, "test_popup_clickability: FAIL %d\n", code); return code; }
	printf("OK popup open, content clickable, outside block, outside-click close\n");
	if ((code = test_popup_escape())) { fprintf(stderr, "test_popup_escape: FAIL %d\n", code); return code; }
	printf("OK popup Escape close, opt-out\n");
	if ((code = test_popup_escape_delivery())) { fprintf(stderr, "test_popup_escape_delivery: FAIL %d\n", code); return code; }
	printf("OK EVT-25 variant C: Escape closes popup, still delivered to subscribers with default_prevented\n");
	if ((code = test_popup_anchor())) { fprintf(stderr, "test_popup_anchor: FAIL %d\n", code); return code; }
	printf("OK popup anchor positioning, clear_anchor\n");
	if ((code = test_popup_anchor_destroy_recover())) { fprintf(stderr, "test_popup_anchor_destroy_recover: FAIL %d\n", code); return code; }
	printf("OK popup anchor destroy: recover with new anchor, set_anchor(NULL) detaches\n");
	/* Диагноз флакуляции FAIL 12: реальный ввод (движение физической мыши
	 * над окном теста) перебивает инъекцию - позиция nk-мыши уходит из
	 * bounds пункта диалога, клик не доставляется. До трёх попыток:
	 * устойчивый дефект падает на каждой, разовый шум ввода - только на
	 * одной. */
	{
		int attempts = 0;
		do {
			code = test_dialog_modality();
		} while (code && ++attempts < 3);
		if (code) { fprintf(stderr, "test_dialog_modality: FAIL %d (after %d attempts)\n", code, attempts + 1); return code; }
	}
	printf("OK dialog: shield blocks outside, focus scoped, Tab in dialog, Escape\n");
	if ((code = test_popup_open_at())) { fprintf(stderr, "test_popup_open_at: FAIL %d\n", code); return code; }
	printf("OK popup open_at (context menu)\n");
	if ((code = test_popup_lifecycle())) { fprintf(stderr, "test_popup_lifecycle: FAIL %d\n", code); return code; }
	printf("OK popup lifecycle: host delete auto-close, destroy after external delete\n");
	if ((code = test_popup_content_deleted_before_open())) { fprintf(stderr, "test_popup_content_deleted_before_open: FAIL %d\n", code); return code; }
	printf("OK popup S01: content deleted before first open, open refuses without UAF\n");
	if ((code = test_popup_destroy_from_content_click())) { fprintf(stderr, "test_popup_destroy_from_content_click: FAIL %d\n", code); return code; }
	printf("OK popup S01: destroy from content on_click during overlay render (deferred finalize)\n");
	if ((code = test_popup_anchor_from_click())) { fprintf(stderr, "test_popup_anchor_from_click: FAIL %d\n", code); return code; }
	printf("OK popup anchored open from on_click survives same-frame overlay render\n");
	if ((code = test_popup_context_menu())) { fprintf(stderr, "test_popup_context_menu: FAIL %d\n", code); return code; }
	printf("OK context menu: RMB delivery, open_at follow, item click, Escape\n");
	if ((code = test_popup_anchor_resize())) { fprintf(stderr, "test_popup_anchor_resize: FAIL %d\n", code); return code; }
	printf("OK popup anchor follows window resize\n");
	if ((code = test_popup_anchor_scroll_out())) { fprintf(stderr, "test_popup_anchor_scroll_out: FAIL %d\n", code); return code; }
	printf("OK popup auto-closes when anchor scrolls out, reopens after scroll back\n");
	if ((code = test_popup_beyond_parent_clip())) { fprintf(stderr, "test_popup_beyond_parent_clip: FAIL %d\n", code); return code; }
	printf("OK popup content clickable beyond parent clip\n");
	if ((code = test_popup_area_corners())) { fprintf(stderr, "test_popup_area_corners: FAIL %d\n", code); return code; }
	printf("OK popup placement area: 4 corners flip/clamp, outside-area clamp\n");
	if ((code = test_popup_area_size_clamp_scroll())) { fprintf(stderr, "test_popup_area_size_clamp_scroll: FAIL %d\n", code); return code; }
	printf("OK popup placement area: size clamp + scrollable content offset\n");
	if ((code = test_popup_area_resize())) { fprintf(stderr, "test_popup_area_resize: FAIL %d\n", code); return code; }
	printf("OK popup placement area recomputed on window resize\n");
	if ((code = test_popup_area_anchored())) { fprintf(stderr, "test_popup_area_anchored: FAIL %d\n", code); return code; }
	printf("OK anchored popup in area: flip above anchor at bottom edge, no flip at top, wide flip+clamp\n");
	if ((code = test_popup_area_scroll_out())) { fprintf(stderr, "test_popup_area_scroll_out: FAIL %d\n", code); return code; }
	printf("OK popup placement area scrolled out auto-closes, reopens after scroll back\n");

	printf("test_popup: OK\n");
	return 0;
}
