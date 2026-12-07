#ifndef VQLAB_CAPTURE_H
#define VQLAB_CAPTURE_H

#include <stdbool.h>

/* GL-readback capture (the only mandatory capture path, spec section 6):
 * the frame is read from the currently-bound GL context, not from the
 * OS compositor. No DWM / PrintWindow dependency. */

/* Reads the default framebuffer of the CURRENTLY-BOUND GL context into a
 * malloc'd top-down BGRA buffer (caller frees). Call right after
 * forma_window_render: the FormaGUI GL context is still current and the
 * just-presented frame is readable. GL_READ_FRAMEBUFFER_BINDING /
 * GL_READ_BUFFER are saved and restored. */
bool vqlab_read_gl_backbuffer_mem(unsigned char **out, int *width, int *height);

/* Reads the current bound framebuffer (call BEFORE SwapWindow) and writes
 * a 32bpp top-down BMP. Used by raw scenes that own their GL loop. */
bool vqlab_capture_gl_backbuffer(const char *path, int width, int height);

/* Writes a 32bpp top-down BMP from a memory buffer. */
bool vqlab_write_bmp_mem(const char *path, const unsigned char *pix,
                         int width, int height);

/* Parks the OS cursor away from scene widgets (determinism): Windows moves
 * the global cursor to (0,0); elsewhere the SDL window cursor is warped. */
void vqlab_park_cursor(void);

/* Prints the measured rasterization environment as "VQENV <key> <value>"
 * lines. Needs a current GL context. regress.py pins these into the golden
 * manifest, so a set is only ever compared inside the environment it was
 * captured in. */
void vqlab_print_env_info(void);

#endif
