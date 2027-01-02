/* Standalone Nuklear SDL3/GL3 backend test (P0 section 4.2).
 * Builds and links with NO FormaGUI sources, headers, libraries or include
 * paths: the NK configuration lives in this TU, GL is declared by
 * mini_gl.h, and everything else is SDL3 + the backend header itself.
 * Covers: init, context, font stash, text/primitives/images/widgets,
 * input events, resize, cleanup, and a full re-init lifecycle. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

#define CK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static SDL_Window *make_window(const char *title, int w, int h,
                               SDL_GLContext *out_ctx) {
    SDL_Window *win = SDL_CreateWindow(title, w, h,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                       SDL_WINDOW_HIDDEN);
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        exit(1);
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        fprintf(stderr, "GL context failed: %s\n", SDL_GetError());
        exit(1);
    }
    SDL_GL_MakeCurrent(win, ctx);
    SDL_GL_SetSwapInterval(0);
    if (!mini_gl_load((void *(*)(const char *))SDL_GL_GetProcAddress)) {
        fprintf(stderr, "mini_gl_load failed\n");
        exit(1);
    }
    *out_ctx = ctx;
    return win;
}

static void bake_font(struct nk_sdl3_device *dev, struct nk_context *ctx, const char *font_path) {
    struct nk_font_atlas *atlas = NULL;
    CK(nk_sdl3_font_stash_begin(dev, &atlas));
    struct nk_font_config cfg = nk_font_config(13.0f);
    cfg.oversample_h = 1;
    cfg.oversample_v = 1;
    struct nk_font *font =
        nk_font_atlas_add_from_file(atlas, font_path, 13.0f, &cfg);
    if (!font) {
        fprintf(stderr, "font load failed: %s\n", font_path);
        exit(1);
    }
    CK(nk_sdl3_font_stash_end(dev));
    nk_style_set_font(ctx, &font->handle);
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin:
 * реестр окон по имени уходит, механизм nk_scope_* остаётся (до K4/K5).
 * Носитель навсегда привязан к арене контекста первого открытия
 * (nk_scope_open -> nk_command_buffer_init(&win->buffer, &ctx->memory)),
 * поэтому на teardown lifecycle он снимается со списка и обнуляется —
 * второй nk_sdl3_init даёт другой контекст. */
static struct nk_window carrier;          /* нули статической эпохи — это calloc-эквивалент */

static void frame_begin(struct nk_context *ctx, struct nk_rect bounds, nk_flags flags) {
    nk_clear(ctx);                        /* новый кадр: ctx->seq++ и освобождение арены */
    nk_scope_publish(ctx, &carrier);      /* порядок списка = порядок открытий = z-порядок */
    nk_scope_set_active(ctx, &carrier);   /* зеркало ctx->active — решение вызывающей стороны */
    nk_bool opened = nk_scope_open(ctx, &carrier, bounds, flags);
    CK(opened);                           /* вызов обязан выполняться и в NDEBUG: в assert он бы исчез */
}

static void frame_end(struct nk_context *ctx) {
    nk_scope_close(ctx);
}

static void render_widgets(struct nk_sdl3_device *dev, struct nk_context *ctx, SDL_Window *win,
                           int with_image, GLuint image_tex) {
    frame_begin(ctx, nk_rect(0, 0, 300, 220), 0);
    nk_layout_row_static(ctx, 22, 80, 2);
    if (nk_button_label(ctx, "Btn")) {}
    nk_label(ctx, "Backend standalone", NK_TEXT_LEFT);
    nk_checkbox_label(ctx, "check", &(nk_bool){0});
    nk_slider_float(ctx, 0.0f, &(float){0.5f}, 1.0f, 0.1f);
    if (with_image) {
        struct nk_image img = nk_image_id((int)image_tex);
        nk_layout_row_static(ctx, 32, 32, 4);
        nk_image(ctx, img);
    }
    frame_end(ctx);
    CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    SDL_GL_SwapWindow(win);
}

static void test_lifecycle(const char *font_path, int round) {
    SDL_GLContext gl_ctx = NULL;
    SDL_Window *win = make_window("standalone-backend", 320, 240, &gl_ctx);
    struct nk_sdl3_share_group *group = nk_sdl3_share_group_create();
    CK(group != NULL);
    struct nk_sdl3_device *dev = nk_sdl3_init(win, group, false);
    CK(dev != NULL);
    struct nk_context *ctx = nk_sdl3_context(dev);
    CK(ctx != NULL);

    bake_font(dev, ctx, font_path);

    int viewport_before[4];
    glGetIntegerv(GL_VIEWPORT, viewport_before);

    /* Primitives + text + widgets across a few frames. */
    for (int i = 0; i < 4; i++) {
        nk_input_begin(ctx);
        SDL_Event evt;
        while (SDL_PollEvent(&evt)) nk_sdl3_handle_event(dev, &evt);
        nk_input_end(ctx);
        render_widgets(dev, ctx, win, 0, 0);
    }
    CK(glGetError() == GL_NO_ERROR);

    /* Viewport follows the window size. */
    int viewport_after[4];
    glGetIntegerv(GL_VIEWPORT, viewport_after);
    CK(viewport_after[2] > 0 && viewport_after[3] > 0);

    /* Image path: 1x1 white texture through the mini loader. */
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    const unsigned char white[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (int i = 0; i < 2; i++) {
        nk_input_begin(ctx);
        nk_input_end(ctx);
        render_widgets(dev, ctx, win, 1, tex);
    }
    CK(glGetError() == GL_NO_ERROR);

    /* Synthetic input: motion + click reach the backend state. */
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.x = 123.0f;
    ev.motion.y = 77.0f;
    SDL_PushEvent(&ev);
    nk_input_begin(ctx);
    while (SDL_PollEvent(&ev)) nk_sdl3_handle_event(dev, &ev);
    nk_input_end(ctx);
    CK(ctx->input.mouse.pos.x == 123.0f && ctx->input.mouse.pos.y == 77.0f);
    render_widgets(dev, ctx, win, 0, 0);

    /* Resize: the backend recomputes display size per render; it must not
     * disturb the caller's GL state across the call (viewport restored).
     * Size-dependent clipping itself is covered by the visual lab. */
    SDL_SetWindowSize(win, 400, 300);
    SDL_zero(ev);
    ev.type = SDL_EVENT_WINDOW_RESIZED;
    ev.window.data1 = 400;
    ev.window.data2 = 300;
    nk_sdl3_handle_event(dev, &ev);
    render_widgets(dev, ctx, win, 0, 0);
    /* X11 applies resizes asynchronously: SDL's size updates only when the
     * ConfigureNotify is pumped (Windows does it synchronously), so wait
     * until the window actually reaches the requested size. */
    int viewport_resized[4];
    int pw = 0, ph = 0;
    for (int i = 0; i < 100; i++) {
        SDL_PumpEvents();
        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        if (pw == 400 && ph == 300) break;
        SDL_Delay(10);
    }
    CK(pw == 400 && ph == 300);
    glGetIntegerv(GL_VIEWPORT, viewport_resized);
    CK(viewport_resized[0] == viewport_before[0] &&
       viewport_resized[1] == viewport_before[1] &&
       viewport_resized[2] == viewport_before[2] &&
       viewport_resized[3] == viewport_before[3]);

    nk_scope_unlink(ctx, &carrier);
    nk_zero(&carrier, sizeof(carrier));
    nk_sdl3_shutdown(dev);
    nk_sdl3_share_group_destroy(group);
    SDL_GL_DestroyContext(gl_ctx);
    SDL_DestroyWindow(win);
    printf("ok backend lifecycle round %d\n", round);
}

int main(int argc, char **argv) {
    const char *font_path = argc > 1 ? argv[1] : "fonts/cascadia.ttf";

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    test_lifecycle(font_path, 1);
    /* Full re-init: shutdown must leave no state behind. */
    test_lifecycle(font_path, 2);

    SDL_Quit();
    printf("PASS nk_backend_standalone\n");
    return 0;
}
