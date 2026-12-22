#ifndef FORMA_PRIMITIVES_H
#define FORMA_PRIMITIVES_H

#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_types.h>

#define FORMA_TRACK_DEFAULT_HEIGHT 4.0f
#define FORMA_TRACK_DEFAULT_RADIUS 4.0f

typedef struct {
	struct nk_rect track;
	struct nk_rect fill;
	float track_radius;
	float fill_radius;
} FormaTrackGeometry;

static inline FormaColor forma_track_default_background(void) { return forma_color_rgb(48, 48, 48); }
static inline FormaColor forma_track_default_fill(void) { return forma_color_rgb(80, 100, 220); }

static inline FormaTrackGeometry forma_track_geometry(float x, float width, float bounds_y, float bounds_height, float track_height, float radius, float ratio) {
	if (width < 0.0f) width = 0.0f;
	if (bounds_height < 0.0f) bounds_height = 0.0f;
	if (track_height < 0.0f) track_height = 0.0f;
	if (track_height > bounds_height) track_height = bounds_height;

	track_height = floorf(track_height);

	if (ratio < 0.0f) ratio = 0.0f;
	if (ratio > 1.0f) ratio = 1.0f;

	float center_y = floorf(bounds_y + bounds_height * 0.5f);
	float track_y = floorf(center_y - track_height * 0.5f);

	if (radius < 0.0f) radius = 0.0f;

	float max_track_radius = track_height * 0.5f;
	if (radius > max_track_radius) radius = max_track_radius;

	struct nk_rect track = nk_rect(x, track_y, width, track_height);
	float fill_width = track.w * ratio;

	if (fill_width < 0.0f) fill_width = 0.0f;
	if (fill_width > track.w) fill_width = track.w;

	struct nk_rect fill = nk_rect(track.x, track.y, fill_width, track.h);
	float fill_radius = radius;
	float max_fill_radius = fill_width * 0.5f;

	if (fill_radius > max_fill_radius) fill_radius = max_fill_radius;

	return (FormaTrackGeometry){
		.track = track,
		.fill = fill,
		.track_radius = radius,
		.fill_radius = fill_radius
	};
}

static inline void forma_track_draw(struct nk_command_buffer *canvas, const FormaTrackGeometry *geometry, struct nk_color background, struct nk_color fill) {
	if (!canvas || !geometry) return;
	if (geometry->track.w > 0.0f && geometry->track.h > 0.0f) nk_fill_rect(canvas, geometry->track, geometry->track_radius, background);
	if (geometry->fill.w > 0.0f && geometry->fill.h > 0.0f) nk_fill_rect(canvas, geometry->fill, geometry->fill_radius, fill);
}

#endif