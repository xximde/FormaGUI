/* OOM-hardening test: nk_font_atlas_add()/bake()/end()/clear().
 *
 * The atlas is driven with two guarded allocators (permanent + transient) so
 * every single allocation attempt of the add/bake sequence can be forced to
 * return NULL, one at a time. After each injected failure the test verifies
 * the data structures the baker later walks:
 *   - atlas->config top-level list length,
 *   - the merged-configuration ring of every top-level config,
 *   - sum(ring lengths) == atlas->font_num   (the invariant bake/bake_pack/
 *     baker_memory/clear all rely on),
 *   - atlas->fonts list length,
 *   - bake -> end -> clear leaves no live block (leak), no double free, no
 *     foreign free and no guard-page fault.
 *
 * usage: test_oom_font_atlas <plain|merge1|merge2|bake> <perm|temp> <fail_at>
 *   fail_at counts fresh allocations of the named owner made after arming.
 */
#include "nk_oom_common.h"

static struct oom_owner *OWN_PERM, *OWN_TEMP;

static const nk_rune range_latin[]  = {0x0020, 0x007F, 0};
static const nk_rune range_latin1[] = {0x00A0, 0x00FF, 0};
static const nk_rune range_greek[]  = {0x0370, 0x03FF, 0};

struct atlas_state {
    int font_num, top_len, ring_sum, fonts_len;
    struct nk_font_config *config;
    struct nk_font *fonts;
};

static int
ring_len(struct nk_font_config *c)
{
    int n = 0;
    struct nk_font_config *i;
    if (!c) return 0;
    for (i = c->n; i && i != c; i = i->n) {
        if (++n > 64) return -1;         /* runaway ring */
        if (i->p && i->p->n != i) return -1;  /* broken doubly-linked ring */
    }
    return n + 1;
}

static struct atlas_state
snapshot(struct nk_font_atlas *a)
{
    struct atlas_state s;
    struct nk_font_config *c;
    struct nk_font *f;
    memset(&s, 0, sizeof(s));
    for (c = a->config; c; c = c->next) {
        s.top_len++;
        s.ring_sum += ring_len(c);
        if (s.top_len > 64) break;
    }
    for (f = a->fonts; f; f = f->next) {
        s.fonts_len++;
        if (s.fonts_len > 64) break;
    }
    s.font_num = a->font_num;
    s.config = a->config;
    s.fonts = a->fonts;
    return s;
}

static void
describe(const char *when, struct atlas_state s)
{
    printf("[OOM][ATLAS] %s: font_num=%d top_len=%d ring_sum=%d fonts_len=%d\n",
        when, s.font_num, s.top_len, s.ring_sum, s.fonts_len);
}

static void
check_baker_invariant(struct nk_font_atlas *a, struct atlas_state s, const char *where)
{
    char m[192];
    snprintf(m, sizeof(m), "%s: ring walk is finite and doubly linked (top=%d ring_sum=%d)",
        where, s.top_len, s.ring_sum);
    OOM_CHECK(s.ring_sum >= 0, m);
    snprintf(m, sizeof(m), "%s: sum(|ring|) == atlas->font_num (%d vs %d) - the invariant "
        "nk_font_baker_memory/bake_pack/nk_font_bake/atlas_clear rely on",
        where, s.ring_sum, a->font_num);
    OOM_CHECK(s.ring_sum == a->font_num, m);
    snprintf(m, sizeof(m), "%s: every font in atlas->fonts has a config (fonts=%d)",
        where, s.fonts_len);
    {
        struct nk_font *f;
        int bad = 0;
        for (f = a->fonts; f; f = f->next) if (!f->config) bad++;
        OOM_CHECK(bad == 0, m);
    }
}

static void
check_unchanged(struct atlas_state before, struct atlas_state after, const char *where)
{
    char m[192];
    snprintf(m, sizeof(m), "%s: a failed nk_font_atlas_add() left font_num untouched (%d -> %d)",
        where, before.font_num, after.font_num);
    OOM_CHECK(before.font_num == after.font_num, m);
    snprintf(m, sizeof(m), "%s: a failed add() left the config list untouched (top %d -> %d, "
        "ring_sum %d -> %d, head %p -> %p)", where, before.top_len, after.top_len,
        before.ring_sum, after.ring_sum, (void*)before.config, (void*)after.config);
    OOM_CHECK(before.top_len == after.top_len && before.ring_sum == after.ring_sum &&
              before.config == after.config, m);
    snprintf(m, sizeof(m), "%s: a failed add() left the fonts list untouched (%d -> %d, head %p -> %p)",
        where, before.fonts_len, after.fonts_len, (void*)before.fonts, (void*)after.fonts);
    OOM_CHECK(before.fonts_len == after.fonts_len && before.fonts == after.fonts, m);
}

static struct nk_font_config
cfg_for(float height, const nk_rune *range, int merge)
{
    struct nk_font_config cfg = nk_font_config(height);
    cfg.range = range;
    cfg.merge_mode = merge;
    return cfg;
}

/* Add phases with their own per-owner fresh-allocation counts:
 *   non-merge add: perm = [decompressed ttf, font_config, font], temp = [compressed]
 *   merge add:     perm = [decompressed ttf, font_config],        temp = [compressed]
 *   bake:          perm = [glyphs], temp = [baker tmp, pixel(alpha), rgba convert]
 */
int
main(int argc, char **argv)
{
    const char *scenario = (argc > 1) ? argv[1] : "plain";
    const char *owner_name = (argc > 2) ? argv[2] : "none";
    long fail_at = (argc > 3) ? atol(argv[3]) : 0;
    struct nk_font_atlas atlas;
    struct nk_draw_null_texture tex_null;
    struct atlas_state st, before;
    const void *pixel;
    int w = 0, h = 0;
    int failed_add = 0;
    int bake_phase = !strcmp(scenario, "bake");
    struct oom_owner *target = 0;
    char where[96];

    oom_init("font-atlas-oom");
    OWN_PERM = oom_owner(1, "perm");
    OWN_TEMP = oom_owner(2, "temp");

    {
        struct nk_allocator ap = oom_allocator(OWN_PERM);
        struct nk_allocator at = oom_allocator(OWN_TEMP);
        nk_font_atlas_init_custom(&atlas, &ap, &at);
    }
    nk_font_atlas_begin(&atlas);

    if (!strcmp(owner_name, "perm")) target = OWN_PERM;
    else if (!strcmp(owner_name, "temp")) target = OWN_TEMP;
    else if (strcmp(owner_name, "none")) {
        printf("[OOM][usage] owner must be perm|temp|none\n");
        return 3;
    }
    if (target && fail_at > 0 && !bake_phase) oom_arm_fresh(target, fail_at);

    /* --- base font ------------------------------------------------- */
    if (!strcmp(scenario, "plain") || !strcmp(scenario, "merge1") ||
        !strcmp(scenario, "merge2") || !strcmp(scenario, "reload")) {
        struct nk_font *f;
        before = snapshot(&atlas);
        { struct nk_font_config cfg = cfg_for(13.0f, range_latin, 0);
          f = nk_font_atlas_add_default(&atlas, 13.0f, &cfg); }
        st = snapshot(&atlas);
        describe("after base add", st);
        if (f) {
            snprintf(where, sizeof(where), "base add (perm#%ld temp#%ld)",
                OWN_PERM->fresh_seen, OWN_TEMP->fresh_seen);
            OOM_CHECK(st.font_num == 1 && st.top_len == 1 && st.ring_sum == 1 && st.fonts_len == 1,
                "base add: exactly one config, one ring entry, one font, font_num == 1");
        } else {
            failed_add = 1;
            snprintf(where, sizeof(where), "base add failed (perm#%ld temp#%ld)",
                OWN_PERM->fresh_seen, OWN_TEMP->fresh_seen);
            check_unchanged(before, st, where);
        }
        check_baker_invariant(&atlas, st, where);
    }

    /* --- merge phases ---------------------------------------------- */
    {
        int merges = !strcmp(scenario, "merge1") ? 1 : (!strcmp(scenario, "merge2") ? 2 : 0);
        int m;
        for (m = 0; m < merges && !failed_add; m++) {
            struct nk_font_config cfg = cfg_for(13.0f, m == 0 ? range_latin1 : range_greek, 1);
            before = snapshot(&atlas);
            (void)nk_font_atlas_add_default(&atlas, 13.0f, &cfg);
            st = snapshot(&atlas);
            snprintf(where, sizeof(where), "merge#%d", m + 1);
            describe(where, st);
            if (atlas.font_num == before.font_num) {
                failed_add = 1;
                check_unchanged(before, st, where);
            } else {
                OOM_CHECK(st.fonts_len == before.fonts_len,
                    "merge add: no new entry in atlas->fonts");
                OOM_CHECK(st.top_len == before.top_len,
                    "merge add: no new top-level config (merged configs live in the ring only)");
                OOM_CHECK(st.ring_sum == before.ring_sum + 1,
                    "merge add: the base font's ring grew by exactly one");
            }
            check_baker_invariant(&atlas, st, where);
        }
    }

    /* --- re-open after a failure: structure has to be usable again -- */
    if (failed_add) {
        struct nk_font *f;
        struct nk_font_config cfg = cfg_for(15.0f, range_latin, 0);
        before = snapshot(&atlas);
        f = nk_font_atlas_add_default(&atlas, 15.0f, &cfg);
        st = snapshot(&atlas);
        describe("reopen after failure", st);
        OOM_CHECK(f != 0, "after an allocation failure a new add() succeeds again");
        OOM_CHECK(st.font_num == before.font_num + 1 && st.top_len == before.top_len + 1 &&
                  st.ring_sum == before.ring_sum + 1 && st.fonts_len == before.fonts_len + 1,
            "re-opened add() links config+font+font_num consistently");
        check_baker_invariant(&atlas, st, "after re-open");
    }

    /* --- bake / end / clear ---------------------------------------- */
    if (bake_phase) {
        struct nk_font_config cfg = cfg_for(13.0f, range_latin, 0);
        nk_font_atlas_add_default(&atlas, 13.0f, &cfg);
        st = snapshot(&atlas);
        describe("bake: baseline add", st);
        check_baker_invariant(&atlas, st, "bake: baseline");
        OOM_CHECK(st.font_num == 1, "bake scenario: the un-injected add() succeeded");
        if (target && fail_at > 0) oom_arm_fresh(target, fail_at);
    }

    pixel = nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
    {
        char m[192];
        snprintf(m, sizeof(m), "nk_font_atlas_bake(): either returns an image or, under an injected "
            "failure, NULL with fully cleaned-up state (pixel=%p w=%d h=%d font_num=%d)",
            pixel, w, h, atlas.font_num);
        OOM_CHECK(pixel != 0 || fail_at > 0, m);
        snprintf(m, sizeof(m),
            "bake failure must clear atlas->glyphs/atlas->pixel so clear() cannot double free "
            "(glyphs=%p pixel=%p)", (void*)atlas.glyphs, (void*)atlas.pixel);
        if (!pixel) OOM_CHECK(atlas.glyphs == 0 && atlas.pixel == 0, m);
    }
    printf("[OOM][BAKE] pixel=%p w=%d h=%d glyph_count=%d font_num=%d perm_fresh=%ld\n",
        pixel, w, h, atlas.glyph_count, atlas.font_num, OWN_PERM->fresh);

    if (pixel) {
        nk_font_atlas_end(&atlas, nk_handle_id(7), &tex_null);
        OOM_CHECK(atlas.pixel == 0 && atlas.tex_width == 0 && atlas.tex_height == 0,
            "nk_font_atlas_end(): transient pixel image is released and zeroed");
        OOM_CHECK(tex_null.texture.id == 7,
            "nk_font_atlas_end(): tex_null carries the caller's texture handle");
    }

    nk_font_atlas_clear(&atlas);
    printf("[OOM][CLEAR] perm calls=%ld frees=%ld live=%ld | temp calls=%ld frees=%ld live=%ld\n",
        OWN_PERM->calls, OWN_PERM->frees, OWN_PERM->live,
        OWN_TEMP->calls, OWN_TEMP->frees, OWN_TEMP->live);
    {
        char m[128];
        snprintf(m, sizeof(m), "nk_font_atlas_clear(): released every permanent block (live=%ld)",
            OWN_PERM->live);
        OOM_CHECK(OWN_PERM->live == 0, m);
        snprintf(m, sizeof(m), "nk_font_atlas_clear(): released every transient block (live=%ld)",
            OWN_TEMP->live);
        OOM_CHECK(OWN_TEMP->live == 0, m);
    }
    /* --- reload: a second load/rebuild cycle on the same atlas object ---------- */
    if (!strcmp(scenario, "reload")) {
        struct nk_font *f2;
        struct nk_font_config cfg2 = cfg_for(13.0f, range_latin, 0);
        const void *pixel2;
        int w2 = 0, h2 = 0;
        char m[192];

        /* nk_font_atlas_clear() ends with nk_zero_struct(*atlas) - identical in
         * vendor/Nuklear/nuklear.h - so after a clear the atlas holds no allocator
         * any more and a new load cycle has to be initialised first, which is what
         * every backend does (nk_sdl3_font_stash_begin -> nk_font_atlas_init_default). */
        { struct nk_allocator ap = oom_allocator(OWN_PERM);
          struct nk_allocator at = oom_allocator(OWN_TEMP);
          nk_font_atlas_init_custom(&atlas, &ap, &at); }
        nk_font_atlas_begin(&atlas);
        /* Arming happens after init+begin, exactly as in the first cycle, so
         * fail_at=N selects the same allocation of the load phase in both cycles. */
        if (target && fail_at > 0) oom_arm_fresh(target, fail_at);
        before = snapshot(&atlas);
        f2 = nk_font_atlas_add_default(&atlas, 13.0f, &cfg2);
        st = snapshot(&atlas);
        describe("reload: second cycle add", st);
        if (f2) {
            OOM_CHECK(st.font_num == 1 && st.top_len == 1 && st.ring_sum == 1 && st.fonts_len == 1,
                "reload: a re-initialised atlas starts its cycle from an empty state");
            /* font->handle is only filled by nk_font_bake(), so after add() the
             * verifiable links are the atlas list and the config ring. */
            OOM_CHECK(atlas.fonts == f2 && f2->config != 0 &&
                      f2->config->font == &f2->info,
                "reload: the published font is the head of the atlas list and owns its config");
        } else {
            check_unchanged(before, st, "reload: second cycle add failed");
            OOM_CHECK(st.font_num == 0 && st.top_len == 0 && st.ring_sum == 0 &&
                      st.fonts_len == 0,
                "reload: an injected failure keeps the fresh atlas completely empty");
        }
        pixel2 = nk_font_atlas_bake(&atlas, &w2, &h2, NK_FONT_ATLAS_RGBA32);
        snprintf(m, sizeof(m), "reload: bake returns an image or NULL with cleaned state "
            "(pixel=%p w=%d h=%d)", pixel2, w2, h2);
        OOM_CHECK(pixel2 != 0 || fail_at > 0, m);
        if (!pixel2) {
            snprintf(m, sizeof(m), "reload: a failed bake leaves glyphs/pixel unset "
                "(glyphs=%p pixel=%p)", (void*)atlas.glyphs, (void*)atlas.pixel);
            OOM_CHECK(atlas.glyphs == 0 && atlas.pixel == 0, m);
        }
        if (pixel2 && f2) {
            OOM_CHECK(f2->handle.width != 0 && f2->handle.query != 0 &&
                      f2->handle.height > 0 && f2->handle.userdata.ptr == f2,
                "reload: after bake the font exposes a usable user-font handle");
        }
        if (pixel2) {
            nk_font_atlas_end(&atlas, nk_handle_id(9), &tex_null);
            OOM_CHECK(atlas.pixel == 0 && atlas.tex_width == 0 && atlas.tex_height == 0,
                "reload: nk_font_atlas_end() released the transient image");
        }
        nk_font_atlas_clear(&atlas);
        snprintf(m, sizeof(m), "reload: both cycles released everything (perm live=%ld temp live=%ld)",
            OWN_PERM->live, OWN_TEMP->live);
        OOM_CHECK(OWN_PERM->live == 0 && OWN_TEMP->live == 0, m);
    }

    oom_finish(scenario, fail_at);
    return 0;
}
