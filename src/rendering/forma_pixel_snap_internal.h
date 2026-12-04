#ifndef FORMA_PIXEL_SNAP_INTERNAL_H
#define FORMA_PIXEL_SNAP_INTERNAL_H

#include <math.h>

/*
 * K3 (решение владельца Q1, 2026-12-04): единый контракт квантования
 * пиксельных границ для rendering / clipping / hit-test; layout остаётся
 * float-доменом.
 *
 * Эталон — бэкенд-снап, воспроизводимый здесь read-only (форк не
 * правится): nk_draw_list_snap_rect_edges (nuklear.h:11133) и глиф-квады
 * (:11413) квантуют КАЖДУЮ ГРАНИЦУ прямоугольника (x, x+w), а не позицию
 * и размер независимо, округлением от нуля на сетке физического пикселя
 * q = |config.pixel_round| = logical/display в координатах draw list;
 * q <= 0 отключает снап. Два примитива, делящие ребро, получают одно
 * значение — без зазоров и перекрытий. Хелпер ниже повторяет ровно эти
 * semantics (round-half-away), поэтому владелец пикселя в hit-test
 * переворачивается там же, где меняется отрисовка (LAY-15-остаток,
 * LAY-16).
 *
 * Границы вне конечного домена или за ±1e8 (тот же guard, что у
 * forma_coord_narrow) возвращаются без изменений: доменные проверки —
 * ответственность forma_widget_nuklear_bounds_safe и узких потребителей.
 */
static inline float forma_pixel_snap_edge(float edge, float quantum) {
	if (!(quantum > 0.0f) || !isfinite(edge) || edge > 1.0e8f || edge < -1.0e8f)
		return edge;
	float grid = edge / quantum;
	if (grid >= 0.0f) return floorf(grid + 0.5f) * quantum;
	return ceilf(grid - 0.5f) * quantum;
}

#endif
