#ifndef FORMA_TYPES_H
#define FORMA_TYPES_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "forma_api.h"
#include "forma_color.h"

FORMA_EXTERN_C_BEGIN

/*
 * Идентификатор объекта живого процесса: Window, Widget и других объектов с
 * FormaObject в начале. Монотонно выдаётся ядром при создании объекта, не
 * переиспользуется (при насыщении счётчика новый объект не создаётся) и не
 * меняется при reparent, detach, rename, перестройке или скрытии.
 *
 * Нулевое значение — «идентификатор отсутствует»: оно не назначается ни одному
 * объекту. Идентификатор не является ссылкой: разрешение id в объект выполняют
 * ядерные резолверы — forma_widget_resolve/forma_popup_resolve в области
 * конкретного Window и forma_window_resolve в области процесса — и только для
 * живого объекта. После уничтожения объекта его id перестаёт разрешаться, а
 * новый объект получает собственный id — переиспользования идентификаторов нет
 * даже при переиспользовании имени или памяти.
 */
typedef uint64_t FormaObjectId;

/* Необязательное логическое значение. */
typedef struct {
	bool value;
	bool set;
} FormaBool;

static inline bool forma_bool_is_set(FormaBool value) { return value.set; }
static inline FormaBool forma_bool(bool value) { FormaBool result = {.value = value, .set = true}; return result; }

/* Необязательное числовое значение предметной области (безразмерное:
 * min/max/value/step слайдера и прогресса). */
typedef struct {
	float value;
	bool set;
} FormaFloat;

static inline bool forma_float_is_set(FormaFloat value) { return value.set; }
static inline FormaFloat forma_float(float value) { FormaFloat result = {.value = value, .set = true}; return result; }

/* Необязательная геометрическая величина в логических пикселях.
 * Времязависимые величины выражаются FormaDuration, безразмерные —
 * FormaFloat; FormaMetric для них не используется. */
typedef struct {
	float value;
	bool set;
} FormaMetric;

static inline bool forma_metric_is_set(FormaMetric metric) { return metric.set; }
static inline FormaMetric forma_metric(float value) { FormaMetric result = {.value = value, .set = true}; return result; }

/*
 * Необязательная заимствованная UTF-8 строка (указатель не копируется
 * обёрткой; владение определяется свойством, в котором строка употреблена).
 *
 * Unset — не менять поле в set-функциях и значение по умолчанию в create.
 * forma_string(NULL) — явно установленное отсутствие строки: сброс свойства
 * либо явная пустая строка, где это имеет смысл (пустая unset-строка
 * неотличима от нулевой инициализации).
 */
typedef struct {
	const char *value;
	bool set;
} FormaString;

static inline bool forma_string_is_set(FormaString value) { return value.set; }
static inline FormaString forma_string(const char *value) { FormaString result = {.value = value, .set = true}; return result; }

/*
 * Равномерное скругление углов в логических пикселях. Ноль — прямые углы;
 * отрицательное и не-конечное значение недопустимы (отклонение валидацией
 * конфигурации). Неравномерное (покорнерное) скругление пока не
 * поддерживается.
 */
typedef struct {
	float value;
	bool set;
} FormaRounding;

static inline bool forma_rounding_is_set(FormaRounding rounding) { return rounding.set; }
static inline FormaRounding forma_rounding(float value) { FormaRounding result = {.value = value, .set = true}; return result; }

/*
 * Необязательный счётчик size_t. Отличает явно установленный ноль
 * (forma_count(0)) от отсутствия значения (нулевая инициализация).
 * Обычные счётчики массивов, чья optional-семантика обеспечена парой
 * с NULL-указателем, оборачиваются не механически.
 */
typedef struct {
	size_t value;
	bool set;
} FormaCount;

static inline bool forma_count_is_set(FormaCount count) { return count.set; }
static inline FormaCount forma_count(size_t value) { FormaCount result = {.value = value, .set = true}; return result; }

/*
 * Необязательный промежуток времени. Единое внутреннее представление —
 * секунды (double, SI): диапазон и точность достаточны и для
 * миллисекундных задержек интерфейса, и для будущих таймеров/таймаутов/
 * анимаций (саб-миллисекундная точность сохраняется во всём практическом
 * диапазоне; конвертация в тики платформы выполняется на границе SDL
 * округлением к ближайшему миллисекундному/наносекундному значению).
 * Отрицательная длительность недопустима и отклоняется валидацией
 * потребляющего свойства.
 */
typedef struct {
	double seconds;
	bool set;
} FormaDuration;

static inline bool forma_duration_is_set(FormaDuration duration) { return duration.set; }
static inline FormaDuration forma_duration_ms(double milliseconds) { FormaDuration result = {.seconds = milliseconds / 1000.0, .set = true}; return result; }
static inline FormaDuration forma_duration_sec(double seconds) { FormaDuration result = {.seconds = seconds, .set = true}; return result; }

/*
 * Отступы по четырём сторонам, px. Используется всеми свойствами
 * внутренних отступов: контейнерами (Box, FloatLayout, RecyclerView) и
 * содержимым виджетов (текст, элементы).
 *
 * Unset — не менять поле в set-функциях и нулевые отступы в create.
 * Фабрики: forma_padding — все четыре стороны; forma_padding_xy —
 * left/right = x, top/bottom = y; forma_padding_trbl — стороны в порядке
 * top, right, bottom, left. Реальные позиции содержимого учитывают
 * left и top; суммарные вставки осей — left+right и top+bottom.
 */
typedef struct {
	float top;
	float right;
	float bottom;
	float left;
	bool set;
} FormaPadding;

static inline bool forma_padding_is_set(FormaPadding padding) { return padding.set; }
static inline FormaPadding forma_padding(float value) { FormaPadding padding = {.top = value, .right = value, .bottom = value, .left = value, .set = true}; return padding; }
static inline FormaPadding forma_padding_xy(float x, float y) { FormaPadding padding = {.top = y, .right = x, .bottom = y, .left = x, .set = true}; return padding; }
static inline FormaPadding forma_padding_trbl(float top, float right, float bottom, float left) { FormaPadding padding = {.top = top, .right = right, .bottom = bottom, .left = left, .set = true}; return padding; }

/*
 * Расстояние между соседними детьми контейнера по главной оси, px
 * (не margin). Одно значение обслуживает оба направления: горизонтальный
 * контейнер откладывает его по X, вертикальный — по Y; при смене
 * направления контейнера интервал сохраняется.
 *
 * Unset — не менять поле в set-функциях и нулевой spacing в create.
 */
typedef struct {
	float value;
	bool set;
} FormaSpacing;

static inline bool forma_spacing_is_set(FormaSpacing spacing) { return spacing.set; }
static inline FormaSpacing forma_spacing(float value) { FormaSpacing spacing = {.value = value, .set = true}; return spacing; }

/* UNSET — отсутствие обновления; CLIP — штатное обрезание без маркера. */
typedef enum {
	FORMA_TEXT_OVERFLOW_UNSET,
	FORMA_TEXT_OVERFLOW_CLIP,
	FORMA_TEXT_OVERFLOW_ELLIPSIS,
	FORMA_TEXT_OVERFLOW_WRAP,
	FORMA_TEXT_OVERFLOW_VISIBLE
} FormaTextOverflow;

/* Политика размера widget по одной оси. PERCENT разрешается как доля
 * доступной области родителя по этой оси; в intrinsic-измерении участвует
 * как FILL (только собственный min). */
typedef enum {
	FORMA_SIZE_AUTO,
	FORMA_SIZE_FILL,
	FORMA_SIZE_FIXED,
	FORMA_SIZE_PERCENT
} FormaSizeMode;

typedef struct {
	FormaSizeMode mode;
	float value;
	bool set;
} FormaSize;

static inline bool forma_size_is_set(FormaSize size) { return size.set; }

/* Размеры виджета по обеим осям. Поля независимы: частичное обновление
 * (set-функции) сохраняет unset-ось; агрегатная designated-инициализация
 * задаёт обе оси. */
typedef struct {
	FormaSize width;
	FormaSize height;
} FormaDimensions;

static inline FormaSize forma_size_auto(void) { FormaSize size = {.mode = FORMA_SIZE_AUTO, .value = 0.0f, .set = true}; return size; }
static inline FormaSize forma_size_fill(void) { FormaSize size = {.mode = FORMA_SIZE_FILL, .value = 0.0f, .set = true}; return size; }
static inline FormaSize forma_size_fixed(float value) { FormaSize size = {.mode = FORMA_SIZE_FIXED, .value = value, .set = true}; return size; }
static inline FormaSize forma_size_percent(float value) { FormaSize size = {.mode = FORMA_SIZE_PERCENT, .value = value, .set = true}; return size; }

/* Направление главной оси контейнера. */
typedef enum {
	FORMA_DIRECTION_UNSET = 0,
	FORMA_DIRECTION_VERTICAL,
	FORMA_DIRECTION_HORIZONTAL
} FormaDirection;

/* Распределение свободного места контейнера по главной оси.
 *
 * Свободное место — доступная главная ось минус суммарный размер children
 * и spacing. Действует, только когда остаток положителен: FILL-children
 * с уровнем распределения потребляют остаток целиком, и justify в этом случае
 * no-op. START воспроизводит распределение без justify. */
typedef enum {
	FORMA_JUSTIFY_UNSET = 0,
	FORMA_JUSTIFY_START,
	FORMA_JUSTIFY_CENTER,
	FORMA_JUSTIFY_END,
	FORMA_JUSTIFY_SPACE_BETWEEN,
	FORMA_JUSTIFY_SPACE_EVENLY
} FormaJustify;

/* Горизонтальное выравнивание содержимого. Единый тип для всех свойств
 * горизонтального выравнивания (текст, подпись кнопки, элементы списков,
 * изображения). */
typedef enum {
	FORMA_HORIZONTAL_ALIGN_UNSET = 0,
	FORMA_HORIZONTAL_ALIGN_LEFT,
	FORMA_HORIZONTAL_ALIGN_CENTER,
	FORMA_HORIZONTAL_ALIGN_RIGHT
} FormaHorizontalAlign;

/* Вертикальное выравнивание содержимого. Единый тип для всех свойств
 * вертикального выравнивания. */
typedef enum {
	FORMA_VERTICAL_ALIGN_UNSET = 0,
	FORMA_VERTICAL_ALIGN_TOP,
	FORMA_VERTICAL_ALIGN_CENTER,
	FORMA_VERTICAL_ALIGN_BOTTOM
} FormaVerticalAlign;

/*
 * Граница виджета: цвет и толщина линии по периметру содержимого.
 * Собственного скругления не содержит: форма области задаётся свойством
 * rounding самого виджета (обычный layout — собственным, корневой —
 * rounding окна).
 *
 * Поля независимы: unset-поле не меняет соответствующую часть границы
 * в set-функциях; полностью unset граница не меняет ничего в set и
 * означает границу по умолчанию в create.
 */
typedef struct {
	FormaColor color;
	FormaMetric width;
} FormaBorder;

static inline FormaBorder forma_border(FormaColor color, FormaMetric width) { FormaBorder border = {.color = color, .width = width}; return border; }

/* Ограничения размера widget по обеим осям. Unset min означает ноль,
 * unset max — отсутствие верхней границы. Ограничения применяются к любому
 * size mode: AUTO и FIXED клампятся после разрешения, FILL-распределение
 * parent учитывает их при делении доступного пространства. */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_constraints. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;
} FormaConstraints;

#ifdef __cplusplus
/* C++20: временный объект материализуется через cast к const-ссылке
 * (lvalue) — адрес легален, время жизни — до конца полного выражения,
 * конфиг передаётся create/set-функции немедленно (как compound literal в C). */
#define forma_constraints(...) (&static_cast<const FormaConstraints&>(FormaConstraints{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaConstraints.forma_reserved): пустой
 * вызов forma_constraints() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_constraints(...) (&(FormaConstraints){ .forma_reserved = false, __VA_ARGS__ })
#endif

/* Позиционный hint по одной оси относительно content area родителя.
 * PX задаёт начало, PERCENT — начало как долю area, CENTER — центр child
 * как долю area, END — правый/нижний край child на расстоянии value от
 * правого/нижнего края area (привязка к концу), OUTSET — начало child на
 * value (px) за концевым краем area: value > 0 — снаружи области,
 * value < 0 — внутрь от концевого края; размер child не участвует, отступ
 * сохраняется при любом изменении размера child. Значения percent/center
 * не ограничиваются диапазоном 0..1. */
typedef enum {
	FORMA_POS_PX,
	FORMA_POS_PERCENT,
	FORMA_POS_CENTER,
	FORMA_POS_END,
	FORMA_POS_OUTSET
} FormaPosMode;

typedef struct {
	FormaPosMode mode;
	float value;
	bool set;
} FormaPos;

static inline bool forma_pos_is_set(FormaPos pos) { return pos.set; }
static inline FormaPos forma_pos_px(float value) { FormaPos pos = {.mode = FORMA_POS_PX, .value = value, .set = true}; return pos; }
static inline FormaPos forma_pos_percent(float value) { FormaPos pos = {.mode = FORMA_POS_PERCENT, .value = value, .set = true}; return pos; }
static inline FormaPos forma_pos_center(float value) { FormaPos pos = {.mode = FORMA_POS_CENTER, .value = value, .set = true}; return pos; }
static inline FormaPos forma_pos_end(float value) { FormaPos pos = {.mode = FORMA_POS_END, .value = value, .set = true}; return pos; }
static inline FormaPos forma_pos_outset(float value) { FormaPos pos = {.mode = FORMA_POS_OUTSET, .value = value, .set = true}; return pos; }

/* Контракт квантования пиксельных границ (LAY-16, решение владельца Q1):
 * layout остаётся float-доменом logical space; rendering, clipping и
 * hit-test квантуют каждую границу прямоугольника (x, x+w, y, y+h) — не
 * позицию и размер независимо — округлением от нуля на сетке физического
 * пикселя (квант = logical/display в logical-координатах; 1.0 при 100%
 * DPI). Два примитива, делящие ребро, получают одно значение: зазоров и
 * перекрытий нет, а владелец пикселя в hit-test переворачивается ровно
 * там же, где меняется отрисовка. Субпиксельное позиционирование текста
 * сохраняется: pen advance накапливается в float, снапится только начало
 * глиф-квада. */

/* Фактический прямоугольник widget в координатах клиентской области окна
 * (logical space), вычисленный layout-проходом. Начало — левый верхний угол;
 * width/height — разрешённые размеры, а не AUTO/FILL/FIXED hints.
 * Координаты — layout-домен (float); hit-области публикуются по контракту
 * выше, поэтому get_bounds не является границей кликабельности. */
typedef struct {
	float x;
	float y;
	float width;
	float height;
} FormaRect;

FORMA_EXTERN_C_END

#ifdef __cplusplus
#if __cplusplus >= 202002L
/* C++20-помощник для макросов вида forma_effects/FuiChildren: временный
 * массив с временем жизни полного выражения (эквивалент compound literal
 * массива в C — потребители копируют значения немедленно). CTAD выводит
 * тип и размер из braced-списка. */
template <typename T, size_t N>
struct FormaTempArray {
	const T items[N];
};
/* CTAD по элементам braced-списка: агрегатный вывод не выводит N для
 * членов-массивов, поэтому явный guide по первому элементу. */
template <typename T, typename... Rest>
FormaTempArray(T, Rest&&...) -> FormaTempArray<T, 1 + sizeof...(Rest)>;
#endif
#endif

#endif
