#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Тесты универсальной системы имён виджетов.
 *
 * Покрываются сценарии спецификации:
 *  - формат ^[a-z0-9_]+$ (valid/invalid, NULL, пустая строка, Unicode);
 *  - create с именем и без, дубликат и невалидное имя на create;
 *  - forma_widget_set_name: смена, отказ (формат/дубликат), no-op при
 *    совпадении, NULL = очистка;
 *  - forma_widget_get_name (не владеющий указатель) и round-trip
 *    через X_get/X_set;
 *  - forma_window_find_widget: попадание, промах, граничные аргументы;
 *  - detach/attach не трогают имя и индекс;
 *  - отложенное удаление из on_click очищает индекс;
 *  - destroy/delete очищают индекс;
 *  - два окна независимы;
 *  - set без имени не меняет имя; отказ set не применяет остальные поля;
 *  - уникальность между типами виджетов; rename обновляет индекс.
 */

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(.title = forma_string(title), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *forma_test_root(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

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

static int test_name_valid_format(void) {
	static const char *const valid[] = {"a", "z", "0", "_", "abc", "a_b", "a0", "_0", "abc_123_xyz", "____", "9_"};
	for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
		if (!forma_widget_name_valid(valid[i])) {
			fprintf(stderr, "name_valid: '%s' должен быть допустим\n", valid[i]);
			return 11;
		}
	}

	/* "\xd0\xb0" — кириллическая 'а' в UTF-8, вне [a-z0-9_]. */
	static const char *const invalid[] = {"", "A", "Abc", "ABC", "a-b", "a b", " a", "a ", "a.b", "\xd0\xb0", "a\t", "a\n", "a!", "aB_1", "\xc3\xa4x"};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
		if (forma_widget_name_valid(invalid[i])) {
			fprintf(stderr, "name_valid: '%s' должен быть отклонён\n", invalid[i]);
			return 12;
		}
	}

	if (forma_widget_name_valid(NULL)) {
		fprintf(stderr, "name_valid: NULL должен быть отклонён\n");
		return 13;
	}
	return 0;
}

static int test_create_named_and_unnamed(void) {
	FormaWindow *window = forma_test_window("names create");
	if (!window) return 20;
	FormaWidget *root = forma_test_root(window);
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 21;
	}

	FormaWidget *named = forma_button_create(window, forma_button_config(.text = forma_string("OK"), .name = forma_string("btn_ok")));
	FormaWidget *unnamed = forma_button_create(window, forma_button_config(.text = forma_string("N")));
	if (!named || !unnamed) {
		forma_window_destroy(window);
		return 22;
	}
	if (strcmp(forma_widget_get_name(named), "btn_ok") != 0 || forma_widget_get_name(unnamed) != NULL) {
		fprintf(stderr, "create: get_name вернул не то (named='%s', unnamed=%p)\n",
			forma_widget_get_name(named) ? forma_widget_get_name(named) : "(null)", (void *)forma_widget_get_name(unnamed));
		forma_window_destroy(window);
		return 23;
	}
	if (forma_window_find_widget(window, "btn_ok") != named || forma_window_find_widget(window, "btn_none") != NULL) {
		fprintf(stderr, "create: find_widget не находит созданное по имени\n");
		forma_window_destroy(window);
		return 24;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_create_duplicate_and_invalid(void) {
	FormaWindow *window = forma_test_window("names create errors");
	if (!window) return 30;
	FormaWidget *root = forma_test_root(window);
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 31;
	}

	FormaWidget *first = forma_label_create(window, forma_label_config(.text = forma_string("A"), .name = forma_string("dup")));
	if (!first) {
		forma_window_destroy(window);
		return 32;
	}
	FormaWidget *second = forma_label_create(window, forma_label_config(.text = forma_string("B"), .name = forma_string("dup")));
	if (second) {
		fprintf(stderr, "create: дубликат имени должен возвращать NULL\n");
		forma_window_destroy(window);
		return 33;
	}
	FormaWidget *bad = forma_label_create(window, forma_label_config(.text = forma_string("C"), .name = forma_string("BAD")));
	if (bad) {
		fprintf(stderr, "create: невалидное имя должно возвращать NULL\n");
		forma_window_destroy(window);
		return 34;
	}
	/* Отказавшиеся конструкторы не должны повреждать индекс. */
	if (strcmp(forma_widget_get_name(first), "dup") != 0 || forma_window_find_widget(window, "dup") != first) {
		fprintf(stderr, "create: первый named-виджет повреждён после отказов\n");
		forma_window_destroy(window);
		return 35;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_set_name_flow(void) {
	FormaWindow *window = forma_test_window("names set flow");
	if (!window) return 40;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *w = forma_label_create(window, forma_label_config(.text = forma_string("L")));
	if (!root || !w || !forma_window_set_root(window, root) || !forma_widget_add(root, w)) {
		forma_window_destroy(window);
		return 41;
	}

	if (forma_widget_set_name(NULL, "x") || forma_widget_set_name(NULL, NULL)) {
		fprintf(stderr, "set_name: NULL-виджет должен отклоняться\n");
		forma_window_destroy(window);
		return 42;
	}
	if (!forma_widget_set_name(w, "alpha") || strcmp(forma_widget_get_name(w), "alpha") != 0) {
		fprintf(stderr, "set_name: первичная установка не удалась\n");
		forma_window_destroy(window);
		return 43;
	}
	/* Совпадающее имя — no-op с сохранением буфера. */
	const char *buffer = forma_widget_get_name(w);
	if (!forma_widget_set_name(w, "alpha") || forma_widget_get_name(w) != buffer) {
		fprintf(stderr, "set_name: no-op должен сохранять буфер\n");
		forma_window_destroy(window);
		return 44;
	}
	if (forma_widget_set_name(w, "no-good") || strcmp(forma_widget_get_name(w), "alpha") != 0) {
		fprintf(stderr, "set_name: невалидное имя должно отклоняться без изменений\n");
		forma_window_destroy(window);
		return 45;
	}
	if (!forma_widget_set_name(w, "beta") ||
		forma_window_find_widget(window, "alpha") != NULL ||
		forma_window_find_widget(window, "beta") != w) {
		fprintf(stderr, "set_name: переименование не обновило индекс\n");
		forma_window_destroy(window);
		return 46;
	}
	if (!forma_widget_set_name(w, NULL) || forma_widget_get_name(w) != NULL || forma_window_find_widget(window, "beta") != NULL) {
		fprintf(stderr, "set_name: NULL должен очищать имя и индекс\n");
		forma_window_destroy(window);
		return 47;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_set_name_duplicate(void) {
	FormaWindow *window = forma_test_window("names set duplicate");
	if (!window) return 50;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *a = forma_label_create(window, forma_label_config(.text = forma_string("A"), .name = forma_string("one")));
	FormaWidget *b = forma_label_create(window, forma_label_config(.text = forma_string("B")));
	if (!root || !a || !b || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, a) || !forma_widget_add(root, b)) {
		forma_window_destroy(window);
		return 51;
	}

	if (forma_widget_set_name(b, "one") || forma_widget_get_name(b) != NULL) {
		fprintf(stderr, "set_name: дубликат существующего имени должен отклоняться\n");
		forma_window_destroy(window);
		return 52;
	}
	if (!forma_widget_set_name(b, "two")) {
		fprintf(stderr, "set_name: валидная установка не удалась\n");
		forma_window_destroy(window);
		return 53;
	}
	if (forma_widget_set_name(a, "two") || strcmp(forma_widget_get_name(a), "one") != 0) {
		fprintf(stderr, "set_name: занятое имя должно отклоняться без изменений\n");
		forma_window_destroy(window);
		return 54;
	}
	if (forma_window_find_widget(window, "one") != a || forma_window_find_widget(window, "two") != b) {
		fprintf(stderr, "set_name: индекс разошёлся с владельцами имён\n");
		forma_window_destroy(window);
		return 55;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_get_round_trip(void) {
	FormaWindow *window = forma_test_window("names get round trip");
	if (!window) return 60;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *b = forma_button_create(window, forma_button_config(
		.text = forma_string("T"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f), .name = forma_string("btn")));
	FormaWidget *u = forma_button_create(window, forma_button_config(.text = forma_string("U")));
	if (!root || !b || !u || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, b) || !forma_widget_add(root, u)) {
		forma_window_destroy(window);
		return 61;
	}

	FormaButtonConfig cfg;
	if (!forma_button_get(b, &cfg) || !cfg.name.value || strcmp(cfg.name.value, "btn") != 0) {
		fprintf(stderr, "button_get: .name не вернулся\n");
		forma_window_destroy(window);
		return 62;
	}
	const char *buffer = cfg.name.value;
	if (!forma_button_set(b, &cfg)) {
		fprintf(stderr, "button_set: конфигурация от get не применилась\n");
		forma_window_destroy(window);
		return 63;
	}
	if (forma_widget_get_name(b) != buffer) {
		fprintf(stderr, "button_set: no-op смена имени пересоздала буфер\n");
		forma_window_destroy(window);
		return 64;
	}
	FormaButtonConfig unnamed_cfg;
	if (!forma_button_get(u, &unnamed_cfg) || unnamed_cfg.name.value != NULL) {
		fprintf(stderr, "button_get: безымянный виджет должен возвращать NULL\n");
		forma_window_destroy(window);
		return 65;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_find_widget_basics(void) {
	FormaWindow *window = forma_test_window("names find");
	if (!window) return 70;
	FormaWidget *root = forma_test_root(window);
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 71;
	}

	/* Индекс ещё не создан: все промахи обязаны быть аллокация-free. */
	if (forma_window_find_widget(window, "x") != NULL ||
		forma_window_find_widget(NULL, "x") != NULL ||
		forma_window_find_widget(window, NULL) != NULL ||
		forma_window_find_widget(window, "") != NULL) {
		fprintf(stderr, "find_widget: граничные аргументы должны возвращать NULL\n");
		forma_window_destroy(window);
		return 72;
	}

	FormaWidget *hit = forma_label_create(window, forma_label_config(.text = forma_string("H"), .name = forma_string("hit")));
	if (!hit || !forma_widget_add(root, hit)) {
		forma_window_destroy(window);
		return 73;
	}
	if (forma_window_find_widget(window, "hit") != hit || forma_window_find_widget(window, "nope") != NULL) {
		fprintf(stderr, "find_widget: неверный результат поиска\n");
		forma_window_destroy(window);
		return 74;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_name_survives_detach_attach(void) {
	FormaWindow *window = forma_test_window("names detach");
	if (!window) return 80;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *child = forma_label_create(window, forma_label_config(.text = forma_string("D"), .name = forma_string("det")));
	if (!root || !child || !forma_window_set_root(window, root) || !forma_widget_add(root, child)) {
		forma_window_destroy(window);
		return 81;
	}
	forma_window_render(window);

	if (!forma_widget_detach(child)) {
		fprintf(stderr, "detach: не удался\n");
		forma_window_destroy(window);
		return 82;
	}
	/* Отсоединённый виджет жив: имя и запись индекса сохраняются. */
	if (strcmp(forma_widget_get_name(child), "det") != 0 || forma_window_find_widget(window, "det") != child) {
		fprintf(stderr, "detach: имя/индекс потеряны при отсоединении\n");
		forma_window_destroy(window);
		return 83;
	}
	forma_window_render(window);

	if (!forma_widget_attach(child) ||
		strcmp(forma_widget_get_name(child), "det") != 0 ||
		forma_window_find_widget(window, "det") != child) {
		fprintf(stderr, "attach: имя/индекс потеряны при повторном присоединении\n");
		forma_window_destroy(window);
		return 84;
	}
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

/* Активация forma_button требует is_mouse_pressed (down && clicked) в момент
 * traversal, поэтому press и release разводятся по кадрам — как в
 * test_scroll_routing.c. */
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

static int g_victim_clicks;

static void on_victim_click(FormaWidget *widget, void *userdata) {
	(void)userdata;
	g_victim_clicks++;
	/* Удаление внутри traversal — откладывается до конца кадра. */
	forma_widget_delete(widget);
}

static int test_deferred_delete_clears_index(void) {
	FormaWindow *window = forma_test_window("names deferred delete");
	if (!window) return 90;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *survivor = forma_label_create(window, forma_label_config(.text = forma_string("S"), .name = forma_string("survivor")));
	FormaWidget *victim = forma_button_create(window, forma_button_config(
		.text = forma_string("V"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
		.name = forma_string("victim"), .on_click = on_victim_click));
	if (!root || !survivor || !victim || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, survivor) || !forma_widget_add(root, victim)) {
		forma_window_destroy(window);
		return 91;
	}
	forma_window_render(window);
	if (forma_window_find_widget(window, "victim") != victim) {
		fprintf(stderr, "deferred: базовый кадр не нашёл victim\n");
		forma_window_destroy(window);
		return 92;
	}

	/* DOWN в кадре с traversal (is_mouse_pressed -> on_click), UP в следующем. */
	forma_test_push_motion(400, 30);
	forma_test_push_button_down(400, 30);
	forma_window_render(window);
	forma_test_push_button_up(400, 30);
	if (g_victim_clicks != 1) {
		fprintf(stderr, "deferred: on_click не сработал (%d)\n", g_victim_clicks);
		for (size_t i = 0; i < window->hit_region_count; ++i) {
			const FormaPlatformHitRegion *r = &window->hit_regions[i];
			fprintf(stderr, "  region %zu: (%.1f, %.1f) %.1fx%.1f\n", i, r->x, r->y, r->width, r->height);
		}
		forma_window_destroy(window);
		return 93;
	}
	/* После кадра отложенное удаление выполнилось: имя убрано из индекса. */
	if (forma_window_find_widget(window, "victim") != NULL) {
		fprintf(stderr, "deferred: имя удалённого виджета осталось в индексе\n");
		forma_window_destroy(window);
		return 94;
	}
	if (forma_window_find_widget(window, "survivor") != survivor) {
		fprintf(stderr, "deferred: индекс повреждён после отложенного удаления\n");
		forma_window_destroy(window);
		return 95;
	}

	forma_window_render(window);
	if (g_victim_clicks != 1 || forma_window_find_widget(window, "victim") != NULL) {
		fprintf(stderr, "deferred: состояние всплыло в следующем кадре\n");
		forma_window_destroy(window);
		return 96;
	}
	forma_window_destroy(window);
	return 0;
}

/*
 * Runtime одноместный (forma_runtime_start), поэтому два окна существуют
 * только последовательно. Проверяем главное: индекс имён принадлежит Window,
 * не является глобальным и не переживает destroy окна — то же самое имя
 * свободно создаётся в следующем окне.
 */
static int test_two_windows(void) {
	FormaWindow *w1 = forma_test_window("names windows 1");
	if (!w1) return 100;
	FormaWidget *root1 = forma_test_root(w1);
	FormaWidget *l1 = forma_label_create(w1, forma_label_config(.text = forma_string("1"), .name = forma_string("shared")));
	if (!root1 || !l1 || !forma_window_set_root(w1, root1) ||
		forma_window_find_widget(w1, "shared") != l1) {
		forma_window_destroy(w1);
		return 101;
	}
	forma_window_destroy(w1);

	FormaWindow *w2 = forma_test_window("names windows 2");
	if (!w2) return 102;
	FormaWidget *root2 = forma_test_root(w2);
	FormaWidget *l2 = forma_label_create(w2, forma_label_config(.text = forma_string("2"), .name = forma_string("shared")));
	if (!root2 || !l2 || !forma_window_set_root(w2, root2)) {
		forma_window_destroy(w2);
		return 103;
	}
	if (forma_window_find_widget(w2, "shared") != l2) {
		fprintf(stderr, "two windows: индекс нового окна не видит 'shared' (протёк из старого?)\n");
		forma_window_destroy(w2);
		return 104;
	}
	forma_window_destroy(w2);
	return 0;
}

static int test_set_no_partial_application(void) {
	FormaWindow *window = forma_test_window("names set atomic");
	if (!window) return 110;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *inp = forma_input_create(window, forma_input_config(.text = forma_string("before"), .name = forma_string("inp")));
	FormaWidget *other = forma_label_create(window, forma_label_config(.text = forma_string("O"), .name = forma_string("other")));
	if (!root || !inp || !other || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, inp) || !forma_widget_add(root, other)) {
		forma_window_destroy(window);
		return 111;
	}

	if (forma_input_set(inp, forma_input_config(.text = forma_string("after"), .name = forma_string("BAD!")))) {
		fprintf(stderr, "set: невалидное имя должно отклонять весь set\n");
		forma_window_destroy(window);
		return 112;
	}
	FormaInputConfig snap;
	if (!forma_input_get(inp, &snap) || strcmp(snap.text.value, "before") != 0) {
		fprintf(stderr, "set: отказ по имени применил текст (частичное применение)\n");
		forma_window_destroy(window);
		return 113;
	}
	if (forma_input_set(inp, forma_input_config(.text = forma_string("after"), .name = forma_string("other")))) {
		fprintf(stderr, "set: дубликат имени должен отклонять весь set\n");
		forma_window_destroy(window);
		return 114;
	}
	if (!forma_input_get(inp, &snap) || strcmp(snap.text.value, "before") != 0 ||
		!snap.name.value || strcmp(snap.name.value, "inp") != 0) {
		fprintf(stderr, "set: отказ по дубликату исказил состояние\n");
		forma_window_destroy(window);
		return 115;
	}
	if (!forma_input_set(inp, forma_input_config(.text = forma_string("after"), .name = forma_string("renamed")))) {
		fprintf(stderr, "set: валидная пара text+name не применилась\n");
		forma_window_destroy(window);
		return 116;
	}
	if (!forma_input_get(inp, &snap) || strcmp(snap.text.value, "after") != 0 ||
		!snap.name.value || strcmp(snap.name.value, "renamed") != 0) {
		fprintf(stderr, "set: валидный set применился не полностью\n");
		forma_window_destroy(window);
		return 117;
	}
	if (forma_window_find_widget(window, "inp") != NULL || forma_window_find_widget(window, "renamed") != inp) {
		fprintf(stderr, "set: rename в составе set не обновил индекс\n");
		forma_window_destroy(window);
		return 118;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_unset_name_no_change(void) {
	FormaWindow *window = forma_test_window("names unset no change");
	if (!window) return 120;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *l = forma_label_create(window, forma_label_config(.text = forma_string("a"), .name = forma_string("keep")));
	if (!root || !l || !forma_window_set_root(window, root) || !forma_widget_add(root, l)) {
		forma_window_destroy(window);
		return 121;
	}

	if (!forma_label_set(l, forma_label_config(.text = forma_string("b"))) || strcmp(forma_widget_get_name(l), "keep") != 0) {
		fprintf(stderr, "set: unset name сбросил имя\n");
		forma_window_destroy(window);
		return 122;
	}
	if (!forma_label_set(l, forma_label_config(.text = forma_string("c"), .name = forma_string(NULL))) || strcmp(forma_widget_get_name(l), "keep") != 0) {
		fprintf(stderr, "set: явный NULL в name сбросил имя\n");
		forma_window_destroy(window);
		return 123;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_destroy_clears_index(void) {
	FormaWindow *window = forma_test_window("names destroy");
	if (!window) return 130;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *out = forma_label_create(window, forma_label_config(.text = forma_string("1"), .name = forma_string("gone1")));
	FormaWidget *in = forma_label_create(window, forma_label_config(.text = forma_string("2"), .name = forma_string("gone2")));
	if (!root || !out || !in || !forma_window_set_root(window, root) || !forma_widget_add(root, in)) {
		forma_window_destroy(window);
		return 131;
	}

	/* Виджет вне дерева уничтожается немедленно. */
	if (!forma_widget_destroy(out)) {
		fprintf(stderr, "destroy: вне дерева должен уничтожаться\n");
		forma_window_destroy(window);
		return 132;
	}
	/* Виджет в дереве удаляется через forma_widget_delete. */
	if (!forma_widget_delete(in)) {
		fprintf(stderr, "delete: в дереве должен удаляться\n");
		forma_window_destroy(window);
		return 133;
	}
	if (forma_window_find_widget(window, "gone1") != NULL || forma_window_find_widget(window, "gone2") != NULL) {
		fprintf(stderr, "destroy/delete: имена остались в индексе\n");
		forma_window_destroy(window);
		return 134;
	}
	forma_window_render(window);
	if (forma_window_find_widget(window, "gone1") != NULL || forma_window_find_widget(window, "gone2") != NULL) {
		fprintf(stderr, "destroy/delete: имена всплыли после рендера\n");
		forma_window_destroy(window);
		return 135;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_spinner_separator_image(void) {
	FormaWindow *window = forma_test_window("names late widgets");
	if (!window) return 140;
	FormaWidget *root = forma_test_root(window);
	static const char *const items[] = {"A", "B"};
	FormaWidget *sp = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2), .selected = forma_spinner_selection(0), .name = forma_string("sp")));
	FormaWidget *sep = forma_separator_create(window, forma_separator_config(.name = forma_string("sep1")));
	FormaWidget *img = forma_image_create(window, forma_image_config(.name = forma_string("img1")));
	if (!root || !sp || !sep || !img || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, sp) || !forma_widget_add(root, sep) || !forma_widget_add(root, img)) {
		forma_window_destroy(window);
		return 141;
	}
	if (forma_window_find_widget(window, "sp") != sp ||
		forma_window_find_widget(window, "sep1") != sep ||
		forma_window_find_widget(window, "img1") != img) {
		fprintf(stderr, "late widgets: find не находит spinner/separator/image\n");
		forma_window_destroy(window);
		return 142;
	}

	FormaSpinnerConfig sc;
	if (!forma_spinner_get(sp, &sc) || !sc.name.value || strcmp(sc.name.value, "sp") != 0) {
		fprintf(stderr, "spinner_get: .name не вернулся\n");
		forma_window_destroy(window);
		return 143;
	}
	FormaSeparatorConfig sec;
	if (!forma_separator_get(sep, &sec) || !sec.name.value || strcmp(sec.name.value, "sep1") != 0) {
		fprintf(stderr, "separator_get: .name не вернулся\n");
		forma_window_destroy(window);
		return 144;
	}
	FormaImageConfig ic;
	if (!forma_image_get(img, &ic) || !ic.name.value || strcmp(ic.name.value, "img1") != 0) {
		fprintf(stderr, "image_get: .name не вернулся\n");
		forma_window_destroy(window);
		return 145;
	}

	if (!forma_spinner_set(sp, forma_spinner_config(.name = forma_string("sp2"))) ||
		forma_window_find_widget(window, "sp") != NULL ||
		forma_window_find_widget(window, "sp2") != sp) {
		fprintf(stderr, "spinner_set: rename не обновил индекс\n");
		forma_window_destroy(window);
		return 146;
	}
	if (forma_image_set(img, forma_image_config(.name = forma_string("NO"))) ) {
		fprintf(stderr, "image_set: невалидное имя принято\n");
		forma_window_destroy(window);
		return 147;
	}
	if (!forma_image_get(img, &ic) || !ic.name.value || strcmp(ic.name.value, "img1") != 0) {
		fprintf(stderr, "image_set: отказ изменил имя\n");
		forma_window_destroy(window);
		return 148;
	}
	if (forma_separator_set(sep, forma_separator_config(.name = forma_string("sp2")))) {
		fprintf(stderr, "separator_set: дубликат имени принят\n");
		forma_window_destroy(window);
		return 149;
	}
	forma_window_destroy(window);
	return 0;
}

static int test_all_types_named(void) {
	FormaWindow *window = forma_test_window("names all types");
	if (!window) return 150;
	FormaWidget *root = forma_test_root(window);
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return 151;
	}

	FormaWidget *box = forma_box_create(window, forma_box_config(.name = forma_string("w_box")));
	FormaWidget *floatw = forma_float_create(window, forma_float_config(.name = forma_string("w_float")));
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("L"), .name = forma_string("w_label")));
	FormaWidget *button = forma_button_create(window, forma_button_config(.text = forma_string("B"), .name = forma_string("w_button")));
	FormaWidget *input = forma_input_create(window, forma_input_config(.name = forma_string("w_input")));
	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(.name = forma_string("w_checkbox")));
	FormaWidget *sw = forma_switch_create(window, forma_switch_config(.name = forma_string("w_switch")));
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(.name = forma_string("w_slider")));
	FormaWidget *progress = forma_progress_create(window, forma_progress_config(.name = forma_string("w_progress")));
	FormaWidget *separator = forma_separator_create(window, forma_separator_config(.name = forma_string("w_separator")));
	FormaWidget *image = forma_image_create(window, forma_image_config(.name = forma_string("w_image")));
	static const char *const items[] = {"X"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 1), .name = forma_string("w_spinner")));
	FormaWidget *all[] = {box, floatw, label, button, input, checkbox, sw, slider, progress, separator, image, spinner};
	const char *names[] = {"w_box", "w_float", "w_label", "w_button", "w_input", "w_checkbox",
		"w_switch", "w_slider", "w_progress", "w_separator", "w_image", "w_spinner"};
	for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) {
		if (!all[i]) {
			fprintf(stderr, "all types: %s не создался\n", names[i]);
			forma_window_destroy(window);
			return 152;
		}
		if (!forma_widget_add(root, all[i])) {
			fprintf(stderr, "all types: %s не добавлен в root\n", names[i]);
			forma_window_destroy(window);
			return 153;
		}
		if (forma_window_find_widget(window, names[i]) != all[i] ||
			strcmp(forma_widget_get_name(all[i]), names[i]) != 0) {
			fprintf(stderr, "all types: %s не найден или имя расходится\n", names[i]);
			forma_window_destroy(window);
			return 154;
		}
	}

	/* Уникальность не зависит от типа виджета. */
	FormaWidget *dup = forma_button_create(window, forma_button_config(.name = forma_string("w_box")));
	if (dup) {
		fprintf(stderr, "all types: дубликат имени между типами принят\n");
		forma_window_destroy(window);
		return 155;
	}
	if (forma_widget_set_name(button, "w_label")) {
		fprintf(stderr, "all types: set_name принял чужое имя\n");
		forma_window_destroy(window);
		return 156;
	}
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

static int test_rename_index_update(void) {
	FormaWindow *window = forma_test_window("names rename");
	if (!window) return 160;
	FormaWidget *root = forma_test_root(window);
	FormaWidget *l = forma_label_create(window, forma_label_config(.text = forma_string("R"), .name = forma_string("old_name")));
	if (!root || !l || !forma_window_set_root(window, root) || !forma_widget_add(root, l)) {
		forma_window_destroy(window);
		return 161;
	}

	if (forma_window_find_widget(window, "old_name") != l) {
		fprintf(stderr, "rename: исходное имя не найдено\n");
		forma_window_destroy(window);
		return 162;
	}
	if (!forma_widget_set_name(l, "new_name")) {
		fprintf(stderr, "rename: переименование не удалось\n");
		forma_window_destroy(window);
		return 163;
	}
	if (forma_window_find_widget(window, "old_name") != NULL ||
		forma_window_find_widget(window, "new_name") != l ||
		strcmp(forma_widget_get_name(l), "new_name") != 0) {
		fprintf(stderr, "rename: индекс не отражает новое имя\n");
		forma_window_destroy(window);
		return 164;
	}
	const char *buffer = forma_widget_get_name(l);
	if (!forma_widget_set_name(l, "new_name") || forma_widget_get_name(l) != buffer) {
		fprintf(stderr, "rename: повторное то же имя не no-op\n");
		forma_window_destroy(window);
		return 165;
	}
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_widget_names(int argc, char **argv) {
    (void)argc; (void)argv;
	int codes[] = {
		test_name_valid_format(),
		test_create_named_and_unnamed(),
		test_create_duplicate_and_invalid(),
		test_set_name_flow(),
		test_set_name_duplicate(),
		test_get_round_trip(),
		test_find_widget_basics(),
		test_name_survives_detach_attach(),
		test_deferred_delete_clears_index(),
		test_two_windows(),
		test_set_no_partial_application(),
		test_unset_name_no_change(),
		test_destroy_clears_index(),
		test_spinner_separator_image(),
		test_all_types_named(),
		test_rename_index_update()
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
		if (codes[i] != 0) return codes[i];
	}
	printf("[OK] widget name tests passed\n");
	return 0;
}
