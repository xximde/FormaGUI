/* Standalone Nuklear SDL3/GL3 backend integration contract test
 * (P0 section 4.3). Exercises the backend extension mechanism (hooks):
 * NULL hooks = pure Nuklear behavior; hook callbacks fire with the right
 * order and userdata; hooks may touch GL state without corrupting
 * subsequent rendering; hooks do not survive shutdown/re-init (nothing
 * FormaGUI-specific is mandatory or persistent inside the backend).
 * This TU compiles only once the backend exposes nk_sdl3_set_hooks
 * (the CMake target is gated on that symbol). */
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

#define CONTRACT_LOG_CAP 64

typedef struct {
    void *userdata_seen;
    int intercept_calls;
    int regular_begin_calls;
    int frame_end_calls;
    int frame_end_idle_gap_seen; /* §0.4: idle_gap=true хотя бы в одном вызове */
    int destroy_begin_calls;
    /* order log: 'r' regular_draw_begin, 'c' command_intercept,
     * 'f' frame_end, 'd' device_destroy_begin */
    char log[CONTRACT_LOG_CAP];
    int log_n;
    int poison_gl;
} ContractState;

static ContractState g_state;

/* command_intercept fires for every draw command with elem_count > 0;
 * returning false lets the backend render it normally. */
static bool cb_intercept(void *ud, const struct nk_draw_command *cmd,
                         float scale_x, float scale_y,
                         int framebuffer_w, int framebuffer_h,
                         int frame_x, int frame_y,
                         bool srgb_backbuffer) {
    ContractState *st = (ContractState *)ud;
    (void)cmd; (void)scale_x; (void)scale_y;
    (void)framebuffer_w; (void)framebuffer_h; (void)srgb_backbuffer;
    (void)frame_x; (void)frame_y;
    st->intercept_calls++;
    st->userdata_seen = ud;
    if (st->log_n < CONTRACT_LOG_CAP) st->log[st->log_n++] = 'c';
    if (st->poison_gl) {
        /* Hooks own their GL state; they must be free to change it here
         * without corrupting the backend's subsequent rendering. */
        glBlendFunc(GL_ZERO, GL_ONE);
        glDisable(GL_SCISSOR_TEST);
    }
    return false;
}

static void cb_regular_begin(void *ud) {
    ContractState *st = (ContractState *)ud;
    st->regular_begin_calls++;
    st->userdata_seen = ud;
    if (st->log_n < CONTRACT_LOG_CAP) st->log[st->log_n++] = 'r';
}

static void cb_frame_end(void *ud, bool idle_gap) {
    ContractState *st = (ContractState *)ud;
    st->frame_end_calls++;
    if (idle_gap) st->frame_end_idle_gap_seen++;
    st->userdata_seen = ud;
    if (st->log_n < CONTRACT_LOG_CAP) st->log[st->log_n++] = 'f';
}

static void cb_destroy_begin(void *ud) {
    ContractState *st = (ContractState *)ud;
    st->destroy_begin_calls++;
    st->userdata_seen = ud;
    if (st->log_n < CONTRACT_LOG_CAP) st->log[st->log_n++] = 'd';
}

static SDL_Window *make_window(SDL_GLContext *out_ctx) {
    SDL_Window *win = SDL_CreateWindow("standalone-contract", 320, 240,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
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

static int bake_font(struct nk_sdl3_device *dev, struct nk_context *ctx, const char *font_path) {
    struct nk_font_atlas *atlas = NULL;
    if (!nk_sdl3_font_stash_begin(dev, &atlas)) return 0;
    struct nk_font_config cfg = nk_font_config(13.0f);
    struct nk_font *font =
        nk_font_atlas_add_from_file(atlas, font_path, 13.0f, &cfg);
    if (!font) return 0;
    if (!nk_sdl3_font_stash_end(dev)) return 0;
    nk_style_set_font(ctx, &font->handle);
    return 1;
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin:
 * реестр окон по имени уходит, механизм nk_scope_* остаётся (до K4/K5).
 * Носитель навсегда привязан к арене контекста первого открытия
 * (nk_scope_open -> nk_command_buffer_init(&win->buffer, &ctx->memory)),
 * поэтому перед каждым nk_sdl3_shutdown он снимается со списка, а перед
 * re-init (T6) ещё и обнуляется — контекст будет другой. */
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

static void build_frame(struct nk_context *ctx) {
    frame_begin(ctx, nk_rect(0, 0, 300, 220), 0);
    nk_layout_row_static(ctx, 22, 80, 2);
    nk_button_label(ctx, "Btn");
    nk_label(ctx, "contract", NK_TEXT_LEFT);
    nk_slider_float(ctx, 0.0f, &(float){0.5f}, 1.0f, 0.1f);
    frame_end(ctx);
}

static int count_stream_commands(struct nk_context *ctx) {
    int n = 0;
    const struct nk_command *cmd = NULL;
    nk_foreach(cmd, ctx) n++;
    return n;
}

/* Log tail: byte-identical call order of the production render loop —
 * per-draw (c r), one trailing r closing the frame, then frame_end. */
static int log_ends_with(const char *suffix, int n) {
    if (g_state.log_n < n) return 0;
    return memcmp(g_state.log + g_state.log_n - n, suffix, (size_t)n) == 0;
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

    SDL_GLContext gl_ctx = NULL;
    SDL_Window *win = make_window(&gl_ctx);
    struct nk_sdl3_share_group *group = nk_sdl3_share_group_create();
    CK(group != NULL);
    struct nk_sdl3_device *dev = nk_sdl3_init(win, group, false);
    CK(dev != NULL);
    struct nk_context *ctx = nk_sdl3_context(dev);
    CK(ctx != NULL);
    if (!bake_font(dev, ctx, font_path)) {
        fprintf(stderr, "font bake failed\n");
        return 1;
    }

    /* T1: default (NULL hooks) — pure Nuklear behavior, no callbacks. */
    build_frame(ctx);
    int stream_cmds = count_stream_commands(ctx);
    CK(stream_cmds > 0);
    CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    SDL_GL_SwapWindow(win);
    CK(glGetError() == GL_NO_ERROR);
    CK(g_state.intercept_calls == 0 && g_state.frame_end_calls == 0);
    printf("ok T1 no-hooks render (%d stream commands)\n", stream_cmds);

    /* T2/T3: hooks fire per frame with userdata and correct order.
     * Every regular draw command passes through command_intercept (returns
     * false here), so each yields a (c r) pair; analytic batch flushes
     * (RD-13) and the loop-end close each fire a bare 'r' — the hook also
     * precedes those draws so poison-cleanup (T4) covers the whole pipeline.
     * Invariant: regular_begin_calls == intercept_calls + (bare 'r' count).
     * The stream-command count is a pre-convert count and does NOT map 1:1
     * onto draw commands — only sanity (positive) is asserted for it. */
    memset(&g_state, 0, sizeof(g_state));
    struct nk_sdl3_hooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.userdata = &g_state;
    hooks.command_intercept = cb_intercept;
    hooks.regular_draw_begin = cb_regular_begin;
    hooks.frame_end = cb_frame_end;
    hooks.device_destroy_begin = cb_destroy_begin;
    nk_sdl3_set_hooks(dev, &hooks);

    build_frame(ctx);
    CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    SDL_GL_SwapWindow(win);
    CK(glGetError() == GL_NO_ERROR);
    CK(g_state.intercept_calls > 0);
    {
        int bare_rs = 0;
        for (int i = 0; i < g_state.log_n; i++)
            if (g_state.log[i] == 'r' && (i == 0 || g_state.log[i - 1] != 'c'))
                bare_rs++;
        CK(bare_rs >= 1); /* loop-end 'r' closes the frame */
        CK(g_state.regular_begin_calls == g_state.intercept_calls + bare_rs);
        CK(g_state.frame_end_calls == 1);
        /* §0.4: frame_target_begin (the settle clock anchor) is not driven
         * here, and a back-to-back frame must not report an idle gap. */
        CK(g_state.frame_end_idle_gap_seen == 0);
        CK(g_state.userdata_seen == &g_state);
        CK(g_state.log[0] == 'c');
        CK(log_ends_with("rrf", 3));
    }
    printf("ok T2/T3 hooks order+userdata (%d intercepts)\n",
           g_state.intercept_calls);

    /* T4: hooks may change GL state mid-stream; the backend restores its
     * own state at frame end (scissor back to pre-frame disabled, viewport
     * intact, no GL error leaks). */
    memset(&g_state, 0, sizeof(g_state));
    hooks.userdata = &g_state;
    g_state.poison_gl = 1;
    nk_sdl3_set_hooks(dev, &hooks);
    for (int i = 0; i < 3; i++) {
        nk_input_begin(ctx);
        nk_input_end(ctx);
        build_frame(ctx);
        CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
        SDL_GL_SwapWindow(win);
        CK(glGetError() == GL_NO_ERROR);
    }
    int vp[4];
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    glGetIntegerv(GL_VIEWPORT, vp);
    CK(vp[2] == pw && vp[3] == ph);
    CK(!glIsEnabled(GL_SCISSOR_TEST));
    printf("ok T4 GL-state poison tolerated (%d frames)\n", 3);

    /* T5: detach hooks mid-life; nothing fires afterwards. */
    nk_sdl3_set_hooks(dev, NULL);
    memset(&g_state, 0, sizeof(g_state));
    build_frame(ctx);
    CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    SDL_GL_SwapWindow(win);
    CK(g_state.intercept_calls == 0 && g_state.frame_end_calls == 0);
    printf("ok T5 detach\n");

    /* T6: shutdown fires device_destroy_begin once for installed hooks;
     * re-init does not resurrect them. */
    memset(&g_state, 0, sizeof(g_state));
    hooks.userdata = &g_state;
    nk_sdl3_set_hooks(dev, &hooks);
    nk_scope_unlink(ctx, &carrier);
    nk_zero(&carrier, sizeof(carrier));
    nk_sdl3_shutdown(dev);
    CK(g_state.destroy_begin_calls == 1);
    CK(g_state.userdata_seen == &g_state);

    dev = nk_sdl3_init(win, group, false);
    CK(dev != NULL);
    ctx = nk_sdl3_context(dev);
    CK(ctx != NULL);
    if (!bake_font(dev, ctx, font_path)) {
        fprintf(stderr, "font bake failed after re-init\n");
        return 1;
    }
    memset(&g_state, 0, sizeof(g_state));
    build_frame(ctx);
    CK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    SDL_GL_SwapWindow(win);
    CK(g_state.intercept_calls == 0 && g_state.regular_begin_calls == 0);
    CK(g_state.frame_end_calls == 0 && g_state.destroy_begin_calls == 0);
    printf("ok T6 re-init clears hooks\n");

    nk_scope_unlink(ctx, &carrier);
    nk_sdl3_shutdown(dev);
    nk_sdl3_share_group_destroy(group);
    SDL_GL_DestroyContext(gl_ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("PASS nk_contract_standalone\n");
    return 0;
}
