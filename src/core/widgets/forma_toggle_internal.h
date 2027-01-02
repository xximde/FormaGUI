#ifndef FORMA_TOGGLE_INTERNAL_H
#define FORMA_TOGGLE_INTERNAL_H

#include <stdbool.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "platform/platform.h"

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
 *
 * Состояние кнопки и точка перехода читаются из платформы (K6), позиция
 * курсора - из Event Core: здесь нет обращений к nk_input.
 */
static inline FormaToggleInteractionResult forma_toggle_interaction_update(FormaToggleInteraction *state, const FormaPlatformWindow *pf, float mouse_x, float mouse_y, struct nk_rect bounds, struct nk_rect clip, bool disabled, bool input_allowed, bool release_allowed) {
	FormaToggleInteractionResult result = {0};
	if (!state) return result;
	if (disabled || !release_allowed) { state->pressed = false; return result; }
	struct nk_rect visible = forma_toggle_visible_bounds(bounds, clip);
	if (visible.w <= 0.0f || visible.h <= 0.0f) { state->pressed = false; return result; }
	bool down = forma_platform_input_button_down(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT);
	result.hovered = mouse_x >= visible.x && mouse_x < visible.x + visible.w && mouse_y >= visible.y && mouse_y < visible.y + visible.h;
	/* press-edge этого кадра: без него same-batch DOWN+UP не arm'ится (down уже
	 * false) и клик теряется. Отпускание вне visible по-прежнему отменяет
	 * активацию: release проверяет hovered, а не точку перехода. */
	if (!state->pressed && input_allowed && forma_platform_input_button_pressed(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT)) {
		float ex, ey;
		forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &ex, &ey);
		if (forma_toggle_point_in_rect(nk_vec2(ex, ey), visible)) state->pressed = true;
	}
	if (state->pressed && !down) { result.activated = result.hovered; state->pressed = false; }
	result.active = state->pressed && down;
	return result;
}
#endif
