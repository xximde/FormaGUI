#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "core/forma_internal.h"
#include "core/widgets/forma_widget_internal.h"

#include "core/window/forma_window_internal.h"

/*
 * Подписки Event Core на уровне виджета (этап 4).
 *
 * Хранилище - динамический массив в самом виджете: нет глобальной таблицы
 * callbacks, нет лимита подписчиков, уничтожение виджета освобождает всё
 * сразу. id выдаёт монотонный счётчик owning Window - идентификаторы
 * уникальны за жизнь окна и не переиспользуются.
 *
 * Отписка вне доставки удаляет запись немедленно (memmove сохраняет порядок
 * регистрации). Внутри dispatch (core->dispatching) массив читается активной
 * доставкой - физическое удаление отложено: пометка pending_remove +
 * dirty-список окна, уплотнение в конце forma_event_core_dispatch.
 */
void *(*forma_widget_subscription_alloc_hook)(void *ptr, size_t size) = NULL;

bool forma_widget_events_on(FormaWidget *widget, FormaEventType type, FormaEventCallbackFn callback, void *userdata, FormaSubscription *out_id) {
	FormaWindow *window = widget->window;
	FormaEventCore *core = &window->event_core;

	FormaEventSubscriptionEntry *slots = widget->subscriptions;
	if (widget->subscription_count == widget->subscription_capacity) {
		size_t capacity = widget->subscription_capacity ? widget->subscription_capacity * 2 : 4;
		void *(*alloc_fn)(void *, size_t) = forma_widget_subscription_alloc_hook ? forma_widget_subscription_alloc_hook : realloc;
		FormaEventSubscriptionEntry *grown = alloc_fn(slots, capacity * sizeof(*grown));
		if (!grown) return false; /* OOM: полузарегистрированной подписки нет */
		widget->subscriptions = grown;
		widget->subscription_capacity = capacity;
	}

	FormaSubscription id = core->next_subscription_id++;
	widget->subscriptions[widget->subscription_count++] = (FormaEventSubscriptionEntry){
		.type = type,
		.id = id,
		.callback = callback,
		.userdata = userdata,
		.pending_remove = false
	};
	*out_id = id;
	return true;
}

bool forma_widget_events_off(FormaWindow *window, FormaWidget *widget, FormaSubscription id) {
	FormaEventCore *core = &window->event_core;
	for (size_t i = 0; i < widget->subscription_count; i++) {
		FormaEventSubscriptionEntry *entry = &widget->subscriptions[i];
		if (entry->id != id) continue;
		if (core->dispatching) {
			/* Активная доставка читает массив: деактивация отложена до конца
			 * кадра; помеченная запись больше не вызывается. */
			if (entry->pending_remove) return false;
			entry->pending_remove = true;
			(void)forma_event_core_dirty_add(window, widget);
			return true;
		}
		memmove(&widget->subscriptions[i], &widget->subscriptions[i + 1],
			(widget->subscription_count - i - 1) * sizeof(*widget->subscriptions));
		widget->subscription_count--;
		return true;
	}
	return false;
}

void forma_widget_events_clear(FormaWidget *widget) {
	if (!widget || !widget->window) return;
	if (!widget->subscription_count && !widget->subscription_capacity) return;
	if (widget->window->event_core.dispatching) {
		/* Активная доставка читает массив (snapshot count в forma_event_emit):
		 * освобождение отложено — записи помечаются pending_remove и
		 * пропускаются доставкой, уплотнение выполнит dirty-sweep конца
		 * dispatch. Подписки, добавленные поверх tombstone'ов тем же
		 * колбэком (rebind), в текущую доставку не попадают: их индексы
		 * >= snapshot. */
		for (size_t i = 0; i < widget->subscription_count; i++)
			widget->subscriptions[i].pending_remove = true;
		(void)forma_event_core_dirty_add(widget->window, widget);
		return;
	}
	/* Точка уничтожения виджета: убираем из dirty-списка окна, чтобы sweep
	 * не коснулся освобождаемого массива. */
	forma_event_core_dirty_forget(widget->window, widget);
	free(widget->subscriptions);
	widget->subscriptions = NULL;
	widget->subscription_count = 0;
	widget->subscription_capacity = 0;
}

/*
 * MEM-03: точка уничтожения виджета. Отличается от forma_widget_events_clear
 * (живой виджет, ре-баунд подписок) тем, что массив подписок освобождается
 * безусловно: виджет умирает, и активный цикл widget-level доставки обязан
 * это увидеть, а не читать освобождённую память. Эпоха ядра событий
 * инвалидирует доставку (forma_event_emit проверяет живость цели индексом
 * дерева), dirty_forget снимает виджет из уплотнения - иначе
 * forma_event_core_sweep прочитал бы subscription_count освобождённой памяти.
 */
void forma_widget_events_release(FormaWidget *widget) {
	if (!widget || !widget->window) return;
	widget->window->event_core.widget_release_epoch++;
	if (!widget->subscription_count && !widget->subscription_capacity) return;
	forma_event_core_dirty_forget(widget->window, widget);
	free(widget->subscriptions);
	widget->subscriptions = NULL;
	widget->subscription_count = 0;
	widget->subscription_capacity = 0;
}

FORMA_API FormaSubscription forma_widget_on(FormaWidget *widget, FormaEventType type, FormaEventCallbackFn callback, void *userdata) {
	FORMA_THREAD_REJECT(0);
	if (!widget || !widget->window || widget->window->destroy_pending) return 0;
	/* Единая матрица (EVT-30): widget-level типы MOUSE_MOVE..DRAG_END —
	 * обычная адресная доставка. KEY_DOWN/KEY_UP/TEXT_INPUT — window-level,
	 * но подписка на виджете допустима: событие приходит виджету с
	 * keyboard-фокусом после window-подписок (если не handled). Остальные
	 * window-level типы (WINDOW_*, DROP_*) подписываются только
	 * forma_window_on. */
	if (!callback || type < FORMA_EVENT_MOUSE_MOVE || type > FORMA_EVENT_WINDOW_RESTORED) return 0;
	if (forma_event_type_is_window_level(type) && !forma_event_type_focused_widget_delivery(type)) return 0;
	FormaSubscription id = 0;
	if (!forma_widget_events_on(widget, type, callback, userdata, &id)) return 0;
	return id;
}

FORMA_API bool forma_widget_off(FormaWidget *widget, FormaSubscription subscription) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || !subscription) return false;
	return forma_widget_events_off(widget->window, widget, subscription);
}
