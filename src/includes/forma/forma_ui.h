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
 * Дерево описывается временными дескрипторами через FUI-макросы и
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
 *   - FUI-макросы создают вложенные compound literals (узел-обёртка
 *     FormaUINode и его описание FormaUI<Kind>Node) в вызывающем блоке.
 *     Дескрипторы валидны до конца блока; build/add/popup обязаны завершить
 *     чтение всех описаний до возврата — так и происходит. Хранить указатели
 *     на дескрипторы дольше вызывающего выражения/блока запрещено.
 *   - Строки text/name/placeholder не копируются дескрипторами; их копируют
 *     конструкторы виджетов по общим правилам императивного API (callback-и
 *     userdata не копируются никогда).
 *   - Массив FUI_CHILDREN временный; читается при материализации.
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
	FORMA_UI_ERR_ADD,             /* forma_widget_add отклонил (parent без accepts_children и т.п.) */
	FORMA_UI_ERR_EVENT,           /* forma_widget_on отклонил подписку (OOM) */
	FORMA_UI_ERR_DEPTH,           /* глубина дерева превысила установленный предел */
	FORMA_UI_ERR_ROOT_KIND,       /* forma_ui_build: корень не Box/FloatLayout */
	FORMA_UI_ERR_ROOT_INSTALL,    /* forma_ui_build: окно занято либо set_root отклонён */
	FORMA_UI_ERR_COMPONENT,       /* компонент-функция вернула неудачу */
	FORMA_UI_ERR_THREAD,          /* вызов из потока, не являющегося владельцем runtime */
	FORMA_UI_ERR_META             /* более одного meta_titlebar_self=true в одном декларативном описании */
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
 * строит содержимое под parent через forma_ui_add (обычно с FUI-макросами).
 *
 * Контракт при неудаче: callback должен сам удалить созданное им (у него
 * есть parent), либо быть готовым к откату всей сборки вызывающей стороной.
 * Возврат результата ошибки пробрасывается как FORMA_UI_ERR_COMPONENT.
 *
 * .out внутри содержимого компонента не поддерживается: дескрипторы
 * компонента временны, гарантий отката для них нет — получайте виджеты
 * через .name и forma_window_find_widget либо собственные переменные.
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
 */
typedef struct {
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
 * явные нули — forma_metric(0), forma_rgba(0,0,0,0), forma_bool(false) —
 * сохраняются через set-флаги) плюс универсальные узловые свойства:
 *
 *   - pos_x/pos_y (FormaPos, unset — не менять): forma_widget_set_position;
 *   - weight (0 — не менять; <= 0 отклоняется setter'ом — FORMA_UI_ERR_
 *     PROPERTY): forma_widget_set_weight;
 *   - font (NULL — не менять; шрифт чужого Window отклоняется):
 *     forma_widget_set_font; наследования от контейнеров нет: шрифт
 *     действует только на сам виджет узла и не распространяется на children;
 *   - font_size (0 — не менять; конечное > 0 — локальное переопределение
 *     размера текста виджета): forma_widget_set_font_size. Базой служит
 *     font узла (.font) либо default font Window; размер применяется через
 *     кэшированный вариант того же шрифта — без forma_font_set_size и без
 *     перестроения атласа на кадр (см. forma_widget.h);
 *   - tooltip (NULL — не задавать; непустая строка копируется виджетом,
 *     пустая хранится, но не отображается): forma_widget_set_tooltip.
 *     Отображение, задержка и позиционирование — общая механика tooltip
 *     уровня Window (forma_widget.h/forma_tooltip.h), собственной логики
 *     у декларативного слоя нет;
 *   - draggable (false — не менять; true делегируется
 *     forma_widget_set_draggable): область виджета используется
 *     custom-titlebar окном как native draggable region для перетаскивания
 *     окна. Сам виджет остаётся обычным interactive виджетом — hover,
 *     click, focus и tooltip работают без изменений; свойство не
 *     наследуется children и не зависит от вида виджета;
 *   - meta_titlebar_self (false — не менять; true делегируется
 *     forma_window_set_custom_titlebar): виджет узла становится custom
 *     titlebar своего Window. Требования императивного API действуют
 *     полностью: виджет должен быть attached и видим — скрытый узел
 *     (в том числе из-за скрытого предка) даёт FORMA_UI_ERR_PROPERTY.
 *     Два и более узла с meta_titlebar_self=true в одном описании
 *     отклоняются как FORMA_UI_ERR_META до создания каких-либо виджетов;
 *     назначение в разных вызовах (build/add/popup, содержимое компонент)
 *     перекрывает прежний titlebar — как повторный императивный вызов.
 *     Уничтожение виджета-titlebar, включая откат неудачной сборки,
 *     автоматически возвращает native decorations;
 *   - events (NULL — без подписок): FormaUIEvents уровня виджета;
 *   - out — выходной указатель: после успешной материализации
 *     соответствующего узла *out получает виджет. При отказе сборки все
 *     заполненные .out описанного дерева очищаются в NULL. Указатель должен
 *     оставаться валидным до завершения вызова build/add/popup;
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
	/* Зеркало FormaBoxConfig. */
	FormaBoxDirectionValue direction;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaPadding padding;
	FormaSpacing spacing;
	FormaColor background;
	FormaMetric radius;
	FormaBool scrollable;
	FormaEffects effects;
	const char *name;
	FormaBoxJustifyValue justify;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIBoxNode;

typedef struct {
	/* Зеркало FormaFloatConfig. */
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaPadding padding;
	FormaColor background;
	FormaMetric radius;
	FormaBool scrollable;
	FormaEffects effects;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIFloatNode;

typedef struct {
	/* Зеркало FormaLabelConfig. */
	const char *text;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor text_color;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric radius;
	FormaTextAlign alignment;
	FormaTextVerticalAlign vertical_alignment;
	FormaTextOverflow overflow;
	FormaEffects effects;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUILabelNode;

typedef struct {
	/* Зеркало FormaButtonConfig. */
	const char *text;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor text_color;
	FormaColor hover_text_color;
	FormaColor active_text_color;
	FormaColor border_color;
	FormaMetric border_width;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric radius;
	FormaButtonAlign alignment;
	FormaTextOverflow overflow;
	FormaBool disabled;
	FormaEffects effects;
	FormaButtonClickFn on_click;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIButtonNode;

typedef struct {
	/* Зеркало FormaInputConfig. */
	const char *text;
	const char *placeholder;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor focus_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor border_color;
	FormaColor cursor_color;
	FormaColor selection_color;
	FormaColor selected_text_color;
	FormaMetric border_width;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric cursor_width;
	FormaInputCaret caret;
	FormaMetric radius;
	size_t max_length;
	FormaBool read_only;
	FormaBool select_all_on_focus;
	FormaBool multiline;
	FormaInputFilter filter;
	FormaInputChangeFn on_change;
	FormaInputSubmitFn on_submit;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIInputNode;

typedef struct {
	/* Зеркало FormaCheckboxConfig. */
	FormaBool checked;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor mark_color;
	FormaMetric indicator_size;
	FormaMetric mark_inset;
	FormaMetric radius;
	FormaBool disabled;
	FormaCheckboxChangeFn on_change;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUICheckboxNode;

typedef struct {
	/* Зеркало FormaSwitchConfig. */
	FormaBool checked;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor checked_background;
	FormaColor thumb_color;
	FormaMetric radius;
	FormaMetric thumb_padding;
	FormaBool disabled;
	FormaSwitchChangeFn on_change;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUISwitchNode;

typedef struct {
	/* Зеркало FormaSliderConfig. */
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaFloat step;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor fill_color;
	FormaColor fill_hover_color;
	FormaColor fill_active_color;
	FormaColor thumb_color;
	FormaColor thumb_hover_color;
	FormaColor thumb_active_color;
	FormaColor thumb_border_color;
	FormaMetric track_height;
	FormaMetric radius;
	FormaMetric thumb_width;
	FormaMetric thumb_height;
	FormaMetric thumb_radius;
	FormaMetric thumb_border_width;
	FormaBool disabled;
	FormaSliderChangeFn on_change;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUISliderNode;

typedef struct {
	/* Зеркало FormaSpinnerConfig. */
	FormaSpinnerValues values;
	FormaSpinnerSelection selected;
	const char *placeholder;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor hover_background;
	FormaColor active_background;
	FormaColor open_background;
	FormaColor text_color;
	FormaColor placeholder_color;
	FormaColor border_color;
	FormaMetric border_width;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric radius;
	FormaSpinnerAlign alignment;
	FormaBool disabled;
	FormaColor indicator_color;
	FormaMetric indicator_size;
	FormaMetric indicator_spacing;
	FormaColor popup_background;
	FormaColor popup_border_color;
	FormaMetric popup_border_width;
	FormaMetric popup_padding;
	FormaMetric popup_offset;
	FormaMetric popup_radius;
	FormaColor item_background;
	FormaColor item_hover_background;
	FormaColor item_active_background;
	FormaColor selected_item_background;
	FormaColor item_text_color;
	FormaColor item_hover_text_color;
	FormaColor selected_item_text_color;
	FormaMetric item_height;
	FormaMetric item_padding_x;
	FormaMetric item_spacing;
	FormaMetric item_radius;
	size_t max_visible_items;
	FormaSpinnerSelectFn on_select;
	void *userdata;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUISpinnerNode;

typedef struct {
	/* Зеркало FormaProgressConfig. */
	FormaFloat min;
	FormaFloat max;
	FormaFloat value;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	FormaColor fill_color;
	FormaMetric track_height;
	FormaMetric radius;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIProgressNode;

typedef struct {
	/* Зеркало FormaImageConfig. */
	FormaImage *source;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaImageFit fit;
	FormaImageHorizontalAlign horizontal_alignment;
	FormaImageVerticalAlign vertical_alignment;
	FormaImageRegion region;
	FormaColor tint;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUIImageNode;

typedef struct {
	/* Зеркало FormaSeparatorConfig. */
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor color;
	FormaMetric thickness;
	FormaMetric dash_length;
	FormaMetric gap_length;
	FormaSeparatorStyle style;
	FormaSeparatorOrientation orientation;
	const char *name;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
} FormaUISeparatorNode;

typedef struct {
	/* Зеркало FormaRecyclerConfig. */
	const char *name;
	FormaBoxDirectionValue direction;
	FormaSize width;
	FormaSize height;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaPadding padding;
	FormaSpacing spacing;
	FormaColor background;
	FormaMetric radius;
	FormaBool scrollable;
	FormaEffects effects;
	FormaBoxJustifyValue justify;
	FormaMetric default_item_height;
	FormaRecyclerHeightFn height_fn;
	void *height_userdata;
	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;
	uint32_t max_instances;
	FormaMetric overscan;
	/* Универсальные свойства узла и композиция. */
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	FormaFont *font;
	float font_size;
	const char *tooltip;
	bool draggable;
	bool meta_titlebar_self;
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
 * union: несовпадение типа описания и kind ловится компилятором (у FUI-макросов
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
 * Отказ: построенное поддерево удаляется целиком, окно остаётся без корня,
 * заполненные .out очищаются, возвращается диагностика первого отказа.
 * Старое дерево к этому моменту уже уничтожено. Средств сохранить его
 * через API нет: runtime допускает единственное живое окно
 * (forma_runtime_start отклоняет второе), а перенос виджетов между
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
 * поддерево удаляется, содержимое parent, построенное раньше, не трогается;
 * .out очищаются.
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
 * оборачивайте в FUI_BOX. RecyclerView-шаблоны регистрируются обычным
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
 * несколько виджетов оборачивайте в FUI_BOX. Дескриптора окна в декларативном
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
 * FUI-макросы создают указатель на временный FormaUINode-обёртку, чей
 * union-член указывает на временный FormaUI<Kind>Node с плоским списком
 * свойств: поля конфигурации соответствующего вида (те же имена, что у
 * forma_*_config) плюс узловые поля .children/.events/.out/.pos_x/.pos_y/
 * .weight/.font/.font_size/.tooltip.
 *
 *   forma_ui_build(window, FUI_BOX(
 *       .width = forma_size_fill(), .height = forma_size_fill(),
 *       .direction = forma_box_direction(FORMA_BOX_VERTICAL),
 *       .spacing = forma_spacing(12.0f),
 *       .children = FUI_CHILDREN(
 *           FUI_LABEL(.text = "Hello", .font = title_font),
 *           FUI_BUTTON(.text = "Ok", .on_click = on_click,
 *               .events = &(const FormaUIEvents){.on_down = on_down})
 *       ),
 *       .out = &panel
 *   ));
 *
 * Макрос инжектирует только .kind и union-член; остальное — единый
 * designated-список описания узла. Нулевая инициализация неуказанных полей
 * даёт те же значения по умолчанию, что и нулевой forma_*_config
 * императивного API; явные нулевые значения сохраняются через set-флаги
 * FormaMetric/FormaColor/FormaBool/FormaSize и UNSET=0 перечислений.
 */

#ifdef __cplusplus
#define FUI_BOX(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BOX, .box = &static_cast<const FormaUIBoxNode&>(FormaUIBoxNode{__VA_ARGS__})}))
#define FUI_FLOAT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_FLOAT, .fbox = &static_cast<const FormaUIFloatNode&>(FormaUIFloatNode{__VA_ARGS__})}))
#define FUI_LABEL(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_LABEL, .label = &static_cast<const FormaUILabelNode&>(FormaUILabelNode{__VA_ARGS__})}))
#define FUI_BUTTON(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BUTTON, .button = &static_cast<const FormaUIButtonNode&>(FormaUIButtonNode{__VA_ARGS__})}))
#define FUI_INPUT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_INPUT, .input = &static_cast<const FormaUIInputNode&>(FormaUIInputNode{__VA_ARGS__})}))
#define FUI_CHECKBOX(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_CHECKBOX, .checkbox = &static_cast<const FormaUICheckboxNode&>(FormaUICheckboxNode{__VA_ARGS__})}))
#define FUI_SWITCH(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SWITCH, .switch_cfg = &static_cast<const FormaUISwitchNode&>(FormaUISwitchNode{__VA_ARGS__})}))
#define FUI_SLIDER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SLIDER, .slider = &static_cast<const FormaUISliderNode&>(FormaUISliderNode{__VA_ARGS__})}))
#define FUI_SPINNER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SPINNER, .spinner = &static_cast<const FormaUISpinnerNode&>(FormaUISpinnerNode{__VA_ARGS__})}))
#define FUI_PROGRESS(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_PROGRESS, .progress = &static_cast<const FormaUIProgressNode&>(FormaUIProgressNode{__VA_ARGS__})}))
#define FUI_IMAGE(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_IMAGE, .image = &static_cast<const FormaUIImageNode&>(FormaUIImageNode{__VA_ARGS__})}))
#define FUI_SEPARATOR(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SEPARATOR, .separator = &static_cast<const FormaUISeparatorNode&>(FormaUISeparatorNode{__VA_ARGS__})}))
#define FUI_RECYCLER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_RECYCLER, .recycler = &static_cast<const FormaUIRecyclerNode&>(FormaUIRecyclerNode{__VA_ARGS__})}))
#else
#define FUI_BOX(...) (&(const FormaUINode){.kind = FORMA_UI_BOX, .box = &(const FormaUIBoxNode){__VA_ARGS__}})
#define FUI_FLOAT(...) (&(const FormaUINode){.kind = FORMA_UI_FLOAT, .fbox = &(const FormaUIFloatNode){__VA_ARGS__}})
#define FUI_LABEL(...) (&(const FormaUINode){.kind = FORMA_UI_LABEL, .label = &(const FormaUILabelNode){__VA_ARGS__}})
#define FUI_BUTTON(...) (&(const FormaUINode){.kind = FORMA_UI_BUTTON, .button = &(const FormaUIButtonNode){__VA_ARGS__}})
#define FUI_INPUT(...) (&(const FormaUINode){.kind = FORMA_UI_INPUT, .input = &(const FormaUIInputNode){__VA_ARGS__}})
#define FUI_CHECKBOX(...) (&(const FormaUINode){.kind = FORMA_UI_CHECKBOX, .checkbox = &(const FormaUICheckboxNode){__VA_ARGS__}})
#define FUI_SWITCH(...) (&(const FormaUINode){.kind = FORMA_UI_SWITCH, .switch_cfg = &(const FormaUISwitchNode){__VA_ARGS__}})
#define FUI_SLIDER(...) (&(const FormaUINode){.kind = FORMA_UI_SLIDER, .slider = &(const FormaUISliderNode){__VA_ARGS__}})
#define FUI_SPINNER(...) (&(const FormaUINode){.kind = FORMA_UI_SPINNER, .spinner = &(const FormaUISpinnerNode){__VA_ARGS__}})
#define FUI_PROGRESS(...) (&(const FormaUINode){.kind = FORMA_UI_PROGRESS, .progress = &(const FormaUIProgressNode){__VA_ARGS__}})
#define FUI_IMAGE(...) (&(const FormaUINode){.kind = FORMA_UI_IMAGE, .image = &(const FormaUIImageNode){__VA_ARGS__}})
#define FUI_SEPARATOR(...) (&(const FormaUINode){.kind = FORMA_UI_SEPARATOR, .separator = &(const FormaUISeparatorNode){__VA_ARGS__}})
#define FUI_RECYCLER(...) (&(const FormaUINode){.kind = FORMA_UI_RECYCLER, .recycler = &(const FormaUIRecyclerNode){__VA_ARGS__}})
#endif

/* Компонент-функция; обычно FormaUIComponent — static const объект. Аргумент
 * берётся целиком (variadic): запятые внутри {...} инициализатора не разделяют
 * аргументы макроса. */
#ifdef __cplusplus
#define FUI_COMPONENT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_COMPONENT, .component = &static_cast<const FormaUIComponentNode&>(FormaUIComponentNode{.component = (__VA_ARGS__)})}))
#else
#define FUI_COMPONENT(...) (&(const FormaUINode){.kind = FORMA_UI_COMPONENT, .component = &(const FormaUIComponentNode){.component = (__VA_ARGS__)}})
#endif

/* Один или более дочерних узлов; без детей задайте .children = NULL (по умолчанию).
 * C++20: временный массив узлов живёт до конца полного выражения
 * (forma_ui_children_of/FormaTempArray ниже), builder копирует ссылки сразу. */
#ifdef __cplusplus
#if __cplusplus >= 202002L
#define FUI_CHILDREN(...) (&static_cast<const FormaUIChildren&>(forma_ui_children_of(FormaTempArray{__VA_ARGS__})))
#else
#define FUI_CHILDREN(...) (&(const FormaUIChildren){ \
	.items = (const FormaUINode *const[]){__VA_ARGS__}, \
	.count = sizeof((const FormaUINode *const[]){__VA_ARGS__}) / sizeof(const FormaUINode *) \
})
#endif
#else
#define FUI_CHILDREN(...) (&(const FormaUIChildren){ \
	.items = (const FormaUINode *const[]){__VA_ARGS__}, \
	.count = sizeof((const FormaUINode *const[]){__VA_ARGS__}) / sizeof(const FormaUINode *) \
})
#endif

FORMA_EXTERN_C_END

#ifdef __cplusplus
#if __cplusplus >= 202002L
template <typename T, size_t N>
inline FormaUIChildren forma_ui_children_of(const FormaTempArray<T, N> &store) {
	static_assert(N > 0, "FUI_CHILDREN requires at least one child; use .children = NULL for none");
	FormaUIChildren children;
	children.items = store.items;
	children.count = N;
	return children;
}
#endif
#endif

#endif
