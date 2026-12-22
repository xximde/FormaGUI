#ifndef FORMA_COLOR_H
#define FORMA_COLOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

/*
 * Канонический цвет FormaGUI (R03, RD-01).
 *
 * Представление: RGBA32F — линейный свет (linear RGB), primaries sRGB,
 * точка белого D65, альфа straight (не premultiplied), компоненты не
 * ограничены [0, 1]: цвета за пределами sRGB хранятся без искажений.
 * set=false — «отсутствие значения» (та же грамматика, что FormaBool:
 * unset не участвует в set-функциях и интерпретируется конструкторами
 * как нулевой/дефолтный цвет).
 *
 * Кодирование в sRGB выполняется только на границах представления
 * (конструкторы u8/u8f-входов, декомпозиции в кодированные модели,
 * рендер-бэкенд на выводе) — нигде внутри преобразований и операций.
 *
 * Единый контракт входов (RD-04):
 *   - NaN или ±Inf в любом входном компоненте — результат unset
 *     (set=false, каналы 0); UB невозможен;
 *   - углы — градусы, нормализуются по модулю 360;
 *   - параметры моделей с ограниченным доменом (s/l/v/w/b, alpha,
 *     CIE L, LCh C, amount/opacity/t) клампятся к домену модели —
 *     это семантика модели, а не гамут-клип;
 *   - sRGB-кодированные входы (rgb/rgbaf/display_p3, каналы hex)
 *     клампятся к [0, 1] — это домен кодирования;
 *   - канонические компоненты цвета не клампятся никогда;
 *   - автоматический гамут-клип при создании запрещён (RD-04);
 *     явное приведение — forma_color_clip_srgb().
 *
 * Операции над unset-цветом возвращают unset. Предикаты определены
 * для unset явно (см. Contracts).
 *
 * Все функции чистые: без аллокаций, без потоков, без скрытого
 * состояния, детерминированы (побитово повторяемы на платформе).
 * Тривиальные функции — static inline (RD-06); вся математика —
 * exported, ровно одна реализация.
 */

/* Канонический цвет: linear RGB, sRGB primaries, D65, straight alpha. */
typedef struct {
	float r;
	float g;
	float b;
	float a;
	bool set;
} FormaColor;

static inline bool forma_color_is_set(FormaColor color) { return color.set; }

static inline FormaColor forma_color_unset(void) { FormaColor color = {0.0f, 0.0f, 0.0f, 0.0f, false}; return color; }

/* Вход — компоненты в линейном свете (уже в каноне); без клампа.
 * NaN/±Inf → unset (единый контракт RD-04). */
FORMA_API FormaColor forma_color_linear_rgb(float r, float g, float b);
FORMA_API FormaColor forma_color_linear_rgba(float r, float g, float b, float a);

/*
 * Замена альфы (RD-03: alpha set); a клампится к [0, 1], NaN/±Inf a →
 * unset (RD-04). Каналы сохраняются байт-в-байт, включая вне-sRGB значения.
 */
static inline FormaColor forma_color_with_alpha(FormaColor color, float a) {
	FormaColor result;
	if (!isfinite(a)) return forma_color_unset();
	result = color;
	result.a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
	result.set = color.set;
	return result;
}

/* Умножение альфы на opacity; opacity клампится к [0, 1], NaN/±Inf → unset. */
static inline FormaColor forma_color_alpha_scale(FormaColor color, float opacity) {
	float k;
	FormaColor result;
	if (!isfinite(opacity)) return forma_color_unset();
	k = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
	result = color;
	result.a = color.a * k;
	return result;
}

/*
 * Точное сравнение каналов: равенство всех четырёх float, set не
 * участвует (сравниваются значения, а не «наличие»). NaN каналов
 * не возникает в set-цветах по контракту конструкторов.
 */
static inline bool forma_color_eq(FormaColor a, FormaColor b) {
	return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

/* ---------------- модели-носители (только декомпозиционные) ---------------- */

/* Линейный RGB (primaries sRGB, D65), без альфы и без клампа. */
typedef struct { float r, g, b; } FormaLinearRGB;
/* CIE XYZ (D65), Y — относительная светлота. */
typedef struct { float x, y, z; } FormaXYZ;
/* CIELAB (D65): L 0..100, a/b — без клампа. */
typedef struct { float l, a, b; } FormaLab;
/* CIELCh (D65): h_deg в [0, 360). */
typedef struct { float l, c, h_deg; } FormaLCh;
/* OKLab (Ottosson): L 0..1 номинально. */
typedef struct { float l, a, b; } FormaOKLab;
/* OKLCh: h_deg в [0, 360). */
typedef struct { float l, c, h_deg; } FormaOKLCh;
/* HSL на sRGB-кодированных значениях (CSS Color 4): s/l 0..1. */
typedef struct { float h_deg, s, l; } FormaHSL;
/* HSV на sRGB-кодированных значениях (CSS Color 4): s/v 0..1. */
typedef struct { float h_deg, s, v; } FormaHSV;
/* HWB на sRGB-кодированных значениях (CSS Color 4): w/b 0..1. */
typedef struct { float h_deg, w, b; } FormaHWB;
/* Display P3-кодированное значение (D65, TRC sRGB), 0..1. */
typedef struct { float r, g, b; } FormaDisplayP3;

/*
 * Пространство интерполяции forma_color_mix (RD-03). UNSET
 * эквивалентен SRGB (дефолт по грамматике unset-полей конфигураций).
 */
typedef enum {
	FORMA_COLOR_MIX_UNSET = 0,
	FORMA_COLOR_MIX_SRGB,
	FORMA_COLOR_MIX_LINEAR,
	FORMA_COLOR_MIX_OKLAB,
	FORMA_COLOR_MIX_OKLCH
} FormaColorMix;

/* ---------------- конструкторы (результат — канон FormaColor) ---------------- */

/* sRGB-кодированные uint8-каналы (0..255): decode sRGB в канон. */
FORMA_API FormaColor forma_color_rgb(uint8_t r, uint8_t g, uint8_t b);
FORMA_API FormaColor forma_color_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* sRGB-кодированные float-каналы: кламп [0, 1], decode sRGB. */
FORMA_API FormaColor forma_color_rgbf(float r, float g, float b);
FORMA_API FormaColor forma_color_rgbaf(float r, float g, float b, float a);

/*
 * Единственный строковый конструктор (RD-07): принимает ТОЛЬКО
 * "#rrggbb" и "#rrggbbaa" — '#' обязателен, ровно 6 или 8 символов
 * [0-9a-f] в нижнем регистре, порядок RGBA, отсутствующая альфа = 1.0.
 * NULL, некорректная длина или символ — unset. Без аллокаций.
 */
FORMA_API FormaColor forma_color_hex(const char *hex);

/*
 * Обратное форматирование в буфер пользователя (RD-07): "#rrggbb"
 * при a == 1.0f, иначе "#rrggbbaa"; нижний регистр; нуль-терминатор.
 * capacity >= 10 требуется; при нехватке возвращает false и не пишет.
 * unset-цвет форматируется как "#00000000".
 */
FORMA_API bool forma_color_format_hex(FormaColor color, char *out, size_t capacity);

/* HSL/HSV/HWB — CSS Color 4 на sRGB-кодированных значениях; без a — непрозрачный. */
FORMA_API FormaColor forma_color_hsl(float h_deg, float s, float l);
FORMA_API FormaColor forma_color_hsla(float h_deg, float s, float l, float a);
FORMA_API FormaColor forma_color_hsv(float h_deg, float s, float v);
FORMA_API FormaColor forma_color_hsva(float h_deg, float s, float v, float a);
FORMA_API FormaColor forma_color_hwb(float h_deg, float w, float b);
FORMA_API FormaColor forma_color_hwba(float h_deg, float w, float b, float a);

/* CIE XYZ (D65); Y клампится [0, 1], X/Z — [0, 1.1] (домен модели). */
FORMA_API FormaColor forma_color_xyz(float x, float y, float z, float a);

/* CIELAB (D65); L клампится [0, 100]. */
FORMA_API FormaColor forma_color_lab(float l, float a, float b, float alpha);

/* CIELCh (D65); L клампится [0, 100], C клампится [0, inf). */
FORMA_API FormaColor forma_color_lch(float l, float c, float h_deg, float a);

/* OKLab (Ottosson); L клампится [0, 1], a/b — без клампа; без гамут-клипа
 * (RD-04). */
FORMA_API FormaColor forma_color_oklab(float l, float a, float b, float alpha);

/* OKLCh; L клампится [0, 1], C клампится [0, inf); без гамут-клипа. */
FORMA_API FormaColor forma_color_oklch(float l, float c, float h_deg, float a);

/* Display P3 (D65, TRC sRGB); вход клампится [0, 1]; без гамут-клипа —
 * вне-sRGB результат сохраняется в каноне. */
FORMA_API FormaColor forma_color_display_p3(float r, float g, float b);
FORMA_API FormaColor forma_color_display_p3a(float r, float g, float b, float a);

/* ---------------- декомпозиции (обратные конверсии, точные) ---------------- */

/*
 * Каждая декомпозиция сохраняет точность (round-trip допуски зафиксированы
 * тестами); выход не клампится: вне-доменные компоненты возвращаются как
 * есть. unset-вход даёт нулевую структуру носителя.
 */
FORMA_API FormaLinearRGB forma_color_to_linear(FormaColor color);
FORMA_API FormaXYZ forma_color_to_xyz(FormaColor color);
FORMA_API FormaLab forma_color_to_lab(FormaColor color);
FORMA_API FormaLCh forma_color_to_lch(FormaColor color);
FORMA_API FormaOKLab forma_color_to_oklab(FormaColor color);
FORMA_API FormaOKLCh forma_color_to_oklch(FormaColor color);
/* HSL/HSV/HWB декомпозируют sRGB-КОДИРОВАННОЕ представление (encode на входе). */
FORMA_API FormaHSL forma_color_to_hsl(FormaColor color);
FORMA_API FormaHSV forma_color_to_hsv(FormaColor color);
FORMA_API FormaHWB forma_color_to_hwb(FormaColor color);
/* P3-кодированное представление (encode P3 TRC на выходе). */
FORMA_API FormaDisplayP3 forma_color_to_display_p3(FormaColor color);

/* ---------------- операции ---------------- */

/*
 * Интерполяция; t клампится [0, 1] (концевые точки t=0/t=1 возвращают
 * вход байт-в-байт). Компонентная интерполяция в выбранном пространстве;
 * альфа — straight-лерп всегда. OKLCh — оттенок по кратчайшей дуге.
 * Результат без гамут-клипа: mix может выйти за sRGB и это видно.
 * space == UNSET трактуется как SRGB.
 */
FORMA_API FormaColor forma_color_mix(FormaColor a, FormaColor b, float t, FormaColorMix space);

/* OKLab L += / -= amount; L клампится к [0, 1] после сдвига. */
FORMA_API FormaColor forma_color_lighten(FormaColor color, float amount);
FORMA_API FormaColor forma_color_darken(FormaColor color, float amount);

/* OKLCh C *= amount (CSS-семантика множителя; 1.0 = без изменений). */
FORMA_API FormaColor forma_color_saturate(FormaColor color, float amount);

/* OKLCh h += amount_deg (по модулю 360). */
FORMA_API FormaColor forma_color_hue_rotate(FormaColor color, float amount_deg);

/* Инверсия в sRGB-кодированном пространстве (CSS filter); альфа сохраняется. */
FORMA_API FormaColor forma_color_invert(FormaColor color);

/* Обесцвечивание: OKLab, C := 0, L сохраняется; альфа сохраняется. */
FORMA_API FormaColor forma_color_grayscale(FormaColor color);

/* Комплементарный: OKLCh h + 180; L, C сохраняются. */
FORMA_API FormaColor forma_color_complementary(FormaColor color);

/*
 * Source-over композиция в линейном свете (linear premultiplied внутри,
 * straight на входах и выходе). Оба входа — set; unset-аргумент даёт unset.
 */
FORMA_API FormaColor forma_color_over(FormaColor src, FormaColor dst);

/* WCAG 2.x относительная светимость (взвешивание 0.2126/0.7152/0.0722
 * в линейном свете). unset — 0. */
FORMA_API float forma_color_luminance(FormaColor color);

/* WCAG-контраст (L1+0.05)/(L2+0.05) в [1, 21]. unset-аргумент — 0 светимость. */
FORMA_API float forma_color_contrast(FormaColor a, FormaColor b);

/* Перцептивное расстояние ΔEok (евклид в OKLab); unset-аргумент — 0. */
FORMA_API float forma_color_distance(FormaColor a, FormaColor b);

/* Точная метрика CIEDE2000 (Sharma 2005); unset-аргумент — 0. */
FORMA_API float forma_color_delta_e2000(FormaColor a, FormaColor b);

/*
 * Приблизительное сравнение: distance(a, b) <= tol_deok. unset-цвета
 * сравниваются как равные при любом tol >= 0.
 */
FORMA_API bool forma_color_close(FormaColor a, FormaColor b, float tol_deok);

/*
 * Членство в гамуте sRGB: все канонические компоненты в [0, 1], без
 * допуска. set=false — true (unset не является цветом вне гамута).
 */
FORMA_API bool forma_color_in_srgb(FormaColor color);

/*
 * Явное приведение к гамуту sRGB (RD-03/RD-04): гамут-маппинг OKLCh —
 * бинарный поиск максимального C при сохраненных L и оттенке; цвет в
 * гамуте возвращается без изменений; unset — unset.
 */
FORMA_API FormaColor forma_color_clip_srgb(FormaColor color);

FORMA_EXTERN_C_END

#endif /* FORMA_COLOR_H */
