#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/events/forma_event_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/diag/forma_diag_internal.h"

#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/* EVT-28: dispatch кастует FormaHitTestKind -> FormaEventTargetKind
 * (handle_move/handle_button/wheel). Ассепты фиксируют выравнивание значений
 * enums: расхождение молча переназначило бы target_KIND доставки. */
_Static_assert((int)FORMA_HIT_TEST_NONE == (int)FORMA_EVENT_TARGET_NONE,
	"hit/event NONE alignment");
_Static_assert((int)FORMA_HIT_TEST_BLOCKED == (int)FORMA_EVENT_TARGET_BLOCKED,
	"hit/event BLOCKED alignment");
_Static_assert((int)FORMA_HIT_TEST_WIDGET == (int)FORMA_EVENT_TARGET_WIDGET,
	"hit/event WIDGET alignment");

/*
 * Event Core (этапы 3-5): RawEventBatch -> Target Resolution -> FormaEvent ->
 * Sink + подписки.
 *
 * Момент dispatch - начало кадра, после frame_begin и до traversal: цель
 * разрешается по закоммиченному дереву и регионам прошлого кадра, поэтому
 * конфликт "геометрия кадра N против колбэков кадра N" исключён. Один вызов
 * из forma_window_render на кадр гарантирует однократную обработку каждого
 * raw-события. Heap allocation на событие отсутствует: получатели получают
 * стековый FormaEvent.
 *
 * Семантика:
 * - hover ведётся только по WIDGET-целям; смена target на move порождает
 *   MOUSE_LEAVE (старый) и MOUSE_ENTER (новый); NONE и BLOCKED дают
 *   hover = 0. LEAVE адресует только живую цель (attached, видимую, не
 *   удаляемую): уничтоженный/скрытый виджет молча перестаёт быть hover.
 * - Зажатая кнопка на доступном виджете захватывает его (per-button слот):
 *   MOVE левой кнопки идут цели захвата, enter/leave заморожены; UP
 *   доставляется владельцу захвата независимо от положения курсора -
 *   завершение взаимодействия. Отпускание одной кнопки не трогает захват
 *   других. Смерть захваченного виджета снимает захват без
 *   перенаправления.
 * - Drag (этап 5): каждый захваченный слот ведёт собственное состояние
 *   (точка нажатия, порог FORMA_EVENT_DRAG_THRESHOLD, активность). MOVE
 *   обрабатывает машину состояний всех захваченных кнопок; у левой это
 *   происходит на пути к цели захвата, у остальных - параллельно
 *   геометрической маршрутизации hover. DRAG_START один раз за жест,
 *   DRAG_MOVE на каждое движение после старта, DRAG_END раньше MOUSE_UP.
 *   Отключение владельца отменяет drag без callback и без возобновления до
 *   нового MOUSE_DOWN; смерть - вместе с захватом.
 * - Wheel - уведомление; target резолвится hit-тестом по последней
 *   известной позиции курсора (обновляется каждым MOVE), а не по
 *   запомненному hover: контент под курсором мог измениться между кадрами.
 *   Overlay даёт BLOCKED, позиция неизвестна - NONE. Изменение scroll
 *   offset выполняет только существующий scroll routing.
 * - Клавиатура - window-level: доставляется sink и window-подпискам
 *   (forma_window_on). Фокус (0.9.1 §4): валидация и adoption в начале
 *   dispatch; Tab/Shift+Tab двигают фокус по порядку traversal кадра
 *   (не отменяется default_prevented); Enter/Space активирует focused
 *   виджет через klass->activate, если не prevent и не активен текстовый
 *   ввод прошлого кадра; PageUp/PageDown/Home/End при prevent дают
 *   prevent_keyboard_scroll для scroll routing.
 * - handled (0.9.1 §3): подписчик останавливает доставку оставшимся
 *   подписчикам своего уровня; на другой уровень и built-in действия не
 *   влияет. default_prevented: предотвращение built-in действия -
 *   prevent_press/prevent_release per-button (гейты forma_widget_input_
 *   allowed/release_allowed и scrollbar press-intercept), prevent_wheel
 *   (вклад события вычитается из scroll_delta - нативные группы тоже не
 *   скроллят), prevent_keyboard_scroll (scroll routing подавляет
 *   PageUp/PageDown/Home/End кадра). Внутреннее потребление ввода Nuklear
 *   при pump (текст в активный edit, курсор edit, popup scroll) не
 *   подчиняется prevent_default.
 * - Window-level типы (KEY_*, TEXT_INPUT, WINDOW_FOCUS, WINDOW_RESIZED,
 *   WINDOW_CLOSE_REQUESTED) доставляются sink и window-подпискам;
 *   widget-level типы - sink и подпискам цели. Смешение уровней
 *   отклоняется в forma_widget_on / forma_window_on.
 * - Потеря фокуса окна сбрасывает hover, захваты и drag-состояния без
 *   эмиссии; widget-фокус сохраняется (восстанавливается на refocus).
 * - Доставка: sink первым, затем подписки уровня в порядке регистрации;
 *   disabled-цели не получают подписок. Отписка в callback откладывается
 *   до конца кадра, добавленная подписка не получает текущее событие.
 */

void forma_event_core_init(FormaEventCore *core) {
	if (!core) return;
	core->hover = 0;
	for (size_t i = 0; i < FORMA_EVENT_MOUSE_BUTTON_COUNT; i++) {
		core->press_capture[i] = 0;
		core->drag[i] = (FormaEventDragState){0};
		core->prevent_press[i] = false;
		core->prevent_release[i] = false;
		core->frame_press_blocked[i] = false;
		core->frame_release_blocked[i] = false;
		core->press_edge_count[i] = 0;
		core->release_edge_count[i] = 0;
	}
	core->prevent_wheel = false;
	core->prevent_keyboard_scroll = false;
	core->prevent_close = false;
	core->wheel_stage_count = 0;
	core->edges_superseded = 0;
	core->window_subscriptions = NULL;
	core->window_subscription_count = 0;
	core->window_subscription_capacity = 0;
	core->window_subs_dirty = false;
	core->observers = NULL;
	core->observer_count = 0;
	core->observer_capacity = 0;
	core->observers_dirty = false;
	core->mouse_x = 0.0f;
	core->mouse_y = 0.0f;
	core->mouse_seen = false;
	core->dispatching = false;
	core->batch_oom_reported = false;
	core->widget_release_epoch = 0;
	core->dirty_widgets = NULL;
	core->dirty_count = 0;
	core->dirty_capacity = 0;
	core->next_subscription_id = 1;
	core->sink = NULL;
	core->sink_userdata = NULL;
}

bool forma_event_type_is_window_level(FormaEventType type) {
	switch (type) {
		case FORMA_EVENT_KEY_DOWN:
		case FORMA_EVENT_KEY_UP:
		case FORMA_EVENT_TEXT_INPUT:
		case FORMA_EVENT_WINDOW_FOCUS:
		case FORMA_EVENT_WINDOW_RESIZED:
		case FORMA_EVENT_WINDOW_CLOSE_REQUESTED:
		case FORMA_EVENT_DROP_FILE:
		case FORMA_EVENT_DROP_TEXT:
		case FORMA_EVENT_WINDOW_MINIMIZED:
		case FORMA_EVENT_WINDOW_MAXIMIZED:
		case FORMA_EVENT_WINDOW_RESTORED:
			return true;
		default:
			return false;
	}
}

/*
 * EVT-30: единая матрица типов. KEY_DOWN/KEY_UP/TEXT_INPUT адресуют окно
 * (target NONE, window-подписки + sink), но дополнительно доходят до
 * widget-подписок виджета с keyboard-фокусом: окно принимает ввод целиком,
 * фокусированный виджет - свою копию после window-уровня. Остальные
 * window-level типы (WINDOW_*, DROP_*) на widget-уровень не опускаются.
 */
bool forma_event_type_focused_widget_delivery(FormaEventType type) {
	switch (type) {
		case FORMA_EVENT_KEY_DOWN:
		case FORMA_EVENT_KEY_UP:
		case FORMA_EVENT_TEXT_INPUT:
			return true;
		default:
			return false;
	}
}

bool forma_event_window_on(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata, FormaSubscription *out_id) {
	if (!window || window->destroy_pending || !callback) return false;
	if (!forma_event_type_is_window_level(type)) return false;
	FormaEventCore *core = &window->event_core;
	if (core->window_subscription_count == core->window_subscription_capacity) {
		size_t capacity = core->window_subscription_capacity ? core->window_subscription_capacity * 2 : 8;
		if (capacity > (size_t)-1 / sizeof(*core->window_subscriptions)) return false;
		void *(*alloc_fn)(void *, size_t) = forma_widget_subscription_alloc_hook ? forma_widget_subscription_alloc_hook : realloc;
		FormaEventSubscriptionEntry *grown = alloc_fn(core->window_subscriptions, capacity * sizeof(*grown));
		if (!grown) return false;
		core->window_subscriptions = grown;
		core->window_subscription_capacity = capacity;
	}
	FormaEventSubscriptionEntry *entry = &core->window_subscriptions[core->window_subscription_count++];
	entry->type = type;
	entry->id = core->next_subscription_id++;
	entry->callback = callback;
	entry->userdata = userdata;
	entry->pending_remove = false;
	if (out_id) *out_id = entry->id;
	return true;
}

bool forma_event_window_off(FormaWindow *window, FormaSubscription id) {
	if (!window || !id) return false;
	FormaEventCore *core = &window->event_core;
	for (size_t i = 0; i < core->window_subscription_count; i++) {
		FormaEventSubscriptionEntry *entry = &core->window_subscriptions[i];
		if (entry->id != id || entry->pending_remove) continue;
		if (core->dispatching) {
			/* Отписка во время доставки откладывается до конца dispatch. */
			entry->pending_remove = true;
			core->window_subs_dirty = true;
			return true;
		}
		memmove(&core->window_subscriptions[i], &core->window_subscriptions[i + 1],
			(core->window_subscription_count - i - 1) * sizeof(*entry));
		core->window_subscription_count--;
		return true;
	}
	return false;
}

void forma_event_window_clear(FormaWindow *window) {
	if (!window) return;
	FormaEventCore *core = &window->event_core;
	free(core->window_subscriptions);
	core->window_subscriptions = NULL;
	core->window_subscription_count = 0;
	core->window_subscription_capacity = 0;
	core->window_subs_dirty = false;
	free(core->observers);
	core->observers = NULL;
	core->observer_count = 0;
	core->observer_capacity = 0;
	core->observers_dirty = false;
}

bool forma_event_core_observer_add(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata) {
	if (!window || window->destroy_pending || !callback) return false;
	FormaEventCore *core = &window->event_core;
	if (core->observer_count == core->observer_capacity) {
		size_t capacity = core->observer_capacity ? core->observer_capacity * 2 : 4;
		if (capacity > (size_t)-1 / sizeof(*core->observers)) return false;
		void *(*alloc_fn)(void *, size_t) = forma_widget_subscription_alloc_hook ? forma_widget_subscription_alloc_hook : realloc;
		FormaEventObserverEntry *grown = alloc_fn(core->observers, capacity * sizeof(*grown));
		if (!grown) return false;
		core->observers = grown;
		core->observer_capacity = capacity;
	}
	FormaEventObserverEntry *entry = &core->observers[core->observer_count++];
	entry->type = type;
	entry->callback = callback;
	entry->userdata = userdata;
	entry->pending_remove = false;
	return true;
}

void forma_event_core_observer_remove(FormaWindow *window, FormaEventCallbackFn callback, void *userdata) {
	if (!window) return;
	FormaEventCore *core = &window->event_core;
	for (size_t i = 0; i < core->observer_count; i++) {
		FormaEventObserverEntry *entry = &core->observers[i];
		if (entry->pending_remove || entry->callback != callback || entry->userdata != userdata) continue;
		if (core->dispatching) {
			/* Снятие во время доставки откладывается до конца dispatch:
			 * callback с этим userdata уже не вызывается. */
			entry->pending_remove = true;
			core->observers_dirty = true;
			return;
		}
		memmove(&core->observers[i], &core->observers[i + 1],
			(core->observer_count - i - 1) * sizeof(*entry));
		core->observer_count--;
		return;
	}
}

void forma_event_core_set_sink(FormaWindow *window, FormaEventSinkFn sink, void *userdata) {
	if (!window) return;
	window->event_core.sink = sink;
	window->event_core.sink_userdata = userdata;
}

bool forma_event_core_dirty_add(FormaWindow *window, FormaWidget *widget) {
	FormaEventCore *core = &window->event_core;
	for (size_t i = 0; i < core->dirty_count; i++)
		if (core->dirty_widgets[i] == widget) return true;
	if (core->dirty_count == core->dirty_capacity) {
		size_t capacity = core->dirty_capacity ? core->dirty_capacity * 2 : 8;
		FormaWidget **grown = realloc(core->dirty_widgets, capacity * sizeof(*grown));
		if (!grown) {
			/* OOM dirty-списка: пометка pending_remove сохраняется, уплотнение
			 * этого виджета не выполняется до конца его жизни. Корректность
			 * доставки не нарушается, подписки освобождаются при destroy. */
			return false;
		}
		core->dirty_widgets = grown;
		core->dirty_capacity = capacity;
	}
	core->dirty_widgets[core->dirty_count++] = widget;
	return true;
}

void forma_event_core_dirty_forget(FormaWindow *window, const FormaWidget *widget) {
	FormaEventCore *core = &window->event_core;
	for (size_t i = 0; i < core->dirty_count; i++) {
		if (core->dirty_widgets[i] != widget) continue;
		core->dirty_widgets[i] = core->dirty_widgets[--core->dirty_count];
		return;
	}
}

/* Уплотняет массивы подписок dirty-виджетов, window-подписок и наблюдателей,
 * сохраняя порядок регистрации. */
static void forma_event_core_sweep(FormaWindow *window) {
	FormaEventCore *core = &window->event_core;
	for (size_t d = 0; d < core->dirty_count; d++) {
		FormaWidget *widget = core->dirty_widgets[d];
		size_t out = 0;
		for (size_t i = 0; i < widget->subscription_count; i++) {
			if (widget->subscriptions[i].pending_remove) continue;
			if (out != i) widget->subscriptions[out] = widget->subscriptions[i];
			out++;
		}
		widget->subscription_count = out;
	}
	core->dirty_count = 0;

	if (core->window_subs_dirty) {
		size_t out = 0;
		for (size_t i = 0; i < core->window_subscription_count; i++) {
			if (core->window_subscriptions[i].pending_remove) continue;
			if (out != i) core->window_subscriptions[out] = core->window_subscriptions[i];
			out++;
		}
		core->window_subscription_count = out;
		core->window_subs_dirty = false;
	}

	if (core->observers_dirty) {
		size_t out = 0;
		for (size_t i = 0; i < core->observer_count; i++) {
			if (core->observers[i].pending_remove) continue;
			if (out != i) core->observers[out] = core->observers[i];
			out++;
		}
		core->observer_count = out;
		core->observers_dirty = false;
	}
}

/*
 * Единая точка доставки: sink (диагностика, все события), затем внутренние
 * наблюдатели фреймворка, затем подписки уровня события - window-level
 * типы получают window-подписки, widget-level - подписки WIDGET-цели.
 * Наблюдатели получают событие до подписок и независимо от цели (фон,
 * BLOCKED): handled наблюдателя останавливает всю дальнейшую доставку.
 * disabled-цель не получает подписок. Копия подписки кладётся на стек
 * перед вызовом: callback может добавить подписку (realloc сдвинет массив)
 * или отписать любую, включая текущую. handled - подписчик останавливает
 * доставку оставшимся подписчикам своего уровня.
 */
static void forma_event_emit(FormaWindow *window, FormaEvent *event) {
	FormaEventCore *core = &window->event_core;
	/* P12: доставка события могла изменить состояние UI в колбэках -
	 * следующий кадр обязателен. */
	window->needs_render = true;
	/* MEM-03: цель widget-level доставки может быть освобождена любым колбэком
	 * этой же доставки - наблюдателем, подписчиком другого виджета, ре-баундом
	 * или вложенным dispatch (callback -> forma_window_render другого окна).
	 * Указатель цели переживает освобождение только как ObjectId: id
	 * процесс-уникален и не переиспользуется, живость проверяется индексом
	 * дерева. Идентификатор читается до первого колбэка. */
	FormaWidget *target = NULL;
	FormaObjectId target_id = 0;
	/* EVT-30: для KEY/TEXT цель несёт сфокусированный виджет при
	 * target_kind==NONE (window-level тип сохранён), поэтому захват цели
	 * не требует WIDGET-вида для этих типов. */
	bool widget_target = event->target &&
		(forma_event_type_focused_widget_delivery(event->type) ||
			(event->target_kind == FORMA_EVENT_TARGET_WIDGET && !forma_event_type_is_window_level(event->type)));
	if (widget_target) {
		target = event->target;
		target_id = forma_object_id(&target->object);
	}
	uint64_t epoch = core->widget_release_epoch;
	if (core->sink) core->sink(event, core->sink_userdata);

	if (core->observer_count) {
		size_t snapshot = core->observer_count;
		for (size_t i = 0; i < snapshot; i++) {
			FormaEventObserverEntry entry = core->observers[i];
			if (entry.pending_remove || entry.type != event->type) continue;
			entry.callback(event, entry.userdata);
			if (event->handled) break;
		}
		if (event->handled) return;
	}

	if (forma_event_type_is_window_level(event->type)) {
		size_t snapshot = core->window_subscription_count;
		for (size_t i = 0; i < snapshot; i++) {
			FormaEventSubscriptionEntry entry = core->window_subscriptions[i];
			if (entry.pending_remove || entry.type != event->type) continue;
			entry.callback(event, entry.userdata);
			if (event->handled) break;
		}
		/* EVT-30: handled на window-уровне останавливает и fan-out
		 * фокус-виджету (тот же контракт остановки, что для наблюдателей);
		 * клавиатура/текст, не разобранные window-уровнем, уходят
		 * сфокусированному виджету; остальные window-level типы на этом
		 * заканчиваются. */
		if (event->handled) return;
		if (!forma_event_type_focused_widget_delivery(event->type)) return;
	}

	if (!target || !event->target_enabled) return;
	/* Колбэки более высоких уровней (sink, наблюдатели, window-подписки)
	 * могли освободить цель: до чтения её массива подписок - проверка
	 * живости по индексу дерева. */
	if (core->widget_release_epoch != epoch &&
		forma_tree_find(&window->tree, target_id) == FORMA_NODE_INVALID) return;
	size_t snapshot = target->subscription_count;
	for (size_t i = 0; i < snapshot; i++) {
		FormaEventSubscriptionEntry entry = target->subscriptions[i];
		if (entry.pending_remove || entry.type != event->type) continue;
		entry.callback(event, entry.userdata);
		if (event->handled) break;
		if (core->widget_release_epoch == epoch) continue;
		/* Цель освобождена колбэком: оставшиеся подписчики не вызываются. */
		if (forma_tree_find(&window->tree, target_id) == FORMA_NODE_INVALID) break;
		epoch = core->widget_release_epoch;
	}
}

static FormaWidget *forma_event_widget_by_id(FormaWindow *window, FormaObjectId id) {
	FormaNodeIndex node = forma_tree_find(&window->tree, id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, node);
}

bool forma_event_widget_enabled(const FormaWidget *widget) {
	return !widget->klass || !widget->klass->is_enabled || widget->klass->is_enabled(widget);
}

static bool forma_event_button_capturable(int button) {
	return button >= FORMA_EVENT_MOUSE_BUTTON_LEFT && button <= FORMA_EVENT_MOUSE_BUTTON_COUNT;
}

static bool forma_event_capture_alive(FormaWindow *window, int button) {
	FormaEventCore *core = &window->event_core;
	FormaObjectId capture = core->press_capture[button - 1];
	if (!capture) return false;
	/* Удаление/скрытие захваченного виджета колбэком прошлого кадра снимает
	 * захват; возврат к геометрической семантике без перенаправления. Drag
	 * отменяется вместе с захватом, без DRAG_END по невалидной цели. */
	if (!forma_window_widget_valid(window, capture)) {
		core->press_capture[button - 1] = 0;
		core->drag[button - 1] = (FormaEventDragState){0};
		return false;
	}
	return true;
}

static void forma_event_send(FormaWindow *window, FormaEventType type,
	FormaEventTargetKind kind, FormaWidget *target, bool enabled) {
	FormaEvent event;
	/* ENTER/LEAVE не несут payload: union остаётся незаполненным. */
	event.type = type;
	event.target_kind = kind;
	event.target = target;
	event.target_enabled = enabled;
	event.handled = false;
	event.default_prevented = false;
	forma_event_emit(window, &event);
}

static void forma_event_send_move(FormaWindow *window, FormaEventTargetKind kind,
	FormaWidget *target, bool enabled, float x, float y) {
	FormaEvent event;
	event.type = FORMA_EVENT_MOUSE_MOVE;
	event.target_kind = kind;
	event.target = target;
	event.target_enabled = enabled;
	event.handled = false;
	event.default_prevented = false;
	event.as.mouse_move.x = x;
	event.as.mouse_move.y = y;
	forma_event_emit(window, &event);
}

static FormaEvent forma_event_send_button(FormaWindow *window, FormaEventType type,
	FormaEventTargetKind kind, FormaWidget *target, bool enabled,
	int button, float x, float y, unsigned clicks) {
	FormaEvent event;
	event.type = type;
	event.target_kind = kind;
	event.target = target;
	event.target_enabled = enabled;
	event.handled = false;
	event.default_prevented = false;
	event.as.mouse_button.button = button;
	event.as.mouse_button.x = x;
	event.as.mouse_button.y = y;
	event.as.mouse_button.clicks = clicks;
	forma_event_emit(window, &event);
	return event;
}

static FormaEvent forma_event_send_key(FormaWindow *window, FormaEventType type, const FormaRawEvent *raw) {
	FormaEvent event;
	event.type = type;
	/* EVT-30: target разрешается на момент доставки (dispatch — начало кадра,
	 * до traversal), но публичная семантика окна сохраняется: kind остаётся
	 * NONE — WIDGET здесь только для widget-веера emit. */
	FormaWidget *focus = forma_focus_get_widget(window);
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = focus;
	event.target_enabled = focus ? forma_event_widget_enabled(focus) : true;
	event.handled = false;
	event.default_prevented = false;
	event.as.key.keycode = raw->as.key.keycode;
	event.as.key.scancode = raw->as.key.scancode;
	event.as.key.mods = raw->as.key.mods;
	event.as.key.down = raw->as.key.down;
	event.as.key.repeat = raw->as.key.repeat;
	forma_event_emit(window, &event);
	return event;
}

static void forma_event_send_focus(FormaWindow *window, bool gained) {
	FormaEvent event;
	event.type = FORMA_EVENT_WINDOW_FOCUS;
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = NULL;
	event.target_enabled = true;
	event.handled = false;
	event.default_prevented = false;
	event.as.window_focus.gained = gained;
	forma_event_emit(window, &event);
}

static FormaEvent forma_event_send_text_input(FormaWindow *window, const FormaRawEvent *raw) {
	FormaEvent event;
	event.type = FORMA_EVENT_TEXT_INPUT;
	/* EVT-30: см. forma_event_send_key — kind NONE, target = фокус для widget-веера. */
	FormaWidget *focus = forma_focus_get_widget(window);
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = focus;
	event.target_enabled = focus ? forma_event_widget_enabled(focus) : true;
	event.handled = false;
	event.default_prevented = false;
	event.as.text_input.text = raw->as.text_input.length ? raw->as.text_input.text : "";
	event.as.text_input.length = raw->as.text_input.length;
	forma_event_emit(window, &event);
	return event;
}

static void forma_event_send_window_resized(FormaWindow *window, const FormaRawEvent *raw) {
	FormaEvent event;
	event.type = FORMA_EVENT_WINDOW_RESIZED;
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = NULL;
	event.target_enabled = true;
	event.handled = false;
	event.default_prevented = false;
	event.as.window_resized.width = raw->as.window_resized.width;
	event.as.window_resized.height = raw->as.window_resized.height;
	forma_event_emit(window, &event);
}

/* Drop (DROP_FILE/DROP_TEXT): строка принадлежит кадровому хранилищу
 * платформы и валидна до следующего frame_begin - тот же контракт
 * callback-local, что у TEXT_INPUT. Built-in действия нет: prevent
 * не имеет эффекта. */
static void forma_event_send_drop(FormaWindow *window, FormaEventType type, const FormaRawEvent *raw) {
	FormaEvent event;
	event.type = type;
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = NULL;
	event.target_enabled = true;
	event.handled = false;
	event.default_prevented = false;
	event.as.drop.data = raw->as.drop.data ? raw->as.drop.data : "";
	event.as.drop.x = raw->as.drop.x;
	event.as.drop.y = raw->as.drop.y;
	forma_event_emit(window, &event);
}

static FormaEvent forma_event_send_close_requested(FormaWindow *window) {
	FormaEvent event;
	event.type = FORMA_EVENT_WINDOW_CLOSE_REQUESTED;
	event.target_kind = FORMA_EVENT_TARGET_NONE;
	event.target = NULL;
	event.target_enabled = true;
	event.handled = false;
	event.default_prevented = false;
	forma_event_emit(window, &event);
	return event;
}

static void forma_event_send_drag(FormaWindow *window, FormaEventType type, FormaWidget *target,
	int button, float x, float y, float start_x, float start_y, float last_dx, float last_dy) {
	FormaEvent event;
	event.type = type;
	event.target_kind = FORMA_EVENT_TARGET_WIDGET;
	event.target = target;
	event.target_enabled = true;
	event.handled = false;
	event.default_prevented = false;
	event.as.drag.button = button;
	event.as.drag.x = x;
	event.as.drag.y = y;
	event.as.drag.start_x = start_x;
	event.as.drag.start_y = start_y;
	event.as.drag.dx = x - start_x;
	event.as.drag.dy = y - start_y;
	event.as.drag.last_dx = last_dx;
	event.as.drag.last_dy = last_dy;
	forma_event_emit(window, &event);
}

/*
 * Машина состояний drag: выполняется на каждом MOVE для всех захваченных
 * кнопок независимо от маршрута самого MOVE (левая замораживает hover,
 * остальные маршрутизируются геометрически - drag от этого не зависит).
 * Порог - евклидово расстояние от точки нажатия, строгое превышение.
 * Отключение владельца отменяет drag без callback; отменённый жест не
 * возобновляется до нового MOUSE_DOWN - ни продолжением, ни повторным
 * DRAG_START, каким бы далёким ни был указатель. Смерть/скрытие/pending-delete
 * владельца снимают весь захват вместе с drag (forma_event_capture_alive).
 */
static void forma_event_drag_step(FormaWindow *window, float x, float y) {
	FormaEventCore *core = &window->event_core;
	for (int button = 1; button <= FORMA_EVENT_MOUSE_BUTTON_COUNT; button++) {
		if (!forma_event_capture_alive(window, button)) continue;
		FormaEventDragState *state = &core->drag[button - 1];
		FormaWidget *owner = forma_event_widget_by_id(window, core->press_capture[button - 1]);
		if (!owner || !forma_event_widget_enabled(owner)) {
			state->dragging = false;
			state->cancelled = true;
			continue;
		}
		if (state->cancelled) continue;
		float dx = x - state->press_x;
		float dy = y - state->press_y;
		if (!state->dragging) {
			const float threshold = FORMA_EVENT_DRAG_THRESHOLD;
			if (dx * dx + dy * dy <= threshold * threshold) continue;
			state->dragging = true;
			state->last_x = x;
			state->last_y = y;
			forma_event_send_drag(window, FORMA_EVENT_DRAG_START, owner, button, x, y,
				state->press_x, state->press_y, 0.0f, 0.0f);
			continue;
		}
		float last_dx = x - state->last_x;
		float last_dy = y - state->last_y;
		if (last_dx == 0.0f && last_dy == 0.0f) continue;
		state->last_x = x;
		state->last_y = y;
		forma_event_send_drag(window, FORMA_EVENT_DRAG_MOVE, owner, button, x, y,
			state->press_x, state->press_y, last_dx, last_dy);
	}
}

static void forma_event_clear_hover(FormaWindow *window) {
	FormaEventCore *core = &window->event_core;
	/* LEAVE адресует только живую цель: уничтоженный/скрытый виджет молча
	 * перестаёт быть hover, его callback не вызывается. enabled - фактическое
	 * состояние цели: подписки disabled-виджета не получают и LEAVE. */
	if (core->hover && forma_window_widget_valid(window, core->hover)) {
		FormaWidget *target = forma_event_widget_by_id(window, core->hover);
		forma_event_send(window, FORMA_EVENT_MOUSE_LEAVE, FORMA_EVENT_TARGET_WIDGET,
			target, forma_event_widget_enabled(target));
	}
	core->hover = 0;
}

static void forma_event_handle_move(FormaWindow *window, float x, float y) {
	FormaEventCore *core = &window->event_core;
	core->mouse_x = x;
	core->mouse_y = y;
	core->mouse_seen = true;
	FormaHitTestTarget hit = forma_window_hit_test(window, x, y);

	/* Drag левой кнопки замораживает hover: MOVE идут цели захвата,
	 * доступность читается на момент dispatch. */
	if (forma_event_capture_alive(window, FORMA_EVENT_MOUSE_BUTTON_LEFT)) {
		FormaWidget *target = forma_event_widget_by_id(window, core->press_capture[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]);
		forma_event_send_move(window, FORMA_EVENT_TARGET_WIDGET, target,
			forma_event_widget_enabled(target), x, y);
	} else {
		FormaObjectId effective = hit.kind == FORMA_HIT_TEST_WIDGET ? hit.id : 0;
		if (effective != core->hover) {
			forma_event_clear_hover(window);
			core->hover = effective;
			if (effective)
				forma_event_send(window, FORMA_EVENT_MOUSE_ENTER, FORMA_EVENT_TARGET_WIDGET,
					forma_event_widget_by_id(window, effective), hit.enabled);
		}
		forma_event_send_move(window, hit.kind == FORMA_HIT_TEST_WIDGET ? FORMA_EVENT_TARGET_WIDGET : (FormaEventTargetKind)hit.kind,
			effective ? forma_event_widget_by_id(window, effective) : NULL, hit.enabled, x, y);
	}

	/* Машина drag идёт после маршрутизации MOVE: факт позиции доставлен,
	 * затем производные DRAG_* события того же движения. */
	forma_event_drag_step(window, x, y);
}

static void forma_event_handle_button(FormaWindow *window, const FormaRawEvent *raw, bool down) {
	FormaEventCore *core = &window->event_core;
	int button = raw->as.mouse_button.button;
	float x = raw->as.mouse_button.x;
	float y = raw->as.mouse_button.y;
	unsigned clicks = raw->as.mouse_button.clicks;

	/* DOWN/UP несут актуальные координаты курсора: без предшествующего MOVE
	 * (окно открыто под курсором, перенос окна X11 под неподвижным
	 * указателем) позиция оставалась бы от последнего движения, и wheel
	 * hit-тест маршрутизировал бы по устаревшей точке или NONE. Hover
	 * подписчиков (ENTER/LEAVE/MOVE) остаётся motion-управляемым. */
	core->mouse_x = x;
	core->mouse_y = y;
	core->mouse_seen = true;

	FormaHitTestTarget hit = forma_window_hit_test(window, x, y);
	/* EVT-13: WM забирает press на draggable-полосе титлбара и на полосе
	 * resize (нативный move/resize стартует без нашего ведома) - точка
	 * трактуется как BLOCKED: built-in-виджеты под ней не активируются
	 * параллельно с жестом оконного менеджера (двойное потребление),
	 * захват не берётся (UP придёт в координатах смещённого окна).
	 * prevent_press - тот же пофреймный предикат, что у подписантского
	 * default_prevented: гасит и nk-пути (scrollbar press_intercept),
	 * куда frame_press_blocked не доходит. Композиция hit-регионов и
	 * контракт .draggable не изменены. */
	if (down && button == FORMA_EVENT_MOUSE_BUTTON_LEFT && window->platform &&
		forma_platform_os_captures_press(window->platform, x, y)) {
		hit = (FormaHitTestTarget){ .kind = FORMA_HIT_TEST_BLOCKED, .id = 0, .enabled = false };
		core->prevent_press[button - 1] = true;
	}
	FormaEventTargetKind kind = hit.kind == FORMA_HIT_TEST_WIDGET ? FORMA_EVENT_TARGET_WIDGET : (FormaEventTargetKind)hit.kind;
	FormaWidget *target = hit.kind == FORMA_HIT_TEST_WIDGET ? forma_event_widget_by_id(window, hit.id) : NULL;

	if (!down) {
		/* Гейт release-активации (forma_widget_input_release_allowed)
		 * сверяет виджет с владельцем доставки UP этого кадра: capture
		 * owner или геометрическая цель - то же, кому UP доставлен.
		 * BLOCKED-точка (щит, подложка панели) отдельно запрещает
		 * release-пути всем виджетам. */
		if (forma_event_button_capturable(button)) {
			core->frame_release_owner[button - 1] = forma_event_capture_alive(window, button)
				? core->press_capture[button - 1]
				: (hit.kind == FORMA_HIT_TEST_WIDGET ? hit.id : 0);
			core->frame_release_blocked[button - 1] = kind == FORMA_EVENT_TARGET_BLOCKED;
			/* EVT-03: второй и последующие UP-edge той же кнопки замещают
			 * владельца предыдущего - факт считается, цель остаётся last-wins. */
			if (core->release_edge_count[button - 1]) core->edges_superseded++;
			if (core->release_edge_count[button - 1] < 255) core->release_edge_count[button - 1]++;
		}
		/* UP: владелец захвата получает завершение взаимодействия, даже если
		 * курсор ушёл с виджета. Отпускание одной кнопки не трогает захват
		 * других; смерть захвата - геометрический UP без перенаправления.
		 * Активный drag завершается DRAG_END'ом тому же владельцу раньше
		 * MOUSE_UP: к моменту UP подписчики уже видят завершение жеста
		 * (click и drag различаются без собственного состояния). */
		if (forma_event_button_capturable(button) && forma_event_capture_alive(window, button)) {
			FormaWidget *owner = forma_event_widget_by_id(window, core->press_capture[button - 1]);
			FormaEventDragState *state = &core->drag[button - 1];
			/* Отключение владельца отменяет drag без DRAG_END; MOUSE_UP
			 * доставляется как раньше. */
			if (state->dragging && forma_event_widget_enabled(owner))
				forma_event_send_drag(window, FORMA_EVENT_DRAG_END, owner, button, x, y,
					state->press_x, state->press_y, x - state->last_x, y - state->last_y);
			core->press_capture[button - 1] = 0;
			core->drag[button - 1] = (FormaEventDragState){0};
			FormaEvent up_event = forma_event_send_button(window, FORMA_EVENT_MOUSE_UP, FORMA_EVENT_TARGET_WIDGET, owner,
				forma_event_widget_enabled(owner), button, x, y, clicks);
			if (up_event.default_prevented && forma_event_button_capturable(button))
				core->prevent_release[button - 1] = true;
			return;
		}
		FormaEvent up_event = forma_event_send_button(window, FORMA_EVENT_MOUSE_UP, kind, target, hit.enabled, button, x, y, clicks);
		if (up_event.default_prevented && forma_event_button_capturable(button))
			core->prevent_release[button - 1] = true;
		return;
	}

	/* Гейт press-активации (forma_widget_input_allowed) сверяет виджет с
	 * целью DOWN-edge этого кадра. Записывается независимо от enabled:
	 * disabled верхняя цель тоже блокирует виджеты под ней. BLOCKED-точка
	 * (щит модальности, подложка панели) отдельно запрещает press-пути
	 * всем виджетам кадра. */
	if (forma_event_button_capturable(button)) {
		core->frame_press_target[button - 1] = hit.kind == FORMA_HIT_TEST_WIDGET ? hit.id : 0;
		core->frame_press_blocked[button - 1] = kind == FORMA_EVENT_TARGET_BLOCKED;
		/* EVT-03: второй и последующие DOWN-edge той же кнопки замещают цель
		 * предыдущего (last-wins) - факт считается в журнал кадра. */
		if (core->press_edge_count[button - 1]) core->edges_superseded++;
		if (core->press_edge_count[button - 1] < 255) core->press_edge_count[button - 1]++;
		/* K1/WP2d: точка того события, ребром которого является DOWN (см.
		 * FormaEventCore::press_x) — из неё Forma решает, какую панель
		 * поднять. Пишется до доставки: колбэк может уничтожить виджет. */
		core->press_x[button - 1] = x;
		core->press_y[button - 1] = y;
	}

	FormaEvent down_event = forma_event_send_button(window, FORMA_EVENT_MOUSE_DOWN, kind, target, hit.enabled, button, x, y, clicks);
	if (down_event.default_prevented && forma_event_button_capturable(button))
		core->prevent_press[button - 1] = true;
	/* Double-click выводится из счётчика SDL и следует за MOUSE_DOWN. */
	if (clicks >= 2)
		forma_event_send_button(window, FORMA_EVENT_MOUSE_DOUBLE_CLICK, kind, target, hit.enabled, button, x, y, clicks);

	if (forma_event_button_capturable(button) && hit.kind == FORMA_HIT_TEST_WIDGET && hit.enabled) {
		core->press_capture[button - 1] = hit.id;
		/* Новый жест: точка нажатия - координаты DOWN; защитный сброс
		 * состояния слота (UP мог быть пропущен из-за OOM/потери фокуса -
		 * эти пути чистят сами, но DOWN определяет жест заново). */
		core->drag[button - 1] = (FormaEventDragState){
			.press_x = x, .press_y = y, .last_x = x, .last_y = y, .dragging = false
		};
	} else if (forma_event_button_capturable(button)) {
		/* EVT-14: DOWN, не берущий захват (фон, disabled-цель, BLOCKED),
		 * закрывает старый жест этой кнопки. UP, потерянный на смерти
		 * владельца (геометрический UP-путь слот не чистит), иначе оставлял
		 * бы висячий захват: MOVE/UP нового жеста ре-таргетились бы на
		 * владельца прошлого. Отмена без DRAG_END - тот же прецедент, что
		 * отключение владельца на UP. */
		core->press_capture[button - 1] = 0;
		core->drag[button - 1] = (FormaEventDragState){0};
	}
}

/* EVT-04: стаджинг неповиновённого вклада колеса (dx/dy - уже с flipped).
 * has_position=false - target резолвится по курсору в момент применения.
 * Переполнение мягкого капа сливается в последнюю запись: суммы дельт
 * сохраняются (Q8), теряется только position granularity хвоста. */
static void forma_event_stage_wheel(FormaEventCore *core, bool has_position,
	float x, float y, float dx, float dy) {
	if (dx == 0.0f && dy == 0.0f) return;
	if (core->wheel_stage_count >= FORMA_WHEEL_STAGE_MAX) {
		FormaWheelStage *last = &core->wheel_stage[core->wheel_stage_count - 1];
		last->dx += dx;
		last->dy += dy;
		return;
	}
	FormaWheelStage *slot = &core->wheel_stage[core->wheel_stage_count++];
	slot->x = x;
	slot->y = y;
	slot->dx = dx;
	slot->dy = dy;
	slot->has_position = has_position;
}

void forma_event_core_dispatch(FormaWindow *window, struct nk_context *nk) {
	if (!window || window->destroy_pending) return;
	FormaEventCore *core = &window->event_core;

	for (size_t i = 0; i < FORMA_EVENT_MOUSE_BUTTON_COUNT; i++) {
		core->frame_press_target[i] = 0;
		core->frame_release_owner[i] = 0;
		core->prevent_press[i] = false;
		core->prevent_release[i] = false;
		core->frame_press_blocked[i] = false;
		core->frame_release_blocked[i] = false;
		core->press_edge_count[i] = 0;
		core->release_edge_count[i] = 0;
	}
	core->prevent_wheel = false;
	core->prevent_keyboard_scroll = false;
	core->prevent_close = false;
	core->wheel_stage_count = 0; /* EVT-04: пофайловый стаджинг колеса кадра */
	core->edges_superseded = 0;  /* EVT-03: счётчик замещённых edge'ов кадра */

	/*
	 * Нативное потребление текста (0.9.1 §1): очередь текста Nuklear кадра
	 * собирается в хвосте dispatch из staged событий платформы. Разрешения
	 * индексируют captured-записи (порядок совпадает с raw-снапшотом);
	 * captured-записей больше FORMA_TEXT_STAGE_MAX не бывает (стейджинг
	 * платформы режет раньше), но при расхождении prevent нативной вставки
	 * за кадр отключается (feed all - безопасное направление).
	 */
	unsigned char text_allowed[FORMA_TEXT_STAGE_MAX];
	memset(text_allowed, 1, sizeof(text_allowed));
	size_t text_captured_seen = 0;
	bool text_prevented = false;

	/* Фокус кадра: click-to-focus adoption и валидация (0.9.1 §4) до
	 * обработки событий - Tab/activation работают с актуальным фокусом. */
	forma_focus_begin_dispatch(window);

	FormaRawEventBatch batch = forma_platform_raw_events(window->platform);
	if (!batch.complete) {
		/* OOM: неполная последовательность не обрабатывается как корректная.
		 * Собственные состояния (hover, захваты, drag) сбрасываются без
		 * эмиссии - события кадра недостоверны. Застрявших состояний нет;
		 * состояние ввода Nuklear не затрагивается.
		 *
		 * WIN-25: отказ молча стоит клиенту интерактивного состояния и
		 * (на неполном пакете) набора текста. Пакет журналируется одной
		 * ERROR-записью на streak неудач; staged-текст на недостоверном
		 * пакете не скармливается (un-prevented feed вставлял бы символы
		 * от событий, которые не доставлялись подписчикам) и теряется с
		 * SECONDARY-записью, несущей число потерянных записей. */
		core->hover = 0;
		for (size_t i = 0; i < FORMA_EVENT_MOUSE_BUTTON_COUNT; i++) {
			core->press_capture[i] = 0;
			core->drag[i] = (FormaEventDragState){0};
		}
		/* EVT-04: недостоверный пакет не оставляет и нативный остаток
		 * прокрутки - pump уже скормил колесо Nuklear, обнуляем оси,
		 * иначе scroll применился к цели из отвергнутой последовательности. */
		if (nk) {
			nk->input.mouse.scroll_delta.x = 0.0f;
			nk->input.mouse.scroll_delta.y = 0.0f;
		}
		if (!core->batch_oom_reported) {
			core->batch_oom_reported = true;
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
				FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE, 0, FORMA_DIAG_CAUSE_OOM);
		}
		size_t dropped_text = forma_platform_input_text_stage_count(window->platform);
		if (dropped_text > 0) {
			forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_EVENT,
				FORMA_DIAG_REASON_EVENT_TEXT_DROPPED, 0, (unsigned long long)dropped_text);
		}
		return;
	}
	core->batch_oom_reported = false;

	core->dispatching = true;
	for (size_t i = 0; i < batch.count; i++) {
		const FormaRawEvent *raw = &batch.items[i];
		switch (raw->type) {
			case FORMA_RAW_EVENT_MOUSE_MOVE:
				forma_event_handle_move(window, raw->as.mouse_move.x, raw->as.mouse_move.y);
				break;

			case FORMA_RAW_EVENT_MOUSE_BUTTON:
				forma_event_handle_button(window, raw, raw->as.mouse_button.down);
				break;

			case FORMA_RAW_EVENT_MOUSE_WHEEL: {
				/* Wheel - уведомление. Target (EVT-16): платформа несёт
				 * позицию курсора на событии колеса - хит-тест резолвится по
				 * ней; позиция обновляет последнюю известную (следующие
				 * записи и маршрутизация в момент применения работают с
				 * актуальной точкой), hover остаётся motion-driven. Без
				 * позиции (синтетические события) - последняя известная;
				 * MOVE не было - NONE. */
				bool positioned = raw->as.mouse_wheel.has_position;
				float wx = positioned ? raw->as.mouse_wheel.mouse_x : core->mouse_x;
				float wy = positioned ? raw->as.mouse_wheel.mouse_y : core->mouse_y;
				if (positioned) {
					core->mouse_x = wx;
					core->mouse_y = wy;
					core->mouse_seen = true;
				}
				FormaHitTestTarget hit = {FORMA_HIT_TEST_NONE, 0, true};
				if (core->mouse_seen)
					hit = forma_window_hit_test(window, wx, wy);
				FormaWidget *target = hit.kind == FORMA_HIT_TEST_WIDGET
					? forma_event_widget_by_id(window, hit.id) : NULL;
				FormaEvent event;
				event.type = FORMA_EVENT_MOUSE_WHEEL;
				event.target_kind = (FormaEventTargetKind)hit.kind;
				event.target = target;
				event.target_enabled = hit.enabled;
				event.handled = false;
				event.default_prevented = false;
				event.as.wheel.x = raw->as.mouse_wheel.x;
				event.as.wheel.y = raw->as.mouse_wheel.y;
				event.as.wheel.flipped = raw->as.mouse_wheel.flipped;
				forma_event_emit(window, &event);
				/* Вклад с тем же знаком, что накапливает Nuklear (flipped
				 * применён при захвате платформы). */
				float fx = raw->as.mouse_wheel.x;
				float fy = raw->as.mouse_wheel.y;
				if (raw->as.mouse_wheel.flipped) { fx = -fx; fy = -fy; }
				if (event.default_prevented) {
					/* Предотвращение маршрутизации прокрутки Forma: вклад
					 * события вычитается из scroll_delta до traversal -
					 * нативные group-scroll и overlay тоже не получают его.
					 * Raw-снимок хранит немодифицированные значения SDL;
					 * Nuklear получил перевёрнутый вклад при flipped. */
					core->prevent_wheel = true;
					if (nk) {
						nk->input.mouse.scroll_delta.x -= fx;
						nk->input.mouse.scroll_delta.y -= fy;
					}
				} else {
					/* EVT-04: неповиновённый вклад стаджируется пофайлово -
					 * forma_scroll_route применит каждый к container'у под
					 * позицией собственной записи вместо суммарного роутинга
					 * по курсору хвоста батча. */
					forma_event_stage_wheel(core, positioned, wx, wy, fx, fy);
				}
				break;
			}

			case FORMA_RAW_EVENT_KEY: {
				FormaEvent event = forma_event_send_key(window,
					raw->as.key.down ? FORMA_EVENT_KEY_DOWN : FORMA_EVENT_KEY_UP, raw);
				/* Клавиатурная семантика фокуса (0.9.1 §4) - на down-edge
				 * без автоповтора, после доставки события подписчикам.
				 * Tab отменяем (0.9.1 §2); Enter/Space активируют focused
				 * виджет, только если подписчик не prevent и текстовый ввод
				 * прошлого кадра не активен (иначе клавиши уходят edit'у).
				 * Scroll-клавиши при prevent дают prevent_keyboard_scroll
				 * для scroll routing кадра. Нативное потребление edit'ом
				 * отменяется отдельно (ниже, 0.9.1 §1). */
				if (raw->as.key.down && !raw->as.key.repeat) {
					FormaKeyClass key_class = forma_platform_key_class(raw->as.key.keycode);
					/* F2: собственная клавиатура focused виджета - до дефолтов
					 * и только при непредотвращённом событии и неактивном
					 * текстовом вводе прошлого кадра (клавиши уходят edit'у).
					 * Потребление: дефолты ниже не выполняются, нативное
					 * потребление Nuklear гасится. */
					FormaWidget *focused = forma_focus_get_active_candidate(window);
					if (focused && focused->klass && focused->klass->key &&
						!event.default_prevented && !window->scroll_routing.text_edit_active &&
						focused->klass->key(focused, raw->as.key.keycode, raw->as.key.mods, raw->as.key.repeat))
						event.default_prevented = true;
					/* Tab отменяем наравне с Enter/Space: подписчик берёт обход
					 * фокуса на себя. Nuklear нативного действия не имеет
					 * (ALLOW_TAB Forma не включает), повтор фильтруется выше.
					 * F2: при активном текстовом вводе прошлого кадра Tab
					 * остаётся edit'у только у многострочного Input (вставка
					 * \t); однострочный Input выпускает Tab в обход фокуса. */
					if (key_class == FORMA_KEY_CLASS_TAB && !event.default_prevented &&
						!(window->scroll_routing.text_edit_active &&
							window->scroll_routing.text_edit_multiline)) {
						forma_focus_advance(window, forma_platform_key_mod_shift(raw->as.key.mods));
					} else if ((key_class == FORMA_KEY_CLASS_ENTER || key_class == FORMA_KEY_CLASS_SPACE) &&
						!event.default_prevented && !window->scroll_routing.text_edit_active) {
						if (focused && focused->klass && focused->klass->activate)
							focused->klass->activate(focused);
					} else if (event.default_prevented &&
						(key_class == FORMA_KEY_CLASS_SCROLL_START || key_class == FORMA_KEY_CLASS_SCROLL_END ||
						 key_class == FORMA_KEY_CLASS_SCROLL_UP || key_class == FORMA_KEY_CLASS_SCROLL_DOWN)) {
						core->prevent_keyboard_scroll = true;
					}
				} else if (raw->as.key.down && raw->as.key.repeat) {
					/* F2: автоповтор клавиш focused виджета (зажатая стрелка
					 * слайдера/спиннера). Дефолты (Tab/Enter/Space) на повтор
					 * не действуют и прежде. */
					FormaWidget *focused = forma_focus_get_active_candidate(window);
					if (focused && focused->klass && focused->klass->key &&
						!event.default_prevented && !window->scroll_routing.text_edit_active &&
						focused->klass->key(focused, raw->as.key.keycode, raw->as.key.mods, true))
						event.default_prevented = true;
				}
				/* Нативное потребление edit'ом (0.9.1 §1): предотвращённый
				 * KEY_DOWN гасит кадровую активность соответствующих ключей
				 * Nuklear - is_key_pressed не сработает, действие edit
				 * (caret, выделение, удаление) не выполняется. Repeat
				 * маскируется наравне с нажатием; Tab/Enter/Shift исключены
				 * политикой forma_platform_key_nk_mask. Несколько переходов
				 * одной клавиши за кадр гасятся одной отменой
				 * (консервативно); отмена привязана к KEY_DOWN - KEY_UP на
				 * нативное потребление не влияет. */
				if (event.default_prevented && raw->as.key.down && nk) {
					int nk_keys[2];
					size_t mask_count = forma_platform_key_nk_mask(
						raw->as.key.keycode, raw->as.key.mods, nk_keys);
					for (size_t k = 0; k < mask_count; k++) {
						nk->input.keyboard.keys[nk_keys[k]].down = 0;
						nk->input.keyboard.keys[nk_keys[k]].clicked = 0;
					}
				}
				break;
			}

			case FORMA_RAW_EVENT_TEXT_INPUT: {
				FormaEvent text_event = forma_event_send_text_input(window, raw);
				/* i-я captured-запись кадра: prevent - текст не вставляется
				 * в активный Input (пересборка очереди в хвосте dispatch),
				 * остальные записи кадра вставляются в исходном порядке. */
				if (text_captured_seen < FORMA_TEXT_STAGE_MAX) {
					if (text_event.default_prevented) {
						text_allowed[text_captured_seen] = 0;
						text_prevented = true;
					}
				} else {
					/* Достижимо только при расхождении со стейджингом
					 * платформы: prevent нативной вставки за кадр отключён. */
					text_prevented = false;
				}
				text_captured_seen++;
				break;
			}

			case FORMA_RAW_EVENT_WINDOW_RESIZED:
				forma_event_send_window_resized(window, raw);
				break;

			case FORMA_RAW_EVENT_DROP_FILE:
				forma_event_send_drop(window, FORMA_EVENT_DROP_FILE, raw);
				break;

			case FORMA_RAW_EVENT_DROP_TEXT:
				forma_event_send_drop(window, FORMA_EVENT_DROP_TEXT, raw);
				break;

			/* 2.0: уведомления о фактическом переходе состояния окна.
			 * Payload не несут; default_prevented эффекта не имеет -
			 * built-in действия нет (как у DROP_*). */
			case FORMA_RAW_EVENT_WINDOW_MINIMIZED:
				forma_event_send(window, FORMA_EVENT_WINDOW_MINIMIZED, FORMA_EVENT_TARGET_NONE, NULL, true);
				break;

			case FORMA_RAW_EVENT_WINDOW_MAXIMIZED:
				forma_event_send(window, FORMA_EVENT_WINDOW_MAXIMIZED, FORMA_EVENT_TARGET_NONE, NULL, true);
				break;

			case FORMA_RAW_EVENT_WINDOW_RESTORED:
				forma_event_send(window, FORMA_EVENT_WINDOW_RESTORED, FORMA_EVENT_TARGET_NONE, NULL, true);
				break;

			case FORMA_RAW_EVENT_WINDOW_CLOSE_REQUESTED: {
				/* Несколько запросов за кадр (QUIT + close-request) накапливаются:
				 * отмены одного достаточно, pump-флаг снимется один раз. */
				FormaEvent close_event = forma_event_send_close_requested(window);
				if (close_event.default_prevented) core->prevent_close = true;
				break;
			}

			case FORMA_RAW_EVENT_WINDOW_FOCUS:
				forma_event_send_focus(window, raw->as.window_focus.gained);
				if (!raw->as.window_focus.gained) {
					/* Потеря фокуса окна: не оставлять застрявшие hover,
					 * захваты кнопок и drag-состояния; порядок - WINDOW_FOCUS,
					 * затем производный MOUSE_LEAVE. Widget-фокус сохраняется. */
					forma_event_clear_hover(window);
					for (size_t b = 0; b < FORMA_EVENT_MOUSE_BUTTON_COUNT; b++) {
						core->press_capture[b] = 0;
						core->drag[b] = (FormaEventDragState){0};
					}
				}
				break;

			case FORMA_RAW_EVENT_WINDOW_MOUSE_LEAVE:
				/* WIN-16: курсор ушёл с поверхности окна. Hover и tooltip
				 * инвалидируются per-window (tick этого же кадра закроет
				 * панель); захваты кнопок сознательно не трогаются -
				 * drag-трекинг за пределами поверхности продолжается
				 * (EVT-02 доводит UP до capture-владельца). */
				forma_event_clear_hover(window);
				break;
		}
	}
	/* Отмена закрытия: pump-флаг снимается ПОСЛЕ доставки, до traversal и
	 * render-tail; следующий запрос доставляется заново. OOM-путь выше
	 * выходит раньше — без доставки нет и отмены. */
	if (core->prevent_close)
		forma_platform_window_cancel_close(window->platform);
	/* Нативное потребление текста (0.9.1 §1): очередь текста Nuklear кадра
	 * кормится здесь, после доставки и до traversal; предотвращённые
	 * TEXT_INPUT записи пропускаются (гранулярность per-event, порядок
	 * сохраняется). Key-маска применена по ходу доставки. OOM-путь вышел
	 * раньше: там staged-текст кадра не feeding-ся вовсе (WIN-25) и теряется
	 * с journal-записью EVENT_TEXT_DROPPED. */
	forma_platform_input_text_apply(window->platform,
		text_prevented ? text_allowed : NULL);
	core->dispatching = false;
	/* Отписки во время доставки отложены до конца кадра: теперь массивы
	 * подписок можно уплотнять (порядок регистрации сохраняется). */
	forma_event_core_sweep(window);
	/* EVT-03 (промежуточное): несколько DOWN/UP-edge одной кнопки в батче
	 * оставляют цель последнего - документированный last-wins сохраняется
	 * (Q5: per-window семантика не меняется), но замещение не молчит:
	 * одна INFO-запись на кадр с числом замещённых edge'ов. */
	if (core->edges_superseded) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED, 0,
			(unsigned long long)core->edges_superseded);
		core->edges_superseded = 0;
	}
}
