#ifndef FORMA_COORD_NARROW_INTERNAL_H
#define FORMA_COORD_NARROW_INTERNAL_H

#include <stdint.h>

/*
 * H02 (SONUS): float→int вне диапазона int — UB (C17 6.3.1.4p2), а
 * валидная геометрия (fixed-размеры, popup bounds и метрики принимают
 * любой finite float) даёт координаты до ~1e38 до отсечения framebuffer.
 * Все потребители дальше клампят результат в [0, framebuffer_*] и
 * отбрасывают пустые интервалы, поэтому сатурация за пределами ±1e8
 * (на порядки больше координат любого кадрового буфера) сохраняет
 * решение рисовать/пропустить и делает конверсию определённой.
 * NaN уходит в нижнюю границу.
 */
static inline int forma_coord_narrow(float value) {
	if (!(value > -1.0e8f)) return -100000000;
	if (value > 1.0e8f) return 100000000;
	return (int)value;
}

#endif
