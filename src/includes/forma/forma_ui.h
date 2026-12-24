#ifndef FORMA_UI_H
#define FORMA_UI_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"
#include "forma_box.h"
#include "forma_button.h"
#include "forma_checkbox.h"
#include "forma_event.h"
#include "forma_float.h"
#include "forma_floatwin.h"
#include "forma_font.h"
#include "forma_image.h"
#include "forma_input.h"
#include "forma_label.h"
#include "forma_popup.h"
#include "forma_progress.h"
#include "forma_recycler.h"
#include "forma_separator.h"
#include "forma_slider.h"
#include "forma_spinner.h"
#include "forma_switch.h"
#include "forma_types.h"
#include "forma_widget.h"
#include "forma_window.h"

FORMA_EXTERN_C_BEGIN

/*
 * Декларативный слой построения существующих Forma-виджетов.
 *
 * Дерево описывается временными дескрипторами через Fui-макросы и
 * материализуется forma_ui_build / forma_ui_add / forma_ui_popup в реальные
 * виджеты через существующие конструкторы, forma_widget_add и Event Core.
 * Отдельного layout engine, второго дерева состояний или обязательной
 * сериализации нет: после материализации остаются только обычные FormaWidget.
 *
 * Свойства узла совпадают с основной моделью FormaGUI по имени, типу и
 * семантике: свойства конкретного виджета — поля его реальной конфигурации
 * (те же имена, что у forma_*_config); универсальные свойства виджета —
 * позиция/вес/font/font_size/tooltip, применяемые forma_widget_set_position/
 * set_weight/set_font/set_font_size/set_tooltip (те же имена и правила, что
 * у этих сеттеров); композиция — .children/.events/.out. Собственной модели
 * layout, позиционирования или стилизации у декларативного слоя нет.
 *
 * Модель владения дескрипторов:
 *
 *   - Fui-макросы создают вложенные compound literals (узел-обёртка
 *     FormaUINode и его описание FormaUI<Kind>Node) в вызывающем блоке.
 *     Дескрипторы валидны до конца блока; build/add/popup обязаны завершить
 *     чтение всех описаний до возврата — так и происходит. Хранить указатели
 *     на дескрипторы дольше вызывающего выражения/блока запрещено.
 *   - Строки text/name/placeholder не копируются дескрипторами; их копируют
 *     конструкторы виджетов по общим правилам императивного API (callback-и
 *     userdata не копируются никогда).
 *   - Массив FuiChildren временный; читается при материализации.
 *
 * Смешение с императивным API свободное: построенное поддерево — обычные
 * виджеты, управляемые существующими setters; в дерево, собранное
 * императивно, узлы добавляются forma_ui_add и наоборот.
 *
 * Компоненты: макросы, раскрывающиеся в месте вызова (времена жизни
 * корректны автоматически), либо функции FormaUIComponent, вызываемые
 * walker'ом во время материализации. Возврат FormaUINode по значению из
 * функции небезопасен (указатели на compound literals функции умрут) и
 * сознательно не поддерживается — используйте макросы либо callback-компоненты.
 */

/* Предел глубины декларативного дерева; превышение — FORMA_UI_ERR_DEPTH. */
#define FORMA_UI_MAX_DEPTH 64

/* Тип узла описания. Совпадает по смыслу с видом создаваемого виджета. */
typedef enum {
	FORMA_UI_NONE, /* не указан; возвращается в FormaUIResult.kind вне контекста ошибки */
	FORMA_UI_BOX,
	FORMA_UI_FLOAT,
	FORMA_UI_LABEL,
	FORMA_UI_BUTTON,
	FORMA_UI_INPUT,
	FORMA_UI_CHECKBOX,
	FORMA_UI_SWITCH,
	FORMA_UI_SLIDER,
	FORMA_UI_SPINNER,
	FORMA_UI_PROGRESS,
	FORMA_UI_IMAGE,
	FORMA_UI_SEPARATOR,
	FORMA_UI_RECYCLER,
	FORMA_UI_COMPONENT
} FormaUIKind;

/*
 * Код исхода материализации. Диагностика отказа — kind/depth/child_index
 * результата: вид узла, глубина от корня вызова (0 — сам корень вызова) и
 * индекс узла в children родителя. root при отказе всегда NULL.
 */
typedef enum {
	FORMA_UI_OK = 0,
	FORMA_UI_ERR_NULL,            /* NULL window/parent/node/конфигурация вызова */
	FORMA_UI_ERR_KIND,            /* неизвестное значение FormaUIKind */
	FORMA_UI_ERR_CONFIG_MISSING,  /* для kind не задано описание узла (ручное построение) */
	FORMA_UI_ERR_PROPERTY,        /* узловые свойства отклонены setter'ами (pos/weight/font/font_size/tooltip/draggable/meta_titlebar_self) */
	FORMA_UI_ERR_CREATE,          /* конструктор виджета вернул NULL (OOM/невалидный config) */
	FORMA_UI_ERR_ADD,             /* forma_widget_add отклонил (parent без accepts_children и т.п.);
	                               * FUI-17: сюда же — parent/host удалён успешным
	                               * колбэком (ревализация границы компонента и
	                               * потеря родителя/host при успешном обходе) */
	FORMA_UI_ERR_EVENT,           /* forma_widget_on отклонил подписку (OOM) */
	FORMA_UI_ERR_DEPTH,           /* глубина дерева превысила установленный предел */
	FORMA_UI_ERR_ROOT_KIND,       /* forma_ui_build: корень не Box/FloatLayout */
	FORMA_UI_ERR_ROOT_INSTALL,    /* forma_ui_build: окно занято либо set_root отклонён;
	                               * FUI-17: сюда же — корень потерян успешным
	                               * колбэком в сессии сборки (откат выполнен) */
	FORMA_UI_ERR_COMPONENT,       /* компонент-функция вернула неудачу;
	                               * FUI-17: уничтожение окна колбэком —
	                               * отказ принадлежит компоненте здесь же */
	FORMA_UI_ERR_THREAD,          /* вызов из потока, не являющегося владельцем runtime */
	FORMA_UI_ERR_META             /* более одного meta_titlebar_self=forma_bool(true) в одном декларативном описании */
} FormaUIError;

typedef struct {
	FormaUIError error;
	FormaUIKind kind;      /* вид узла отказа; FORMA_UI_NONE вне контекста ошибки */
	uint32_t depth;        /* глубина узла отказа от корня вызова */
	uint32_t child_index;  /* индекс узла отказа в children родителя */
	FormaWidget *root;     /* OK: корень построенного поддерева (для component-узлов NULL); отказ: NULL */
} FormaUIResult;

/* true, если материализация завершилась успешно. */
static inline bool forma_ui_ok(FormaUIResult result) { return result.error == FORMA_UI_OK; }

/* Успешный результат; предназначен для возврата из компонент-функций. */
static inline FormaUIResult forma_ui_success(void) {
	FormaUIResult result = {.error = FORMA_UI_OK, .kind = FORMA_UI_NONE, .depth = 0, .child_index = 0, .root = NULL};
	return result;
}

/*
 * Компонент-функция: вызывается walker'ом в точке соответствующего узла и
 * строит содержимое под parent через forma_ui_add (обычно с Fui-макросами).
 *
 * Контракт при неудаче: содержимое, добавленное колбэком под parent этим
 * вызовом, уничтожается walker'ом (снапшот границы колбэка + верификация
 * принадлежности по ObjectId). Уничтожение отменяется целиком, если в хвосте
 * обнаружен предсуществующий колбэку виджет (re-parent) или обход
 * рассогласован — тогда дерево остаётся как после колбэка, отказ
 * диагностируется (FORMA_DIAG_REASON_UI_BUILD_ROLLBACK value 4/2).
 * Самостоятельная очистка callback'ом не обязательна и остаётся безопасной.
 * Возврат результата ошибки пробрасывается как FORMA_UI_ERR_COMPONENT.
 *
 * .out внутри содержимого компонента разрешён (FUI-05/V-A): запись
 * синхронна, а слот регистрируется в сессионном журнале окна и обнуляется
 * при отказе компонента или внешней сессии. Адрес слота обязан оставаться
 * действительным до завершения внешнего build/add/popup (вложенные
 * компоненты — в той же сессии). Если регистрация слота невозможна (OOM),
 * слот не записывается и узел отказывается с FORMA_UI_ERR_PROPERTY.
 */
typedef FormaUIResult (*FormaUIComponentFn)(FormaWidget *parent, void *userdata);

typedef struct {
	FormaUIComponentFn build;
	void *userdata;
} FormaUIComponent;

/*
 * Подписки Event Core уровня виджета (см. forma_widget_on). NULL-поля не
 * подписываются. userdata передаётся во все callback'и набора; собственный
 * userdata виджет-конфигураций (on_click и т.п.) задаётся в конфигурации.
 * Отписки — FormaSubscription от forma_widget_on либо автоматическое
 * освобождение при уничтожении виджета; отдельной отмены в слое нет.
 * Декларативно набор задаётся дизайнатор-инжектором FuiEvents(...).
 */
typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad для
	 * дизайнатора FuiEvents; пустой FuiEvents() раскрывается в валидный
	 * trailing-comma список (пустой {} недопустим до C23). Walker поле
	 * не читает. */
	bool forma_reserved;
	FormaEventCallbackFn on_move;
	FormaEventCallbackFn on_down;
	FormaEventCallbackFn on_up;
	FormaEventCallbackFn on_double_click;
	FormaEventCallbackFn on_wheel;
	FormaEventCallbackFn on_enter;
	FormaEventCallbackFn on_leave;
	FormaEventCallbackFn on_drag_start;
	FormaEventCallbackFn on_drag_move;
	FormaEventCallbackFn on_drag_end;
	void *userdata;
} FormaUIEvents;

typedef struct FormaUINode FormaUINode;
typedef struct FormaUIChildren FormaUIChildren;

/*
 * Описание узла конкретного вида: поля конфигурации соответствующего
 * forma_*_config (те же имена, типы и порядок; нулевая инициализация даёт
 * те же значения по умолчанию, что и нулевой config императивного API,
 * явные нули — forma_metric(0), forma_color_rgba(0,0,0,0), forma_bool(false) —
 * сохраняются через set-флаги) плюс универсальные узловые свойства:
 *
 *   - pos_x/pos_y (FormaPos, unset — не менять): forma_widget_set_position;
 *   - weight (FormaFloat: unset — не менять; forma_float(0) и отрицательные
 *     отклоняются setter'ом — FORMA_UI_ERR_PROPERTY): forma_widget_set_weight;
 *   - font (FormaFontRef: unset — не менять; шрифт чужого Window отклоняется;
 *     forma_font_ref(NULL) — явный сброс на default font):
 *     forma_widget_set_font; наследования от контейнеров нет: шрифт
 *     действует только на сам виджет узла и не распространяется на children;
 *   - font_size (FormaMetric: unset — не менять; forma_metric(0) — явный
 *     сброс локального переопределения; конечное > 0 — локальное
 *     переопределение размера текста виджета): forma_widget_set_font_size.
 *     Базой служит font узла (.font) либо default font Window; размер
 *     применяется через кэшированный вариант того же шрифта — без
 *     forma_font_set_size и без перестроения атласа на кадр (см.
 *     forma_widget.h);
 *   - tooltip (FormaString: unset — не менять; непустая строка копируется
 *     виджетом, пустая хранится, но не отображается; forma_string(NULL) —
 *     явный сброс tooltip): forma_widget_set_tooltip.
 *     Отображение, задержка и позиционирование — общая механика tooltip
 *     уровня Window (forma_widget.h/forma_tooltip.h), собственной логики
 *     у декларативного слоя нет;
 *   - draggable (FormaBool: unset — не менять; forma_bool(true) делегируется
 *     forma_widget_set_draggable; forma_bool(false) — явное false):
 *     область виджета используется
 *     custom-titlebar окном как native draggable region для перетаскивания
 *     окна. Сам виджет остаётся обычным interactive виджетом — hover,
 *     click, focus и tooltip работают без изменений; свойство не
 *     наследуется children и не зависит от вида виджета;
 *   - meta_titlebar_self (FormaBool: unset — не менять; forma_bool(true)
 *     делегируется forma_window_set_custom_titlebar; forma_bool(false) —
 *     явное false): виджет узла становится custom
 *     titlebar своего Window. Требования императивного API действуют
 *     полностью: виджет должен быть attached и видим — скрытый узел
 *     (в том числе из-за скрытого предка) даёт FORMA_UI_ERR_PROPERTY.
 *     Два и более узла с meta_titlebar_self=forma_bool(true) в одном
 *     описании
 *     отклоняются как FORMA_UI_ERR_META до создания каких-либо виджетов;
 *     в одной декларативной сессии (build/add/popup верхнего уровня вместе
 *     с содержимым компонент-колбэков) объявление тоже единственное —
 *     повторный захват через границу компонента отклоняется
 *     FORMA_UI_ERR_META. Назначение в разных вызовах верхнего уровня
 *     перекрывает прежний titlebar — как повторный императивный вызов.
 *     Уничтожение виджета-titlebar, включая откат неудачной сборки,
 *     автоматически возвращает native decorations;
 *   - events (NULL — без подписок): FormaUIEvents уровня виджета;
 *   - out — выходной указатель: после успешной материализации
 *     соответствующего узла *out получает виджет. При отказе сборки все
 *     заполненные .out описанного дерева очищаются в NULL — включая слоты,
 *     записанные внутри component-колбэков (сессионный журнал). Указатель
 *     должен оставаться валидным до завершения внешнего вызова
 *     build/add/popup, в том числе для слотов содержимого компонентов и
 *     вложенных компонент;
 *   - children — набор дочерних описаний; без детей поле не задаётся.
 *
 * Порядок материализации узла: создание виджета (поля конфигурации),
 * добавление под parent, pos/weight, font, font_size, tooltip, draggable,
 * meta_titlebar_self, подписки .events, заполнение .out, затем дети.
 *
 * Для узла FORMA_UI_COMPONENT узловые свойства, включая font/font_size и
 * tooltip, не применяются (компонент строит содержимое своими дескрипторами).
 */

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaBoxConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaBoxConfig. */
	FormaDirection direction;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaPadding padding;
	FormaSpacing spacing;
	FormaColor background;
	FormaRounding rounding;
	FormaBool scrollable;
	FormaBool clip;
	FormaEffects effects;
	FormaString name;
	FormaJustify justify;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIBoxNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaBoxConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaFloatConfig. */
	FormaDimensions size;
	FormaConstraints constraints;
	FormaPadding padding;
	FormaColor background;
	FormaRounding rounding;
	FormaBool scrollable;
	FormaBool clip;
	FormaEffects effects;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIFloatNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaFloatConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaLabelConfig. */
	FormaString text;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor text_color;
	FormaPadding padding;
	FormaRounding rounding;
	FormaHorizontalAlign horizontal_alignment;
	FormaVerticalAlign vertical_alignment;
	FormaTextOverflow overflow;
	FormaEffects effects;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUILabelNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaLabelConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaButtonConfig. */
	FormaString text;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor text_color;
	FormaColor hover_text_color;
	FormaColor active_text_color;
	FormaBorder border;
	FormaPadding padding;
	FormaRounding rounding;
	FormaHorizontalAlign horizontal_alignment;
	FormaTextOverflow overflow;
	FormaBool disabled;
	FormaEffects effects;
	FormaButtonClickFn on_click;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIButtonNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaButtonConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaInputConfig. */
	FormaString text;
	FormaString placeholder;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor focus_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor cursor_color;
	FormaColor selection_color;
	FormaColor selected_text_color;
	FormaBorder border;
	FormaPadding padding;
	FormaMetric cursor_width;
	FormaInputCaret caret;
	FormaRounding rounding;
	FormaCount max_length;
	FormaBool read_only;
	FormaBool select_all_on_focus;
	FormaBool multiline;
	FormaInputFilter filter;
	FormaInputChangeFn on_change;
	FormaInputSubmitFn on_submit;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIInputNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaInputConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaCheckboxConfig. */
	FormaBool checked;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor mark_color;
	FormaMetric indicator_size;
	FormaMetric mark_inset;
	FormaRounding rounding;
	FormaBool disabled;
	FormaCheckboxChangeFn on_change;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUICheckboxNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaCheckboxConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaSwitchConfig. */
	FormaBool checked;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor thumb_color;
	FormaRounding rounding;
	FormaPadding thumb_padding;
	FormaBool disabled;
	FormaSwitchChangeFn on_change;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUISwitchNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaSwitchConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaSliderConfig. */
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaFloat step;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;
	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;
	FormaBorder thumb_border;
	FormaMetric track_height;
	FormaRounding rounding;
	FormaMetric thumb_width;
	FormaMetric thumb_height;
	FormaRounding thumb_rounding;
	FormaBool disabled;
	FormaSliderChangeFn on_change;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUISliderNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaSliderConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaSpinnerConfig. */
	FormaSpinnerValues values;
	FormaSpinnerSelection selected;
	FormaString placeholder;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor open_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaBorder border;
	FormaPadding padding;
	FormaRounding rounding;
	FormaHorizontalAlign horizontal_alignment;
	FormaBool disabled;
	FormaColor indicator_color;
	FormaMetric indicator_size;
	FormaMetric indicator_spacing;
	FormaColor popup_background;
	FormaBorder popup_border;
	FormaPadding popup_padding;
	FormaMetric popup_offset;
	FormaRounding popup_rounding;
	FormaColor item_background;
	FormaColor item_hover_background;
	FormaColor item_active_background;
	FormaColor selected_item_background;
	FormaColor item_text_color;
	FormaColor item_hover_text_color;
	FormaColor selected_item_text_color;
	FormaMetric item_height;
	FormaPadding item_padding;
	FormaMetric item_spacing;
	FormaRounding item_rounding;
	FormaCount max_visible_items;
	FormaSpinnerSelectFn on_select;
	void *userdata;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUISpinnerNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaSpinnerConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaProgressConfig. */
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor background;
	FormaColor fill_color;
	FormaMetric track_height;
	FormaRounding rounding;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIProgressNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaProgressConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaImageConfig. */
	FormaImage *source;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaImageFit fit;
	FormaHorizontalAlign horizontal_alignment;
	FormaVerticalAlign vertical_alignment;
	FormaImageRegion region;
	FormaColor tint;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIImageNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaImageConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaSeparatorConfig. */
	FormaDimensions size;
	FormaConstraints constraints;
	FormaColor color;
	FormaMetric thickness;
	FormaMetric dash_length;
	FormaMetric gap_length;
	FormaSeparatorStyle style;
	FormaSeparatorOrientation orientation;
	FormaString name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUISeparatorNode;

typedef struct {
	/* D13-паттерн (см. FormaPopupConfig.forma_reserved): ведущий pad —
	 * зеркало FormaSeparatorConfig.forma_reserved; пустой Fui<Kind>() раскрывается в
	 * непустой инициализатор строгого C17, а зеркальный префикс узла
	 * остаётся побайтовым (FORMA_UI_MIRROR_CHECK). Пользователем не
	 * задаётся. */
	bool forma_reserved;

	/* Зеркало FormaRecyclerConfig. */
	FormaString name;
	FormaDirection direction;
	FormaDimensions size;
	FormaConstraints constraints;
	FormaPadding padding;
	FormaSpacing spacing;
	FormaColor background;
	FormaRounding rounding;
	FormaBool scrollable;
	FormaBool clip;
	FormaEffects effects;
	FormaJustify justify;
	FormaMetric default_item_height;
	FormaRecyclerHeightFn height_fn;
	void *height_userdata;
	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;
	FormaCount max_instances;
	FormaMetric overscan;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	FormaFloat weight;
	FormaFontRef font;
	FormaMetric font_size;
	FormaString tooltip;
	FormaBool draggable;
	FormaBool meta_titlebar_self;
} FormaUIRecyclerNode;

typedef struct {
	/* FORMA_UI_COMPONENT: содержимое строит колбэк; узловые свойства
	 * (включая font/font_size) и .out не применяются. component — указатель
	 * на объект, живущий до конца материализации (static const либо
	 * временный вызывающего блока). */
	const FormaUIComponent *component;
} FormaUIComponentNode;

/*
 * Описание одного узла. Описание вида выбирается по kind через анонимный
 * union: несовпадение типа описания и kind ловится компилятором (у Fui-макросов
 * поле выбирается само).
 */
struct FormaUINode {
	FormaUIKind kind;
	union {
		const FormaUIBoxNode *box;
		const FormaUIFloatNode *fbox;
		const FormaUILabelNode *label;
		const FormaUIButtonNode *button;
		const FormaUIInputNode *input;
		const FormaUICheckboxNode *checkbox;
		const FormaUISwitchNode *switch_cfg;
		const FormaUISliderNode *slider;
		const FormaUISpinnerNode *spinner;
		const FormaUIProgressNode *progress;
		const FormaUIImageNode *image;
		const FormaUISeparatorNode *separator;
		const FormaUIRecyclerNode *recycler;
		const FormaUIComponentNode *component;
	};
};

/* Упорядоченный набор дочерних описаний; items — временный массив. */
struct FormaUIChildren {
	const FormaUINode *const *items;
	size_t count;
};

/*
 * Материализует дерево под корень окна: создаёт виджеты, затем вызывает
 * forma_window_set_root. Прежний корень окна заменяется в момент установки
 * (семантика set_root), то есть ДО построения детей; повторный вызов
 * rebuild'ит интерфейс. Rebuild не атомарен: при отказе в середине
 * построения откат к прежнему дереву невозможен.
 *
 * Отказ: заполненные .out очищаются, возвращается диагностика первого
 * отказа. Отказ валидации описания (до создания виджетов) и отказ после
 * установки корня (откат) оставляют окно без корня — старое дерево к этому
 * моменту уже уничтожено заменой либо уничтожается откатом. Отказ создания
 * корневого виджета или сама установка set_root прежнее дерево НЕ трогают:
 * окно сохраняет прежний root. Средства сохранить старое дерево при
 * откате post-install через API нет: runtime допускает единственное живое
 * окно (forma_runtime_start отклоняет второе), а перенос виджетов между
 * окнами отклоняет forma_widget_add. Восстановление — повторный
 * forma_ui_build с теми же (или исправленными) дескрипторами: они
 * read-only вход и остаются валидны. Если потеря текущего UI при
 * неудачном rebuild недопустима, применяйте инкрементальные изменения
 * (forma_ui_add, императивный API) вместо полной пересборки.
 *
 * Возврат: {FORMA_UI_OK, root=корень} либо диагностика отказа.
 *
 * Во время dispatch событий (callback-и, render_depth > 0) отклоняется:
 * установка корня в кадре запрещена — FORMA_UI_ERR_ROOT_INSTALL.
 */
FORMA_API FormaUIResult forma_ui_build(FormaWindow *window, const FormaUINode *root);

/*
 * Материализует дерево под произвольного живого parent в дереве окна
 * (Box/FloatLayout, корень popup и т.п.). Отказ: созданное этим вызовом
 * поддерево — включая содержимое, добавленное component-колбэками, —
 * удаляется (кроме случая отмены отката по контракту FormaUIComponent);
 * содержимое parent, построенное раньше, не трогается; .out очищаются
 * (в том числе журнал слотов внутри компонентов, FUI-05/V-A).
 *
 * Во время dispatch событий (callback-и) отклоняется с FORMA_UI_ERR_ADD —
 * та же семантика, что у forma_widget_add; запросите добавление флагом и
 * выполните его после выхода из callback.
 *
 * Возврат: {FORMA_UI_OK, root=корень добавленного поддерева} либо
 * диагностика отказа; для component-узла root равен NULL.
 */
FORMA_API FormaUIResult forma_ui_add(FormaWidget *parent, const FormaUINode *node);

/*
 * Декларативное содержимое popup: создаёт popup по config, материализует
 * content под корнем его контента и возвращает FormaPopup. Панель НЕ
 * открывается: позиционирование (set_bounds/anchor/open) — через обычный
 * popup API. content — единственный корневой узел; несколько виджетов
 * оборачивайте в FuiBox. RecyclerView-шаблоны регистрируются обычным
 * forma_recycler_add_template после построения (через .out).
 *
 * Отказ: popup уничтожается вместе с частичным содержимым, возвращается
 * NULL; при передаче out_error туда пишется диагностика (NULL допустим).
 * Во время dispatch событий возвращается NULL: материализация содержимого
 * отклоняется как forma_widget_add.
 */
FORMA_API FormaPopup *forma_ui_popup(FormaWindow *window, const FormaPopupConfig *config,
	const FormaUINode *content, FormaUIResult *out_error);

/*
 * Декларативное содержимое FloatingWindow: создаёт скрытый спутник owner по
 * config (forma_floatwin_create) и материализует content как корень его
 * дерева — семантика forma_ui_build на новом окне. Спутник НЕ показывается:
 * видимость — forma_window_show (позиционирование — отдельный floatwin API,
 * этап 7). content — единственный корневой узел, Box или FloatLayout;
 * несколько виджетов оборачивайте в FuiBox. Дескриптора окна в декларативном
 * слое не существует: спутник — полноценное FormaWindow, а не виджет.
 *
 * Отказ: preflight содержания (ROOT_KIND/titlebar) выполняется до создания
 * поверхности; после создания спутник уничтожается вместе с частичным
 * содержимым (forma_ui_build откатывает root и очищает .out), возвращается
 * NULL; при передаче out_error туда пишется диагностика (NULL допустим).
 * Во время dispatch событий создание допустимо (паритет forma_ui_popup):
 * сборка ведётся в свежий спутник, чья build-сессия пуста.
 */
FORMA_API FormaWindow *forma_ui_floatwin(FormaWindow *owner, const FormaFloatWinConfig *config,
	const FormaUINode *content, FormaUIResult *out_error);

/* Имя кода ошибки для диагностических сообщений; не NULL. */
FORMA_API const char *forma_ui_error_name(FormaUIError error);

/*
 * Fui-макросы создают указатель на временный FormaUINode-обёртку, чей
 * union-член указывает на временный FormaUI<Kind>Node с плоским списком
 * свойств: поля конфигурации соответствующего вида (те же имена, что у
 * forma_*_config) плюс узловые поля .children/.events/.out/.pos_x/.pos_y/
 * .weight/.font/.font_size/.tooltip.
 *
 *   forma_ui_build(window, FuiBox(
 *       .size = {.width = forma_size_fill(), .height = forma_size_fill()},
 *       .direction = FORMA_DIRECTION_VERTICAL,
 *       .spacing = forma_spacing(12.0f),
 *       FuiChildren(
 *           FuiLabel(.text = forma_string("Hello"),
 *               .font = forma_font_ref(title_font)),
 *           FuiButton(.text = forma_string("Ok"), .on_click = on_click,
 *               FuiEvents(.on_down = on_down))
 *       ),
 *       .out = &panel
 *   ));
 *
 * FuiChildren/FuiEvents — дизайнатор-инжекторы полей: раскрываются во
 * фрагменты `.children = ...` / `.events = ...` и употребляются только
 * внутри initializer-списка узла (сами по себе, без имени поля, не пишутся).
 * Fui<Kind>-макросы инжектируют только .kind и union-член; остальное —
 * единый designated-список описания узла. Нулевая инициализация неуказанных
 * полей даёт те же значения по умолчанию, что и нулевой forma_*_config
 * императивного API; явные нулевые значения сохраняются через set-флаги
 * FormaMetric/FormaColor/FormaBool/FormaSize/FormaString/FormaFloat/
 * FormaFontRef и UNSET=0 перечислений.
 *
 * Вызов Fui<Kind>()/FuiChildren()/FuiEvents() без аргументов легален в
 * строгом C17 (без расширений): C-диалект инжектирует ведущий designator
 * .forma_reserved (D13-паттерн), поэтому раскрытие всегда непустое (пустой
 * {} недопустим до C23, хвостовая запятая валидна); поле недоступно
 * пользовательскому списку — переопределений нет.
 *
 * Языковой контракт (решение FUI-38): декларативные макросы поддерживают
 * строгий C17 и C++ начиная с C++20. C++17 не поддерживается:
 * designated-инициализаторы в C++ появились только в C++20, а compound
 * literal без блочной области видимости материализуется через cast к
 * const-ссылке. В C++-ветках дизайнаторы обязаны идти в порядке объявления
 * членов (иначе — ошибка компиляции), а адреса временных дескрипторов
 * действительны только до конца полного выражения (контракт FUI-12):
 * передавайте их сразу в forma_ui_* , не сохраняйте в переменные.
 * Императивный API (forma_*_create/forma_*_config в C++ через
 * static_cast-материализацию) этими ограничениями не ограничен.
 */

#ifdef __cplusplus
#define FuiBox(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BOX, .box = &static_cast<const FormaUIBoxNode&>(FormaUIBoxNode{__VA_ARGS__})}))
#define FuiFloat(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_FLOAT, .fbox = &static_cast<const FormaUIFloatNode&>(FormaUIFloatNode{__VA_ARGS__})}))
#define FuiLabel(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_LABEL, .label = &static_cast<const FormaUILabelNode&>(FormaUILabelNode{__VA_ARGS__})}))
#define FuiButton(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BUTTON, .button = &static_cast<const FormaUIButtonNode&>(FormaUIButtonNode{__VA_ARGS__})}))
#define FuiInput(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_INPUT, .input = &static_cast<const FormaUIInputNode&>(FormaUIInputNode{__VA_ARGS__})}))
#define FuiCheckbox(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_CHECKBOX, .checkbox = &static_cast<const FormaUICheckboxNode&>(FormaUICheckboxNode{__VA_ARGS__})}))
#define FuiSwitch(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SWITCH, .switch_cfg = &static_cast<const FormaUISwitchNode&>(FormaUISwitchNode{__VA_ARGS__})}))
#define FuiSlider(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SLIDER, .slider = &static_cast<const FormaUISliderNode&>(FormaUISliderNode{__VA_ARGS__})}))
#define FuiSpinner(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SPINNER, .spinner = &static_cast<const FormaUISpinnerNode&>(FormaUISpinnerNode{__VA_ARGS__})}))
#define FuiProgress(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_PROGRESS, .progress = &static_cast<const FormaUIProgressNode&>(FormaUIProgressNode{__VA_ARGS__})}))
#define FuiImage(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_IMAGE, .image = &static_cast<const FormaUIImageNode&>(FormaUIImageNode{__VA_ARGS__})}))
#define FuiSeparator(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SEPARATOR, .separator = &static_cast<const FormaUISeparatorNode&>(FormaUISeparatorNode{__VA_ARGS__})}))
#define FuiRecycler(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_RECYCLER, .recycler = &static_cast<const FormaUIRecyclerNode&>(FormaUIRecyclerNode{__VA_ARGS__})}))
#else
#define FuiBox(...) (&(const FormaUINode){.kind = FORMA_UI_BOX, .box = &(const FormaUIBoxNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiFloat(...) (&(const FormaUINode){.kind = FORMA_UI_FLOAT, .fbox = &(const FormaUIFloatNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiLabel(...) (&(const FormaUINode){.kind = FORMA_UI_LABEL, .label = &(const FormaUILabelNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiButton(...) (&(const FormaUINode){.kind = FORMA_UI_BUTTON, .button = &(const FormaUIButtonNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiInput(...) (&(const FormaUINode){.kind = FORMA_UI_INPUT, .input = &(const FormaUIInputNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiCheckbox(...) (&(const FormaUINode){.kind = FORMA_UI_CHECKBOX, .checkbox = &(const FormaUICheckboxNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiSwitch(...) (&(const FormaUINode){.kind = FORMA_UI_SWITCH, .switch_cfg = &(const FormaUISwitchNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiSlider(...) (&(const FormaUINode){.kind = FORMA_UI_SLIDER, .slider = &(const FormaUISliderNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiSpinner(...) (&(const FormaUINode){.kind = FORMA_UI_SPINNER, .spinner = &(const FormaUISpinnerNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiProgress(...) (&(const FormaUINode){.kind = FORMA_UI_PROGRESS, .progress = &(const FormaUIProgressNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiImage(...) (&(const FormaUINode){.kind = FORMA_UI_IMAGE, .image = &(const FormaUIImageNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiSeparator(...) (&(const FormaUINode){.kind = FORMA_UI_SEPARATOR, .separator = &(const FormaUISeparatorNode){.forma_reserved = false, __VA_ARGS__}})
#define FuiRecycler(...) (&(const FormaUINode){.kind = FORMA_UI_RECYCLER, .recycler = &(const FormaUIRecyclerNode){.forma_reserved = false, __VA_ARGS__}})
#endif

/* Компонент-функция; обычно FormaUIComponent — static const объект. Аргумент
 * берётся целиком (variadic): запятые внутри {...} инициализатора не разделяют
 * аргументы макроса. */
#ifdef __cplusplus
#define FuiComponent(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_COMPONENT, .component = &static_cast<const FormaUIComponentNode&>(FormaUIComponentNode{.component = (__VA_ARGS__)})}))
#else
#define FuiComponent(...) (&(const FormaUINode){.kind = FORMA_UI_COMPONENT, .component = &(const FormaUIComponentNode){.component = (__VA_ARGS__)}})
#endif

/* Дизайнатор-инжектор дочерних узлов: FuiChildren(a, b, ...) раскрывается во
 * фрагмент `.children = &(const FormaUIChildren){...}` и употребляется только
 * внутри initializer-списка узла. Ноль или более дочерних узлов: FuiChildren()
 * — валидный пустой список (эквивалент .children = NULL). C++20: временный
 * массив узлов живёт до конца полного выражения (forma_ui_children_of/
 * FormaTempArray ниже), builder копирует ссылки сразу. */
#ifdef __cplusplus
#if __cplusplus >= 202002L
#define FuiChildren(...) .children = &static_cast<const FormaUIChildren&>( \
	forma_ui_children_of(FormaTempArray{__VA_ARGS__ __VA_OPT__(,) forma_ui_children_end()}))
#else
#define FuiChildren(...) .children = &(const FormaUIChildren){ \
	.items = (const FormaUINode *const[]){(const FormaUINode *)0, __VA_ARGS__} + 1, \
	.count = sizeof((const FormaUINode *const[]){(const FormaUINode *)0, __VA_ARGS__}) / sizeof(const FormaUINode *) - 1u \
}
#endif
#else
/* Строгий C17: в пустом вызове __VA_ARGS__ не даёт ни токена, поэтому
 * терминатор не может стоять ПОСЛЕ списка (остаётся висячая запятая
 * `{, NULL}` — вне ISO до C23). Схема pad-first: ведущий
 * нулевой элемент всегда присутствует (`{0,}` с валидным trailing comma),
 * .items смещается на него (+1), count = sizeof-1. Пустой FuiChildren():
 * items = one-past-end (не разыменовывается при count 0), count = 0. */
#define FuiChildren(...) .children = &(const FormaUIChildren){ \
	.items = (const FormaUINode *const[]){(const FormaUINode *)0, __VA_ARGS__} + 1, \
	.count = sizeof((const FormaUINode *const[]){(const FormaUINode *)0, __VA_ARGS__}) / sizeof(const FormaUINode *) - 1u \
}
#endif

/* Дизайнатор-инжектор подписок уровня виджета: FuiEvents(.on_down = cb,
 * .userdata = ud) раскрывается во фрагмент `.events = &(const FormaUIEvents)
 * {...}` и употребляется только внутри initializer-списка узла. FuiEvents()
 * без аргументов легален: ведущий designator .forma_reserved (D13-паттерн)
 * даёт валидный trailing-comma список. В C++20 дизайнаторы аргументов идут
 * в порядке объявления членов FormaUIEvents (колбэки до userdata). */
#ifdef __cplusplus
#define FuiEvents(...) .events = &static_cast<const FormaUIEvents&>(FormaUIEvents{.forma_reserved = true, __VA_ARGS__})
#else
#define FuiEvents(...) .events = &(const FormaUIEvents){.forma_reserved = true, __VA_ARGS__}
#endif

FORMA_EXTERN_C_END

#ifdef __cplusplus
#if __cplusplus >= 202002L
// Маркер конца списка: FuiChildren(...) добавляет его как последний
// элемент, forma_ui_children_of срезает — пустой FuiChildren() остаётся
// корректным (count = 0) без расширения FormaTempArray.
inline const FormaUINode *forma_ui_children_end(void) {
	static const FormaUINode sentinel = {.kind = FORMA_UI_NONE, .box = nullptr};
	return &sentinel;
}
template <typename T, size_t N>
inline FormaUIChildren forma_ui_children_of(const FormaTempArray<T, N> &store) {
	static_assert(N > 0, "FuiChildren invariant: sentinel element missing");
	FormaUIChildren children;
	children.items = store.items;
	children.count = (store.items[N - 1] == forma_ui_children_end()) ? N - 1 : N;
	return children;
}
#endif
#endif

#endif
