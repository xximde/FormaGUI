/* HIGH-3 validation test: an atlas whose glyphs do not fit must fail the
 * bake (return NULL) instead of publishing a silently incomplete atlas.
 *
 * Headless, CPU-only: uses the Nuklear font baker directly, no GL context.
 * Exit 0 = incomplete packing is detected; non-zero = silent success (bug).
 */
#include <stdio.h>

#include "nuklear_config.h"
#define NK_IMPLEMENTATION
#include <nuklear/nuklear.h>

#define FONT_PATH "fonts/cascadia.ttf"

static int bake_case(float size, const char *label, int expect_success) {
	struct nk_font_atlas atlas;
	struct nk_font *font;
	const void *image;
	int width = 0, height = 0;

	nk_font_atlas_init_default(&atlas);
	nk_font_atlas_begin(&atlas);
	font = nk_font_atlas_add_from_file(&atlas, FONT_PATH, size, NULL);
	if (!font) {
		printf("%s: FAIL (cannot open %s)\n", label, FONT_PATH);
		nk_font_atlas_clear(&atlas);
		return 1;
	}
	image = nk_font_atlas_bake(&atlas, &width, &height, NK_FONT_ATLAS_RGBA32);
	nk_font_atlas_clear(&atlas);

	if (expect_success) {
		if (!image || width <= 0 || height <= 0) {
			printf("%s: FAIL (expected bake to succeed, got image=%p %dx%d)\n", label, (void *)image, width, height);
			return 1;
		}
		printf("%s: ok (baked %dx%d)\n", label, width, height);
	} else {
		if (image) {
			printf("%s: FAIL (incomplete packing baked silently as success, atlas %dx%d)\n", label, width, height);
			return 1;
		}
		printf("%s: ok (bake rejected incomplete packing, returned NULL)\n", label);
	}
	return 0;
}

int main(void) {
	int failures = 0;
	failures += bake_case(13.0f, "normal-size bake", 1);
	failures += bake_case(1400.0f, "oversized bake (cannot fit 32768px)", 0);
	if (failures) {
		printf("FAILED: %d case(s)\n", failures);
		return 1;
	}
	printf("OK\n");
	return 0;
}
