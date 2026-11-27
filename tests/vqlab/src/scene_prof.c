/* Profiler: CPU frame timing, process RAM, VRAM, allocation counting,
 * init/rebuild cost. FormaGUI public API only. The labfork-only stats
 * (GPU timer queries, per-frame draw/vertex/upload counters) are not part
 * of the production backend and are intentionally absent here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>

/* Lab seam: FormaWindow is opaque here; the accessor only forwards. */
extern bool forma_platform_font_atlas_size(const void *window, int *width,
                                           int *height);

#include "vqlab.h"

#define PROF_W 800
#define PROF_H 600
#define PROF_MAX_FRAMES 2048

/* ------------------------------------------------------------------ */
/* Process-wide allocation counters. Windows/MinGW: user-defined malloc/
 * calloc/realloc/free override the CRT import for every statically linked
 * caller (FormaGUI core, Nuklear, SDL, this harness). The real CRT heap
 * functions are resolved through ucrtbase/msvcrt exports once, on first
 * use, so the hooks never recurse into themselves. Hooks never allocate
 * or printf. Not available on non-Windows hosts (counters stay zero and
 * the manifest says so). */

#ifdef _WIN32
static void *prof_real_malloc;
static void *prof_real_calloc;
static void *prof_real_realloc;
static void *prof_real_free;
static void *prof_real_msize;

static volatile unsigned long prof_allocs;
static volatile unsigned long prof_frees;
static volatile unsigned long long prof_alloc_bytes;
static volatile unsigned long long prof_free_bytes;

static void prof_resolve_crt(void) {
    HMODULE crt = GetModuleHandleA("ucrtbase.dll");
    if (!crt) crt = GetModuleHandleA("msvcrt.dll");
    if (!crt) return;
    if (!prof_real_malloc) prof_real_malloc = (void *)GetProcAddress(crt, "malloc");
    if (!prof_real_calloc) prof_real_calloc = (void *)GetProcAddress(crt, "calloc");
    if (!prof_real_realloc) prof_real_realloc = (void *)GetProcAddress(crt, "realloc");
    if (!prof_real_free) prof_real_free = (void *)GetProcAddress(crt, "free");
    if (!prof_real_msize) prof_real_msize = (void *)GetProcAddress(crt, "_msize");
}

static size_t prof_block_size(void *p) {
    if (!p || !prof_real_msize) return 0;
    return ((size_t (*)(void *))prof_real_msize)(p);
}

void *malloc(size_t n) {
    if (!prof_real_malloc) prof_resolve_crt();
    void *p = ((void *(*)(size_t))prof_real_malloc)(n);
    if (p) {
        prof_allocs++;
        prof_alloc_bytes += prof_block_size(p);
    }
    return p;
}

void *calloc(size_t a, size_t b) {
    if (!prof_real_calloc) prof_resolve_crt();
    void *p = ((void *(*)(size_t, size_t))prof_real_calloc)(a, b);
    if (p) {
        prof_allocs++;
        prof_alloc_bytes += prof_block_size(p);
    }
    return p;
}

void *realloc(void *old, size_t n) {
    if (!prof_real_realloc) prof_resolve_crt();
    size_t old_size = prof_block_size(old);
    void *p = ((void *(*)(void *, size_t))prof_real_realloc)(old, n);
    if (p && p != old) {
        /* Moved: alloc/free pair. In-place growth is not counted. */
        prof_allocs++;
        prof_frees++;
        prof_alloc_bytes += prof_block_size(p);
        prof_free_bytes += old_size;
    }
    return p;
}

void free(void *p) {
    if (!prof_real_free) prof_resolve_crt();
    if (p) {
        prof_frees++;
        prof_free_bytes += prof_block_size(p);
    }
    ((void (*)(void *))prof_real_free)(p);
}
#endif /* _WIN32 */

/* ------------------------------------------------------------------ */
/* Timing / percentile helpers */

typedef struct {
    double cpu_ms[PROF_MAX_FRAMES];
    int n;
} ProfSamples;

static double prof_ms_between(Uint64 t0, Uint64 t1) {
    return (double)(t1 - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static void prof_sort(double *a, int n) {
    for (int i = 1; i < n; i++) {
        double v = a[i];
        int j = i - 1;
        while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
        a[j + 1] = v;
    }
}

static double prof_pctl(double *sorted, int n, double p) {
    if (n <= 0) return 0.0;
    double idx = p * (double)(n - 1);
    int lo = (int)idx;
    int hi = lo + 1 < n ? lo + 1 : lo;
    double f = idx - (double)lo;
    return sorted[lo] * (1.0 - f) + sorted[hi] * f;
}

static void prof_stats_line(FILE *m, const char *label, const double *v, int n) {
    if (n <= 0) {
        fprintf(m, "STATS %s: no samples\n", label);
        return;
    }
    double sum = 0.0, mn = v[0], mx = v[0];
    for (int i = 0; i < n; i++) {
        sum += v[i];
        if (v[i] < mn) mn = v[i];
        if (v[i] > mx) mx = v[i];
    }
    double *tmp = malloc((size_t)n * sizeof(double));
    if (tmp) {
        memcpy(tmp, v, (size_t)n * sizeof(double));
        prof_sort(tmp, n);
        fprintf(m, "STATS %s n=%d mean=%.4f min=%.4f p50=%.4f p95=%.4f p99=%.4f max=%.4f\n",
                label, n, sum / n, mn, prof_pctl(tmp, n, 0.50),
                prof_pctl(tmp, n, 0.95), prof_pctl(tmp, n, 0.99), mx);
        free(tmp);
    } else {
        fprintf(m, "STATS %s n=%d mean=%.4f min=%.4f max=%.4f (unsorted)\n",
                label, n, sum / n, mn, mx);
    }
}

/* Measured frame window: warmup renders, then per-frame CPU timing. */
static void prof_measure(FormaWindow *window, FILE *m, int warmup, int frames,
                         ProfSamples *s) {
    if (frames > PROF_MAX_FRAMES) frames = PROF_MAX_FRAMES;
    for (int i = 0; i < warmup; i++) forma_window_render(window);
    for (int i = 0; i < frames; i++) {
        Uint64 f0 = SDL_GetPerformanceCounter();
        forma_window_render(window);
        Uint64 f1 = SDL_GetPerformanceCounter();
        s->cpu_ms[i] = prof_ms_between(f0, f1);
        fprintf(m, "FRAME %d cpu_ms=%.4f\n", i, s->cpu_ms[i]);
    }
    s->n = frames;
}

static void prof_report(FILE *m, const char *phase, ProfSamples *s) {
    fprintf(m, "PHASE %s frames=%d\n", phase, s->n);
    prof_stats_line(m, "cpu_ms", s->cpu_ms, s->n);
}

/* ------------------------------------------------------------------ */
/* Process memory / VRAM */

static void prof_process_mem(long long *working_set, long long *private_bytes) {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc;
    memset(&pmc, 0, sizeof(pmc));
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc));
    *working_set = (long long)pmc.WorkingSetSize;
    *private_bytes = (long long)pmc.PrivateUsage;
#else
    FILE *f = fopen("/proc/self/status", "r");
    *working_set = -1;
    *private_bytes = -1;
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "VmRSS:", 6) == 0)
                *working_set = atoll(line + 6) * 1024;
            else if (strncmp(line, "VmSize:", 7) == 0)
                *private_bytes = atoll(line + 7) * 1024;
        }
        fclose(f);
    }
#endif
}

/* NVX_gpu_memory_info (vendor extension, absent from glad): */
#define PROF_GL_GPU_MEM_INFO_CURRENT_AVAILABLE 0x9049
#define PROF_GL_GPU_MEM_INFO_DEDICATED 0x9047

static bool prof_vram(long long *avail_kb, long long *dedicated_kb) {
    GLint cur = 0, ded = 0;
    glGetIntegerv(PROF_GL_GPU_MEM_INFO_CURRENT_AVAILABLE, &cur);
    glGetIntegerv(PROF_GL_GPU_MEM_INFO_DEDICATED, &ded);
    if (cur == 0 && ded == 0) return false;
    *avail_kb = cur;
    *dedicated_kb = ded;
    return true;
}

static void prof_alloc_delta(const char *phase,
                             unsigned long a0, unsigned long f0,
                             unsigned long long ab0, unsigned long long fb0) {
#ifdef _WIN32
    printf("[prof] %s allocs: +allocs=%lu (+freed=%lu, live=%ld) bytes +%.1fKB\n",
           phase, prof_allocs - a0, prof_frees - f0,
           (long)(prof_allocs - prof_frees),
           (double)(prof_alloc_bytes - ab0) / 1024.0);
#else
    (void)phase; (void)a0; (void)f0; (void)ab0; (void)fb0;
#endif
}

/* ------------------------------------------------------------------ */
/* Measurement driver for one UI configuration */

typedef struct {
    const char *scene;
    FILE *m;
} ProfEnv;

/* One steady-state measurement + summary + allocation accounting. */
static void prof_run(FormaWindow *window, ProfEnv *env, const char *phase,
                     int frames) {
    ProfSamples s;
    memset(&s, 0, sizeof(s));
    unsigned long a0 = 0, f0 = 0;
    unsigned long long ab0 = 0, fb0 = 0;
#ifdef _WIN32
    a0 = prof_allocs; f0 = prof_frees;
    ab0 = prof_alloc_bytes; fb0 = prof_free_bytes;
#endif
    prof_measure(window, env->m, 60, frames, &s);
    prof_report(env->m, phase, &s);
    prof_alloc_delta(phase, a0, f0, ab0, fb0);
    printf("[prof] %s/%s: %d frames\n", env->scene, phase, s.n);
}

/* ------------------------------------------------------------------ */
/* Recycler bind callbacks */

static unsigned prof_rc_template(uint64_t index, void *ud) {
    (void)ud;
    return (unsigned)(index / 2500) + 1;
}

static FormaWidget *prof_rc_create(unsigned tid, void *ud) {
    FormaWindow *window = (FormaWindow *)ud;
    static const FormaColor bgs[4] = {
        {58, 62, 78, 255, true}, {70, 74, 92, 255, true},
        {52, 78, 70, 255, true}, {78, 60, 72, 255, true}};
    FormaWidget *row = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(36.0f),
        .padding = forma_padding(10.0f), .background = bgs[tid - 1]));
    forma_widget_add(row, forma_label_create(window, forma_label_config(
        .text = "recycler row", .width = forma_size_fixed(160.0f),
        .height = forma_size_fill())));
    return row;
}

static void prof_rc_bind(FormaWidget *item, uint64_t index, void *ud) {
    (void)ud;
    forma_widget_set_background(item, (index & 1) ? forma_rgb(40, 44, 60)
                                                  : forma_rgb(46, 50, 66));
}

/* ------------------------------------------------------------------ */
/* Scenes */

static void scene_prof_grid(FormaWindow *window, ProfEnv *env,
                            int rows, int cols) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(8.0f), .spacing = forma_spacing(4.0f)));
    for (int r = 0; r < rows; r++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fill(), .height = forma_size_fixed(20.0f),
            .spacing = forma_spacing(4.0f)));
        forma_widget_add(root, row);
        for (int c = 0; c < cols; c++) {
            FormaWidget *cell = forma_box_create(window, forma_box_config(
                .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
                .width = forma_size_fixed(13.0f), .height = forma_size_fixed(20.0f),
                .background = ((r + c) & 1) ? forma_rgb(40, 44, 60)
                                            : forma_rgb(46, 50, 66)));
            forma_widget_add(row, cell);
            forma_widget_add(cell, forma_label_create(window, forma_label_config(
                .text = "x")));
        }
    }
    forma_window_set_root(window, root);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
}

static void scene_prof_small(FormaWindow *window, ProfEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)));
    for (int i = 0; i < 4; i++) {
        char text[64];
        snprintf(text, sizeof(text), "small label %d", i);
        forma_widget_add(root, forma_label_create(window, forma_label_config(
            .text = text)));
    }
    FormaWidget *row = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(40.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, row);
    forma_widget_add(row, forma_button_create(window, forma_button_config(
        .name = "prof_btn", .text = "Button",
        .width = forma_size_fixed(110.0f), .height = forma_size_fill())));
    forma_widget_add(row, forma_checkbox_create(window, forma_checkbox_config(
        .name = "prof_cb", .width = forma_size_fixed(28.0f),
        .height = forma_size_fill())));
    forma_widget_add(row, forma_switch_create(window, forma_switch_config(
        .name = "prof_sw", .width = forma_size_fixed(56.0f),
        .height = forma_size_fill())));
    forma_widget_add(root, forma_slider_create(window, forma_slider_config(
        .name = "prof_slider", .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(25.0f), .width = forma_size_fixed(240.0f),
        .height = forma_size_fill())));
    forma_widget_add(root, forma_input_create(window, forma_input_config(
        .name = "prof_input", .text = "text field",
        .width = forma_size_fixed(200.0f), .height = forma_size_fill())));
    forma_window_set_root(window, root);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
}

static void scene_prof_text(FormaWindow *window, ProfEnv *env,
                            const char *font_path) {
    if (font_path) {
        FormaFont *font = forma_font_load(window, font_path, 13.0f);
        if (font) forma_window_set_font(window, font);
    }
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(10.0f), .spacing = forma_spacing(2.0f)));
    static const char *words =
        "retained tree measures text once per layout pass, the command buffer "
        "keeps glyph quads until the render tail clears it";
    for (int i = 0; i < 300; i++) {
        char text[192];
        snprintf(text, sizeof(text), "%s — sample %d of the text-heavy load",
                 words, i);
        forma_widget_add(root, forma_label_create(window, forma_label_config(
            .text = text)));
    }
    forma_window_set_root(window, root);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
}

static void scene_prof_prims(FormaWindow *window, ProfEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill()));
    /* 8 backdrop-blur panels (FBO passes) + 120 rounded boxes laid out
     * over the window. */
    for (int i = 0; i < 8; i++) {
        FormaWidget *p = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fixed(150.0f), .height = forma_size_fixed(90.0f),
            .background = forma_rgba(30, 30, 40, 200),
            .radius = forma_metric(10.0f),
            .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(6.0f)))));
        forma_widget_add(root, p);
        forma_widget_set_position(p, forma_pos_px(20.0f + 78.0f * (float)(i % 8)),
                                  forma_pos_px(40.0f + 100.0f * (float)(i / 4)));
    }
    for (int i = 0; i < 120; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fixed(70.0f), .height = forma_size_fixed(36.0f),
            .background = forma_rgba((unsigned char)(40 + i),
                                     (unsigned char)(80 + (i * 3) % 120),
                                     (unsigned char)(60 + (i * 7) % 150), 180),
            .radius = forma_metric(9.0f)));
        forma_widget_add(root, b);
        forma_widget_set_position(b, forma_pos_px(10.0f + 6.0f * (float)(i % 60)),
                                  forma_pos_px(300.0f + 40.0f * (float)(i / 60)));
    }
    forma_window_set_root(window, root);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
}

static void scene_prof_scroll(FormaWindow *window, ProfEnv *env, int rows) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(8.0f)));
    FormaWidget *list = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .name = "prof_list",
        .width = forma_size_fill(), .height = forma_size_fill(),
        .scrollable = forma_bool(true), .spacing = forma_spacing(2.0f)));
    forma_widget_add(root, list);
    for (int i = 0; i < rows; i++) {
        char text[48];
        snprintf(text, sizeof(text), "scroll row %d", i);
        forma_widget_add(list, forma_label_create(window, forma_label_config(
            .text = text)));
    }
    forma_window_set_root(window, root);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
}

static void scene_prof_recycler(FormaWindow *window, ProfEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(12.0f)));
    FormaWidget *rc = forma_recycler_create(window, forma_recycler_config(
        .name = "prof_rc", .direction = FORMA_BOX_VERTICAL,
        .width = forma_size_fill(), .height = forma_size_fill(),
        .spacing = forma_spacing(6.0f), .scrollable = forma_bool(true),
        .default_item_height = forma_metric(36.0f),
        .template_fn = prof_rc_template,
        .max_instances = 64, .overscan = forma_metric(2.0f)));
    if (!rc) {
        fprintf(env->m, "ERROR recycler create failed\n");
        return;
    }
    forma_widget_add(root, rc);
    forma_window_set_root(window, root);

    FormaRecyclerTemplate tmpl[4] = {
        {.template_id = 1, .create = prof_rc_create, .bind = prof_rc_bind, .userdata = window},
        {.template_id = 2, .create = prof_rc_create, .bind = prof_rc_bind, .userdata = window},
        {.template_id = 3, .create = prof_rc_create, .bind = prof_rc_bind, .userdata = window},
        {.template_id = 4, .create = prof_rc_create, .bind = prof_rc_bind, .userdata = window},
    };
    for (int i = 0; i < 4; i++) forma_recycler_add_template(rc, &tmpl[i]);
    forma_recycler_set_count(rc, 10000);
    forma_window_invalidate(window);
    prof_run(window, env, "steady", 240);
    /* Allocation-growth probe: 4x longer window. Linear growth in
     * allocs-per-frame between the phases means a leak; a plateau means
     * cache warmup. */
    prof_run(window, env, "extended", 960);
}

/* Font atlas rebuild + widget churn cost (public API timings only). */
static void scene_prof_rebuild(FormaWindow *window, ProfEnv *env,
                               const char *font_path) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(10.0f), .spacing = forma_spacing(4.0f)));
    forma_window_set_root(window, root);

    FormaFont *font = NULL;
    if (font_path) {
        font = forma_font_load(window, font_path, 13.0f);
        if (font) forma_window_set_font(window, font);
    }
    if (!font) {
        fprintf(env->m, "ERROR font load failed: %s\n", font_path ? font_path : "-");
        return;
    }

    Uint64 t0, t1;
    double ms;

    for (int i = 0; i < 30; i++) forma_window_render(window);

    t0 = SDL_GetPerformanceCounter();
    bool ok20 = forma_font_set_size(font, 20.0f);
    t1 = SDL_GetPerformanceCounter();
    ms = prof_ms_between(t0, t1);
    fprintf(env->m, "REBUILD font_set_size_13_to_20 ok=%d cpu_ms=%.4f\n",
            ok20 ? 1 : 0, ms);
    forma_window_render(window);

    t0 = SDL_GetPerformanceCounter();
    bool ok13 = forma_font_set_size(font, 13.0f);
    t1 = SDL_GetPerformanceCounter();
    ms = prof_ms_between(t0, t1);
    fprintf(env->m, "REBUILD font_set_size_20_to_13 ok=%d cpu_ms=%.4f\n",
            ok13 ? 1 : 0, ms);
    forma_window_render(window);

    /* Widget churn: create + destroy 500 labels under a detached parent.
     * forma_widget_delete frees the whole subtree in one call. */
    FormaWidget *churn = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL)));
    t0 = SDL_GetPerformanceCounter();
    for (int i = 0; i < 500; i++) {
        char text[32];
        snprintf(text, sizeof(text), "churn %d", i);
        forma_widget_add(churn, forma_label_create(window, forma_label_config(
            .text = text)));
    }
    t1 = SDL_GetPerformanceCounter();
    fprintf(env->m, "REBUILD widget_create_500 cpu_ms=%.4f\n", prof_ms_between(t0, t1));
    t0 = SDL_GetPerformanceCounter();
    bool del_ok = forma_widget_delete(churn);
    t1 = SDL_GetPerformanceCounter();
    fprintf(env->m, "REBUILD widget_delete_subtree_501 ok=%d cpu_ms=%.4f\n",
            del_ok ? 1 : 0, prof_ms_between(t0, t1));
    forma_window_render(window);
}

/* ------------------------------------------------------------------ */
/* Entry */

bool vqlab_scene_prof(const char *scene, const VqlabArgs *args) {
    char mpath[600];
    snprintf(mpath, sizeof(mpath), "%s", args->out);
    FILE *m = fopen(mpath, "w");
    if (!m) {
        fprintf(stderr, "prof: manifest open failed: %s\n", mpath);
        return false;
    }

#ifdef _WIN32
    prof_resolve_crt();
    if (!prof_real_malloc) {
        fprintf(stderr, "prof: CRT resolution failed\n");
        fclose(m);
        return false;
    }
#endif

    long long ws0 = 0, priv0 = 0;
    long long vram0 = 0, ded0 = 0;

    Uint64 init0 = SDL_GetPerformanceCounter();
    FormaWindow *window = forma_window_create(forma_window_config(
        .title = "vqlab-forma-prof", .width = PROF_W, .height = PROF_H,
        .resizable = true, .root_color = forma_rgb(28, 30, 38)));
    Uint64 init1 = SDL_GetPerformanceCounter();
    if (!window) {
        fprintf(stderr, "prof: forma_window_create failed\n");
        fclose(m);
        return false;
    }
    if (g_vqlab_visible) vqlab_show_lab_windows();
    fprintf(m, "INIT window_create_ms=%.4f\n", prof_ms_between(init0, init1));
    fprintf(m, "INIT gl_renderer=%s gl_version=%s\n",
            (const char *)glGetString(GL_RENDERER),
            (const char *)glGetString(GL_VERSION));

    SDL_GL_SetSwapInterval(0); /* benchmarking: no vsync */
    int interval = 0;
    SDL_GL_GetSwapInterval(&interval);
    fprintf(m, "INIT swap_interval=%d (requested 0)\n", interval);

    prof_process_mem(&ws0, &priv0);
    bool have_vram = prof_vram(&vram0, &ded0);
    fprintf(m, "INIT ram_workingset=%.1fMB ram_private=%.1fMB\n",
            (double)ws0 / (1024.0 * 1024.0), (double)priv0 / (1024.0 * 1024.0));
    if (have_vram)
        fprintf(m, "INIT vram_available=%.1fMB vram_dedicated=%.1fMB (NVX)\n",
                (double)vram0 / 1024.0, (double)ded0 / 1024.0);
    else
        fprintf(m, "INIT vram=unavailable\n");

    /* First frame: shader compile, buffer growth, atlas upload land here. */
    Uint64 first0 = SDL_GetPerformanceCounter();
    forma_window_render(window);
    Uint64 first1 = SDL_GetPerformanceCounter();
    fprintf(m, "INIT first_frame_ms=%.4f\n", prof_ms_between(first0, first1));

    {
        int aw = 0, ah = 0;
        if (forma_platform_font_atlas_size(window, &aw, &ah))
            fprintf(m, "ATLAS %dx%d (%.2fMB rgba32)\n", aw, ah,
                    (double)aw * (double)ah * 4.0 / (1024.0 * 1024.0));
    }

    ProfEnv env = {scene, m};
    char font_path[512];
    font_path[0] = 0;
    if (args->font_dir)
        snprintf(font_path, sizeof(font_path), "%s/text.ttf", args->font_dir);

    bool ok = true;
    if (strcmp(scene, "prof_small") == 0) {
        scene_prof_small(window, &env);
    } else if (strcmp(scene, "prof_medium") == 0) {
        scene_prof_grid(window, &env, 10, 20);
    } else if (strcmp(scene, "prof_large") == 0) {
        scene_prof_grid(window, &env, 40, 50);
    } else if (strcmp(scene, "prof_text") == 0) {
        scene_prof_text(window, &env, font_path[0] ? font_path : NULL);
    } else if (strcmp(scene, "prof_prims") == 0) {
        scene_prof_prims(window, &env);
    } else if (strcmp(scene, "prof_scroll5k") == 0) {
        scene_prof_scroll(window, &env, 5000);
    } else if (strcmp(scene, "prof_recycler10k") == 0) {
        scene_prof_recycler(window, &env);
    } else if (strcmp(scene, "prof_rebuild") == 0) {
        scene_prof_rebuild(window, &env, font_path[0] ? font_path : NULL);
        ProfSamples s;
        memset(&s, 0, sizeof(s));
        prof_measure(window, m, 30, 120, &s);
        prof_report(m, "steady_after_rebuild", &s);
    } else {
        fprintf(stderr, "unknown prof scene: %s\n", scene);
        ok = false;
    }

    /* Final accounting. */
    long long ws1 = 0, priv1 = 0;
    long long vram1 = 0, ded1 = 0;
    prof_process_mem(&ws1, &priv1);
    bool have_vram1 = prof_vram(&vram1, &ded1);
    fprintf(m, "MEM ram_workingset=%.1fMB ram_private=%.1fMB delta_private=%.1fMB\n",
            (double)ws1 / (1024.0 * 1024.0), (double)priv1 / (1024.0 * 1024.0),
            (double)(priv1 - priv0) / (1024.0 * 1024.0));
    if (have_vram && have_vram1)
        fprintf(m, "MEM vram_available=%.1fMB delta_avail=%.2fMB\n",
                (double)vram1 / 1024.0, (double)(vram0 - vram1) / 1024.0);
#ifdef _WIN32
    fprintf(m, "MEM total_allocs=%lu total_frees=%lu live=%ld "
               "alloc_bytes=%.1fKB free_bytes=%.1fKB\n",
            prof_allocs, prof_frees, (long)(prof_allocs - prof_frees),
            (double)prof_alloc_bytes / 1024.0,
            (double)prof_free_bytes / 1024.0);
#else
    fprintf(m, "MEM alloc_counters=unavailable (non-Windows host)\n");
#endif
    fprintf(m, "DONE scene=%s\n", scene);

    fclose(m);
    forma_window_destroy(window);
    printf("[prof] scene=%s manifest=%s\n", scene, mpath);
    return ok;
}
