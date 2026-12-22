#ifndef FORMA_VALIDATE_INTERNAL_H
#define FORMA_VALIDATE_INTERNAL_H

#include <math.h>
#include <stdbool.h>

#include <forma/forma_types.h>

/* Общие предикаты значений конфигурации. Политики unset намеренно разделены:
 * required — отсутствие значения ошибочно, optional — означает «не обновлять». */

static inline bool forma_float_nonnegative_valid(float value) { return isfinite(value) && value >= 0.0f; }
static inline bool forma_float_positive_valid(float value) { return isfinite(value) && value > 0.0f; }

static inline bool forma_metric_nonnegative_valid(FormaMetric metric) { return !forma_metric_is_set(metric) || forma_float_nonnegative_valid(metric.value); }
static inline bool forma_metric_positive_valid(FormaMetric metric) { return !forma_metric_is_set(metric) || forma_float_positive_valid(metric.value); }

/* Каждая сторона padding и значение spacing обязаны быть конечными
 * неотрицательными; unset валиден («не менять» / нулевые). */
static inline bool forma_padding_nonnegative_valid(FormaPadding padding) {
	return !forma_padding_is_set(padding) ||
		(forma_float_nonnegative_valid(padding.top) && forma_float_nonnegative_valid(padding.right) &&
			forma_float_nonnegative_valid(padding.bottom) && forma_float_nonnegative_valid(padding.left));
}

static inline bool forma_spacing_nonnegative_valid(FormaSpacing spacing) {
	return !forma_spacing_is_set(spacing) || forma_float_nonnegative_valid(spacing.value);
}

/* Канонические валидаторы новых optional-типов. */
static inline bool forma_rounding_nonnegative_valid(FormaRounding rounding) {
	return !forma_rounding_is_set(rounding) || forma_float_nonnegative_valid(rounding.value);
}

static inline bool forma_duration_nonnegative_valid(FormaDuration duration) {
	return !forma_duration_is_set(duration) || (isfinite(duration.seconds) && duration.seconds >= 0.0);
}

/* LAY-39: домен-кап PERCENT-размера. Отношение выше 1000.0 (100000% от
 * контейнера) — заведомая ошибка ввода: при любом разумном available слот
 * выходит из числового домена Nuklear (±1e8 px) и одним значением
 * отравляются все дети списка. Значение ОТКЛОНЯЕТСЯ сеттером, а не
 * молча клампится (Q8: сигнал вместо тихой потери). FIXED без верхнего
 * капа: пользователь оперирует пикселями, их домен проверяется на
 * этапе resolution (unsafe-slot guard). */
#define FORMA_SIZE_PERCENT_DOMAIN_MAX 1000.0f

/* FORMA_SIZE_FIXED и FORMA_SIZE_PERCENT требуют конечный неотрицательный
 * размер; неизвестный enum отклоняется. */
static inline bool forma_size_mode_valid(FormaSize size) {
	switch (size.mode) {
		case FORMA_SIZE_AUTO:
		case FORMA_SIZE_FILL: return true;
		case FORMA_SIZE_FIXED: return forma_float_nonnegative_valid(size.value);
		case FORMA_SIZE_PERCENT: return forma_float_nonnegative_valid(size.value) &&
			size.value <= FORMA_SIZE_PERCENT_DOMAIN_MAX;
		default: return false;
	}
}

static inline bool forma_required_size_valid(FormaSize size) { return forma_size_is_set(size) && forma_size_mode_valid(size); }
static inline bool forma_optional_size_valid(FormaSize size) { return !forma_size_is_set(size) || forma_size_mode_valid(size); }

/* NaN проходит мимо обоих сравнивающих условий, поэтому возвращается value. */
static inline float forma_clampf(float value, float min, float max) {
	if (value < min) return min;
	if (value > max) return max;
	return value;
}

#endif
