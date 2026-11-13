/* OOM-hardening test: font-atlas state after refused or degenerate work.
 *
 * Companion of test_oom_font_atlas.c. That file sweeps the allocations of a
 * normal add/bake cycle; this one covers the paths where the atlas either
 * declines work before allocating anything, or completes with degenerate
 * parameters, and where the *resulting state* - not the return value - is what
 * breaks a later call:
 *
 *   decline      nk_font_atlas_add() refuses a configuration it received from
 *                add_from_file()/add_compressed() after those helpers already
 *                took ownership of the font blob with the atlas' permanent
 *                allocator -> the blob must not stay live.
 *   empty-range  a configuration that contains no codepoint at all: baking
 *                cannot produce anything, so it must fail instead of publishing
 *                an atlas whose packer is never released.
 *   fallback     a font whose configured ranges do not contain fallback_glyph:
 *                every rune outside those ranges is reported through
 *                font->fallback, so that pointer has to be valid.
 *   nullend      nk_font_atlas_end() with a NULL atlas must not read through it.
 *   bakesweep    a large pixel height makes the glyph bitmaps wider than the
 *                rasterizer's stack scanline, so the bake takes a temporary
 *                allocation per glyph: each of them is forced to NULL in turn.
 *   otf / otf-ok a real CFF/OTF outline font (its glyph shapes come from the
 *                Type-2 charstring path, whose vertex buffer is a temporary
 *                allocation) baked with and without injection.
 *
 * Library sources are read-only here; this file only drives the public API.
 *
 * usage: test_oom_font_state <scenario> [fail_at] [font_path]
 */
#include "nk_oom_common.h"

static struct oom_owner *OWN_PERM, *OWN_TEMP;

static const nk_rune range_none[]  = {0};
static const nk_rune range_greek[] = {0x0370, 0x03FF, 0};
static const nk_rune range_latin[] = {0x0020, 0x007F, 0};

static void
init_atlas(struct nk_font_atlas *atlas)
{
    struct nk_allocator ap = oom_allocator(OWN_PERM);
    struct nk_allocator at = oom_allocator(OWN_TEMP);
    memset(atlas, 0, sizeof(*atlas));
    nk_font_atlas_init_custom(atlas, &ap, &at);
    nk_font_atlas_begin(atlas);
}

/* An atlas that is handed to the user has to be self-consistent: the texture is
 * measured, every glyph points inside it, and the callbacks stored in the font
 * handle are usable for any rune, including ones outside all configured ranges. */
static void
check_baked_atlas_coherent(struct nk_font_atlas *atlas, struct nk_font *font,
    const void *pixel, const char *where)
{
    char m[224];
    struct nk_font *f;
    nk_rune probe[] = {0x0020, 0x0041, 0x007E, 0x0370, 0x0416, 0x20AC, 0};
    int i;

    snprintf(m, sizeof(m), "%s: bake returned pixels and a positive texture size", where);
    OOM_CHECK(pixel != 0 && atlas->tex_width > 0 && atlas->tex_height > 0, m);

    snprintf(m, sizeof(m), "%s: the published font has a usable glyph table and substitute", where);
    OOM_CHECK(font != 0 && font->glyphs != 0 && font->fallback != 0, m);

    for (f = atlas->fonts; f; f = f->next) {
        int measured = 0;
        if (!f->handle.width || !f->handle.query) continue;
        for (i = 0; probe[i]; ++i) {
            char utf8[8];
            int n = 0;
            float width;
            struct nk_user_font_glyph g;
            nk_rune r = probe[i];
            if (r < 0x80) utf8[n++] = (char)r;
            else if (r < 0x800) {
                utf8[n++] = (char)(0xC0 | (r >> 6));
                utf8[n++] = (char)(0x80 | (r & 0x3F));
            } else {
                utf8[n++] = (char)(0xE0 | (r >> 12));
                utf8[n++] = (char)(0x80 | ((r >> 6) & 0x3F));
                utf8[n++] = (char)(0x80 | (r & 0x3F));
            }
            width = f->handle.width(f->handle.userdata, f->handle.height, utf8, n);
            if (!(width >= 0.0f && width == width)) {
                snprintf(m, sizeof(m), "%s: measuring U+%04X gave a usable width (got %f)",
                    where, (unsigned)r, width);
                OOM_CHECK(0, m);
            }
            f->handle.query(f->handle.userdata, f->handle.height, &g, r, 0);
            if (!(g.uv[0].x >= 0.0f && g.uv[1].x <= 1.0f &&
                  g.uv[0].y >= 0.0f && g.uv[1].y <= 1.0f)) {
                snprintf(m, sizeof(m),
                    "%s: glyph UVs of U+%04X stay inside the atlas ([%.4f,%.4f]-[%.4f,%.4f])",
                    where, (unsigned)r, g.uv[0].x, g.uv[0].y, g.uv[1].x, g.uv[1].y);
                OOM_CHECK(0, m);
            }
            measured++;
        }
        snprintf(m, sizeof(m), "%s: all %d probe runes measured and queried without a fault",
            where, measured);
        OOM_CHECK(measured == 6, m);
    }
}

int
main(int argc, char **argv)
{
    const char *scenario = (argc > 1) ? argv[1] : "decline";
    long fail_at = (argc > 2) ? atol(argv[2]) : 0;
    const char *font_path = (argc > 3) ? argv[3] : "fonts/sharetech.otf";
    struct nk_font_atlas atlas;
    struct nk_font *font = 0;
    const void *pixel = 0;
    long base_perm;
    int w = 0, h = 0;
    char m[224];

    oom_init("font-state-oom");
    OWN_PERM = oom_owner(1, "perm");
    OWN_TEMP = oom_owner(2, "temp");
    init_atlas(&atlas);

    /* ------------------------------------------------------------------ */
    if (!strcmp(scenario, "decline")) {
        struct nk_font_config plain = nk_font_config(13.0f);
        struct nk_font_config merge = nk_font_config(13.0f);
        struct nk_font *f;

        plain.range = range_latin;
        merge.range = range_latin;
        merge.merge_mode = 1;

        /* Both refusals below satisfy every documented precondition of
         * nk_font_atlas_add() and are refused only by its own state checks, so
         * they are reachable in the assert build as well as in the release one. */
        f = nk_font_atlas_add_default(&atlas, 13.0f, &merge);
        OOM_CHECK(f == 0, "a merge configuration without a base font is refused");
        snprintf(m, sizeof(m), "merge without base (compressed helper) left nothing live "
            "(perm live=%ld)", OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == 0, m);

        f = nk_font_atlas_add_from_file(&atlas, font_path, 13.0f, &merge);
        OOM_CHECK(f == 0, "the same refusal happens for a font loaded from a file");
        snprintf(m, sizeof(m), "merge without base (file helper) released the blob it had "
            "loaded with the atlas allocator (perm live=%ld)", OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == 0, m);

        /* positive control: the file really is loaded through the atlas' own
         * allocator, so the refusals above were not vacuous */
        font = nk_font_atlas_add_from_file(&atlas, font_path, 13.0f, &plain);
        OOM_CHECK(font != 0, "add_from_file() with a valid height succeeds (font reachable)");
        base_perm = OWN_PERM->live;
        snprintf(m, sizeof(m), "the successful add owns its blocks (perm live=%ld)", base_perm);
        OOM_CHECK(base_perm >= 3, m);

#ifdef NDEBUG
        /* A non-positive pixel height trips nk_font_atlas_add()'s documented
         * NK_ASSERT(config->size > 0.0f) in the assert build, so the library
         * aborts there by design. Only the release build - the one FormaGUI
         * ships - shows what the refusal does to the already loaded blob. */
        f = nk_font_atlas_add_default(&atlas, 0.0f, 0);
        OOM_CHECK(f == 0, "add_default(0 px) is refused");
        snprintf(m, sizeof(m), "zero height through the compressed helper left no permanent "
            "block behind (perm %ld -> %ld)", base_perm, OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == base_perm, m);

        f = nk_font_atlas_add_from_file(&atlas, font_path, 0.0f, &plain);
        OOM_CHECK(f == 0, "add_from_file(0 px) is refused");
        snprintf(m, sizeof(m), "the refused file add released the file it had just loaded "
            "(perm live back to %ld, now %ld)", base_perm, OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == base_perm, m);
#else
        printf("[OOM][MARK] assert build: the zero-height refusals are covered by the "
            "library's own NK_ASSERT(config->size > 0.0f), the release build checks the state\n");
#endif

        OOM_CHECK(atlas.font_num == 1 && atlas.config && atlas.fonts,
            "the refused additions changed no atlas state: exactly one font stays published");
        nk_font_atlas_clear(&atlas);
        oom_finish("decline", fail_at);
    }

    /* ------------------------------------------------------------------ */
    if (!strcmp(scenario, "empty-range")) {
        struct nk_font_config cfg = nk_font_config(13.0f);
        cfg.range = range_none;
        font = nk_font_atlas_add_default(&atlas, 13.0f, &cfg);
        OOM_CHECK(font != 0, "a configuration without codepoints is still a valid addition");
        OOM_CHECK(atlas.font_num == 1, "font_num counts it");
        /* what the successful add legitimately owns (blob + config + font) is not
         * part of what a refused bake may add, so it is the baseline here */
        base_perm = OWN_PERM->live;

        pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
        snprintf(m, sizeof(m), "bake of a zero-glyph atlas fails instead of publishing an "
            "unusable one (returned %p, %dx%d)", pixel, w, h);
        OOM_CHECK(pixel == 0, m);
        snprintf(m, sizeof(m), "the refused bake released the packer it started (temp live=%ld)",
            OWN_TEMP->live);
        OOM_CHECK(OWN_TEMP->live == 0, m);
        snprintf(m, sizeof(m), "the refused bake allocated no glyph table (perm %ld -> %ld)",
            base_perm, OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == base_perm, m);
        nk_font_atlas_clear(&atlas);
        oom_finish("empty-range", fail_at);
    }

    /* ------------------------------------------------------------------ */
    if (!strcmp(scenario, "fallback")) {
        struct nk_font_config cfg = nk_font_config(13.0f);
        /* '?' (the default fallback glyph) is NOT inside 0x0370..0x03FF */
        cfg.range = range_greek;
        font = nk_font_atlas_add_default(&atlas, 13.0f, &cfg);
        pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
        snprintf(m, sizeof(m), "Greek-only atlas baked (%p, %dx%d)", pixel, w, h);
        OOM_CHECK(font && pixel, m);
        if (font && pixel) {
            const struct nk_font_glyph *g = nk_font_find_glyph(font, 0x0416);
            snprintf(m, sizeof(m), "font->fallback survives a range set that excludes "
                "fallback_glyph U+%04X", (unsigned)cfg.fallback_glyph);
            OOM_CHECK(font->fallback != 0, m);
            snprintf(m, sizeof(m), "nk_font_find_glyph() reports a glyph for a rune outside "
                "every range (%p)", (const void*)g);
            OOM_CHECK(g != 0, m);
            check_baked_atlas_coherent(&atlas, font, pixel, "fallback");
        }
        if (pixel) nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
        nk_font_atlas_clear(&atlas);
        oom_finish("fallback", fail_at);
    }

    /* ------------------------------------------------------------------ */
    if (!strcmp(scenario, "nullend")) {
        struct nk_draw_null_texture tex_null;
        memset(&tex_null, 0, sizeof(tex_null));
#ifdef NDEBUG
        /* nk_font_atlas_end() documents NK_ASSERT(atlas), so an assert build
         * aborts on this call by design. In the release build the function has
         * a guard for it - and that guard has to actually guard. */
        nk_font_atlas_end(0, nk_handle_id(7), &tex_null);
        OOM_CHECK(tex_null.texture.id == 7,
            "nk_font_atlas_end(NULL atlas) initialises the null texture it was given");
        OOM_CHECK(tex_null.uv.x > 0.0f && tex_null.uv.y > 0.0f,
            "and does not compute that value from the missing atlas");
#else
        printf("[OOM][MARK] assert build: NK_ASSERT(atlas) covers this call, release checks "
            "the guard's own fall-through\n");
#endif
        /* the positive control also keeps the case meaningful in the assert build */
        font = nk_font_atlas_add_default(&atlas, 13.0f, 0);
        pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
        OOM_CHECK(font && pixel, "a normal atlas bakes before end() is called on it");
        if (pixel) {
            memset(&tex_null, 0, sizeof(tex_null));
            nk_font_atlas_end(&atlas, nk_handle_id(3), &tex_null);
            OOM_CHECK(tex_null.texture.id == 3 && tex_null.uv.x > 0.0f &&
                      tex_null.uv.x < 1.0f && tex_null.uv.y > 0.0f && tex_null.uv.y < 1.0f,
                "nk_font_atlas_end() on a real atlas resolves the null texture inside it");
        }
        nk_font_atlas_clear(&atlas);
        oom_finish("nullend", fail_at);
    }

    /* ------------------------------------------------------------------ */
    if (!strcmp(scenario, "bakesweep") || !strcmp(scenario, "otf-ok") ||
        !strcmp(scenario, "otf")) {
        int otf = !strcmp(scenario, "otf") || !strcmp(scenario, "otf-ok");
        float height = otf ? 42.0f : 150.0f;
        struct nk_font_config cfg = nk_font_config(height);

        cfg.range = range_latin;
        if (otf) {
            font = nk_font_atlas_add_from_file(&atlas, font_path, height, &cfg);
            snprintf(m, sizeof(m), "the CFF font was accepted by add_from_file('%s')", font_path);
            OOM_CHECK(font != 0, m);
        } else {
            font = nk_font_atlas_add_default(&atlas, height, &cfg);
            OOM_CHECK(font != 0, "the 150 px font was accepted");
        }
        if (!font) {
            nk_font_atlas_clear(&atlas);
            oom_finish(scenario, fail_at);
        }
        if (fail_at > 0) oom_arm_fresh(OWN_TEMP, fail_at);

        w = h = 0;
        pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
        if (fail_at > 0 && !OWN_TEMP->injected)
            printf("[OOM][MARK] temp allocation #%ld does not exist, case is vacuous\n", fail_at);
        snprintf(m, sizeof(m), "%s fail_at=%ld: the bake completed without faulting (returned %p)",
            scenario, fail_at, pixel);
        OOM_CHECK(1, m);
        if (pixel) check_baked_atlas_coherent(&atlas, font, pixel, scenario);
        else {
            snprintf(m, sizeof(m), "%s: a refused bake reports an empty atlas (tex %dx%d)",
                scenario, atlas.tex_width, atlas.tex_height);
            OOM_CHECK(atlas.tex_width == 0 && atlas.tex_height == 0, m);
        }
        if (!strcmp(scenario, "otf-ok")) {
            snprintf(m, sizeof(m), "the CFF bake really produced a texture (%p, %dx%d) - without "
                "this the Type-2 sweep would prove nothing", pixel, w, h);
            OOM_CHECK(pixel != 0 && w > 0 && h > 0, m);
        }
        /* the blob add_from_file() loaded belongs to the atlas: clearing it has
         * to release that block through the very same allocator */
        if (pixel) nk_font_atlas_end(&atlas, nk_handle_id(1), 0);
        nk_font_atlas_clear(&atlas);
        oom_finish(scenario, fail_at);
    }

    printf("[OOM][usage] unknown scenario '%s'\n", scenario);
    nk_font_atlas_clear(&atlas);
    return 3;
}
