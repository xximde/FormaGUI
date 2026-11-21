#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/widgets/forma_text_internal.h"

void *(*forma_text_ellipsis_alloc_hook)(void *ptr, size_t size) = NULL;

bool forma_text_ellipsize(const struct nk_user_font *font, const char *text, float available_width, char *buffer, size_t capacity) {
	static const char ellipsis[] = "\xE2\x80\xA6";
	if (!font || !font->width || !text || !buffer || !capacity || !isfinite(available_width) || available_width <= 0.0f) return false;

	size_t size = strlen(text);
	if (!size || size > INT_MAX - 1 || size > SIZE_MAX - sizeof(ellipsis) || capacity < size + sizeof(ellipsis)) return false;
	int length = (int)size;
	float width = font->width(font->userdata, font->height, text, length);
	if (!isfinite(width) || width <= available_width) return false;

	float ellipsis_width = font->width(font->userdata, font->height, ellipsis, (int)(sizeof(ellipsis) - 1));
	if (!isfinite(ellipsis_width) || ellipsis_width > available_width) return false;

	/* P06: ширины шрифта аддитивны (nk_font_text_width суммирует xadvance
	 * по рунам без кернинга), поэтому растущий префикс не перемеряется
	 * целиком: накапливается по одному glyph-у, O(L) замеров вместо
	 * O(L^2) полных пересканирований. Порядок и значения слагаемых те же,
	 * результат побитово совпадает со старым алгоритмом. */
	float limit = available_width - ellipsis_width;
	int position = 0, fitted = 0;
	float accumulated = 0.0f;
	while (position < length) {
		nk_rune rune = 0;
		int bytes = nk_utf_decode(text + position, &rune, length - position);
		if (bytes <= 0 || bytes > length - position || rune == NK_UTF_INVALID) break;
		int next = position + bytes;
		float rune_width = font->width(font->userdata, font->height, text + position, bytes);
		if (!isfinite(rune_width) || accumulated + rune_width > limit) break;
		accumulated += rune_width;
		fitted = next;
		position = next;
	}

	memcpy(buffer, text, (size_t)fitted);
	memcpy(buffer + fitted, ellipsis, sizeof(ellipsis));
	return true;
}
