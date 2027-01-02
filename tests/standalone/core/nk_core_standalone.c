/* Standalone Nuklear core test (P0 section 4.1).
 * Compiles nuklear.h with its own NK_* configuration and no FormaGUI
 * headers or include paths. Covers: context lifecycle, custom allocator,
 * window/layout/widget pipeline, command buffer enumeration, nk_convert
 * to vertex/index buffers, font baking from a TTF, text metrics, cleanup.
 * Build: no include path to FormaGUI sources beyond src/includes/nuklear. */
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
#include <nuklear.h>

#define CK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin:
 * реестр окон по имени уходит, механизм nk_scope_* остаётся (до K4/K5).
 * Носитель навсегда привязан к арене контекста первого открытия
 * (nk_scope_open -> nk_command_buffer_init(&win->buffer, &ctx->memory)),
 * поэтому на teardown теста он снимается со списка и обнуляется. */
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

/* nk_scope_open dereferences ctx->style font unguarded (panel metrics),
 * so every framed test needs a real font. NK_INCLUDE_DEFAULT_FONT embeds
 * one; the atlas must outlive the context (glyph data lives there). */
static void bake_builtin_font(struct nk_context *ctx,
                              struct nk_font_atlas *atlas) {
    nk_font_atlas_init_default(atlas);
    nk_font_atlas_begin(atlas);
    struct nk_font *font = nk_font_atlas_add_default(atlas, 13.0f, NULL);
    CK(font != NULL);
    int w = 0, h = 0;
    const void *img = nk_font_atlas_bake(atlas, &w, &h, NK_FONT_ATLAS_ALPHA8);
    CK(img != NULL && w > 0 && h > 0);
    struct nk_draw_null_texture tex_null;
    memset(&tex_null, 0, sizeof(tex_null));
    nk_font_atlas_end(atlas, nk_handle_ptr(NULL), &tex_null);
    nk_style_set_font(ctx, &font->handle);
}

static int g_allocs = 0, g_frees = 0;

static void *count_alloc(nk_handle ud, void *old, nk_size size) {
    (void)ud;
    CK(old == NULL);
    g_allocs++;
    return malloc((size_t)size);
}
static void count_free(nk_handle ud, void *ptr) {
    (void)ud;
    if (ptr) g_frees++;
    free(ptr);
}

struct vtx { float pos[2]; float uv[2]; nk_byte col[4]; };

static const struct nk_draw_vertex_layout_element vertex_layout[] = {
    {NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct vtx, pos)},
    {NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct vtx, uv)},
    {NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct vtx, col)},
    {NK_VERTEX_LAYOUT_END}
};

static void test_context_lifecycle(void) {
    struct nk_context ctx;
    CK(nk_init_default(&ctx, NULL) != 0);
    nk_input_begin(&ctx);
    nk_input_end(&ctx);
    nk_clear(&ctx);
    nk_free(&ctx);

    struct nk_allocator alloc = {
        .userdata = nk_handle_ptr(NULL),
        .alloc = count_alloc, .free = count_free};
    struct nk_context ctx2;
    CK(nk_init(&ctx2, &alloc, NULL) != 0);
    nk_clear(&ctx2);
    nk_free(&ctx2);
    CK(g_allocs > 0 && g_frees == g_allocs);
    printf("ok context lifecycle (alloc=%d free=%d)\n", g_allocs, g_frees);
}

static void test_widgets_and_commands(void) {
    static struct nk_font_atlas atlas;
    struct nk_context ctx;
    CK(nk_init_default(&ctx, NULL) != 0);
    bake_builtin_font(&ctx, &atlas);

    nk_input_begin(&ctx);
    nk_input_motion(&ctx, 50, 50);
    nk_input_end(&ctx);

    frame_begin(&ctx, nk_rect(0, 0, 400, 300), 0);
    nk_layout_row_static(&ctx, 24, 80, 3);
    if (nk_button_label(&ctx, "one")) {}
    nk_label(&ctx, "two", NK_TEXT_LEFT);
    nk_checkbox_label(&ctx, "three", &(nk_bool){0});
    nk_slider_float(&ctx, 0.0f, &(float){0.25f}, 1.0f, 0.01f);
    struct nk_rect bounds = nk_widget_bounds(&ctx);
    CK(bounds.w > 0.0f);
    nk_layout_row_dynamic(&ctx, 24, 1);
    static char buf[64] = "edit";
    nk_edit_string(&ctx, NK_EDIT_SIMPLE, buf, &(int){(int)strlen(buf)},
                   sizeof(buf), nk_filter_default);
    nk_progress(&ctx, &(nk_size){0}, 100, NK_MODIFIABLE);
    frame_end(&ctx);

    /* Command buffer must contain non-empty draw commands. */
    const struct nk_command *cmd = NULL;
    int cmds = 0, fills = 0, texts = 0;
    nk_foreach(cmd, &ctx) {
        cmds++;
        if (cmd->type == NK_COMMAND_RECT_FILLED) fills++;
        if (cmd->type == NK_COMMAND_TEXT) texts++;
    }
    CK(cmds > 0 && fills > 0 && texts > 0);
    nk_clear(&ctx);
    nk_scope_unlink(&ctx, &carrier);
    nk_zero(&carrier, sizeof(carrier));
    nk_font_atlas_cleanup(&atlas);
    nk_free(&ctx);
    printf("ok widgets + commands (%d cmds, %d fills, %d texts)\n",
           cmds, fills, texts);
}

static void test_convert(void) {
    static struct nk_font_atlas atlas;
    struct nk_context ctx;
    CK(nk_init_default(&ctx, NULL) != 0);
    bake_builtin_font(&ctx, &atlas);
    frame_begin(&ctx, nk_rect(0, 0, 320, 240), 0);
    nk_layout_row_static(&ctx, 20, 60, 4);
    for (int i = 0; i < 8; i++) nk_button_label(&ctx, "b");
    frame_end(&ctx);

    struct nk_buffer cmds, verts, idx;
    nk_buffer_init_default(&cmds);
    nk_buffer_init_default(&verts);
    nk_buffer_init_default(&idx);

    struct nk_convert_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.global_alpha = 1.0f;
    cfg.line_AA = NK_ANTI_ALIASING_ON;
    cfg.shape_AA = NK_ANTI_ALIASING_ON;
    cfg.circle_segment_count = 22;
    cfg.arc_segment_count = 22;
    cfg.curve_segment_count = 22;
    cfg.tex_null.uv = nk_vec2(0, 0);
    cfg.vertex_layout = vertex_layout;
    cfg.vertex_size = sizeof(struct vtx);
    cfg.vertex_alignment = NK_ALIGNOF(struct vtx);
    cfg.pixel_round = 0.0f;

    nk_flags status = nk_convert(&ctx, &cmds, &verts, &idx, &cfg);
    CK(status == NK_CONVERT_SUCCESS);
    CK(nk_buffer_total(&cmds) > 0);
    CK(nk_buffer_total(&verts) >= sizeof(struct vtx));
    CK(nk_buffer_total(&idx) > 0);

    const struct nk_draw_command *dcmd = NULL;
    unsigned total_elems = 0;
    int batches = 0;
    nk_draw_foreach(dcmd, &ctx, &cmds) {
        total_elems += dcmd->elem_count;
        batches++;
    }
    CK(batches > 0 && total_elems > 0);
    CK(sizeof(nk_draw_index) == 4); /* NK_UINT_DRAW_INDEX contract */

    nk_buffer_free(&cmds);
    nk_buffer_free(&verts);
    nk_buffer_free(&idx);
    nk_scope_unlink(&ctx, &carrier);
    nk_zero(&carrier, sizeof(carrier));
    nk_font_atlas_cleanup(&atlas);
    nk_free(&ctx);
    printf("ok nk_convert (%d batches, %u elements)\n", batches, total_elems);
}

static void test_font_baking(const char *font_path) {
    struct nk_context ctx;
    CK(nk_init_default(&ctx, NULL) != 0);

    struct nk_font_atlas atlas;
    nk_font_atlas_init_default(&atlas);
    nk_font_atlas_begin(&atlas);
    struct nk_font *font =
        nk_font_atlas_add_from_file(&atlas, font_path, 13.0f, NULL);
    if (!font) {
        fprintf(stderr, "FAIL font add from %s\n", font_path);
        exit(1);
    }
    int w = 0, h = 0;
    const void *img = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_ALPHA8);
    CK(img != NULL && w > 0 && h > 0);
    struct nk_draw_null_texture tex_null;
    memset(&tex_null, 0, sizeof(tex_null));
    nk_font_atlas_end(&atlas, nk_handle_ptr(NULL), &tex_null);
    nk_style_set_font(&ctx, &font->handle);

    /* Text metrics through the baked user font. */
    const char *s = "Hello";
    float adv = ctx.style.font->width(ctx.style.font->userdata,
                                      ctx.style.font->height, s, 5);
    CK(adv > 0.0f);
    struct nk_user_font_glyph glyph;
    ctx.style.font->query(ctx.style.font->userdata, ctx.style.font->height,
                          &glyph, (nk_rune)'A', 0);
    CK(glyph.xadvance > 0.0f);

    nk_font_atlas_cleanup(&atlas);
    nk_clear(&ctx);
    nk_free(&ctx);
    printf("ok font baking (%dx%d atlas, advance %.2f)\n", w, h, adv);
}

int main(int argc, char **argv) {
    const char *font_path = argc > 1 ? argv[1] : "fonts/cascadia.ttf";

    test_context_lifecycle();
    test_widgets_and_commands();
    test_convert();
    test_font_baking(font_path);

    printf("PASS nk_core_standalone\n");
    return 0;
}
