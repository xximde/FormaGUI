/* Raw Nuklear primitive scenes drawn through FormaGUI's own nk_sdl3 backend.
 * This measures the fork's primitive geometry, AA fringe and text quads in
 * the exact configuration FormaGUI ships (AA on, pixel_round active). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <glad/gl.h>
#include <nuklear/nuklear.h>
#include <nuklear/nuklear_sdl3_gl3.h>
#include <SDL3/SDL.h>

#include "capture.h"
#include "vqlab.h"

typedef struct {
    SDL_Window *window;
    struct nk_context *ctx;
    struct nk_font *font;
    const char *out;
    const char *font_dir;
    int width, height;
} RawEnv;

static bool raw_setup(RawEnv *env, SDL_Window *window, const VqlabArgs *args,
                      int width, int height) {
    memset(env, 0, sizeof(*env));
    env->window = window;
    env->out = args->out;
    env->font_dir = args->font_dir;
    env->width = width;
    env->height = height;

    SDL_GLContext gl = SDL_GL_CreateContext(window);
    if (!gl) {
        fprintf(stderr, "GL context failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(window, gl);
    SDL_GL_SetSwapInterval(0);
    if (!gladLoadGL((GLADloadfunc)SDL_GL_GetProcAddress)) {
        fprintf(stderr, "gladLoadGL failed\n");
        return false;
    }
    env->ctx = nk_sdl3_init(window);
    if (!env->ctx) {
        fprintf(stderr, "nk_sdl3_init failed\n");
        return false;
    }
    /* nk_begin asserts a style font even for pure primitive scenes; bake
     * 1:1 into physical pixels, matching the FormaGUI default. */
    if (!env->font_dir) {
        fprintf(stderr, "raw mode requires --font-dir\n");
        return false;
    }
    {
        struct nk_font_atlas *atlas = NULL;
        if (!nk_sdl3_font_stash_begin(&atlas)) return false;
        struct nk_font_config cfg = nk_font_config(13.0f);
        cfg.oversample_h = 1;
        cfg.oversample_v = 1;
        char path[512];
        snprintf(path, sizeof(path), "%s/text.ttf", env->font_dir);
        env->font = nk_font_atlas_add_from_file(atlas, path, 13.0f, &cfg);
        if (!env->font) {
            fprintf(stderr, "font load failed: %s\n", path);
            nk_sdl3_font_stash_abort();
            return false;
        }
        if (!nk_sdl3_font_stash_end()) return false;
        /* add_from_file does not set atlas.default_font; FormaGUI's own flow
         * adds the embedded default first — here the loaded font is set
         * explicitly instead. */
        nk_style_set_font(env->ctx, &env->font->handle);
    }
    return true;
}

static void raw_pump(RawEnv *env) {
    nk_input_begin(env->ctx);
    SDL_Event event;
    while (SDL_PollEvent(&event)) nk_sdl3_handle_event(&event);
    nk_input_end(env->ctx);
}

static void raw_frame_begin(RawEnv *env, float bg_r, float bg_g, float bg_b) {
    struct nk_context *ctx = env->ctx;
    nk_clear(ctx);
    if (nk_begin(ctx, "raw", nk_rect(0, 0, (float)env->width, (float)env->height), 0)) {
        glClearColor(bg_r / 255.0f, bg_g / 255.0f, bg_b / 255.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
}

static void raw_frame_end(RawEnv *env) {
    nk_end(env->ctx);
    nk_sdl3_render(NK_ANTI_ALIASING_ON, 1024 * 1024, 1024 * 1024);
    /* No swap here: capture reads the back buffer before presentation. */
}

static void raw_settle(RawEnv *env, int frames, float bg_r, float bg_g, float bg_b) {
    for (int i = 0; i < frames; i++) {
        raw_pump(env);
        raw_frame_begin(env, bg_r, bg_g, bg_b);
        raw_frame_end(env);
    }
    vqlab_park_cursor();
    raw_pump(env);
    raw_frame_begin(env, bg_r, bg_g, bg_b);
    raw_frame_end(env);
}

/* ---------------- scenes ---------------- */

static void scene_rects(RawEnv *env) {
    struct nk_command_buffer *cb = nk_window_get_canvas(env->ctx);
    /* Fills: integer, half-pixel, odd/even sizes. */
    nk_fill_rect(cb, nk_rect(20, 20, 100, 50), 0, nk_rgb(200, 60, 60));
    nk_fill_rect(cb, nk_rect(140.5f, 20.5f, 100, 50), 0, nk_rgb(200, 60, 60));
    nk_fill_rect(cb, nk_rect(260, 20, 100.5f, 50.5f), 0, nk_rgb(200, 60, 60));
    nk_fill_rect(cb, nk_rect(380.25f, 20.25f, 99.75f, 49.75f), 0, nk_rgb(200, 60, 60));
    nk_fill_rect(cb, nk_rect(20, 90, 101, 51), 0, nk_rgb(60, 160, 90));
    /* Borders: thickness sweep on integer and half-pixel bounds. */
    for (int i = 0; i < 6; i++) {
        float t = (float)(i + 1);
        nk_stroke_rect(cb, nk_rect(20 + 110 * i, 160, 100, 50), 0, t,
                       nk_rgb(70, 140, 220));
        nk_stroke_rect(cb, nk_rect(20 + 110 * i, 230.5f, 100.5f, 50.5f), 0, t,
                       nk_rgb(70, 140, 220));
    }
    /* Nested fills with 1px shared edges: seam visibility test. */
    for (int i = 0; i < 8; i++) {
        nk_fill_rect(cb, nk_rect(20 + 40 * i, 300, 40, 40), 0,
                     nk_rgb(255 - i * 20, 80, 120 + i * 20));
    }
    /* Alpha sweep on dark background: blending quality. */
    for (int i = 0; i < 8; i++) {
        nk_fill_rect(cb, nk_rect(380 + 40 * i, 300, 40, 40), 0,
                     nk_rgba(255, 255, 255, (nk_byte)(30 * (i + 1))));
    }
}

static void scene_rounded(RawEnv *env) {
    struct nk_command_buffer *cb = nk_window_get_canvas(env->ctx);
    const float radii[] = {1, 2, 4, 8, 16, 32, 64, 128};
    for (int i = 0; i < 8; i++) {
        float r = radii[i];
        nk_fill_rect(cb, nk_rect(20 + 115 * i, 20, 100, 100), r,
                     nk_rgb(70, 140, 220));
        nk_fill_rect(cb, nk_rect(20 + 115 * i, 140, 100, 100), r,
                     nk_rgba(255, 255, 255, 140));
    }
    /* Border + rounding combined, thickness 1..4. */
    for (int i = 0; i < 8; i++) {
        float r = radii[i];
        nk_stroke_rect(cb, nk_rect(20 + 115 * i, 270, 100, 100), r,
                       (float)(i % 4 + 1), nk_rgb(240, 200, 70));
    }
    /* Large panel with moderate radius: long arc quality. */
    nk_fill_rect(cb, nk_rect(20, 400, 480, 200), 24, nk_rgb(50, 60, 90));
    nk_stroke_rect(cb, nk_rect(520, 400, 460, 200), 64, 2, nk_rgb(50, 190, 130));
    /* Radius larger than half-size (clamped by fork). */
    nk_fill_rect(cb, nk_rect(20, 620, 80, 40), 60, nk_rgb(180, 80, 200));
    nk_fill_rect(cb, nk_rect(120, 620, 40, 80), 60, nk_rgb(180, 80, 200));
}

static void scene_circles(RawEnv *env) {
    struct nk_command_buffer *cb = nk_window_get_canvas(env->ctx);
    const float radii[] = {1, 2, 4, 8, 16, 32, 64, 128};
    for (int i = 0; i < 8; i++) {
        float r = radii[i];
        float cx = 40 + 115 * i, cy = 80;
        nk_fill_circle(cb, nk_rect(cx - r, cy - r, 2 * r, 2 * r),
                       nk_rgb(70, 140, 220));
        nk_stroke_circle(cb, nk_rect(cx - r, cy - r + 180, 2 * r, 2 * r),
                         1.5f, nk_rgb(240, 200, 70));
    }
    /* Fractional center. */
    nk_fill_circle(cb, nk_rect(30.5f, 440.5f, 128.5f, 128.5f),
                   nk_rgb(60, 190, 130));
    /* Triangle / polygon (float pairs). */
    float poly[12] = {
        700, 40, 920, 90, 860, 190, 700, 160, 730, 120, 770, 110
    };
    nk_fill_polygon(cb, poly, 6, nk_rgba(220, 90, 120, 180));
}

static void scene_curves(RawEnv *env) {
    struct nk_command_buffer *cb = nk_window_get_canvas(env->ctx);
    /* Cubic bezier fixed 32 segments. */
    nk_stroke_curve(cb, 30, 300, 200, 100, 400, 500, 600, 250, 2.0f,
                    nk_rgb(240, 140, 60));
    /* Thin diagonal lines: AA fringe on 1px strokes. */
    for (int i = 0; i < 6; i++) {
        float t = (float)(i + 1);
        nk_stroke_line(cb, 30.0f + i * 2.0f, 400, 300, 440, t,
                       nk_rgb(150, 150, 160));
    }
    /* Horizontal + vertical at half-pixel positions, thickness sweep. */
    for (int i = 0; i < 6; i++) {
        float t = (float)(i + 1);
        nk_stroke_line(cb, 620, 30 + i * 18.5f, 940, 30 + i * 18.5f, t,
                       nk_rgb(150, 150, 160));
        nk_stroke_line(cb, 620 + i * 20.5f, 160, 620 + i * 20.5f, 380, t,
                       nk_rgb(150, 150, 160));
    }
    /* Overlapping half-alpha fills: blend stacking. */
    nk_fill_rect(cb, nk_rect(30, 500, 300, 120), 0, nk_rgba(255, 80, 40, 120));
    nk_fill_circle(cb, nk_rect(180, 480, 200, 200), nk_rgba(40, 120, 255, 120));
    nk_fill_rect(cb, nk_rect(620, 480, 320, 140), 16, nk_rgba(60, 220, 130, 110));
}

static void scene_text_raw(RawEnv *env) {
    struct nk_command_buffer *cb = nk_window_get_canvas(env->ctx);
    struct nk_user_font *font = &env->font->handle;
    if (!font) return;
    /* Same string at fractional x offsets: A14 snap response. */
    for (int i = 0; i < 8; i++) {
        char buf[64];
        snprintf(buf, sizeof(buf), "Offset %.2f", (float)i * 0.25f);
        nk_draw_text(cb, nk_rect(30.0f + (float)i * 0.25f, 30 + i * 20,
                                 400, 18), buf, (int)strlen(buf), font,
                     nk_rgba(0, 0, 0, 0), nk_rgb(235, 238, 245));
    }
    /* Cyrillic row. */
    nk_draw_text(cb, nk_rect(30, 220, 500, 18),
                 "Кириллица ЖЩЪЭ 0123", (int)strlen("Кириллица ЖЩЪЭ 0123"),
                 font, nk_rgba(0, 0, 0, 0), nk_rgb(235, 238, 245));
}

/* Dumps per-glyph metrics to CSV for offline analysis: advance rounding
 * patterns, quad width quirks, UV insets.
 * nk_font_glyph is defined inside NK_IMPLEMENTATION (invisible to consumers);
 * the layout below mirrors the fork compiled into FormaGUIStatic and is
 * validated per-run against nk_font_text_width before any dump. */
struct vqlab_font_glyph_view {
    nk_rune codepoint;
    float xadvance;
    float x0, y0, x1, y1, w, h;
    float u0, v0, u1, v1;
};

static void scene_metrics_dump(RawEnv *env, const char *out) {
    struct nk_font *font = env->font;
    if (!font) return;

    struct nk_user_font *uf = &font->handle;
    float advance_a = uf->width(uf->userdata, uf->height, "A", 1);
    float advance_b = uf->width(uf->userdata, uf->height, "B", 1);
    (void)advance_b;
    const struct vqlab_font_glyph_view *view =
        (const struct vqlab_font_glyph_view *)nk_font_find_glyph(font, (nk_rune)'A');
    if (!view) return;
    if (view->xadvance != advance_a) {
        fprintf(stderr, "[metrics] ABI drift: glyph xadvance %.6f != measured %.6f; "
                        "dump aborted (struct view stale)\n", view->xadvance, advance_a);
        return;
    }

    FILE *f = fopen(out, "w");
    if (!f) return;
    fprintf(f, "codepoint,advance,x0,y0,x1,y1,w,h,u0,v0,u1,v1\n");
    for (unsigned cp = 0x20; cp <= 0x7E; cp++) {
        const struct vqlab_font_glyph_view *g =
            (const struct vqlab_font_glyph_view *)nk_font_find_glyph(font, (nk_rune)cp);
        if (!g) continue;
        fprintf(f, "%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
                cp, g->xadvance, g->x0, g->y0, g->x1, g->y1,
                g->w, g->h, g->u0, g->v0, g->u1, g->v1);
    }
    for (unsigned cp = 0x400; cp <= 0x45F; cp++) {
        const struct vqlab_font_glyph_view *g =
            (const struct vqlab_font_glyph_view *)nk_font_find_glyph(font, (nk_rune)cp);
        if (!g) continue;
        fprintf(f, "%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
                cp, g->xadvance, g->x0, g->y0, g->x1, g->y1,
                g->w, g->h, g->u0, g->v0, g->u1, g->v1);
    }
    fclose(f);
}

bool vqlab_scene_raw(const char *scene, void *sdl_window, const VqlabArgs *args,
                     int width, int height) {
    RawEnv env;
    if (!raw_setup(&env, sdl_window, args, width, height)) return false;

    bool need_font = strncmp(scene, "raw_text", 8) == 0 ||
                     strncmp(scene, "raw_metrics", 11) == 0;
    if (need_font && !env.font && args->font_dir) {
        fprintf(stderr, "raw text scene requires --font-dir\n");
        return false;
    }

    raw_settle(&env, args->frames, 24, 26, 34);

    raw_frame_begin(&env, 24, 26, 34);
    if (strcmp(scene, "raw_rects") == 0) scene_rects(&env);
    else if (strcmp(scene, "raw_rounded") == 0) scene_rounded(&env);
    else if (strcmp(scene, "raw_circles") == 0) scene_circles(&env);
    else if (strcmp(scene, "raw_curves") == 0) scene_curves(&env);
    else if (strcmp(scene, "raw_text") == 0) scene_text_raw(&env);
    else if (strcmp(scene, "raw_metrics") == 0) scene_metrics_dump(&env, args->out);
    else {
        fprintf(stderr, "unknown raw scene: %s\n", scene);
        nk_end(env.ctx);
        return false;
    }
    raw_frame_end(&env);

    bool ok;
    if (strcmp(scene, "raw_metrics") == 0) {
        ok = true; /* CSV written by the scene itself */
    } else {
        ok = vqlab_capture_gl_backbuffer(args->out, env.width, env.height);
        SDL_GL_SwapWindow(sdl_window);
    }
    nk_sdl3_shutdown();
    return ok;
}
