#ifndef FORMA_EVENT_INTERNAL_H
#define FORMA_EVENT_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/object/forma_object_internal.h"

#include <forma/forma_event.h>

typedef struct FormaWindow FormaWindow;

/*
 * Внутренняя модель событий (Event Core, этапы 3-5, 0.9.1).
 *
 * Конвейер: SDL3 -> RawEventBatch -> Target Resolution -> FormaEvent ->
 * (sink + подписки уровня события). Это уведомительный слой поверх
 * существующей обработки: Nuklear продолжает получать все события как
 * раньше, существующие callbacks виджетов не меняются. Dispatcher не
 * изменяет scroll offset и не дублирует семантику nk_button_behavior -
 * он сообщает факты ввода и цель.
 *
 * Доставка: диагностический/test sink получает каждое событие первым
 * (включая события disabled/BLOCKED-целей), затем внутренние наблюдатели
 * фреймворка (см. forma_event_core_observer_add), затем событие доставляется
 * подпискам своего уровня в порядке регистрации: widget-level типы -
 * подпискам виджета-цели, window-level типы (KEY_*, TEXT_INPUT,
 * WINDOW_FOCUS, WINDOW_RESIZED, WINDOW_CLOSE_REQUESTED) - window-level
 * подпискам (forma_window_on). События с target NONE/BLOCKED подпискам
 * не доставляются (наблюдатели получают их всегда); disabled-цель -
 * геометрическое препятствие, подписки не вызываются. handled - подписчик
 * или наблюдатель останавливает доставку оставшимся получателям события
 * (наблюдатель с handled гасит и подписочный уровень); default_prevented -
 * отменяет built-in действие события, предотвращение записывается в
 * per-frame records (prevent_*) и читается built-in путями в этом же кадре.
 */
typedef void (*FormaEventSinkFn)(FormaEvent *event, void *userdata);

/* Слоты захвата кнопок 1..8; захват вне диапазона не ведётся. */
#define FORMA_EVENT_MOUSE_BUTTON_COUNT 8

/*
 * Состояние потенциального/активного drag одной кнопки (этап 5). press -
 * точка MOUSE_DOWN в logical space; last - позиция предыдущего drag-события
 * (для last_dx/last_dy); dragging - порог превышен, DRAG_START отправлен.
 * cancelled - жест отменён (владелец disabled во время нажатия): до нового
 * MOUSE_DOWN drag не возобновляется, даже если владелец снова enabled, а
 * указатель остался за порогом. Обнуляется вместе с захватом: UP, смерть/
 * отключение владельца, потеря фокуса, OOM-кадр.
 */
typedef struct {
	float press_x, press_y;
	float last_x, last_y;
	bool dragging;
	bool cancelled;
} FormaEventDragState;

typedef struct {
	FormaEventType type;
	FormaSubscription id;
	FormaEventCallbackFn callback;
	void *userdata;
	bool pending_remove;
} FormaEventSubscriptionEntry;

/*
 * Внутренний наблюдатель фреймворка. В отличие от подписок, наблюдатель
 * получает событие до любого подписочного уровня и независимо от наличия
 * цели (фон, BLOCKED-регион) - popup-компонент закрывается по клику мимо
 * панели, где цели может не быть. Отписка во время доставки откладывается,
 * как у window-подписок.
 */
typedef struct {
	FormaEventType type;
	FormaEventCallbackFn callback;
	void *userdata;
	bool pending_remove;
} FormaEventObserverEntry;

/*
 * Состояние Event Core окна. Identity и флаги - ни одного указателя на
 * виджет между кадрами; dirty-список хранит указатели только с момента
 * первой отложенной отписки кадра до конца dispatch (защищено
 * forma_event_core_dirty_forget в точке уничтожения виджета).
 *
 * hover - виджет под курсором (0 = нет: пустая точка, popup или потеря
 * фокуса); press_capture - per-button захват drag-семантики, слот =
 * код кнопки - 1 (0 = нет захвата; отпускание одной кнопки не трогает
 * другие); drag - параллельный per-button массив состояний перетаскивания;
 * mouse_x/mouse_y/mouse_seen - последняя известная позиция курсора
 * (logical space), резолюция wheel по фактическим координатам вместо
 * запомненного hover; dispatching - идёт доставка кадра, отписки
 * откладываются; dirty - виджеты с отложенными удалениями подписок;
 * next_subscription_id - монотонный генератор id подписок окна (0 не
 * выдаётся).
 *
 * Никакого второго keyboard/mouse state manager: ключевые состояния ввода
 * остаются в Nuklear.
 */
typedef struct {
	FormaObjectId hover;
	FormaObjectId press_capture[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	FormaEventDragState drag[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	/*
	 * Per-button цели pointer edge'ов текущего кадра (0 = edge не был или
	 * точка не на виджете), заполняются dispatch'ом из тех же hit-тестов,
	 * что и доставка событий. press_target - цель последнего DOWN-edge
	 * кадра; release_owner - владелец доставки последнего UP-edge (capture
	 * owner, иначе геометрическая цель). Несколько edge'ов одного типа в
	 * одном батче оставляют цель последнего - тот же edge, по которому
	 * Nuklear хранит clicked_pos, поэтому гейт built-in взаимодействий
	 * (forma_widget_input_allowed) сравнивает виджет с актуальной, а не
	 * устаревшей целью.
	 */
	FormaObjectId frame_press_target[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	FormaObjectId frame_release_owner[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	/*
	 * Prevention records кадра (default_prevented подписчиков, 0.9.1 §3):
	 * press/release - per-button; wheel - маршрутизация прокрутки Forma и
	 * native group-scroll (scroll_delta уменьшается на предотвращённый
	 * вклад события); keyboard_scroll - PageUp/PageDown/Home/End;
	 * close - запрос закрытия окна (pump-флаг снимается в хвосте dispatch).
	 * Читаются built-in путями в том же кадре после dispatch (traversal,
	 * scroll apply, render tail), сбрасываются в начале следующего.
	 */
	bool prevent_press[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	bool prevent_release[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	/*
	 * BLOCKED-результат hit-test кадра N-1 на edge'е кнопки (щит модальности,
	 * подложка панели): цели нет и press_target=0, но built-in press/release
	 * должен быть запрещён всем виджетам - позиционно nk-виджет под точкой
	 * иначе активируется через пустую ветку гейта. Читается гейтами в том
	 * же кадре, сбрасывается в начале следующего. Проверка в гейте через
	 * forma_window_hit_test невозможна: во время traversal регионы кадра
	 * N-1 уже сброшены.
	 */
	bool frame_press_blocked[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	bool frame_release_blocked[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	bool prevent_wheel;
	bool prevent_keyboard_scroll;
	bool prevent_close;
	/*
	 * Window-level подписки (forma_window_on). Snapshot-семантика как у
	 * подписок виджета; отписка во время доставки откладывается
	 * (pending_remove + window_subs_dirty).
	 */
	FormaEventSubscriptionEntry *window_subscriptions;
	size_t window_subscription_count;
	size_t window_subscription_capacity;
	bool window_subs_dirty;
	FormaEventObserverEntry *observers;
	size_t observer_count;
	size_t observer_capacity;
	bool observers_dirty;
	float mouse_x;
	float mouse_y;
	bool mouse_seen;
	bool dispatching;
	FormaWidget **dirty_widgets;
	size_t dirty_count;
	size_t dirty_capacity;
	FormaSubscription next_subscription_id;
	FormaEventSinkFn sink;
	void *sink_userdata;
} FormaEventCore;

void forma_event_core_init(FormaEventCore *core);

struct nk_context;

/*
 * Обрабатывает raw-снапшот текущего кадра. Вызывается из forma_window_render
 * ровно один раз за кадр после frame_begin и до сброса hit-регионов: target
 * разрешается по паре (регионы кадра N-1, закоммиченное дерево на начало N),
 * до traversal и колбэков кадра N. Удаление/скрытие/перемещение виджета
 * колбэком кадра N действует на разрешение с кадра N+1.
 *
 * nk - контекст Nuklear этого кадра: prevent wheel вычитает вклад
 * предотвращённого события из scroll_delta до traversal (нативная прокрутка
 * не получает предотвращённое событие).
 *
 * Отписка во время доставки откладывается (pending_remove + уплотнение в
 * конце dispatch, порядок подписок сохраняется); подписка во время доставки
 * не получает уже обрабатываемое событие, но действует со следующего.
 * handled - подписчик останавливает доставку оставшимся подписчикам своего
 * уровня; default_prevented - предотвращение built-in действия события
 * (prevent_* records читаются в этом же кадре).
 *
 * Drag (этап 5): per-button состояние в core->drag; MOVE обрабатывает
 * машину состояний всех захваченных кнопок независимо от маршрута самого
 * MOVE. DRAG_END доставляется раньше MOUSE_UP. Wheel резолвится по
 * последней известной позиции курсора (hit-test регионов кадра N-1), а не
 * по запомненному hover.
 *
 * Фокус (0.9.1 §4): в начале dispatch валидируется текущий фокус (жив,
 * видим, focusable, enabled) и выполняется click-to-focus adoption по
 * edit-активности прошлого кадра; Tab/Shift+Tab navigates, Enter/Space
 * активирует focused виджет (если не text_edit_active прошлого кадра и не
 * prevent).
 *
 * При batch.complete == false неполная последовательность не обрабатывается:
 * hover, захваты и drag-состояния сбрасываются без эмиссии, восстановление -
 * на следующем корректном кадре. Состояние ввода Nuklear не затрагивается.
 */
void forma_event_core_dispatch(FormaWindow *window, struct nk_context *nk);

/* Классификация типа события: window-level подписуются forma_window_on,
 * widget-level - forma_widget_on; смешение отклоняется. */
bool forma_event_type_is_window_level(FormaEventType type);

/*
 * Окно-level подписки: общий с widget-подписками генератор id окна,
 * snapshot-семантика во время dispatch, OOM - полный откат.
 */
bool forma_event_window_on(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata, FormaSubscription *out_id);
bool forma_event_window_off(FormaWindow *window, FormaSubscription id);
/* Освобождает window-подписки и внутренних наблюдателей (путь destroy окна). */
void forma_event_window_clear(FormaWindow *window);

/*
 * Внутренний наблюдатель фреймворка: callback получает события type до
 * любого подписочного уровня и независимо от наличия цели. OOM - отказ
 * без частичной регистрации; отписка во время доставки откладывается до
 * конца dispatch. Снимается по паре (callback, userdata).
 */
bool forma_event_core_observer_add(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata);
void forma_event_core_observer_remove(FormaWindow *window, FormaEventCallbackFn callback, void *userdata);

/* Валидация и click-to-focus adoption перед обработкой событий кадра. */
void forma_event_focus_begin_frame(FormaWindow *window);

/* Доступность виджета для ввода (disabled-состояние класса); общий гейт
 * Event Core и focus-порядка. */
bool forma_event_widget_enabled(const FormaWidget *widget);

/*
 * Внутренний диагностический/test sink: получает события в порядке
 * обработки, до доставки подпискам. NULL (по умолчанию) - события идут
 * только подпискам; hover/capture state ведётся независимо.
 */
void forma_event_core_set_sink(FormaWindow *window, FormaEventSinkFn sink, void *userdata);

/* Dirty-список отложенных отписок: заполняется только во время dispatch. */
bool forma_event_core_dirty_add(FormaWindow *window, FormaWidget *widget);
void forma_event_core_dirty_forget(FormaWindow *window, const FormaWidget *widget);

#endif
