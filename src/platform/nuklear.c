#include <stddef.h>

#include "nuklear_config.h"

#define NK_IMPLEMENTATION
#define NK_SDL3_GL3_IMPLEMENTATION

#include <glad/gl.h>
#include <nuklear/nuklear.h>
#include <nuklear/nuklear_sdl3_gl3.h>

float forma_nuklear_kern_advance(const struct nk_user_font *font, nk_rune a, nk_rune b)
{
	if (!font || font->width != nk_font_text_width || !a || !b) return 0.0f;
	const struct nk_font *f = (const struct nk_font*)font->userdata.ptr;
	if (!f || !f->stb) return 0.0f;
	int kern = stbtt_GetCodepointKernAdvance(f->stb, a, b);
	if (!kern) return 0.0f;
	return (float)kern * f->kern_scale * (font->height / f->info.height);
}
