#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/scroll/forma_scroll_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * Маршрутизация прокрутки FormaGUI (этап 2, цель кадра с 0.9.0-D3).
 *
 * Выбор цели. В apply-фазе (после traversal) верхний hit-регион ТЕКУЩЕГО
 * кадра под курсором разрешается через forma_window_hit_test (обход
 * регионов с конца - тот же z-order, что у отрисовки), затем по ancestor
 * chain цели ищется первый прокручиваемый контейнер. Не-scrollable
 * foreground (поздний sibling float-корня, кнопка поверх scroller'а) без
 * прокручиваемых предков блокирует wheel фона; wheel над полосой scrollbar
 * адресует сам контейнер (полоса - hit-регион контейнера). Регистрация в
 * pre-order (wheel_scope) не используется: она выбирает последний
 * scroller по порядку отрисовки, а не контейнер, реально содержащий
 * верхнюю цель под курсором.
 *
 * Жизненный цикл. Состояние цели не хранится между кадрами - разрешение
 * выполняется в момент применения по дереву и регионам текущего кадра,
 * поэтому deferred deletion и уничтожение окна не оставляют dangling
 * state. Состояние routing сбрасывается в начале каждого кадра.
 * Chaining остатка идёт по node indices вверх без повторных поисков.
 *
 * Wheel. Обе оси применяются к цели независимо: px = step * (-delta),
 * формула нативного Nuklear scrolling. Потреблённое событие обнуляется,
 * чтобы overlay-фаза кадра не обработала его повторно. Остаток цепляется
 * строго по предкам цели (forma_scroll_apply_delta возвращает
 * потреблённое); контейнер без overflow оси потребляет ноль и передаёт
 * остаток выше; непотреблённый остаток исчезает — соседние перекрывающиеся
 * контейнеры его не получают.
 *
 * Keyboard policy (минимальная совместимая, без новой focus API):
 * клавиатурный target = контейнер под курсором, тот же, что для wheel.
 * PageUp/PageDown сдвигают на viewport цели с chaining остатка по предкам;
 * Home/End — абсолютные позиции 0/scroll_max только цели. Шаг — viewport,
 * как у нативной прокрутки. При активном текстовом Input
 * (scroll_routing.text_edit_active, выставляет FormaInput по
 * NK_EDIT_ACTIVE) клавиатурная прокрутка подавлена: SDL/Nuklear выставляют
 * NK_KEY_TEXT_* и NK_KEY_SCROLL_* одновременно, и клавиши не должны
 * обрабатываться дважды.
 *
 * Overlay (R01). Popup-контент рендерится и раскладывается только в
 * overlay-фазе, поэтому его прокрутка живёт там же:
 * forma_scroll_route_overlay_apply вызывается после forma_overlay_render и
 * маршрутизирует wheel/keyboard к FormaWidget-целям под курсором, пока
 * курсор над overlay-панелью — main-фаза в этом случае свой проход
 * пропустила и дельты не потреблены (исключительное владение события).
 * Нативные overlay-окна (например Spinner popup с нативным scrollbar)
 * отфильтровываются hit-тестом: их подложка id==0 даёт
 * FORMA_HIT_TEST_BLOCKED, и одно событие не обрабатывается дважды.
 *
 * Scrollbar (этап 3). Свежий клик по strip перехватывается до traversal
 * (forma_scroll_route_press_intercept: по геометрии полос прошлого кадра —
 * hover scope — клик считается принадлежащим полосе, и виджеты окна
 * подавляются на кадр через win->widgets_disabled; это единственный
 * надёжный механизм, так как Nuklear-виджеты под перекрывающим контентом
 * живут на персистентном clicked_pos и не читают флаг clicked). Захват
 * thumb, drag и fresh-press (в точке clicked_pos) обрабатываются в
 * overlay-фазе (forma_scroll_route_overlay_apply) по полосе ТЕКУЩЕГО кадра
 * (scrollbar_scope, topmost) — к этому моменту зарегистрированы полосы и
 * основного дерева, и popup-контента, поэтому сдвиг полос между кадрами не
 * уводит ввод к нижнему контейнеру. Захват sticky: продолжается при
 * выходе курсора за пределы полосы, прекращается при mouse up, удалении
 * контейнера (валидация по дереву), невидимости (detach/другой экран) и
 * overlay поверх курсора (панель, владеющая захваченной полосой, его не
 * отменяет). Клик по пустому track — прокрутка на страницу.
 * Полосы используют те же offset/scroll_max, что wheel и keyboard.
 */

#define FORMA_SCROLL_ROUTE_EPSILON 0.01f

static void forma_scroll_route_axis(FormaTree *tree, FormaNodeIndex node, FormaScrollAxis axis, float px) {
	while (node != FORMA_NODE_INVALID &&
		(px > FORMA_SCROLL_ROUTE_EPSILON || px < -FORMA_SCROLL_ROUTE_EPSILON)) {
		FormaWidget *widget = forma_tree_widget(tree, node);
		FormaScrollState *state = widget && widget->klass->scroll_state
			? widget->klass->scroll_state(widget) : NULL;
		if (state) px -= forma_scroll_apply_delta(state, axis, px);
		node = forma_tree_parent(tree, node);
	}
}

bool forma_scroll_route_press_intercept(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk) return false;

	struct nk_mouse_button *left = &nk->input.mouse.buttons[NK_BUTTON_LEFT];
	/* Только свежее нажатие: форковый latch pressed активен ровно кадр
	 * нажатия - включая same-batch DOWN+UP физического клика (down к началу
	 * кадра уже 0). Удержание и отпускание прошлых кадров не
	 * перехватываются. */
	if (!left->pressed) return false;
	/* Активный захват sticky — повторное решение не требуется. */
	if (window->scrollbar_drag_scope) return false;
	/* default_prevented MOUSE_DOWN отменяет и scrollbar press-intercept
	 * (press-путь built-in, 0.9.1 §3). */
	if (window->event_core.prevent_press[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	if (!window->scrollbar_hover_scope) return false;
	/* R01: полоса popup-контента рисуется НА своей панели и клику не
	 * препятствует (hover_overlay + курсор в панели владельца); чужая
	 * панель поверх полосы клик блокирует. */
	if (forma_overlay_pointer_blocked(window, left->clicked_pos.x, left->clicked_pos.y) &&
		!(window->scrollbar_hover_overlay &&
		  !forma_overlay_input_blocked_for(window, window->scrollbar_hover_scope,
			left->clicked_pos.x, left->clicked_pos.y))) return false;

	/* Геометрия прошлого кадра: hover scope валидируется поиском по дереву,
	 * поэтому удаление контейнера между кадрами не оставляет dangling. */
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, window->scrollbar_hover_scope);
	if (node == FORMA_NODE_INVALID || !forma_tree_is_visible(tree, node)) return false;
	FormaWidget *widget = forma_tree_widget(tree, node);
	FormaScrollState *state = widget && widget->klass->scroll_state
		? widget->klass->scroll_state(widget) : NULL;
	if (!state) return false;

	return forma_scrollbar_hit(state, FORMA_SCROLL_Y, left->clicked_pos.x, left->clicked_pos.y) ||
		forma_scrollbar_hit(state, FORMA_SCROLL_X, left->clicked_pos.x, left->clicked_pos.y);
}

/*
 * Scrollbar-фаза overlay-прохода: продолжение активного захвата и свежий
 * клик по полосе текущего кадра. К этому моменту зарегистрированы полосы
 * и основного traversal, и popup-контента (overlay render), поэтому
 * scrollbar_scope - topmost всего кадра. Блокировка owner-aware: панель,
 * владеющая захваченной полосой, drag и клик не отменяет (R01).
 */
static void forma_scroll_route_overlay_scrollbar(FormaWindow *window, struct nk_context *nk) {
	FormaWindowScrollRouting *routing = &window->scroll_routing;
	struct nk_input *in = &nk->input;
	struct nk_mouse_button *left = &in->mouse.buttons[NK_BUTTON_LEFT];
	FormaTree *tree = &window->tree;
	float px = in->mouse.pos.x;
	float py = in->mouse.pos.y;

	if (window->scrollbar_drag_scope) {
		FormaNodeIndex node = forma_tree_find(tree, window->scrollbar_drag_scope);
		FormaWidget *widget = node != FORMA_NODE_INVALID ? forma_tree_widget(tree, node) : NULL;
		FormaScrollState *state = widget && widget->klass->scroll_state
			? widget->klass->scroll_state(widget) : NULL;
		bool visible = node != FORMA_NODE_INVALID && forma_tree_is_visible(tree, node);

		/* Сброс захвата: контейнер удалён/невидим/не прокручивается,
		 * кнопка отпущена (в том числе через nk_sdl3_release_input при
		 * потере фокуса окна) или overlay закрыл курсор. Флаг dragging
		 * снимается и у невидимого контейнера, иначе после re-attach
		 * останется зависший active-курсор. */
		bool overlay_covers = forma_overlay_pointer_blocked(window, px, py) &&
			!(window->scrollbar_drag_overlay &&
			  !forma_overlay_input_blocked_for(window, window->scrollbar_drag_scope, px, py));
		if (!state || !visible || !state->scrollbar_dragging || !left->down || overlay_covers) {
			if (state) state->scrollbar_dragging = false;
			window->scrollbar_drag_scope = 0;
			window->scrollbar_drag_overlay = false;
		} else {
			forma_scrollbar_drag(state, nk, px, py);
		}
	} else if (left->pressed &&
		!window->event_core.prevent_press[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) {
		/* Свежий клик обрабатывается в точке нажатия (clicked_pos), а не
		 * текущей позиции курсора: MOVE внутри батча после DOWN не уводит
		 * клик с полосы. R02: default_prevented MOUSE_DOWN гасит и свежий
		 * scrollbar-press здесь — тот же предикат, что в press_intercept.
		 * Активный захват продолжается и отпускается независимо (release
		 * обработке предотвращение не мешает).
		 *
		 * SONUS B4: scope текущего кадра выбирается по позиции курсора во
		 * время traversal; если MOVE после DOWN в том же батче увёл курсор
		 * с полосы, traversal не регистрирует scrollbar_scope и захват
		 * терялся, хотя press_intercept уже подавил виджеты по hover scope.
		 * Кандидаты: scope текущего кадра (topmost — прежнее поведение),
		 * затем персистентный hover scope — геометрия, по которой
		 * press_intercept принял решение. Каждый кандидат несёт свою
		 * overlay-метку и проходит owner-aware блокировку в точке нажатия;
		 * первая полоса, содержащая точку нажатия, потребляет клик. */
		float cx = left->clicked_pos.x;
		float cy = left->clicked_pos.y;
		const struct {
			FormaObjectId scope;
			bool overlay;
		} candidates[2] = {
			{routing->scrollbar_scope, routing->scrollbar_scope_overlay},
			{routing->scrollbar_scope != window->scrollbar_hover_scope
				? window->scrollbar_hover_scope : 0, window->scrollbar_hover_overlay}
		};
		for (size_t i = 0; i < 2 && !window->scrollbar_drag_scope; i++) {
			if (!candidates[i].scope) continue;
			bool blocked = forma_overlay_pointer_blocked(window, cx, cy) &&
				!(candidates[i].overlay &&
				  !forma_overlay_input_blocked_for(window, candidates[i].scope, cx, cy));
			if (blocked) continue;
			FormaNodeIndex node = forma_tree_find(tree, candidates[i].scope);
			if (node == FORMA_NODE_INVALID || !forma_tree_is_visible(tree, node)) continue;
			FormaWidget *widget = forma_tree_widget(tree, node);
			FormaScrollState *state = widget && widget->klass->scroll_state
				? widget->klass->scroll_state(widget) : NULL;
			if (!state) continue;
			if (forma_scrollbar_hit(state, FORMA_SCROLL_Y, cx, cy)) {
				if (forma_scrollbar_press(state, nk, FORMA_SCROLL_Y, cx, cy)) {
					window->scrollbar_drag_scope = forma_object_id(&widget->object);
					window->scrollbar_drag_overlay = candidates[i].overlay;
				}
				break;
			}
			if (forma_scrollbar_hit(state, FORMA_SCROLL_X, cx, cy)) {
				if (forma_scrollbar_press(state, nk, FORMA_SCROLL_X, cx, cy)) {
					window->scrollbar_drag_scope = forma_object_id(&widget->object);
					window->scrollbar_drag_overlay = candidates[i].overlay;
				}
				break;
			}
		}
	}
}

/* Применение scroll-клавиш к конкретному контейнеру (общая часть
 * focus-scoped и mouse-target путей). */
static void forma_scroll_route_apply_keys(FormaTree *tree, FormaNodeIndex target_node, FormaScrollState *target_state, struct nk_context *nk) {
	if (nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_START)) {
		forma_scroll_set_offset(target_state, FORMA_SCROLL_Y, 0.0f);
	} else if (nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_END)) {
		forma_scroll_set_offset(target_state, FORMA_SCROLL_Y, target_state->scroll_max.y);
	} else if (nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_UP)) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_Y, -target_state->viewport.y);
	} else if (nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_DOWN)) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_Y, target_state->viewport.y);
	}
}

/* Разрешает и применяет wheel/keyboard к цели под курсором. Общая часть
 * main- и overlay-проходов; вызывается не более одного раза за кадр для
 * каждого источника - потреблённые дельты обнуляются. */
static void forma_scroll_route_dispatch(FormaWindow *window, struct nk_context *nk, bool wheel, bool keys) {
	struct nk_vec2 delta = nk->input.mouse.scroll_delta;
	FormaTree *tree = &window->tree;

	/* F2: клавиатурная прокрутка фокус-скоуплена - цель это первый
	 * прокручиваемый контейнер по ancestor chain focused виджета, а не
	 * контейнер под курсором. Фокус вне прокручиваемого контейнера
	 * потребляет клавиши впустую (фон под курсором не листается). Чистый
	 * wheel без клавиш и совместный wheel+keys идут по мыши как прежде. */
	if (keys && !wheel) {
		FormaObjectId focus_id = window->focus.focus_id;
		if (focus_id && forma_window_widget_effectively_visible(window, focus_id)) {
			FormaNodeIndex focus_node = forma_tree_find(tree, focus_id);
			for (FormaNodeIndex node = focus_node; node != FORMA_NODE_INVALID; node = forma_tree_parent(tree, node)) {
				FormaWidget *widget = forma_tree_widget(tree, node);
				FormaScrollState *state = widget && widget->klass->scroll_state
					? widget->klass->scroll_state(widget) : NULL;
				if (state) {
					forma_scroll_route_apply_keys(tree, node, state, nk);
					return;
				}
			}
			return;
		}
	}

	/* Цель wheel/keyboard: верхний hit-регион ТЕКУЩЕГО кадра под курсором,
	 * затем первый прокручиваемый контейнер по ancestor chain. Не-scrollable
	 * foreground без прокручиваемых предков блокирует прокрутку фона; wheel
	 * над полосой scrollbar адресует сам контейнер (полоса - его hit-регион). */
	FormaHitTestTarget target = forma_window_hit_test(window, nk->input.mouse.pos.x, nk->input.mouse.pos.y);
	if (target.kind != FORMA_HIT_TEST_WIDGET || !target.id) return;

	FormaNodeIndex target_node = forma_tree_find(tree, target.id);
	if (target_node == FORMA_NODE_INVALID) return;

	FormaScrollState *target_state = NULL;
	for (FormaNodeIndex node = target_node; node != FORMA_NODE_INVALID; node = forma_tree_parent(tree, node)) {
		FormaWidget *widget = forma_tree_widget(tree, node);
		FormaScrollState *state = widget && widget->klass->scroll_state
			? widget->klass->scroll_state(widget) : NULL;
		if (state) {
			target_state = state;
			target_node = node;
			break;
		}
	}
	if (!target_state) return;

	if (wheel && delta.x != 0.0f) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_X, target_state->step.x * -delta.x);
		nk->input.mouse.scroll_delta.x = 0.0f;
	}
	if (wheel && delta.y != 0.0f) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_Y, target_state->step.y * -delta.y);
		nk->input.mouse.scroll_delta.y = 0.0f;
	}

	/* Клавиатурная ветка применяется только когда предикат keys истинен
	 * (R02): text_edit_active и prevent_keyboard_scroll гасят её даже при
	 * одновременном wheel, а не только при вычислении флага. */
	if (!keys) return;

	forma_scroll_route_apply_keys(tree, target_node, target_state, nk);
}

static bool forma_scroll_route_keys(const FormaWindow *window, const struct nk_context *nk) {
	const FormaWindowScrollRouting *routing = &window->scroll_routing;
	/* default_prevented KEY_DOWN scroll-клавиши отменяют клавиатурную
	 * прокрутку этого кадра (0.9.1 §3); wheel предотвращается вычитанием
	 * вклада из scroll_delta на dispatch. */
	return !routing->text_edit_active && !window->event_core.prevent_keyboard_scroll &&
		(nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_START) ||
		 nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_END) ||
		 nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_UP) ||
		 nk_input_is_key_pressed(&nk->input, NK_KEY_SCROLL_DOWN));
}

void forma_scroll_route_apply(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk) return;

	struct nk_vec2 delta = nk->input.mouse.scroll_delta;
	bool wheel = delta.x != 0.0f || delta.y != 0.0f;
	bool keys = forma_scroll_route_keys(window, nk);
	if (!wheel && !keys) return;

	/* Main-проход: цель разрешается после traversal - регионы кадра уже
	 * собраны, а overlay-регионы ещё не добавлены, поэтому блокировка
	 * overlay проверяется отдельно до разрешения цели. Курсор над overlay -
	 * событие остаётся необработанным для overlay-прохода. */
	if (forma_overlay_pointer_blocked(window, nk->input.mouse.pos.x, nk->input.mouse.pos.y)) return;
	forma_scroll_route_dispatch(window, nk, wheel, keys);
}

/*
 * Overlay-проход (R01): после forma_overlay_render. Владелец scrollbar-фазы
 * (полосы popup-контента регистрируются только в overlay render) и
 * wheel/keyboard над overlay-панелями: main-проход при forma_overlay_
 * pointer_blocked свой dispatch пропустил, дельты не потреблены. Hover
 * scope переносится здесь же - в конце кадра, topmost всего кадра.
 */
void forma_scroll_route_overlay_apply(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk || window->destroy_pending) return;

	forma_scroll_route_overlay_scrollbar(window, nk);
	window->scrollbar_hover_scope = window->scroll_routing.scrollbar_scope;
	window->scrollbar_hover_overlay = window->scroll_routing.scrollbar_scope_overlay;

	struct nk_vec2 delta = nk->input.mouse.scroll_delta;
	bool wheel = delta.x != 0.0f || delta.y != 0.0f;
	bool keys = forma_scroll_route_keys(window, nk);
	if (!wheel && !keys) return;
	if (!forma_overlay_pointer_blocked(window, nk->input.mouse.pos.x, nk->input.mouse.pos.y)) return;
	forma_scroll_route_dispatch(window, nk, wheel, keys);
}
