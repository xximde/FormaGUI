#include <stdio.h>
#include <math.h>

#include "shaders/forma_gaussian_gl_internal.h"

/*
 * G04: физический потолок ядра размытия больше не отсекает валидный
 * логический радиус на высоких DPI. Политика: эффект рендерится с полным
 * ядром, пока физический радиус (логический * масштаб, ceil) не превышает
 * FORMA_GAUSS_MAX_PHYSICAL_RADIUS (512 = 64 * 8x); за границей helper
 * возвращает 0 и эффект пропускается целиком - обрезать радиус нельзя,
 * это меняет вид без ведома пользователя.
 *
 * Решение - чистая функция без GL: граничная матрица радиус/масштаб
 * проверяется headlessly. Рендер по принятому решению остаётся на
 * оконных smoke-проверках (требуется GL-контекст).
 */

static int expect_radius(float logical, float scale, int expected, const char *what) {
	int actual = forma_gaussian_physical_radius(logical, scale);
	if (actual != expected) {
		fprintf(stderr, "%s: logical=%g scale=%g expected %d got %d\n",
			what, logical, scale, expected, actual);
		return 1;
	}
	return 0;
}

int forma_test_entry_test_gaussian_radius(int argc, char **argv) {
    (void)argc; (void)argv;
	int code = 0;

	/* Весь валидный логический диапазон на реалистичных масштабах дисплея
	 * до 8x включительно: ядро обязано приниматься (дефект был - молчаливый
	 * отказ при физическом ядре > 192, т.е. radius 64 уже на scale 3). */
	static const float scales[] = { 0.5f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };
	static const float radii[] = { 0.5f, 1.0f, 8.0f, 32.0f, 63.5f, 64.0f };
	for (size_t s = 0; s < sizeof(scales) / sizeof(scales[0]); s++) {
		for (size_t r = 0; r < sizeof(radii) / sizeof(radii[0]); r++) {
			int physical = forma_gaussian_physical_radius(radii[r], scales[s]);
			if (physical < 1) {
				fprintf(stderr, "supported combo rejected: logical=%g scale=%g -> %d\n",
					radii[r], scales[s], physical);
				code |= 2;
			}
			int expect = (int)ceilf(radii[r] * scales[s]);
			if (expect < 1) expect = 1;
			if (physical != expect) {
				fprintf(stderr, "radius mismatch: logical=%g scale=%g expected %d got %d\n",
					radii[r], scales[s], expect, physical);
				code |= 4;
			}
		}
	}

	/* Граница конвертации ceil и минимум ядра. */
	code |= expect_radius(64.0f, 8.0f, 512, "cap boundary accepted");
	code |= expect_radius(0.1f, 8.0f, 1, "sub-pixel ceil");
	code |= expect_radius(0.05f, 1.0f, 1, "minimum kernel");
	code |= expect_radius(1.0f, 0.5f, 1, "small scale ceil");
	code |= expect_radius(64.0f, 0.5f, 32, "fractional scale");

	/* Первая отвергаемая комбинация и симметричная граница сверху. */
	code |= expect_radius(64.0f, 8.0001f, 0, "just above cap rejected");
	code |= expect_radius(100.0f, 8.0f, 0, "above cap via logical rejected");
	code |= expect_radius(1.0f, 1000.0f, 0, "huge scale rejected");

	/* Невалидные входы - ни одного ядра, без неопределённого поведения
	 * на переполнении конвертации float->int. */
	code |= expect_radius(0.0f, 1.0f, 0, "zero radius");
	code |= expect_radius(-1.0f, 1.0f, 0, "negative radius");
	code |= expect_radius((float)NAN, 1.0f, 0, "nan radius");
	code |= expect_radius((float)INFINITY, 1.0f, 0, "inf radius");
	code |= expect_radius(1.0f, 0.0f, 0, "zero scale");
	code |= expect_radius(1.0f, -2.0f, 0, "negative scale");
	code |= expect_radius(1.0f, (float)NAN, 0, "nan scale");
	code |= expect_radius(1.0f, (float)INFINITY, 0, "inf scale");
	code |= expect_radius(1e30f, 1e30f, 0, "overflow product rejected");

	if (code) { fprintf(stderr, "test_gaussian_radius: FAIL %d\n", code); return code; }
	printf("OK radius/scale boundary matrix within physical cap\n");
	printf("OK out-of-envelope and invalid inputs rejected explicitly\n");
	printf("test_gaussian_radius: OK\n");
	return 0;
}
