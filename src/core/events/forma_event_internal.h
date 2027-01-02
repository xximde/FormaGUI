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
 * Второго keyboard/mouse state manager в Event Core нет: удержание кнопок мыши,
 * кадровые переходы и клавиши прокрутки ведёт платформа (FormaPlatformInput,
 * наполняется теми же SDL-событиями pump, что кормят фид Nuklear), позиция
 * курсора - Event Core (mouse_x/mouse_y/mouse_seen). Решения Forma читают
 * только эти два представления; nk_input остаётся питанием и подавлениями
 * Nuklear до его удаления.
 */

/*
 * EVT-04: одна запись пофайлового роутинга колеса. dx/dy - вклад события
 * с уже применённым flipped (тот же знак, что накапливает Nuklear).
 * has_position=false (платформа не дала позицию курсора на событии колеса) -
 * target резолвится по курсору в момент применения; x/y тогда не значимы.
 */
typedef struct {
	float x;
	float y;
	float dx;
	float dy;
	bool has_position;
} FormaWheelStage;

/* Мягкий кап стаджинга на кадр; переполнение сливается в последнюю запись
 * (суммы дельт сохраняются), см. комментарий поля wheel_stage. */
#define FORMA_WHEEL_STAGE_MAX 32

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
	 * K1/WP2d: координаты последнего DOWN-edge кадра по кнопке. Отдельное поле,
	 * а не mouse_x/mouse_y: те обновляются и более поздними MOVE того же
	 * батча, а решение Forma об активации обязано брать точку того события,
	 * ребром которого оно является. Значимы только при
	 * press_edge_count[button] != 0.
	 */
	float press_x[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	float press_y[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	/*
	 * EVT-03 (промежуточное решение, до owner-вердикта о per-edge гейтах):
	 * счётчики DOWN/UP-edge'ов одного типа на кнопку в батче. Несколько
	 * edge'ов оставляют цель последнего (документированный last-wins -
	 * Nuklear хранит тот же последний clicked_pos); сам факт замещения
	 * фиксируется INFO-записью EVENT_EDGES_SUPERSEDED за кадр, молчаливое
	 * замещение запрещено (Q8). Переполнение счётчиков насыщается.
	 */
	unsigned char press_edge_count[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	unsigned char release_edge_count[FORMA_EVENT_MOUSE_BUTTON_COUNT];
	unsigned edges_superseded;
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
	/*
	 * EVT-04: пофайловый стаджинг неповиновённых вкладов колеса кадра
	 * (заполняется dispatch'ом, потребляется forma_scroll_route в том же
	 * кадре, сбрасывается в прологе следующего dispatch). Переполнение
	 * мягкого капа FORMA_WHEEL_STAGE_MAX сливается в последнюю запись:
	 * сумма дельт сохраняется (Q8 - тихая потеря прокрутки запрещена),
	 * теряется только position granularity хвоста.
	 */
	FormaWheelStage wheel_stage[FORMA_WHEEL_STAGE_MAX];
	size_t wheel_stage_count;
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
	/*
	 * WIN-25: latch journal'а EVENT_BATCH_INCOMPLETE. Ставится при первой
	 * ERROR-записи streak'а неполных пакетов, снимается первым полным
	 * кадром — молчаливая потеря интерактивного состояния запрещена (Q8),
	 * но шторм записей на кадр тоже.
	 */
	bool batch_oom_reported;
	/*
	 * MEM-03: счётчик освобождений виджетов окна. Колбэк доставки вправе
	 * уничтожить цель (forma_recycler_destroy, forma_popup_destroy и другие
	 * компоненты освобождают виджет немедленно), поэтому цикл widget-level
	 * доставки не может читать target->subscriptions «вслепую»: цикл хранит
	 * эпоху на входе и при её изменении проверяет живость цели по индексу
	 * дерева (forma_tree_find). Счётчик монотонный, указателей не хранит.
	 */
	uint64_t widget_release_epoch;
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
 * MOVE. DRAG_END доставляется раньше MOUSE_UP. Wheel (EVT-04/EVT-16):
 * неповиновённые вклады стаджируются пофайлово (форма FormaWheelStage) -
 * target каждого вклада резолвится по позиции из самого raw-события, если
 * платформа её дала, иначе по последней известной позиции курсора; ни в
 * коем случае не по запомненному hover. Стаджинг потребляется
 * forma_scroll_route в том же кадре после traversal.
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
 * Неполный пакет журналируется (EVENT_BATCH_INCOMPLETE, одна запись на
 * streak; WIN-25), staging-текст на неполном пакете не скармливается и
 * теряется с SECONDARY-записью EVENT_TEXT_DROPPED (value = число записей).
 */
void forma_event_core_dispatch(FormaWindow *window, struct nk_context *nk);

/* Классификация типа события: window-level подписуются forma_window_on,
 * widget-level - forma_widget_on; смешение отклоняется.
 * EVT-30: KEY_DOWN/KEY_UP/TEXT_INPUT - window-level, но дополнительно
 * доставляются widget-подпискам сфокусированного виджета (см. ниже). */
bool forma_event_type_is_window_level(FormaEventType type);

/* EVT-30: window-level типы с доставкой сфокусированному виджету после
 * sink/наблюдателей/window-подписок (если не handled). Форма matrix — здесь,
 * проверка live-цели в forma_event_emit. */
bool forma_event_type_focused_widget_delivery(FormaEventType type);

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
