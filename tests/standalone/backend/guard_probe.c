/* Anti-reverse-dependency guard probe (P0 section 4.3, last item).
 * Compiled with include paths restricted to: this directory (mini_gl.h),
 * src/includes/nuklear, and SDL3. If nuklear_sdl3_gl3.h ever regains a
 * dependency on FormaGUI headers (../../platform/... ../../rendering/...
 * forma/*.h), compilation fails and the CTest entry fails. */
#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_COMMAND_USERDATA
#define NK_UINT_DRAW_INDEX
#define NK_IMPLEMENTATION

#include "mini_gl.h"
#include <nuklear.h>
#define NK_SDL3_GL3_IMPLEMENTATION
#include <nuklear_sdl3_gl3.h>

int main(void) { return 0; }
