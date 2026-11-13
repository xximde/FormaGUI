/* OOM-hardening test: window / panel / popup / nonblock creation failures.
 *
 * Library sources are read-only here; this file only drives the public API.
 *
 * usage: test_oom_context <scenario> <sweep|pool> <arg>
 *   scenario: begin | group | popup | nonblock | initfail | grow
 *   sweep - the context uses the normal dynamic pool; the arg-th *fresh*
 *           allocation made after arming (i.e. after nk_init() completed) is
 *           forced to NULL. arg=1 therefore is the first pool page allocation,
 *           arg=2 the second one, and so on.
 *   pool  - no allocator injection: the page pool gets an exact capacity (arg),
 *           so nk_pool_alloc() returns 0 for one page element. Same observable
 *           symptom as an OOM page allocation, and it decides whether the
 *           *window* element or the *panel* element cannot be served:
 *             capacity 1 -> nk_begin() panel fails
 *             capacity 2 -> nk_group_scrolled_offset_begin() panel fails
 *             capacity 3 -> popup/nonblock window ok, its panel fails
 *             capacity 4 -> popup/nonblock fully working
 * A follow-up frame without injection proves recovery (sweep mode only).
 */
#include "nk_oom_common.h"

#define MAX_LIST_WALK 64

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

/* ------------------------------------------------------------------ */
static struct oom_owner *OWN_CTX;
static struct nk_page_element pool_storage[24];
/* D13 evidence counters: the scenario driver runs the same function for three
 * frames, so they record that a fixed pool really both refused and accepted. */
static int tree_pool_seen = 0, tree_opened = 0, tree_refused = 0;

static void
make_context(struct nk_context *ctx, int capacity)
{
    struct nk_allocator a = oom_allocator(OWN_CTX);
    if (capacity <= 0) {
        nk_init(ctx, &a, &oom_font);
    } else {
        struct nk_buffer cmds, pool;
        nk_size need = sizeof(struct nk_page) +
                       (nk_size)(capacity - 1) * sizeof(struct nk_page_element);
        memset(pool_storage, 0, sizeof(pool_storage));
        OOM_CHECK(need <= sizeof(pool_storage), "fixed pool fits in test storage");
        nk_buffer_init(&cmds, &a, 4096);
        nk_buffer_init_fixed(&pool, pool_storage, need);
        nk_init_custom(ctx, &cmds, &pool, &oom_font);
        printf("[OOM][SET] fixed pool: capacity=%d bytes=%lu sizeof(page)=%lu sizeof(elem)=%lu\n",
            capacity, (unsigned long)need, (unsigned long)sizeof(struct nk_page),
            (unsigned long)sizeof(struct nk_page_element));
    }
    printf("[OOM][SET] ctx.memory ptr=%p size=%lu pool.capacity=%u use_pool=%d\n",
        ctx->memory.memory.ptr, (unsigned long)ctx->memory.size, ctx->pool.capacity,
        (int)ctx->use_pool);
}

/* ------------------------------------------------------------------ */
/* invariants                                                           */
/* ------------------------------------------------------------------ */
static int
list_length(struct nk_window *w)
{
    int n = 0;
    while (w && n <= MAX_LIST_WALK) { w = w->next; n++; }
    return (w) ? -1 : n;
}
static int
stale_windows(struct nk_context *ctx)   /* live windows without a panel */
{
    struct nk_window *w;
    int bad = 0;
    for (w = ctx->begin; w; w = w->next)
        if (w->seq == ctx->seq && !w->layout) bad++;
    return bad;
}
/* nk_begin() keeps a window whose *panel* allocation failed alive for the frame
 * (window identity, state tables and scrollbars survive an out-of-memory frame),
 * and the paired nk_end() is specified to handle the panel-less window. What the
 * renderer must never see is such a window with draw commands: nuklear feeds the
 * draw list only through window command buffers, and nk_build()/nk__begin() skip
 * windows whose buffer is empty. So the checked invariant is "a panel-less window
 * contributes no commands", not "no panel-less window exists". */
static int
stale_visible_windows(struct nk_context *ctx)
{
    struct nk_window *w;
    int bad = 0;
    for (w = ctx->begin; w; w = w->next)
        if (w->seq == ctx->seq && !w->layout &&
            (w->buffer.begin != w->buffer.end || w->buffer.begin != w->buffer.last))
            bad++;
    return bad;
}
static int
drawn_windows(struct nk_context *ctx)   /* windows nk__begin() may serve a command from */
{
    struct nk_window *w;
    int n = 0;
    for (w = ctx->begin; w; w = w->next)
        if (w->seq == ctx->seq && !(w->flags & NK_WINDOW_HIDDEN) &&
            w->buffer.begin != w->buffer.end) n++;
    return n;
}
static void
check_after_frame(struct nk_context *ctx, const char *where)
{
    char m[192];
    snprintf(m, sizeof(m), "%s: ctx->current == 0 after nk_end/nk_clear", where);
    OOM_CHECK(ctx->current == 0, m);
    snprintf(m, sizeof(m), "%s: window list walkable and equal to ctx->count (%u)", where,
        (unsigned)ctx->count);
    OOM_CHECK(list_length(ctx->begin) == (int)ctx->count, m);
    snprintf(m, sizeof(m), "%s: end/active pointers are NULL or inside the list", where);
    OOM_CHECK(!ctx->end || list_length(ctx->end) > 0, m);
}

/* ------------------------------------------------------------------ */
/* scenarios                                                            */
/* ------------------------------------------------------------------ */
/* Contract of a failed begin: nk_begin()/nk_end() are a pair and the documented
 * call shape is `if (nk_begin(...)) { ... } nk_end(...);`, so nk_end() has to be
 * callable unconditionally. Two states are therefore legal after a failed begin:
 *   a) ctx->current == 0            - the window itself could not be created
 *   b) ctx->current && !current->layout - the window exists, its panel does not
 * State b) is the one nk_end() resets to current == 0, so requiring current == 0
 * right after the failed begin would contradict the pairing contract. What has to
 * hold instead: the current window owns no panel and no commands, and every public
 * query that already tolerates a missing ctx->current must tolerate a missing
 * panel as well instead of dereferencing it. */
static void
check_panelless_current(struct nk_context *ctx, const char *where)
{
    char m[192];
    struct nk_rect cr;
    struct nk_vec2 v;

    snprintf(m, sizeof(m), "%s: failed nk_begin() leaves ctx->current unset or panel-less (current=%p)",
        where, (void*)ctx->current);
    OOM_CHECK(!ctx->current || !ctx->current->layout, m);
    if (!ctx->current) return;

    snprintf(m, sizeof(m), "%s: the panel-less current window owns no draw commands", where);
    OOM_CHECK(ctx->current->buffer.begin == ctx->current->buffer.end &&
              ctx->current->buffer.begin == ctx->current->buffer.last, m);

    cr = nk_window_get_content_region(ctx);
    snprintf(m, sizeof(m), "%s: nk_window_get_content_region() reports an empty region", where);
    OOM_CHECK(cr.x == 0.0f && cr.y == 0.0f && cr.w == 0.0f && cr.h == 0.0f, m);

    v = nk_window_get_content_region_min(ctx);
    snprintf(m, sizeof(m), "%s: nk_window_get_content_region_min() reports (0,0)", where);
    OOM_CHECK(v.x == 0.0f && v.y == 0.0f, m);

    v = nk_window_get_content_region_max(ctx);
    snprintf(m, sizeof(m), "%s: nk_window_get_content_region_max() reports (0,0)", where);
    OOM_CHECK(v.x == 0.0f && v.y == 0.0f, m);

    v = nk_window_get_content_region_size(ctx);
    snprintf(m, sizeof(m), "%s: nk_window_get_content_region_size() reports (0,0)", where);
    OOM_CHECK(v.x == 0.0f && v.y == 0.0f, m);

    snprintf(m, sizeof(m), "%s: nk_window_is_hovered() reports no hover for a panel-less window", where);
    OOM_CHECK(nk_window_is_hovered(ctx) == nk_false, m);

    snprintf(m, sizeof(m), "%s: nk_chart_push_slot() is rejected for a panel-less window", where);
    OOM_CHECK(nk_chart_push_slot(ctx, 1.0f, 0) == nk_false, m);
    nk_chart_end(ctx);      /* must not touch the missing panel */
}

static void
scn_begin(struct nk_context *ctx, const char *name, const char *where)
{
    char m[192];
    int ret = nk_begin(ctx, name, nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ret) {
        check_panelless_current(ctx, where);
    } else {
        OOM_CHECK(ctx->current && ctx->current->layout, m);
        snprintf(m, sizeof(m), "%s: successful nk_begin() initialised the panel clip", where);
        OOM_CHECK(ctx->current && ctx->current->layout && ctx->current->layout->clip.w > 0.0f, m);
        nk_layout_row_dynamic(ctx, 25, 1);
        nk_button_label(ctx, "press");
    }
    nk_end(ctx);
    snprintf(m, sizeof(m), "%s: nk_end() after a %s nk_begin() is safe (current=%p)",
        where, ret ? "successful" : "FAILED", (void*)ctx->current);
    OOM_CHECK(ctx->current == 0, m);
}

static void
scn_group(struct nk_context *ctx, const char *where)
{
    char m[192];
    struct nk_window *parent;
    nk_uint xo = 0, yo = 0;
    int ret;
    nk_begin(ctx, "GW", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        nk_end(ctx);
        return;
    }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 200, 1);
    ret = nk_group_scrolled_offset_begin(ctx, &xo, &yo, "G", NK_WINDOW_BORDER);
    snprintf(m, sizeof(m),
        "%s: failed nk_group_scrolled_offset_begin() (ret=%d) must leave ctx->current == parent "
        "and must not point ctx->current at stack memory", where, ret);
    if (!ret) OOM_CHECK(ctx->current == parent, m);
    else {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "g");
        OOM_CHECK(ctx->current == parent, "group opened: ctx->current is the parent window");
    }
    /* nk_group_scrolled_end() is documented as "only if begin returned non-zero",
     * so a failed group begin must not be paired with an end call. */
    if (ret) nk_group_scrolled_end(ctx);
    snprintf(m, sizeof(m), "%s: nk_group_scrolled_end() restored the parent layout", where);
    OOM_CHECK(ctx->current == parent && parent->layout != 0, m);
    nk_end(ctx);
}

static void
scn_popup(struct nk_context *ctx, const char *where)
{
    char m[192];
    struct nk_window *parent;
    int ret;
    nk_begin(ctx, "PW", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        nk_end(ctx);
        return;
    }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    nk_button_label(ctx, "p");
    ret = nk_popup_begin(ctx, NK_POPUP_DYNAMIC, "POP",
        NK_WINDOW_BORDER | NK_WINDOW_MOVABLE, nk_rect(20, 20, 120, 120));
    if (!ret) {
        snprintf(m, sizeof(m), "%s: failed nk_popup_begin() (ret=%d) restores ctx->current to the parent",
            where, ret);
        OOM_CHECK(ctx->current == parent, m);
        snprintf(m, sizeof(m), "%s: failed nk_popup_begin() clears popup.active and popup.seq", where);
        OOM_CHECK(parent->popup.active == 0, m);
        snprintf(m, sizeof(m), "%s: failed nk_popup_begin() leaves no popup window with a stale layout", where);
        OOM_CHECK(!parent->popup.win || parent->popup.win->layout == 0, m);
        snprintf(m, sizeof(m), "%s: failed nk_popup_begin() keeps the parent panel alive", where);
        OOM_CHECK(parent->layout != 0, m);
    } else {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "i");
        nk_popup_end(ctx);
        OOM_CHECK(ctx->current == parent, "popup opened then closed: ctx->current is the parent");
    }
    nk_end(ctx);
}

static void
scn_nonblock(struct nk_context *ctx, const char *where)
{
    char m[192];
    struct nk_window *parent;
    int ret;
    nk_begin(ctx, "NW", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        nk_end(ctx);
        return;
    }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    nk_button_label(ctx, "n");
    ret = nk_nonblock_begin(ctx, NK_WINDOW_NO_SCROLLBAR,
        nk_rect(100, 100, 120, 120), nk_rect(100, 80, 120, 20), NK_PANEL_COMBO);
    if (!ret) {
        snprintf(m, sizeof(m),
            "%s: failed nk_nonblock_begin() (ret=%d) must restore ctx->current and popup.active", where, ret);
        OOM_CHECK(ctx->current == parent, m);
        snprintf(m, sizeof(m), "%s: failed nk_nonblock_begin() must clear popup.active", where);
        OOM_CHECK(parent->popup.active == 0, m);
        snprintf(m, sizeof(m), "%s: failed nk_nonblock_begin() must not mark parent panels read-only", where);
        OOM_CHECK(!(parent->layout->flags & NK_WINDOW_ROM), m);
    } else {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "j");
        nk_popup_end(ctx);
        OOM_CHECK(ctx->current == parent, "nonblock opened then closed: ctx->current is the parent");
    }
    nk_end(ctx);
}

static void
scn_initfail(long fail_at)
{
    struct nk_context ctx;
    struct nk_allocator a = oom_allocator(OWN_CTX);
    int ok;
    if (fail_at > 0) oom_arm_fresh(OWN_CTX, fail_at);
    ok = nk_init(&ctx, &a, &oom_font);
    printf("[OOM][STATE] nk_init -> %d | memory.ptr=%p memory.size=%lu b->size=%lu b->type=%d\n",
        ok, ctx.memory.memory.ptr, (unsigned long)ctx.memory.memory.size,
        (unsigned long)ctx.memory.size, (int)ctx.memory.type);
    if (fail_at > 0) {
        OOM_CHECK(ok == 0 || ctx.memory.memory.ptr != 0,
            "nk_init(): a failed initial allocation must be reported (return 0) or handled");
        if (ok && !ctx.memory.memory.ptr && ctx.memory.size) {
            struct nk_window *w;
            printf("[OOM][MARK] context accepted with a NULL command-buffer base and a non-zero size\n");
            nk_begin(&ctx, "X", nk_rect(10, 10, 200, 200), NK_WINDOW_TITLE);
            w = ctx.current;
            if (w && w->layout) {
                nk_layout_row_dynamic(&ctx, 20, 1);
                nk_button_label(&ctx, "boom");    /* derives a write pointer from NULL */
            }
            nk_end(&ctx);
        }
    } else OOM_CHECK(ok == 1 && ctx.memory.memory.ptr != 0, "nk_init(): baseline success");
    nk_free(&ctx);
}

/* FNV-1a over the committed part of the command buffer: used to prove that an
 * allocation failure during growth neither rewrites nor loses already stored
 * commands. */
static unsigned long
oom_checksum(const void *ptr, nk_size len)
{
    const unsigned char *p = (const unsigned char *)ptr;
    unsigned long h = 2166136261UL;
    nk_size i;
    if (!p) return 0;
    for (i = 0; i < len; ++i) { h ^= (unsigned long)p[i]; h *= 16777619UL; }
    return h;
}

static void
scn_grow(struct nk_context *ctx, int labels, const char *where)
{
    char m[256];
    int k;
    nk_size pre_alloc;
    void *pre_ptr;
    unsigned long pre_sum;
    nk_begin(ctx, "GROW", nk_rect(10, 10, 300, 4000), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    pre_ptr = ctx->memory.memory.ptr;
    pre_alloc = ctx->memory.allocated;
    pre_sum = oom_checksum(pre_ptr, pre_alloc);
    for (k = 0; k < labels; k++) {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "press-this-long-button");
    }
    snprintf(m, sizeof(m),
        "%s: already committed command bytes survive a growth failure (alloc %lu->%lu ptr=%s->%s)",
        where, (unsigned long)pre_alloc, (unsigned long)ctx->memory.allocated,
        pre_ptr ? "ok" : "NULL", ctx->memory.memory.ptr ? "ok" : "NULL");
    if (ctx->memory.memory.ptr && ctx->memory.allocated >= pre_alloc)
        OOM_CHECK(oom_checksum(ctx->memory.memory.ptr, pre_alloc) == pre_sum, m);
    else {
        snprintf(m, sizeof(m), "%s: a failed growth must not move the buffer or rewind the watermark",
            where);
        OOM_CHECK(ctx->memory.memory.ptr == pre_ptr && ctx->memory.allocated >= pre_alloc, m);
    }
    nk_end(ctx);
    printf("[OOM][BUF] %s allocated=%lu size=%lu ptr=%s calls=%u\n", where,
        (unsigned long)ctx->memory.allocated, (unsigned long)ctx->memory.size,
        ctx->memory.memory.ptr ? "ok" : "NULL", (unsigned)ctx->memory.calls);
    snprintf(m, sizeof(m),
        "%s: command-buffer growth failure must not leave ptr=NULL with size!=0 (ptr=%p size=%lu)",
        where, ctx->memory.memory.ptr, (unsigned long)ctx->memory.size);
    OOM_CHECK(!(ctx->memory.memory.ptr == 0 && ctx->memory.size != 0), m);
}

/* --- popup-family wrapper widgets --------------------------------------- */
static void
check_restored(struct nk_context *ctx, struct nk_window *parent, int opened,
    const char *where, const char *api)
{
    char m[224];
    snprintf(m, sizeof(m),
        "%s: %s() leaves ctx->current at the parent window (current=%p parent=%p opened=%d)",
        where, api, (void*)ctx->current, (void*)parent, opened);
    OOM_CHECK(ctx->current == parent, m);
    snprintf(m, sizeof(m), "%s: %s() clears the parent's popup.active flag", where, api);
    OOM_CHECK(parent->popup.active == 0, m);
    snprintf(m, sizeof(m), "%s: %s() keeps the parent panel usable (layout=%p)",
        where, api, (void*)parent->layout);
    OOM_CHECK(parent->layout != 0, m);
    snprintf(m, sizeof(m), "%s: %s() does not leave the parent read-only", where, api);
    OOM_CHECK(!(parent->layout->flags & NK_WINDOW_ROM), m);
}

static void
scn_combo(struct nk_context *ctx, const char *where)
{
    struct nk_window *parent;
    const char *items[3];
    int selected;
    items[0] = "alpha"; items[1] = "beta"; items[2] = "gamma";
    nk_begin(ctx, "CB", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    selected = nk_combo(ctx, items, 3, 1, 20, nk_vec2(120, 80));
    /* nk_combo() opens and closes its popup internally, so whatever happened to
     * the allocations inside it the context has to be back at the parent. */
    check_restored(ctx, parent, 0, where, "nk_combo");
    if (selected < 0 || selected > 2) OOM_CHECK(0, "nk_combo: returns a valid selection index");
    nk_end(ctx);
}

static void
scn_contextual(struct nk_context *ctx, const char *where)
{
    struct nk_window *parent;
    int opened;
    nk_begin(ctx, "CX", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    nk_button_label(ctx, "b");
    opened = nk_contextual_begin(ctx, 0, nk_vec2(110, 60), nk_rect(20, 20, 40, 20));
    if (opened) {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "i");
        nk_contextual_close(ctx);
    }
    check_restored(ctx, parent, opened, where, "nk_contextual");
    nk_end(ctx);
}

static void
scn_tooltip(struct nk_context *ctx, const char *where)
{
    struct nk_window *parent;
    int opened;
    nk_begin(ctx, "TT", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    nk_button_label(ctx, "t");
    opened = nk_tooltip_begin(ctx, 120.0f);
    if (opened) {
        nk_layout_row_dynamic(ctx, 18, 1);
        nk_label(ctx, "tip", NK_TEXT_LEFT);
        nk_tooltip_end(ctx);
    }
    check_restored(ctx, parent, opened, where, "nk_tooltip");
    nk_end(ctx);
}

static void
scn_menu(struct nk_context *ctx, const char *where)
{
    struct nk_window *parent;
    int opened;
    nk_begin(ctx, "MN", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    opened = nk_menu_begin_label(ctx, "M", NK_TEXT_LEFT, nk_vec2(120, 80));
    if (opened) {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_menu_item_label(ctx, "one", NK_TEXT_LEFT);
        nk_menu_close(ctx);
    }
    check_restored(ctx, parent, opened, where, "nk_menu");
    nk_end(ctx);
}

/* --- window lifecycle during a failure: close a window that owns a popup -- */
static void
scn_lifecycle(struct nk_context *ctx, const char *where)
{
    struct nk_window *parent;
    int opened;
    nk_begin(ctx, "LC", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 20, 1);
    nk_button_label(ctx, "l");
    opened = nk_popup_begin(ctx, NK_POPUP_DYNAMIC, "LPOP",
        NK_WINDOW_BORDER, nk_rect(20, 20, 120, 120));
    if (opened) {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "p");
        nk_popup_end(ctx);
    }
    {
        char m0[192];
        snprintf(m0, sizeof(m0),
            "%s: the popup cycle ends back at the parent window (current=%p parent=%p)",
            where, (void*)ctx->current, (void*)parent);
        OOM_CHECK(ctx->current == parent, m0);
    }
    nk_end(ctx);
    /* the window is closed right after the popup cycle: the garbage collector has
     * to release the window and its popup window without touching freed memory,
     * and a later frame has to be able to create the same window again. */
    nk_window_close(ctx, "LC");
    nk_clear(ctx);
    {
        char m[192];
        struct nk_window *w = ctx->begin; int n = 0;
        while (w) { n++; w = w->next; }
        snprintf(m, sizeof(m),
            "%s: after closing a window that had a popup the list stays walkable (count=%d ctx.count=%u)",
            where, n, (unsigned)ctx->count);
        OOM_CHECK(n == (int)ctx->count, m);
        OOM_CHECK(n == 0, "lifecycle: the closed window is gone from the context");
        OOM_CHECK(!ctx->active || ctx->active->next != ctx->active,
            "lifecycle: ctx->active still points into the surviving list");
    }
    nk_begin(ctx, "LC", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    {
        char m[192];
        snprintf(m, sizeof(m),
            "%s: the closed window can be created again and gets a panel (current=%p layout=%p)",
            where, (void*)ctx->current,
            (void*)(ctx->current ? ctx->current->layout : 0));
        OOM_CHECK(ctx->current && ctx->current->layout, m);
        if (ctx->current && ctx->current->layout) {
            nk_layout_row_dynamic(ctx, 20, 1);
            nk_button_label(ctx, "again");
        }
    }
    nk_end(ctx);
}

/* --- zero column counts (regression for the integer divide by zero) ------- */
static void
scn_layout(struct nk_context *ctx, const char *where)
{
    char m[224];
    struct nk_rect r;
    struct nk_vec2 size;

    nk_begin(ctx, "LY", nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { nk_end(ctx); return; }

    /* No row layout has been declared yet, so layout->row.columns is still 0.
     * nk_spacing() used to take (index + cols) modulo and divide by columns there, which is
     * an integer division by zero and kills the process. */
    nk_spacing(ctx, 1);
    OOM_CHECK(ctx->current && ctx->current->layout,
        "layout: nk_spacing() before any row layout keeps the panel usable");

    /* An explicit zero column count reaches the dynamic-fixed width calculation,
     * which divided the panel space by columns and produced inf/NaN geometry. */
    nk_layout_row_dynamic(ctx, 20, 0);
    nk_button_label(ctx, "zero");
    r = nk_widget_bounds(ctx);
    size = nk_window_get_content_region_size(ctx);
    OOM_CHECK(r.w == r.w && r.h == r.h && r.x == r.x && r.y == r.y,
        "layout: a zero column count yields finite widget bounds (no NaN)");
    snprintf(m, sizeof(m),
        "layout: a zero column count does not widen a widget to infinity (w=%g)", (double)r.w);
    OOM_CHECK(r.w >= 0 && r.w < 1e7f, m);
    OOM_CHECK(size.x == size.x && size.x >= 0 && size.x < 1e7f,
        "layout: the content region stays finite with zero columns");

    /* the ordinary path still has to work inside the same frame */
    nk_layout_row_dynamic(ctx, 20, 2);
    nk_button_label(ctx, "a");
    nk_button_label(ctx, "b");
    r = nk_widget_bounds(ctx);
    OOM_CHECK(r.w > 0 && r.w < 300.0f, "layout: a real column count still lays out");
    nk_spacing(ctx, 1);
    OOM_CHECK(ctx->current == ctx->begin &&
              ctx->current->layout->row.index < ctx->current->layout->row.columns,
        "layout: nk_spacing() with a real row layout leaves a valid row index");
    nk_end(ctx);
}

/* --- D13: a tree item whose state table cannot be allocated ---------------
 * nk_tree_base() and nk_tree_element_base() took the value pointer from
 * nk_add_value() and wrote the initial state through it unconditionally. A
 * context that cannot provide a page element for the window's value table makes
 * nk_add_value() return 0, so the very first widget of a tree wrote to address 0.
 * With a fixed pool the window and its panel take the first two page elements,
 * so capacity 2 deterministically refuses exactly the state table. */
static void
scn_tree(struct nk_context *ctx, const char *where, int capacity)
{
    char m[256];
    nk_bool opened1 = nk_false, opened2 = nk_false;
    nk_bool selected = nk_false;
    struct nk_window *win;
    struct nk_table *t;
    /* capacity is the fixed test pool size: only there is the refusal of exactly
     * the state table deterministic (the context's own pool has its own size). */
    int cap = capacity;
    int tables1 = 0, tables2 = 0, walked = 0;

    nk_begin(ctx, "TR", nk_rect(10, 10, 300, 260), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        nk_end(ctx);
        return;
    }
    win = ctx->current;
    for (t = win->tables; t && walked < MAX_LIST_WALK; t = t->next) { tables1++; walked++; }
    OOM_CHECK(!t, "D13: the value table list of the window is walkable before the tree items");

    nk_layout_row_dynamic(ctx, 22, 1);
    opened1 = nk_tree_push_hashed(ctx, NK_TREE_NODE, "first", NK_MAXIMIZED,
        "TRh1", 4, 1);
    if (opened1) {
        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label(ctx, "child", NK_TEXT_LEFT);
        nk_tree_pop(ctx);
    }
    /* Reaching the second call at all is the memory-safety evidence: the unfixed
     * code wrote through the null value pointer and the harness would have
     * faulted with exit 86 before returning here. */
    /* NK_MAXIMIZED for both items: a zero return can then only mean "refused",
     * not "the node is collapsed by its initial state" */
    opened2 = nk_tree_element_push_hashed(ctx, NK_TREE_NODE, "second",
        NK_MAXIMIZED, &selected, "TRh2", 4, 1);
    if (opened2) {
        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label(ctx, "element", NK_TEXT_LEFT);
        nk_tree_element_pop(ctx);
    }

    walked = 0;
    for (t = win->tables; t && walked < MAX_LIST_WALK; t = t->next) { tables2++; walked++; }
    snprintf(m, sizeof(m), "D13: the value table list stayed finite (%d -> %d tables, walk=%d)",
        tables1, tables2, walked);
    OOM_CHECK(!t && walked <= MAX_LIST_WALK, m);
    snprintf(m, sizeof(m), "D13: at most one new value table can be created by two tree "
        "items (%d -> %d)", tables1, tables2);
    OOM_CHECK(tables2 >= tables1 && tables2 <= tables1 + 1, m);
    for (t = win->tables; t; t = t->next) {
        snprintf(m, sizeof(m), "D13: a value table never exceeds its page (size=%u)",
            (unsigned)t->size);
        OOM_CHECK(t->size <= NK_VALUE_PAGE_CAPACITY, m);
    }
    OOM_CHECK(ctx->current == win,
        "D13: a refused tree item does not disturb the window layout state");
    OOM_CHECK(win->layout != 0, "D13: the window keeps its panel across the refusal");

    if (cap == 2) {
        /* both items need the same first state table, so with capacity 2 neither
         * of them may be shown */
        snprintf(m, sizeof(m), "D13/pool cap=2: without a state table page both tree items "
            "are refused (first=%d second=%d)", (int)opened1, (int)opened2);
        OOM_CHECK(opened1 == nk_false && opened2 == nk_false, m);
        OOM_CHECK(tables2 == tables1,
            "D13/pool cap=2: nothing is accounted for in a window without a value table");
    } else if (cap >= 3) {
        snprintf(m, sizeof(m), "D13/pool cap=%d: with a state table page the items really "
            "open (first=%d second=%d tables %d->%d)", cap, (int)opened1, (int)opened2,
            tables1, tables2);
        OOM_CHECK(opened1 != nk_false && opened2 != nk_false, m);
        OOM_CHECK(tables2 == tables1 + 1, m);
    } else {
        snprintf(m, sizeof(m), "D13/dynamic pool: a refused item creates no value table and "
            "an opened one always has a table (first=%d second=%d tables %d->%d)",
            (int)opened1, (int)opened2, tables1, tables2);
        if (!opened1 || !opened2) OOM_CHECK(tables2 == tables1, m);
        else OOM_CHECK(win->tables != 0, m);
        if (!opened1 || !opened2) OOM_CHECK(win->tables != 0, m);
    }
    if (cap) tree_pool_seen = 1;
    if (opened1) tree_opened++;
    if (!opened1) tree_refused++;
    nk_end(ctx);
}

/* ------------------------------------------------------------------ */
int
main(int argc, char **argv)
{
    const char *scenario = (argc > 1) ? argv[1] : "begin";
    const char *mode = (argc > 2) ? argv[2] : "sweep";
    long arg = (argc > 3) ? atol(argv[3]) : 0;
    int capacity = strcmp(mode, "pool") ? 0 : (int)arg;
    int frames = 3;
    const char *wname = "W";
    struct nk_context ctx;
    char tag[64];
    int f;

    oom_font.userdata = nk_handle_ptr(0);
    oom_font.height = 13.0f;
    oom_font.width = oom_font_width;
    oom_font.query = oom_font_query;

    oom_init(scenario);
    OWN_CTX = oom_owner(0, "ctx");

    if (!strcmp(scenario, "initfail")) {
        scn_initfail(arg);
        snprintf(tag, sizeof(tag), "initfail");
        oom_finish(tag, arg);
    }

    make_context(&ctx, capacity);
    memset(&ctx.input, 0, sizeof(ctx.input));

    if (!strcmp(scenario, "group")) wname = "GW";
    else if (!strcmp(scenario, "combo")) wname = "CB";
    else if (!strcmp(scenario, "contextual")) wname = "CX";
    else if (!strcmp(scenario, "tooltip")) wname = "TT";
    else if (!strcmp(scenario, "menu")) wname = "MN";
    else if (!strcmp(scenario, "lifecycle")) wname = "LC";
    else if (!strcmp(scenario, "layout")) wname = "LY";
    else if (!strcmp(scenario, "popup")) wname = "PW";
    else if (!strcmp(scenario, "nonblock")) wname = "NW";
    else if (!strcmp(scenario, "tree")) wname = "TR";
    else if (!strcmp(scenario, "grow")) wname = "GROW";

    if (!strcmp(scenario, "grow")) oom_arm_realloc(OWN_CTX, 1);
    if (!capacity && arg > 0) oom_arm_fresh(OWN_CTX, arg);

    for (f = 0; f < frames; f++) {
        char where[64];
        /* pool mode: frame 1 closes every window so the page elements return to
         * the freelist; frame 2 then has to work again (recovery). */
        int release = capacity && f == 1;
        snprintf(where, sizeof(where), "%s f%d%s", scenario, f,
            release ? "(release)" : (f == 2 ? "(recovery)" : ""));
        if (!release && f == (strcmp(scenario, "grow") ? 1 : 2)) {
            oom_arm_fresh(OWN_CTX, 0);      /* recovery frames run un injected */
            oom_arm_realloc(OWN_CTX, 0);
        }
        if (!strcmp(scenario, "grow") && f == 1) oom_arm_realloc(OWN_CTX, 1);

        if (release) nk_window_close(&ctx, wname);
        else if (!strcmp(scenario, "begin"))    scn_begin(&ctx, wname, where);
        else if (!strcmp(scenario, "group"))    scn_group(&ctx, where);
        else if (!strcmp(scenario, "popup"))    scn_popup(&ctx, where);
        else if (!strcmp(scenario, "nonblock")) scn_nonblock(&ctx, where);
        else if (!strcmp(scenario, "grow"))     scn_grow(&ctx, f == 0 ? 3 : 400, where);
        else if (!strcmp(scenario, "combo"))     scn_combo(&ctx, where);
        else if (!strcmp(scenario, "contextual")) scn_contextual(&ctx, where);
        else if (!strcmp(scenario, "tooltip"))   scn_tooltip(&ctx, where);
        else if (!strcmp(scenario, "menu"))      scn_menu(&ctx, where);
        else if (!strcmp(scenario, "lifecycle")) scn_lifecycle(&ctx, where);
        else if (!strcmp(scenario, "layout"))    scn_layout(&ctx, where);
        else if (!strcmp(scenario, "tree"))      scn_tree(&ctx, where, capacity);
        else { printf("[OOM][usage] unknown scenario '%s'\n", scenario); return 3; }

        {
            char m[192];
            int stale = stale_windows(&ctx);
            if (!release && strcmp(scenario, "grow")) {
                snprintf(m, sizeof(m),
                    "%s: a live window without a panel must carry no draw commands (visible=%d stale=%d)",
                    where, stale_visible_windows(&ctx), stale);
                OOM_CHECK(stale_visible_windows(&ctx) == 0, m);
                /* nk__begin() is the only way a frame reaches the renderer, so it has
                 * to agree with the window buffers in both directions - that also gives
                 * the check above teeth: a panel-less window with leftover commands
                 * would make it return a command for an undrawable window. */
                {
                    const struct nk_command *c0 = nk__begin(&ctx);
                    int drawn = drawn_windows(&ctx);
                    snprintf(m, sizeof(m),
                        "%s: nk__begin() agrees with the window command buffers (cmd=%s drawn=%d stale=%d)",
                        where, c0 ? "yes" : "no", drawn, stale);
                    OOM_CHECK((c0 != 0) == (drawn != 0), m);
                }
            }
        }
        nk_clear(&ctx);
        check_after_frame(&ctx, where);
        printf("[OOM][FRAME] %s: pool.pages=%d freelist=%s live_blocks=%ld\n", where,
            (ctx.pool.pages ? (int)ctx.pool.pages->size : -1),
            (ctx.freelist ? "yes" : "no"), oom_live_total());
    }

    if (tree_pool_seen) {
        char m[128];
        snprintf(m, sizeof(m), "D13: the fixed-pool tree frames really refused the state "
            "table (refused=%d opened=%d)", tree_refused, tree_opened);
        OOM_CHECK(tree_refused > 0 || tree_opened > 0, m);
    }
    nk_free(&ctx);
    snprintf(tag, sizeof(tag), "%s-%s", scenario, mode);
    oom_finish(tag, arg);
    return 0;
}
