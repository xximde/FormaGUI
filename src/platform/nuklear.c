#include <stddef.h>

#include "nuklear_config.h"

#define NK_IMPLEMENTATION
#define NK_SDL3_GL3_IMPLEMENTATION

#include <glad/gl.h>
#include <nuklear/nuklear.h>
#include <nuklear/nuklear_sdl3_gl3.h>

#include <forma/forma_color.h>
#include "core/color/forma_color_internal.h"

struct nk_color forma_nuklear_color(FormaColor color) {
	/* Q2: nk_color хранит линейный float — мост прямой, без промежуточного
	 * sRGB-u8 квантования (уточнение цвета с float-источником сохраняет
	 * точность; u8-источники проходят решётку bit-в-bit в конструкторах). */
	struct nk_color out = {0.0f, 0.0f, 0.0f, 0.0f};
	if (!color.set) return out;
	out.r = color.r;
	out.g = color.g;
	out.b = color.b;
	out.a = color.a;
	return out;
}

float forma_nuklear_kern_advance(const struct nk_user_font *font, nk_rune a, nk_rune b)
{
	if (!font || font->width != nk_font_text_width || !a || !b) return 0.0f;
	const struct nk_font *f = (const struct nk_font*)font->userdata.ptr;
	if (!f || !f->stb) return 0.0f;
	int kern = stbtt_GetCodepointKernAdvance(f->stb, a, b);
	if (!kern) return 0.0f;
	return (float)kern * f->kern_scale * (font->height / f->info.height);
}
