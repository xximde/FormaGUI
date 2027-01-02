/* VQ-01: ползунок switch обездвижен при bounds.h > bounds.w.
 *
 * До исправления thumb_size = h - 2*inset клампился к w, диапазон travel
 * становился отрицательным (max_x < min_x), fallback центрировал ползунок:
 * оба состояния давали одинаковое положение круга, состояние читалось
 * только по цвету track. Исправление — вертикальная ориентация при h > w
 * (ползунок движется по длинной оси, радиус/inset клампятся к min(w,h));
 * горизонтальный путь (w >= h) сохранён битово.
 *
 * Проверка: enter() switch вызывается напрямую через vtable в headless-кадре на
 * Forma-скоупе окна (forma_scope_open + nk_layout_space, K1), то есть тем же
 * механизмом, которым кадр открывается в production; ползунок — единственная в
 * кадре команда NK_COMMAND_CIRCLE_FILLED. Пропорции по методике VQ-01:
 * 63x56 / 56x63 / 40x40 / default 42x22.
 *
 * Квадрат 40x40: travel геометрически равен нулю при ползунке полного
 * диаметра (w - h = 0); состояния различимы цветом track — положение
 * центрируется fallback'ом truly-zero диапазона. Это задокументированное
 * поведение, а не дефект.
 *
 * usage: test_switch_geometry
 * exit: 0 = pass, >0 = число упавших проверок
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/scope/forma_scope.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define EPS 0.5f

typedef struct {
	float x, y, w, h;
	int count;
} ThumbCircle;

/* Один headless-кадр на Forma-скоупе окна: enter() switch в ячейке
 * layout_space размером w x h. Скоуп открывает Forma (forma_scope_open), а не
 * форк по имени, - виджет получает canvas из активного Forma-скоупа ровно там,
 * где его берёт production-обход дерева. */
static bool draw_frame(FormaWindow *window, struct nk_context *nk, FormaWidget *sw,
	float w, float h, FormaScope *scope) {
	bool padding_pushed, group_pushed;
	if (!nk) return false;
	/* Новый кадр: nk_clear поднимает ctx->seq (иначе повторное открытие того же
	 * носителя отвергается как дубль кадра) и освобождает арену команд. */
	nk_clear(nk);
	/* Как в forma_window_render: нулевой window.padding, чтобы
	 * layout_space-координаты совпадали с экранными. */
	padding_pushed = nk_style_push_vec2(nk, &nk->style.window.padding, nk_vec2(0.0f, 0.0f));
	group_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(0.0f, 0.0f));
	if (!forma_scope_open(window, nk, scope, 0.0f, 0.0f, w + 20.0f, h + 20.0f,
		FORMA_SCOPE_NO_STRIP)) {
		if (group_pushed) nk_style_pop_vec2(nk);
		if (padding_pushed) nk_style_pop_vec2(nk);
		return false;
	}
	nk_layout_space_begin(nk, NK_STATIC, h + 20.0f, 1);
	nk_layout_space_push(nk, nk_rect(10.0f, 10.0f, w, h));
	sw->klass->enter(sw, nk);
	nk_layout_space_end(nk);
	forma_scope_close(window, nk, scope);
	if (group_pushed) nk_style_pop_vec2(nk);
	if (padding_pushed) nk_style_pop_vec2(nk);
	return true;
}

static ThumbCircle collect_thumb(struct nk_context *nk) {
	ThumbCircle t = {0.0f, 0.0f, 0.0f, 0.0f, 0};
	const struct nk_command *cmd;
	nk_foreach(cmd, nk) {
		if (cmd->type != NK_COMMAND_CIRCLE_FILLED) continue;
		const struct nk_command_circle_filled *c = (const struct nk_command_circle_filled *)cmd;
		t.x = c->x;
		t.y = c->y;
		t.w = c->w;
		t.h = c->h;
		t.count++;
	}
	return t;
}

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI switch geometry VQ-01"), .width = 300, .height = 300
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Рисует switch в обоих состояниях, проверяет геометрию ползунка. */
static int scenario(const char *tag, float w, float h, int expect_horizontal_travel,
	float expect_travel, int expect_square) {
	FormaWindow *window = test_window();
	if (!window) {
		printf("switch-geometry: FAIL %s window create\n", tag);
		return 1;
	}
	FormaWidget *root = forma_window_get_root(window);
	FormaWidget *sw = forma_switch_create(window, forma_switch_config(
		.size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h)
	));
	if (!sw || !forma_widget_add(root, sw)) {
		printf("switch-geometry: FAIL %s switch create/add\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScope scope;
	memset(&scope, 0, sizeof(scope));
	if (!draw_frame(window, nk, sw, w, h, &scope)) {
		printf("switch-geometry: FAIL %s headless scope open (unchecked)\n", tag);
		forma_window_destroy(window);
		return 1;
	}
	ThumbCircle off = collect_thumb(nk);

	if (!forma_switch_set(sw, forma_switch_config(.checked = forma_bool(true)))) {
		printf("switch-geometry: FAIL %s set checked\n", tag);
		(void)forma_scope_dispose(window, nk, &scope);
		forma_window_destroy(window);
		return 1;
	}
	if (!draw_frame(window, nk, sw, w, h, &scope)) {
		printf("switch-geometry: FAIL %s headless scope open (checked)\n", tag);
		(void)forma_scope_dispose(window, nk, &scope);
		forma_window_destroy(window);
		return 1;
	}
	ThumbCircle on = collect_thumb(nk);
	(void)forma_scope_dispose(window, nk, &scope);

	forma_window_destroy(window);

	/* Ячейка layout_space (10,10,w,h) — единственные bounds кадра: enter()
	 * рисует ровно в неё, поэтому проверка геометрии идёт против неё. */
	const float bx = 10.0f, by = 10.0f;
	int fails = 0;
	if (off.count != 1 || on.count != 1) {
		printf("switch-geometry: FAIL %s circle commands off=%d on=%d expected 1/1\n",
			tag, off.count, on.count);
		fails++;
	}
	if (off.w <= 0.0f || off.h <= 0.0f) {
		printf("switch-geometry: FAIL %s empty thumb\n", tag);
		fails++;
	}
	if (off.count == 1 && on.count == 1 && off.w > 0.0f) {
		/* Ползунок целиком внутри track в обоих состояниях. */
		if (off.x < bx - EPS || off.y < by - EPS ||
			off.x + off.w > bx + w + EPS ||
			off.y + off.h > by + h + EPS) {
			printf("switch-geometry: FAIL %s unchecked thumb (%g,%g,%g,%g) outside bounds (%g,%g,%g,%g)\n",
				tag, off.x, off.y, off.w, off.h, bx, by, w, h);
			fails++;
		}
		if (on.x < bx - EPS || on.y < by - EPS ||
			on.x + on.w > bx + w + EPS ||
			on.y + on.h > by + h + EPS) {
			printf("switch-geometry: FAIL %s checked thumb (%g,%g,%g,%g) outside bounds (%g,%g,%g,%g)\n",
				tag, on.x, on.y, on.w, on.h, bx, by, w, h);
			fails++;
		}
		/* Состояния различимы положением ползунка (кроме квадрата:
		 * travel = 0 геометрически, документировано в шапке). */
		float dx = fabsf(on.x - off.x), dy = fabsf(on.y - off.y);
		if (expect_square) {
			if (dx > EPS || dy > EPS) {
				printf("switch-geometry: FAIL %s square thumb moved unexpectedly (dx=%g dy=%g)\n", tag, dx, dy);
				fails++;
			}
		} else {
			float travel = expect_horizontal_travel ? dx : dy;
			if (travel < expect_travel - EPS) {
				printf("switch-geometry: FAIL %s thumb immobile: dx=%g dy=%g expected travel>=%g (%s)\n",
					tag, dx, dy, expect_travel, expect_horizontal_travel ? "horizontal" : "vertical");
				fails++;
			}
			/* Ненужная ось неподвижна. */
			float idle = expect_horizontal_travel ? dy : dx;
			if (idle > EPS) {
				printf("switch-geometry: FAIL %s thumb drifted on idle axis (%g)\n", tag, idle);
				fails++;
			}
			/* checked = дальний конец длинной оси. */
			if (expect_horizontal_travel ? (on.x < off.x) : (on.y < off.y)) {
				printf("switch-geometry: FAIL %s checked thumb at wrong end\n", tag);
				fails++;
			}
		}
	}
	if (fails == 0) printf("switch-geometry: OK %s (%gx%g)\n", tag, w, h);
	return fails;
}

int forma_test_entry_test_switch_geometry(int argc, char **argv) {
    (void)argc; (void)argv;
	int fails = 0;
	/* Горизонтальный путь w > h: travel = w - h = 7 px. */
	fails += scenario("horizontal 63x56", 63.0f, 56.0f, 1, 7.0f, 0);
	/* Вертикальный путь h > w (дефект VQ-01): travel = h - w = 7 px. */
	fails += scenario("vertical 56x63", 56.0f, 63.0f, 0, 7.0f, 0);
	/* Квадрат: travel = 0, положение инвариантно (документировано). */
	fails += scenario("square 40x40", 40.0f, 40.0f, 0, 0.0f, 1);
	/* Default 42x22: горизонтальная регрессия пути w >= h. */
	fails += scenario("default 42x22", 42.0f, 22.0f, 1, 20.0f, 0);
	if (fails == 0) printf("test_switch_geometry: PASS\n");
	else printf("test_switch_geometry: %d FAIL(s)\n", fails);
	return fails;
}
