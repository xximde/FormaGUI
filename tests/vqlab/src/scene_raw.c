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
    struct nk_sdl3_device *nksdl;
    struct nk_sdl3_share_group *group;
    struct nk_context *ctx;
    /* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin.
     * Сцена рисует примитивы в canvas носителя; реестр окон по имени здесь
     * не предмет, а only-каркас. Носитель — память сцены: снятие nk_scope_unlink
     * перед уничтожением контекста. */
    struct nk_window carrier;
    struct nk_font *font;
    const char *out;
    const char *font_dir;
    int width, height;
    int cap_w, cap_h;
} RawEnv;

static bool raw_setup(RawEnv *env, SDL_Window *window, const VqlabArgs *args,
                      int width, int height, int cap_w, int cap_h) {
    memset(env, 0, sizeof(*env));
    env->window = window;
    env->out = args->out;
    env->font_dir = args->font_dir;
    env->width = width;
    env->height = height;
    env->cap_w = cap_w;
    env->cap_h = cap_h;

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
    env->group = nk_sdl3_share_group_create();
    if (!env->group) {
        fprintf(stderr, "share group create failed\n");
        return false;
    }
    env->nksdl = nk_sdl3_init(window, env->group, false);
    if (!env->nksdl) {
        fprintf(stderr, "nk_sdl3_init failed\n");
        return false;
    }
    env->ctx = nk_sdl3_context(env->nksdl);
    /* Synthetic scale (FORMA_UI_SCALE): the backend defaults to 1.0 and the
     * production wrapper is bypassed here, so apply the override directly.
     * The window is cap = logical * scale device pixels; events, rendering
     * and the scale transform then follow the production HiDPI pipeline. */
    {
        const char *raw = SDL_getenv("FORMA_UI_SCALE");
        if (raw && *raw) {
            float s = (float)SDL_atof(raw);
            if (s > 0.0f && s < 64.0f) nk_sdl3_set_ui_scale(env->nksdl, s);
        }
    }
    /* The scope open asserts a style font even for pure primitive scenes; bake
     * 1:1 into physical pixels, matching the FormaGUI default. */
    if (!env->font_dir) {
        fprintf(stderr, "raw mode requires --font-dir\n");
        return false;
    }
    {
        struct nk_font_atlas *atlas = NULL;
        if (!nk_sdl3_font_stash_begin(env->nksdl, &atlas)) return false;
        struct nk_font_config cfg = nk_font_config(13.0f);
        cfg.oversample_h = 1;
        cfg.oversample_v = 1;
        char path[512];
        snprintf(path, sizeof(path), "%s/text.ttf", env->font_dir);
        env->font = nk_font_atlas_add_from_file(atlas, path, 13.0f, &cfg);
        if (!env->font) {
            fprintf(stderr, "font load failed: %s\n", path);
            nk_sdl3_font_stash_abort(env->nksdl);
            return false;
        }
        if (!nk_sdl3_font_stash_end(env->nksdl)) return false;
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
    while (SDL_PollEvent(&event)) nk_sdl3_handle_event(env->nksdl, &event);
    nk_input_end(env->ctx);
}

/* RD-08: glClearColor задаёт ЛИНЕЙНЫЙ цвет; сцена выбирает байты
 * представления (bg как u8), поэтому в clear передаётся decode(bg) —
 * encode на записи (HW в sRGB-FBO либо encode-blit фоллбека) возвращает
 * исходные байты. */
static float raw_srgb_decode(float c) {
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static void raw_frame_begin(RawEnv *env, float bg_r, float bg_g, float bg_b) {
    struct nk_context *ctx = env->ctx;
    nk_clear(ctx);
    /* RD-08 §5.6: целевой кадровый буфер — основной путь no-op, фоллбек
     * биндит линейный 16F FBO (весь кадр в линейном premul-домене). */
    if (!nk_sdl3_device_frame_target_begin(env->nksdl)) {
        fprintf(stderr, "frame target begin failed\n");
        exit(2);
    }
    /* Открытие скоупа проверяется вне assert: с NDEBUG аргумент assert не
     * вычисляется, и весь вызов исчез бы вместе с кадром. */
    nk_scope_publish(ctx, &env->carrier);
    nk_scope_set_active(ctx, &env->carrier);
    if (nk_scope_open(ctx, &env->carrier, nk_rect(0, 0, (float)env->width, (float)env->height), 0)) {
        glClearColor(raw_srgb_decode(bg_r / 255.0f), raw_srgb_decode(bg_g / 255.0f),
                     raw_srgb_decode(bg_b / 255.0f), 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
}

static void raw_frame_end(RawEnv *env) {
    nk_scope_close(env->ctx);
    /* GFX-13: бэкенд возвращает статус эмитирования — отказ фатален для
     * замера (golden был бы снят с неполного кадра). */
    if (!nk_sdl3_render(env->nksdl, NK_ANTI_ALIASING_ON)) {
        unsigned res = 0; int cause = 0;
        nk_sdl3_render_fail_info(env->nksdl, &res, &cause);
        fprintf(stderr, "nk_sdl3_render failed: convert=%u cause=%d\n", res, cause);
        exit(2);
    }
    /* RD-08 §5.6: фоллбек — encode-blit в backbuffer до захвата; основной
     * путь no-op. Capture читает backbuffer до SwapWindow. */
    nk_sdl3_device_frame_target_end(env->nksdl);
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
    struct nk_command_buffer *cb = &env->carrier.buffer;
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
    struct nk_command_buffer *cb = &env->carrier.buffer;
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
    struct nk_command_buffer *cb = &env->carrier.buffer;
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
    struct nk_command_buffer *cb = &env->carrier.buffer;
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
    struct nk_command_buffer *cb = &env->carrier.buffer;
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

/* §7: adjacent-fill grid with fractional boundaries. Every boundary lands on
 * x.25/x.5/x.75 so a pre-2.0.0 short-truncated pipeline leaves either a
 * background-colored gap or a doubled column along the seams. */
static void scene_fractional_grid(RawEnv *env) {
    struct nk_command_buffer *cb = &env->carrier.buffer;
    /* Column strip: widths 33.25/33.5/33.25 → boundaries at 30.25, 63.5, 97,
     * 130.25 ... all fractional. Same hue family so ±1px seams are visible. */
    float x = 30.25f;
    for (int i = 0; i < 8; i++) {
        float w = (i % 2 == 0) ? 33.25f : 33.5f;
        nk_fill_rect(cb, nk_rect(x, 30, w, 120), 0,
                     nk_rgb((nk_byte)(210 - i * 14), 90, (nk_byte)(110 + i * 12)));
        x += w;
    }
    /* Row strip stacked directly on the columns' bottom edge (y = 150). */
    float y = 150.0f;
    for (int i = 0; i < 8; i++) {
        float h = (i % 2 == 0) ? 24.5f : 24.75f;
        nk_fill_rect(cb, nk_rect(30.25f, y, 261.25f, h), 0,
                     nk_rgb(90, (nk_byte)(180 - i * 12), (nk_byte)(70 + i * 10)));
        y += h;
    }
    /* Checkerboard: fractional cells sharing every edge, mixed dark/light. */
    for (int r = 0; r < 6; r++) {
        for (int c = 0; c < 10; c++) {
            float cx = 320.25f + c * 39.5f;
            float cy = 30.5f + r * 39.5f;
            nk_byte v = (nk_byte)(((r + c) % 2 == 0) ? 205 : 55);
            nk_fill_rect(cb, nk_rect(cx, cy, 39.5f, 39.5f), 0, nk_rgb(v, v, v));
        }
    }
    /* Hairline separators: 1px stroke rows between fractional fills. */
    for (int i = 0; i < 6; i++) {
        float ly = 280.5f + i * 30.25f;
        nk_fill_rect(cb, nk_rect(30.25f, ly, 120.75f, 29.75f), 0,
                     nk_rgb(60, 90, 130));
        nk_stroke_line(cb, 160.0f, ly + 0.0f, 480.5f, ly + 0.0f, 1.0f,
                       nk_rgb(220, 225, 235));
    }
}

/* §7: thin-stroke matrix — 1 / 1.5 / 2 / 3 logical px at integer and
 * half-pixel positions, horizontal, vertical and shallow-diagonal. */
static void scene_thin_lines(RawEnv *env) {
    struct nk_command_buffer *cb = &env->carrier.buffer;
    const float th[] = {1.0f, 1.5f, 2.0f, 3.0f};
    for (int i = 0; i < 4; i++) {
        float y0 = 40.0f + (float)i * 44.0f;
        /* Integer boundary, half boundary, fractional boundary. */
        nk_stroke_line(cb, 30.0f, y0, 290.0f, y0, th[i], nk_rgb(235, 238, 245));
        nk_stroke_line(cb, 30.0f, y0 + 0.5f, 290.0f, y0 + 0.5f, th[i],
                       nk_rgb(235, 238, 245));
        nk_stroke_line(cb, 30.0f, y0 + 0.25f, 290.0f, y0 + 0.25f, th[i],
                       nk_rgb(235, 238, 245));
        /* Vertical counterparts. */
        float x0 = 320.0f + (float)i * 44.0f;
        nk_stroke_line(cb, x0, 30.0f, x0, 220.0f, th[i], nk_rgb(90, 190, 130));
        nk_stroke_line(cb, x0 + 0.5f, 30.0f, x0 + 0.5f, 220.0f, th[i],
                       nk_rgb(90, 190, 130));
        nk_stroke_line(cb, x0 + 0.25f, 30.0f, x0 + 0.25f, 220.0f, th[i],
                       nk_rgb(90, 190, 130));
        /* Shallow diagonal (slope ~1/8): AA coverage balance. */
        nk_stroke_line(cb, 520.0f, 40.0f + (float)i * 60.0f,
                       940.0f, 92.0f + (float)i * 60.0f, th[i],
                       nk_rgb(230, 150, 60));
        /* Rect outlines at the same thicknesses for corner join quality. */
        nk_stroke_rect(cb, nk_rect(520.25f + (float)i * 110.0f, 300.5f, 100.75f, 80.25f),
                       0, th[i], nk_rgb(200, 80, 160));
    }
    /* 1px grid mesh on half-pixel crossings: dot-vs-line artifact probe. */
    for (int i = 0; i < 12; i++) {
        float p = 320.5f + (float)i * 10.5f;
        nk_stroke_line(cb, p, 250.0f, p, 370.0f, 1.0f, nk_rgb(120, 126, 140));
    }
    for (int i = 0; i < 12; i++) {
        float p = 250.5f + (float)i * 10.5f;
        nk_stroke_line(cb, 320.0f, p, 550.0f, p, 1.0f, nk_rgb(120, 126, 140));
    }
}

/* §7: nested scissor clipping at fractional coordinates. The fork has no
 * pop_scissor: narrower clips are restored by re-pushing the wider rect. */
static void scene_nested_clip(RawEnv *env) {
    struct nk_command_buffer *cb = &env->carrier.buffer;
    struct nk_rect full = nk_rect(0.0f, 0.0f, (float)env->width, (float)env->height);
    /* Level 1: outer fractional panel. */
    struct nk_rect outer = nk_rect(60.25f, 40.5f, 300.75f, 220.25f);
    nk_push_scissor(cb, outer);
    nk_fill_rect(cb, nk_rect(30.0f, 20.0f, 380.0f, 260.0f), 0, nk_rgb(70, 90, 140));
    /* Diagonal stripe crossing the clip edge. */
    for (int i = 0; i < 6; i++) {
        nk_stroke_line(cb, 40.0f + (float)i * 60.0f, 260.0f,
                       160.0f + (float)i * 60.0f, 20.0f, 3.0f,
                       nk_rgb(230, 170, 70));
    }
    /* Level 2: inner fractional region cutting the same content. */
    struct nk_rect inner = nk_rect(140.5f, 90.25f, 160.5f, 120.75f);
    nk_push_scissor(cb, inner);
    nk_fill_rect(cb, nk_rect(30.0f, 20.0f, 380.0f, 260.0f), 0, nk_rgb(190, 80, 90));
    for (int i = 0; i < 6; i++) {
        nk_stroke_line(cb, 40.0f + (float)i * 60.0f, 260.0f,
                       160.0f + (float)i * 60.0f, 20.0f, 3.0f,
                       nk_rgb(240, 230, 130));
    }
    /* Back to level 1, then to the full canvas. */
    nk_push_scissor(cb, outer);
    nk_stroke_rect(cb, nk_rect(70.5f, 50.25f, 280.25f, 200.5f), 8, 1.5f,
                   nk_rgb(90, 190, 130));
    nk_push_scissor(cb, full);
    /* Restored full canvas: reference copy at integer offset for comparison. */
    for (int i = 0; i < 6; i++) {
        nk_stroke_line(cb, 400.0f + (float)i * 60.0f, 260.0f,
                       520.0f + (float)i * 60.0f, 20.0f, 3.0f,
                       nk_rgb(230, 170, 70));
    }
    /* Deep nesting: 4 levels, each inset by a fractional amount. */
    float ix = 600.25f, iy = 40.5f, iw = 340.5f, ih = 220.75f;
    for (int lvl = 0; lvl < 4; lvl++) {
        nk_push_scissor(cb, nk_rect(ix, iy, iw, ih));
        nk_fill_rect(cb, nk_rect(560.0f, 20.0f, 420.0f, 260.0f), 0,
                     nk_rgb((nk_byte)(60 + lvl * 30), (nk_byte)(140 + lvl * 20),
                            (nk_byte)(120 + lvl * 25)));
        ix += 12.25f; iy += 14.5f; iw -= 24.75f; ih -= 28.25f;
    }
    nk_push_scissor(cb, full);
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

/* REG-01: точное площадное покрытие — слабые места прежней рампы:
 * дробная геометрия со скруглением, тонкие кольца (0.5/1/2), малые
 * радиусы, дробные круги. */
static void scene_coverage(RawEnv *env) {
    struct nk_command_buffer *cb = &env->carrier.buffer;
    /* Дробные fill-боксы: радиусы 0.5/2/10/32 на .25/.5-смещениях. */
    const float fradii[] = {0.5f, 2.0f, 10.0f, 32.0f};
    for (int i = 0; i < 4; i++) {
        nk_fill_rect(cb, nk_rect(20.25f + 115.0f * i, 20.5f, 100.5f, 79.75f),
                     fradii[i], nk_rgb(70, 140, 220));
    }
    /* Тонкие кольца боксов на дробных границах: ширины 0.5/1/2,
     * радиусы 10 и 32. */
    const float widths[] = {0.5f, 1.0f, 2.0f};
    for (int i = 0; i < 3; i++) {
        nk_stroke_rect(cb, nk_rect(20.5f + 115.0f * i, 130.25f, 100.5f, 79.75f),
                       10.0f, widths[i], nk_rgb(240, 200, 70));
        nk_stroke_rect(cb, nk_rect(20.5f + 115.0f * i, 230.5f, 100.5f, 79.75f),
                       32.0f, widths[i], nk_rgb(60, 190, 130));
    }
    /* Малые дробные круги: r 0.5/1/1.5. */
    nk_fill_circle(cb, nk_rect(20.5f, 350.5f, 1.0f, 1.0f), nk_rgb(220, 90, 120));
    nk_fill_circle(cb, nk_rect(30.25f, 350.25f, 2.0f, 2.0f), nk_rgb(220, 90, 120));
    nk_fill_circle(cb, nk_rect(40.5f, 350.5f, 3.0f, 3.0f), nk_rgb(220, 90, 120));
    /* Тонкие кольца кругов: r 10 и 32, ширины 0.5/1/2, дробные границы. */
    for (int i = 0; i < 3; i++) {
        nk_stroke_circle(cb, nk_rect(70.5f + 115.0f * i, 330.5f, 20.0f, 20.0f),
                         widths[i], nk_rgb(240, 200, 70));
        nk_stroke_circle(cb, nk_rect(70.5f + 115.0f * i, 380.5f, 64.0f, 64.0f),
                         widths[i], nk_rgb(60, 190, 130));
    }
    /* Целый r21.5 против дробного r21.5 на .5-границе. */
    nk_fill_circle(cb, nk_rect(20, 480, 43, 43), nk_rgb(70, 140, 220));
    nk_fill_circle(cb, nk_rect(100.5f, 480.5f, 43.0f, 43.0f), nk_rgb(70, 140, 220));
}

bool vqlab_scene_raw(const char *scene, void *sdl_window, const VqlabArgs *args,
                     int width, int height, int cap_w, int cap_h) {
    RawEnv env;
    if (!raw_setup(&env, sdl_window, args, width, height, cap_w, cap_h)) return false;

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
    else if (strcmp(scene, "raw_coverage") == 0) scene_coverage(&env);
    else if (strcmp(scene, "raw_curves") == 0) scene_curves(&env);
    else if (strcmp(scene, "raw_thin_lines") == 0) scene_thin_lines(&env);
    else if (strcmp(scene, "raw_fractional_grid") == 0) scene_fractional_grid(&env);
    else if (strcmp(scene, "raw_nested_clip") == 0) scene_nested_clip(&env);
    else if (strcmp(scene, "raw_text") == 0) scene_text_raw(&env);
    else if (strcmp(scene, "raw_metrics") == 0) scene_metrics_dump(&env, args->out);
    else {
        fprintf(stderr, "unknown raw scene: %s\n", scene);
        nk_scope_close(env.ctx);
        return false;
    }
    raw_frame_end(&env);

    bool ok;
    if (strcmp(scene, "raw_metrics") == 0) {
        ok = true; /* CSV written by the scene itself */
    } else {
        ok = vqlab_capture_gl_backbuffer(args->out, env.cap_w, env.cap_h);
        SDL_GL_SwapWindow(sdl_window);
    }
    nk_scope_unlink(env.ctx, &env.carrier);
    nk_sdl3_shutdown(env.nksdl);
    nk_sdl3_share_group_destroy(env.group);
    return ok;
}
