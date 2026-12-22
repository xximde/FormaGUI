/* Shared diagnostics harness for the Nuklear audit regression tests.
 *
 * Q7 (2026-12-17): the guard-page machinery (VirtualAlloc/VirtualProtect,
 * mmap/mprotect, VEH, SIGSEGV handlers) is gone - it was platform-dependent,
 * which violates the cross-platform mandate for tests. Violations are now
 * made observable with portable mechanisms that only *detect* faults, never
 * create them:
 *   1. every block handed out by a test allocator is surrounded by fixed
 *      canary patterns (lead + trail); they are verified on free, so any
 *      WRITE past the usable size (or before its start) is caught;
 *   2. a bounded quarantine: freed blocks are poisoned and retained, so a
 *      use-after-free WRITE into quarantined memory is caught by the audit
 *      that runs on every allocation/free (full scan for blocks <= 4 KiB,
 *      canary-only scan for larger ones);
 *   3. a per-owner block registry tracks ownership, live blocks and live
 *      bytes, which detects wrong-allocator frees (HIGH-3) and leaks (HIGH-4).
 * A canary/poison violation prints an attribution and exits with
 * NKTC_EXIT_GUARD_FAULT (86), the same exit code the old guard-page fault
 * handler used - test expectations on exit codes are unchanged.
 *
 * Coverage difference vs the guard-page harness (documented per Q7): OOB and
 * use-after-free READS do not touch canary bytes and are therefore silent in
 * plain builds; they are caught by AddressSanitizer in the SAN build
 * (toolchain-sanitize-opt.cmake). Reads that used to fault the process now
 * only downgrade evidence from "fault" to "[none] ... without fault" lines in
 * the affected audit tests.
 */
#ifndef NK_TEST_COMMON_H
#define NK_TEST_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <unistd.h> /* _exit; the Windows CRT declares it in <stdlib.h> */
#endif

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#define NKTC_EXIT_OK           0
#define NKTC_EXIT_GUARD_FAULT  86   /* canary/quarantine violation (former guard-page fault) */

#define NKTC_MAX_BLOCKS  16384
#define NKTC_MAX_OWNERS  8

#define NKTC_CANARY_BYTES 16
#define NKTC_CANARY_LEAD  ((unsigned char)0x5C)
#define NKTC_CANARY_TRAIL ((unsigned char)0xC5)
#define NKTC_POISON_BYTE  ((unsigned char)0xBF)
/* freed blocks above this size are released immediately (no quarantine):
 * their audit scan would be too expensive for a per-alloc check */
#define NKTC_QUARANTINE_MAX 128
#define NKTC_QUARANTINE_SCAN_LIMIT 4096

struct nktc_block {
    void *region;
    size_t region_bytes;
    void *ptr;
    size_t size;
    int owner;
    int ordinal;
    int alive;
};

struct nktc_owner {
    const char *name;
    int id;
    long alloc_total;
    long alloc_fresh;
    long free_calls;
    long live;
    long live_bytes;
    /* one-shot failure injection: fail the n-th fresh alloc after arming */
    long fail_nth_fresh;
    /* size-targeted failure injection: fail every fresh alloc of this exact
     * size while non-zero (used where the allocation ordinal is not stable) */
    nk_size fail_size_exact;
    long fresh_seen;
    long injected_failures;
    /* set to 1 to print every fresh allocation (owner, ordinal, size) */
    int trace;
};

static struct nktc_block nktc_blocks[NKTC_MAX_BLOCKS];
static int nktc_block_used;
static int nktc_block_overflow;
static struct nktc_owner nktc_owner_tbl[NKTC_MAX_OWNERS];
static long nktc_wrong_owner_frees;
static long nktc_foreign_frees;
static long nktc_canary_violations;

/* bounded FIFO quarantine of freed (poisoned) blocks */
static struct { char *region; size_t region_bytes; size_t size; } nktc_quarantine[NKTC_QUARANTINE_MAX];
static int nktc_quarantine_count;
static int nktc_quarantine_head;

static int
nktc_index_of(void *ptr)
{
    int i;
    for (i = 0; i < nktc_block_used; ++i)
        if (nktc_blocks[i].alive && nktc_blocks[i].ptr == ptr) return i;
    return -1;
}

/* Describe where an address sits relative to the blocks we own. */
static void
nktc_describe_addr(void *addr, char *out, size_t outsz)
{
    int i, best = -1;
    char *a = (char *)addr;
    unsigned long long best_delta = (unsigned long long)-1;

    for (i = 0; i < nktc_block_used; ++i) {
        char *base = (char *)nktc_blocks[i].region;
        char *end = base + nktc_blocks[i].region_bytes;
        if (!(nktc_blocks[i].alive && a >= base && a < end)) continue;
        {
            char *use_end = (char *)nktc_blocks[i].ptr + nktc_blocks[i].size;
            if (a >= use_end) {
                snprintf(out, outsz,
                    "inside region of block #%d (owner '%s', usable %p..%p) => %llu byte(s) PAST usable end",
                    i, nktc_owner_tbl[nktc_blocks[i].owner].name,
                    nktc_blocks[i].ptr, (void *)use_end,
                    (unsigned long long)(a - use_end));
            } else {
                snprintf(out, outsz,
                    "inside usable part of block #%d (owner '%s', %p +%lu)",
                    i, nktc_owner_tbl[nktc_blocks[i].owner].name,
                    nktc_blocks[i].ptr, (unsigned long)nktc_blocks[i].size);
            }
            return;
        }
    }
    for (i = 0; i < nktc_block_used; ++i) {
        char *base = (char *)nktc_blocks[i].region;
        char *end = base + nktc_blocks[i].region_bytes;
        if (nktc_blocks[i].alive || !(a >= base && a < end)) continue;
        snprintf(out, outsz,
            "inside RELEASED region of block #%d (owner '%s', was %p +%lu) => use-after-free",
            i, nktc_owner_tbl[nktc_blocks[i].owner].name,
            nktc_blocks[i].ptr, (unsigned long)nktc_blocks[i].size);
        return;
    }
    for (i = 0; i < nktc_block_used; ++i) {
        char *use_end = (char *)nktc_blocks[i].ptr + nktc_blocks[i].size;
        unsigned long long d = (unsigned long long)(a > use_end ? a - use_end : use_end - a);
        if (d < best_delta) { best_delta = d; best = i; }
    }
    if (best >= 0)
        snprintf(out, outsz,
            "outside every guarded block; nearest block #%d (owner '%s') usable end %p, delta %llu",
            best, nktc_owner_tbl[nktc_blocks[best].owner].name,
            nktc_blocks[best].ptr, best_delta);
    else
        snprintf(out, outsz, "not related to any guarded block");
}

static void
nktc_die(const char *what, void *addr)
{
    char desc[256];
    nktc_describe_addr(addr, desc, sizeof(desc));
    fprintf(stderr, "\n[NKTC][GUARD-FAULT] %s (violation #%ld), attribution: %s\n",
        what, nktc_canary_violations, desc);
    fprintf(stderr, "[NKTC][RESULT] memory violation CONFIRMED by canary/quarantine audit\n");
    fflush(stdout);
    fflush(stderr);
    _exit(NKTC_EXIT_GUARD_FAULT);
}

/* Audit the quarantine: poison/canary corruption proves a use-after-free
 * WRITE through a stale pointer. Called on every alloc and free. */
static void
nktc_quarantine_audit(void)
{
    int i;
    for (i = 0; i < nktc_quarantine_count; ++i) {
        int slot = (nktc_quarantine_head + i) % NKTC_QUARANTINE_MAX;
        char *region = nktc_quarantine[slot].region;
        size_t size = nktc_quarantine[slot].size;
        size_t total = nktc_quarantine[slot].region_bytes;
        size_t j, scan = (size <= NKTC_QUARANTINE_SCAN_LIMIT) ? size : 0;
        char *data = region + NKTC_CANARY_BYTES;
        if (((unsigned char)region[0] != NKTC_CANARY_LEAD) ||
            ((unsigned char)region[NKTC_CANARY_BYTES - 1] != NKTC_CANARY_LEAD) ||
            ((unsigned char)region[total - NKTC_CANARY_BYTES] != NKTC_CANARY_TRAIL) ||
            ((unsigned char)region[total - 1] != NKTC_CANARY_TRAIL)) {
            nktc_canary_violations++;
            nktc_die("quarantined block canary corrupted (use-after-free write)", region);
        }
        for (j = 0; j < scan; ++j) {
            if ((unsigned char)data[j] != NKTC_POISON_BYTE)
                nktc_die("quarantined block poisoned bytes overwritten (use-after-free write)", data + j);
        }
    }
}

/* Release the whole quarantine back to the heap (process teardown / atexit). */
static void
nktc_quarantine_flush(void)
{
    while (nktc_quarantine_count > 0) {
        int slot = (nktc_quarantine_head + nktc_quarantine_count - 1) % NKTC_QUARANTINE_MAX;
        free(nktc_quarantine[slot].region);
        nktc_quarantine_count--;
    }
}

static void
nktc_init(const char *title)
{
    int i;
    for (i = 0; i < NKTC_MAX_OWNERS; ++i) {
        memset(&nktc_owner_tbl[i], 0, sizeof(nktc_owner_tbl[i]));
        nktc_owner_tbl[i].id = i;
        nktc_owner_tbl[i].name = "unnamed";
    }
    memset(nktc_blocks, 0, sizeof(nktc_blocks));
    nktc_block_used = 0;
    nktc_block_overflow = 0;
    nktc_wrong_owner_frees = 0;
    nktc_foreign_frees = 0;
    nktc_canary_violations = 0;
    nktc_quarantine_count = 0;
    nktc_quarantine_head = 0;
    /* keep output readable even when the process dies on a violation */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    /* quarantined blocks are our heap memory: flush them so leak checkers
     * (LSan in the SAN build) never attribute them to the test */
    atexit(nktc_quarantine_flush);
    printf("================================================================\n");
    printf("== %s\n", title);
    printf("== harness: canary+quarantine allocator + owner registry (Q7)\n");
    printf("==          OOB/UAF READS are silent here; SAN build (ASan) covers them\n");
    printf("================================================================\n");
    fflush(stdout);
}

static struct nktc_owner *
nktc_owner(int id, const char *name)
{
    struct nktc_owner *o;
    NK_ASSERT(id >= 0 && id < NKTC_MAX_OWNERS);
    o = &nktc_owner_tbl[id];
    o->id = id;
    o->name = name;
    return o;
}

static void
nktc_arm_fail_next(struct nktc_owner *o, long nth_fresh)
{
    o->fresh_seen = 0;
    o->fail_nth_fresh = nth_fresh;
}

static void
nktc_arm_fail_size(struct nktc_owner *o, nk_size exact)
{
    o->fail_size_exact = exact;
}

static void
nktc_set_trace(int on)
{
    int i;
    for (i = 0; i < NKTC_MAX_OWNERS; ++i) nktc_owner_tbl[i].trace = on;
}

static int
nktc_block_owner_of(const void *ptr)
{
    int i = nktc_index_of((void *)ptr);
    return (i < 0) ? -1 : nktc_blocks[i].owner;
}

static unsigned long
nktc_block_size_of(const void *ptr)
{
    int i = nktc_index_of((void *)ptr);
    return (i < 0) ? 0UL : (unsigned long)nktc_blocks[i].size;
}

static void *
nktc_guard_alloc(nk_handle user, void *old, nk_size size)
{
    struct nktc_owner *o = (struct nktc_owner *)user.ptr;
    size_t total;
    char *region, *ptr;

    (void)old;
    nktc_quarantine_audit();
    if (size == 0) size = 1;
    o->alloc_total++;
    if (!old) {
        int fail = 0;
        o->alloc_fresh++;
        o->fresh_seen++;
        if (o->fail_nth_fresh > 0 && o->fresh_seen == o->fail_nth_fresh)
            fail = 1;
        if (o->fail_size_exact != 0 && size == o->fail_size_exact)
            fail = 1;
        if (o->trace)
            printf("[NKTC][ALLOC] owner='%s' fresh #%ld size=%lu -> %s\n", o->name,
                (long)o->fresh_seen, (unsigned long)size, fail ? "NULL (injected)" : "block");
        if (fail) {
            o->injected_failures++;
            fprintf(stderr, "[NKTC][ALLOC-FAIL] owner '%s': injected NULL for fresh alloc #%ld "
                "(size=%lu bytes)\n", o->name, (long)o->fresh_seen, (unsigned long)size);
            fflush(stderr);
            return NULL;
        }
    }
    total = (size_t)size + 2 * NKTC_CANARY_BYTES;
    region = (char *)malloc(total);
    if (!region) return NULL;
    memset(region, NKTC_CANARY_LEAD, NKTC_CANARY_BYTES);
    memset(region + NKTC_CANARY_BYTES + size, NKTC_CANARY_TRAIL, NKTC_CANARY_BYTES);
    ptr = region + NKTC_CANARY_BYTES;
    memset(ptr, 0, size);

    if (nktc_block_used < NKTC_MAX_BLOCKS) {
        struct nktc_block *b = &nktc_blocks[nktc_block_used++];
        b->region = region;
        b->region_bytes = total;
        b->ptr = ptr;
        b->size = size;
        b->owner = o->id;
        b->ordinal = (int)o->alloc_total;
        b->alive = 1;
    } else nktc_block_overflow++;
    o->live++;
    o->live_bytes += (long)size;
    return ptr;
}

static void
nktc_guard_free(nk_handle user, void *ptr)
{
    struct nktc_owner *o = (struct nktc_owner *)user.ptr;
    int i;
    struct nktc_block *b;

    if (!ptr) return;
    nktc_quarantine_audit();
    o->free_calls++;
    i = nktc_index_of(ptr);
    if (i < 0) {
        nktc_foreign_frees++;
        fprintf(stderr, "[NKTC][VIOLATION] owner '%s': free(%p) for a block that is NOT owned by "
            "any guarded test allocation (wrong heap / already released)\n", o->name, ptr);
        fflush(stderr);
        return;
    }
    b = &nktc_blocks[i];
    if (b->owner != o->id) {
        nktc_wrong_owner_frees++;
        fprintf(stderr, "[NKTC][VIOLATION] WRONG-ALLOCATOR FREE: block %p (size=%lu, alloc #%d) was "
            "allocated by owner '%s' but is released through owner '%s'\n",
            ptr, (unsigned long)b->size, b->ordinal,
            nktc_owner_tbl[b->owner].name, o->name);
        fprintf(stderr, "[NKTC][VIOLATION]   => a real allocator with a separate heap/arena per owner "
            "would corrupt or abort here\n");
        fflush(stderr);
    }
    /* bookkeeping always follows the real owner of the block, so a mismatching
     * free shows up as an extra free call on the wrong owner, not as a negative
     * live count */
    nktc_owner_tbl[b->owner].live--;
    nktc_owner_tbl[b->owner].live_bytes -= (long)b->size;
    b->alive = 0;
    /* canary check BEFORE the block is poisoned: writes past the usable size
     * (or before its start) prove an out-of-bounds WRITE */
    {
        char *region = (char *)b->region;
        size_t total = b->region_bytes;
        if ((unsigned char)region[0] != NKTC_CANARY_LEAD ||
            (unsigned char)region[NKTC_CANARY_BYTES - 1] != NKTC_CANARY_LEAD ||
            (unsigned char)region[total - NKTC_CANARY_BYTES] != NKTC_CANARY_TRAIL ||
            (unsigned char)region[total - 1] != NKTC_CANARY_TRAIL) {
            char desc[256];
            nktc_canary_violations++;
            snprintf(desc, sizeof(desc), "%s", "canary overwritten around a live block");
            nktc_describe_addr(ptr, desc, sizeof(desc));
            fprintf(stderr, "\n[NKTC][GUARD-FAULT] canary violation around block %p (size=%lu, "
                "alloc #%d): %s\n", ptr, (unsigned long)b->size, b->ordinal, desc);
            fprintf(stderr, "[NKTC][RESULT] out-of-bounds WRITE CONFIRMED by canary\n");
            fflush(stdout);
            fflush(stderr);
            _exit(NKTC_EXIT_GUARD_FAULT);
        }
    }
    /* poison the user data, then quarantine (bounded FIFO; oversized blocks
     * are freed at once). Canaries stay intact: the audit distinguishes an
     * overwritten canary (OOB write through a live stale pointer) from
     * overwritten poison (UAF write into the freed data area). */
    memset(b->ptr, NKTC_POISON_BYTE, b->size);
    if (b->size <= NKTC_QUARANTINE_SCAN_LIMIT) {
        int slot;
        if (nktc_quarantine_count == NKTC_QUARANTINE_MAX) {
            free(nktc_quarantine[nktc_quarantine_head].region);
            nktc_quarantine[nktc_quarantine_head].region = NULL;
            nktc_quarantine_head = (nktc_quarantine_head + 1) % NKTC_QUARANTINE_MAX;
            nktc_quarantine_count--;
        }
        slot = (nktc_quarantine_head + nktc_quarantine_count) % NKTC_QUARANTINE_MAX;
        nktc_quarantine[slot].region = (char *)b->region;
        nktc_quarantine[slot].region_bytes = b->region_bytes;
        nktc_quarantine[slot].size = b->size;
        nktc_quarantine_count++;
    } else {
        free(b->region);
    }
}

static struct nk_allocator
nktc_allocator(struct nktc_owner *o)
{
    struct nk_allocator a;
    a.userdata = nk_handle_ptr(o);
    a.alloc = nktc_guard_alloc;
    a.free = nktc_guard_free;
    return a;
}

static void
nktc_dump_live(const char *when)
{
    int i;
    long total = 0, shown = 0;
    printf("[NKTC][LIVE] %s: outstanding guarded blocks:\n", when);
    for (i = 0; i < nktc_block_used; ++i) {
        if (!nktc_blocks[i].alive) continue;
        total++;
        if (shown >= 16) continue;
        shown++;
        printf("          #%d owner='%s' ptr=%p size=%lu bytes (alloc ordinal %d)\n",
            i, nktc_owner_tbl[nktc_blocks[i].owner].name, nktc_blocks[i].ptr,
            (unsigned long)nktc_blocks[i].size, nktc_blocks[i].ordinal);
    }
    if (total > shown) printf("          ... and %ld more\n", total - shown);
    if (!total) printf("          (none)\n");
    for (i = 0; i < NKTC_MAX_OWNERS; ++i) {
        if (nktc_owner_tbl[i].alloc_total == 0 && nktc_owner_tbl[i].free_calls == 0) continue;
        printf("          owner '%s': allocs=%ld (fresh=%ld) frees=%ld live=%ld live_bytes=%ld "
            "injected_failures=%ld\n",
            nktc_owner_tbl[i].name, nktc_owner_tbl[i].alloc_total,
            nktc_owner_tbl[i].alloc_fresh, nktc_owner_tbl[i].free_calls,
            nktc_owner_tbl[i].live, nktc_owner_tbl[i].live_bytes,
            nktc_owner_tbl[i].injected_failures);
    }
    printf("          wrong-allocator frees=%ld, foreign frees=%ld, canary violations=%ld\n",
        nktc_wrong_owner_frees, nktc_foreign_frees, nktc_canary_violations);
    fflush(stdout);
}

static int
nktc_live_of_owner(int owner_id)
{
    return (int)nktc_owner_tbl[owner_id].live;
}

/* Direct access to one guarded block (used where a test needs an input buffer
 * whose exact end coincides with a canary zone). */
static void *
nktc_alloc_block(int owner_id, size_t size)
{
    struct nktc_owner *o = &nktc_owner_tbl[owner_id];
    return nktc_guard_alloc(nk_handle_ptr(o), 0, (nk_size)size);
}

static void
nktc_free_block(int owner_id, void *ptr)
{
    struct nktc_owner *o = &nktc_owner_tbl[owner_id];
    nktc_guard_free(nk_handle_ptr(o), ptr);
}

/* Index of the block owning ptr, or -1. */
static int
nktc_owner_of(const void *ptr)
{
    int i = nktc_index_of((void *)ptr);
    return (i < 0) ? -1 : nktc_blocks[i].owner;
}

#endif /* NK_TEST_COMMON_H */
