#ifndef FORMA_EFFECT_MARKER_INTERNAL_H
#define FORMA_EFFECT_MARKER_INTERNAL_H

#include <stdbool.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>

/* Canvas принадлежит вызывающей стороне (Forma-скоуп виджета): метка обязана
 * лечь в тот же буфер, что и геометрия виджета, а не в «текущее окно контекста». */
bool forma_effect_marker_gauss(struct nk_context *nk, struct nk_command_buffer *canvas,
	struct nk_rect bounds, float blur_radius, float corner_radius);

#endif
