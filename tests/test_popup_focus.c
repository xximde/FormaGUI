#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * F1/F3 (этап II): фокус-жизненный цикл popup.
 *
 * - Закрытый popup effectively-невидим: set_focus в его контент отклонён,
 *   Tab в контент не попадает, key-handler/активация закрытого контента
 *   не вызываются.
 * - Модальный popup ограничивает фокус-цели своим контентом (set_focus
 *   наружу отклонён).
 * - Закрытие popup восстанавливает фокус, зажатый внутри контента, на
 *   цель, бывшую в фокусе при открытии (или сбрасывает, если её нет/она
 *   невалидна).
 * - Escape закрывает только самый верхний открытый overlay за нажатие
 *   (вложенные popup закрываются top-down по одному), включая popup,
 *   перекрытый открытым spinner-списком.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render.
 */

static int g_clicks;

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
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

static void forma_test_push_tab(bool shift) {
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_TAB, shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE, false, false);
}

static void forma_test_push_enter(void) {
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_RETURN, SDL_KMOD_NONE, false, false);
}

static void forma_test_push_escape(void) {
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false, false);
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

static uint32_t forma_test_open_overlays(const FormaWindow *window) {
	return (uint32_t)window->overlays.open_count;
}

/* Основное дерево: кнопка full-width высотой 60 (y 0..60). */
static FormaWidget *forma_test_main_tree(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("main"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!button || !forma_widget_add(root, button)) return NULL;
	return button;
}

/* Popup с одной кнопкой 120x40 в контенте. */
static FormaWidget *forma_test_popup_button(FormaWindow *window, FormaPopup *popup) {
	FormaWidget *host = forma_popup_get_content(popup);
	if (!host || !window) return NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!button || !forma_widget_add(host, button)) return NULL;
	return button;
}

/* ---------- 1. закрытый popup: контент недостижим для фокуса ---------- */

static int test_closed_popup_focus_gated(void) {
	FormaWindow *window = forma_test_window("popup focus closed");
	if (!window) return 1;
	FormaWidget *main = forma_test_main_tree(window);
	if (!main) return 2;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 3;
	FormaWidget *item = forma_test_popup_button(window, popup);
	if (!item) return 4;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 5;
	/* Создан, но НЕ открыт. */
	forma_window_render(window);

	/* set_focus в контент закрытого popup отклонён. */
	if (forma_widget_set_focus(item)) { forma_window_destroy(window); return 6; }
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 7; }

	/* Tab не находит закрытый контент — первый кандидат main. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(main)) { forma_window_destroy(window); return 8; }
	forma_test_push_tab(false);
	forma_window_render(window);
	/* main остаётся единственным focusable: wrap. */
	if (!forma_widget_is_focused(main)) { forma_window_destroy(window); return 9; }

	/* Открытие: контент становится кандидатом. */
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 10; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(item)) { forma_window_destroy(window); return 11; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. восстановление фокуса при закрытии ---------- */

static int test_focus_restore_on_close(void) {
	FormaWindow *window = forma_test_window("popup focus restore");
	if (!window) return 20;
	FormaWidget *main = forma_test_main_tree(window);
	if (!main) return 21;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 22;
	FormaWidget *item = forma_test_popup_button(window, popup);
	if (!item) return 23;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 24;

	/* Фокус на main до открытия. */
	forma_window_render(window);
	if (!forma_widget_set_focus(main)) { forma_window_destroy(window); return 25; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 26; }
	forma_window_render(window);

	/* Tab уводит фокус внутрь контента. */
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(item)) { forma_window_destroy(window); return 27; }

	/* Escape закрывает: фокус возвращается на main (цель открытия). */
	forma_test_push_escape();
	forma_window_render(window);
	forma_window_render(window);
	if (forma_popup_is_open(popup)) { forma_window_destroy(window); return 28; }
	if (!forma_widget_is_focused(main)) { forma_window_destroy(window); return 29; }

	/* Повторное открытие без фокуса: цель восстановления не записана,
	 * закрытие оставляет без фокуса. */
	if (!forma_widget_clear_focus(main)) { forma_window_destroy(window); return 30; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 31; }
	forma_window_render(window);
	forma_test_push_tab(false);
	forma_window_render(window);
	/* Первый кандидат — main (порядок обхода), второй Tab — в контент. */
	if (!forma_widget_is_focused(main)) { forma_window_destroy(window); return 32; }
	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(item)) { forma_window_destroy(window); return 33; }
	forma_test_push_escape();
	forma_window_render(window);
	forma_window_render(window);
	if (forma_widget_is_focused(item) || forma_widget_is_focused(main) ||
		forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 34; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. невалидная цель восстановления ---------- */

static int test_focus_restore_invalid_target(void) {
	FormaWindow *window = forma_test_window("popup focus restore bad");
	if (!window) return 40;
	FormaWidget *main = forma_test_main_tree(window);
	if (!main) return 41;

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 42;
	FormaWidget *item = forma_test_popup_button(window, popup);
	if (!item) return 43;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) return 44;

	forma_window_render(window);
	if (!forma_widget_set_focus(main)) { forma_window_destroy(window); return 45; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 46; }

	/* Цель восстановления удаляется, пока popup открыт. */
	if (!forma_widget_delete(main)) { forma_window_destroy(window); return 47; }
	forma_window_render(window);

	forma_test_push_tab(false);
	forma_window_render(window);
	if (!forma_widget_is_focused(item)) { forma_window_destroy(window); return 48; }
	forma_test_push_escape();
	forma_window_render(window);
	forma_window_render(window);
	/* Восстанавливать некуда: фокус сброшен, обращений к мёртвому
	 * указателю нет (asan-чистота ловит промах). */
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 49; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. модальный popup: фокус-цели ограничены контентом ---------- */

static int test_modal_focus_scope(void) {
	FormaWindow *window = forma_test_window("popup modal scope");
	if (!window) return 60;
	FormaWidget *main = forma_test_main_tree(window);
	if (!main) return 61;
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *other = forma_button_create(window, forma_button_config(
		.text = forma_string("other"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!root || !other || !forma_widget_add(root, other)) { forma_window_destroy(window); return 62; }

	FormaPopup *dialog = forma_popup_create(window, forma_popup_config(.modal = forma_bool(true), .close_on_escape = forma_bool(true)));
	if (!dialog) return 63;
	FormaWidget *item = forma_test_popup_button(window, dialog);
	if (!item) return 64;
	if (!forma_popup_set_bounds(dialog, 200.0f, 200.0f, 400.0f, 200.0f)) return 65;

	forma_window_render(window);
	if (!forma_widget_set_focus(main)) { forma_window_destroy(window); return 66; }
	if (!forma_popup_open(dialog)) { forma_window_destroy(window); return 67; }
	forma_window_render(window);
	/* Открытие модала сбрасывает фокус вне контента. */
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 68; }

	/* set_focus наружу контента отклонён областью модала. */
	if (forma_widget_set_focus(main)) { forma_window_destroy(window); return 69; }
	if (forma_widget_set_focus(other)) { forma_window_destroy(window); return 70; }
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 71; }

	/* Внутрь контента — можно; Enter активирует item. */
	if (!forma_widget_set_focus(item)) { forma_window_destroy(window); return 72; }
	forma_window_render(window);
	g_clicks = 0;
	if (!forma_button_set_on_click(item, forma_test_click_cb, &g_clicks)) { forma_window_destroy(window); return 73; }
	forma_test_push_enter();
	forma_window_render(window);
	if (g_clicks != 1) { forma_window_destroy(window); return 74; }

	/* Закрытие: цель открытия (main) жива — Escape закрывает модал,
	 * зажатый в контенте фокус восстанавливается на неё. */
	forma_test_push_escape();
	forma_window_render(window);
	forma_window_render(window);
	if (forma_popup_is_open(dialog)) { forma_window_destroy(window); return 75; }
	if (!forma_widget_is_focused(main)) { forma_window_destroy(window); return 76; }

	/* Модал закрыт: фокус-цели снова без ограничений. */
	if (!forma_widget_set_focus(other)) { forma_window_destroy(window); return 77; }

	forma_popup_destroy(dialog);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. Escape top-down: по одному верхнему за нажатие ---------- */

static int test_escape_topmost_order(void) {
	FormaWindow *window = forma_test_window("popup escape topdown");
	if (!window) return 80;
	if (!forma_test_main_tree(window)) return 81;
	forma_window_render(window);

	FormaPopup *bottom = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	FormaPopup *top = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!bottom || !top) return 82;
	if (!forma_test_popup_button(window, bottom) || !forma_test_popup_button(window, top)) return 83;
	if (!forma_popup_set_bounds(bottom, 0.0f, 0.0f, 200.0f, 120.0f)) return 84;
	if (!forma_popup_set_bounds(top, 300.0f, 0.0f, 200.0f, 120.0f)) return 85;
	if (!forma_popup_open(bottom) || !forma_popup_open(top)) return 86;
	forma_window_render(window);
	if (!forma_popup_is_open(bottom) || !forma_popup_is_open(top)) return 87;

	/* Первый Escape закрывает только верхний (открыт последним). */
	forma_test_push_escape();
	forma_window_render(window);
	if (forma_popup_is_open(top)) { forma_window_destroy(window); return 88; }
	if (!forma_popup_is_open(bottom)) { forma_window_destroy(window); return 89; }

	/* Второй Escape закрывает нижний. */
	forma_test_push_escape();
	forma_window_render(window);
	if (forma_popup_is_open(bottom)) { forma_window_destroy(window); return 90; }

	forma_popup_destroy(top);
	forma_popup_destroy(bottom);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. spinner-список — тоже overlay: перекрывает popup для Escape ---------- */

static const char *const g_spinner_values[] = {"alpha", "beta", "gamma"};
static size_t g_spinner_selected;
static int g_spinner_selects;

static void forma_test_spinner_select_cb(FormaWidget *widget, size_t index, const char *value, void *userdata) {
	(void)widget; (void)value; (void)userdata;
	g_spinner_selected = index;
	g_spinner_selects++;
}

static int test_escape_spinner_blocks_popup(void) {
	FormaWindow *window = forma_test_window("popup escape spinner");
	if (!window) return 100;
	if (!forma_test_main_tree(window)) return 101;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) return 102;
	if (!forma_test_popup_button(window, popup)) return 103;
	if (!forma_popup_set_bounds(popup, 0.0f, 0.0f, 200.0f, 120.0f)) return 104;
	if (!forma_popup_open(popup)) return 105;

	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.values = forma_spinner_values(g_spinner_values, 3)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!spinner || !root || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 106; }
	if (!forma_spinner_set_on_select(spinner, forma_test_spinner_select_cb, NULL)) { forma_window_destroy(window); return 107; }
	forma_window_render(window);
	if (!forma_widget_set_focus(spinner)) { forma_window_destroy(window); return 108; }

	/* Enter открывает список spinner: open-оверлеев становится два. */
	forma_test_push_enter();
	forma_window_render(window);
	uint32_t open_overlays = forma_test_open_overlays(window);
	if (open_overlays != 2) { forma_window_destroy(window); return 109; }

	/* Escape #1: spinner не topmost-цель popup — popup не закрывается;
	 * key-handler spinner закрывает свой список. */
	forma_test_push_escape();
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) { forma_window_destroy(window); return 110; }
	if (forma_test_open_overlays(window) != 1) { forma_window_destroy(window); return 111; }

	/* Escape #2: spinner закрыт, popup снова topmost — закрывается. */
	forma_test_push_escape();
	forma_window_render(window);
	if (forma_popup_is_open(popup)) { forma_window_destroy(window); return 112; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. spinner: клавиатурное управление (F2) ---------- */

static int test_spinner_keyboard(void) {
	FormaWindow *window = forma_test_window("spinner keyboard");
	if (!window) return 120;
	if (!forma_test_main_tree(window)) return 121;

	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.values = forma_spinner_values(g_spinner_values, 3)
	));
	FormaWidget *root = forma_window_get_root(window);
	if (!spinner || !root || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 122; }
	g_spinner_selects = 0;
	g_spinner_selected = FORMA_SPINNER_NO_SELECTION;
	if (!forma_spinner_set_on_select(spinner, forma_test_spinner_select_cb, NULL)) { forma_window_destroy(window); return 123; }
	forma_window_render(window);
	if (!forma_widget_set_focus(spinner)) { forma_window_destroy(window); return 124; }

	/* Down без выделения выбирает первый (список ещё закрыт). */
	forma_test_push_key(SDLK_DOWN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_DOWN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_spinner_selects != 1 || g_spinner_selected != 0) { forma_window_destroy(window); return 125; }

	/* Down в границах списка двигает выделение. */
	forma_test_push_key(SDLK_DOWN, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_DOWN, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_spinner_selects != 2 || g_spinner_selected != 1) { forma_window_destroy(window); return 126; }

	/* Up возвращает. */
	forma_test_push_key(SDLK_UP, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_UP, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_spinner_selected != 0) { forma_window_destroy(window); return 127; }

	/* Up на границе: потреблено, выделение не меняется. */
	g_spinner_selects = 0;
	forma_test_push_key(SDLK_UP, SDL_KMOD_NONE, true, false);
	forma_test_push_key(SDLK_UP, SDL_KMOD_NONE, false, false);
	forma_window_render(window);
	if (g_spinner_selects != 0 || g_spinner_selected != 0) { forma_window_destroy(window); return 128; }

	/* Enter открывает список; Escape закрывает; Enter закрывает снова
	 * (toggle). Открытость проверяем по open-оверлеям. */
	forma_test_push_enter();
	forma_window_render(window);
	if (forma_test_open_overlays(window) != 1) { forma_window_destroy(window); return 129; }
	forma_test_push_escape();
	forma_window_render(window);
	if (forma_test_open_overlays(window) != 0) { forma_window_destroy(window); return 130; }

	/* Потребление: Enter у focused spinner не активирует чужие дефолты. */
	forma_test_push_enter();
	forma_window_render(window);
	if (forma_test_open_overlays(window) != 1) { forma_window_destroy(window); return 131; }

	/* Disabled spinner клавиши не получает: DOWN уходит в дефолты. */
	if (!forma_spinner_set(spinner, forma_spinner_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 132; }
	uint32_t before = forma_test_open_overlays(window);
	forma_test_push_enter();
	forma_window_render(window);
	if (forma_test_open_overlays(window) != before) { forma_window_destroy(window); return 133; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_popup_focus(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_closed_popup_focus_gated())) { fprintf(stderr, "test_closed_popup_focus_gated: FAIL %d\n", code); return code; }
	if ((code = test_focus_restore_on_close())) { fprintf(stderr, "test_focus_restore_on_close: FAIL %d\n", code); return code; }
	if ((code = test_focus_restore_invalid_target())) { fprintf(stderr, "test_focus_restore_invalid_target: FAIL %d\n", code); return code; }
	if ((code = test_modal_focus_scope())) { fprintf(stderr, "test_modal_focus_scope: FAIL %d\n", code); return code; }
	if ((code = test_escape_topmost_order())) { fprintf(stderr, "test_escape_topmost_order: FAIL %d\n", code); return code; }
	if ((code = test_escape_spinner_blocks_popup())) { fprintf(stderr, "test_escape_spinner_blocks_popup: FAIL %d\n", code); return code; }
	if ((code = test_spinner_keyboard())) { fprintf(stderr, "test_spinner_keyboard: FAIL %d\n", code); return code; }
	printf("test_popup_focus: OK\n");
	return 0;
}
