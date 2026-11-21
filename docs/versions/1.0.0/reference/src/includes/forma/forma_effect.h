#ifndef FORMA_EFFECT_H
#define FORMA_EFFECT_H

#include <stddef.h>
#include <stdbool.h>

#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

/* Максимальный логический радиус Gaussian Backdrop в первой версии.
 * Гарантия рендера: эффект рисуется с полным ядром, пока физический радиус
 * (логический * масштаб дисплея) не превышает 512 пикселей, т.е. весь
 * диапазон 0..64 поддержан на масштабах дисплея до 8x. За границей эффект
 * пропускается целиком - радиус не обрезается. */
#define FORMA_GAUSS_BACKDROP_MAX_RADIUS 64.0f

typedef enum {
	FORMA_EFFECT_NONE,
	FORMA_EFFECT_GAUSS_BACKDROP
} FormaEffectType;

typedef struct {
	FormaEffectType type;
	union {
		struct { FormaMetric radius; } gauss_backdrop;
	} value;
} FormaEffect;

/* items — временный входной массив; create/set копируют значения. */
typedef struct {
	const FormaEffect *items;
	size_t count;
	bool set;
} FormaEffects;

static inline FormaEffect forma_effect_gauss_backdrop(FormaMetric radius) {
	FormaEffect effect;
	effect.type = FORMA_EFFECT_GAUSS_BACKDROP;
	effect.value.gauss_backdrop.radius = radius;
	return effect;
}

/* Передавать один или более эффектов; пока поддерживается только один Gaussian.
 * C++20: forma_effects_of/FormaTempArray (см. ниже и в forma_types.h) дают
 * временный массив с временем жизни полного выражения — create/set копируют
 * значения немедленно. */
#ifdef __cplusplus
#if __cplusplus >= 202002L
#define forma_effects(...) forma_effects_of(FormaTempArray{__VA_ARGS__})
#else
#define forma_effects(...) ((FormaEffects){ \
	.items = (const FormaEffect[]){__VA_ARGS__}, \
	.count = sizeof((const FormaEffect[]){__VA_ARGS__}) / sizeof(FormaEffect), \
	.set = true \
})
#endif
#else
#define forma_effects(...) ((FormaEffects){ \
	.items = (const FormaEffect[]){__VA_ARGS__}, \
	.count = sizeof((const FormaEffect[]){__VA_ARGS__}) / sizeof(FormaEffect), \
	.set = true \
})
#endif

/* Явное удаление всех эффектов в forma_box_set(). */
static inline FormaEffects forma_effects_clear(void) {
	FormaEffects effects;
	effects.items = NULL;
	effects.count = 0;
	effects.set = true;
	return effects;
}

FORMA_EXTERN_C_END

#ifdef __cplusplus
#if __cplusplus >= 202002L
template <typename T, size_t N>
inline FormaEffects forma_effects_of(const FormaTempArray<T, N> &store) {
	static_assert(N > 0, "forma_effects requires at least one effect; use forma_effects_clear() for none");
	FormaEffects effects;
	effects.items = store.items;
	effects.count = N;
	effects.set = true;
	return effects;
}
#endif
#endif

#endif
