#ifndef FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H
#define FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H

#include <stdbool.h>

struct nk_draw_command;

/* Возвращает true только для распознанной команды эффекта. */
bool forma_nuklear_effect_bridge_draw(const struct nk_draw_command *cmd, float scale_x, float scale_y, int framebuffer_w, int framebuffer_h);
void forma_nuklear_effect_bridge_clear(void);
void forma_nuklear_effect_bridge_destroy(void);

#endif
