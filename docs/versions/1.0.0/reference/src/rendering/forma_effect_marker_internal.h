#ifndef FORMA_EFFECT_MARKER_INTERNAL_H
#define FORMA_EFFECT_MARKER_INTERNAL_H

#include <stdbool.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>

bool forma_effect_marker_gauss(struct nk_context *nk, struct nk_rect bounds, float blur_radius, float corner_radius);

#endif
