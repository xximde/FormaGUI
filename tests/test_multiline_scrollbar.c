#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Multiline Input: единый стиль scrollbar'а FormaGUI.
 *
 * Первопричина дефекта: nk_style_default копирует style->scrollv в
 * edit.scrollbar ДО применения темы FormaGUI, поэтому вертикальный
 * scrollbar edit рисовался в stock-стиле Nuklear (тёмный track, всегда
 * виден). Механика остаётся за Nuklear (offset в win->edit.scrollbar,
 * wheel, thumb drag, caret auto-scroll) - мостом служит синхронизация
 * стиля в forma_platform_apply_defaults (padding.y = 0 для паритета
 * с собственным renderer'ом FormaGUI, у которого нет along-axis inset).
 *
 * Проверяются: синхронизация стиля, скрытие без переполнения, wheel
 * (в том числе отсутствие двойной прокрутки контейнера), caret
 * auto-scroll. События инъецируются реальным input pipeline (SDL_PushEvent).
 */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define INPUT_W 300.0f
#define INPUT_H 120.0f
#define LINES 60
#define EPS 0.05f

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

static void forma_test_push_wheel(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	SDL_PushEvent(&event);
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

static bool forma_test_color_eq(struct nk_color a, struct nk_color b) {
	return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

/* K1: состояние редактора переживает кадр, но носитель больше не ищется по
 * имени - запись корневого скоупа принадлежит FormaWindow (root_scope) и
 * освобождается вместе с ней. Оракул читает её через владение. */
static float edit_scrollbar_y(FormaWindow *window) {
	struct nk_window *win = window->root_scope.carrier;
	return win ? win->edit.scrollbar.y : 0.0f;
}

/* Отступ не константен: Box центрирует детей по горизонтали, позиция
 * читается из фактических bounds виджета. */
static bool push_widget_center(FormaWidget *widget) {
	FormaRect b;
	if (!forma_widget_get_bounds(widget, &b)) return false;
	forma_test_push_motion((int)(b.x + b.width / 2.0f), (int)(b.y + b.height / 2.0f));
	return true;
}

/* Многострочный текст LINES строк. */
static const char *make_text(void) {
	static char buffer[LINES * 8];
	buffer[0] = '\0';
	for (int i = 0; i < LINES; i++) {
		char line[8];
		snprintf(line, sizeof(line), "l%d\n", i);
		strncat(buffer, line, sizeof(buffer) - strlen(buffer) - 1);
	}
	return buffer;
}

/* ---------- 1. Стиль edit.scrollbar синхронизирован с темой FormaGUI ---------- */

static int test_theme_sync(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml style");
	if (!window) return 1;

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 2; }

	const struct nk_style_scrollbar *edit_sb = &nk->style.edit.scrollbar;
	const struct nk_style_scrollbar *themed = &nk->style.scrollv;

	if (!forma_test_color_eq(edit_sb->normal.data.color, themed->normal.data.color) ||
		!forma_test_color_eq(edit_sb->hover.data.color, themed->hover.data.color) ||
		!forma_test_color_eq(edit_sb->active.data.color, themed->active.data.color) ||
		!forma_test_color_eq(edit_sb->cursor_normal.data.color, themed->cursor_normal.data.color) ||
		!forma_test_color_eq(edit_sb->cursor_hover.data.color, themed->cursor_hover.data.color) ||
		!forma_test_color_eq(edit_sb->cursor_active.data.color, themed->cursor_active.data.color)) {
		forma_window_destroy(window);
		return 3;
	}

	/* Track и cursor в покое прозрачны (hover-reveal тема FormaGUI). */
	if (edit_sb->normal.data.color.a != 0 || edit_sb->cursor_normal.data.color.a != 0) {
		forma_window_destroy(window);
		return 4;
	}
	/* Hover/active - цвета курсора FormaGUI. */
	if (edit_sb->cursor_hover.data.color.a == 0 || edit_sb->cursor_active.data.color.a == 0) {
		forma_window_destroy(window);
		return 5;
	}

	/* along-axis inset = 0: паритет с renderer'ом FormaGUI. */
	if (edit_sb->padding.y != 0.0f) { forma_window_destroy(window); return 6; }
	if (edit_sb->padding.x != themed->padding.x) { forma_window_destroy(window); return 7; }
	if (edit_sb->border != 0.0f || edit_sb->border_cursor != 0.0f) { forma_window_destroy(window); return 8; }
	if (edit_sb->show_buttons) { forma_window_destroy(window); return 9; }
	if (edit_sb->rounding != themed->rounding || edit_sb->rounding_cursor != themed->rounding_cursor) {
		forma_window_destroy(window);
		return 10;
	}
	/* Размер полосы edit совпадает с окном. */
	if (nk->style.edit.scrollbar_size.x != nk->style.window.scrollbar_size.x) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Wheel прокручивает текст, offset в win->edit ---------- */

static int test_wheel_scrolls_edit(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml wheel");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(INPUT_W), .size.height = forma_size_fixed(INPUT_H),
		.multiline = forma_bool(true), .text = forma_string(make_text())
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);

	if (!push_widget_center(input)) { forma_window_destroy(window); return 20; }
	forma_window_render(window);
	if (edit_scrollbar_y(window) != 0.0f) { forma_window_destroy(window); return 5; }

	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	float down = edit_scrollbar_y(window);
	if (down <= 0.0f) {
		fprintf(stderr, "scrollbar.y=%.2f after wheel down\n", down);
		forma_window_destroy(window);
		return 6;
	}

	forma_test_push_wheel(0.0f, 1.0f);
	forma_window_render(window);
	float up = edit_scrollbar_y(window);
	if (up >= down) { forma_window_destroy(window); return 7; }

	/* Много тиков вверх: offset клампится в 0. */
	for (int i = 0; i < 40; i++) {
		forma_test_push_wheel(0.0f, 1.0f);
		forma_window_render(window);
	}
	if (edit_scrollbar_y(window) != 0.0f) { forma_window_destroy(window); return 8; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Wheel над Input не прокручивает контейнер дважды ---------- */

static int test_no_double_wheel(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml double wheel");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(INPUT_W), .size.height = forma_size_fixed(INPUT_H),
		.multiline = forma_bool(true), .text = forma_string(make_text())
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}
	for (int i = 0; i < 30; i++) {
		char label_text[32];
		snprintf(label_text, sizeof(label_text), "row %d", i);
		FormaWidget *label = forma_label_create(window, forma_label_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f), .text = forma_string(label_text)
		));
		if (!label || !forma_widget_add(root, label)) { forma_window_destroy(window); return 3; }
	}

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScrollState *box = forma_box_scroll(root);
	if (!nk || !box) { forma_window_destroy(window); return 4; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 5; }
	forma_window_render(window);
	if (!push_widget_center(input)) { forma_window_destroy(window); return 20; }
	forma_window_render(window);

	/* Wheel над input: текст прокручивается, контейнер - нет. */
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (edit_scrollbar_y(window) <= 0.0f) { forma_window_destroy(window); return 6; }
	if (box->offset.y != 0.0f) { forma_window_destroy(window); return 7; }

	/* Wheel над label ниже input: прокручивается контейнер. */
	forma_test_push_motion(400, 500);
	forma_window_render(window);
	float edit_before = edit_scrollbar_y(window);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (box->offset.y <= 0.0f) { forma_window_destroy(window); return 8; }
	if (edit_scrollbar_y(window) != edit_before) { forma_window_destroy(window); return 9; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Без переполнения полоса скрыта ---------- */

static int test_hidden_without_overflow(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml bar hidden");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(INPUT_W), .size.height = forma_size_fixed(INPUT_H),
		.multiline = forma_bool(true), .text = forma_string("a\nb")
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);
	if (!push_widget_center(input)) { forma_window_destroy(window); return 20; }
	forma_window_render(window);

	for (int i = 0; i < 5; i++) {
		forma_test_push_wheel(0.0f, 1.0f);
		forma_window_render(window);
		if (edit_scrollbar_y(window) != 0.0f) {
			fprintf(stderr, "scrollbar.y=%.2f without overflow\n", edit_scrollbar_y(window));
			forma_window_destroy(window);
			return 5;
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. Caret auto-scroll сохранён ---------- */

static int test_caret_autoscroll(void) {
	FormaWindow *window = forma_test_window("FormaGUI ml caret follow");
	if (!window) return 1;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fixed(INPUT_W), .size.height = forma_size_fixed(INPUT_H),
		.multiline = forma_bool(true)
	));
	if (!root || !input || !forma_window_set_root(window, root) || !forma_widget_add(root, input)) {
		forma_window_destroy(window);
		return 2;
	}

	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 3; }

	forma_window_render(window);
	if (!forma_widget_set_focus(input)) { forma_window_destroy(window); return 4; }
	forma_window_render(window);

	static const char text[] = "row";
	static const char nl[] = "\n";
	for (int i = 0; i < LINES; i++) {
		forma_test_push_text(text);
		forma_window_render(window);
		forma_test_push_text(nl);
		forma_window_render(window);
	}

	/* 60 строк в viewport ~5: caret ушёл вниз, offset последовал. */
	if (edit_scrollbar_y(window) <= 0.0f) {
		fprintf(stderr, "scrollbar.y=%.2f after %d lines\n", edit_scrollbar_y(window), LINES);
		forma_window_destroy(window);
		return 5;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_multiline_scrollbar(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_theme_sync())) { fprintf(stderr, "test_theme_sync: FAIL %d\n", code); return code; }
	if ((code = test_wheel_scrolls_edit())) { fprintf(stderr, "test_wheel_scrolls_edit: FAIL %d\n", code); return code; }
	if ((code = test_no_double_wheel())) { fprintf(stderr, "test_no_double_wheel: FAIL %d\n", code); return code; }
	if ((code = test_hidden_without_overflow())) { fprintf(stderr, "test_hidden_without_overflow: FAIL %d\n", code); return code; }
	if ((code = test_caret_autoscroll())) { fprintf(stderr, "test_caret_autoscroll: FAIL %d\n", code); return code; }
	printf("test_multiline_scrollbar: OK\n");
	return 0;
}
