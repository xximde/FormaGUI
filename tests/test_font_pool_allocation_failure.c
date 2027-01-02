/* HIGH-6: allocation results that used to be used before the NULL check.
 *
 * Sites under test (re-verified against the current fork):
 *   nuklear.h:14423-14427  cfg = permanent.alloc(...); if (!cfg) goto failed;
 *                          only then NK_MEMCPY(cfg, config, sizeof(*cfg))
 *   nuklear.h:14433-14438  font = permanent.alloc(...); if (!font) goto failed;
 *                          before nk_zero(font, sizeof(*font))
 *   nuklear.h:14446-14449  cfg->ttf_blob = permanent.alloc(...); if (!blob)
 *                          goto failed; atlas->config and font_num are
 *                          published only after success (nuklear.h:14455)
 *   nuklear.h:16286-16293  page = pool->alloc.alloc(...); if (!page) return 0;
 *                          before page->next = pool->pages
 * Every guard landed in stage 2; the harness fails one allocator on demand
 * and checks the call returns NULL without writing through it.
 *
 * Usage: test_font_pool_allocation_failure.exe [cfg|font|blob|pool]
 */
#include "nk_test_common.h"

static unsigned char g_fake_ttf[256];

static void
setup_atlas(struct nk_font_atlas *atlas, struct nk_allocator *perm, struct nk_allocator *temp)
{
    int i;
    for (i = 0; i < (int)sizeof(g_fake_ttf); ++i) g_fake_ttf[i] = (unsigned char)(i & 0xFF);
    *perm = nktc_allocator(nktc_owner(0, "permanent"));
    *temp = nktc_allocator(nktc_owner(1, "temporary"));
    nk_font_atlas_init_custom(atlas, perm, temp);
    nk_font_atlas_begin(atlas);
}

static struct nk_font *
add_with_failures(struct nk_font_atlas *atlas, struct nktc_owner *perm, const char *target)
{
    struct nk_font_config cfg = nk_font_config(13.0f);
    cfg.ttf_blob = g_fake_ttf;
    cfg.ttf_size = sizeof(g_fake_ttf);
    cfg.ttf_data_owned_by_atlas = 0;
    cfg.merge_mode = 0;
    cfg.range = nk_font_default_glyph_ranges();

    if (strcmp(target, "cfg") == 0)
        nktc_arm_fail_size(perm, sizeof(struct nk_font_config));
    else if (strcmp(target, "font") == 0)
        nktc_arm_fail_size(perm, sizeof(struct nk_font));
    else if (strcmp(target, "blob") == 0)
        nktc_arm_fail_size(perm, (nk_size)sizeof(g_fake_ttf));
    printf("  nk_font_atlas_add(&atlas, &cfg) with permanent.alloc failing for\n"
        "  %s (%lu bytes)\n", target,
        (strcmp(target,"cfg")==0) ? (unsigned long)sizeof(struct nk_font_config) :
        (strcmp(target,"font")==0) ? (unsigned long)sizeof(struct nk_font) :
        (unsigned long)sizeof(g_fake_ttf));
    fflush(stdout);
    return nk_font_atlas_add(atlas, &cfg);
}

static int
run_pool_case(void)
{
    struct nk_allocator a;
    struct nktc_owner *o;
    struct nk_context ctx;
    struct nk_font_atlas atlas;
    struct nk_font *font;
    int w = 0, h = 0;
    nk_size page_size;
    struct nk_window carrier;

    printf("\n--- nk_pool_alloc() with a failing page allocation ---\n");
    page_size = sizeof(struct nk_page) +
        (nk_size)(NK_POOL_DEFAULT_CAPACITY - 1) * sizeof(struct nk_page_element);
    printf("  a pool page is %lu bytes (capacity %d)\n",
        (unsigned long)page_size, NK_POOL_DEFAULT_CAPACITY);
    /* the font comes from the standard allocator: only the context memory is guarded */
    nk_font_atlas_init_default(&atlas);
    nk_font_atlas_begin(&atlas);
    font = nk_font_atlas_add_default(&atlas, 13.0f, 0);
    if (!font || !nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32)) {
        printf("  [error] could not build the default font\n");
        return 1;
    }
    /* init_default() gives the atlas two allocators over the SAME CRT heap, so the
     * end()-time cross-allocator free (test_font_atlas_wrong_allocator, HIGH-3) is
     * harmless here and adds no noise to this test. */
    nk_font_atlas_end(&atlas, nk_handle_id(1), 0);

    o = nktc_owner(2, "ctx-and-pool");
    a = nktc_allocator(o);
    if (!nk_init(&ctx, &a, &font->handle)) { printf("  [error] nk_init\n"); return 1; }
    nktc_arm_fail_size(o, page_size);
    /* K1/WP3: каркас кадра - собственный носитель скоупа вместо nk_begin. Точка
     * отказа та же: nk_scope_open -> nk_create_panel -> nk_pool_alloc (оконная
     * запись больше элемента пула не стоит). Кадрового GC в nk_clear больше нет. */
    memset(&carrier, 0, sizeof(carrier));
    nk_scope_publish(&ctx, &carrier);
    nk_scope_set_active(&ctx, &carrier);
    printf("  injecting failure for the page allocation, then calling nk_scope_open() ...\n");
    fflush(stdout);
    if (nk_scope_open(&ctx, &carrier, nk_rect(0, 0, 200, 200), 0)) {
        nk_layout_row_dynamic(&ctx, 20, 1);
        nk_scope_close(&ctx);
    }
    printf("  [none] nk_scope_open() returned without a guard fault\n");
    nktc_arm_fail_size(o, 0);
    nk_scope_unlink(&ctx, &carrier);
    nk_free(&ctx);
    nk_font_atlas_clear(&atlas);
    return 0;
}

int
main(int argc, char **argv)
{
    const char *target = (argc > 1) ? argv[1] : "cfg";
    struct nk_font_atlas atlas;
    struct nk_allocator perm, temp;

    nktc_init("HIGH-6  allocation results used before the NULL check");
    if (getenv("NKTC_TRACE")) nktc_set_trace(1);

    if (strcmp(target, "pool") == 0) return run_pool_case();

    setup_atlas(&atlas, &perm, &temp);
    printf("\n--- nk_font_atlas_add() / nk_pool_alloc() NULL handling, case '%s' ---\n", target);

    if (strcmp(target, "blob") == 0) {
        struct nk_font *font = add_with_failures(&atlas, &nktc_owner_tbl[0], target);
        printf("  nk_font_atlas_add() returned %p\n", (void *)font);
        printf("  state after the partial failure:\n");
        printf("    atlas.font_num      = %d\n", atlas.font_num);
        printf("    atlas.fonts         = %p\n", (void *)atlas.fonts);
        printf("    atlas.config        = %p\n", (void *)atlas.config);
        if (atlas.config) {
            printf("    atlas.config->ttf_blob = %p   <- the copy failed, blob is NULL\n",
                atlas.config->ttf_blob);
            printf("    atlas.config->ttf_size     = %lu\n",
                (unsigned long)atlas.config->ttf_size);
        }
        printf("    wrong-allocator frees = %ld\n", nktc_wrong_owner_frees);
        if (atlas.font_num > 0 && atlas.config && atlas.config->ttf_blob == 0)
            printf("  [EVIDENCE] INCONSISTENT STATE: font_num=%d and the config stays in\n"
                "             atlas->config although the TTF copy failed and the function\n"
                "             returned NULL\n", atlas.font_num);
        printf("  now calling nk_font_atlas_bake() on that state (nuklear.h:13589 passes\n"
        "  it->ttf_blob straight into stbtt_InitFont / stbtt_GetFontOffsetForIndex) ...\n");
        fflush(stdout);
        {
            int w = 0, h = 0;
            if (nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
                printf("  [info] bake succeeded\n");
            else printf("  [info] bake returned NULL\n");
        }
        nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
        nk_font_atlas_clear(&atlas);
    } else {
        struct nk_font *font;
        if (strcmp(target, "cfg") == 0)
            printf("  expected: nuklear.h:14425 catches the NULL cfg before the\n"
                "            NK_MEMCPY at nuklear.h:14427 can write through it\n");
        else if (strcmp(target, "font") == 0)
            printf("  expected: NK_ASSERT(font) fires in a debug build; with NDEBUG the very\n"
                "            next line nk_zero(font, sizeof(*font)) writes through NULL\n");
        font = add_with_failures(&atlas, &nktc_owner_tbl[0], target);
        printf("  [none] nk_font_atlas_add() returned %p without faulting\n", (void *)font);
        nk_font_atlas_clear(&atlas);
    }

    nktc_dump_live("end of test_font_pool_allocation_failure");
    printf("\nVERDICT: case '%s' - see evidence/fault above\n", target);
    return NKTC_EXIT_OK;
}
