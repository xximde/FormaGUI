#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/scroll/forma_scroll_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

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
 * Wheel (EVT-04). Роутинг пофайловый: dispatch стаджирует каждый неповиновённый
 * вклад колеса с его собственной позицией события, apply проходит по стаджу и
 * применяет вклад к первому прокручиваемому предку цели ПОД ПОЗИЦИЕЙ ЗАПИСИ
 * (позиции нет - по курсору в момент применения), а не к одному контейнеру под
 * курсором хвоста батча. Обе оси применяются независимо: px = step * (-delta),
 * формула нативного Nuklear scrolling; ось с нулевым остатком (нативная группа
 * потребила ось целиком на traversal, либо вклад был предотвращён) не
 * маршрутизируется ни для одной записи. Потреблённый остаток обнуляется, чтобы
 * overlay-фаза кадра не обработала его повторно. Стадж пуст при остатке,
 * внесённом не dispatch'ом (whitebox-запись в scroll_delta) - применяется
 * legacy frame-sum роутинг по курсору. Остаток цепляется строго по предкам
 * цели (forma_scroll_apply_delta возвращает потреблённое); контейнер без
 * overflow оси потребляет ноль и передаёт остаток выше; непотреблённый остаток
 * исчезает — соседние перекрывающиеся контейнеры его не получают.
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
 * подавляются на кадр через подавление активного скоупа
 * (forma_scope_set_input_enabled); это единственный
 * надёжный механизм, так как Nuklear-виджеты под перекрывающим контентом
 * живут на персистентном clicked_pos и не читают флаг clicked). Захват
 * thumb, drag и fresh-press (в точке clicked_pos) обрабатываются в
 * overlay-фазе (forma_scroll_route_overlay_apply) по полосе ТЕКУЩЕГО кадра
 * (scrollbar_scope, topmost) — к этому моменту зарегистрированы полосы и
 * основного дерева, и popup-контента, поэтому сдвиг полос между кадрами не
 * уводит ввод к нижнему контейнеру. LAY-35: если полоса сдвинулась так, что
 * точка заявки вне текущей полосы, overlay-фаза применяет press по снимку
 * track из момента заявки (stale_press_*), а не теряет кадр. Захват sticky: продолжается при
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

	float left_x, left_y;
	forma_platform_input_button_edge_point(window->platform, FORMA_EVENT_MOUSE_BUTTON_LEFT, &left_x, &left_y);
	/* Только свежее нажатие: press-edge активен ровно кадр нажатия - включая
	 * same-batch DOWN+UP физического клика (down к концу кадра уже 0). Удержание
	 * и отпускание прошлых кадров не перехватываются. */
	if (!forma_platform_input_button_pressed(window->platform, FORMA_EVENT_MOUSE_BUTTON_LEFT)) return false;
	/* Активный захват sticky — повторное решение не требуется. */
	if (window->scrollbar_drag_scope) return false;
	/* default_prevented MOUSE_DOWN отменяет и scrollbar press-intercept
	 * (press-путь built-in, 0.9.1 §3). */
	if (window->event_core.prevent_press[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	if (!window->scrollbar_hover_scope) return false;
	/* R01: полоса popup-контента рисуется НА своей панели и клику не
	 * препятствует (hover_overlay + курсор в панели владельца); чужая
	 * панель поверх полосы клик блокирует. */
	if (forma_overlay_pointer_blocked(window, left_x, left_y) &&
		!(window->scrollbar_hover_overlay &&
		  !forma_overlay_input_blocked_for(window, window->scrollbar_hover_scope,
			left_x, left_y))) return false;

	/* Геометрия прошлого кадра: hover scope валидируется поиском по дереву,
	 * поэтому удаление контейнера между кадрами не оставляет dangling. */
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, window->scrollbar_hover_scope);
	if (node == FORMA_NODE_INVALID || !forma_tree_is_visible(tree, node)) return false;
	FormaWidget *widget = forma_tree_widget(tree, node);
	FormaScrollState *state = widget && widget->klass->scroll_state
		? widget->klass->scroll_state(widget) : NULL;
	if (!state) return false;

	/* LAY-36: «мёртвая» ось (фиксированный бар без ёмкости: scroll_max ~ 0
	 * после ухода контента/resize) клик не перехватывает — иначе полоса из
	 * прошлого кадра продолжала глотать клики над виджетами. Освобождение
	 * latch'а в leave происходит тем же кадром позже, но решение о
	 * перехвате принимается до traversal, поэтому гейт по ёмкости здесь. */
	float max_y = state->scroll_max.y, max_x = state->scroll_max.x;
	bool claim_y = state->bar_v && max_y > FORMA_SCROLL_ROUTE_EPSILON &&
		forma_scrollbar_hit(state, FORMA_SCROLL_Y, left_x, left_y);
	bool claim_x = state->bar_h && max_x > FORMA_SCROLL_ROUTE_EPSILON &&
		forma_scrollbar_hit(state, FORMA_SCROLL_X, left_x, left_y);
	if (!claim_y && !claim_x) return false;

	/* LAY-35: снимок заявки (track last-presented кадра). Overlay-фаза
	 * применяет press по геометрии текущего кадра; если полоса сдвинулась
	 * (resize/контент), точка заявки вне новой полосы — без снимка кадр
	 * был мёртвым: виджеты уже подавлены, полоса не отреагировала. */
	FormaWindowScrollRouting *routing = &window->scroll_routing;
	routing->stale_press_valid = true;
	routing->stale_press_scope = forma_object_id(&widget->object);
	routing->stale_press_axis = claim_y ? FORMA_SCROLL_Y : FORMA_SCROLL_X;
	routing->stale_press_track = claim_y ? state->track_v : state->track_h;
	/* Пересечение с visible кадра заявки — оно и есть «где полоса была
	 * нарисована»; в overlay-фазе не перекладывается на текущий visible
	 * (иначе сдвинувшаяся полоса отсекла бы собственную заявку). */
	{
		struct nk_rect t = routing->stale_press_track, v = state->visible_rect;
		float l = t.x > v.x ? t.x : v.x, tp = t.y > v.y ? t.y : v.y;
		float r = t.x + t.w < v.x + v.w ? t.x + t.w : v.x + v.w;
		float b = t.y + t.h < v.y + v.h ? t.y + t.h : v.y + v.h;
		routing->stale_press_rect = nk_rect(l, tp, r > l ? r - l : 0.0f, b > tp ? b - tp : 0.0f);
	}
	routing->stale_press_overlay = window->scrollbar_hover_overlay;
	return true;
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
	const FormaPlatformWindow *pf = window->platform;
	FormaTree *tree = &window->tree;
	float px = window->event_core.mouse_x;
	float py = window->event_core.mouse_y;
	bool left_down = forma_platform_input_button_down(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
	bool left_pressed = forma_platform_input_button_pressed(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);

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
		if (!state || !visible || !state->scrollbar_dragging || !left_down || overlay_covers) {
			if (state) state->scrollbar_dragging = false;
			window->scrollbar_drag_scope = 0;
			window->scrollbar_drag_overlay = false;
		} else {
			forma_scrollbar_drag(state, nk, px, py);
		}
	} else if (left_pressed &&
		!window->event_core.prevent_press[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) {
		/* Свежий клик обрабатывается в точке нажатия (edge_point), а не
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
		float cx, cy;
		forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &cx, &cy);
		bool fresh_consumed = false;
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
				fresh_consumed = true;
				if (forma_scrollbar_press(state, nk, FORMA_SCROLL_Y, cx, cy)) {
					window->scrollbar_drag_scope = forma_object_id(&widget->object);
					window->scrollbar_drag_overlay = candidates[i].overlay;
				}
				break;
			}
			if (forma_scrollbar_hit(state, FORMA_SCROLL_X, cx, cy)) {
				fresh_consumed = true;
				if (forma_scrollbar_press(state, nk, FORMA_SCROLL_X, cx, cy)) {
					window->scrollbar_drag_scope = forma_object_id(&widget->object);
					window->scrollbar_drag_overlay = candidates[i].overlay;
				}
				break;
			}
		}

		/* LAY-35: полоса сдвинулась между кадрами — ни полоса текущего
		 * кадра, ни её прежняя позиция-кандидат не накрыли точку, но
		 * press_intercept уже подал виджеты по снимку last-presented
		 * геометрии. Клик по визуально бывшей полосе принадлежит полосе:
		 * применяем press по снимку track (thumb/страницы — состояние
		 * текущего кадра). Мёртвый кадр исчезает, виджеты под ней и так
		 * были визуально под полосой. */
		if (!fresh_consumed && !window->scrollbar_drag_scope && routing->stale_press_valid) {
			FormaNodeIndex node = forma_tree_find(tree, routing->stale_press_scope);
			FormaWidget *widget = node != FORMA_NODE_INVALID ? forma_tree_widget(tree, node) : NULL;
			FormaScrollState *state = widget && widget->klass->scroll_state
				? widget->klass->scroll_state(widget) : NULL;
			bool blocked = forma_overlay_pointer_blocked(window, cx, cy) &&
				!(routing->stale_press_overlay &&
				  !forma_overlay_input_blocked_for(window, routing->stale_press_scope, cx, cy));
			struct nk_rect sq = routing->stale_press_rect;
			bool in_snapshot = sq.w > 0.0f && sq.h > 0.0f &&
				cx >= sq.x && cx < sq.x + sq.w && cy >= sq.y && cy < sq.y + sq.h;
			if (state && node != FORMA_NODE_INVALID && forma_tree_is_visible(tree, node) &&
				!blocked && in_snapshot &&
				forma_scrollbar_press_track(state, nk, routing->stale_press_axis,
					cx, cy, &routing->stale_press_track)) {
				window->scrollbar_drag_scope = routing->stale_press_scope;
				window->scrollbar_drag_overlay = routing->stale_press_overlay;
			}
		}
	}
}

/* Применение scroll-клавиш к конкретному контейнеру (общая часть
 * focus-scoped и mouse-target путей). */
static void forma_scroll_route_apply_keys(FormaTree *tree, FormaNodeIndex target_node, FormaScrollState *target_state, const FormaPlatformWindow *pf) {
	if (forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_START)) {
		forma_scroll_set_offset(target_state, FORMA_SCROLL_Y, 0.0f);
	} else if (forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_END)) {
		forma_scroll_set_offset(target_state, FORMA_SCROLL_Y, target_state->scroll_max.y);
	} else if (forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_UP)) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_Y, -target_state->viewport.y);
	} else if (forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_DOWN)) {
		forma_scroll_route_axis(tree, target_node, FORMA_SCROLL_Y, target_state->viewport.y);
	}
}

/* Разрешение колесной цели в точке: верхний hit-регион ТЕКУЩЕГО кадра, затем
 * первый прокручиваемый контейнер по ancestor chain. Не-scrollable foreground
 * без прокручиваемых предков блокирует прокрутку фона; wheel над полосой
 * scrollbar адресует сам контейнер (полоса - его hit-регион). */
static bool forma_scroll_route_resolve(FormaWindow *window, FormaTree *tree,
	float px, float py, FormaNodeIndex *out_node, FormaScrollState **out_state) {
	FormaHitTestTarget target = forma_window_hit_test(window, px, py);
	if (target.kind != FORMA_HIT_TEST_WIDGET || !target.id) return false;
	FormaNodeIndex node = forma_tree_find(tree, target.id);
	if (node == FORMA_NODE_INVALID) return false;
	for (FormaNodeIndex cur = node; cur != FORMA_NODE_INVALID; cur = forma_tree_parent(tree, cur)) {
		FormaWidget *widget = forma_tree_widget(tree, cur);
		FormaScrollState *state = widget && widget->klass->scroll_state
			? widget->klass->scroll_state(widget) : NULL;
		if (state) {
			*out_node = cur;
			*out_state = state;
			return true;
		}
	}
	return false;
}

/* Признак «Forma применит колесо этого кадра»: неповиновённый вклад есть хотя
 * бы по одной оси, и ось Y не потреблена нативным редактором (K6: решение по
 * собственному стаджу, а не по nk_input.mouse.scroll_delta). */
static bool forma_scroll_route_wheel_pending(const FormaWindow *window, bool *out_x, bool *out_y) {
	const FormaEventCore *core = &window->event_core;
	bool has_x = false, has_y = false;
	for (size_t i = 0; i < core->wheel_stage_count; i++) {
		if (core->wheel_stage[i].dx != 0.0f) has_x = true;
		if (core->wheel_stage[i].dy != 0.0f) has_y = true;
	}
	if (has_y && window->scroll_routing.wheel_eaten_y) has_y = false;
	if (out_x) *out_x = has_x;
	if (out_y) *out_y = has_y;
	return has_x || has_y;
}

/* Разрешает и применяет wheel/keyboard. Общая часть main- и overlay-проходов;
 * вызывается не более одного раза за кадр для каждого источника - потреблённый
 * стаджинг колеса очищается. */
static void forma_scroll_route_dispatch(FormaWindow *window, struct nk_context *nk, bool wheel, bool keys) {
	FormaTree *tree = &window->tree;
	FormaEventCore *core = &window->event_core;
	bool has_x = false, has_y = false;
	(void)forma_scroll_route_wheel_pending(window, &has_x, &has_y);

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
					forma_scroll_route_apply_keys(tree, node, state, window->platform);
					return;
				}
			}
			return;
		}
	}

	/* Wheel (EVT-04): пофайловое применение стаджа dispatch'а. Ось без
	 * неповиновённого вклада пропускается целиком (нативное потребление на
	 * traversal либо полное предотвращение). Запись без позиции резолвится по
	 * курсору момента применения. */
	if (wheel) {
		for (size_t i = 0; i < core->wheel_stage_count; i++) {
			const FormaWheelStage *s = &core->wheel_stage[i];
			float ax = has_x ? s->dx : 0.0f;
			float ay = has_y ? s->dy : 0.0f;
			if (ax == 0.0f && ay == 0.0f) continue;
			float px = s->has_position ? s->x : core->mouse_x;
			float py = s->has_position ? s->y : core->mouse_y;
			FormaNodeIndex node;
			FormaScrollState *state;
			if (!forma_scroll_route_resolve(window, tree, px, py, &node, &state)) continue;
			if (ax != 0.0f)
				forma_scroll_route_axis(tree, node, FORMA_SCROLL_X, state->step.x * -ax);
			if (ay != 0.0f)
				forma_scroll_route_axis(tree, node, FORMA_SCROLL_Y, state->step.y * -ay);
		}
		core->wheel_stage_count = 0;
		/* Feed-контур до K3: обнуление нужно не Forma (она берёт вклад из
		 * стаджа), а нативным потребителям колеса внутри Nuklear -
		 * popup-панелям со скроллингом и nk_do_edit, которые читают
		 * scroll_delta в overlay-проходе после того, как Forma применила
		 * свой вклад. */
		nk->input.mouse.scroll_delta.x = 0.0f;
		nk->input.mouse.scroll_delta.y = 0.0f;
	}

	/* Клавиатурная ветка применяется только когда предикат keys истинен
	 * (R02): text_edit_active и prevent_keyboard_scroll гасят её даже при
	 * одновременном wheel, а не только при вычислении флага. Цель - под
	 * курсором, как в legacy-пути. */
	if (!keys) return;
	FormaNodeIndex key_node;
	FormaScrollState *key_state;
	if (!forma_scroll_route_resolve(window, tree,
		core->mouse_x, core->mouse_y, &key_node, &key_state)) return;
	forma_scroll_route_apply_keys(tree, key_node, key_state, window->platform);
}

static bool forma_scroll_route_keys(const FormaWindow *window) {
	const FormaWindowScrollRouting *routing = &window->scroll_routing;
	const FormaPlatformWindow *pf = window->platform;
	/* default_prevented KEY_DOWN scroll-клавиши отменяют клавиатурную
	 * прокрутку этого кадра (0.9.1 §3); wheel предотвращается вычитанием
	 * вклада из стаджа неповиновённых событий. */
	return !routing->text_edit_active && !window->event_core.prevent_keyboard_scroll &&
		(forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_START) ||
		 forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_END) ||
		 forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_UP) ||
		 forma_platform_input_scroll_key_pressed(pf, FORMA_KEY_CLASS_SCROLL_DOWN));
}

void forma_scroll_route_apply(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk) return;

	bool wheel = forma_scroll_route_wheel_pending(window, NULL, NULL);
	bool keys = forma_scroll_route_keys(window);
	if (!wheel && !keys) return;

	/* Main-проход: цель разрешается после traversal - регионы кадра уже
	 * собраны, а overlay-регионы ещё не добавлены, поэтому блокировка
	 * overlay проверяется отдельно до разрешения цели. Курсор над overlay -
	 * событие остаётся необработанным для overlay-прохода. */
	if (forma_overlay_pointer_blocked(window, window->event_core.mouse_x, window->event_core.mouse_y)) return;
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

	bool wheel = forma_scroll_route_wheel_pending(window, NULL, NULL);
	bool keys = forma_scroll_route_keys(window);
	if (!wheel && !keys) return;
	if (!forma_overlay_pointer_blocked(window, window->event_core.mouse_x, window->event_core.mouse_y)) return;
	forma_scroll_route_dispatch(window, nk, wheel, keys);
}
