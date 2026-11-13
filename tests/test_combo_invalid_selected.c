/* HIGH-2: nk_combo() / nk_combo_callback() use `selected` without any range
 * check against `count`.
 *
 *   nuklear.h:30560  if (nk_combo_begin_label(ctx, items[selected], size))
 *   nuklear.h:30646  item_getter(userdata, selected, &item);
 *
 * Stage 1 control   : in-range selected -> nothing suspicious.
 * Stage 2 callback  : the library forwards an out-of-range index to the getter.
 * Stage 3 marker    : items array with slack, selected == count -> the element
 *                     at index `count` (outside the logical array) is picked up
 *                     and rendered as the combo label.
 * Stage 4 guard     : items array allocated with EXACTLY count slots,
 *                     selected == count -> reading items[count] crosses the
 *                     guard page, i.e. a real out-of-bounds read in library code.
 */
#include "nk_test_common.h"

#define ITEM_COUNT 3
static const char *g_labels[ITEM_COUNT] = {"ALPHA", "BETA", "GAMMA"};
static const char *g_oob_marker = "@@OOB-ELEMENT-3@@";
static const char *g_oob_marker2 = "@@OOB-ELEMENT-4@@";

static int g_getter_indices[8];
static int g_getter_calls;

static void
combo_getter(void *userdata, int index, const char **out)
{
    (void)userdata;
    if (g_getter_calls < (int)(sizeof(g_getter_indices)/sizeof(g_getter_indices[0])))
        g_getter_indices[g_getter_calls] = index;
    g_getter_calls++;
    /* a well-behaved getter has to protect itself: the library gives no help */
    *out = (index >= 0 && index < ITEM_COUNT) ? g_labels[index] : "OUT-OF-RANGE";
}

static int
ctx_contains_text(struct nk_context *ctx, const char *needle)
{
    const struct nk_command *cmd;
    for (cmd = nk__begin(ctx); cmd; cmd = nk__next(ctx, cmd)) {
        if (cmd->type != NK_COMMAND_TEXT) continue;
        else {
            const struct nk_command_text *t = (const struct nk_command_text *)cmd;
            if (t->length >= 4 && strncmp(t->string, needle, (size_t)t->length) == 0) {
                printf("    [EVIDENCE] NK_COMMAND_TEXT with string \"%.24s\" (len=%d) at %p\n",
                    t->string, t->length, (const void *)t->string);
                return 1;
            }
        }
    }
    return 0;
}

int
main(void)
{
    struct nk_allocator alloc;
    struct nk_font_atlas atlas;
    struct nk_context ctx;
    struct nk_font *font;
    struct nk_vec2 popup = nk_vec2(180, 120);
    int w = 0, h = 0;
    int ret;

    nktc_init("HIGH-2  nk_combo / nk_combo_callback with out-of-range selected");

    alloc = nktc_allocator(nktc_owner(0, "fontatlas"));
    nk_font_atlas_init(&atlas, &alloc);
    nk_font_atlas_begin(&atlas);
    font = nk_font_atlas_add_default(&atlas, 13.0f, 0);
    if (!font) { printf("  [error] no default font\n"); return 1; }
    if (!nk_font_atlas_bake(&atlas, &w, &h, NK_FONT_ATLAS_RGBA32))
        { printf("  [error] bake failed\n"); return 1; }
    nk_font_atlas_end(&atlas, nk_handle_id(1), 0);

    alloc = nktc_allocator(nktc_owner(1, "ctxmemory"));
    if (!nk_init(&ctx, &alloc, &font->handle)) { printf("  [error] nk_init\n"); return 1; }

    printf("\n--- stage 1: control, selected inside [0,count) ---\n");
    ret = -999;
    nk_input_begin(&ctx);
    nk_input_end(&ctx);
    if (nk_begin(&ctx, "C1", nk_rect(0, 0, 300, 300), 0)) {
        nk_layout_row_dynamic(&ctx, 25, 1);
        ret = nk_combo(&ctx, g_labels, ITEM_COUNT, 1, 20, popup);
    }
    nk_end(&ctx);
    printf("  nk_combo(items, count=%d, selected=1) returned %d\n", ITEM_COUNT, ret);
    printf("  [ok] no out-of-range index involved\n");
    nk_clear(&ctx);

    printf("\n--- stage 2: nk_combo_callback forwards an unvalidated index ---\n");
    g_getter_calls = 0;
    memset(g_getter_indices, 0, sizeof(g_getter_indices));
    nk_input_begin(&ctx);
    nk_input_end(&ctx);
    if (nk_begin(&ctx, "C2", nk_rect(0, 0, 300, 300), 0)) {
        nk_layout_row_dynamic(&ctx, 25, 1);
        ret = nk_combo_callback(&ctx, combo_getter, 0, 7, ITEM_COUNT, 20, popup);
    }
    nk_end(&ctx);
    printf("  count=%d, selected=7 -> item_getter called %d time(s), first index passed = %d\n",
        ITEM_COUNT, g_getter_calls, g_getter_calls ? g_getter_indices[0] : -1);
    if (g_getter_calls && g_getter_indices[0] == 7)
        printf("  [EVIDENCE] library passed index 7 (>= count=%d) straight to the callback,\n"
            "             no range check (nuklear.h:30646)\n", ITEM_COUNT);
    else
        printf("  [none] callback index was validated\n");
    nk_clear(&ctx);

    printf("\n--- stage 3: selected == count reads one element past the logical array ---\n");
    {
        /* 6 slots in one block; the API is told there are only 3 items */
        nktc_owner(2, "items6");
        const char **tab = (const char **)nktc_alloc_block(2, 6 * sizeof(const char *));
        tab[0] = g_labels[0]; tab[1] = g_labels[1]; tab[2] = g_labels[2];
        tab[3] = g_oob_marker; tab[4] = g_oob_marker2; tab[5] = g_labels[1];
        printf("  items block %p (6 slots), declared count=%d, selected=3\n",
            (const void *)tab, ITEM_COUNT);
        printf("  tab[3]=%p -> \"%s\" is BEYOND the declared array\n",
            (const void *)tab[3], g_oob_marker);
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        ret = -999;
        if (nk_begin(&ctx, "C3", nk_rect(0, 0, 300, 300), 0)) {
            nk_layout_row_dynamic(&ctx, 25, 1);
            ret = nk_combo(&ctx, tab, ITEM_COUNT, 3, 20, popup);
        }
        nk_end(&ctx);
        printf("  nk_combo() returned %d\n", ret);
        if (ctx_contains_text(&ctx, g_oob_marker))
            printf("  [EVIDENCE] items[3] was read and rendered although valid indices are 0..%d\n",
                ITEM_COUNT - 1);
        else
            printf("  [none] items[3] was not used\n");
        nk_clear(&ctx);
        nktc_free_block(2, (void *)tab);
    }

    printf("\n--- stage 4: exact-size items array, selected == count (guard page) ---\n");
    printf("  allocating %d slots = %lu bytes, tail of the block is a NOACCESS page;\n",
        ITEM_COUNT, (unsigned long)(ITEM_COUNT * sizeof(const char *)));
    printf("  items[%d] therefore lies outside the allocation\n", ITEM_COUNT);
    fflush(stdout);
    {
        nktc_owner(3, "items3-exact");
        const char **tab = (const char **)nktc_alloc_block(3,
            ITEM_COUNT * sizeof(const char *));
        tab[0] = g_labels[0]; tab[1] = g_labels[1]; tab[2] = g_labels[2];
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        if (nk_begin(&ctx, "C4", nk_rect(0, 0, 300, 300), 0)) {
            nk_layout_row_dynamic(&ctx, 25, 1);
            /* same call as stage 3, but now the read really leaves the block */
            nk_combo(&ctx, tab, ITEM_COUNT, ITEM_COUNT, 20, popup);
        }
        nk_end(&ctx);
        nk_clear(&ctx);
        nktc_free_block(3, (void *)tab);
        printf("  [none] stage 4 returned without a guard fault\n");
    }

    nktc_dump_live("end of test_combo_invalid_selected");
    printf("\nVERDICT: nk_combo()/nk_combo_callback() perform no range check on\n");
    printf("           'selected'; out-of-range values reach items[] directly.\n");
    return NKTC_EXIT_OK;
}
