#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Этап 2 hit-testing: identity виджетов в hit-регионах и target resolution.
 *
 * forma_window_hit_test разрешает точку в FormaHitTestTarget по snapshot
 * hit-регионов последнего завершённого кадра. Порядок наложения выводится
 * из traversal/render order: регионы регистрируются в visit_enter до
 * отрисовки, поэтому последний зарегистрированный регион, содержащий
 * точку, - верхний интерактивный виджет. Идентичность валидируется
 * поиском по дереву на момент вызова: destroyed/pending delete/detached
 * регионы проваливаются к нижележащему. Регионы overlay имеют id == 0 и
 * дают BLOCKED. is_enabled читает klass->is_enabled виджета.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render); клики разведены по кадрам (on_click на
 * is_mouse_pressed, same-frame DOWN+UP не срабатывает).
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define SCROLLER_H 200.0f
#define ROW_H 60.0f
#define EPS 0.02f

static void forma_test_push_motion(int x, int y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = (float)x;
	event.motion.y = (float)y;
	event.motion.xrel = 0.0f;
	event.motion.yrel = 0.0f;
	SDL_PushEvent(&event);
}

static void forma_test_push_button_down(int x, int y) {
	SDL_Event down;
	SDL_zero(down);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = SDL_BUTTON_LEFT;
	down.button.x = (float)x;
	down.button.y = (float)y;
	down.button.clicks = 1;
	down.button.down = true;
	SDL_PushEvent(&down);
}

static void forma_test_push_button_up(int x, int y) {
	SDL_Event up;
	SDL_zero(up);
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.button = SDL_BUTTON_LEFT;
	up.button.x = (float)x;
	up.button.y = (float)y;
	up.button.clicks = 1;
	up.button.down = false;
	SDL_PushEvent(&up);
}

/* Popup Spinner открывается/закрывается кликом в одном кадре. */
static void forma_test_push_click(int x, int y) {
	forma_test_push_button_down(x, y);
	forma_test_push_button_up(x, y);
}

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (int)WINDOW_W, .height = (int)WINDOW_H
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static bool forma_test_expect_target(const FormaWindow *window, float x, float y,
	FormaHitTestKind kind, FormaObjectId id, bool enabled, int *code) {
	FormaHitTestTarget target = forma_window_hit_test(window, x, y);
	if (target.kind != kind || target.id != id || target.enabled != enabled) {
		fprintf(stderr, "hit_test(%.1f,%.1f): kind=%d id=%llu enabled=%d, ожидалось kind=%d id=%llu enabled=%d\n",
			x, y, (int)target.kind, (unsigned long long)target.id, target.enabled,
			(int)kind, (unsigned long long)id, enabled);
		*code = 1;
		return false;
	}
	*code = 0;
	return true;
}

static FormaObjectId forma_test_button_id(const FormaWidget *button) {
	return forma_object_id(&button->object);
}

/* ---------- 1. одиночный виджет, пустые области, границы half-open ---------- */

static int test_single_widget(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit single");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *first = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *second = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !first || !second || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, first) || !forma_widget_add(root, second)) {
		forma_window_destroy(window);
		return 2;
	}

	forma_window_render(window);

	FormaObjectId first_id = forma_test_button_id(first);
	FormaObjectId second_id = forma_test_button_id(second);
	FormaObjectId root_id = forma_object_id(&root->object);

	/* Центры кнопок. */
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, first_id, true, &code)) {
		forma_window_destroy(window); return 3;
	}
	if (!forma_test_expect_target(window, 400.0f, 90.0f, FORMA_HIT_TEST_WIDGET, second_id, true, &code)) {
		forma_window_destroy(window); return 4;
	}

	/* Пустая область - контейнер root, не NONE. */
	if (!forma_test_expect_target(window, 400.0f, 550.0f, FORMA_HIT_TEST_WIDGET, root_id, true, &code)) {
		forma_window_destroy(window); return 5;
	}

	/* Вне окна - NONE. */
	if (!forma_test_expect_target(window, -5.0f, 300.0f, FORMA_HIT_TEST_NONE, 0, true, &code) ||
		!forma_test_expect_target(window, (float)WINDOW_W + 5.0f, 300.0f, FORMA_HIT_TEST_NONE, 0, true, &code)) {
		forma_window_destroy(window); return 6;
	}

	/* Half-open границы: y = 60 принадлежит second, не first. */
	if (!forma_test_expect_target(window, 400.0f, 59.9f, FORMA_HIT_TEST_WIDGET, first_id, true, &code) ||
		!forma_test_expect_target(window, 400.0f, 60.0f, FORMA_HIT_TEST_WIDGET, second_id, true, &code)) {
		forma_window_destroy(window); return 7;
	}

	/* NaN/inf координаты безопасны. */
	if (!forma_test_expect_target(window, 0.0f / 0.0f, 300.0f, FORMA_HIT_TEST_NONE, 0, true, &code) ||
		!forma_test_expect_target(window, 1.0f / 0.0f, 300.0f, FORMA_HIT_TEST_NONE, 0, true, &code)) {
		forma_window_destroy(window); return 8;
	}

	/* Identity валидна для живых виджетов. */
	if (!forma_window_widget_valid(window, first_id) ||
		!forma_window_widget_valid(window, second_id) ||
		forma_window_widget_valid(window, 0) ||
		forma_window_widget_valid(window, 0xDEADBEEFULL) ||
		forma_window_widget_valid(NULL, first_id)) {
		forma_window_destroy(window);
		return 9;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. перекрытие: поздний sibling получает точку пересечения ---------- */

static int test_overlap_late_sibling(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit overlap");
	if (!window) return 10;

	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 11;
	}
	FormaWidget *floats[2] = {0};
	FormaWidget *rows[2][6] = {{0}};
	for (int i = 0; i < 2; i++) {
		floats[i] = forma_float_create(window, forma_float_config(
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f)
		));
		if (!floats[i] || !forma_widget_add(root, floats[i]) ||
			!forma_widget_set_position(floats[i], forma_pos_px(i ? 100.0f : 0.0f), forma_pos_px(i ? 100.0f : 0.0f))) {
			forma_window_destroy(window);
			return 12;
		}
		for (int r = 0; r < 6; r++) {
			rows[i][r] = forma_button_create(window, forma_button_config(
				.text = forma_string("F"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
			));
			if (!rows[i][r] || !forma_widget_set_position(rows[i][r], forma_pos_px(0.0f), forma_pos_px(40.0f * (float)r)) ||
				!forma_widget_add(floats[i], rows[i][r])) {
				forma_window_destroy(window);
				return 13;
			}
		}
	}

	forma_window_render(window);

	/* Точка пересечения (150,150): рисуется B, его строка на abs y 140..180. */
	if (!forma_test_expect_target(window, 150.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1][1]), true, &code)) {
		forma_window_destroy(window); return 14;
	}
	/* Точка (150,105) - строка 0 B (abs y 100..140). */
	if (!forma_test_expect_target(window, 150.0f, 105.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1][0]), true, &code)) {
		forma_window_destroy(window); return 15;
	}
	/* Точка (250,150) - внутри B, но вне его строк (x rel > 100): контейнер B. */
	if (!forma_test_expect_target(window, 250.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&floats[1]->object), true, &code)) {
		forma_window_destroy(window); return 15;
	}
	/* Точка (50,50) - вне B, строка A (abs 40..80). */
	if (!forma_test_expect_target(window, 50.0f, 50.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[0][1]), true, &code)) {
		forma_window_destroy(window); return 16;
	}
	/* Точка (150, 60) - внутри контейнера A по геометрии, но строки A только
	 * x 0..100: контейнер A. */
	if (!forma_test_expect_target(window, 150.0f, 60.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&floats[0]->object), true, &code)) {
		forma_window_destroy(window); return 17;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. disabled: цель возвращается с enabled=false ---------- */

static int test_disabled_target(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit disabled");
	if (!window) return 20;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("D"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H),
		.disabled = forma_bool(true)
	));
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.disabled = forma_bool(true)
	));
	if (!root || !button || !slider || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, button) || !forma_widget_add(root, slider)) {
		forma_window_destroy(window);
		return 21;
	}

	forma_window_render(window);

	FormaObjectId button_id = forma_test_button_id(button);
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, button_id, false, &code)) {
		forma_window_destroy(window); return 22;
	}
	if (!forma_test_expect_target(window, 200.0f, 75.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&slider->object), false, &code)) {
		forma_window_destroy(window); return 23;
	}

	/* Включение меняет enabled без смены target. */
	if (!forma_button_set(button, forma_button_config(.disabled = forma_bool(false)))) {
		forma_window_destroy(window);
		return 24;
	}
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, button_id, true, &code)) {
		forma_window_destroy(window); return 25;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. detached subtree: регионы проваливаются к нижележащему ---------- */

static int test_detached_skipped(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit detached");
	if (!window) return 30;

	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 31;
	}
	FormaWidget *floats[2] = {0};
	FormaWidget *rows[2][6] = {{0}};
	for (int i = 0; i < 2; i++) {
		floats[i] = forma_float_create(window, forma_float_config(
			.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
			.padding = forma_padding(0.0f)
		));
		if (!floats[i] || !forma_widget_add(root, floats[i]) ||
			!forma_widget_set_position(floats[i], forma_pos_px(i ? 100.0f : 0.0f), forma_pos_px(i ? 100.0f : 0.0f))) {
			forma_window_destroy(window);
			return 32;
		}
		for (int r = 0; r < 6; r++) {
			rows[i][r] = forma_button_create(window, forma_button_config(
				.text = forma_string("F"), .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(40.0f)
			));
			if (!rows[i][r] || !forma_widget_set_position(rows[i][r], forma_pos_px(0.0f), forma_pos_px(40.0f * (float)r)) ||
				!forma_widget_add(floats[i], rows[i][r])) {
				forma_window_destroy(window);
				return 33;
			}
		}
	}

	forma_window_render(window);
	if (!forma_test_expect_target(window, 150.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1][1]), true, &code)) {
		forma_window_destroy(window); return 34;
	}

	/* Detach верхнего B без рендера: snapshot регионов прошлого кадра ещё
	 * содержит B, но дерево помечает его невидимым - сквозной провал к A. */
	if (!forma_widget_detach(floats[1])) {
		forma_window_destroy(window);
		return 35;
	}
	if (!forma_test_expect_target(window, 150.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&floats[0]->object), true, &code)) {
		forma_window_destroy(window); return 36;
	}
	if (forma_window_widget_valid(window, forma_test_button_id(rows[1][1]))) {
		forma_window_destroy(window);
		return 37;
	}

	/* После рендера регионы B исчезли - результат тот же. */
	forma_window_render(window);
	if (!forma_test_expect_target(window, 150.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&floats[0]->object), true, &code)) {
		forma_window_destroy(window); return 38;
	}

	/* Возврат B восстанавливает приоритет. */
	if (!forma_widget_attach(floats[1])) {
		forma_window_destroy(window);
		return 39;
	}
	forma_window_render(window);
	if (!forma_test_expect_target(window, 150.0f, 150.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1][1]), true, &code)) {
		forma_window_destroy(window); return 40;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. удаление цели: провал к нижележащему, валидация id ---------- */

static void forma_test_click_delete(FormaWidget *widget, void *userdata) {
	(void)widget;
	forma_widget_delete((FormaWidget *)userdata);
}

static int test_destroyed_skipped(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit destroyed");
	if (!window) return 50;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *killer = forma_button_create(window, forma_button_config(
		.text = forma_string("K"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *victim = forma_button_create(window, forma_button_config(
		.text = forma_string("V"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !killer || !victim || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, killer) || !forma_widget_add(root, victim) ||
		!forma_button_set_on_click(killer, forma_test_click_delete, victim)) {
		forma_window_destroy(window);
		return 51;
	}

	forma_window_render(window);
	FormaObjectId victim_id = forma_test_button_id(victim);
	if (!forma_window_widget_valid(window, victim_id)) {
		forma_window_destroy(window);
		return 52;
	}

	/* Клик по killer во время traversal: on_click удаляет victim (deferred).
	 * Кадр коммитит удаление. */
	forma_test_push_motion(400, 30);
	forma_test_push_button_down(400, 30);
	forma_window_render(window);
	forma_test_push_button_up(400, 30);
	forma_window_render(window);

	if (forma_window_widget_valid(window, victim_id)) {
		forma_window_destroy(window);
		return 53;
	}
	/* Точка жертвы (60..120): провал к root, без краша и без dangling. */
	if (!forma_test_expect_target(window, 400.0f, 90.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&root->object), true, &code)) {
		forma_window_destroy(window); return 54;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. overlay/popup: BLOCKED внутри границ, виджет вне ---------- */

static int test_overlay_block(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit overlay");
	if (!window) return 60;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) {
		forma_window_destroy(window);
		return 61;
	}
	static const char *items[4] = {"a0", "a1", "a2", "a3"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 4),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *row = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!spinner || !row || !forma_widget_add(scroller, spinner) ||
		!forma_widget_add(scroller, row)) {
		forma_window_destroy(window);
		return 62;
	}

	forma_window_render(window);

	/* Открытый popup: точка внутри границ - BLOCKED, вне - виджет. */
	forma_test_push_motion(400, 30);
	forma_test_push_click(400, 30);
	forma_window_render(window);
	if (!forma_overlay_pointer_blocked(window, 400.0f, 100.0f)) {
		forma_window_destroy(window);
		return 63;
	}
	if (!forma_test_expect_target(window, 400.0f, 100.0f, FORMA_HIT_TEST_BLOCKED, 0, true, &code)) {
		forma_window_destroy(window); return 64;
	}
	if (!forma_test_expect_target(window, 400.0f, 550.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&root->object), true, &code)) {
		forma_window_destroy(window); return 65;
	}

	/* Закрытие popup восстанавливает target строки. */
	forma_test_push_motion(400, 30);
	forma_test_push_click(400, 30);
	forma_window_render(window);
	if (forma_overlay_pointer_blocked(window, 400.0f, 100.0f)) {
		forma_window_destroy(window);
		return 66;
	}
	if (!forma_test_expect_target(window, 400.0f, 100.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(row), true, &code)) {
		forma_window_destroy(window); return 67;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. scroll offset: цель следует за прокруткой ---------- */

static int test_scroll_offset_target(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit scroll");
	if (!window) return 70;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_H),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) {
		forma_window_destroy(window);
		return 71;
	}
	FormaWidget *rows[6] = {0};
	for (int i = 0; i < 6; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 72;
		}
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);

	/* offset 0: точка 30 - строка 0. */
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[0]), true, &code)) {
		forma_window_destroy(window); return 73;
	}

	/* offset 60: та же точка - строка 1 (регионы следуют за прокруткой). */
	state->offset.y = 60.0f;
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1]), true, &code)) {
		forma_window_destroy(window); return 74;
	}

	/* Частичный сдвиг 30: строка 0 видима наполовину (0..30),
	 * точка 10 - строка 0, точка 40 - строка 1. */
	state->offset.y = 30.0f;
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 10.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[0]), true, &code) ||
		!forma_test_expect_target(window, 400.0f, 40.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[1]), true, &code)) {
		forma_window_destroy(window); return 75;
	}

	/* Кламп offset: viewport показывает хвост, точка 190 - строка 5. */
	state->offset.y = 160.0f;
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 190.0f, FORMA_HIT_TEST_WIDGET,
		forma_test_button_id(rows[5]), true, &code)) {
		forma_window_destroy(window); return 76;
	}

	/* Ниже scroller - root, не строки. */
	if (!forma_test_expect_target(window, 400.0f, 400.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&root->object), true, &code)) {
		forma_window_destroy(window); return 77;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. ScreenManager: цель следует за активным экраном ---------- */

static int test_screen_manager_target(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit screens");
	if (!window) return 80;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_a = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *screen_b = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !screen_a || !screen_b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, screen_a) || !forma_widget_add(root, screen_b)) {
		forma_window_destroy(window);
		return 81;
	}
	FormaWidget *row_a = forma_button_create(window, forma_button_config(
		.text = forma_string("A"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *row_b = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!row_a || !row_b || !forma_widget_add(screen_a, row_a) ||
		!forma_widget_add(screen_b, row_b)) {
		forma_window_destroy(window);
		return 82;
	}
	FormaScreenManager *manager = forma_screen_manager_create(window);
	if (!manager || !forma_screen_manager_register(manager, "a", screen_a) ||
		!forma_screen_manager_register(manager, "b", screen_b)) {
		forma_window_destroy(window);
		return 83;
	}

	forma_window_render(window);
	FormaObjectId row_a_id = forma_test_button_id(row_a);
	FormaObjectId row_b_id = forma_test_button_id(row_b);

	/* Активен a: точка строки a. */
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, row_a_id, true, &code)) {
		forma_window_destroy(window); return 84;
	}

	/* Переключение на b: та же точка - строка b; a невалиден (скрыт). */
	if (!forma_screen_manager_switch(manager, "b")) {
		forma_window_destroy(window);
		return 85;
	}
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, row_b_id, true, &code)) {
		forma_window_destroy(window); return 86;
	}
	if (forma_window_widget_valid(window, row_a_id)) {
		forma_window_destroy(window);
		return 87;
	}

	/* Обратно на a. */
	if (!forma_screen_manager_switch(manager, "a")) {
		forma_window_destroy(window);
		return 88;
	}
	forma_window_render(window);
	if (!forma_test_expect_target(window, 400.0f, 30.0f, FORMA_HIT_TEST_WIDGET, row_a_id, true, &code)) {
		forma_window_destroy(window); return 89;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 9. widget_valid: контракт identity ---------- */

static int test_widget_valid_contract(void) {
	FormaWindow *window = forma_test_window("FormaGUI hit valid");
	if (!window) return 100;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *inner = forma_button_create(window, forma_button_config(
		.text = forma_string("I"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !panel || !inner || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, panel) || !forma_widget_add(panel, inner)) {
		forma_window_destroy(window);
		return 101;
	}
	forma_window_render(window);

	FormaObjectId inner_id = forma_test_button_id(inner);

	/* Detach панели: descendant недоступен, root жив. */
	if (!forma_widget_detach(panel)) {
		forma_window_destroy(window);
		return 102;
	}
	if (forma_window_widget_valid(window, inner_id)) {
		forma_window_destroy(window);
		return 103;
	}

	/* Удаление панели: descendant вне дерева. */
	forma_window_render(window);
	if (!forma_widget_delete(panel)) {
		forma_window_destroy(window);
		return 104;
	}
	if (forma_window_widget_valid(window, inner_id)) {
		forma_window_destroy(window);
		return 105;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. titlebar: draggable-регион с identity виджета ---------- */

static int test_titlebar_draggable_region(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit titlebar");
	if (!window) return 110;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *titlebar = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *body = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("X"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !titlebar || !body || !button ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, titlebar) || !forma_widget_add(root, body) ||
		!forma_widget_add(body, button)) {
		forma_window_destroy(window);
		return 111;
	}
	/* custom_titlebar требует attached+visible виджет; draggable он
	 * получает автоматически (forma_widget.c:684). */
	if (!forma_window_set_custom_titlebar(window, titlebar)) {
		forma_window_destroy(window);
		return 111;
	}

	forma_window_render(window);

	/* Регион titlebar: draggable, identity виджета, геометрия 800x40. */
	const FormaPlatformHitRegion *title_region = NULL;
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (region->id == forma_object_id(&titlebar->object)) {
			title_region = region;
			break;
		}
	}
	if (!title_region || !title_region->draggable ||
		fabsf(title_region->width - WINDOW_W) > EPS ||
		fabsf(title_region->height - 40.0f) > EPS) {
		forma_window_destroy(window);
		return 113;
	}
	/* Регион кнопки не draggable. */
	const FormaPlatformHitRegion *button_region = NULL;
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (region->id == forma_object_id(&button->object)) {
			button_region = region;
			break;
		}
	}
	if (!button_region || button_region->draggable) {
		forma_window_destroy(window);
		return 114;
	}
	/* hit_test на titlebar возвращает identity titlebar. */
	if (!forma_test_expect_target(window, 400.0f, 20.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&titlebar->object), true, &code)) {
		forma_window_destroy(window); return 115;
	}

	forma_window_destroy(window);
	/* Фактическое перетаскивание окна SDL_HITTEST_DRAGGABLE автоматизации
	 * не поддаётся (перемещение окна ОС) - ручная проверка. */
	return 0;
}

/* ---------- 11. регрессия: клик кнопки по target resolution ---------- */

static void forma_test_click_count(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

static int test_regression_button_click(void) {
	FormaWindow *window = forma_test_window("FormaGUI hit click");
	if (!window) return 120;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("C"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	int clicks = 0;
	if (!root || !button || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, button) ||
		!forma_button_set_on_click(button, forma_test_click_count, &clicks)) {
		forma_window_destroy(window);
		return 121;
	}

	forma_window_render(window);

	/* DOWN-кадр: is_mouse_pressed -> on_click. */
	forma_test_push_motion(400, 30);
	forma_test_push_button_down(400, 30);
	forma_window_render(window);
	forma_test_push_button_up(400, 30);
	forma_window_render(window);
	if (clicks != 1) {
		forma_window_destroy(window);
		return 122;
	}

	/* Точка вне кнопки не даёт клика. */
	forma_test_push_motion(400, 300);
	forma_test_push_button_down(400, 300);
	forma_window_render(window);
	forma_test_push_button_up(400, 300);
	forma_window_render(window);
	if (clicks != 1) {
		forma_window_destroy(window);
		return 123;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. регрессия: drag слайдера по координатам ---------- */

static int test_regression_slider_drag(void) {
	FormaWindow *window = forma_test_window("FormaGUI hit slider");
	if (!window) return 130;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(30.0f)
	));
	if (!root || !slider || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, slider)) {
		forma_window_destroy(window);
		return 131;
	}

	forma_window_render(window);

	/* Геометрия берётся из фактического hit-региона: Box центрирует
	 * fixed-width ребёнка на поперечной оси, x не обязан быть 0. */
	const FormaPlatformHitRegion *region = NULL;
	for (size_t i = 0; i < window->hit_region_count; i++) {
		if (window->hit_regions[i].id == forma_object_id(&slider->object)) {
			region = &window->hit_regions[i];
			break;
		}
	}
	if (!region || region->width < 100.0f) {
		forma_window_destroy(window);
		return 132;
	}
	/* Формула forma_slider_update_value_from_x: start/end с thumb-инсетом
	 * (thumb_width 16), snap к step 0.01. */
	float start = region->x + 8.0f;
	float end = region->x + region->width - 8.0f;
	float click_x = start + 0.75f * (end - start);
	float drag_x = start + 0.95f * (end - start);

	/* Клик: value -> 0.75. */
	forma_test_push_motion((int)click_x, 15);
	forma_test_push_button_down((int)click_x, 15);
	forma_window_render(window);

	FormaSliderConfig config;
	if (!forma_slider_get(slider, &config) || !forma_float_is_set(config.value)) {
		forma_window_destroy(window);
		return 132;
	}
	if (fabsf(config.value.value - 0.75f) > 0.02f) {
		fprintf(stderr, "slider value after click: %.3f\n", config.value.value);
		forma_window_destroy(window);
		return 133;
	}

	/* Drag вправо: ~0.95. */
	forma_test_push_motion((int)drag_x, 15);
	forma_window_render(window);
	forma_test_push_button_up((int)drag_x, 15);
	forma_window_render(window);
	if (!forma_slider_get(slider, &config) || !forma_float_is_set(config.value)) {
		forma_window_destroy(window);
		return 134;
	}
	if (fabsf(config.value.value - 0.95f) > 0.02f) {
		fprintf(stderr, "slider value after drag: %.3f\n", config.value.value);
		forma_window_destroy(window);
		return 135;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. регрессия: редактирование Input ---------- */

static int test_regression_input_edit(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit input");
	if (!window) return 140;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
	));
	if (!root || !input || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 141;
	}

	forma_window_render(window);

	/* Фокус: зажатие на Input, release в следующем кадре. */
	forma_test_push_motion(400, 20);
	forma_test_push_button_down(400, 20);
	forma_window_render(window);
	forma_test_push_button_up(400, 20);
	forma_window_render(window);
	if (!window->scroll_routing.text_edit_active) {
		forma_window_destroy(window);
		return 142;
	}

	/* Ввод текста. */
	static const char typed[] = "xyz";
	forma_test_push_text(typed);
	forma_window_render(window);

	FormaInputConfig config;
	if (!forma_input_get(input, &config) || !config.text.value || strcmp(config.text.value, "xyz") != 0) {
		forma_window_destroy(window);
		return 143;
	}

	/* Identity Input разрешается в его координатах. */
	if (!forma_test_expect_target(window, 400.0f, 20.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&input->object), true, &code)) {
		forma_window_destroy(window); return 144;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 14. изменение дерева в кадре: detach по клику ---------- */

static void forma_test_click_detach(FormaWidget *widget, void *userdata) {
	(void)widget;
	forma_widget_detach((FormaWidget *)userdata);
}

static int test_tree_mutation_in_frame(void) {
	int code;
	FormaWindow *window = forma_test_window("FormaGUI hit mutate");
	if (!window) return 150;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *killer = forma_button_create(window, forma_button_config(
		.text = forma_string("K"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	FormaWidget *victim = forma_button_create(window, forma_button_config(
		.text = forma_string("V"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
	));
	if (!root || !killer || !victim || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, killer) || !forma_widget_add(root, victim) ||
		!forma_button_set_on_click(killer, forma_test_click_detach, victim)) {
		forma_window_destroy(window);
		return 151;
	}

	forma_window_render(window);
	FormaObjectId victim_id = forma_test_button_id(victim);
	if (!forma_window_widget_valid(window, victim_id)) {
		forma_window_destroy(window);
		return 152;
	}

	/* Detach жертвы из callback во время traversal. */
	forma_test_push_motion(400, 30);
	forma_test_push_button_down(400, 30);
	forma_window_render(window);
	forma_test_push_button_up(400, 30);
	forma_window_render(window);

	/* Victim жив, но недоступен; точка жертвы проваливается к root. */
	if (forma_window_widget_valid(window, victim_id)) {
		forma_window_destroy(window);
		return 153;
	}
	if (!forma_test_expect_target(window, 400.0f, 90.0f, FORMA_HIT_TEST_WIDGET,
		forma_object_id(&root->object), true, &code)) {
		forma_window_destroy(window); return 154;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- LAY-15: hit-регионы мостят дробные слоты без разрывов ---------- */

static int test_fractional_slot_tiling(void) {
	int code;

	/* Подсистемный случай: дробные logical-слоты при масштабе 1.0.
	 * Три фиксированных высоты 100.6: старый per-component trunc давал
	 * B=[100,200), C=[201,...) и мёртвый зазор [200,201) — точка 200.5
	 * проваливалась к root. Edge quantization (floor от суммы) смежные
	 * регионы объединяет. */
	FormaWindow *window = forma_test_window("FormaGUI hit fractional tiling");
	if (!window) return 101;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *bands[3] = {NULL, NULL, NULL};
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window); return 102;
	}
	for (int i = 0; i < 3; i++) {
		bands[i] = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(100.6f)
		));
		if (!bands[i] || !forma_widget_add(root, bands[i])) {
			forma_window_destroy(window); return 103;
		}
	}
	forma_window_render(window);

	FormaRect rb = {0};
	if (!forma_widget_get_bounds(bands[1], &rb)) {
		forma_window_destroy(window); return 104;
	}
	/* Пол на границе B/C минус 0.5 — внутри хвоста дробного низа B. */
	if (!forma_test_expect_target(window, 400.0f, (float)(int)(rb.y + rb.height) - 0.5f,
		FORMA_HIT_TEST_WIDGET, forma_object_id(&bands[1]->object), true, &code)) {
		forma_window_destroy(window); return 105;
	}
	forma_window_destroy(window);

	/* Фракционный DPI: 301/1.5 = 200.6667 logical — окно с дробным краем.
	 * Старый код обрезал root-регион до [0,200), последняя device-строка
	 * (центр 200.33) была некликабельна (NONE). Новый root публикуется
	 * полными logical-координатами: точка принадлежит root. */
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.5", 1);
	FormaWindow *frac = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI hit fractional dpi"), .width = 301, .height = 301
	));
	if (!frac) {
		SDL_unsetenv_unsafe("FORMA_UI_SCALE");
		return 106;
	}
	FormaWidget *froot = forma_box_create(frac, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *fb[3] = {NULL, NULL, NULL};
	if (!froot || !forma_window_set_root(frac, froot)) {
		forma_window_destroy(frac); SDL_unsetenv_unsafe("FORMA_UI_SCALE"); return 107;
	}
	for (int i = 0; i < 3; i++) {
		fb[i] = forma_box_create(frac, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill()
		));
		if (!fb[i] || !forma_widget_add(froot, fb[i])) {
			forma_window_destroy(frac); SDL_unsetenv_unsafe("FORMA_UI_SCALE"); return 108;
		}
	}
	forma_window_render(frac);
	SDL_unsetenv_unsafe("FORMA_UI_SCALE");

	FormaRect frb = {0};
	if (!forma_widget_get_bounds(fb[1], &frb)) {
		forma_window_destroy(frac); return 109;
	}
	/* Зазор между B и C: старый B=[66,132), C=[133,...); точка 132.5 теперь B. */
	if (!forma_test_expect_target(frac, 10.0f, (float)(int)(frb.y + frb.height) - 0.5f,
		FORMA_HIT_TEST_WIDGET, forma_object_id(&fb[1]->object), true, &code)) {
		forma_window_destroy(frac); return 110;
	}
	/* Крайняя строка/столбец окна: центр последнего device-пикселя. */
	/* K3 (owner Q1): край полос = 200.667 при scale 1.5 грани
	 * round-half-away остаётся 200.667 (ровно 301 device-пиксель), поэтому
	 * последняя device-строка/столбец (центр 200.33) принадлежит полосе —
	 * как и отрисовка: draw-list снапит те же границы. Ранее int-truncate
	 * отдавал этот пиксель root. */
	if (!forma_test_expect_target(frac, 200.33f, 10.0f,
		FORMA_HIT_TEST_WIDGET, forma_object_id(&fb[0]->object), true, &code)) {
		forma_window_destroy(frac); return 111;
	}
	if (!forma_test_expect_target(frac, 10.0f, 200.33f,
		FORMA_HIT_TEST_WIDGET, forma_object_id(&fb[2]->object), true, &code)) {
		forma_window_destroy(frac); return 112;
	}

	forma_window_destroy(frac);
	return 0;
}

/* ---------- 15. R6-local EVT-13: WM-перехват press без двойного потребления ---------- */

/*
 * Контракт EVT-13: там, где оконный менеджер забирает нажатие
 * (draggable-полоса титлбара, физическая полоса resize borderless-окна),
 * Event Core помечает точку BLOCKED: built-in-виджет под ней не
 * активируется параллельно с системным move/resize, захват не берётся.
 * Композиция hit-регионов и контракт .draggable не изменены: виджет,
 * чей регион верхний в полосе (кнопка титлбара), работает как раньше.
 * SDL_EVENT_WINDOW_HIT_TEST при удерживаемой кнопке чистит Nuklear-input
 * тем же release_input-путём, что потеря фокуса (без залипания press).
 */

#define EVT13_ROWS 12

typedef struct {
	FormaWindow *window;
	FormaWidget *titlebar;
	FormaWidget *title_button;
	FormaWidget *scroller;
	FormaWidget *rows[EVT13_ROWS];
} Evt13Scene;

static void evt13_scene_destroy(Evt13Scene *scene) {
	if (scene->window) forma_window_destroy(scene->window);
	memset(scene, 0, sizeof(*scene));
}

static bool evt13_scene_init(Evt13Scene *scene, const char *title, bool resizable) {
	memset(scene, 0, sizeof(*scene));
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (int)WINDOW_W, .height = (int)WINDOW_H,
		.resizable = forma_bool(resizable)
	));
	if (!window) return false;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return false;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->titlebar = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->title_button = forma_button_create(window, forma_button_config(
		.text = forma_string("X"), .size.width = forma_size_fixed(60.0f), .size.height = forma_size_fill()
	));
	scene->scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	scene->window = window;
	if (!root || !scene->titlebar || !scene->title_button || !scene->scroller ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, scene->titlebar) ||
		!forma_widget_add(root, scene->scroller) ||
		!forma_widget_add(scene->titlebar, scene->title_button)) {
		evt13_scene_destroy(scene);
		return false;
	}
	/* 12 строк по 60 в viewport 560: content 720, max 160, бегунок
	 * при offset 0 занимает трек y 40..~475 (наш пресс на 300 внутри). */
	for (int i = 0; i < EVT13_ROWS; i++) {
		scene->rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_H)
		));
		if (!scene->rows[i] || !forma_widget_add(scene->scroller, scene->rows[i])) {
			evt13_scene_destroy(scene);
			return false;
		}
	}
	if (!forma_window_set_custom_titlebar(window, scene->titlebar)) {
		evt13_scene_destroy(scene);
		return false;
	}
	forma_window_render(window);
	forma_window_render(window);
	return true;
}

static void forma_test_push_hit_test(void) {
	SDL_Event ev;
	SDL_zero(ev);
	ev.type = SDL_EVENT_WINDOW_HIT_TEST;
	ev.window.windowID = 0; /* синтетика без владельца: dispatch всем очередям */
	SDL_PushEvent(&ev);
}

static int test_evt13_os_press_capture(void) {
	Evt13Scene scene;
	if (!evt13_scene_init(&scene, "FormaGUI evt13 wm capture", true)) return 540;
	FormaWindow *window = scene.window;
	FormaEventCore *core = &window->event_core;
	FormaScrollState *state = forma_box_scroll(scene.scroller);

	/* 1. Предикат = тот же критерий, что у WM-callback. */
	if (!forma_platform_os_captures_press(window->platform, 400.0f, 20.0f)) {
		evt13_scene_destroy(&scene); return 541; /* draggable-полоса титлбара */
	}
	if (forma_platform_os_captures_press(window->platform, 40.0f, 20.0f)) {
		evt13_scene_destroy(&scene); return 542; /* кнопка титлбара верхняя в полосе */
	}
	if (forma_platform_os_captures_press(window->platform, 400.0f, 300.0f)) {
		evt13_scene_destroy(&scene); return 543; /* обычная тело-точка */
	}
	if (!forma_platform_os_captures_press(window->platform, 797.0f, 300.0f)) {
		evt13_scene_destroy(&scene); return 544; /* физическая полоса resize 6px */
	}
	if (forma_platform_os_captures_press(window->platform, 791.0f, 300.0f)) {
		evt13_scene_destroy(&scene); return 545; /* полоса кончилась, бегунок живой */
	}

	/* 2. Контроль проходимости: press на бегунке вне полосы начинает drag
	 * (тот же пресс в захваченной точке обязан быть подавлен). */
	forma_test_push_motion(791, 300);
	forma_test_push_button_down(791, 300);
	forma_window_render(window);
	if (!state->scrollbar_dragging) {
		forma_window_render(window);
		evt13_scene_destroy(&scene); return 546;
	}
	forma_test_push_button_up(791, 300);
	forma_window_render(window);

	/* 3. Полоса resize поверх бегунка: BLOCKED, без захвата, drag не стартует. */
	forma_test_push_motion(797, 300);
	forma_test_push_button_down(797, 300);
	forma_window_render(window);
	if (!core->frame_press_blocked[0]) {
		evt13_scene_destroy(&scene); return 547;
	}
	if (core->press_capture[0] != 0) {
		evt13_scene_destroy(&scene); return 548;
	}
	if (state->scrollbar_dragging) {
		evt13_scene_destroy(&scene); return 549;
	}
	forma_test_push_button_up(797, 300);
	forma_window_render(window);

	/* 4. Draggable-полоса титлбара: тот же трактмент. */
	forma_test_push_motion(400, 20);
	forma_test_push_button_down(400, 20);
	forma_window_render(window);
	if (!core->frame_press_blocked[0] || core->press_capture[0] != 0) {
		evt13_scene_destroy(&scene); return 550;
	}
	forma_test_push_button_up(400, 20);
	forma_window_render(window);

	/* 5. Негативный контроль: виджеты вне перехвата кликаются как раньше. */
	int tb_clicks = 0, row_clicks = 0;
	if (!forma_button_set_on_click(scene.title_button, forma_test_click_count, &tb_clicks) ||
		!forma_button_set_on_click(scene.rows[4], forma_test_click_count, &row_clicks)) {
		evt13_scene_destroy(&scene); return 551;
	}
	forma_test_push_click(40, 20);
	forma_window_render(window);
	forma_test_push_motion(400, 330);
	forma_test_push_button_down(400, 330);
	forma_window_render(window);
	forma_test_push_button_up(400, 330);
	forma_window_render(window);
	if (tb_clicks != 1 || row_clicks != 1) {
		evt13_scene_destroy(&scene); return 552;
	}

	/* 6. HIT_TEST при удерживаемой кнопке чистит Nuklear-input
	 * (release_input-путь), не давая widget-press залипать через move/resize;
	 * Forma-захват при этом живёт своей жизнью до UP. */
	struct nk_context *nkx = forma_platform_nuklear(window->platform);
	if (!nkx) { evt13_scene_destroy(&scene); return 553; }
	forma_test_push_motion(400, 330);
	forma_test_push_button_down(400, 330);
	forma_window_render(window);
	if (!nkx->input.mouse.buttons[NK_BUTTON_LEFT].down || core->press_capture[0] == 0) {
		forma_test_push_button_up(400, 330);
		evt13_scene_destroy(&scene); return 554;
	}
	forma_test_push_hit_test();
	forma_window_render(window);
	if (nkx->input.mouse.buttons[NK_BUTTON_LEFT].down) {
		evt13_scene_destroy(&scene); return 555;
	}
	forma_test_push_button_up(400, 330);
	forma_window_render(window);
	if (core->press_capture[0] != 0) {
		evt13_scene_destroy(&scene); return 556;
	}
	evt13_scene_destroy(&scene);

	/* 7. Контроль условности: non-resizable окно с тем же титлбаром полосу
	 * resize не забирает - бегунок по тем же координатам тянется. */
	Evt13Scene ctrl;
	if (!evt13_scene_init(&ctrl, "FormaGUI evt13 ctrl", false)) return 557;
	if (forma_platform_os_captures_press(ctrl.window->platform, 797.0f, 300.0f)) {
		evt13_scene_destroy(&ctrl); return 558;
	}
	FormaScrollState *ctrl_state = forma_box_scroll(ctrl.scroller);
	forma_test_push_motion(797, 300);
	forma_test_push_button_down(797, 300);
	forma_window_render(ctrl.window);
	if (!ctrl_state->scrollbar_dragging) {
		forma_window_render(ctrl.window);
		evt13_scene_destroy(&ctrl); return 559;
	}
	forma_test_push_button_up(797, 300);
	forma_window_render(ctrl.window);
	evt13_scene_destroy(&ctrl);
	return 0;
}

int forma_test_entry_test_hit_testing(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_single_widget())) { fprintf(stderr, "test_single_widget: FAIL %d\n", code); return code; }
	printf("OK single widget, empty areas, half-open edges, NaN safe, valid contract\n");
	if ((code = test_overlap_late_sibling())) { fprintf(stderr, "test_overlap_late_sibling: FAIL %d\n", code); return code; }
	printf("OK overlap: late sibling wins at intersection\n");
	if ((code = test_disabled_target())) { fprintf(stderr, "test_disabled_target: FAIL %d\n", code); return code; }
	printf("OK disabled: target kept, enabled=false, re-enable works\n");
	if ((code = test_detached_skipped())) { fprintf(stderr, "test_detached_skipped: FAIL %d\n", code); return code; }
	printf("OK detached subtree skipped through to underlying\n");
	if ((code = test_destroyed_skipped())) { fprintf(stderr, "test_destroyed_skipped: FAIL %d\n", code); return code; }
	printf("OK deleted target skipped, no dangling, valid=false\n");
	if ((code = test_overlay_block())) { fprintf(stderr, "test_overlay_block: FAIL %d\n", code); return code; }
	printf("OK overlay popup: BLOCKED inside, widget outside, restore after close\n");
	if ((code = test_scroll_offset_target())) { fprintf(stderr, "test_scroll_offset_target: FAIL %d\n", code); return code; }
	printf("OK scroll offset: target follows scroll, partial rows, clamp\n");
	if ((code = test_screen_manager_target())) { fprintf(stderr, "test_screen_manager_target: FAIL %d\n", code); return code; }
	printf("OK ScreenManager: target follows active screen, hidden invalid\n");
	if ((code = test_widget_valid_contract())) { fprintf(stderr, "test_widget_valid_contract: FAIL %d\n", code); return code; }
	printf("OK widget_valid: descendant of detached/deleted panel invalid\n");
	if ((code = test_titlebar_draggable_region())) { fprintf(stderr, "test_titlebar_draggable_region: FAIL %d\n", code); return code; }
	printf("OK titlebar: draggable region with widget identity (drag itself - manual)\n");
	if ((code = test_regression_button_click())) { fprintf(stderr, "test_regression_button_click: FAIL %d\n", code); return code; }
	printf("OK regression: button click inside target, not outside\n");
	if ((code = test_regression_slider_drag())) { fprintf(stderr, "test_regression_slider_drag: FAIL %d\n", code); return code; }
	printf("OK regression: slider click-jump and drag\n");
	if ((code = test_regression_input_edit())) { fprintf(stderr, "test_regression_input_edit: FAIL %d\n", code); return code; }
	printf("OK regression: input focus, text edit, identity target\n");
	if ((code = test_tree_mutation_in_frame())) { fprintf(stderr, "test_tree_mutation_in_frame: FAIL %d\n", code); return code; }
	printf("OK tree mutation in frame: detach from callback, skip-through\n");
	if ((code = test_fractional_slot_tiling())) { fprintf(stderr, "test_fractional_slot_tiling: FAIL %d\n", code); return code; }
	printf("OK LAY-15: fractional slots tile without gaps, window edge rows clickable\n");
	if ((code = test_evt13_os_press_capture())) { fprintf(stderr, "test_evt13_os_press_capture: FAIL %d\n", code); return code; }
	printf("OK EVT-13: WM-captured point blocks widget press, release_input on HIT_TEST, controls pass\n");

	printf("test_hit_testing: OK\n");
	return 0;
}
