#include <math.h>
#include <stdint.h>

#include "core/scroll/forma_scroll_internal.h"

float forma_scroll_sanitize(float value) {
	return isfinite(value) ? value : 0.0f;
}

/*
 * Кламп offset в [0, limit], limit конечен и >= 0. NaN не имеет
 * направления и трактуется как 0; бесконечности насыщаются к границам,
 * чтобы арифметическое переполнение offset не сбрасывало позицию.
 */
static float forma_scroll_clamp_offset(float offset_px, float limit) {
	if (isnan(offset_px)) return 0.0f;
	if (offset_px <= 0.0f) return 0.0f;
	if (offset_px >= limit) return limit;
	return offset_px;
}

static float *forma_scroll_vec_slot(FormaScrollVec *vec, FormaScrollAxis axis) {
	return axis == FORMA_SCROLL_X ? &vec->x : &vec->y;
}

static const float *forma_scroll_vec_slot_const(const FormaScrollVec *vec, FormaScrollAxis axis) {
	return axis == FORMA_SCROLL_X ? &vec->x : &vec->y;
}

static float forma_scroll_axis_max(const FormaScrollState *state, FormaScrollAxis axis) {
	return *forma_scroll_vec_slot_const(&state->scroll_max, axis);
}

void forma_scroll_update_geometry(FormaScrollState *state, float viewport_width, float viewport_height, float content_width, float content_height) {
	if (!state) return;

	state->viewport.x = forma_scroll_sanitize(viewport_width);
	state->viewport.y = forma_scroll_sanitize(viewport_height);
	state->content.x = forma_scroll_sanitize(content_width);
	state->content.y = forma_scroll_sanitize(content_height);

	float max_x = forma_scroll_sanitize(state->content.x - state->viewport.x);
	float max_y = forma_scroll_sanitize(state->content.y - state->viewport.y);
	state->scroll_max.x = max_x > 0.0f ? max_x : 0.0f;
	state->scroll_max.y = max_y > 0.0f ? max_y : 0.0f;

	forma_scroll_set_offset(state, FORMA_SCROLL_X, state->offset.x);
	forma_scroll_set_offset(state, FORMA_SCROLL_Y, state->offset.y);
}

void forma_scroll_include_trailing_padding(FormaScrollState *state, float pad_right, float pad_bottom) {
	if (!state) return;
	if (state->content.y > state->content_rect.h) state->content.y += forma_scroll_sanitize(pad_bottom);
	if (state->content.x > state->content_rect.w) state->content.x += forma_scroll_sanitize(pad_right);
}

bool forma_scroll_has_overflow(const FormaScrollState *state, FormaScrollAxis axis) {
	if (!state) return false;
	return forma_scroll_axis_max(state, axis) > 0.0f;
}

float forma_scroll_offset_px(const FormaScrollState *state, FormaScrollAxis axis) {
	if (!state) return 0.0f;
	return *forma_scroll_vec_slot_const(&state->offset, axis);
}

void forma_scroll_set_offset(FormaScrollState *state, FormaScrollAxis axis, float offset_px) {
	if (!state) return;
	*forma_scroll_vec_slot(&state->offset, axis) =
		forma_scroll_clamp_offset(offset_px, forma_scroll_axis_max(state, axis));
}

float forma_scroll_apply_delta(FormaScrollState *state, FormaScrollAxis axis, float delta_px) {
	if (!state) return 0.0f;

	float before = forma_scroll_offset_px(state, axis);
	forma_scroll_set_offset(state, axis, before + forma_scroll_sanitize(delta_px));
	return forma_scroll_offset_px(state, axis) - before;
}

nk_uint forma_scroll_offset_to_native(float offset_px, float scroll_max_px) {
	float limit = forma_scroll_sanitize(scroll_max_px);
	if (limit < 0.0f) limit = 0.0f;
	float value = forma_scroll_clamp_offset(offset_px, limit);

	/* Каст float в nk_uint определён только ниже 2^32: сатурация через double. */
	double native = (double)value;
	if (native >= (double)UINT32_MAX) return UINT32_MAX;
	return (nk_uint)native;
}

float forma_scroll_offset_from_native(nk_uint native_offset) {
	return (float)native_offset;
}

void forma_scroll_sync_native(FormaScrollState *state) {
	if (!state) return;
	state->native_offset_x = forma_scroll_offset_to_native(state->offset.x, state->scroll_max.x);
	state->native_offset_y = forma_scroll_offset_to_native(state->offset.y, state->scroll_max.y);
}

FormaScrollbarThumb forma_scroll_thumb(float offset_px, float viewport, float scroll_max, float track_length, float min_thumb_size) {
	FormaScrollbarThumb thumb = {.visible = false, .offset = 0.0f, .size = 0.0f};

	/* Геометрия рисуется на экран: любой не-конечный вход — не рисуем. */
	if (!isfinite(offset_px) || !isfinite(viewport) || !isfinite(scroll_max) ||
		!isfinite(track_length) || !isfinite(min_thumb_size)) return thumb;

	viewport = forma_scroll_sanitize(viewport);
	scroll_max = forma_scroll_sanitize(scroll_max);
	track_length = forma_scroll_sanitize(track_length);
	min_thumb_size = forma_scroll_sanitize(min_thumb_size);
	if (min_thumb_size < 0.0f) min_thumb_size = 0.0f;
	if (!(scroll_max > 0.0f) || !(track_length > 0.0f)) return thumb;

	/* viewport >= 0 и scroll_max > 0 дают ratio в (0, 1). */
	float ratio = viewport / (viewport + scroll_max);
	float size = track_length * ratio;
	if (size < min_thumb_size) size = min_thumb_size;
	if (size > track_length) size = track_length;

	float value = forma_scroll_clamp_offset(offset_px, scroll_max);

	thumb.visible = true;
	thumb.size = size;
	thumb.offset = (track_length - size) * (value / scroll_max);
	return thumb;
}
