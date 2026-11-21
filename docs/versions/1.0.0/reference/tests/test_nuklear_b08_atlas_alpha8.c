/* B08: монохромный атлас шрифта ALPHA8 + GL_R8 вместо RGBA32/GL_RGBA8.
 * CPU-часть: запечка ALPHA8 обязана быть эквивалентом RGBA32-запечки
 * (внутренний битмап в nuklear всегда alpha8; RGBA32 - лишь расширение
 * каждого байта покрытия до (255,255,255,coverage)). GL-часть (swizzle
 * (1,1,1,R) на текстуре GL_R8) проверяется визуально, здесь не тестируется.
 *
 * Два независимых атласа с идентичными конфигурациями (один и тот же
 * fonts/sharetech.otf, размеры 14 и 18, детерминированный stb_rect_pack):
 * один запекается ALPHA8, второй RGBA32. Сравниваются: размеры, каждый
 * пиксель (RGB==255, A(RGBA)==байт ALPHA8), количество ненулевых пикселей,
 * метрики каждого глифа (codepoint/xadvance/размеры/UV) и ширина строк.
 *
 * usage: test_nuklear_b08_atlas_alpha8
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *load_file(const char *path, size_t *size) {
	FILE *f = fopen(path, "rb");
	unsigned char *data;
	long len;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return NULL;
	}
	data = malloc((size_t)len);
	if (!data || fread(data, 1, (size_t)len, f) != (size_t)len) {
		free(data);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*size = (size_t)len;
	return data;
}

/* Одинаковая конфигурация для обоих атласов: два размера одного шрифта,
 * чтобы проверить упаковку нескольких шрифтов и курсорную область.
 * default_font атласа здесь не задействован: bake назначает его только
 * когда шрифты не добавлялись вовсе. */
static void build_atlas(struct nk_font_atlas *atlas, void *ttf, nk_size ttf_size,
						struct nk_font **out14, struct nk_font **out18) {
	struct nk_font_config cfg14, cfg18;
	nk_font_atlas_init_default(atlas);
	nk_font_atlas_begin(atlas);
	cfg14 = nk_font_config(14.0f);
	*out14 = nk_font_atlas_add_from_memory(atlas, ttf, ttf_size, 14.0f, &cfg14);
	if (!*out14) {
		printf("b08: FAIL add_from_memory 14\n");
		exit(2);
	}
	cfg18 = nk_font_config(18.0f);
	*out18 = nk_font_atlas_add_from_memory(atlas, ttf, ttf_size, 18.0f, &cfg18);
	if (!*out18) {
		printf("b08: FAIL add_from_memory 18\n");
		exit(2);
	}
}

int main(void) {
	int fails = 0;
	size_t ttf_size = 0;
	unsigned char *ttf = load_file("fonts/sharetech.otf", &ttf_size);
	if (!ttf) {
		printf("b08: FAIL cannot read fonts/sharetech.otf (run from repo root)\n");
		return 3;
	}

	struct nk_font_atlas atlas_a8, atlas_rgba;
	struct nk_font *f14_a8, *f18_a8, *f14_rgba, *f18_rgba;
	memset(&atlas_a8, 0, sizeof(atlas_a8));
	memset(&atlas_rgba, 0, sizeof(atlas_rgba));
	build_atlas(&atlas_a8, ttf, ttf_size, &f14_a8, &f18_a8);
	build_atlas(&atlas_rgba, ttf, ttf_size, &f14_rgba, &f18_rgba);

	int w_a8 = 0, h_a8 = 0, w_rgba = 0, h_rgba = 0;
	const unsigned char *img_a8 = nk_font_atlas_bake(&atlas_a8, &w_a8, &h_a8, NK_FONT_ATLAS_ALPHA8);
	const unsigned char *img_rgba = nk_font_atlas_bake(&atlas_rgba, &w_rgba, &h_rgba, NK_FONT_ATLAS_RGBA32);
	if (!img_a8 || !img_rgba || w_a8 <= 0 || h_a8 <= 0) {
		printf("b08: FAIL bake (a8=%d rgba=%d)\n", img_a8 != NULL, img_rgba != NULL);
		return 4;
	}
	if (w_a8 != w_rgba || h_a8 != h_rgba) {
		printf("b08: FAIL dims a8=%dx%d rgba=%dx%d\n", w_a8, h_a8, w_rgba, h_rgba);
		fails++;
	} else {
		size_t pixels = (size_t)w_a8 * (size_t)h_a8;
		size_t nonzero = 0, mismatches = 0, nonwhite = 0;
		for (size_t i = 0; i < pixels; i++) {
			if (img_rgba[i * 4 + 0] != 255 || img_rgba[i * 4 + 1] != 255 ||
				img_rgba[i * 4 + 2] != 255)
				nonwhite++;
			if (img_rgba[i * 4 + 3] != img_a8[i]) {
				if (mismatches < 8)
					printf("b08: coverage mismatch at %zu: rgba.a=%u a8=%u\n",
						i, (unsigned)img_rgba[i * 4 + 3], (unsigned)img_a8[i]);
				mismatches++;
			}
			if (img_a8[i]) nonzero++;
		}
		if (mismatches) {
			printf("b08: FAIL coverage mismatches=%zu\n", mismatches);
			fails++;
		}
		if (nonwhite) {
			printf("b08: FAIL non-white RGB pixels=%zu\n", nonwhite);
			fails++;
		}
		if (nonzero == 0) {
			printf("b08: FAIL atlas has no ink\n");
			fails++;
		} else {
			printf("b08 atlas %dx%d ink=%zu px (CPU-bake saved %zu bytes -> GL_R8)\n",
				w_a8, h_a8, nonzero, pixels * 3);
		}
	}

	/* Метрики глифов: одинаковая упаковка -> побайтово одинаковые записи. */
	if (atlas_a8.glyph_count != atlas_rgba.glyph_count) {
		printf("b08: FAIL glyph_count %zu != %zu\n",
			(size_t)atlas_a8.glyph_count, (size_t)atlas_rgba.glyph_count);
		fails++;
	} else {
		unsigned diff = 0;
		for (int i = 0; i < atlas_a8.glyph_count; i++) {
			const struct nk_font_glyph *ga = &atlas_a8.glyphs[i];
			const struct nk_font_glyph *gr = &atlas_rgba.glyphs[i];
			if (ga->codepoint != gr->codepoint ||
				ga->xadvance != gr->xadvance ||
				ga->x0 != gr->x0 || ga->y0 != gr->y0 ||
				ga->x1 != gr->x1 || ga->y1 != gr->y1 ||
				ga->w != gr->w || ga->h != gr->h ||
				ga->u0 != gr->u0 || ga->v0 != gr->v0 ||
				ga->u1 != gr->u1 || ga->v1 != gr->v1) {
				if (diff < 4)
					printf("b08: glyph %d cp=%u vs %u differs\n",
						i, ga->codepoint, gr->codepoint);
				diff++;
			}
		}
		if (diff) {
			printf("b08: FAIL glyph metric diffs=%u\n", diff);
			fails++;
		}
	}

	/* Ширина строк через хендл шрифта: измерение не зависит от формата. */
	static const char *samples[] = {
		"Hello, FormaGUI", "Привет, мир 123", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E",
		"mix 14px/18px widths"
	};
	for (size_t s = 0; s < sizeof(samples) / sizeof(samples[0]); s++) {
		float wa14 = nk_font_text_width(nk_handle_ptr(f14_a8), f14_a8->info.height, samples[s], -1);
		float wr14 = nk_font_text_width(nk_handle_ptr(f14_rgba), f14_rgba->info.height, samples[s], -1);
		float wa18 = nk_font_text_width(nk_handle_ptr(f18_a8), f18_a8->info.height, samples[s], -1);
		float wr18 = nk_font_text_width(nk_handle_ptr(f18_rgba), f18_rgba->info.height, samples[s], -1);
		if (wa14 != wr14) {
			printf("b08: FAIL width 14 \"%s\": %f != %f\n", samples[s], wa14, wr14);
			fails++;
		}
		if (wa18 != wr18) {
			printf("b08: FAIL width 18 \"%s\": %f != %f\n", samples[s], wa18, wr18);
			fails++;
		}
	}

	nk_font_atlas_clear(&atlas_a8);
	nk_font_atlas_clear(&atlas_rgba);
	free(ttf);

	if (fails) {
		printf("test_nuklear_b08_atlas_alpha8: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b08_atlas_alpha8: PASS\n");
	return 0;
}
