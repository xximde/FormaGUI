/* A13: nk_text_clamp возвращает согласованную тройку (длина в байтах,
 * число глифов, ширина), описывающую один и тот же префикс. Прежняя
 * версия считала ширину до последнего принятого глифа, а длину/глифы -
 * после него, и перезаписывала sep-границу обычными глифами: непомещающийся
 * текст центрировался по неверной ширине.
 *
 * Моноширинный стабиль-шрифт: ширина = len * 8 (по байтам, как требует
 * контракт nk_user_font.width). Для каждого случая проверяются:
 *   1) точная тройка (ret, glyphs, width);
 *   2) согласованность: width(text, ret) == width;
 *   3) glyphs == число глифов (UTF-8) в префиксе ret байтов.
 *
 * usage: test_nuklear_a13_text_clamp
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

static float mono_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 8.0f;
}

static struct nk_user_font mono_font;

/* Считает число глифов UTF-8 в первых `bytes` байтах. */
static int utf_glyphs(const char *text, int bytes) {
	int count = 0;
	int pos = 0;
	nk_rune u;
	int gl = nk_utf_decode(text, &u, bytes);
	while (gl && pos < bytes) {
		pos += gl;
		count++;
		if (pos >= bytes) break;
		gl = nk_utf_decode(text + pos, &u, bytes - pos);
	}
	return count;
}

static int check(const char *label, const char *text, int len, float space,
	const nk_rune *seps, int sep_count,
	int expect_ret, int expect_glyphs, float expect_width) {
	int glyphs = -1;
	float width = -1.0f;
	int ret;
	float prefix_width;
	int prefix_glyphs;

	ret = nk_text_clamp(&mono_font, text, len, space, &glyphs, &width,
		(nk_rune *)seps, sep_count);
	if (ret != expect_ret) {
		printf("a13 %s: FAIL ret=%d expected %d\n", label, ret, expect_ret);
		return 1;
	}
	if (glyphs != expect_glyphs) {
		printf("a13 %s: FAIL glyphs=%d expected %d\n", label, glyphs, expect_glyphs);
		return 1;
	}
	if (width != expect_width) {
		printf("a13 %s: FAIL width=%f expected %f\n", label, width, expect_width);
		return 1;
	}
	/* согласованность тройки: все три числа описывают префикс ret байтов */
	prefix_width = mono_width(nk_handle_id(0), mono_font.height, text, ret);
	if (prefix_width != width) {
		printf("a13 %s: FAIL inconsistent triple: width(%d bytes)=%f != width=%f\n",
			label, ret, prefix_width, width);
		return 1;
	}
	prefix_glyphs = utf_glyphs(text, ret);
	if (prefix_glyphs != glyphs) {
		printf("a13 %s: FAIL inconsistent triple: utf glyphs in %d bytes=%d != glyphs=%d\n",
			label, ret, prefix_glyphs, glyphs);
		return 1;
	}
	printf("a13 %s: ok (ret=%d glyphs=%d width=%f)\n", label, ret, glyphs, width);
	return 0;
}

int main(void) {
	int fails = 0;
	static const nk_rune space_sep[] = { ' ' };

	mono_font.width = mono_width;
	mono_font.height = 14.0f;

	/* весь текст умещается */
	fails += check("fits", "Hello World", 11, 100.0f, space_sep, 1, 11, 11, 88.0f);
	/* граница по ширине до разделителя: "Hello" */
	fails += check("cut-at-width", "Hello World", 11, 40.0f, space_sep, 1, 5, 5, 40.0f);
	/* граница по разделителю: "Hello " - ширина до пробела, не до "W" */
	fails += check("cut-at-sep", "Hello World", 11, 50.0f, space_sep, 1, 6, 6, 48.0f);
	/* тот же случай без разделителей: согласованный принятый префикс "Hello W" */
	fails += check("cut-no-sep", "Hello World", 11, 50.0f, NULL, 0, 7, 7, 56.0f);
	/* UTF-8: два байта на глиф; граница между глифами, glyphs != bytes */
	/* "привет" = 6 глифов x 2 байта; space=32 -> 2 глифа (4 байта, 32px) */
	fails += check("utf8-boundary", "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82", 12,
		32.0f, NULL, 0, 4, 2, 32.0f);
	/* пустой текст */
	fails += check("empty", "", 0, 100.0f, space_sep, 1, 0, 0, 0.0f);

	if (fails) {
		printf("test_nuklear_a13_text_clamp: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_a13_text_clamp: PASS\n");
	return 0;
}
