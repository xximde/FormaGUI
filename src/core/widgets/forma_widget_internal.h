#ifndef FORMA_WIDGET_INTERNAL_H
#define FORMA_WIDGET_INTERNAL_H

#include <float.h>
#include <math.h>
#include <stdbool.h>

#include <forma/forma_types.h>

#include "core/events/forma_event_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/tree/forma_traversal_internal.h"

typedef struct FormaFont FormaFont;
typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
typedef struct FormaWidgetClass FormaWidgetClass;
typedef struct FormaScrollState FormaScrollState;
typedef struct FormaTree FormaTree;
typedef struct FormaPlatformWindow FormaPlatformWindow;
struct nk_context;
struct nk_rect;

typedef enum {
	FORMA_WIDGET_CAP_NONE = 0,
	FORMA_WIDGET_CAP_LAYOUT_ROOT = 1u << 0
} FormaWidgetCapabilities;

typedef enum {
	FORMA_WIDGET_AXIS_WIDTH,
	FORMA_WIDGET_AXIS_HEIGHT
} FormaWidgetAxis;

typedef struct {
	float width;
	float height;
} FormaWidgetSize;

typedef FormaVisitResult (*FormaWidgetEnterFn)(FormaWidget *widget, void *context);
typedef void (*FormaWidgetChildrenBeginFn)(FormaWidget *widget, void *context);
typedef void (*FormaWidgetBeforeChildFn)(FormaWidget *widget, FormaWidget *child, void *context);
typedef void (*FormaWidgetLeaveFn)(FormaWidget *widget, void *context);
typedef FormaWidgetSize (*FormaWidgetMeasureFn)(FormaWidget *widget, void *context);
typedef FormaWidgetSize (*FormaWidgetMeasureConstrainedFn)(FormaWidget *widget, void *context, float available_width);
typedef void (*FormaWidgetDestroyFn)(FormaWidget *widget);

struct FormaWidgetClass {
	unsigned capabilities;
	bool accepts_children;
	FormaWidgetEnterFn enter;
	FormaWidgetChildrenBeginFn children_begin;
	FormaWidgetBeforeChildFn before_child;
	FormaWidgetLeaveFn leave;
	FormaWidgetMeasureFn measure;
	/*
	 * L1: constrained-измерение — предпочтительный размер при заданной
	 * доступной ширине (Label WRAP, вертикальный Box, FloatLayout).
	 * NULL или неконечная/отрицательная available_width — деградация к
	 * unconstrained measure.
	 */
	FormaWidgetMeasureConstrainedFn measure_constrained;
	FormaWidgetDestroyFn destroy;
	/*
	 * Хранилище прокрутки контейнера; NULL для не-контейнеров и
	 * контейнеров с scrollable = false. Routing ходит по цепочке
	 * родителей через этот hook; реализуется только Box и FloatLayout.
	 */
	FormaScrollState *(*scroll_state)(FormaWidget *widget);
	/*
	 * Доступность виджета для ввода (disabled-состояние); NULL считается
	 * доступным. Реализуется интерактивными виджетами с собственным
	 * disabled-состоянием (button, checkbox, switch, spinner, slider);
	 * читается target resolution в момент вызова, не кешируется.
	 */
	bool (*is_enabled)(const FormaWidget *widget);
	/*
	 * Участвует в фокус-навигации (Tab-порядок, клавиатурная активация,
	 * forma_widget_set_focus); NULL/0 - не focusable. Битовая маска не
	 * используется: классы статичны, поле задают конструкторы через
	 * статический класс.
	 */
	bool focusable;
	/*
	 * Клавиатурная активация focused виджета (Enter/Space); NULL - виджет
	 * без активации. Реализуется action-виджетами (button, checkbox,
	 * switch). Вызывается из Focus-фазы Event Core, до traversal.
	 */
	void (*activate)(FormaWidget *widget);
	/*
	 * F2: собственная клавиатура focused виджета (KEY_DOWN, включая
	 * автоповтор). Вызывается из Focus-фазы после доставки события
	 * подписчикам и до клавиатурных дефолтов (Tab/Enter/Space); true -
	 * клавиша потреблена виджетом: дефолты и нативное потребление Nuklear
	 * подавляются (event.default_prevented). Disabled-виджет клавиши не
	 * получает (форма фильтра - candidate-валидация фокуса). NULL - виджет
	 * без собственной клавиатуры.
	 */
	bool (*key)(FormaWidget *widget, uint32_t keycode, uint32_t mods, bool repeat);
	/*
	 * Единый lifetime-протокол уничтожения unattached-виджета: класс
	 * перехватывает запрос немедленного освобождения. true — запрос принят
	 * классом (отложен либо выполнен самим классом), forma_widget_destroy /
	 * forma_widget_discard_unchecked немедленное освобождение не выполняют.
	 * NULL — уничтожение разрешено сразу. Реализуется компонентами с
	 * активными операциями: Recycler в mutation-фазе откладывает запрос
	 * флагом destroy_requested, чтобы колбэк не освободил память под
	 * идущей операцией.
	 */
	bool (*request_destroy)(FormaWidget *widget);
};

/*
 * F2: индикатор клавиатурного фокуса — тонкое кольцо по bounds (canvas clip
 * применяется автоматически). radius — визуальный радиус виджета (кольцо
 * повторяет скругление, клампится в половину меньшей стороны). color —
 * акцентный цвет класса виджета (hover/акцент).
 *

 */
void forma_widget_draw_focus_ring(struct FormaWindow *window, struct nk_rect bounds, float radius, FormaColor color);

/* LAY-42: конечность и вхождение в числовой домен кастов Nuklear для
 * layout slot. Источник истины слота — контейнер: Box/Float/Recycler
 * проверяют им выталкиваемый rect до push; общий guard в
 * forma_widget_visit_before_child остаётся для движковых слотов без
 * контейнерного пуша. */
bool forma_widget_nuklear_bounds_safe(struct nk_rect bounds);
/* LAY-15: квант hit/clip-сетки окна (1/scale, fallback 1.0). */
float forma_widget_hit_quantum(const FormaWindow *window);

/*
 * Базовая часть любого concrete widget.
 *
 * draggable определяет только native window hit-test semantics: если
 * custom titlebar включён и курсор находится над этим widget, его область
 * может использоваться для перетаскивания owning Window.
 *
 * Свойство не наследуется children.
 *
 * name — пользовательское имя в hash-индексе Window (name_index). Widget
 * владеет собственной копией строки; буфер widget->name одновременно служит
 * ключом индекса (SH_DEFAULT: индекс хранит указатель без копирования),
 * поэтому запись индекса удаляется до освобождения буфера.
 */
struct FormaWidget {
	FormaObject object;
	FormaWindow *window;
	const FormaWidgetClass *klass;
	FormaDimensions dimensions;
	FormaPos position_x;
	FormaPos position_y;
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
	FormaColor background;
	float rounding;
	FormaFont *font;
	/*
	 * Локальное переопределение размера шрифта (forma_widget_set_font_size);
	 * 0 — собственный размер font (или default font Window). Эффективный
	 * шрифт — size-вариант базового из кэша Window (forma_font_internal.h);
	 * отсутствующий вариант означает деградацию к базовому шрифту.
	 */
	float font_size;
	bool draggable;
	char *name;
	/* Текст tooltip (forma_widget_set_tooltip); собственная копия widget,
	 * освобождается в единой точке уничтожения. NULL — tooltip нет. */
	char *tooltip;

	/*
	 * Layout-свойства child (0.9.2):
	 * weight - доля FILL-ребёнка в main-axis распределении Box
	 *   (water-filling уровня level: size_i = clamp(level * weight_i,
	 *   min_i, max_i)); default 1 воспроизводит прежнее поровну-деление.
	 * pivot - точка child, которую anchor-режимы PX/PERCENT ставят в
	 *   разрешённую координату (0 - начало, 0.5 - центр, 1 - конец);
	 *   CENTER/END имеют собственные фиксированные pivot (0.5/1.0).
	 * Значения по умолчанию: weight 1, pivot (0, 0).
	 */
	float weight;
	float pivot_x;
	float pivot_y;

	/*
	 * Подписки Event Core (forma_widget_on). Владелец - виджет; массив
	 * освобождается в точке уничтожения (forma_widget_events_clear).
	 * pending_remove откладывает физическое удаление до конца dispatch.
	 */
	FormaEventSubscriptionEntry *subscriptions;
	size_t subscription_count;
	size_t subscription_capacity;

	/*
	 * Фактическая геометрия layout slot: заполняется в visit_enter во время
	 * traversal (forma_widget_capture_bounds) полным rect в координатах
	 * клиентской области окна, до clipping предков. bounds_frame хранит
	 * layout_frame прохода, в котором виджет участвовал; актуальность
	 * (stamp == layout_frame || stamp == layout_frame_done) и видимость
	 * проверяет forma_widget_get_bounds — инвалидинг отдельными вызовами
	 * не требуется, скрытые/пропущенные traversal'ом виджеты отсеиваются
	 * сравнением stamp'ов.
	 */
	bool bounds_valid;
	/*
	 * Revision measure-входов виджета (measure cache, см. forma_widget.c).
	 * Повышается touch()-мутаторами свойств и topology-хуками дерева;
	 * кэшированная запись measure валидна, пока revision совпадает.
	 * Поле встраивается в хвостовой padding bounds_valid/bounds_frame,
	 * sizeof(FormaWidget) не меняется.
	 */
	uint32_t measure_revision;
	uint64_t bounds_frame;
	float bounds_x;
	float bounds_y;
	float bounds_w;
	float bounds_h;

	FormaWidget *owner_prev;
	FormaWidget *owner_next;
};

bool forma_widget_init(FormaWidget *widget, FormaWindow *window, const FormaWidgetClass *klass);
bool forma_widget_has_capability(const FormaWidget *widget, FormaWidgetCapabilities capability);
void forma_widget_destroy_unchecked(FormaWidget *widget);
/* S05: уничтожение свежесозданного never-exposed виджета (не в дереве)
 * независимо от render_depth — cleanup провалившихся create/attach. */
bool forma_widget_discard_unattached(FormaWidget *widget);

/*
 * Хранилище подписок: forma_widget_events_on/out_id - регистрация с id окна,
 * off - немедленное удаление вне dispatch и отложенная пометка внутри,
 * clear - освобождение живого виджета (ре-баунд) с отменой внутри dispatch,
 * release - освобождение в точке уничтожения виджета. */
bool forma_widget_events_on(FormaWidget *widget, FormaEventType type, FormaEventCallbackFn callback, void *userdata, FormaSubscription *out_id);
bool forma_widget_events_off(FormaWindow *window, FormaWidget *widget, FormaSubscription id);
void forma_widget_events_clear(FormaWidget *widget);
/* MEM-03: освобождение подписок умирающего виджета: массив снимается с
 * регистрации безусловно, активная доставка узнаёт об этом по эпохе ядра. */
void forma_widget_events_release(FormaWidget *widget);

/* Тестовый хук аллокатора роста массива подписок (инъекция OOM); NULL - realloc. */
extern void *(*forma_widget_subscription_alloc_hook)(void *ptr, size_t size);

/*
 * Имя разбивается на stage-фазу, которая корректно отказывает (недопустимый
 * формат, дубликат имени другого widget, OOM копии, OOM резерва индекса), и
 * commit-фазу, которая не аллоцирует вовсе: slot индекса гарантирован
 * предыдущим reserve. Отказ commit означает только нарушение контракта двух
 * фаз и оставляет и widget, и индекс без изменений.
 *
 * stage: NULL → no-op (конфиги не меняют имя); имя widget → no-op;
 * успех кладёт копию в *staged. register — последний шаг конструктора,
 * при отказе caller уничтожает widget и возвращает NULL.
 */
bool forma_widget_name_stage(FormaWidget *widget, const char *name, char **staged);
void forma_widget_name_commit(FormaWidget *widget, char *staged);
void forma_widget_name_clear(FormaWidget *widget);
bool forma_widget_name_register(FormaWidget *widget, const char *name);

/* Внутренняя re-декларация публичного API: конструкторы валидируют имя до
 * подключения <forma/forma_widget.h> (box/float не подключают его напрямую). */
bool forma_widget_name_valid(const char *name);

FormaWidgetSize forma_widget_measure(FormaWidget *widget, void *context);
/* L1: измерение с ограничением доступной ширины; отсутствие measure_constrained
 * у класса или неконечная/отрицательная ширина — обычный unconstrained measure. */
FormaWidgetSize forma_widget_measure_constrained(FormaWidget *widget, void *context, float available_width);
float forma_widget_resolve_intrinsic_axis(FormaWidget *widget, FormaWidgetAxis axis, void *context);
/* L1: AUTO-ось, измеренная при заданной доступной ширине (высота в вертикальном
 * Box/FloatLayout); FIXED клампится, FILL вносит min — как в
 * forma_widget_resolve_intrinsic_axis. */
float forma_widget_resolve_intrinsic_axis_constrained(FormaWidget *widget, FormaWidgetAxis axis, float available_width, void *context);
float forma_widget_resolve_axis(FormaWidget *widget, FormaWidgetAxis axis, float fill_size, void *context);
bool forma_pos_resolve(FormaPos pos, float available, float child_size, float *offset);
/* forma_pos_resolve с pivot: смещение PX/PERCENT дополнительно уменьшается
 * на pivot * child_size; CENTER/END несут собственные pivot и применяют
 * только базовое разрешение. */
bool forma_pos_resolve_pivot(FormaPos pos, float available, float child_size, float pivot, float *offset);
/* Валидность hint позиции (unset — валиден; set — конечное значение и
 * известный режим). Общий для set_position виджетов и спутников (этап 7). */
bool forma_widget_position_valid(FormaPos pos);

bool forma_widget_constraints_valid(const FormaWidget *widget, const FormaConstraints *constraints);
void forma_widget_constraints_apply(FormaWidget *widget, const FormaConstraints *constraints);
bool forma_widget_apply_config_constraints(FormaWidget *widget, const FormaConstraints *constraints);

/* Сохранённые ограничения widget в виде публичной структуры. */
static inline FormaConstraints forma_widget_stored_constraints(const FormaWidget *widget) {
	return (FormaConstraints){
		.min_width = widget->min_width,
		.max_width = widget->max_width,
		.min_height = widget->min_height,
		.max_height = widget->max_height
	};
}

/* Валидация итогового (уже объединённого) набора ограничений: все set-значения
 * конечны и неотрицательны, min <= max для каждой оси. Unset min равен нулю,
 * unset max не ограничивает. */
static inline bool forma_widget_constraints_state_valid(FormaConstraints constraints) {
	float min_w = constraints.min_width.set ? constraints.min_width.value : 0.0f;
	float max_w = constraints.max_width.set ? constraints.max_width.value : FLT_MAX;
	float min_h = constraints.min_height.set ? constraints.min_height.value : 0.0f;
	float max_h = constraints.max_height.set ? constraints.max_height.value : FLT_MAX;
	return isfinite(min_w) && isfinite(max_w) && isfinite(min_h) && isfinite(max_h) &&
		min_w >= 0.0f && max_w >= 0.0f && min_h >= 0.0f && max_h >= 0.0f &&
		min_w <= max_w && min_h <= max_h;
}

/* Клампит разрешённый размер оси в [min, max] widget. Применяется к любому
 * способу разрешения размера: AUTO-измерению, FIXED-значению и FILL-доли
 * parent. Unset min равен нулю, unset max не ограничивает. */
static inline float forma_widget_clamp_axis(float value, FormaMetric min_metric, FormaMetric max_metric) {
	float min_value = min_metric.set ? min_metric.value : 0.0f;
	float max_value = max_metric.set ? max_metric.value : FLT_MAX;
	if (value < min_value) return min_value;
	if (value > max_value) return max_value;
	return value;
}

/*
 * Разрешает обе intrinsic-оси разом: AUTO-измерение ребёнка должно выполняться
 * один раз на проход, поэтому оба габарита берутся из одного measure-вызова.
 * Оба габарита клампятся в [min, max] child, поэтому FILL-ребёнок вносит
 * собственный min в intrinsic-расчёты parent.
 */
static inline FormaWidgetSize forma_widget_measure_both_axes(FormaWidget *child, void *context) {
	FormaSize width = child->dimensions.width;
	FormaSize height = child->dimensions.height;
	FormaWidgetSize measured = {0};
	if (width.mode == FORMA_SIZE_AUTO || height.mode == FORMA_SIZE_AUTO) measured = forma_widget_measure(child, context);
	return (FormaWidgetSize){
		.width = forma_widget_clamp_axis(
			width.mode == FORMA_SIZE_FIXED ? width.value : width.mode == FORMA_SIZE_AUTO ? measured.width : 0.0f,
			child->min_width, child->max_width),
		.height = forma_widget_clamp_axis(
			height.mode == FORMA_SIZE_FIXED ? height.value : height.mode == FORMA_SIZE_AUTO ? measured.height : 0.0f,
			child->min_height, child->max_height)
	};
}

void forma_widget_visit_subtree(FormaTree *tree, FormaWidget *widget, void *context);

FormaSize forma_widget_resolve_size(FormaSize size);

/*
 * Единый гейт built-in взаимодействий (0.9.0-C1). Built-in пути
 * (nk_button_label, toggle-машина, slider drag, spinner click) читают
 * nk->input напрямую и без гейта активируются независимо от выбора цели
 * Forma Event Core. Реализация в forma_widget.c; O(1) на виджет.
 *
 * forma_widget_input_allowed - press-сторона: подавление окна (перехват
 * свежего клика scrollbar'ом, см. forma_scope_set_input_enabled), overlay blocking по
 * позиции курсора и точке нажатия, disable, и когерентность цели: если в
 * этом кадре был DOWN-edge, активировать built-in может только его цель
 * hit-теста (frame_press_target). Кадр без DOWN-edge ничего не запрещает -
 * все click-механики Nuklear edge-gated и в таком кадре не срабатывают.
 *
 * forma_widget_input_release_allowed - release-сторона: те же проверки
 * окружения, но вместо цели пресса - владелец доставки UP этого кадра
 * (frame_release_owner: capture owner, иначе геометрическая цель). Нужна
 * release-активируемым путям (toggle activation, spinner click): жест,
 * начатый на виджете, завершается им же, даже если в том же батче начался
 * чужой пресс.
 */
bool forma_widget_input_allowed(FormaWidget *widget, struct nk_context *nk, bool disabled);
bool forma_widget_input_release_allowed(FormaWidget *widget, struct nk_context *nk, bool disabled);

/*
 * K6: два представления ввода, доступные слою виджетов. FormaWindow здесь —
 * неполный тип (граф включений window -> widget), поэтому виджет не читает
 * window->platform и window->event_core сам. Позиция — Event Core, состояние
 * кнопок и клавиш прокрутки — платформа (FormaPlatformWindow); nk_input для
 * решений Forma больше не источник. Реализация в forma_widget.c.
 */
const FormaPlatformWindow *forma_widget_platform(const FormaWidget *widget);
void forma_widget_cursor(const FormaWidget *widget, float *x, float *y);

#endif
