/* Shared diagnostics harness for the Nuklear audit regression tests.
 *
 * This toolchain (MinGW-w64 gcc 16.2) ships no libasan / libubsan, so Address-,
 * Undefined- and Leak-Sanitizer are unavailable. Violations are instead made
 * observable with three mechanisms that only *detect* faults, never create
 * them:
 *   1. every block handed out by a test allocator is placed flush against a
 *      PAGE_NOACCESS guard page (and preceded by one), so any read or write
 *      past the usable size raises a genuine access violation;
 *   2. a fault handler attributes the fault to the owning block and exits with
 *      NKTC_EXIT_GUARD_FAULT (Windows: VEH; POSIX: SIGSEGV/SIGBUS handler);
 *   3. a per-owner block registry tracks ownership, live blocks and live bytes,
 *      which detects wrong-allocator frees (HIGH-3) and leaks (HIGH-4).
 */
#ifndef NK_TEST_COMMON_H
#define NK_TEST_COMMON_H

#if defined(_WIN32)
#define NKTC_PLATFORM_WINDOWS 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#define NKTC_PLATFORM_POSIX 1
#include <sys/mman.h>
#include <unistd.h>
#include <signal.h>
#else
#error "nk_test_common: no fault-detection harness for this platform"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#define NKTC_EXIT_OK           0
#define NKTC_EXIT_GUARD_FAULT  86   /* access violation caught by the fault handler */

#define NKTC_MAX_BLOCKS  16384
#define NKTC_MAX_OWNERS  8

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
static size_t nktc_page_size;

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

#if NKTC_PLATFORM_WINDOWS
static LONG CALLBACK
nktc_fault_handler(PEXCEPTION_POINTERS ep)
{
    PEXCEPTION_RECORD r;
    ULONG_PTR rw;
    char desc[256];

    if (!ep || !ep->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    r = ep->ExceptionRecord;
    if (r->ExceptionCode != (DWORD)EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;

    rw = r->ExceptionInformation[0];
    nktc_describe_addr((void *)r->ExceptionInformation[1], desc, sizeof(desc));
    fprintf(stderr, "\n[NKTC][GUARD-FAULT] %s violation at address %p",
        (rw == 0) ? "READ" : ((rw == 1) ? "WRITE" : "EXEC/DEPEND"),
        (void *)r->ExceptionInformation[1]);
    fprintf(stderr, "  (faulting instruction %p)", (void *)r->ExceptionAddress);
    {
        HMODULE mod = GetModuleHandleA(NULL);
        ULONG_PTR pref = 0;
        if (mod) {
            PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)mod;
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((char *)mod + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE)
                    pref = (ULONG_PTR)nt->OptionalHeader.ImageBase;
            }
        }
        fprintf(stderr, "\n[NKTC][GUARD-FAULT] faulting IP %p (module base %p); resolve with:\n",
            (void *)r->ExceptionAddress, (void *)mod);
        fprintf(stderr, "[NKTC][GUARD-FAULT]     addr2line -f -C -i -e <this .exe> 0x%llx\n",
            (unsigned long long)(pref + (ULONG_PTR)((char *)r->ExceptionAddress - (char *)mod)));
        {
            /* return addresses of the faulting thread, same translation */
            void *stack[12];
            WORD n = (WORD)CaptureStackBackTrace(1, 12, stack, NULL);
            WORD i;
            fprintf(stderr, "[NKTC][GUARD-FAULT] stack (addr2line-ready): ");
            for (i = 0; i < n; ++i)
                fprintf(stderr, "0x%llx ",
                    (unsigned long long)(pref + (ULONG_PTR)((char *)stack[i] - (char *)mod)));
            fprintf(stderr, "\n");
        }
    }
    fprintf(stderr, "\n[NKTC][GUARD-FAULT] attribution: %s\n", desc);
    fprintf(stderr, "[NKTC][RESULT] out-of-bounds memory access CONFIRMED by guard page\n");
    fflush(stdout);
    fflush(stderr);
    ExitProcess(NKTC_EXIT_GUARD_FAULT);
    return EXCEPTION_CONTINUE_SEARCH;
}
#else /* POSIX */
static void
nktc_fault_handler(int sig, siginfo_t *info, void *ucontext)
{
    char desc[256];
    (void)ucontext;
    /* Faulting IP extraction from ucontext_t is not portable across libc
     * implementations; si_addr + the block registry are enough to attribute
     * the violation. The process exits, so async-signal safety of the
     * fprintf-based reporting matches the Windows VEH behaviour. */
    if (!info) return;
    nktc_describe_addr(info->si_addr, desc, sizeof(desc));
    fprintf(stderr, "\n[NKTC][GUARD-FAULT] %s violation at address %p",
        (sig == SIGBUS) ? "BUS" : "SEGFAULT", info->si_addr);
    fprintf(stderr, "\n[NKTC][GUARD-FAULT] attribution: %s\n", desc);
    fprintf(stderr, "[NKTC][RESULT] out-of-bounds memory access CONFIRMED by guard page\n");
    fflush(stdout);
    fflush(stderr);
    _exit(NKTC_EXIT_GUARD_FAULT);
}
#endif

static void
nktc_init(const char *title)
{
    int i;
#if NKTC_PLATFORM_WINDOWS
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    nktc_page_size = (SIZE_T)si.dwAllocationGranularity;
    if (nktc_page_size < 4096) nktc_page_size = 4096;
#else
    long ps = sysconf(_SC_PAGESIZE);
    nktc_page_size = (ps > 0) ? (size_t)ps : 4096;
#endif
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
    /* keep output readable even when the process dies on a guard page */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#if NKTC_PLATFORM_WINDOWS
    AddVectoredExceptionHandler(1, nktc_fault_handler);
#else
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = nktc_fault_handler;
        sa.sa_flags = SA_SIGINFO;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGBUS, &sa, NULL);
    }
#endif
    printf("================================================================\n");
    printf("== %s\n", title);
#if NKTC_PLATFORM_WINDOWS
    printf("== harness: page-guarded allocator + owner registry + VEH (no asan/ubsan in toolchain)\n");
#else
    printf("== harness: page-guarded allocator + owner registry + SIGSEGV (no asan/ubsan in toolchain)\n");
#endif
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
    size_t page = nktc_page_size ? nktc_page_size : 4096;
    size_t data_pages, total;
    char *region, *use_end, *ptr;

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
    data_pages = (size + page - 1) / page;
    total = (data_pages + 2) * page;
#if NKTC_PLATFORM_WINDOWS
    {
        DWORD protect;
        region = (char *)VirtualAlloc(NULL, total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!region) return NULL;
        VirtualProtect(region, page, PAGE_NOACCESS, &protect);
        use_end = region + total - page;
        VirtualProtect(use_end, page, PAGE_NOACCESS, &protect);
    }
#else
    region = (char *)mmap(NULL, total, PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (region == MAP_FAILED) return NULL;
    if (mprotect(region, page, PROT_NONE) != 0) {
        munmap(region, total);
        return NULL;
    }
    use_end = region + total - page;
    if (mprotect(use_end, page, PROT_NONE) != 0) {
        munmap(region, total);
        return NULL;
    }
#endif
    ptr = use_end - size;           /* usable block ends flush against the guard page */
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
#if NKTC_PLATFORM_WINDOWS
    VirtualFree(b->region, 0, MEM_RELEASE);
#else
    munmap(b->region, b->region_bytes);
#endif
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
    printf("          wrong-allocator frees=%ld, foreign frees=%ld\n",
        nktc_wrong_owner_frees, nktc_foreign_frees);
    fflush(stdout);
}

static int
nktc_live_of_owner(int owner_id)
{
    return (int)nktc_owner_tbl[owner_id].live;
}

/* Direct access to one guarded block (used where a test needs an input buffer
 * whose exact end coincides with a guard page). */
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
