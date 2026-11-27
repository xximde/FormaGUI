#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/widgets/forma_text_internal.h"
#include "core/widgets/forma_nuklear_internal.h"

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

	/* P06: ширины шрифта аддитивны, поэтому растущий префикс не перемеряется
	 * целиком: накапливается по одному glyph-у, O(L) замеров вместо O(L^2)
	 * полных пересканирований.
	 * P3 §4: кернинг — слагаемое глифа = (advance + kern пары) в том же
	 * порядке операций, что в nk_font_text_width; нарисованная строка
	 * prefix+ellipsis содержит пару (последняя руна префикса, '…'), поэтому
	 * проверка помещения учитывает kern(rune,'…') у кандидата на последнюю
	 * руну. Без кернинга (f->stb == NULL или kern==0) слагаемые совпадают с
	 * прежним алгоритмом побитово (+0.0f точен). */
	float limit = available_width;
	int position = 0, fitted = 0;
	float accumulated = 0.0f;
	float pending = 0.0f;
	nk_rune last_rune = NK_UTF_INVALID;
	while (position < length) {
		nk_rune rune = 0;
		int bytes = nk_utf_decode(text + position, &rune, length - position);
		if (bytes <= 0 || bytes > length - position || rune == NK_UTF_INVALID) break;
		int next = position + bytes;
		float rune_width = font->width(font->userdata, font->height, text + position, bytes);
		if (!isfinite(rune_width)) break;
		float kern_px = forma_nuklear_kern_advance(font, last_rune, rune);
		float ell_kern_px = forma_nuklear_kern_advance(font, rune, 0x2026);
		float term = pending + kern_px;
		float candidate = accumulated + term;
		candidate += rune_width + ell_kern_px;
		candidate += ellipsis_width;
		if (candidate > limit) break;
		accumulated += term;
		pending = rune_width;
		last_rune = rune;
		fitted = next;
		position = next;
	}

	memcpy(buffer, text, (size_t)fitted);
	memcpy(buffer + fitted, ellipsis, sizeof(ellipsis));
	return true;
}
