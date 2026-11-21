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

/* Каждая сторона padding и каждая ось spacing обязаны быть конечными
 * неотрицательными; unset валиден («не менять» / нулевые). */
static inline bool forma_padding_nonnegative_valid(FormaPadding padding) {
	return !forma_padding_is_set(padding) ||
		(forma_float_nonnegative_valid(padding.top) && forma_float_nonnegative_valid(padding.right) &&
			forma_float_nonnegative_valid(padding.bottom) && forma_float_nonnegative_valid(padding.left));
}

static inline bool forma_spacing_nonnegative_valid(FormaSpacing spacing) {
	return !forma_spacing_is_set(spacing) || (forma_float_nonnegative_valid(spacing.x) && forma_float_nonnegative_valid(spacing.y));
}

/* FORMA_SIZE_FIXED и FORMA_SIZE_PERCENT требуют конечный неотрицательный
 * размер; неизвестный enum отклоняется. */
static inline bool forma_size_mode_valid(FormaSize size) {
	switch (size.mode) {
		case FORMA_SIZE_AUTO:
		case FORMA_SIZE_FILL: return true;
		case FORMA_SIZE_FIXED:
		case FORMA_SIZE_PERCENT: return forma_float_nonnegative_valid(size.value);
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
