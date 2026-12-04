#ifndef FORMA_EVENT_H
#define FORMA_EVENT_H

#include <stdbool.h>
#include <stdint.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWidget FormaWidget;

/*
 * Типы событий Event Core. Dispatcher обрабатывает raw-события кадра один
 * раз и доставляет их sink'у и подпискам; существующая Nuklear-обработка
 * работает параллельно и не изменяется. MOUSE_ENTER / MOUSE_LEAVE
 * производятся сменой цели под курсором, MOUSE_DOUBLE_CLICK - счётчиком
 * кликов платформы. DRAG_* производятся перетаскиванием захваченной
 * кнопки: см. FORMA_EVENT_DRAG_THRESHOLD и as.drag.
 *
 * Window-level типы (KEY_DOWN, KEY_UP, TEXT_INPUT, WINDOW_FOCUS,
 * WINDOW_RESIZED, WINDOW_CLOSE_REQUESTED, DROP_FILE, DROP_TEXT) адресуют
 * окно целиком: target
 * у них NONE, доставляются они window-подпискам (forma_window_on) и
 * sink'у. Widget-level типы доставляются подпискам виджета-цели
 * (forma_widget_on) - разделение 0.9.1: forma_widget_on с window-level
 * типом отклоняется, forma_window_on с widget-level типом отклоняется.
 * Исключение единой матрицы (EVT-30):
 * KEY_DOWN/KEY_UP/TEXT_INPUT дополнительно доходят
 * до widget-подписок виджета с keyboard-фокусом
 * (цель в событии остаётся NONE) после sink и
 * window-подписок, если событие не handled. Прочие
 * window-level типы (WINDOW_*, DROP_*) widget-подпискам
 * недоступны.
 *
 * WINDOW_CLOSE_REQUESTED - запрос закрытия (SDL_EVENT_QUIT либо
 * WINDOW_CLOSE_REQUESTED платформы). Подписчик может отменить его через
 * default_prevented: окно остаётся открытым, следующий запрос доставляется
 * заново. Несколько запросов за кадр отменяются вместе: отмены одного
 * достаточно. Программное forma_window_destroy отмене не подлежит; при
 * потере raw-событий (OOM) запрос не доставляется и не отменяется - окно
 * закрывается штатно.
 *
 * WINDOW_MINIMIZED/MAXIMIZED/RESTORED (2.0) - уведомления о фактическом
 * переходе состояния окна: SDL шлёт их только после применения WM, поэтому
 * запрос (forma_window_minimize/maximize/restore) мог быть и отклонён.
 * RESTORED не означает переход в NORMAL - окно может остаться MAXIMIZED
 * (восстановление из минимизации). Актуальное состояние на момент доставки
 * возвращает forma_window_get_state; при нескольких событиях состояния в
 * одном кадре все подписчики видят одно и то же итоговое состояние кадра
 * (все SDL-события pump применены до dispatch). default_prevented для них
 * эффекта не имеет - built-in действия нет (как у DROP_*).
 */
typedef enum {
	FORMA_EVENT_MOUSE_MOVE,
	FORMA_EVENT_MOUSE_DOWN,
	FORMA_EVENT_MOUSE_UP,
	FORMA_EVENT_MOUSE_DOUBLE_CLICK,
	FORMA_EVENT_MOUSE_WHEEL,
	FORMA_EVENT_MOUSE_ENTER,
	FORMA_EVENT_MOUSE_LEAVE,
	FORMA_EVENT_KEY_DOWN,
	FORMA_EVENT_KEY_UP,
	FORMA_EVENT_WINDOW_FOCUS,
	FORMA_EVENT_DRAG_START,
	FORMA_EVENT_DRAG_MOVE,
	FORMA_EVENT_DRAG_END,
	FORMA_EVENT_TEXT_INPUT,
	FORMA_EVENT_WINDOW_RESIZED,
	FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
	FORMA_EVENT_DROP_FILE,
	FORMA_EVENT_DROP_TEXT,
	/* 2.0: добавляются строго в конец enum (range-check forma_widget_on).
	 * Payload не несут; target NONE. */
	FORMA_EVENT_WINDOW_MINIMIZED,
	FORMA_EVENT_WINDOW_MAXIMIZED,
	FORMA_EVENT_WINDOW_RESTORED
} FormaEventType;

/*
 * Разрешение target события. NONE - window-level событие (клавиатура,
 * фокус) либо точка без регионов; BLOCKED - точка занята overlay/popup;
 * WIDGET - живой виджет-цель.
 */
typedef enum {
	FORMA_EVENT_TARGET_NONE = 0,
	FORMA_EVENT_TARGET_BLOCKED,
	FORMA_EVENT_TARGET_WIDGET
} FormaEventTargetKind;

/* Коды кнопок мыши платформенного слоя (нумерация SDL3: левая = 1). */
#define FORMA_EVENT_MOUSE_BUTTON_LEFT 1
#define FORMA_EVENT_MOUSE_BUTTON_MIDDLE 2
#define FORMA_EVENT_MOUSE_BUTTON_RIGHT 3
#define FORMA_EVENT_MOUSE_BUTTON_X1 4
#define FORMA_EVENT_MOUSE_BUTTON_X2 5

/*
 * Порог начала перетаскивания: евклидово расстояние от точки MOUSE_DOWN в
 * logical space, по превышении которого потенциальный drag становится
 * DRAG_START (строгое превышение: расстояние, равное порогу, drag не
 * начинает). Обычное нажатие с микродвижениями мыши drag не порождает.
 * Порог задан в тех же координатах, что и события, поэтому не зависит от
 * ui_scale и физического размера окна.
 */
#define FORMA_EVENT_DRAG_THRESHOLD 4.0f

/*
 * Событие ввода. Единый объект с типизированным payload: интерпретация
 * as действительна для типов, указанных в комментариях; остальные события
 * payload не несут. Координаты - в logical space.
 *
 * lifetime: экземпляр принадлежит dispatcher и валиден только внутри
 * callback; сохранять указатель на событие запрещено - копируйте нужные
 * поля. target - виджет-цель, живой на момент доставки; хранить указатель
 * между кадрами запрещено (виджет может быть удалён) - сравнивайте с
 * текущими виджетами или используйте имя.
 *
 * Клавиатурные поля передают числовое пространство платформенного бэкенда
 * (SDL3) как есть: keycode/scancode/mods - коды SDL; собственная таблица
 * кодов FormaGUI на текущем этапе не вводится.
 *
 * Drag (DRAG_START / DRAG_MOVE / DRAG_END): MOUSE_DOWN на enabled-виджете
 * удерживает потенциальное начало перетаскивания этой кнопки; drag
 * стартует, когда движение превышает FORMA_EVENT_DRAG_THRESHOLD от точки
 * нажатия (DRAG_START один раз), и завершается отпусканием той же кнопки -
 * DRAG_END доставляется раньше MOUSE_UP того же события UP. Выход курсора
 * за пределы виджета и проход над overlay drag не прерывают. Отключение
 * или удаление владельца отменяет drag без callback по невалидной цели;
 * потеря фокуса окна сбрасывает состояние. Кнопки независимы, каждая ведёт
 * свой drag (см. также as.mouse_button про capture кнопок). Автоматического
 * перемещения виджетов нет: события дают данные as.drag, интерпретация -
 * за подписчиком.
 *
 * Флаги результата (устанавливаются подписчиком):
 * handled - остановить доставку текущего события оставшимся подписчикам
 * ТОГО ЖЕ уровня доставки (оставшиеся подписчики цели не вызываются;
 * запланированная отписка не отменяется). На других целей и на window-level
 * подписки не влияет: bubbling между виджетами отсутствует. sink (diagnostic)
 * получает события независимо от handled.
 * default_prevented - отменить built-in действие, которое Framework
 * выполняет по этому событию в этом кадре. По типам: MOUSE_DOWN отменяет
 * press-пути built-in виджетов (нажатие кнопки, toggle-arm, старт drag и
 * scrollbar press-intercept); MOUSE_UP отменяет release-пути (toggle
 * активация, spinner click, старт slider drag не входит - он press);
 * MOUSE_WHEEL отменяет маршрутизацию прокрутки Forma (scroll_delta
 * обнуляется: native Nuklear group-scroll внутри группы также не
 * срабатывает; вне группы прокрутка нативно не выполняется); KEY_DOWN
 * Enter/Space отменяет клавиатурную активацию focused виджета; KEY_DOWN
 * Tab/Shift+Tab отменяет автоматический обход фокуса (подписчик берёт
 * порядок фокуса на себя; активный Input сохраняет caret; repeat обход
 * не двигает и при отмене не доставляет повторных решений); KEY_DOWN
 * остальных клавиш отменяет нативное действие edit в активном Input
 * (движение caret, выделение, удаление, Ctrl-комбинации Select all и т.п.);
 * TEXT_INPUT отменяет вставку текста в активный Input. Отмена не
 * блокирует доставку и не влияет на handled.
 * Нативное потребление Nuklear (0.9.1 §1) применяется после dispatch и до
 * traversal, поэтому prevent_default имеет гранулярность per-event:
 * отменённый TEXT_INPUT не вставляется, остальные текстовые события кадра
 * вставляются в исходном порядке; отменённый KEY_DOWN гасит кадровую
 * активность соответствующих ключей Nuklear (is_key_pressed кадра не
 * срабатывает). Границы: отмена нативного потребления привязана к KEY_DOWN
 * (KEY_UP не влияет - действия edit идут по down-edge); repeat маскируется
 * наравне с нажатием; несколько переходов одной клавиши за кадр гасятся
 * одной отменой (консервативно); Tab не имеет нативного действия edit, Enter
 * сохраняет commit-семантику Input (on_submit), Shift/Ctrl - модификаторы
 * состояния, отмена на них не действует. Текстовые события длиннее
 * снапшотного лимита подписчикам не доставляются (raw-снимок), но в Input
 * вставляются; отменить их невозможно. При потере raw-событий (OOM) доставка
 * не выполняется и отмены не происходит - нативное потребление кадра
 * штатное. Built-in действия FormaGUI (on_click/toggle/scroll routing)
 * читают prevention в кадре события.
 */
typedef struct FormaEvent {
	FormaEventType type;
	FormaEventTargetKind target_kind;
	FormaWidget *target; /* WIDGET: цель; NULL иначе */
	bool target_enabled; /* WIDGET: доступен ли виджет для ввода */
	bool handled; /* set подписчиком: остановить доставку остальным подписчикам этого уровня */
	bool default_prevented; /* set подписчиком: отменить built-in действие этого события */
	union {
		struct { float x, y; } mouse_move;                        /* MOUSE_MOVE */
		struct {
			int button;
			float x, y;
			uint32_t clicks; /* счётчик платформы: 2 = double-click */
		} mouse_button; /* MOUSE_DOWN / MOUSE_UP / MOUSE_DOUBLE_CLICK */
		struct { float x, y; bool flipped; } wheel;               /* MOUSE_WHEEL */
		struct {
			uint32_t keycode;
			int32_t scancode;
			uint32_t mods;
			bool down;
			bool repeat;
		} key; /* KEY_DOWN / KEY_UP, window-level + фокус-виджет (EVT-30) */
		struct { bool gained; } window_focus;                     /* WINDOW_FOCUS */
		struct {
			const char *text; /* UTF-8, валиден только внутри callback */
			uint32_t length;  /* длина в байтах */
		} text_input; /* TEXT_INPUT, window-level + фокус-виджет (EVT-30) */
		struct { float width, height; } window_resized;           /* WINDOW_RESIZED, logical size */
		struct {
			int button;
			float x, y;             /* текущий курсор, logical space */
			float start_x, start_y; /* точка MOUSE_DOWN, logical space */
			float dx, dy;           /* смещение от начала: x - start_x, y - start_y */
			float last_dx, last_dy; /* смещение от предыдущего drag-события;
				                     * DRAG_START всегда 0, 0 */
		} drag; /* DRAG_START / DRAG_MOVE / DRAG_END */
		struct {
			const char *data; /* DROP_FILE - путь файла, DROP_TEXT - текст;
				               * UTF-8, валиден только внутри callback */
			float x, y;       /* точка drop в logical space */
		} drop; /* DROP_FILE / DROP_TEXT, window-level */
	} as;
} FormaEvent;

/*
 * Callback подписки. event валиден только внутри вызова; userdata -
 * произвольный пользовательский контекст. Событие передаётся non-const:
 * подписчик устанавливает handled/default_prevented (см. комментарий к
 * FormaEvent); мутировать поля payload запрещено. Внутри callback
 * разрешены: forma_widget_on/off (в том числе самого виджета и текущего
 * события), forma_widget_delete/deferred-мутации дерева, focus API.
 * Повторный вход в forma_window_render из callback запрещён (отклоняется
 * render guard).
 */
typedef void (*FormaEventCallbackFn)(FormaEvent *event, void *userdata);

/*
 * Идентификатор подписки в пределах owning Window. 0 не выдаётся и не
 * является валидным id; идентификаторы уникальны за жизнь окна.
 */
typedef uint64_t FormaSubscription;

/*
 * Подписывает callback на события type виджета widget.
 *
 * Допустимы типы: widget-level (адресная доставка) и
 * KEY_DOWN/KEY_UP/TEXT_INPUT - последние приходят, пока виджет
 * держит keyboard-фокус, после sink/window-подписок и если
 * событие не handled; прочие window-level типы отклоняются.
 *
 * Доставка: событие получает каждый подписчик целевого виджета в порядке
 * регистрации; одно raw-событие доставляется один раз, дублирования с
 * существующими callbacks (on_click, on_change и т.п.) нет. Подписчиков
 * на один тип может быть сколько угодно; heap-аллокация - один массив на
 * виджет, растёт по мере подписок.
 *
 * Возврат: id подписки; 0 - отказ (NULL widget/callback, окно уничтожается,
 * OOM). Полузарегистрированной подписки при OOM не остаётся.
 *
 * Разрешён из callback: подписка, сделанная во время доставки, не получает
 * уже обрабатываемое событие, но действует со следующего события.
 */
FORMA_API FormaSubscription forma_widget_on(FormaWidget *widget, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata);

/*
 * Отменяет подписку.
 *
 * Вне доставки подписка удаляется немедленно. Во время доставки callback
 * текущего события - отписка отложена до конца кадра: эта подписка больше
 * не вызывается для текущего и последующих событий кадра. Повторная
 * отписка того же id возвращает false (успешна ровно один раз).
 *
 * Возврат: true - подписка деактивирована; false - NULL widget/id либо
 * подписка не существует или уже отменена. При уничтожении виджета или
 * окна все подписки освобождаются автоматически.
 */
FORMA_API bool forma_widget_off(FormaWidget *widget, FormaSubscription subscription);

FORMA_EXTERN_C_END

#endif
