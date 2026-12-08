/* GL-readback capture: frames are read from the bound GL context so tests
 * never depend on DWM / PrintWindow / compositor state (spec section 6). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <glad/gl.h>
#include <SDL3/SDL.h>

#include "capture.h"
#include "vqlab.h"

int g_vqlab_visible = 0;

/* Manual visible regime (VQLAB_VISIBLE=1): windows are created hidden by
 * the test build (FORMA_TEST_WINDOWS_HIDDEN); the escape shows them after
 * create. Automated runs never call this — no flash, no focus steal. */
void vqlab_show_lab_windows(void) {
    int count = 0;
    SDL_Window **wins = SDL_GetWindows(&count);
    for (int i = 0; i < count; i++) {
        const char *t = SDL_GetWindowTitle(wins[i]);
        if (t && strncmp(t, "vqlab-", 6) == 0) SDL_ShowWindow(wins[i]);
    }
    SDL_free(wins);   /* SDL allocates the array on every call */
}

/* 32bpp top-down BMP via explicit little-endian byte packing (portable:
 * no Win32 ABI structs on non-Windows hosts). */
static bool write_bmp(FILE *f, const unsigned char *pix, int width, int height) {
    const int row_bytes = width * 4;
    const unsigned int data_offset = 14 + 40;
    const unsigned int file_size = data_offset + (unsigned int)row_bytes * height;
    unsigned char hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (unsigned char)(file_size & 0xFF);
    hdr[3] = (unsigned char)((file_size >> 8) & 0xFF);
    hdr[4] = (unsigned char)((file_size >> 16) & 0xFF);
    hdr[5] = (unsigned char)((file_size >> 24) & 0xFF);
    hdr[10] = (unsigned char)(data_offset & 0xFF);
    hdr[14] = 40; /* BITMAPINFOHEADER size */
    hdr[18] = (unsigned char)(width & 0xFF);
    hdr[19] = (unsigned char)((width >> 8) & 0xFF);
    hdr[20] = (unsigned char)((width >> 16) & 0xFF);
    hdr[21] = (unsigned char)((width >> 24) & 0xFF);
    hdr[22] = (unsigned char)(height & 0xFF);
    hdr[23] = (unsigned char)((height >> 8) & 0xFF);
    hdr[24] = (unsigned char)((height >> 16) & 0xFF);
    hdr[25] = (unsigned char)((height >> 24) & 0xFF);
    hdr[26] = 1; /* planes */
    hdr[28] = 32; /* bpp */
    if (fwrite(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) return false;
    for (int y = height - 1; y >= 0; y--) {
        if (fwrite(pix + (size_t)y * row_bytes, 1, (size_t)row_bytes, f) !=
            (size_t)row_bytes) return false;
    }
    return true;
}

bool vqlab_capture_gl_backbuffer(const char *path, int width, int height) {
    if (width <= 0 || height <= 0) {
        int vp[4];
        glGetIntegerv(GL_VIEWPORT, vp);
        width = vp[2];
        height = vp[3];
    }
    unsigned char *pix = (unsigned char *)malloc((size_t)width * height * 4);
    if (!pix) return false;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    /* GL_RGBA here (not BGRA): raw scenes compare against goldens captured
     * with this exact read order; format is pinned per capture function. */
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pix);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        fprintf(stderr, "glReadPixels error 0x%x\n", (unsigned)err);
        free(pix);
        return false;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(pix);
        return false;
    }
    bool ok = write_bmp(f, pix, width, height);
    fclose(f);
    free(pix);
    return ok;
}

bool vqlab_read_gl_backbuffer_mem(unsigned char **out, int *width, int *height) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    if (w <= 0 || h <= 0) return false;
    unsigned char *pix = (unsigned char *)malloc((size_t)w * h * 4);
    if (!pix) return false;
    GLint read_fb = 0;
    GLint read_buf = GL_BACK;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
    glGetIntegerv(GL_READ_BUFFER, &read_buf);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    /* Default framebuffer on Windows drivers stores BGRA; GL_RGBA readback
     * returns bytes in surface order, so read GL_BGRA for native BMP order
     * (driver-dependent format is part of the golden env-tag contract). */
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, pix);
    GLenum err = glGetError();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fb);
    glReadBuffer(read_buf);
    if (err != GL_NO_ERROR) {
        fprintf(stderr, "glReadPixels error 0x%x\n", (unsigned)err);
        free(pix);
        return false;
    }
    const int row_bytes = w * 4;
    unsigned char *flip = (unsigned char *)malloc((size_t)w * h * 4);
    if (!flip) {
        free(pix);
        return false;
    }
    for (int y = 0; y < h; y++)
        memcpy(flip + (size_t)y * row_bytes, pix + (size_t)(h - 1 - y) * row_bytes,
               (size_t)row_bytes);
    free(pix);
    *out = flip;
    *width = w;
    *height = h;
    return true;
}

bool vqlab_write_bmp_mem(const char *path, const unsigned char *pix,
                         int width, int height) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = write_bmp(f, pix, width, height);
    fclose(f);
    return ok;
}

void vqlab_park_cursor(void) {
    /* Hidden regime: the lab receives no real mouse input, parking only
     * disturbs the user's cursor for nothing. */
    if (!g_vqlab_visible) return;
#ifdef _WIN32
    SetCursorPos(0, 0);
#else
    int count = 0;
    SDL_Window **wins = SDL_GetWindows(&count);
    if (count > 0 && wins && wins[0]) SDL_WarpMouseInWindow(wins[0], 0.0f, 0.0f);
    SDL_free(wins);   /* SDL allocates the array on every call */
#endif
}
