#ifndef FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H
#define FORMA_NUKLEAR_EFFECT_BRIDGE_INTERNAL_H

#include <stdbool.h>

struct nk_draw_command;

/* Форма сигнатур повторяет хуки бэкенда (struct nk_sdl3_hooks, 2.0.0 P0 §3):
 * sdl3.c устанавливает эти функции напрямую как command_intercept /
 * regular_draw_begin / frame_end / device_destroy_begin. Параметр userdata —
 * контракт хуков бэкенда; мост эффектов глобален по построению и его
 * игнорирует. */
/* GFX-05 (R5): true — команда распознана И composite Gaussian реально
 * выпущен (backend пропускает команду: suppression объявлена). false — либо
 * не маркер, либо эффект пропущен/упал: команда уходит в обычный draw-проход
 * (маркерный quad = запасная заливка вместо «ничего»). RD-09:
 * srgb_backbuffer — домен содержимого текущего кадрового буфера, задаёт
 * формат copy_texture (SRGB8_ALPHA8 / RGBA16F). RD-14 (этап 1):
 * framebuffer_w/h — размер текущей цели растеризации (регион изолированного
 * прохода либо кадр), frame_x/frame_y — её левый верхний угол в физических
 * px окна. */
bool forma_nuklear_effect_bridge_draw(void *userdata, const struct nk_draw_command *cmd, float scale_x, float scale_y, int framebuffer_w, int framebuffer_h, int frame_x, int frame_y, bool srgb_backbuffer);
/* Этап 1 (IA-01): хук предскана изоляции — вынос размытия за геометрию
 * маркера (логические px). */
bool forma_nuklear_effect_bridge_iso_pad(void *userdata, const struct nk_draw_command *cmd, float *pad);
/* R5 (GFX-05) test seam: membership команды в реестре маркеров кадра без
 * GL-вызовов и без device-учёта (чистый lookup). */
bool forma_nuklear_effect_bridge_recognize(const struct nk_draw_command *cmd);
/* B2: закрывает серию эффектов (восстановление GL-состояния) перед
 * обычной draw-командой; вызывается бэкендом и в конце draw-цикла. */
void forma_nuklear_effect_bridge_before_regular(void *userdata);
void forma_nuklear_effect_bridge_clear(void *userdata, bool idle_gap);
void forma_nuklear_effect_bridge_destroy(void *userdata);
/* GFX-03: heap-only counterpart для отказного teardown устройства (контекст
 * недоступен): снимает регистрацию инстанса эффектов и глобальный скретч
 * без GL-вызовов; GL-объекты инстанса умирают с контекстом окна. */
void forma_nuklear_effect_bridge_release_heap(void *userdata);

#endif
