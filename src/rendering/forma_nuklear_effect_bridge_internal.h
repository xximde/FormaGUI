#ifndef FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H
#define FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H

#include <stdbool.h>

struct nk_draw_command;

/* Форма сигнатур повторяет хуки бэкенда (struct nk_sdl3_hooks, 2.0.0 P0 §3):
 * sdl3.c устанавливает эти функции напрямую как command_intercept /
 * regular_draw_begin / frame_end / device_destroy_begin. Параметр userdata —
 * контракт хуков бэкенда; мост эффектов глобален по построению и его
 * игнорирует. */
/* Возвращает true только для распознанной команды эффекта. */
bool forma_nuklear_effect_bridge_draw(void *userdata, const struct nk_draw_command *cmd, float scale_x, float scale_y, int framebuffer_w, int framebuffer_h);
/* B2: закрывает серию эффектов (восстановление GL-состояния) перед
 * обычной draw-командой; вызывается бэкендом и в конце draw-цикла. */
void forma_nuklear_effect_bridge_before_regular(void *userdata);
void forma_nuklear_effect_bridge_clear(void *userdata);
void forma_nuklear_effect_bridge_destroy(void *userdata);

#endif
