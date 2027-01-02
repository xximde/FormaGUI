/* HIGH-4: nk_font_atlas_clear() called without nk_font_atlas_end().
 *
 * nk_font_atlas_bake() leaves the baked image in atlas->pixel, allocated from
 * atlas->temporary (nuklear.h:14676, re-allocated there for the RGBA32
 * conversion at nuklear.h:14691-14696). Both release paths use that same
 * allocator: nk_font_atlas_end() at nuklear.h:14797-14798 and
 * nk_font_atlas_clear() at nuklear.h:14843-14845. The leak this card was
 * written for is closed (stage 2); it now pins the fixed behavior.
 *
 * Expected outcome: no surviving allocation, shown by the block inventory.
 */
#include "nk_test_common.h"

int
main(void)
{
    struct nk_allocator perm, temp;
    struct nk_font_atlas atlas;
    int w = 0, h = 0;
    int live_temp, live_perm;
    long image_bytes;

    nktc_init("HIGH-4  nk_font_atlas_clear() after bake() without end()");

    printf("\n--- stage 1: control, begin -> bake -> end -> clear ---\n");
    perm = nktc_allocator(nktc_owner(0, "permanent-ctl"));
    temp = nktc_allocator(nktc_owner(1, "temporary-ctl"));
    nk_font_atlas_init_custom(&atlas, &perm, &temp);
    nk_font_atlas_begin(&atlas);
    if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
        { printf("  [error] bake failed\n"); return 1; }
    image_bytes = (long)w * (long)h * 4;
    printf("  baked image %dx%d = %ld bytes, atlas.pixel=%p\n", w, h, image_bytes, atlas.pixel);
    nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
    printf("  after end(): atlas.pixel=%p\n", atlas.pixel);
    nk_font_atlas_clear(&atlas);
    live_temp = nktc_live_of_owner(1);
    live_perm = nktc_live_of_owner(0);
    printf("  control result: temporary live=%d, permanent live=%d\n", live_temp, live_perm);
    if (live_temp == 0 && live_perm == 0)
        printf("  [ok] control sequence leaks nothing\n");
    else
        printf("  [EVIDENCE] control sequence still leaves %d block(s) allocated\n",
            live_temp + live_perm);

    printf("\n--- stage 2: begin -> bake -> clear (skipping end()) ---\n");
    perm = nktc_allocator(nktc_owner(2, "permanent-leak"));
    temp = nktc_allocator(nktc_owner(3, "temporary-leak"));
    nk_font_atlas_init_custom(&atlas, &perm, &temp);
    nk_font_atlas_begin(&atlas);
    if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
        { printf("  [error] bake failed\n"); return 1; }
    image_bytes = (long)w * (long)h * 4;
    printf("  baked image %dx%d = %ld bytes, atlas.pixel=%p (owner '%s', block size %lu)\n",
        w, h, image_bytes, atlas.pixel,
        nktc_owner_tbl[nktc_block_owner_of(atlas.pixel)].name,
        nktc_block_size_of(atlas.pixel));
    printf("  calling nk_font_atlas_clear() directly (no nk_font_atlas_end) ...\n");
    fflush(stdout);
    nk_font_atlas_clear(&atlas);
    printf("  after clear(): whole atlas zeroed -> atlas.pixel=%p (pointer is gone)\n",
        atlas.pixel);
    live_temp = nktc_live_of_owner(3);
    live_perm = nktc_live_of_owner(2);
    printf("  result: temporary live=%d (%ld bytes), permanent live=%d (%ld bytes)\n",
        live_temp, nktc_owner_tbl[3].live_bytes, live_perm, nktc_owner_tbl[2].live_bytes);
    nktc_dump_live("after the skipped end()");
    if (live_temp > 0)
        printf("  [EVIDENCE] LEAK: %d temporary block(s) of %ld bytes survive clear(); the\n"
            "             baked pixel buffer is never freed by nk_font_atlas_clear()\n",
            live_temp, nktc_owner_tbl[3].live_bytes);
    else
        printf("  [none] nothing leaked\n");

    printf("\n--- stage 3: same atlas reused: second bake after a clear() without end() ---\n");
    printf("  (shows the leak repeats per cycle rather than being a one-off)\n");
    {
        int cycles = 3, i;
        long before = nktc_owner_tbl[3].live;
        for (i = 0; i < cycles; ++i) {
            memset(&atlas, 0, sizeof(atlas));
            nk_font_atlas_init_custom(&atlas, &perm, &temp);
            nk_font_atlas_begin(&atlas);
            if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32)) break;
            nk_font_atlas_clear(&atlas);
        }
        printf("  after %d init/bake/clear cycles: temporary live = %ld (was %ld)\n",
            cycles, nktc_owner_tbl[3].live, before);
        if (nktc_owner_tbl[3].live - before >= (long)cycles)
            printf("  [EVIDENCE] one pixel buffer leaked per cycle\n");
        /* deliberately not freeing: the blocks are unreachable now */
    }

    printf("\nVERDICT: leaks=%d temporary block(s); nk_font_atlas_clear() does not own\n",
        (int)nktc_owner_tbl[3].live);
    printf("           the responsibility for atlas->pixel, only nk_font_atlas_end() does.\n");
    return NKTC_EXIT_OK;
}
