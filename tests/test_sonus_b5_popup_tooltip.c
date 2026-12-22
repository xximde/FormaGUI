#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * SONUS B5: tooltip блокирует Escape у popup. forma_overlay_is_topmost_open
 * сканирует открытые overlay по order_seq: tooltip создаётся лениво при
 * показе поверх popup и получает больший order_seq, поэтому popup перестаёт
 * быть «самым верхним» и forma_popup_window_key_down игнорирует Escape.
 * Overlay, не принимающий ввод (non_interactive — tooltip), не должен
 * участвовать в определении topmost dismissible-панели. Отрисовка не
 * меняется: tooltip по-прежнему рисуется поверх.
 *
 * Подавление tooltip потерей фокуса (детерминация редкого rc=11 исходного
 * теста): observer tooltip ставит suppress_frame на MOUSE_DOWN/DRAG_START/
 * FOCUS_LOST, обработчик focus-lost дополнительно очищает hover. Suppress-ветка
 * tick закрывает tooltip и СОХРАНЯЕТ owner_id — показ не пере-планируется,
 * пока hover не сменится. Исходный тест вводил движение мыши один раз: реальный
 * SDL_EVENT_WINDOW_FOCUS_LOST между кадром армирования (pending, delay 0) и
 * кадром показа оставлял tooltip скрытым до конца прогона — тот самый редкий
 * rc=11. Показ сделан устойчивым (джиттер hover off->on), последовательность
 * гонки воспроизведена синтетическим фокус-событием детерминированно.
 */

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = SDL_KMOD_NONE;
	event.key.down = down;
	event.key.repeat = false;
	SDL_PushEvent(&event);
}

static bool forma_test_push_focus_lost(void) {
	int count = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	if (!windows || count != 1) { if (windows) SDL_free(windows); return false; }
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
	event.window.windowID = SDL_GetWindowID(windows[0]);
	SDL_free(windows);
	return SDL_PushEvent(&event);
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

struct forma_test_scene {
	FormaWindow *window;
	FormaPopup *popup;
	FormaWidget *item;
	float item_x;
	float item_y;
};

/* Сцена B5: root + popup (100,100,200,120) с кнопкой-item, несущей tooltip,
 * нулевая задержка tooltip уровня Window. */
static bool forma_test_scene_open(struct forma_test_scene *scene, const char *title) {
	memset(scene, 0, sizeof(*scene));
	FormaWindow *window = forma_test_window(title);
	if (!window) return false;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) goto fail;
	FormaWidget *main_button = forma_button_create(window, forma_button_config(
		.text = forma_string("main"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!main_button || !forma_widget_add(root, main_button)) goto fail;
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(.close_on_escape = forma_bool(true)));
	if (!popup) goto fail;
	FormaWidget *host = forma_popup_get_content(popup);
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!host || !item || !forma_widget_add(host, item)) goto fail;
	if (!forma_widget_set_tooltip(item, "item hint")) goto fail;
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 200.0f, 120.0f)) goto fail;
	if (!forma_popup_open(popup)) goto fail;
	forma_window_render(window);
	if (!forma_popup_is_open(popup)) goto fail;

	FormaTooltipStyle style = {0};
	style.delay = forma_duration_ms(0.0f);
	if (!forma_window_set_tooltip_style(window, &style)) goto fail;

	FormaRect rect;
	if (!forma_widget_get_bounds(item, &rect)) goto fail;

	scene->window = window;
	scene->popup = popup;
	scene->item = item;
	scene->item_x = rect.x + rect.width * 0.5f;
	scene->item_y = rect.y + rect.height * 0.5f;
	return true;

fail:
	forma_window_destroy(window);
	memset(scene, 0, sizeof(*scene));
	return false;
}

/* (2,2) — над main_button без tooltip: hover-candidate требует непустой
 * tooltip-текст, поэтому смена hover туда дает owner_id = 0. */
#define FORMA_TEST_NEUTRAL_X 2.0f
#define FORMA_TEST_NEUTRAL_Y 2.0f

/* Появление tooltip при delay 0: кадр с входом ставит pending, следующий
 * кадр показывает. Парковка движения каждый кадр; подавленное состояние
 * (suppress сохраняет owner_id — тот же hover не пере-планирует) снимается
 * периодическим джиттером hover off->on. */
static int forma_test_show_tooltip(FormaWindow *window, float x, float y) {
	for (int i = 0; i < 12; i++) {
		forma_window_render(window);
		if (window->tooltip && window->tooltip->visible) return 0;
		forma_test_push_motion(x, y);
		forma_window_render(window);
		if (window->tooltip && window->tooltip->visible) return 0;
		if (i % 3 == 2) {
			forma_test_push_motion(FORMA_TEST_NEUTRAL_X, FORMA_TEST_NEUTRAL_Y);
			forma_window_render(window);
			forma_test_push_motion(x, y);
			forma_window_render(window);
			if (window->tooltip && window->tooltip->visible) return 0;
		}
	}
	return 1;
}

/* Восстановление показа после подавления: смена hover off->on. */
static bool forma_test_recover_tooltip(FormaWindow *window, float x, float y) {
	forma_test_push_motion(FORMA_TEST_NEUTRAL_X, FORMA_TEST_NEUTRAL_Y);
	forma_window_render(window);
	forma_test_push_motion(x, y);
	forma_window_render(window);
	forma_window_render(window);
	return window->tooltip && window->tooltip->visible;
}

/* ---------- подавление и восстановление: гонка армирования и показ ---------- */

static int test_focus_lost_suppress_recover(void) {
	struct forma_test_scene scene;
	if (!forma_test_scene_open(&scene, "B5 focus lost vs tooltip")) return 1;
	FormaWindow *window = scene.window;

	/* Фаза A — механика редкого rc=11 исходного теста: FOCUS_LOST между
	 * кадром армирования (owner 0->item, pending, delay 0) и кадром показа.
	 * Suppress-ветка сохраняет owner_id, hover очищен, движения больше нет —
	 * tooltip обязан оставаться скрытым до смены hover. */
	forma_test_push_motion(scene.item_x, scene.item_y);
	forma_window_render(window);
	if (!forma_test_push_focus_lost()) { forma_window_destroy(window); return 2; }
	forma_window_render(window);
	for (int i = 0; i < 6; i++) {
		forma_window_render(window);
		if (window->tooltip && window->tooltip->visible) {
			fprintf(stderr, "tooltip re-planned without hover change after focus loss\n");
			forma_window_destroy(window);
			return 3;
		}
	}

	if (!forma_test_recover_tooltip(window, scene.item_x, scene.item_y)) {
		fprintf(stderr, "tooltip did not recover after hover change\n");
		forma_window_destroy(window);
		return 4;
	}

	/* Фаза B — показанный tooltip скрывается потерей фокуса немедленно
	 * и восстанавливается той же сменой hover. */
	if (!forma_test_push_focus_lost()) { forma_window_destroy(window); return 5; }
	forma_window_render(window);
	forma_window_render(window);
	if (window->tooltip && window->tooltip->visible) {
		fprintf(stderr, "shown tooltip survived focus loss\n");
		forma_window_destroy(window);
		return 6;
	}
	if (!forma_test_recover_tooltip(window, scene.item_x, scene.item_y)) {
		fprintf(stderr, "tooltip did not re-show after second focus loss\n");
		forma_window_destroy(window);
		return 7;
	}

	forma_window_destroy(window);
	printf("test_sonus_b5_focus: PASS\n");
	return 0;
}

int forma_test_entry_test_sonus_b5_popup_tooltip(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int result;

	if ((result = test_focus_lost_suppress_recover()) != 0) {
		fprintf(stderr, "FAIL test_focus_lost_suppress_recover (%d)\n", result);
		failures++;
	}

	/* Основной сценарий B5: topmost + Escape при видимом tooltip. */
	struct forma_test_scene scene;
	if (!forma_test_scene_open(&scene, "B5 popup escape vs tooltip")) return 1;

	/* Hover над кнопкой внутри popup: tooltip показывается поверх. */
	if (forma_test_show_tooltip(scene.window, scene.item_x, scene.item_y) != 0 ||
		!scene.window->tooltip->visible) {
		fprintf(stderr, "tooltip did not show over popup\n");
		forma_window_destroy(scene.window);
		return 11;
	}

	/* Инвариант фикса: non_interactive tooltip не вытесняет popup из
	 * topmost-dismissible (до фикса больший order_seq tooltip'а давал
	 * topmost == false, и Escape у popup умирал). */
	if (!forma_overlay_is_topmost_open(&scene.window->overlays, scene.popup->overlay_id)) {
		fprintf(stderr, "non-interactive tooltip displaced popup from topmost\n");
		forma_window_destroy(scene.window);
		return 12;
	}

	/* Escape обязан закрыть popup: tooltip ввод не принимает. */
	forma_test_push_key(SDLK_ESCAPE, true);
	forma_test_push_key(SDLK_ESCAPE, false);
	forma_window_render(scene.window);
	if (forma_popup_is_open(scene.popup)) {
		fprintf(stderr, "Escape ignored while non-interactive tooltip is topmost\n");
		forma_window_destroy(scene.window);
		return 13;
	}

	forma_window_destroy(scene.window);
	if (failures == 0) printf("test_sonus_b5_popup_tooltip: PASS\n");
	return failures == 0 ? 0 : 1;
}
