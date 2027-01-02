#ifndef FORMA_EFFECT_STATE_INTERNAL_H
#define FORMA_EFFECT_STATE_INTERNAL_H

#include <math.h>
#include <stdbool.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include <forma/forma_effect.h>

#include "rendering/forma_effect_marker_internal.h"

typedef struct {
	bool gauss_enabled;
	float gauss_radius;
	FormaEffect storage;
} FormaEffectState;

/* Validate first; leave the destination unchanged on invalid input. */
static inline bool forma_effect_state_prepare(FormaEffectState *state, FormaEffects effects) {
	if (!state) return false;
	if (!effects.set) return true;
	if (effects.count > 1 || (effects.count && !effects.items)) return false;
	float radius = 0.0f;
	if (effects.count) {
		const FormaEffect *effect = &effects.items[0];
		if (effect->type != FORMA_EFFECT_GAUSS_BACKDROP) return false;
		FormaMetric metric = effect->value.gauss_backdrop.radius;
		if (!metric.set || !isfinite(metric.value) || metric.value < 0.0f || metric.value > FORMA_GAUSS_BACKDROP_MAX_RADIUS) return false;
		radius = metric.value;
	}
	state->gauss_enabled = radius > 0.0f;
	state->gauss_radius = radius;
	state->storage = forma_effect_gauss_backdrop(forma_metric(radius));
	return true;
}

static inline FormaEffects forma_effect_state_get(const FormaEffectState *state) {
	return (FormaEffects){
		.items = state->gauss_enabled ? &state->storage : NULL,
		.count = state->gauss_enabled ? 1u : 0u,
		.set = true
	};
}

static inline void forma_effect_state_draw(const FormaEffectState *state, struct nk_context *nk, struct nk_command_buffer *canvas, struct nk_rect bounds, float corner_radius) {
	if (state->gauss_enabled && bounds.w > 0.0f && bounds.h > 0.0f)
		(void)forma_effect_marker_gauss(nk, canvas, bounds, state->gauss_radius, corner_radius);
}

#endif
