#ifndef FORMA_TYPES_H
#define FORMA_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

/* Необязательное логическое значение. */
typedef struct {
	bool value;
	bool set;
} FormaBool;

static inline bool forma_bool_is_set(FormaBool value) { return value.set; }
static inline FormaBool forma_bool(bool value) { FormaBool result = {.value = value, .set = true}; return result; }

/* Необязательное числовое значение предметной области. */
typedef struct {
	float value;
	bool set;
} FormaFloat;

static inline bool forma_float_is_set(FormaFloat value) { return value.set; }
static inline FormaFloat forma_float(float value) { FormaFloat result = {.value = value, .set = true}; return result; }

/* Необязательная числовая величина GUI. */
typedef struct {
	float value;
	bool set;
} FormaMetric;

static inline bool forma_metric_is_set(FormaMetric metric) { return metric.set; }
static inline FormaMetric forma_metric(float value) { FormaMetric result = {.value = value, .set = true}; return result; }

/*
 * Отступы контейнера (Box, FloatLayout) по четырём сторонам, px.
 *
 * Unset — не менять поле в set-функциях и нулевые отступы в create.
 * Фабрики: forma_padding — все четыре стороны; forma_padding_xy —
 * left/right = x, top/bottom = y; forma_padding_trbl — стороны в порядке
 * top, right, bottom, left. Реальные позиции детей учитывают именно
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
 * Расстояние между соседними детьми Box по осям, px (не margin).
 *
 * Unset — не менять поле в set-функциях и нулевой spacing в create.
 * Горизонтальный Box использует x, вертикальный — y. Перекрёстная
 * компонента layout'ом не применяется; ненулевая значение принимается
 * конфигом и фиксируется одной INFO-записью SPACING_CROSS_IGNORED (LAY-10).
 */
typedef struct {
	float x;
	float y;
	bool set;
} FormaSpacing;

static inline bool forma_spacing_is_set(FormaSpacing spacing) { return spacing.set; }
static inline FormaSpacing forma_spacing(float value) { FormaSpacing spacing = {.x = value, .y = value, .set = true}; return spacing; }
static inline FormaSpacing forma_spacing_xy(float x, float y) { FormaSpacing spacing = {.x = x, .y = y, .set = true}; return spacing; }

/* Независимое от backend представление RGBA-цвета. */
typedef struct {
	uint8_t r;
	uint8_t g;
	uint8_t b;
	uint8_t a;
	bool set;
} FormaColor;

static inline bool forma_color_is_set(FormaColor color) { return color.set; }
static inline FormaColor forma_rgb(uint8_t r, uint8_t g, uint8_t b) { FormaColor color = {.r = r, .g = g, .b = b, .a = UINT8_C(255), .set = true}; return color; }
static inline FormaColor forma_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { FormaColor color = {.r = r, .g = g, .b = b, .a = a, .set = true}; return color; }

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

typedef struct {
	FormaSize width;
	FormaSize height;
} FormaLayout;

static inline FormaSize forma_size_auto(void) { FormaSize size = {.mode = FORMA_SIZE_AUTO, .value = 0.0f, .set = true}; return size; }
static inline FormaSize forma_size_fill(void) { FormaSize size = {.mode = FORMA_SIZE_FILL, .value = 0.0f, .set = true}; return size; }
static inline FormaSize forma_size_fixed(float value) { FormaSize size = {.mode = FORMA_SIZE_FIXED, .value = value, .set = true}; return size; }
static inline FormaSize forma_size_percent(float value) { FormaSize size = {.mode = FORMA_SIZE_PERCENT, .value = value, .set = true}; return size; }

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
/* C++20-помощник для макросов вида forma_effects/FUI_CHILDREN: временный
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
