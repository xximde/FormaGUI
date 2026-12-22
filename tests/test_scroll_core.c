#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/scroll/forma_scroll_internal.h"

/*
 * Unit-тесты чистой математической модели scroll core FormaGUI.
 *
 * Тестируется только src/core/scroll/forma_scroll.c: без GUI, без SDL,
 * без создания FormaWindow. Совместимость адресов native_offset_* с
 * nk_uint * (будущий nk_group_scrolled_offset_begin) проверяется
 * присваиванием указателей — это compile-time инвариант.
 */

static int failures = 0;

#define CHECK(cond) do { \
	if (!(cond)) { \
		failures++; \
		printf("FAIL %d: %s\n", __LINE__, #cond); \
	} \
} while (0)

#define CHECK_NEAR(value, expected, eps) do { \
	double check_value_ = (double)(value); \
	double check_expected_ = (double)(expected); \
	if (!(fabs(check_value_ - check_expected_) <= (eps))) { \
		failures++; \
		printf("FAIL %d: %s = %.9g, expected %.9g (eps %.9g)\n", \
			__LINE__, #value, check_value_, check_expected_, (double)(eps)); \
	} \
} while (0)

static void test_zero_initialization(void) {
	FormaScrollState zeroed = {0};
	CHECK(zeroed.offset.x == 0.0f && zeroed.offset.y == 0.0f);
	CHECK(zeroed.scroll_max.x == 0.0f && zeroed.scroll_max.y == 0.0f);
	CHECK(zeroed.viewport.x == 0.0f && zeroed.viewport.y == 0.0f);
	CHECK(zeroed.content.x == 0.0f && zeroed.content.y == 0.0f);
	CHECK(zeroed.native_offset_x == 0 && zeroed.native_offset_y == 0);
	CHECK(!zeroed.scrollbar_hovered && !zeroed.scrollbar_dragging);
	CHECK(zeroed.drag_grab_offset == 0.0f);
	CHECK(!forma_scroll_has_overflow(&zeroed, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&zeroed, FORMA_SCROLL_Y));
	CHECK(!forma_scroll_thumb(0.0f, 0.0f, 0.0f, 0.0f, 0.0f).visible);

	FormaScrollState memset_state;
	memset(&memset_state, 0, sizeof(memset_state));
	CHECK(memcmp(&zeroed, &memset_state, sizeof(FormaScrollState)) == 0);

	/* Совместимость с nk_uint * для nk_group_scrolled_offset_begin. */
	nk_uint *native_x = &zeroed.native_offset_x;
	nk_uint *native_y = &zeroed.native_offset_y;
	*native_x = 5;
	*native_y = 7;
	CHECK(zeroed.native_offset_x == 5 && zeroed.native_offset_y == 7);
}

static void test_degenerate_sizes(void) {
	FormaScrollState s = {0};

	/* Нулевые размеры. */
	forma_scroll_update_geometry(&s, 0.0f, 0.0f, 0.0f, 0.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 25.0f);
	CHECK(forma_scroll_offset_px(&s, FORMA_SCROLL_Y) == 0.0f);

	/* Content меньше viewport. */
	forma_scroll_update_geometry(&s, 100.0f, 50.0f, 40.0f, 20.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));

	/* Content равен viewport. */
	forma_scroll_update_geometry(&s, 100.0f, 50.0f, 100.0f, 50.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));

	/* Overflow на 1 px по Y, независимость от X. */
	forma_scroll_update_geometry(&s, 100.0f, 50.0f, 100.0f, 51.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	CHECK(forma_scroll_offset_px(&s, FORMA_SCROLL_X) == 0.0f);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, 5.0f), 1.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 1.0f, 1e-6);
}

static void test_offset_clamping(void) {
	FormaScrollState s = {0};
	forma_scroll_update_geometry(&s, 100.0f, 100.0f, 100.0f, 300.0f);
	/* scroll_max.y = 200. */

	/* Offset больше scroll max. */
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 1000.0f);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 200.0f, 1e-6);

	/* Offset меньше нуля на уровне логической модели. */
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, -5.0f);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 0.0f, 1e-6);

	/* apply_delta: потребление и остаток. */
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, 30.0f), 30.0f, 1e-6);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, 1000.0f), 170.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 200.0f, 1e-6);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, -250.0f), -200.0f, 1e-6);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, -50.0f), 0.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 0.0f, 1e-6);
}

static void test_axis_independence(void) {
	FormaScrollState s = {0};
	forma_scroll_update_geometry(&s, 100.0f, 50.0f, 150.0f, 200.0f);
	/* scroll_max = (50, 150). */
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_X), 0.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 0.0f, 1e-6);

	forma_scroll_set_offset(&s, FORMA_SCROLL_X, 25.0f);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 100.0f);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, 50.0f), 50.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 150.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_X), 25.0f, 1e-6);

	/* Изменение content по X не трогает Y. */
	forma_scroll_update_geometry(&s, 100.0f, 50.0f, 100.0f, 200.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_X), 0.0f, 1e-6);
	CHECK(forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 150.0f, 1e-6);
}

static void test_resize_and_content_change(void) {
	FormaScrollState s = {0};

	/* Resize viewport: offset пережимается. */
	forma_scroll_update_geometry(&s, 100.0f, 100.0f, 100.0f, 200.0f);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 100.0f);
	forma_scroll_update_geometry(&s, 100.0f, 300.0f, 100.0f, 200.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 0.0f, 1e-6);

	/* Частичный resize: max уменьшился, offset прижат к новому max. */
	forma_scroll_update_geometry(&s, 100.0f, 100.0f, 100.0f, 200.0f);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 100.0f);
	forma_scroll_update_geometry(&s, 100.0f, 150.0f, 100.0f, 200.0f);
	CHECK(forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 50.0f, 1e-6);

	/* Изменение content extent вниз. */
	forma_scroll_update_geometry(&s, 100.0f, 150.0f, 100.0f, 160.0f);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 10.0f, 1e-6);
}

static void test_fractional(void) {
	FormaScrollState s = {0};
	forma_scroll_update_geometry(&s, 50.5f, 60.25f, 100.25f, 60.25f);
	/* scroll_max.x = 49.75, scroll_max.y = 0. */
	CHECK(forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_X, 10.5f), 10.5f, 1e-6);
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_X, 3.25f), 3.25f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_X), 13.75f, 1e-6);
}

static void test_non_finite(void) {
	FormaScrollState s = {0};

	/* NaN/Infinity в геометрии трактуются как 0. */
	forma_scroll_update_geometry(&s, FLT_MAX * 2.0f, NAN, INFINITY, -NAN);
	CHECK(s.viewport.x == 0.0f && s.viewport.y == 0.0f);
	CHECK(s.content.x == 0.0f && s.content.y == 0.0f);
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_X));
	CHECK(!forma_scroll_has_overflow(&s, FORMA_SCROLL_Y));

	forma_scroll_update_geometry(&s, 100.0f, 100.0f, 100.0f, 300.0f);

	/* NaN/Infinity offset трактуется как 0, состояние не портится. */
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, NAN);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 0.0f, 1e-6);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, INFINITY);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 200.0f, 1e-6);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 50.0f);

	/* NaN delta не двигает offset. */
	CHECK_NEAR(forma_scroll_apply_delta(&s, FORMA_SCROLL_Y, NAN), 0.0f, 1e-6);
	CHECK_NEAR(forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 50.0f, 1e-6);

	/* Thumb с не-конечными входами невидим, результат конечен. */
	FormaScrollbarThumb thumb = forma_scroll_thumb(50.0f, NAN, 200.0f, 400.0f, 8.0f);
	CHECK(!thumb.visible);
	thumb = forma_scroll_thumb(50.0f, 100.0f, INFINITY, NAN, 8.0f);
	CHECK(!thumb.visible);
}

static void test_native_conversion(void) {
	/* Кламп в [0, max] и сатурация. */
	CHECK(forma_scroll_offset_to_native(-5.0f, 100.0f) == 0);
	CHECK(forma_scroll_offset_to_native(150.0f, 100.0f) == 100);
	CHECK(forma_scroll_offset_to_native(NAN, 100.0f) == 0);
	CHECK(forma_scroll_offset_to_native(50.0f, -5.0f) == 0);
	CHECK(forma_scroll_offset_to_native(1.0e30f, 1.0e30f) == UINT32_MAX);
	CHECK(forma_scroll_offset_to_native(3.0e9f, 3.0e9f) == 3000000000u);

	/* Точный roundtrip до 2^24. */
	CHECK(forma_scroll_offset_from_native(12345678u) == 12345678.0f);
	CHECK(forma_scroll_offset_from_native(0) == 0.0f);

	/* Большие значения: roundtrip в пределах шага float. */
	nk_uint big = forma_scroll_offset_to_native(3.0e9f, 3.0e9f);
	CHECK_NEAR(forma_scroll_offset_from_native(big), 3.0e9f, 256.0f);

	/* sync_native отражает кламп offset. */
	FormaScrollState s = {0};
	forma_scroll_update_geometry(&s, 0.0f, 600.0f, 0.0f, 1500.0f);
	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 100.5f);
	forma_scroll_sync_native(&s);
	CHECK(s.native_offset_x == 0);
	CHECK(s.native_offset_y == 100);
	CHECK_NEAR(forma_scroll_offset_from_native(s.native_offset_y), forma_scroll_offset_px(&s, FORMA_SCROLL_Y), 1.0f);

	forma_scroll_set_offset(&s, FORMA_SCROLL_Y, 5000.0f);
	forma_scroll_sync_native(&s);
	CHECK(s.native_offset_y == 900);
}

static void test_thumb_geometry(void) {
	/* Пропорциональный thumb: viewport 100 из content 400, track 400. */
	FormaScrollbarThumb t = forma_scroll_thumb(0.0f, 100.0f, 300.0f, 400.0f, 8.0f);
	CHECK(t.visible);
	CHECK_NEAR(t.size, 100.0f, 1e-6);
	CHECK_NEAR(t.offset, 0.0f, 1e-6);

	t = forma_scroll_thumb(150.0f, 100.0f, 300.0f, 400.0f, 8.0f);
	CHECK_NEAR(t.offset, 150.0f, 1e-6);

	t = forma_scroll_thumb(1000.0f, 100.0f, 300.0f, 400.0f, 8.0f);
	CHECK_NEAR(t.offset, 300.0f, 1e-6);

	/* Минимальный размер thumb. */
	t = forma_scroll_thumb(999.0f, 1.0f, 999.0f, 400.0f, 8.0f);
	CHECK(t.visible);
	CHECK_NEAR(t.size, 8.0f, 1e-6);
	CHECK_NEAR(t.offset, 392.0f, 1e-6);

	/* min больше track: thumb занимает весь track. */
	t = forma_scroll_thumb(500.0f, 100.0f, 300.0f, 400.0f, 500.0f);
	CHECK(t.visible);
	CHECK_NEAR(t.size, 400.0f, 1e-6);
	CHECK_NEAR(t.offset, 0.0f, 1e-6);

	/* Дробная геометрия. */
	t = forma_scroll_thumb(24.875f, 50.5f, 49.75f, 100.0f, 1.0f);
	CHECK(t.visible);
	CHECK_NEAR(t.size, 100.0f * (50.5f / 100.25f), 1e-4);
	CHECK_NEAR(t.offset, (100.0f - t.size) * (24.875f / 49.75f), 1e-4);

	/* Невидимость. */
	CHECK(!forma_scroll_thumb(0.0f, 100.0f, 0.0f, 400.0f, 8.0f).visible);
	CHECK(!forma_scroll_thumb(0.0f, 100.0f, 300.0f, 0.0f, 8.0f).visible);
	CHECK(!forma_scroll_thumb(0.0f, 100.0f, -1.0f, 400.0f, 8.0f).visible);
}

int forma_test_entry_test_scroll_core(int argc, char **argv) {
    (void)argc; (void)argv;
	test_zero_initialization();
	test_degenerate_sizes();
	test_offset_clamping();
	test_axis_independence();
	test_resize_and_content_change();
	test_fractional();
	test_non_finite();
	test_native_conversion();
	test_thumb_geometry();

	if (failures) {
		printf("Scroll core: %d failure(s)\n", failures);
		return 1;
	}
	printf("OK Scroll core: zero init, degenerate sizes, clamping, axis independence, "
		"resize, fractional, non-finite, native conversion, thumb geometry\n");
	return 0;
}
