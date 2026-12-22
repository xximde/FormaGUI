/* Self-contained OOM-injection harness for the Nuklear allocation-failure tests.
 *
 * Q7 (2026-12-17): the guard-page machinery (VirtualAlloc/VirtualProtect + a
 * vectored exception handler) is gone - it was Windows-only, which violates
 * the cross-platform mandate for tests. Faults are instead made observable by
 * portable mechanisms that only *detect* faults, never create them:
 *   1. fixed canary patterns around every block, verified on free: any WRITE
 *      past the usable size (or before its start) is caught;
 *   2. a bounded quarantine: freed blocks are poisoned and retained; a
 *      use-after-free WRITE into quarantined memory is caught by the audit
 *      that runs on every allocation/free (full scan for blocks <= 4 KiB,
 *      canary-only scan for larger ones);
 *   3. an owner registry that detects double frees, wrong-allocator frees and
 *      leaks without any sanitizer.
 * Canary/poison violations are folded into the oom_finish() verdict
 * (FAIL-FREE-VIOLATION) and the [OOM][RESULT] line; OOM_EXIT_FAULT (86) is
 * kept for compatibility - sanitizer builds (ASan) may still abort with it
 * on OOB/UAF READS, which canaries cannot observe.
 * Every allocation attempt can be turned into NULL with fail_at=N.
 */
#ifndef NK_OOM_COMMON_H
#define NK_OOM_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#define OOM_EXIT_CHECK      1   /* an invariant check failed                   */
#define OOM_EXIT_VIOLATION  2   /* double free / foreign free / leak / canary  */
#define OOM_EXIT_FAULT      86  /* OOB/UAF READ caught by ASan (SAN build)     */

#define OOM_MAX_BLOCKS 4096
#define OOM_MAX_OWNERS 8

#define OOM_CANARY_BYTES 16
#define OOM_CANARY_LEAD  ((unsigned char)0x5C)
#define OOM_CANARY_TRAIL ((unsigned char)0xC5)
#define OOM_POISON_BYTE  ((unsigned char)0xBF)
/* freed blocks above this size are released immediately (no quarantine):
 * their audit scan would be too expensive for a per-alloc check */
#define OOM_QUARANTINE_MAX 128
#define OOM_QUARANTINE_SCAN_LIMIT 4096

struct oom_block {
    void *region;
    size_t region_bytes;
    void *ptr;
    size_t size;
    int owner;
    int ordinal;
    int alive;
};

struct oom_owner {
    const char *name;
    int id;
    long calls, fresh, reallocs, frees;
    long fresh_seen, realloc_seen;
    long live, live_bytes, peak_live;
    long fail_nth_fresh;      /* inject NULL into the n-th fresh alloc */
    nk_size fail_size_exact;  /* inject NULL into every fresh alloc of this size */
    int fail_realloc;         /* inject NULL into every realloc attempt */
    long injected;
};

static struct oom_block oom_blocks[OOM_MAX_BLOCKS];
static int oom_block_used, oom_block_overflow;
static struct oom_owner oom_owners[OOM_MAX_OWNERS];
static long oom_double_frees, oom_foreign_frees, oom_wrong_owner_frees;
static long oom_canary_violations;
static long oom_checks_failed;
static int oom_trace_on;

/* bounded FIFO quarantine of freed (poisoned) blocks */
static struct { char *region; size_t region_bytes; size_t size; } oom_quarantine[OOM_QUARANTINE_MAX];
static int oom_quarantine_count;
static int oom_quarantine_head;

static int oom_index_of(void *ptr)
{
    int i;
    for (i = 0; i < oom_block_used; ++i)
        if (oom_blocks[i].alive && oom_blocks[i].ptr == ptr) return i;
    return -1;
}
static int oom_dead_index_of(void *ptr)
{
    int i;
    for (i = 0; i < oom_block_used; ++i)
        if (!oom_blocks[i].alive && oom_blocks[i].ptr == ptr) return i;
    return -1;
}

static void oom_die(const char *what, void *addr)
{
    fprintf(stderr, "\n[OOM][FAULT] %s at %p\n", what, addr);
    fflush(stdout);
    fflush(stderr);
    exit(OOM_EXIT_FAULT);
}

/* Audit the quarantine: poison/canary corruption proves a use-after-free
 * WRITE through a stale pointer. Called on every alloc and free. */
static void oom_quarantine_audit(void)
{
    int i;
    for (i = 0; i < oom_quarantine_count; ++i) {
        int slot = (oom_quarantine_head + i) % OOM_QUARANTINE_MAX;
        char *region = oom_quarantine[slot].region;
        size_t size = oom_quarantine[slot].size;
        size_t total = oom_quarantine[slot].region_bytes;
        size_t j, scan = (size <= OOM_QUARANTINE_SCAN_LIMIT) ? size : 0;
        char *data = region + OOM_CANARY_BYTES;
        if (((unsigned char)region[0] != OOM_CANARY_LEAD) ||
            ((unsigned char)region[OOM_CANARY_BYTES - 1] != OOM_CANARY_LEAD) ||
            ((unsigned char)region[total - OOM_CANARY_BYTES] != OOM_CANARY_TRAIL) ||
            ((unsigned char)region[total - 1] != OOM_CANARY_TRAIL)) {
            oom_canary_violations++;
            oom_die("quarantined block canary corrupted (use-after-free write)", region);
        }
        for (j = 0; j < scan; ++j) {
            if ((unsigned char)data[j] != OOM_POISON_BYTE)
                oom_die("quarantined block poisoned bytes overwritten (use-after-free write)", data + j);
        }
    }
}

/* Release the whole quarantine back to the heap (before oom_finish exits). */
static void oom_quarantine_flush(void)
{
    while (oom_quarantine_count > 0) {
        int slot = (oom_quarantine_head + oom_quarantine_count - 1) % OOM_QUARANTINE_MAX;
        free(oom_quarantine[slot].region);
        oom_quarantine_count--;
    }
}

static void oom_init(const char *title)
{
    int i;
    for (i = 0; i < OOM_MAX_OWNERS; ++i) {
        oom_owners[i].id = i;
        oom_owners[i].name = "unnamed";
    }
    oom_quarantine_count = 0;
    oom_quarantine_head = 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    printf("== %s ==\n", title);
    printf("[OOM][ENV] canary+quarantine allocator + owner registry (Q7); "
           "OOB/UAF READS are covered by ASan in the SAN build only\n");
}

static struct oom_owner *oom_owner(int id, const char *name)
{
    struct oom_owner *o = &oom_owners[id];
    o->name = name;
    return o;
}
static void oom_arm_fresh(struct oom_owner *o, long nth) { o->fresh_seen = 0; o->fail_nth_fresh = nth; }
static void oom_arm_size(struct oom_owner *o, nk_size sz) { o->fail_size_exact = sz; }
static void oom_arm_realloc(struct oom_owner *o, int on) { o->fail_realloc = on; }
static void oom_trace(int on) { oom_trace_on = on; }

static void *oom_alloc_fn(nk_handle user, void *old, nk_size size)
{
    struct oom_owner *o = (struct oom_owner *)user.ptr;
    size_t total;
    char *region, *ptr;

    oom_quarantine_audit();
    if (size == 0) size = 1;
    o->calls++;
    if (!old) {
        int fail = 0;
        o->fresh++;
        o->fresh_seen++;
        if (o->fail_nth_fresh > 0 && o->fresh_seen == o->fail_nth_fresh) fail = 1;
        if (o->fail_size_exact != 0 && size == o->fail_size_exact) fail = 1;
        if (oom_trace_on)
            printf("[OOM][ALLOC] owner='%s' fresh#%ld size=%lu -> %s\n", o->name,
                (long)o->fresh_seen, (unsigned long)size, fail ? "NULL(injected)" : "ok");
        if (fail) {
            o->injected++;
            printf("[OOM][INJECT] owner '%s': NULL for fresh alloc #%ld (size=%lu)\n",
                o->name, (long)o->fresh_seen, (unsigned long)size);
            return NULL;
        }
    } else {
        o->reallocs++;
        o->realloc_seen++;
        if (oom_trace_on)
            printf("[OOM][ALLOC] owner='%s' realloc#%ld old=%p size=%lu -> %s\n", o->name,
                (long)o->realloc_seen, old, (unsigned long)size,
                o->fail_realloc ? "NULL(injected)" : "ok");
        if (o->fail_realloc) { o->injected++; return NULL; }
    }

    total = (size_t)size + 2 * OOM_CANARY_BYTES;
    region = (char *)malloc(total);
    if (!region) return NULL;
    memset(region, OOM_CANARY_LEAD, OOM_CANARY_BYTES);
    memset(region + OOM_CANARY_BYTES + size, OOM_CANARY_TRAIL, OOM_CANARY_BYTES);
    ptr = region + OOM_CANARY_BYTES;
    memset(ptr, 0, size);

    if (oom_block_used < OOM_MAX_BLOCKS) {
        struct oom_block *b = &oom_blocks[oom_block_used++];
        b->region = region; b->region_bytes = total;
        b->ptr = ptr; b->size = size;
        b->owner = o->id; b->ordinal = (int)o->calls; b->alive = 1;
    } else oom_block_overflow++;
    o->live++;
    o->live_bytes += (long)size;
    if (o->live > o->peak_live) o->peak_live = o->live;
    /* realloc: copy the still-live part of the old block, then release it.
     * (nk_buffer_realloc copies again itself and frees the old block through
     * free_fn; the copy here keeps direct alloc(old) callers correct.) */
    if (old) {
        int i = oom_index_of(old);
        if (i >= 0) {
            size_t keep = oom_blocks[i].size < size ? oom_blocks[i].size : size;
            memcpy(ptr, old, keep);
        }
    }
    return ptr;
}

static void oom_free_fn(nk_handle user, void *ptr)
{
    struct oom_owner *o = (struct oom_owner *)user.ptr;
    int i;
    struct oom_block *b;
    if (!ptr) return;
    oom_quarantine_audit();
    o->frees++;
    i = oom_index_of(ptr);
    if (i < 0) {
        int d = oom_dead_index_of(ptr);
        if (d >= 0) {
            oom_double_frees++;
            printf("[OOM][VIOLATION] DOUBLE FREE: %p (size=%lu) released again through owner '%s'\n",
                ptr, (unsigned long)oom_blocks[d].size, o->name);
        } else {
            oom_foreign_frees++;
            printf("[OOM][VIOLATION] FOREIGN FREE: %p is not a block of this harness (owner '%s')\n",
                ptr, o->name);
        }
        return;
    }
    b = &oom_blocks[i];
    if (b->owner != o->id) {
        oom_wrong_owner_frees++;
        printf("[OOM][VIOLATION] WRONG-ALLOCATOR FREE: %p size=%lu allocated by '%s', freed by '%s'\n",
            ptr, (unsigned long)b->size, oom_owners[b->owner].name, o->name);
    }
    oom_owners[b->owner].live--;
    oom_owners[b->owner].live_bytes -= (long)b->size;
    b->alive = 0;
    /* canary check BEFORE the block is poisoned: writes past the usable size
     * (or before its start) prove an out-of-bounds WRITE */
    {
        char *region = (char *)b->region;
        size_t total = b->region_bytes;
        if ((unsigned char)region[0] != OOM_CANARY_LEAD ||
            (unsigned char)region[OOM_CANARY_BYTES - 1] != OOM_CANARY_LEAD ||
            (unsigned char)region[total - OOM_CANARY_BYTES] != OOM_CANARY_TRAIL ||
            (unsigned char)region[total - 1] != OOM_CANARY_TRAIL) {
            oom_canary_violations++;
            printf("[OOM][VIOLATION] CANARY: block %p (size=%lu, alloc #%d) - out-of-bounds WRITE "
                "past the usable size\n", ptr, (unsigned long)b->size, b->ordinal);
            fflush(stdout);
            /* verdict comes from oom_finish(); keep running so later invariants
             * still report */
        }
    }
    /* poison the user data, then quarantine (bounded FIFO; oversized blocks
     * are freed at once). Canaries stay intact: the audit distinguishes an
     * overwritten canary (OOB write through a live stale pointer) from
     * overwritten poison (UAF write into the freed data area). */
    memset(b->ptr, OOM_POISON_BYTE, b->size);
    if (b->size <= OOM_QUARANTINE_SCAN_LIMIT) {
        int slot;
        if (oom_quarantine_count == OOM_QUARANTINE_MAX) {
            free(oom_quarantine[oom_quarantine_head].region);
            oom_quarantine[oom_quarantine_head].region = NULL;
            oom_quarantine_head = (oom_quarantine_head + 1) % OOM_QUARANTINE_MAX;
            oom_quarantine_count--;
        }
        slot = (oom_quarantine_head + oom_quarantine_count) % OOM_QUARANTINE_MAX;
        oom_quarantine[slot].region = (char *)b->region;
        oom_quarantine[slot].region_bytes = b->region_bytes;
        oom_quarantine[slot].size = b->size;
        oom_quarantine_count++;
    } else {
        free(b->region);
    }
}

static struct nk_allocator oom_allocator(struct oom_owner *o)
{
    struct nk_allocator a;
    a.userdata = nk_handle_ptr(o);
    a.alloc = oom_alloc_fn;
    a.free = oom_free_fn;
    return a;
}

/* OOM_CHECK works even with NDEBUG: a failed check is recorded and the process
 * exits non-zero, but execution continues so later invariants get reported too. */
static void oom_check(int ok, const char *msg, int line)
{
    if (ok) printf("[OOM][CHECK][ok] %s\n", msg);
    else {
        oom_checks_failed++;
        printf("[OOM][CHECK][FAIL] line %d: %s\n", line, msg);
    }
    fflush(stdout);
}
#define OOM_CHECK(cond, msg) oom_check((cond) != 0, (msg), __LINE__)

static long oom_live_total(void)
{
    long n = 0;
    int i;
    for (i = 0; i < oom_block_used; ++i) if (oom_blocks[i].alive) n++;
    return n;
}

static void oom_dump_live(void)
{
    int i, shown = 0;
    long total = oom_live_total();
    printf("[OOM][LIVE] outstanding blocks=%ld\n", total);
    for (i = 0; i < oom_block_used && shown < 12; ++i) {
        if (!oom_blocks[i].alive) continue;
        shown++;
        printf("          %p size=%lu owner='%s' alloc#%d\n", oom_blocks[i].ptr,
            (unsigned long)oom_blocks[i].size, oom_owners[oom_blocks[i].owner].name,
            oom_blocks[i].ordinal);
    }
    if (total > shown) printf("          ... %ld more\n", total - shown);
}

static void oom_stats(void)
{
    int i;
    for (i = 0; i < OOM_MAX_OWNERS; ++i) {
        struct oom_owner *o = &oom_owners[i];
        if (!o->calls && !o->frees) continue;
        printf("[OOM][OWNER] '%s' calls=%ld fresh=%ld realloc=%ld frees=%ld live=%ld peak=%ld injected=%ld\n",
            o->name, o->calls, o->fresh, o->reallocs, o->frees, o->live, o->peak_live, o->injected);
    }
}

/* Verdict line consumed by tests/run_oom_tests.py. Fields through injected=
 * are parsed by RESULT_RE; the trailing canary= field is informational. */
static void oom_finish(const char *tag, long fail_at)
{
    long live = oom_live_total();
    int rc = 0;
    const char *verdict = "PASS";

    if (oom_checks_failed || oom_canary_violations) {
        verdict = oom_canary_violations ? "FAIL-FREE-VIOLATION" : "FAIL-INVARIANT";
        rc = oom_canary_violations ? OOM_EXIT_VIOLATION : OOM_EXIT_CHECK;
        if (oom_checks_failed && oom_canary_violations) rc = OOM_EXIT_VIOLATION;
    }
    else if (oom_double_frees || oom_foreign_frees || oom_wrong_owner_frees) {
        verdict = "FAIL-FREE-VIOLATION"; rc = OOM_EXIT_VIOLATION;
    } else if (live) { verdict = "FAIL-LEAK"; rc = OOM_EXIT_VIOLATION; }

    oom_stats();
    if (live) oom_dump_live();
    oom_quarantine_flush();
    printf("[OOM][RESULT] tag=%s fail_at=%ld verdict=%s checks_failed=%ld dbl=%ld foreign=%ld "
        "wrong=%ld live=%ld injected=%ld canary=%ld\n",
        tag, fail_at, verdict, oom_checks_failed, oom_double_frees, oom_foreign_frees,
        oom_wrong_owner_frees, live,
        oom_owners[0].injected + oom_owners[1].injected + oom_owners[2].injected +
        oom_owners[3].injected, oom_canary_violations);
    fflush(stdout);
    exit(rc);
}

#endif /* NK_OOM_COMMON_H */
