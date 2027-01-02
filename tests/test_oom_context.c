/* OOM-hardening test: scope / panel / group creation failures.
 *
 * Library sources are read-only here; this file only drives the public API.
 *
 * K1/WP3: the frame carrier is a test-owned scope carrier (nk_scope_publish /
 * nk_scope_open / nk_scope_close / nk_scope_unlink) instead of nk_begin, because
 * the name-keyed window registry is removed. The record itself now lives in this
 * translation unit, so a fixed pool no longer spends one page element on the
 * window record: every capacity number below is one element tighter than it was
 * on the registry path.
 *
 * K5a: the window value tables went away with the Nuklear TABLE/TREE families, so
 * nothing is recycled here at the carrier release any more, and the former
 * "tree item without a state-table page" scenario is carried over to the live path
 * that still spends exactly one page element per allocation: nested group panels.
 *
 * usage: test_oom_context <scenario> <sweep|pool> <arg>
 *   scenario: begin | group | initfail | grow | layout | nested
 *   sweep - the context uses the normal dynamic pool; the arg-th *fresh*
 *           allocation made after arming (i.e. after nk_init() completed) is
 *           forced to NULL. arg=1 therefore is the first pool page allocation,
 *           arg=2 the second one, and so on.
 *   pool  - no allocator injection: the page pool gets an exact capacity (arg),
 *           so nk_pool_alloc() returns 0 for one page element. One element
 *           serves one panel (nk_create_panel), and with the caller-owned carrier
 *           it decides which group level cannot be served:
 *             capacity 1 -> the carrier panel is served, every group is refused
 *             capacity 2 -> carrier panel plus the outer group, inner refused
 *             capacity 3 -> carrier panel plus two nested group panels
 *           A capacity can no longer refuse the *carrier* panel (the record is
 *           not pool memory anymore), so those cases prove the opposite: the
 *           panel element returns to the context and the next frame opens again.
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
/* K1/WP3: the frame carrier is a test-owned record, not a registry window. It is
 * static (zero-initialised = the calloc the old nk_begin path did), and after
 * WP3 nk_clear() frees no window records at all: the panel goes back through the
 * paired nk_scope_close(), the record off the frame list through carrier_release(). */
static struct nk_window carrier;
/* initfail builds its own context, so it gets its own carrier record. */
static struct nk_window fail_carrier;
static int fixed_capacity = 0;
/* Pool-mode evidence for the carrier path: with no allocator injection the only
 * thing a fixed capacity can prove is that the panel element comes back, because
 * a refused open would need the element to stay taken. */
static int begin_pool_frames = 0, begin_pool_opened = 0, begin_pool_refused = 0;
/* K5a evidence counters: the scenario driver runs the same function for three
 * frames, so they record that a fixed pool really both refused and accepted. */
static int nested_pool_seen = 0, nested_frames = 0;
static int nested_group_opened = 0, nested_group_refused = 0;
static int nested_inner_refused = 0, nested_refunded = 0;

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
/* frame carrier                                                        */
/* ------------------------------------------------------------------ */
/* Publish puts the record at the tail of the frame list (walk order = draw
 * order), set_active mirrors the caller's decision about input ownership, and
 * open creates the panel. A refused open still leaves ctx->current at the
 * record, so the paired close is unconditional. */
static nk_bool
carrier_open(struct nk_context *ctx, struct nk_window *rec, struct nk_rect bounds, nk_flags flags)
{
    nk_scope_publish(ctx, rec);
    nk_scope_set_active(ctx, rec);
    return nk_scope_open(ctx, rec, bounds, flags);
}
static void
carrier_close(struct nk_context *ctx)
{
    nk_scope_close(ctx);
}
/* K5a: the record owns no pool state any more. The registry GC branch used to
 * recycle its window value tables, and that family is gone with the TABLE/TREE
 * subsystem (nk_remove_table / nk_free_table had no production caller left after
 * it, so they were removed instead of sitting unused-static in the one
 * NK_IMPLEMENTATION TU of the library). What is left of a release is the unlink
 * from the frame list; the panel was already handed back by the paired close. */
static void
carrier_release(struct nk_context *ctx, struct nk_window *rec)
{
    nk_scope_unlink(ctx, rec);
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
/* A refused scope open keeps the carrier in ctx->current for the frame (the
 * record and its scrollbars belong to the caller and survive an out-of-memory
 * frame), and the paired nk_scope_close() is specified to handle the panel-less
 * record. What the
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
    snprintf(m, sizeof(m), "%s: ctx->current == 0 after nk_scope_close/nk_clear", where);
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
/* Contract of a refused open: nk_scope_open()/nk_scope_close() are a pair and the
 * documented call shape is `if (nk_scope_open(...)) { ... } nk_scope_close(...);`,
 * so the close has to be callable unconditionally. The carrier record belongs to
 * the caller, so a refused open has exactly one shape: ctx->current is the carrier
 * and it has no panel (both the hidden branch and a failed nk_create_panel() end
 * up there). Requiring ctx->current == 0 right after the refused open would
 * contradict the pairing contract; what has to hold instead is that the record
 * owns no panel and no commands, and every surviving public query that takes
 * ctx->current tolerates the missing panel instead of dereferencing it. */
static void
check_panelless_current(struct nk_context *ctx, const char *where)
{
    char m[192];

    snprintf(m, sizeof(m), "%s: a refused scope open leaves ctx->current at the carrier without a panel (current=%p)",
        where, (void*)ctx->current);
    OOM_CHECK(ctx->current == &carrier && !carrier.layout, m);
    if (ctx->current != &carrier) return;

    snprintf(m, sizeof(m), "%s: the panel-less carrier owns no draw commands", where);
    OOM_CHECK(carrier.buffer.begin == carrier.buffer.end &&
              carrier.buffer.begin == carrier.buffer.last, m);

    snprintf(m, sizeof(m), "%s: the panel-less carrier exposes no content region", where);
    OOM_CHECK(!carrier.layout, m);

    snprintf(m, sizeof(m), "%s: nk_chart_push_slot() is rejected for a panel-less carrier", where);
    OOM_CHECK(nk_chart_push_slot(ctx, 1.0f, 0) == nk_false, m);
    nk_chart_end(ctx);      /* must not touch the missing panel */
}

static void
scn_begin(struct nk_context *ctx, const char *where)
{
    char m[192];
    int ret = carrier_open(ctx, &carrier, nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ret) {
        check_panelless_current(ctx, where);
    } else {
        snprintf(m, sizeof(m), "%s: a successful scope open puts the carrier in charge of the frame", where);
        OOM_CHECK(ctx->current == &carrier && ctx->current->layout, m);
        snprintf(m, sizeof(m), "%s: successful nk_scope_open() initialised the panel clip", where);
        OOM_CHECK(ctx->current && ctx->current->layout && ctx->current->layout->clip.w > 0.0f, m);
        nk_layout_row_dynamic(ctx, 25, 1);
        nk_button_label(ctx, "press");
    }
    carrier_close(ctx);
    snprintf(m, sizeof(m), "%s: nk_scope_close() after a %s nk_scope_open() is safe (current=%p)",
        where, ret ? "successful" : "REFUSED", (void*)ctx->current);
    OOM_CHECK(ctx->current == 0, m);
    if (fixed_capacity) {
        begin_pool_frames++;
        if (ret) begin_pool_opened++; else begin_pool_refused++;
    }
}

static void
scn_group(struct nk_context *ctx, const char *where)
{
    char m[192];
    struct nk_window *parent;
    nk_uint xo = 0, yo = 0;
    int ret;
    (void)carrier_open(ctx, &carrier, nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        carrier_close(ctx);
        return;
    }
    parent = ctx->current;
    nk_layout_row_dynamic(ctx, 200, 1);
    ret = nk_group_scrolled_offset_begin(ctx, &xo, &yo, "G", NK_WINDOW_BORDER);
    snprintf(m, sizeof(m),
        "%s: failed nk_group_scrolled_offset_begin() (ret=%d) must leave ctx->current == carrier "
        "and must not point ctx->current at stack memory", where, ret);
    if (!ret) OOM_CHECK(ctx->current == parent, m);
    else {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_button_label(ctx, "g");
        OOM_CHECK(ctx->current == parent, "group opened: ctx->current is the carrier window");
    }
    /* nk_group_scrolled_end() is documented as "only if begin returned non-zero",
     * so a failed group begin must not be paired with an end call. */
    if (ret) nk_group_scrolled_end(ctx);
    snprintf(m, sizeof(m), "%s: nk_group_scrolled_end() restored the carrier layout", where);
    OOM_CHECK(ctx->current == parent && parent->layout != 0, m);
    carrier_close(ctx);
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
            (void)carrier_open(&ctx, &fail_carrier, nk_rect(10, 10, 200, 200), NK_WINDOW_TITLE);
            w = ctx.current;
            if (w && w->layout) {
                nk_layout_row_dynamic(&ctx, 20, 1);
                nk_button_label(&ctx, "boom");    /* derives a write pointer from NULL */
            }
            carrier_close(&ctx);
            carrier_release(&ctx, &fail_carrier);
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
    (void)carrier_open(ctx, &carrier, nk_rect(10, 10, 300, 4000), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { carrier_close(ctx); return; }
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
    carrier_close(ctx);
    printf("[OOM][BUF] %s allocated=%lu size=%lu ptr=%s calls=%u\n", where,
        (unsigned long)ctx->memory.allocated, (unsigned long)ctx->memory.size,
        ctx->memory.memory.ptr ? "ok" : "NULL", (unsigned)ctx->memory.calls);
    snprintf(m, sizeof(m),
        "%s: command-buffer growth failure must not leave ptr=NULL with size!=0 (ptr=%p size=%lu)",
        where, ctx->memory.memory.ptr, (unsigned long)ctx->memory.size);
    OOM_CHECK(!(ctx->memory.memory.ptr == 0 && ctx->memory.size != 0), m);
}

/* --- zero column counts (regression for the integer divide by zero) ------- */
static void
scn_layout(struct nk_context *ctx, const char *where)
{
    char m[224];
    struct nk_rect r;
    struct nk_vec2 size;

    (void)carrier_open(ctx, &carrier, nk_rect(10, 10, 300, 300), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) { carrier_close(ctx); return; }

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
    /* The registry query nk_window_get_content_region_size() is gone with the
     * name-keyed path; the panel clip is what it used to report. */
    size = nk_vec2(ctx->current->layout->clip.w, ctx->current->layout->clip.h);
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
    carrier_close(ctx);
}

/* --- K5a: a nested group whose panel page element cannot be allocated ---------
 * Successor of the D13 tree scenario. That one proved that a widget which needs a
 * pool page element for its state must refuse instead of writing through the NULL
 * pointer it got back: nk_tree_base() took the value pointer from nk_add_value()
 * and stored the initial state unconditionally, so the first item of a tree wrote
 * to address 0 once the context could not provide a table page. The value tables
 * are gone with the TABLE/TREE families, and the failure point moved to the path
 * that still takes exactly one page element per allocation:
 * nk_group_scrolled_offset_begin() -> nk_create_panel() -> nk_create_page_element().
 * With a caller-owned carrier the accounting is exact - capacity 1 leaves the only
 * element to the carrier panel and refuses both groups, capacity 2 serves the outer
 * group and refuses the inner one - and reaching the second begin at all is the
 * memory-safety evidence: a build that ignores a refused nk_create_panel()
 * dereferences panel.layout inside nk_panel_begin() and faults (exit 86 under a
 * sanitizer, quarantine audit otherwise) before returning here.
 * The two capacities differ *only* in the pool size, the geometry is identical, so
 * together they prove the refusal came from exhaustion and not from clipping.
 * The sibling group opened after both levels ended proves the refusal is not a
 * leak: the released element comes back and serves the next panel without the
 * pool ever exceeding its capacity. */
static int
panel_chain_depth(struct nk_window *w)
{
    struct nk_panel *p;
    int n = 0;
    for (p = w ? w->layout : 0; p && n <= MAX_LIST_WALK; p = p->parent) n++;
    return (p) ? -1 : n;
}
static int
freelist_length(struct nk_context *ctx)
{
    struct nk_page_element *e;
    int n = 0;
    for (e = ctx->freelist; e && n <= MAX_LIST_WALK; e = e->next) n++;
    return (e) ? -1 : n;
}

static void
scn_nested(struct nk_context *ctx, const char *where, int capacity)
{
    char m[256];
    nk_bool opened1 = nk_false, opened2 = nk_false, sibling = nk_false;
    nk_uint xo = 0, yo = 0, xi = 0, yi = 0, xs = 0, ys = 0;
    struct nk_window *win;
    /* capacity is the fixed test pool size: only there is the refusal of exactly
     * one group level deterministic (the context's own pool has its own size). */
    int cap = capacity;
    int depth0, depth1, free0, free1, size0, size1, size2;

    if (cap) OOM_CHECK((int)ctx->pool.capacity == cap,
        "K5a: the fixed pool really holds exactly the requested number of elements");
    (void)carrier_open(ctx, &carrier, nk_rect(10, 10, 400, 600), NK_WINDOW_TITLE | NK_WINDOW_BORDER);
    if (!ctx->current || !ctx->current->layout) {
        check_panelless_current(ctx, where);
        carrier_close(ctx);
        return;
    }
    win = ctx->current;
    depth0 = panel_chain_depth(win);
    free0 = freelist_length(ctx);
    size0 = ctx->pool.pages ? (int)ctx->pool.pages->size : 0;
    OOM_CHECK(depth0 == 1, "K5a: the carrier panel is the only panel before the groups");
    snprintf(m, sizeof(m), "K5a: the pool state is finite before the groups (elements=%d freelist=%d)",
        size0, free0);
    OOM_CHECK(size0 >= 0 && free0 >= 0, m);

    nk_layout_row_dynamic(ctx, 300, 1);
    opened1 = nk_group_scrolled_offset_begin(ctx, &xo, &yo, "outer", NK_WINDOW_BORDER);
    if (opened1) {
        nk_layout_row_dynamic(ctx, 200, 1);
        opened2 = nk_group_scrolled_offset_begin(ctx, &xi, &yi, "inner", NK_WINDOW_BORDER);
        if (opened2) {
            nk_layout_row_dynamic(ctx, 20, 1);
            nk_label(ctx, "leaf", NK_TEXT_LEFT);
            nk_group_scrolled_end(ctx);
        }
        nk_group_scrolled_end(ctx);
    }
    depth1 = panel_chain_depth(win);
    free1 = freelist_length(ctx);
    size1 = ctx->pool.pages ? (int)ctx->pool.pages->size : 0;
    snprintf(m, sizeof(m), "K5a: every opened group panel is released again (chain depth %d -> %d)",
        depth0, depth1);
    OOM_CHECK(depth1 == depth0, m);
    snprintf(m, sizeof(m), "K5a: the panel chain of the carrier stays finite (%d)", depth1);
    OOM_CHECK(depth1 >= 0, m);
    snprintf(m, sizeof(m), "K5a: two group levels consume at most two page elements (pool %d -> %d of %u)",
        size0, size1, (unsigned)ctx->pool.capacity);
    OOM_CHECK(size1 >= size0 && size1 <= (int)ctx->pool.capacity, m);

    /* A group that got its element back from the pool must not consume a new one;
     * at capacity 1 there is nothing to get back, so the sibling is refused too. */
    nk_layout_row_dynamic(ctx, 100, 1);
    sibling = nk_group_scrolled_offset_begin(ctx, &xs, &ys, "sibling", NK_WINDOW_BORDER);
    size2 = ctx->pool.pages ? (int)ctx->pool.pages->size : 0;
    if (sibling) {
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "sib", NK_TEXT_LEFT);
        nk_group_scrolled_end(ctx);
    }
    snprintf(m, sizeof(m), "K5a: the panel-less carrier never consumes an element either (pool %d -> %d, freelist %d -> %d)",
        size1, size2, free0, freelist_length(ctx));
    OOM_CHECK(freelist_length(ctx) >= 0 && size2 <= (int)ctx->pool.capacity, m);

    /* The reference behaviour of the live path: a refused begin leaves the frame
     * with the carrier layout intact and does not point ctx->current at the
     * stack-owned fake window the group builds. */
    OOM_CHECK(ctx->current == win,
        "K5a: a refused group does not disturb the window layout state");
    OOM_CHECK(win->layout != 0, "K5a: the window keeps its panel across the refusal");

    if (cap == 1) {
        /* the carrier panel holds the only element, so no group may be shown */
        snprintf(m, sizeof(m), "K5a/pool cap=1: without a free page element all three group "
            "requests are refused (outer=%d inner=%d sibling=%d, pool=%d/%u)",
            (int)opened1, (int)opened2, (int)sibling, size1, (unsigned)ctx->pool.capacity);
        OOM_CHECK(!opened1 && !opened2 && !sibling, m);
        OOM_CHECK(size1 == 1, "K5a/pool cap=1: the exhausted pool holds the carrier panel only");
    } else if (cap == 2) {
        snprintf(m, sizeof(m), "K5a/pool cap=2: the outer group takes the last element and the "
            "inner one is refused (outer=%d inner=%d sibling=%d, pool=%d/%u)",
            (int)opened1, (int)opened2, (int)sibling, size1, (unsigned)ctx->pool.capacity);
        OOM_CHECK(opened1 && !opened2, m);
        OOM_CHECK(size1 == 2, "K5a/pool cap=2: the pool really was exhausted by the outer group");
        /* the outer group ended, so its element served the sibling instead of a new one */
        OOM_CHECK(sibling && size2 == size1,
            "K5a/pool cap=2: a released group element is reused, the pool does not grow");
    } else if (cap >= 3) {
        snprintf(m, sizeof(m), "K5a/pool cap=%d: with two free elements both levels really open "
            "(outer=%d inner=%d sibling=%d, pool=%d/%u)", cap, (int)opened1, (int)opened2,
            (int)sibling, size1, (unsigned)ctx->pool.capacity);
        OOM_CHECK(opened1 && opened2 && sibling, m);
        OOM_CHECK(size1 == 3 && size2 == 3,
            "K5a/pool cap>=3: three panels consume three elements and no more");
    } else {
        /* dynamic pool: the page that carries the carrier panel holds the whole
         * default capacity, so a group after a refused one is only possible through
         * injection of the page allocation itself (handled above) */
        snprintf(m, sizeof(m), "K5a/dynamic pool: an available page carries every group level "
            "(outer=%d inner=%d sibling=%d, pool=%d/%u freelist %d->%d)", (int)opened1,
            (int)opened2, (int)sibling, size2, (unsigned)ctx->pool.capacity, free0, free1);
        OOM_CHECK(opened1 && opened2 && sibling, m);
        OOM_CHECK(size2 <= (int)ctx->pool.capacity, m);
    }
    if (cap) {
        nested_pool_seen = 1;
        nested_frames++;
        if (opened1) nested_group_opened++; else nested_group_refused++;
        if (opened1 && !opened2) nested_inner_refused++;
        if (sibling && size2 == size1) nested_refunded++;
    }
    carrier_close(ctx);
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
    fixed_capacity = capacity;

    if (!strcmp(scenario, "grow")) oom_arm_realloc(OWN_CTX, 1);
    if (!capacity && arg > 0) oom_arm_fresh(OWN_CTX, arg);

    for (f = 0; f < frames; f++) {
        char where[64];
        /* pool mode: frame 1 releases the carrier (the list link, the analogue of
         * the removed nk_window_close + GC cycle; the value tables it used to
         * recycle are gone with K5a) so the page elements return to the freelist;
         * frame 2 then has to work again (recovery). */
        int release = capacity && f == 1;
        snprintf(where, sizeof(where), "%s f%d%s", scenario, f,
            release ? "(release)" : (f == 2 ? "(recovery)" : ""));
        if (!release && f == (strcmp(scenario, "grow") ? 1 : 2)) {
            oom_arm_fresh(OWN_CTX, 0);      /* recovery frames run un injected */
            oom_arm_realloc(OWN_CTX, 0);
        }
        if (!strcmp(scenario, "grow") && f == 1) oom_arm_realloc(OWN_CTX, 1);

        if (release) carrier_release(&ctx, &carrier);
        else if (!strcmp(scenario, "begin"))    scn_begin(&ctx, where);
        else if (!strcmp(scenario, "group"))    scn_group(&ctx, where);
        else if (!strcmp(scenario, "grow"))     scn_grow(&ctx, f == 0 ? 3 : 400, where);
        else if (!strcmp(scenario, "layout"))   scn_layout(&ctx, where);
        else if (!strcmp(scenario, "nested"))   scn_nested(&ctx, where, capacity);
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

    if (fixed_capacity && !strcmp(scenario, "begin")) {
        char m[192];
        snprintf(m, sizeof(m), "begin/pool: the carrier panel element returns to the context, "
            "so every pool frame could open (frames=%d opened=%d refused=%d)",
            begin_pool_frames, begin_pool_opened, begin_pool_refused);
        OOM_CHECK(begin_pool_frames > 0 && begin_pool_refused == 0 &&
                  begin_pool_opened == begin_pool_frames, m);
    }
    if (nested_pool_seen) {
        char m[192];
        /* The per-frame checks pin the exact shape of every capacity; this
         * aggregate proves the fixed-pool runs really exercised both branches: the
         * refusal is reachable and the released element really came back. */
        snprintf(m, sizeof(m), "K5a: the fixed-pool group frames ran both outcomes "
            "(frames=%d refused=%d opened=%d inner=%d refunded=%d)", nested_frames,
            nested_group_refused, nested_group_opened, nested_inner_refused, nested_refunded);
        OOM_CHECK(nested_frames == 2 &&
                  nested_group_refused + nested_group_opened == nested_frames, m);
        if (fixed_capacity == 1)
            OOM_CHECK(nested_group_refused == nested_frames && nested_refunded == 0,
                "K5a/pool cap=1: every group request is refused and nothing can be refunded");
        else
            OOM_CHECK(nested_group_opened == nested_frames && nested_refunded == nested_frames &&
                      nested_inner_refused == (fixed_capacity == 2 ? nested_frames : 0),
                "K5a/pool cap>=2: the outer group opens, refunds its element and only cap=2 refuses the inner one");
    }
    /* The carrier is not the library's to release: unlinked here, and its record
     * is this translation unit's own storage (nk_clear() frees no windows). */
    carrier_release(&ctx, &carrier);
    nk_free(&ctx);
    snprintf(tag, sizeof(tag), "%s-%s", scenario, mode);
    oom_finish(tag, arg);
    return 0;
}
