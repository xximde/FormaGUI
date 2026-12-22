#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * SONUS B2: осцилляция полос прокрутки на viewport-зависимом контенте.
 * Переходная функция forma_scrollbar_leave (bar_v <- content.y, bar_h <-
 * content.x против порогов с вычетом резерва перпендикулярной полосы) не
 * имеет неподвижной точки, когда content сам зависит от резерва.
 * Контрпример: viewport 100×100, thickness 10, Float-child
 * percent(1.05) + pos px(-4.75): при (0,0) content = 100.25 -> обе полосы;
 * при (1,1) content = 89.75 -> обе полосы; 2-цикл навсегда.
 * Регрессия: 12 кадров рендера — флаги полос обязаны стабилизироваться и
 * оставаться постоянными. Второй сценарий: фиксированный контент 95×95
 * (исторически зависимый выбор без цикла) не должен начать осциллировать.
 *
 * Расширенное покрытие (финальная проверка перед коммитом):
 *  - детерминизм: два последовательных прогона одной сцены дают одинаковые
 *    трассы флагов (runtime допускает единственное живое окно);
 *  - resize: жизненный цикл защёлки на двуосном percent-контенте — цикл
 *    (0,0)<->(1,1) живёт при V в (95, 105]; выход вниз снимает фиксацию и
 *    полосы, выход вверх (V>105) даёт неподвижную точку (1,1) с реальным
 *    overflow и инвариантом "полоса <=> scroll_max > 0", возврат в полосу
 *    фиксирует снова;
 *  - удаление контента и возврат overflow: снятие по content_changed,
 *    повторная сходимость; неподвижные точки фиксацию не включают;
 *  - история состояний: ring ограничен 3 кадрами, фиксация и release
 *    сбрасывают его;
 *  - инвалидации: после стабилизации число measure-miss за кадр постоянно
 *    (нет разгоняющегося цикла "резерв -> measure -> резерв").
 */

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

static FormaWindow *forma_test_window_sized(const char *title, int width, int height) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = (float)width, .height = (float)height
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/*
 * Прокручиваемый FloatLayout 100×100 с viewport-зависимым контентом:
 * Box-child percent(1.05) с px-смещением (-4.75, -4.75) — точный
 * контрпример SONUS. FloatLayout учитывает обе position-hints, поэтому
 * content = pos+size по обеим осям. Возвращает scroll-контейнер.
 */
static FormaWidget *forma_test_percent_content(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_percent(1.05f), .size.height = forma_size_percent(1.05f)
	));
	forma_widget_set_position(panel, forma_pos_px(-4.75f), forma_pos_px(-4.75f));
	if (!root || !scroll || !panel) { fprintf(stderr, "percent: widget create failed root=%p scroll=%p panel=%p\n", (void*)root, (void*)scroll, (void*)panel); forma_window_destroy(window); return NULL; }
	if (!forma_window_set_root(window, root)) { fprintf(stderr, "percent: set_root failed\n"); forma_window_destroy(window); return NULL; }
	if (!forma_widget_add(root, scroll) || !forma_widget_add(scroll, panel)) { fprintf(stderr, "percent: add failed\n"); forma_window_destroy(window); return NULL; }
	return scroll;
}

/* Фиксированный контент 95×95 без зависимости от резерва. */
static FormaWidget *forma_test_fixed_content(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *child = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(95.0f), .size.height = forma_size_fixed(95.0f)
	));
	if (!root || !scroll || !child || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroll) || !forma_widget_add(scroll, child)) {
		forma_window_destroy(window);
		return NULL;
	}
	return scroll;
}

static int forma_test_stability(FormaWindow *window, FormaScrollState *scroll_state, bool expect_v, bool expect_h) {
	/* 12 кадров: флаги обязаны стабилизироваться за <=4 кадров (окно
	 * истории покрывает циклы длины 2..4) и далее не меняться. */
	bool v[12], h[12];
	for (int i = 0; i < 12; i++) {
		forma_window_render(window);
		FormaScrollState *state = scroll_state;
		if (!state) return 2;
		v[i] = state->bar_v;
		h[i] = state->bar_h;
		if (getenv("SONUS_DEBUG"))
			fprintf(stderr, "frame %d: v=%d h=%d content=(%.3f, %.3f) viewport=(%.3f, %.3f) unreserved=(%.3f, %.3f)\n",
				i, v[i], h[i], state->content.x, state->content.y,
				state->viewport.x, state->viewport.y,
				state->content_rect.w, state->content_rect.h);
	}
	int settled = -1;
	for (int t = 0; t < 8; t++) {
		bool stable = true;
		for (int i = t + 1; i < 12; i++)
			if (v[i] != v[t] || h[i] != h[t]) { stable = false; break; }
		if (stable) { settled = t; break; }
	}
	if (settled < 0) {
		fprintf(stderr, "bar flags oscillate: ");
		for (int i = 0; i < 12; i++) fprintf(stderr, "%d%d ", v[i] ? 1 : 0, h[i] ? 1 : 0);
		fprintf(stderr, "\n");
		return 3;
	}
	if ((v[settled] != expect_v) || (h[settled] != expect_h)) {
		fprintf(stderr, "settled at frame %d: v=%d h=%d, expected v=%d h=%d\n",
			settled, v[settled], h[settled], expect_v, expect_h);
		return 4;
	}
	return 0;
}

static int test_percent_content_settles(void) {
	FormaWindow *window = forma_test_window("B2 percent oscillation");
	if (!window) return 1;
	FormaWidget *scroll = forma_test_percent_content(window);
	if (!scroll) return 2;
	/* Контрпример сходится к более зарезервированному состоянию (1,1):
	 * контент 89.75 целиком видим; (0,0) скрыл бы 0.25px без прокрутки. */
	int result = forma_test_stability(window, forma_float_scroll(scroll), true, true);
	forma_window_destroy(window);
	return result;
}

static int test_fixed_content_stable(void) {
	FormaWindow *window = forma_test_window("B2 fixed content");
	if (!window) return 1;
	FormaWidget *scroll = forma_test_fixed_content(window);
	if (!scroll) return 2;
	/* Фиксированный 95×95 при viewport 100×100: (0,0) — неподвижная точка.
	 * Осцилляция здесь невозможна и до фикса; регрессия на отсутствие
	 * ложных полос/дребезга от новой политики. */
	int result = forma_test_stability(window, forma_box_scroll(scroll), false, false);
	forma_window_destroy(window);
	return result;
}

/* ---------- расширенное покрытие: детерминизм, resize, контент,
 * история, инвалидации ---------- */

static bool forma_test_near(float a, float b) {
	float diff = a - b;
	if (diff < 0.0f) diff = -diff;
	return diff < 0.01f;
}

/* Сходимость с инвариантом "полоса <=> scroll_max > 0" (семантика
 * forma_test_converge из test_scroll_geometry). Применима только к сценам
 * с реальным overflow в установившемся режиме; percent-контрпример сойдётся
 * к документированному dead-bar состоянию (scroll_max = 0 при полосах). */
static bool forma_test_converge_invariant(FormaWindow *window, FormaScrollState *state, int max_frames) {
	bool last_v = state->bar_v, last_h = state->bar_h;
	float last_max_x = state->scroll_max.x, last_max_y = state->scroll_max.y;
	for (int i = 0; i < max_frames; i++) {
		forma_window_render(window);
		bool settled = state->bar_v == last_v && state->bar_h == last_h &&
			forma_test_near(state->scroll_max.x, last_max_x) &&
			forma_test_near(state->scroll_max.y, last_max_y);
		bool invariant = state->bar_v == (state->scroll_max.y > 0.0f) &&
			state->bar_h == (state->scroll_max.x > 0.0f);
		if (settled && invariant) return true;
		last_v = state->bar_v;
		last_h = state->bar_h;
		last_max_x = state->scroll_max.x;
		last_max_y = state->scroll_max.y;
	}
	return false;
}

static bool forma_test_set_window_size(FormaWindow *window, int width, int height) {
	int count = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	/* SDL выделяет массив на каждый вызов, в том числе при count != 1. */
	SDL_Window *sdl_win = (count == 1) ? windows[0] : NULL;
	SDL_free(windows);
	if (!sdl_win) return false;
	SDL_SetWindowSize(sdl_win, width, height);
	return true;
}

/*
 * Детерминизм: два последовательных прогона одной сцены (runtime допускает
 * единственное живое окно) с одинаковой последовательностью кадров обязаны
 * дать одинаковые трассы флагов и content — переходная функция + защёлка
 * не читают ничего, кроме (content, viewport, история).
 */
static int test_percent_deterministic(void) {
	bool v_a[12], h_a[12], v_b[12], h_b[12];
	float content_a[12], content_b[12];

	FormaWindow *a = forma_test_window("B2 determinism A");
	if (!a) return 1;
	FormaWidget *scroll_a = forma_test_percent_content(a);
	if (!scroll_a) { forma_window_destroy(a); return 2; }
	FormaScrollState *sa = forma_float_scroll(scroll_a);
	if (!sa) { forma_window_destroy(a); return 3; }
	for (int i = 0; i < 12; i++) {
		forma_window_render(a);
		v_a[i] = sa->bar_v;
		h_a[i] = sa->bar_h;
		content_a[i] = sa->content.y;
	}
	forma_window_destroy(a);

	FormaWindow *b = forma_test_window("B2 determinism B");
	if (!b) return 1;
	FormaWidget *scroll_b = forma_test_percent_content(b);
	if (!scroll_b) { forma_window_destroy(b); return 2; }
	FormaScrollState *sb = forma_float_scroll(scroll_b);
	if (!sb) { forma_window_destroy(b); return 3; }
	for (int i = 0; i < 12; i++) {
		forma_window_render(b);
		v_b[i] = sb->bar_v;
		h_b[i] = sb->bar_h;
		content_b[i] = sb->content.y;
	}
	forma_window_destroy(b);

	for (int i = 0; i < 12; i++) {
		if (v_a[i] != v_b[i] || h_a[i] != h_b[i] ||
			!forma_test_near(content_a[i], content_b[i])) {
			fprintf(stderr, "nondeterministic at frame %d: A v=%d h=%d content=%.3f, B v=%d h=%d content=%.3f\n",
				i, v_a[i], h_a[i], content_a[i], v_b[i], h_b[i], content_b[i]);
			return 4;
		}
	}
	return 0;
}

/*
 * Resize-жизненный цикл защёлки на двуосном percent-контенте
 * (percent(1.05) по обеим осям, pos px(-4.75, -4.75), квадратное окно).
 * Полоса цикла: при (0,0) overflow требует 0.05*V > 4.75 => V > 95; при
 * (1,1) свежий флаг выключается при 1.05*(V-10) - 4.75 <= V-10 => V <= 105
 * (порог сравнивается с viewport минус резерв ПРИМЕНЁННОЙ перпендикулярной
 * полосы). Итого цикл (0,0) <-> (1,1) живёт при V в (95, 105]: ниже
 * overflow нет вовсе, выше (1,1) — неподвижная точка с реальным overflow.
 * Шаги: 100 (цикл -> защёлка (1,1), dead-bar scroll_max=0) ->
 * 90 (release по viewport, полосы исчезают) -> 120 (неподвижная точка,
 * реальный overflow 0.75, защёлка НЕ включается) -> 100 (возврат в полосу,
 * повторная фиксация).
 */
static int test_resize_latch_lifecycle(void) {
	FormaWindow *window = forma_test_window_sized("B2 resize latch", 100, 100);
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_percent(1.05f), .size.height = forma_size_percent(1.05f)
	));
	if (!root || !scroll || !panel || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroll) || !forma_widget_add(scroll, panel)) {
		forma_window_destroy(window);
		return 2;
	}
	forma_widget_set_position(panel, forma_pos_px(-4.75f), forma_pos_px(-4.75f));
	FormaScrollState *state = forma_float_scroll(scroll);
	if (!state) { forma_window_destroy(window); return 3; }

	/* Шаг 1: V=100, цикл-полоса -> защёлка (1,1), dead-bar residual. */
	if (forma_test_stability(window, state, true, true) != 0) { forma_window_destroy(window); return 4; }
	if (!state->bar_latch_active || !state->bar_latch_v || !state->bar_latch_h ||
		!state->bar_latch_content_valid || state->bar_history_len != 0 ||
		!forma_test_near(state->scroll_max.y, 0.0f) ||
		!forma_test_near(state->scroll_max.x, 0.0f)) {
		fprintf(stderr, "step1: latch_active=%d v=%d h=%d valid=%d hist=%u max=(%.3f, %.3f)\n",
			state->bar_latch_active, state->bar_latch_v, state->bar_latch_h,
			state->bar_latch_content_valid, (unsigned)state->bar_history_len,
			state->scroll_max.x, state->scroll_max.y);
		forma_window_destroy(window);
		return 5;
	}

	/* Шаг 2: V=90 <= 95 — overflow исчезает целиком: release по смене
	 * viewport, полосы уходят, защёлка выключена, история снова заполняет
	 * ring (ограничение 3 кадра). */
	if (!forma_test_set_window_size(window, 90, 90)) { forma_window_destroy(window); return 6; }
	for (int i = 0; i < 6; i++) {
		forma_window_render(window);
		if (state->bar_v || state->bar_h) { forma_window_destroy(window); return 7; }
	}
	if (state->bar_latch_active || !forma_test_near(state->scroll_max.y, 0.0f) ||
		state->bar_history_len > 3) { forma_window_destroy(window); return 8; }

	/* Шаг 3: V=120 > 105 — (1,1) неподвижная точка с реальным overflow:
	 * scroll_max = 1.05*110 - 4.75 - 110 = 0.75. Защёлка НЕ включается
	 * (цикла нет), инвариант "полоса <=> scroll_max > 0" держится. */
	if (!forma_test_set_window_size(window, 120, 120)) { forma_window_destroy(window); return 9; }
	if (!forma_test_converge_invariant(window, state, 8)) { forma_window_destroy(window); return 10; }
	if (!state->bar_v || !state->bar_h || state->bar_latch_active ||
		!forma_test_near(state->scroll_max.y, 0.75f) ||
		!forma_test_near(state->scroll_max.x, 0.75f) ||
		state->bar_history_len > 3) { forma_window_destroy(window); return 11; }

	/* Шаг 4: V=100 — возврат в цикл-полосу: release по смене viewport и
	 * повторная фиксация (1,1) с dead-bar residual. */
	if (!forma_test_set_window_size(window, 100, 100)) { forma_window_destroy(window); return 12; }
	if (forma_test_stability(window, state, true, true) != 0) { forma_window_destroy(window); return 13; }
	if (!state->bar_latch_active || !state->bar_latch_v || !state->bar_latch_h ||
		!forma_test_near(state->scroll_max.y, 0.0f) ||
		!forma_test_near(state->scroll_max.x, 0.0f)) {
		forma_window_destroy(window);
		return 14;
	}

	forma_window_destroy(window);
	return 0;
}

/*
 * Удаление контента и возврат overflow при неизменном viewport: release по
 * content_changed. Неподвижные точки (фиксированный контент 150×150) не
 * включают фиксацию вовсе — latch включается только на циклах.
 */
static int test_content_removal_reappearance(void) {
	FormaWindow *window = forma_test_window("B2 content removal");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *child = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(150.0f)
	));
	if (!root || !scroll || !child || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroll) || !forma_widget_add(scroll, child)) {
		forma_window_destroy(window);
		return 2;
	}
	FormaScrollState *state = forma_box_scroll(scroll);
	if (!state) { forma_window_destroy(window); return 3; }

	if (!forma_test_converge_invariant(window, state, 8)) { forma_window_destroy(window); return 4; }
	/* Под (1,1) viewport = 100 - 10 = 90 по обеим осям: scroll_max = 60. */
	if (!state->bar_v || !state->bar_h || !forma_test_near(state->scroll_max.y, 60.0f) ||
		!forma_test_near(state->scroll_max.x, 60.0f) || state->bar_latch_active) {
		fprintf(stderr, "grow: v=%d h=%d max=(%.3f, %.3f) latch=%d\n",
			state->bar_v, state->bar_h, state->scroll_max.x, state->scroll_max.y, state->bar_latch_active);
		forma_window_destroy(window);
		return 5;
	}

	/* Удаление контента: 150 -> 80 при том же viewport. Latch не активен,
	 * release идёт по свежей переходной функции; ring остаётся ограничен. */
	FormaBoxConfig shrink = {0};
	shrink.size.width = forma_size_fixed(80.0f);
	shrink.size.height = forma_size_fixed(80.0f);
	if (!forma_box_set(child, &shrink)) { forma_window_destroy(window); return 6; }
	for (int i = 0; i < 6; i++) {
		forma_window_render(window);
		if (state->bar_v || state->bar_h) { forma_window_destroy(window); return 7; }
	}
	if (state->bar_latch_active || !forma_test_near(state->scroll_max.y, 0.0f) ||
		state->bar_history_len > 3) { forma_window_destroy(window); return 8; }

	/* Возврат overflow: 80 -> 150, полосы возвращаются и сходятся. */
	FormaBoxConfig grow = {0};
	grow.size.width = forma_size_fixed(150.0f);
	grow.size.height = forma_size_fixed(150.0f);
	if (!forma_box_set(child, &grow)) { forma_window_destroy(window); return 9; }
	if (!forma_test_converge_invariant(window, state, 8)) { forma_window_destroy(window); return 10; }
	if (!state->bar_v || !state->bar_h || !forma_test_near(state->scroll_max.y, 60.0f)) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_destroy(window);
	return 0;
}

/*
 * Инвалидации: после стабилизации measure-кэш за кадр даёт постоянное число
 * miss. WRAP-метка (AUTO-высота) измеряется layout-проходом каждый кадр,
 * поэтому стабильная сигнатура — константный ненулевой miss за кадр;
 * растущие/переменные miss означали бы цикл "резерв -> measure -> резерв"
 * в layout-инвалидациях. Сцена без AUTO-виджетов давала бы легитимный 0
 * (OPT-02: статичное дерево не выполняет ни одного measure).
 */
static int test_measure_cache_stability(void) {
	FormaWindow *window = forma_test_window("B2 measure stability");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroll = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(100.0f),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.size.width = forma_size_percent(1.05f), .size.height = forma_size_percent(1.05f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("measure probe"), .size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding_xy(0.0f, 0.0f)));
	if (!root || !scroll || !panel || !label || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroll) || !forma_widget_add(scroll, panel) ||
		!forma_widget_add(panel, label)) { forma_window_destroy(window); return 2; }
	forma_widget_set_position(panel, forma_pos_px(-4.75f), forma_pos_px(-4.75f));
	FormaScrollState *state = forma_float_scroll(scroll);
	if (!state) { forma_window_destroy(window); return 3; }
	for (int i = 0; i < 12; i++) forma_window_render(window);

	/* Persistent-семантика measure cache (MC5): установившийся кадр без
	 * мутаций обслуживается кэшем — промахи только от редких коллизий
	 * 2-way таблицы, не от пересборки за кадр. Живость канала инвалидации
	 * проверяется прямо: touch AUTO-метки обязан вызвать её re-measure в
	 * следующем кадре. */
	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	for (int i = 0; i < 5; i++) {
		forma_window_render(window);
		if (forma_measure_cache_stats.misses > 4) {
			fprintf(stderr, "measure misses not cached steady: frame %d misses=%zu\n",
				i, forma_measure_cache_stats.misses);
			forma_window_destroy(window);
			return 4;
		}
	}
	forma_widget_measure_cache_touch(label);
	forma_measure_cache_stats.misses = 0;
	forma_window_render(window);
	if (forma_measure_cache_stats.misses == 0) {
		fprintf(stderr, "measure misses zero after touch: инвалидация не дошла до re-measure\n");
		forma_window_destroy(window);
		return 5;
	}
	if (!state->bar_latch_active || !forma_test_near(state->scroll_max.x, 0.0f) ||
		!forma_test_near(state->scroll_max.y, 0.0f)) {
		fprintf(stderr, "stability final: latch=%d v=%d h=%d max=(%.3f, %.3f) content=(%.3f, %.3f)\n",
			state->bar_latch_active, state->bar_v, state->bar_h,
			state->scroll_max.x, state->scroll_max.y, state->content.x, state->content.y);
		forma_window_destroy(window);
		return 6;
	}
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_sonus_b2_scrollbar_latch(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int result;

	if ((result = test_percent_content_settles()) != 0) {
		fprintf(stderr, "FAIL test_percent_content_settles (%d)\n", result);
		failures++;
	}
	if ((result = test_fixed_content_stable()) != 0) {
		fprintf(stderr, "FAIL test_fixed_content_stable (%d)\n", result);
		failures++;
	}
	if ((result = test_percent_deterministic()) != 0) {
		fprintf(stderr, "FAIL test_percent_deterministic (%d)\n", result);
		failures++;
	}
	if ((result = test_resize_latch_lifecycle()) != 0) {
		fprintf(stderr, "FAIL test_resize_latch_lifecycle (%d)\n", result);
		failures++;
	}
	if ((result = test_content_removal_reappearance()) != 0) {
		fprintf(stderr, "FAIL test_content_removal_reappearance (%d)\n", result);
		failures++;
	}
	if ((result = test_measure_cache_stability()) != 0) {
		fprintf(stderr, "FAIL test_measure_cache_stability (%d)\n", result);
		failures++;
	}

	if (failures == 0) printf("test_sonus_b2_scrollbar_latch: PASS\n");
	return failures == 0 ? 0 : 1;
}
