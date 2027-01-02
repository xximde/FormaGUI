/* HIGH-1: nk_stroke_polygon / nk_fill_polygon / nk_stroke_polyline with a
 * negative point_count.
 *
 * Command size is computed as
 *     size = NK_OFFSETOF(struct nk_command_polygon, points)
 *          + sizeof(struct nk_vec2) * (nk_size)point_count
 * with nk_size a 64-bit unsigned type, so a negative count would wrap; the
 * guard `point_count <= 0` rejects it before the size expression runs, and
 * cmd->point_count stays a uint16 counter of actually-copied points.
 *
 * Stage 1 measures, per count, the reserved span versus the declared
 * point_count using the real command buffer (points occupy 8 bytes each in
 * the 2.0.0 float command format).
 * Stage 2 feeds such a command through the library's own consumer nk_convert()
 * (the NK_COMMAND_POLYGON case walks point_count entries) and lets a guard
 * page decide whether that read stays inside the allocated block.
 */
#include "nk_test_common.h"

struct test_vertex {
    struct nk_vec2 pos;
    struct nk_vec2 uv;
    struct nk_color col;
};

static const struct nk_draw_vertex_layout_element vertex_layout[] = {
    {NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, pos)},
    {NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv)},
    {NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col)},
    {NK_VERTEX_LAYOUT_END}
};

static void
measure_push(struct nk_command_buffer *cb, const char *fn, int count)
{
    struct nk_buffer *buf = cb->base;
    nk_size before_alloc = buf->allocated;
    /* смещение points разное у вариантов: polygon_filled хранит color и
     * count без line_thickness (32), polygon/polyline - с thickness (36).
     * Смещение обязано соответствовать той структуре, которую строит
     * вызванная функция, иначе reserved-сравнение ложно падает. */
    nk_size points_off = (strcmp(fn, "nk_fill_polygon") == 0)
        ? NK_OFFSETOF(struct nk_command_polygon_filled, points)
        : (strcmp(fn, "nk_stroke_polyline") == 0)
            ? NK_OFFSETOF(struct nk_command_polyline, points)
            : NK_OFFSETOF(struct nk_command_polygon, points);
    nk_size builder_size_arg = points_off + sizeof(struct nk_vec2) * (nk_size)count;
    nk_size declared_need, reserved, span_points;
    const nk_byte *base;
    unsigned short declared = 0;
    struct nk_color c = nk_rgba(255, 0, 0, 255);
    static float pts_storage[8];
    float *pts = pts_storage;
    int i;
    const struct nk_command *hdr;

    /* the writer loop copies 'count' points, so provide that many readable
     * floats: this test measures the command layout, not input handling */
    if (count > 0) {
        pts = (float *)malloc((nk_size)count * 2 * sizeof(float));
        if (!pts) { printf("  out of memory for %d points\n", count); return; }
        for (i = 0; i < count * 2; ++i) pts[i] = (float)(i % 64);
    }

    if (strcmp(fn, "nk_fill_polygon") == 0) nk_fill_polygon(cb, pts, count, c);
    else if (strcmp(fn, "nk_stroke_polyline") == 0) nk_stroke_polyline(cb, pts, count, 1.0f, c);
    else nk_stroke_polygon(cb, pts, count, 1.0f, c);

    printf("\n  %s(points, %d, ...)\n", fn, count);
    if (count > 0) { free(pts); pts = 0; }

    if (buf->allocated <= before_alloc) {
        printf("    => no bytes reserved: nk_command_buffer_push() refused, no command "
            "in the list (buffer allocated=%lu)\n", (unsigned long)buf->allocated);
        return;
    }
    /* memory.ptr may have moved: a large push grows the dynamic buffer, so the
     * base address must be taken after the call */
    base = (const nk_byte *)buf->memory.ptr;
    hdr = (const struct nk_command *)(base + cb->last);
    /* point_count lives at a different offset in the *_filled variant */
    if (hdr->type == NK_COMMAND_POLYGON_FILLED)
        declared = ((const struct nk_command_polygon_filled *)hdr)->point_count;
    else if (hdr->type == NK_COMMAND_POLYLINE)
        declared = ((const struct nk_command_polyline *)hdr)->point_count;
    else declared = ((const struct nk_command_polygon *)hdr)->point_count;

    reserved = cb->end - cb->last;
    declared_need = points_off + sizeof(struct nk_vec2) * (nk_size)declared;
    span_points = (reserved > points_off) ? (nk_size)((reserved - points_off) / sizeof(struct nk_vec2)) : 0;

    printf("    builder size argument           = %llu bytes (%lu + 8*%d)\n",
        (unsigned long long)builder_size_arg, (unsigned long)points_off, count);
    printf("    bytes reserved for the command  = %lu\n", (unsigned long)reserved);
    printf("    bytes actually available for points = %lu  => %lu point(s) fit\n",
        (unsigned long)(reserved > points_off ? reserved - points_off : 0), (unsigned long)span_points);
    printf("    cmd->type                       = %d (POLYGON_FILLED=%d POLYGON=%d POLYLINE=%d)\n",
        (int)hdr->type, NK_COMMAND_POLYGON_FILLED, NK_COMMAND_POLYGON, NK_COMMAND_POLYLINE);
    printf("    cmd->point_count (uint16)       = %u\n", (unsigned)declared);
    if (declared_need > reserved)
        printf("    [EVIDENCE] MISMATCH: consumer would read %u points = %llu bytes, "
            "%llu bytes MORE than the command occupies\n",
            (unsigned)declared, (unsigned long long)declared_need,
            (unsigned long long)(declared_need - reserved));
    else
        printf("    [ok] declared point_count stays inside the reserved span\n");
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом размер команды polygon, кадру нужны только layout и canvas. Носитель
 * теста: кадрового GC больше нет, поэтому снятие со списка явное перед
 * nk_free. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

int
main(void)
{
    int i;
    struct nk_allocator alloc;
    struct nk_buffer buf;
    struct nk_command_buffer cb;
    const int counts[] = {4, -1, -2, -5, -8, 70000};

    nktc_init("HIGH-1  polygon/polyline commands with negative point_count");

    printf("\n--- stage 1: reserved span vs declared point_count (real command buffer) ---\n");
    printf("sizeof(struct nk_command_polygon) = %lu\n",
        (unsigned long)sizeof(struct nk_command_polygon));
    printf("NK_OFFSETOF(points) = %lu, sizeof(struct nk_vec2) = %lu\n",
        (unsigned long)NK_OFFSETOF(struct nk_command_polygon, points),
        (unsigned long)sizeof(struct nk_vec2));
    alloc = nktc_allocator(nktc_owner(0, "cmdbuf"));
    nk_buffer_init(&buf, &alloc, 4 * 1024);
    nk_command_buffer_init(&cb, &buf, NK_CLIPPING_OFF);

    for (i = 0; i < (int)(sizeof(counts)/sizeof(counts[0])); ++i) {
        const char *fn = (counts[i] == -1) ? "nk_stroke_polygon" :
                         (counts[i] == -2) ? "nk_stroke_polyline" : "nk_fill_polygon";
        measure_push(&cb, fn, counts[i]);
    }
    nk_buffer_free(&buf);

    printf("\n--- stage 2: nk_convert() as the real consumer of cmd->point_count ---\n");
    printf("'case NK_COMMAND_POLYGON' loops for i < p->point_count\n");
    fflush(stdout);
    {
        struct nk_font_atlas atlas;
        struct nk_font *font;
        struct nk_context ctx;
        struct nk_buffer cmds, verts, elems;
        struct nk_convert_config cfg;
        struct nk_draw_null_texture null_tex;
        struct nk_command_buffer *canvas;
        const struct nk_command *cmd;
        static float pts[8] = {1,1, 20,30, 40,50, 5,60};
        int found = 0, w = 0, h = 0;
        nk_flags conv;

        alloc = nktc_allocator(nktc_owner(1, "fontatlas"));
        nk_font_atlas_init(&atlas, &alloc);
        nk_font_atlas_begin(&atlas);
        font = nk_font_atlas_add_default(&atlas, 13.0f, 0);
        if (!font) { printf("  [error] no default font\n"); return 1; }
        memset(&null_tex, 0, sizeof(null_tex));
        null_tex.texture = nk_handle_id(1);
        null_tex.uv = nk_vec2(0.5f, 0.5f);
        if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
            { printf("  [error] bake failed\n"); return 1; }
        nk_font_atlas_end(&atlas, nk_handle_id(1), &null_tex);

        /* the context command memory comes from guarded blocks: reading past a
         * command's real extent eventually hits the guard page */
        alloc = nktc_allocator(nktc_owner(2, "ctxmemory"));
        if (!nk_init(&ctx, &alloc, &font->handle)) { printf("  [error] nk_init\n"); return 1; }

        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        nk_scope_publish(&ctx, &carrier);      /* порядок списка = порядок открытий */
        nk_scope_set_active(&ctx, &carrier);   /* зеркало ctx->active — решение теста */
        if (nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 300, 300), 0)) {
            nk_layout_row_dynamic(&ctx, 20, 1);
            canvas = &carrier.buffer;
            for (i = 0; i < 30; ++i)
                nk_fill_rect(canvas, nk_rect(5, 5, 50, 8), 0, nk_rgba(10,10,10,255));
            nk_stroke_polygon(canvas, pts, -1, 1.0f, nk_rgba(255, 0, 0, 255));
        }
        nk_scope_close(&ctx);

        for (cmd = nk__begin(&ctx); cmd; cmd = nk__next(&ctx, cmd)) {
            if (cmd->type == NK_COMMAND_POLYGON) {
                const struct nk_command_polygon *p = (const struct nk_command_polygon *)cmd;
                printf("  command list holds NK_COMMAND_POLYGON with point_count=%u at %p\n",
                    (unsigned)p->point_count, (const void *)p);
                printf("  => consumer walk would read %u points = %llu bytes from %p\n",
                    (unsigned)p->point_count,
                    (unsigned long long)((nk_size)p->point_count * sizeof(struct nk_vec2)),
                    (const void *)p->points);
                found = 1;
            }
        }
        if (!found) printf("  [none] no polygon command emitted\n");

        nk_buffer_init(&cmds, &alloc, 4 * 1024);
        nk_buffer_init(&verts, &alloc, 4 * 1024);
        nk_buffer_init(&elems, &alloc, 4 * 1024);
        memset(&cfg, 0, sizeof(cfg));
        cfg.global_alpha = 1.0f;
        cfg.line_AA = NK_ANTI_ALIASING_ON;
        cfg.shape_AA = NK_ANTI_ALIASING_ON;
        cfg.circle_segment_count = 12;
        cfg.curve_segment_count = 12;
        cfg.arc_segment_count = 12;
        cfg.tex_null = null_tex;
        cfg.vertex_layout = vertex_layout;
        cfg.vertex_size = sizeof(struct test_vertex);
        cfg.vertex_alignment = NK_ALIGNOF(struct test_vertex);

        printf("  calling nk_convert(): a guard-page READ fault proves the library itself\n");
        printf("  reads past the command; returning normally means the over-read stayed\n");
        printf("  inside the same (larger) buffer block\n");
        fflush(stdout);
        conv = nk_convert(&ctx, &cmds, &verts, &elems, &cfg);
        printf("  [none] nk_convert() finished without a guard fault, result=0x%x\n",
            (unsigned)conv);

        nk_buffer_free(&cmds);
        nk_buffer_free(&verts);
        nk_buffer_free(&elems);
        nk_scope_unlink(&ctx, &carrier);
        nk_free(&ctx);
        nk_font_atlas_clear(&atlas);
    }

    printf("\n--- stage 3: counts whose size expression degenerates further ---\n");
    printf("negative counts are rejected by the point_count <= 0 guard before the size\n");
    printf("expression runs; stage 1 documents the refusal for each count.\n");
    fflush(stdout);
    {
        struct nk_allocator a3 = nktc_allocator(nktc_owner(3, "cmdbuf3"));
        struct nk_buffer b3;
        struct nk_command_buffer c3;
        nk_buffer_init(&b3, &a3, 4 * 1024);
        nk_command_buffer_init(&c3, &b3, NK_CLIPPING_OFF);
        measure_push(&c3, "nk_fill_polygon", -10);
        measure_push(&c3, "nk_stroke_polygon", -11);
        nk_buffer_free(&b3);
    }

    nktc_dump_live("end of test_polygon_negative_count");
    printf("\nVERDICT: see [EVIDENCE] lines above; stage 2 outcome decides whether the "
        "over-read is reachable in library code\n");
    return NKTC_EXIT_OK;
}
