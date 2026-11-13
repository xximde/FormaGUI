#ifndef FORMA_TOGGLE_INTERNAL_H
#define FORMA_TOGGLE_INTERNAL_H

#include <stdbool.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>

typedef struct { bool pressed; } FormaToggleInteraction;
typedef struct { bool hovered; bool active; bool activated; } FormaToggleInteractionResult;

static inline struct nk_rect forma_toggle_visible_bounds(struct nk_rect bounds, struct nk_rect clip) {
	float x1 = bounds.x > clip.x ? bounds.x : clip.x;
	float y1 = bounds.y > clip.y ? bounds.y : clip.y;
	float x2 = bounds.x + bounds.w < clip.x + clip.w ? bounds.x + bounds.w : clip.x + clip.w;
	float y2 = bounds.y + bounds.h < clip.y + clip.h ? bounds.y + bounds.h : clip.y + clip.h;
	return nk_rect(x1, y1, x2 > x1 ? x2 - x1 : 0.0f, y2 > y1 ? y2 - y1 : 0.0f);
}

static inline bool forma_toggle_point_in_rect(struct nk_vec2 point, struct nk_rect rect) {
	return point.x >= rect.x && point.x < rect.x + rect.w && point.y >= rect.y && point.y < rect.y + rect.h;
}

/*
 * input_allowed - press-гейт (forma_widget_input_allowed): arm возможен
 * только у цели DOWN-edge кадра. release_allowed - release-гейт
 * (forma_widget_input_release_allowed): окружение (подавление, overlay,
 * disable) плюс владелец UP-edge - активация завершает собственный жест,
 * даже если в том же батче начался чужой пресс.
 */
static inline FormaToggleInteractionResult forma_toggle_interaction_update(FormaToggleInteraction *state, const struct nk_input *input, struct nk_rect bounds, struct nk_rect clip, bool disabled, bool input_allowed, bool release_allowed) {
	FormaToggleInteractionResult result = {0};
	if (!state || !input) return result;
	if (disabled || !release_allowed) { state->pressed = false; return result; }
	struct nk_rect visible = forma_toggle_visible_bounds(bounds, clip);
	if (visible.w <= 0.0f || visible.h <= 0.0f) { state->pressed = false; return result; }
	const struct nk_mouse_button *button = &input->mouse.buttons[NK_BUTTON_LEFT];
	result.hovered = nk_input_is_mouse_hovering_rect(input, visible);
	/* button->pressed - press-edge этого кадра (latch из nk_input_button):
	 * без него same-batch DOWN+UP не arm'ится (down уже false) и клик
	 * теряется. Отпускание вне visible по-прежнему отменяет активацию:
	 * release проверяет hovered, а не clicked_pos. */
	if (!state->pressed && input_allowed && button->clicked && (button->down || button->pressed) && forma_toggle_point_in_rect(button->clicked_pos, visible)) state->pressed = true;
	if (state->pressed && !button->down) { result.activated = result.hovered; state->pressed = false; }
	result.active = state->pressed && button->down;
	return result;
}
#endif
