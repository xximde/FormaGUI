/* Self-contained OOM-injection harness for the Nuklear allocation-failure tests.
 *
 * Toolchain note (measured, not assumed): MinGW-w64 gcc 16.2 ucrt-posix-seh in
 * F:\System\mingw64 ships no libasan/libubsan/liblsan, so Address/Undefined/
 * Leak-Sanitizer cannot be linked here. Faults are instead made observable by:
 *   1. placing every block flush against PAGE_NOACCESS guard pages (out-of-bounds
 *      and use-after-free become real access violations),
 *   2. a vectored exception handler that attributes the fault and exits 86,
 *   3. an owner registry that detects double frees, wrong-allocator frees and
 *      leaks without any sanitizer.
 * Every allocation attempt can be turned into NULL with fail_at=N.
 */
#ifndef NK_OOM_COMMON_H
#define NK_OOM_COMMON_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#define OOM_EXIT_CHECK      1   /* an invariant check failed                   */
#define OOM_EXIT_VIOLATION  2   /* double free / foreign free / leak detected  */
#define OOM_EXIT_FAULT      86  /* guard page or NULL access caught by the VEH */

#define OOM_MAX_BLOCKS 4096
#define OOM_MAX_OWNERS 8

struct oom_block {
    void *region;
    SIZE_T region_bytes;
    void *ptr;
    SIZE_T size;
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
static long oom_checks_failed;
static int oom_trace_on;
static SIZE_T oom_pagesize;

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

static void oom_print_ip(const char *tag, void *ip)
{
    HMODULE mod = GetModuleHandleA(NULL);
    if (mod) {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)mod;
        ULONG_PTR pref = 0;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((char *)mod + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) pref = (ULONG_PTR)nt->OptionalHeader.ImageBase;
        }
        printf("%s %p (addr2line: 0x%llx)\n", tag, ip,
            (unsigned long long)(pref + (ULONG_PTR)((char *)ip - (char *)mod)));
    } else printf("%s %p\n", tag, ip);
}

static LONG CALLBACK oom_fault_handler(PEXCEPTION_POINTERS ep)
{
    PEXCEPTION_RECORD r;
    ULONG_PTR rw;
    if (!ep || !ep->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    r = ep->ExceptionRecord;
    if (r->ExceptionCode != (DWORD)EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;

    rw = r->ExceptionInformation[0];
    printf("\n[OOM][FAULT] %s violation at address %p",
        (rw == 0) ? "READ" : ((rw == 1) ? "WRITE" : "EXEC"),
        (void *)r->ExceptionInformation[1]);
    if ((unsigned long long)r->ExceptionInformation[1] < 0x10000ULL)
        printf("  => NULL-basis dereference (offset 0x%llx)",
            (unsigned long long)r->ExceptionInformation[1]);
    printf("\n");
    oom_print_ip("[OOM][FAULT] instruction:", (void *)r->ExceptionAddress);
    {
        void *stk[10];
        WORD n = (WORD)CaptureStackBackTrace(1, 10, stk, NULL), i;
        for (i = 0; i < n; ++i) oom_print_ip("[OOM][FAULT] stack:", stk[i]);
    }
    fflush(stdout);
    ExitProcess(OOM_EXIT_FAULT);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void oom_init(const char *title)
{
    SYSTEM_INFO si;
    int i;
    GetSystemInfo(&si);
    oom_pagesize = (SIZE_T)si.dwAllocationGranularity;
    if (oom_pagesize < 4096) oom_pagesize = 4096;
    for (i = 0; i < OOM_MAX_OWNERS; ++i) {
        oom_owners[i].id = i;
        oom_owners[i].name = "unnamed";
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    AddVectoredExceptionHandler(1, oom_fault_handler);
    printf("== %s ==\n", title);
    printf("[OOM][ENV] no asan/ubsan/lsan in this toolchain; guard pages + VEH + owner registry\n");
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
    SIZE_T page = oom_pagesize ? oom_pagesize : 4096;
    SIZE_T data_pages, total;
    DWORD protect;
    char *region, *use_end, *ptr;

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

    data_pages = (size + page - 1) / page;
    total = (data_pages + 2) * page;
    region = (char *)VirtualAlloc(NULL, total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!region) return NULL;
    VirtualProtect(region, page, PAGE_NOACCESS, &protect);
    use_end = region + total - page;
    VirtualProtect(use_end, page, PAGE_NOACCESS, &protect);
    ptr = use_end - size;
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
    /* realloc: copy the still-live part of the old block, then release it */
    if (old) {
        int i = oom_index_of(old);
        if (i >= 0) {
            SIZE_T keep = oom_blocks[i].size < size ? oom_blocks[i].size : size;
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
    VirtualFree(b->region, 0, MEM_RELEASE);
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

/* Verdict line consumed by tests/run_oom_tests.py. */
static void oom_finish(const char *tag, long fail_at)
{
    long live = oom_live_total();
    int rc = 0;
    const char *verdict = "PASS";

    if (oom_checks_failed) { verdict = "FAIL-INVARIANT"; rc = OOM_EXIT_CHECK; }
    else if (oom_double_frees || oom_foreign_frees || oom_wrong_owner_frees) {
        verdict = "FAIL-FREE-VIOLATION"; rc = OOM_EXIT_VIOLATION;
    } else if (live) { verdict = "FAIL-LEAK"; rc = OOM_EXIT_VIOLATION; }

    oom_stats();
    if (live) oom_dump_live();
    printf("[OOM][RESULT] tag=%s fail_at=%ld verdict=%s checks_failed=%ld dbl=%ld foreign=%ld "
        "wrong=%ld live=%ld injected=%ld\n",
        tag, fail_at, verdict, oom_checks_failed, oom_double_frees, oom_foreign_frees,
        oom_wrong_owner_frees, live,
        oom_owners[0].injected + oom_owners[1].injected + oom_owners[2].injected +
        oom_owners[3].injected);
    fflush(stdout);
    exit(rc);
}

#endif /* NK_OOM_COMMON_H */
