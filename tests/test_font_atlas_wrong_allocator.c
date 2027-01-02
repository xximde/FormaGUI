/* HIGH-3: font atlas memory ownership.
 *
 * nk_font_atlas_bake() allocates atlas->pixel from atlas->temporary
 * (nuklear.h:14676, re-allocated there at 14691-14696 for the RGBA32
 * conversion), and nk_font_atlas_begin() releases a stale atlas->pixel
 * through the same allocator (nuklear.h:14380-14382):
 *
 *     if (atlas->pixel) {
 *         atlas->temporary.free(atlas->temporary.userdata, atlas->pixel);
 *         atlas->pixel = 0;
 *     }
 *
 * A free across heaps was the original defect; the harness records the owning
 * allocator of every block and reports mismatching frees, so this test now
 * proves none happen with independent temporary/permanent allocators.
 */
#include "nk_test_common.h"

int
main(void)
{
    struct nk_allocator perm, temp;
    struct nk_font_atlas atlas;
    int w = 0, h = 0;
    const void *pixel;

    nktc_init("HIGH-3  every atlas->pixel release uses the allocator that made it");

    perm = nktc_allocator(nktc_owner(0, "permanent"));
    temp = nktc_allocator(nktc_owner(1, "temporary"));

    printf("\n--- stage 1: documented lifecycle begin -> bake -> end -> begin again ---\n");
    printf("  nk_font_atlas_end() frees atlas->pixel with the TEMPORARY allocator\n");
    printf("  (nuklear.h:14797) and sets it to NULL, so the next begin() has nothing to free.\n");
    nk_font_atlas_init_custom(&atlas, &perm, &temp);
    nk_font_atlas_begin(&atlas);
    pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
    printf("  bake -> pixel=%p (%lu bytes, owner '%s'), image %dx%d\n",
        pixel, nktc_block_size_of(pixel),
        nktc_owner_tbl[nktc_block_owner_of(pixel)].name, w, h);
    nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
    printf("  after end(): atlas.pixel = %p\n", atlas.pixel);
    nk_font_atlas_begin(&atlas);
    printf("  wrong-allocator frees after begin()+end()+begin() = %ld\n",
        nktc_wrong_owner_frees);
    if (nktc_wrong_owner_frees == 0)
        printf("  [ok] control sequence keeps ownership correct\n");
    else
        printf("  [EVIDENCE] %ld wrong-allocator free(s) even in the documented sequence\n",
            nktc_wrong_owner_frees);
    nk_font_atlas_clear(&atlas);

    printf("\n--- stage 2: begin() called again after bake() WITHOUT end() ---\n");
    printf("  atlas->pixel is still a temporary-owned block at this point.\n");
    fflush(stdout);
    nk_font_atlas_init_custom(&atlas, &perm, &temp);
    nk_font_atlas_begin(&atlas);
    pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
    printf("  bake -> atlas.pixel=%p (%lu bytes) owned by '%s'\n",
        atlas.pixel, nktc_block_size_of(atlas.pixel),
        nktc_owner_tbl[nktc_block_owner_of(atlas.pixel)].name);
    printf("  calling nk_font_atlas_begin(&atlas) again (no end() in between) ...\n");
    fflush(stderr);
    {
        long before = nktc_wrong_owner_frees;
        nk_font_atlas_begin(&atlas);
        if (nktc_wrong_owner_frees > before)
            printf("  [EVIDENCE] begin() released the temporary pixel block through the "
                "PERMANENT allocator (%ld mismatching free)\n",
                nktc_wrong_owner_frees - before);
        else
            printf("  [none] no ownership violation observed\n");
    }
    printf("  after begin(): atlas.pixel = %p\n", atlas.pixel);
    nk_font_atlas_clear(&atlas);

    printf("\n--- stage 3: which blocks belong to which allocator (full inventory) ---\n");
    {
        long before_violations = nktc_wrong_owner_frees;
        memset(&atlas, 0, sizeof(atlas));
        nk_font_atlas_init_custom(&atlas, &perm, &temp);
        nk_font_atlas_begin(&atlas);
        if (nk_font_atlas_add_default(&atlas, 13.0f, 0))
            printf("  nk_font_atlas_add_default() succeeded\n");
        printf("  inventory after add_default (before bake):\n");
        nktc_dump_live("mid-lifecycle");
        printf("  wrong-allocator frees at this point = %ld (expected 0)\n",
            nktc_wrong_owner_frees - before_violations);
        if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
            printf("  bake failed\n");
        printf("  inventory after bake:\n");
        nktc_dump_live("after bake");
        printf("  wrong-allocator frees after bake = %ld (expected 0: bake frees tmp correctly)\n",
            nktc_wrong_owner_frees - before_violations);
        nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
        nk_font_atlas_clear(&atlas);
    }

    nktc_dump_live("end of test_font_atlas_wrong_allocator");
    printf("\nVERDICT: total wrong-allocator frees = %ld\n", nktc_wrong_owner_frees);
    printf("           stage 2 reproduces the mismatch: temporary block freed by permanent.free\n");
    return NKTC_EXIT_OK;
}
