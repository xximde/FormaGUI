/* Draw-list allocation-failure regressions (defects D8 and D9).
 *
 * D8 (CRITICAL): nk_draw_list_command_last() derived a command pointer from the
 *      command buffer even when cmd_count == 0. That state is reached when the
 *      very first nk_draw_list_push_command() cannot allocate. Every caller that
 *      then writes through the returned pointer - nk_draw_list_alloc_elements()
 *      being the one that always runs - touches memory outside the command
 *      buffer. Here the command buffer block sits flush against a PAGE_NOACCESS
 *      guard page, so the pre-fix write becomes a caught access violation.
 * D9 (MEDIUM): nk_draw_index defaults to nk_ushort. The 65535-vertex ceiling was
 *      only enforced by NK_ASSERT, so a Release build (-DNDEBUG) kept allocating
 *      vertices and emitted silently truncated indices, corrupting the geometry
 *      of every primitive past the limit.
 * D12 (MEDIUM): both anti-aliased polygon paths reserved their vertices and
 *      their indices first (that already moved vertex_count, element_count and
 *      cmd->elem_count) and only then asked for the temporary normals. When that
 *      second allocation was refused they returned immediately, so the reserved
 *      index block kept whatever the reused index buffer held there. A backend
 *      then indexes last frame's - possibly out of range - vertices.
 */
#include "nk_oom_common.h"
#include <math.h>

static struct oom_owner *OWN_CMDS;
static struct oom_owner *OWN_VTX;
static struct oom_owner *OWN_IDX;
static struct oom_owner *OWN_CTX;

static float
oom_font_width(nk_handle handle, float height, const char *text, int len)
{
    (void)handle;
    return (float)len * height * 0.5f;
}
static void
oom_font_query(nk_handle handle, float height, struct nk_user_font_glyph *glyph,
    nk_rune codepoint, nk_rune next)
{
    (void)handle; (void)codepoint; (void)next;
    glyph->width = height * 0.5f;
    glyph->height = height;
    glyph->xadvance = height * 0.5f;
    glyph->offset = nk_vec2(0, 0);
    glyph->uv[0] = nk_vec2(0, 0);
    glyph->uv[1] = nk_vec2(0.01f, 0.01f);
}
static struct nk_user_font oom_font;

struct dl_vertex { struct nk_vec2 pos; unsigned char col[4]; };

static const struct nk_draw_vertex_layout_element dl_layout[] = {
    {NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct dl_vertex, pos)},
    {NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct dl_vertex, col)},
    {NK_VERTEX_LAYOUT_END}
};

static struct nk_convert_config
dl_config(void)
{
    struct nk_convert_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.global_alpha = 1.0f;
    cfg.line_AA = NK_ANTI_ALIASING_ON;
    cfg.shape_AA = NK_ANTI_ALIASING_ON;
    cfg.circle_segment_count = 22;
    cfg.curve_segment_count = 22;
    cfg.arc_segment_count = 22;
    cfg.tex_null.texture = nk_handle_id(0);
    cfg.tex_null.uv = nk_vec2(0.5f, 0.5f);
    cfg.vertex_layout = dl_layout;
    cfg.vertex_size = sizeof(struct dl_vertex);
    cfg.vertex_alignment = NK_ALIGNOF(struct dl_vertex);
    return cfg;
}

/* One draw list over three harness-owned dynamic buffers. The initial sizes are
 * arguments so a case can force growth - and therefore a failure - at will. */
static void
dl_open(struct nk_draw_list *list, struct nk_buffer *cmds, struct nk_buffer *vtx,
    struct nk_buffer *idx, nk_size cmd0, nk_size vtx0, nk_size idx0, int block_growth)
{
    struct nk_convert_config cfg = dl_config();
    struct nk_allocator ac = oom_allocator(OWN_CMDS);
    struct nk_allocator av = oom_allocator(OWN_VTX);
    struct nk_allocator ai = oom_allocator(OWN_IDX);

    if (block_growth) oom_arm_realloc(OWN_CMDS, 1);
    nk_draw_list_init(list);
    nk_buffer_init(cmds, &ac, cmd0);
    nk_buffer_init(vtx, &av, vtx0);
    nk_buffer_init(idx, &ai, idx0);
    OOM_CHECK(cmds->memory.ptr && vtx->memory.ptr && idx->memory.ptr,
        "dl_open(): the three draw-list buffers are backed by memory");
    nk_draw_list_setup(list, &cfg, cmds, vtx, idx, cfg.line_AA, cfg.shape_AA);
}

static void
dl_close(struct nk_buffer *cmds, struct nk_buffer *vtx, struct nk_buffer *idx)
{
    nk_buffer_free(cmds);
    nk_buffer_free(vtx);
    nk_buffer_free(idx);
}

/* Emit geometry through as many alloc_elements/alloc_vertices callers as possible. */
static void
dl_draw(struct nk_draw_list *list)
{
    struct nk_color c = nk_rgba(200, 120, 40, 255);
    nk_draw_list_add_clip(list, nk_rect(0, 0, 120, 120));
    nk_draw_list_fill_rect_multi_color(list, nk_rect(4, 4, 40, 20), c, c, c, c);
    nk_draw_list_stroke_line(list, nk_vec2(1, 1), nk_vec2(50, 60), c, 2.0f);
    nk_draw_list_fill_circle(list, nk_vec2(60, 60), 20, c, 12);
    nk_draw_list_path_line_to(list, nk_vec2(10, 10));
    nk_draw_list_path_line_to(list, nk_vec2(40, 15));
    nk_draw_list_path_line_to(list, nk_vec2(25, 45));
    nk_draw_list_path_stroke(list, c, NK_STROKE_OPEN, 1.5f);
    nk_draw_list_path_line_to(list, nk_vec2(5, 5));
    nk_draw_list_path_line_to(list, nk_vec2(30, 8));
    nk_draw_list_path_fill(list, c);
}

/* --- D8: the first command allocation fails ------------------------------ */
static void
scn_empty(void)
{
    struct nk_draw_list list;
    struct nk_buffer cmds, vtx, idx;
    const nk_draw_index *ids;
    char m[192];

    /* 16 bytes is below one nk_draw_command and growth is refused, so
     * nk_draw_list_push_command() fails on its very first call. */
    dl_open(&list, &cmds, &vtx, &idx, 16, 512, 512, 1);
    snprintf(m, sizeof(m), "D8 setup: the command buffer keeps its 16 bytes (size=%lu)",
        (unsigned long)cmds.memory.size);
    OOM_CHECK(cmds.memory.size == 16 && list.cmd_count == 0, m);

    nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
    OOM_CHECK(list.cmd_count == 0,
        "D8: add_clip() with an unpublishable command leaves cmd_count at 0");
    OOM_CHECK(nk__draw_list_begin(&list, &cmds) == 0,
        "D8: nk__draw_list_begin() publishes no command for an empty draw list");

    /* Each of these reaches nk_draw_list_alloc_elements(), which used to take the
     * (nonexistent) last command pointer and write elem_count through it. */
    nk_draw_list_fill_rect_multi_color(&list, nk_rect(1, 1, 10, 10),
        nk_rgba(255, 0, 0, 255), nk_rgba(0, 255, 0, 255),
        nk_rgba(0, 0, 255, 255), nk_rgba(255, 255, 0, 255));
    nk_draw_list_stroke_line(&list, nk_vec2(0, 0), nk_vec2(20, 20),
        nk_rgba(10, 20, 30, 200), 2.0f);
    nk_draw_list_fill_circle(&list, nk_vec2(30, 30), 12,
        nk_rgba(1, 2, 3, 250), 10);
    nk_draw_list_path_line_to(&list, nk_vec2(2, 2));
    nk_draw_list_path_line_to(&list, nk_vec2(20, 4));
    nk_draw_list_path_stroke(&list, nk_rgba(4, 4, 4, 255), NK_STROKE_OPEN, 1.0f);
    nk_draw_list_path_line_to(&list, nk_vec2(3, 3));
    nk_draw_list_path_line_to(&list, nk_vec2(9, 9));
    nk_draw_list_path_fill(&list, nk_rgba(5, 5, 5, 255));

    snprintf(m, sizeof(m), "D8: no element accounting without a command (element_count=%u)",
        list.element_count);
    OOM_CHECK(list.element_count == 0, m);
    snprintf(m, sizeof(m), "D8: cmd_count stays 0 after every refused primitive (cmd_count=%u)",
        list.cmd_count);
    OOM_CHECK(list.cmd_count == 0, m);
    snprintf(m, sizeof(m), "D8: no index space is reserved for primitives that cannot be "
        "emitted (elements allocated=%lu)", (unsigned long)idx.allocated);
    OOM_CHECK(idx.allocated == 0, m);
    ids = (const nk_draw_index*)idx.memory.ptr;
    OOM_CHECK(ids[0] == 0 && ids[1] == 0,
        "D8: the index buffer still holds no written indices");
    /* Reaching this line is the memory-safety evidence: the command block ends at
     * a guard page, so the pointer the unfixed code derived from it would have
     * been written through and the harness would have exited with 86. */
    OOM_CHECK(oom_double_frees == 0 && oom_foreign_frees == 0,
        "D8: the refusal path releases nothing it does not own");

    dl_close(&cmds, &vtx, &idx);
    OOM_CHECK(oom_live_total() == 0, "D8: the refused draw list releases every buffer");
}

/* --- D8 on the real nk_convert() path ------------------------------------ */
static void
scn_convert(int inject)
{
    struct nk_context ctx;
    struct nk_allocator a = oom_allocator(OWN_CTX);
    struct nk_buffer cmds, vtx, idx;
    struct nk_convert_config cfg = dl_config();
    struct nk_allocator ac = oom_allocator(OWN_CMDS);
    struct nk_allocator av = oom_allocator(OWN_VTX);
    struct nk_allocator ai = oom_allocator(OWN_IDX);
    nk_flags res;
    char m[192];
    int frame;
    struct nk_window carrier;   /* K1/WP3: носитель кадра (нули = calloc-эквивалент) */

    memset(&carrier, 0, sizeof(carrier));

    oom_font.userdata = nk_handle_ptr(0);
    oom_font.height = 13.0f;
    oom_font.width = oom_font_width;
    oom_font.query = oom_font_query;

    if (!nk_init(&ctx, &a, &oom_font)) {
        OOM_CHECK(0, "convert: nk_init() must succeed without injection");
        return;
    }
    nk_buffer_init(&cmds, &ac, inject ? 16 : 4096);
    nk_buffer_init(&vtx, &av, 4096);
    nk_buffer_init(&idx, &ai, 4096);
    if (inject) oom_arm_realloc(OWN_CMDS, 1);

    for (frame = 0; frame < 2; frame++) {
        struct nk_command_buffer *canvas;
        nk_buffer_clear(&cmds);
        nk_buffer_clear(&vtx);
        nk_buffer_clear(&idx);
        /* one frame exactly as a backend drives it: scope open, widgets, canvas
         * primitives, close, then convert and only then nk_clear() */
        nk_clear(&ctx);
        nk_scope_publish(&ctx, &carrier);
        nk_scope_set_active(&ctx, &carrier);
        /* K1/WP3: the frame carrier is caller memory, not a registry window; the
         * call must not be wrapped in NK_ASSERT (it vanishes under NDEBUG). Title
         * is gone with the registry - the border keeps the panel clip as before. */
        OOM_CHECK(nk_scope_open(&ctx, &carrier, nk_rect(10, 10, 220, 220),
            NK_WINDOW_BORDER), "convert: the frame carrier opens");
        nk_layout_row_dynamic(&ctx, 22, 1);
        nk_button_label(&ctx, "press");
        canvas = &carrier.buffer;
        nk_fill_rect(canvas, nk_rect(5, 5, 60, 30), 4, nk_rgb(20, 200, 90));
        nk_stroke_line(canvas, 2, 2, 90, 70, 2.0f, nk_rgb(90, 90, 200));
        nk_fill_circle(canvas, nk_rect(90, 90, 60, 60), nk_rgb(200, 60, 60));
        nk_scope_close(&ctx);
        res = nk_convert(&ctx, &cmds, &vtx, &idx, &cfg);
        if (inject) {
            snprintf(m, sizeof(m),
                "D8/convert: a command buffer that cannot grow is reported instead of being "
                "walked past (res=0x%x cmd_count=%u element_count=%u)",
                (unsigned)res, ctx.draw_list.cmd_count, ctx.draw_list.element_count);
            OOM_CHECK(res & NK_CONVERT_COMMAND_BUFFER_FULL, m);
            OOM_CHECK(ctx.draw_list.cmd_count == 0 && ctx.draw_list.element_count == 0,
                "D8/convert: nothing is accounted for in a draw list without commands");
            OOM_CHECK(nk__draw_list_begin(&ctx.draw_list, &cmds) == 0,
                "D8/convert: the iterator refuses an empty draw list");
            OOM_CHECK(idx.allocated == 0,
                "D8/convert: the index buffer stays untouched when no command exists");
        } else {
            snprintf(m, sizeof(m),
                "convert baseline: geometry converts (res=0x%x cmd_count=%u vtx=%u idx=%u)",
                (unsigned)res, ctx.draw_list.cmd_count, ctx.draw_list.vertex_count,
                ctx.draw_list.element_count);
            OOM_CHECK(res == NK_CONVERT_SUCCESS, m);
            OOM_CHECK(ctx.draw_list.cmd_count > 0 && ctx.draw_list.element_count > 0 &&
                      ctx.draw_list.vertex_count > 0, m);
            OOM_CHECK(nk__draw_list_begin(&ctx.draw_list, &cmds) != 0,
                "convert baseline: the draw command iterator starts");
        }
        nk_clear(&ctx);
    }
    if (inject) oom_arm_realloc(OWN_CMDS, 0);
    nk_buffer_free(&cmds);
    nk_buffer_free(&vtx);
    nk_buffer_free(&idx);
    /* K1/WP3: носитель - память теста: со списка кадра снимается самим тестом. */
    nk_scope_unlink(&ctx, &carrier);
    nk_free(&ctx);
    snprintf(m, sizeof(m), "convert%s: every context and buffer block is released (live=%ld)",
        inject ? "/injected" : "", oom_live_total());
    OOM_CHECK(oom_live_total() == 0, m);
}

/* --- D9: the 16-bit index ceiling ---------------------------------------- */
static void
scn_cap(void)
{
    struct nk_draw_list list;
    struct nk_buffer cmds, vtx, idx;
    const nk_draw_index *ids;
    unsigned int accepted = 0, refused = 0, violations = 0;
    unsigned int last_vc = 0, groups, i, wrap_groups = 0, out_of_range = 0;
    unsigned int max_final = 0;
    char m[256];

    if (sizeof(nk_draw_index) != 2) {
        printf("[OOM][SKIP] nk_draw_index is %u bytes - the 16-bit ceiling does not apply\n",
            (unsigned)sizeof(nk_draw_index));
        OOM_CHECK(1, "D9: the index type is wider than 16 bit, ceiling check skipped");
        return;
    }
    dl_open(&list, &cmds, &vtx, &idx, 4096, 4096, 4096, 0);
    nk_draw_list_add_clip(&list, nk_rect(0, 0, 1000, 1000));

    for (i = 0; i < 17000; i++) {
        unsigned int before = list.vertex_count;
        struct nk_color c = nk_rgba((unsigned char)i, 10, 20, 255);
        nk_draw_list_fill_rect_multi_color(&list, nk_rect(1, 1, 8, 8), c, c, c, c);
        if (list.vertex_count == before) { refused++; continue; }
        accepted++;
        last_vc = list.vertex_count;
        if (list.vertex_count != before + 4u) violations++;
        if (list.element_count != accepted * 6u) violations++;
        if (list.vertex_count > NK_USHORT_MAX) violations++;
    }
    snprintf(m, sizeof(m), "D9: no bookkeeping anomaly around the ceiling (violations=%u)", violations);
    OOM_CHECK(violations == 0, m);
    snprintf(m, sizeof(m), "D9: primitives past the ceiling are refused, not truncated "
        "(accepted=%u refused=%u)", accepted, refused);
    OOM_CHECK(accepted > 0 && refused > 0, m);
    snprintf(m, sizeof(m), "D9: the ceiling binds at the last whole primitive (vertex_count=%u)",
        last_vc);
    OOM_CHECK(last_vc <= NK_USHORT_MAX && last_vc + 4u > NK_USHORT_MAX, m);
    snprintf(m, sizeof(m), "D9: vertex and element counters match the accepted primitives "
        "(vtx=%u idx=%u)", list.vertex_count, list.element_count);
    OOM_CHECK(list.vertex_count == last_vc && list.element_count == accepted * 6u, m);

    /* Witness against truncation: a later primitive must index later vertices.
     * With the pre-fix 16-bit wrap the group maxima drop back to small values. */
    ids = (const nk_draw_index*)idx.memory.ptr;
    groups = list.element_count / 6u;
    for (i = 0; i < groups; i++) {
        unsigned int g, gmax = 0, gmin = 0, prev_max = 0;
        for (g = 0; g < 6; g++) {
            unsigned int v = ids[i * 6u + g];
            if (g == 0 || v > gmax) gmax = v;
            if (g == 0 || v < gmin) gmin = v;
            if (v >= list.vertex_count) out_of_range++;
        }
        if (i) {
            for (g = 0; g < 6; g++) prev_max = NK_MAX(prev_max, ids[(i - 1) * 6u + g]);
            if (gmax < prev_max) wrap_groups++;
        }
        if (i + 1u == groups) max_final = gmax;
    }
    OOM_CHECK(wrap_groups == 0,
        "D9: no index group refers back to an earlier vertex range (no 16-bit wrap)");
    OOM_CHECK(out_of_range == 0,
        "D9: every emitted index addresses an existing vertex");
    snprintf(m, sizeof(m), "D9: the final group ends at the last vertex (max=%u vertex_count=%u)",
        max_final, list.vertex_count);
    OOM_CHECK(max_final == list.vertex_count - 1u, m);
    {
        const struct nk_draw_command *cmd = nk__draw_list_begin(&list, &cmds);
        snprintf(m, sizeof(m), "D9: the one command owns every element (cmd=%p elem_count=%u list=%u)",
            (const void*)cmd, cmd ? cmd->elem_count : 0u, list.element_count);
        OOM_CHECK(cmd != 0 && cmd->elem_count == list.element_count, m);
        OOM_CHECK(list.cmd_count == 1,
            "D9: a constant clip and texture keep the whole run in one draw command");
    }
    dl_close(&cmds, &vtx, &idx);
    OOM_CHECK(oom_live_total() == 0, "D9: the capped draw list releases every buffer");
}

/* --- a growing buffer keeps committed geometry ---------------------------- */
static void
scn_growth(void)
{
    struct nk_draw_list a, b;
    struct nk_buffer ca, va, ia, cb, vb, ib;
    char m[192];

    dl_open(&a, &ca, &va, &ia, 64, 32, 16, 0);
    dl_draw(&a);
    dl_open(&b, &cb, &vb, &ib, 8192, 8192, 8192, 0);
    dl_draw(&b);

    snprintf(m, sizeof(m), "growth: tiny and large buffers agree on the counters "
        "(cmd %u/%u vtx %u/%u idx %u/%u)", a.cmd_count, b.cmd_count,
        a.vertex_count, b.vertex_count, a.element_count, b.element_count);
    OOM_CHECK(a.cmd_count == b.cmd_count && a.vertex_count == b.vertex_count &&
              a.element_count == b.element_count, m);
    snprintf(m, sizeof(m), "growth: the tiny buffers really had to grow (capacities %lu/%lu vs %lu/%lu)",
        (unsigned long)va.memory.size, (unsigned long)ia.memory.size,
        (unsigned long)vb.memory.size, (unsigned long)ib.memory.size);
    OOM_CHECK(va.allocated == vb.allocated && ia.allocated == ib.allocated &&
              va.allocated > 0 && ia.allocated > 0, m);
    OOM_CHECK(memcmp(va.memory.ptr, vb.memory.ptr, va.allocated) == 0,
        "growth: every vertex byte survives the reallocations");
    OOM_CHECK(memcmp(ia.memory.ptr, ib.memory.ptr, ia.allocated) == 0,
        "growth: every index byte survives the reallocations");
    {
        const struct nk_draw_command *c1 = nk__draw_list_end(&a, &ca);
        const struct nk_draw_command *c2 = nk__draw_list_end(&b, &cb);
        int k, same = (c1 && c2);
        for (k = 0; same && k < (int)a.cmd_count; k++)
            same = (c1[k].elem_count == c2[k].elem_count) &&
                   (c1[k].texture.id == c2[k].texture.id) &&
                   (c1[k].clip_rect.w == c2[k].clip_rect.w);
        OOM_CHECK(same, "growth: the command records match between both buffer sizes");
    }
    dl_close(&ca, &va, &ia);
    dl_close(&cb, &vb, &ib);
    OOM_CHECK(oom_live_total() == 0, "growth: both draw lists release every buffer");
}

/* --- D12: the polygon paths and a refused temporary normal block ----------
 * stroke_poly_line() and fill_poly_convex() both take the AA branch here. The
 * vertices buffer is sized so the primitive itself fits but the temporary
 * normals do not, and growth of exactly that buffer is refused. */
static void
scn_poly(int which)
{
    struct nk_draw_list list;
    struct nk_buffer cmds, vtx, idx;
    const nk_draw_index *ids;
    const struct nk_draw_command *cmd;
    struct nk_vec2 pts[10];
    struct nk_color c = nk_rgba(210, 90, 30, 255);
    unsigned int n = (which == 1 || which == 3) ? 6u : 10u;
    int fill = ((which >= 2) ? (which - 2) : which) != 0;
    int injected = (which < 2);
    nk_size vtx0 = 4096;
    unsigned int vtx_count, idx_count, i;
    unsigned int out_of_range = 0, stale = 0, nan_vertices = 0;
    char m[256];

    if (fill) {          /* fill_poly_convex: 12 vertices (144 B), 6 normals (48 B) */
        vtx_count = n * 2u;
        idx_count = (n - 2u) * 3u + n * 6u;
        if (injected) vtx0 = 152;
    } else {             /* stroke_poly_line, thick closed line: 40 vertices (480 B), 5*10 normals (400 B) */
        vtx_count = n * 4u;
        idx_count = n * 18u;
        if (injected) vtx0 = 488;
    }

    for (i = 0; i < n; i++) {
        double a = 2.0 * 3.14159265358979 * (double)i / (double)n;
        pts[i] = nk_vec2(120.0f + 40.0f * (float)cos(a), 90.0f + 30.0f * (float)sin(a));
    }

    dl_open(&list, &cmds, &vtx, &idx, 4096, vtx0, 512, 0);
    /* a reused draw list looks exactly like this on the next frame: stale index
     * bytes (65535) and vertices whose float components are NaN */
    memset(vtx.memory.ptr, 0xFF, vtx.memory.size);
    memset(idx.memory.ptr, 0xFF, idx.memory.size);
    if (injected) oom_arm_realloc(OWN_VTX, 1);

    nk_draw_list_add_clip(&list, nk_rect(0, 0, 400, 400));
    if (fill)
        nk_draw_list_fill_poly_convex(&list, pts, n, c, NK_ANTI_ALIASING_ON);
    else
        nk_draw_list_stroke_poly_line(&list, pts, n, c, NK_STROKE_CLOSED, 2.0f,
            NK_ANTI_ALIASING_ON);

    snprintf(m, sizeof(m), "D12/%s/%s: the temporary allocation really %s "
        "(vertex allocs=%lu realloc attempts=%lu injected=%ld)",
        injected ? "injected" : "baseline", fill ? "fill" : "stroke",
        injected ? "failed" : "succeeded",
        (unsigned long)vtx.calls, (unsigned long)OWN_VTX->reallocs, OWN_VTX->injected);
    if (injected) OOM_CHECK(vtx.calls == 1 && OWN_VTX->reallocs >= 1 && OWN_VTX->injected >= 1, m);
    else          OOM_CHECK(vtx.calls == 2 && OWN_VTX->injected == 0, m);

    snprintf(m, sizeof(m), "D12: the primitive stays accounted for even when its normals "
        "cannot be built (vertex_count=%u expected=%u, element_count=%u expected=%u)",
        list.vertex_count, vtx_count, list.element_count, idx_count);
    OOM_CHECK(list.vertex_count == vtx_count && list.element_count == idx_count, m);

    if (injected) {
        snprintf(m, sizeof(m), "D12: the refused temporary block leaves no space claimed "
            "(allocated=%lu, vertices=%lu)", (unsigned long)vtx.allocated,
            (unsigned long)(vtx_count * sizeof(struct dl_vertex)));
        OOM_CHECK(vtx.allocated == (nk_size)vtx_count * sizeof(struct dl_vertex), m);
        OOM_CHECK(vtx.memory.size == (nk_size)vtx0,
            "D12: a refused growth keeps the old buffer and its size");
        OOM_CHECK(vtx.marker[NK_BUFFER_FRONT].active == nk_false,
            "D12: the failure path releases the temporary allocation mark");
        {
            const struct dl_vertex *v = (const struct dl_vertex*)vtx.memory.ptr;
            if (!(v[0].pos.x == v[0].pos.x && v[0].pos.y == v[0].pos.y)) nan_vertices++;
            snprintf(m, sizeof(m), "D12: the vertex the indices reference is really written "
                "(x=%f y=%f NaN=%u)", (double)v[0].pos.x, (double)v[0].pos.y, nan_vertices);
            OOM_CHECK(nan_vertices == 0, m);
            OOM_CHECK(v[0].pos.x == pts[0].x && v[0].pos.y == pts[0].y,
                "D12: the written vertex is one of the polygon points, not buffer garbage");
        }
    }

    /* the same list must still refuse further geometry without corrupting it */
    nk_draw_list_stroke_line(&list, nk_vec2(1, 1), nk_vec2(30, 40), c, 0.5f);

    cmd = nk__draw_list_begin(&list, &cmds);
    snprintf(m, sizeof(m), "D12: the single command still owns every emitted element "
        "(cmd=%p elem_count=%u list=%u)", (const void*)cmd,
        cmd ? cmd->elem_count : 0u, list.element_count);
    OOM_CHECK(cmd != 0 && cmd->elem_count == list.element_count, m);

    ids = (const nk_draw_index*)idx.memory.ptr;
    for (i = 0; i < list.element_count; i++) {
        if (ids[i] >= list.vertex_count) out_of_range++;
        if (ids[i] == 0xFFFFu) stale++;
    }
    snprintf(m, sizeof(m), "D12: every reserved index addresses an existing vertex "
        "(elements=%u vertices=%u out_of_range=%u stale=0xFFFF=%u)",
        list.element_count, list.vertex_count, out_of_range, stale);
    OOM_CHECK(out_of_range == 0, m);
    snprintf(m, sizeof(m), "D12: no slot of the reserved index block keeps the previous "
        "frame's bytes (stale=%u of %u)", stale, list.element_count);
    OOM_CHECK(stale == 0, m);

    if (injected) oom_arm_realloc(OWN_VTX, 0);
    dl_close(&cmds, &vtx, &idx);
    OOM_CHECK(oom_live_total() == 0, "D12: the polygon case releases every buffer");
}

/* ------------------------------------------------------------------ */
int
main(int argc, char **argv)
{
    const char *scenario = (argc > 1) ? argv[1] : "empty";

    oom_init(scenario);
    OWN_CMDS = oom_owner(0, "cmds");
    OWN_VTX  = oom_owner(1, "vertices");
    OWN_IDX  = oom_owner(2, "elements");
    OWN_CTX  = oom_owner(3, "ctx");

    printf("[OOM][CFG] sizeof(nk_draw_index)=%u sizeof(nk_draw_command)=%u\n",
        (unsigned)sizeof(nk_draw_index), (unsigned)sizeof(struct nk_draw_command));

    if      (!strcmp(scenario, "empty"))      scn_empty();
    else if (!strcmp(scenario, "convert"))    scn_convert(1);
    else if (!strcmp(scenario, "convert-ok")) scn_convert(0);
    else if (!strcmp(scenario, "cap"))        scn_cap();
    else if (!strcmp(scenario, "growth"))     scn_growth();
    else if (!strcmp(scenario, "poly-stroke"))    scn_poly(0);
    else if (!strcmp(scenario, "poly-fill"))      scn_poly(1);
    else if (!strcmp(scenario, "poly-stroke-ok")) scn_poly(2);
    else if (!strcmp(scenario, "poly-fill-ok"))   scn_poly(3);
    else { printf("[OOM][usage] scenario must be empty|convert|convert-ok|cap|growth|poly-stroke|poly-fill|poly-stroke-ok|poly-fill-ok\n"); return 3; }

    printf("[OOM][SUMMARY] %s: cmds fresh=%ld realloc=%ld live=%ld | vtx fresh=%ld realloc=%ld | idx fresh=%ld realloc=%ld\n",
        scenario, OWN_CMDS->fresh, OWN_CMDS->reallocs, OWN_CMDS->live,
        OWN_VTX->fresh, OWN_VTX->reallocs, OWN_IDX->fresh, OWN_IDX->reallocs);
    oom_finish(scenario, 0);
    return 0;
}
