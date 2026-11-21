/* HIGH-5: truncated UTF-8 handling in nk_str_append_text_utf8 /
 * nk_str_insert_text_utf8.
 *
 * Both APIs loop with a FIXED decode window:
 *
 *     for (i = 0; i < len; ++i)
 *         byte_len += nk_utf_decode(text+byte_len, &unicode, 4);
 *
 * (nuklear.h:8859 for the append case, nuklear.h:8987 for the insert case).
 * nk_utf_decode() (nuklear.h:8414..8437) consumes bytes while
 * "i < clen and j < len" - with clen hardcoded to 4 it reads up to text[3]
 * relative to the current offset, regardless of how many bytes of input the
 * caller actually owns. The len parameter of the public API is a RUNE count,
 * so a truncated final sequence makes the library read past the caller buffer.
 *
 * Stage 1: contract measurement of nk_utf_decode itself.
 * Stage 2: quantitative proof - a truncated sequence followed by bytes the
 *          caller does not consider part of the text gets consumed anyway
 *          (observable as the number of bytes appended).
 * Stage 3: control - a complete sequence in an exactly sized guarded block: no
 *          over-read must happen.
 * Stage 4: truncated sequence in an exactly sized guarded block - a READ fault
 *          inside nk_utf_decode proves the library leaves the buffer.
 */
#include "nk_test_common.h"

static int
append_and_measure(struct nktc_owner *str_owner, const char *text, int runes, int insert_mode)
{
    struct nk_str s;
    struct nk_allocator a = nktc_allocator(str_owner);
    int appended;

    nk_str_init(&s, &a, 256);
    if (insert_mode) {
        /* put a short prefix in place, then insert the (possibly truncated) text
         * in the middle so nk_str_insert_text_utf8 does the same decode loop */
        nk_str_append_text_char(&s, "XY", 2);
        nk_str_insert_text_utf8(&s, 1, text, runes);
    } else {
        nk_str_append_text_utf8(&s, text, runes);
    }
    appended = (int)s.buffer.allocated;
    printf("    nk_str buffer now holds %d byte(s):", appended);
    {
        int i;
        const char *p = (const char *)nk_str_get_const(&s);
        for (i = 0; i < appended && i < 12; ++i) printf(" %02X", (unsigned char)p[i]);
    }
    printf("\n");
    nk_str_free(&s);
    return appended;
}

int
main(void)
{
    struct nktc_owner *str_owner;
    int used;

    nktc_init("HIGH-5  truncated UTF-8 sequences and the hardcoded clen=4 decode window");

    str_owner = nktc_owner(0, "strbuf");
    nktc_owner(1, "caller-text");            /* stage 2   */
    nktc_owner(2, "caller-text");            /* stage 2b  */
    nktc_owner(3, "caller-exact-complete");  /* stage 3   */
    nktc_owner(4, "caller-exact-truncated"); /* stage 4   */

    printf("\n--- stage 1: nk_utf_decode() contract with an explicit window ---\n");
    {
        nk_rune u;
        int n;
        char full[4] = {(char)0xF0, (char)0x9F, (char)0x98, (char)0x80};   /* U+1F600 */
        char two[2]  = {(char)0xC3, (char)0xA9};                            /* U+00E9  */
        n = nk_utf_decode(full, &u, 4);
        printf("  decode(F0 9F 98 80, clen=4) -> %d bytes, rune U+%04X\n", n, (unsigned)u);
        n = nk_utf_decode(two, &u, 2);
        printf("  decode(C3 A9, clen=2)       -> %d bytes, rune U+%04X (complete)\n", n, (unsigned)u);
        n = nk_utf_decode(two, &u, 1);
        printf("  decode(C3 A9, clen=1)       -> %d bytes  (window honoured: only 1 byte read)\n", n);
        printf("  => nk_utf_decode DOES respect clen; the callers in nk_str_*_text_utf8\n");
        printf("     hardcode 4 (nuklear.h:8859 and 8987), which is the defect under test.\n");
    }

    printf("\n--- stage 2: quantitative over-read of nk_str_append_text_utf8 ---\n");
    {
        /* the caller owns exactly 2 bytes: F0 9F (a truncated 4-byte sequence).
         * The trailing bytes of the block are filler that is NOT part of the text. */
        char *blk = (char *)nktc_alloc_block(1, 64);
        memset(blk, 0x9F, 64);           /* continuation-byte filler, not part of
                                            the caller's text but readable */
        blk[0] = (char)0xF0; blk[1] = (char)0x9F;
        printf("  caller data  : 2 bytes {F0 9F} (truncated 4-byte sequence)\n");
        printf("  block size   : 64 bytes, bytes 2..63 are unrelated filler\n");
        printf("  nk_str_append_text_utf8(&s, blk, 1 rune)\n");
        fflush(stdout);
        used = append_and_measure(str_owner, blk, 1, 0);
        if (used > 2)
            printf("    [EVIDENCE] %d byte(s) consumed although only 2 belong to the text:\n"
                "               the decode window read %d byte(s) of caller-unrelated memory\n",
                used, used - 2);
        else
            printf("    [none] only the 2 available bytes were consumed\n");
        nktc_free_block(1, blk);
    }

    printf("\n--- stage 2b: same for nk_str_insert_text_utf8 ---\n");
    {
        char *blk = (char *)nktc_alloc_block(2, 64);
        memset(blk, 0x9F, 64);
        blk[0] = (char)0xE2; blk[1] = (char)0x82;      /* truncated 3-byte sequence */
        printf("  caller data  : 2 bytes {E2 82}, declared as 1 rune\n");
        fflush(stdout);
        used = append_and_measure(str_owner, blk, 1, 1);
        if (used > 2)
            printf("    [EVIDENCE] insert consumed %d byte(s) of the buffer for a 2-byte input\n",
                used);
        else
            printf("    [none] no over-read\n");
        nktc_free_block(2, blk);
    }

    printf("\n--- stage 3: control, complete sequence in an exactly sized guarded block ---\n");
    {
        char *blk = (char *)nktc_alloc_block(3, 2);
        blk[0] = (char)0xC3; blk[1] = (char)0xA9;      /* complete U+00E9 */
        printf("  2-byte block holding a COMPLETE sequence, tail is a NOACCESS page\n");
        fflush(stdout);
        used = append_and_measure(str_owner, blk, 1, 0);
        printf("  [ok] no guard fault, %d byte(s) consumed -> the harness does not fault\n"
            "       on correct input\n", used);
        nktc_free_block(3, blk);
    }

    printf("\n--- stage 4: truncated sequence in an exactly sized guarded block ---\n");
    printf("  2-byte block {F0 9F}; the library's decode window is 4 bytes, so it\n");
    printf("  must read block[2] and block[3] -> first byte is already the guard page.\n");
    fflush(stdout);
    {
        char *blk = (char *)nktc_alloc_block(4, 2);
        blk[0] = (char)0xF0; blk[1] = (char)0x9F;
        printf("  calling nk_str_append_text_utf8(&s, %p {F0 9F}, 1) ...\n", (const void *)blk);
        fflush(stdout);
        used = append_and_measure(str_owner, blk, 1, 0);
        printf("  [none] returned without a guard fault, consumed=%d\n", used);
        nktc_free_block(4, blk);
    }

    nktc_dump_live("end of test_utf8_truncated_read");
    printf("\nVERDICT: see stage 2/2b (quantitative over-read) and stage 4 (guard fault)\n");
    return NKTC_EXIT_OK;
}
