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
 * Дерево описывается временными дескрипторами FormaUINode через FUI-макросы
 * и материализуется forma_ui_build / forma_ui_add / forma_ui_popup в реальные
 * виджеты через существующие конструкторы, forma_widget_add и Event Core.
 * Отдельного layout engine, второго дерева состояний или обязательной
 * сериализации нет: после материализации остаются только обычные FormaWidget.
 *
 * Модель владения дескрипторов:
 *
 *   - FUI-макросы создают compound literals в вызывающем блоке. Дескрипторы
 *     валидны до конца блока; build/add/popup обязаны завершить чтение всех
 *     описаний до возврата — так и происходит. Хранить указатели на
 *     дескрипторы дольше вызывающего выражения/блока запрещено.
 *   - Конфигурации (forma_box_config и т.п.) копируются конструкторами
 *     виджетов по общим правилам императивного API; строки text/name не
 *     копируются и подчиняются правилам соответствующих конфигураций.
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
	FORMA_UI_ERR_CONFIG_MISSING,  /* для kind не задана конфигурация */
	FORMA_UI_ERR_PROPERTY,        /* pos/weight/margin/font узла отклонены setter'ом */
	FORMA_UI_ERR_CREATE,          /* конструктор виджета вернул NULL (OOM/невалидный config) */
	FORMA_UI_ERR_ADD,             /* forma_widget_add отклонил (parent без accepts_children и т.п.) */
	FORMA_UI_ERR_EVENT,           /* forma_widget_on отклонил подписку (OOM) */
	FORMA_UI_ERR_DEPTH,           /* глубина дерева превысила установленный предел */
	FORMA_UI_ERR_ROOT_KIND,       /* forma_ui_build: корень не Box/FloatLayout */
	FORMA_UI_ERR_ROOT_INSTALL,    /* forma_ui_build: окно занято либо set_root отклонён */
	FORMA_UI_ERR_COMPONENT,       /* компонент-функция вернула неудачу */
	FORMA_UI_ERR_THREAD           /* вызов из потока, не являющегося владельцем runtime */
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
 * Описание одного узла. Конфигурация выбирается по kind через анонимный
 * union: несовпадение типа конфигурации и kind ловится компилятором
 * (у FUI-макросов поле выбирается само). Порядок материализации узла:
 * создание виджета, добавление под parent, pos/weight/margin, font,
 * подписки .events, заполнение .out, затем дети.
 *
 * Дополнительные свойства узла (не входящие в конфигурации виджетов):
 *   - pos_x/pos_y (FormaPos, unset — не менять) и margin (0 — не менять;
 *     отрицательный — отказ): применяются forma_widget_set_position/set_margin;
 *   - weight (0 — не менять): применяется forma_widget_set_weight;
 *     значения <= 0 отклоняются (FORMA_UI_ERR_PROPERTY);
 *   - font (NULL — не менять): применяется forma_widget_set_font; font
 *     чужого Window отклоняется (FORMA_UI_ERR_PROPERTY). Наследования от
 *     контейнеров нет: font действует только на сам виджет узла и не
 *     распространяется на children. Для узла FORMA_UI_COMPONENT узловые
 *     свойства, включая font, не применяются (компонент строит содержимое
 *     своими дескрипторами).
 *
 * .out — выходной указатель: после успешной материализации соответствующего
 * узла *out получает виджет. При отказе сборки все заполненные .out
 * описанного дерева очищаются в NULL. Указатель должен оставаться валидным
 * до завершения вызова build/add/popup.
 *
 * .children — набор дочерних описаний; без детей поле не задаётся.
 */
struct FormaUINode {
	FormaUIKind kind;
	union {
		const FormaBoxConfig *box;
		const FormaFloatConfig *fbox;
		const FormaLabelConfig *label;
		const FormaButtonConfig *button;
		const FormaInputConfig *input;
		const FormaCheckboxConfig *checkbox;
		const FormaSwitchConfig *switch_cfg;
		const FormaSliderConfig *slider;
		const FormaSpinnerConfig *spinner;
		const FormaProgressConfig *progress;
		const FormaImageConfig *image;
		const FormaSeparatorConfig *separator;
		const FormaRecyclerConfig *recycler;
		const FormaUIComponent *component;
	};
	const FormaUIChildren *children;
	const FormaUIEvents *events;
	FormaWidget **out;
	FormaPos pos_x;
	FormaPos pos_y;
	float weight;
	float margin;
	FormaFont *font;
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

/* Имя кода ошибки для диагностических сообщений; не NULL. */
FORMA_API const char *forma_ui_error_name(FormaUIError error);

/*
 * FUI-макросы создают указатели на временные FormaUINode. Макрос инжектирует
 * только .kind; остальное — единый designated-список узла: конфигурация
 * соответствующего вида через существующий forma_*_config (имя union-поля
 * совпадает с kind) плюс узловые поля .children/.events/.out/.pos_x/.pos_y/
 * .weight/.margin/.font. Такое разделение единственно возможно в C17:
 * препроцессор не разделяет один список инициализаторов между конфигурацией
 * и узлом, а дублировать узловые поля в 13 конфигурациях нельзя.
 *
 *   forma_ui_build(window, FUI_BOX(
 *       .box = forma_box_config(
 *           .width = forma_size_fill(), .height = forma_size_fill(),
 *           .direction = forma_box_direction(FORMA_BOX_VERTICAL),
 *           .spacing = forma_metric(12.0f)),
 *       .children = FUI_CHILDREN(
 *           FUI_LABEL(.label = forma_label_config(.text = "Hello"),
 *               .font = title_font),
 *           FUI_BUTTON(.button = forma_button_config(.text = "Ok",
 *               .on_click = on_click),
 *               .events = &(const FormaUIEvents){.on_down = on_down})
 *       ),
 *       .out = &panel
 *   ));
 *
 * Задавайте конфигурацию, соответствующую kind; union хранит одну из них.
 */

#ifdef __cplusplus
#define FUI_BOX(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BOX, __VA_ARGS__}))
#define FUI_FLOAT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_FLOAT, __VA_ARGS__}))
#define FUI_LABEL(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_LABEL, __VA_ARGS__}))
#define FUI_BUTTON(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_BUTTON, __VA_ARGS__}))
#define FUI_INPUT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_INPUT, __VA_ARGS__}))
#define FUI_CHECKBOX(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_CHECKBOX, __VA_ARGS__}))
#define FUI_SWITCH(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SWITCH, __VA_ARGS__}))
#define FUI_SLIDER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SLIDER, __VA_ARGS__}))
#define FUI_SPINNER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SPINNER, __VA_ARGS__}))
#define FUI_PROGRESS(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_PROGRESS, __VA_ARGS__}))
#define FUI_IMAGE(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_IMAGE, __VA_ARGS__}))
#define FUI_SEPARATOR(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_SEPARATOR, __VA_ARGS__}))
#define FUI_RECYCLER(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_RECYCLER, __VA_ARGS__}))
#else
#define FUI_BOX(...) (&(const FormaUINode){.kind = FORMA_UI_BOX, __VA_ARGS__})
#define FUI_FLOAT(...) (&(const FormaUINode){.kind = FORMA_UI_FLOAT, __VA_ARGS__})
#define FUI_LABEL(...) (&(const FormaUINode){.kind = FORMA_UI_LABEL, __VA_ARGS__})
#define FUI_BUTTON(...) (&(const FormaUINode){.kind = FORMA_UI_BUTTON, __VA_ARGS__})
#define FUI_INPUT(...) (&(const FormaUINode){.kind = FORMA_UI_INPUT, __VA_ARGS__})
#define FUI_CHECKBOX(...) (&(const FormaUINode){.kind = FORMA_UI_CHECKBOX, __VA_ARGS__})
#define FUI_SWITCH(...) (&(const FormaUINode){.kind = FORMA_UI_SWITCH, __VA_ARGS__})
#define FUI_SLIDER(...) (&(const FormaUINode){.kind = FORMA_UI_SLIDER, __VA_ARGS__})
#define FUI_SPINNER(...) (&(const FormaUINode){.kind = FORMA_UI_SPINNER, __VA_ARGS__})
#define FUI_PROGRESS(...) (&(const FormaUINode){.kind = FORMA_UI_PROGRESS, __VA_ARGS__})
#define FUI_IMAGE(...) (&(const FormaUINode){.kind = FORMA_UI_IMAGE, __VA_ARGS__})
#define FUI_SEPARATOR(...) (&(const FormaUINode){.kind = FORMA_UI_SEPARATOR, __VA_ARGS__})
#define FUI_RECYCLER(...) (&(const FormaUINode){.kind = FORMA_UI_RECYCLER, __VA_ARGS__})
#endif

/* Компонент-функция; обычно FormaUIComponent — static const объект. Аргумент
 * берётся целиком (variadic): запятые внутри {...} инициализатора не разделяют
 * аргументы макроса. */
#ifdef __cplusplus
#define FUI_COMPONENT(...) (&static_cast<const FormaUINode&>(FormaUINode{.kind = FORMA_UI_COMPONENT, .component = (__VA_ARGS__)}))
#else
#define FUI_COMPONENT(...) (&(const FormaUINode){.kind = FORMA_UI_COMPONENT, .component = (__VA_ARGS__)})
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
