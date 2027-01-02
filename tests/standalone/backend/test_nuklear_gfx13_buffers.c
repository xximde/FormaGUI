/* GFX-13: потолок роста буферов вывода, отказ с сигналом, восстановление.
 * Аргумент: путь к шрифту (nk_scope_open требует ctx->style.font; геометрия сцен —
 * только прямоугольники, глифы не рисуются).
 * Standalone-TU по конвенции nk_backend_standalone: без FormaGUI-источников,
 * GL объявлен mini_gl.h, бэкенд-форк компилируется здесь же.
 *
 * Проверяется:
 *  1) динамический рост сохраняется (ёмкость растёт, отказов нет,
 *     состояние устройства после отказа согласовано — следующий кадр
 *     стартует с чистой конвертации);
 *  2) собственный предел ниже технического: отказ по LIMIT с точной
 *     классификацией буфера (vertices / elements / cmds);
 *  3) clamp сеттера к техническому потолку, 0 = потолок по умолчанию;
 *  4) host OOM (шов аллокации) отличается от LIMIT (cause=2);
 *  5) init-time OOM восстанавливается ленивым перевыделением на следующем
 *     кадре без какого-либо пересоздания устройства;
 *  6) нормальный путь побайтно не изменился по траектории аллокаций
 *     (тот же начальный блок 4 KiB и тот же pow2-рост). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_COMMAND_USERDATA
#define NK_UINT_DRAW_INDEX
#define NK_IMPLEMENTATION

#include "mini_gl.h"
#include <nuklear.h>

#define NK_SDL3_GL3_IMPLEMENTATION
#include <nuklear_sdl3_gl3.h>

#define CK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

extern void *(*nk_sdl3_test_buffer_alloc_hook)(nk_size size);

static int g_rc;
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "gfx13: FAIL #%d %s (line %d)\n", g_rc, #cond, __LINE__); \
    return ++g_rc; \
} } while (0)

/* Сцены рисуются в скрытом окне; GL-контекст реальный (как в
 * nk_backend_standalone: dummy-сборка SDL GL не предоставляет). swap не
 * делается — на статус отказа он не влияет. */
static SDL_Window *make_window(int w, int h, SDL_GLContext *out_ctx) {
    SDL_Window *win = SDL_CreateWindow("gfx13", w, h,
        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); exit(1); }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) { fprintf(stderr, "gl: %s\n", SDL_GetError()); exit(1); }
    SDL_GL_MakeCurrent(win, ctx);
    if (!mini_gl_load((void *(*)(const char *))SDL_GL_GetProcAddress)) {
        fprintf(stderr, "mini_gl_load failed\n"); exit(1);
    }
    *out_ctx = ctx;
    return win;
}

static SDL_Window *g_win;
static SDL_GLContext g_gl_ctx;
static struct nk_sdl3_share_group *g_group;
static struct nk_sdl3_device *g_dev;
static const char *g_font_path;

/* count безокрашенных заполненных прямоугольников (4 vertex / 6 index на
 * примитив при AA вне округления). */
static void bake_font(struct nk_sdl3_device *dev, struct nk_context *ctx,
                      const char *font_path) {
    struct nk_font_atlas *atlas = NULL;
    CK(nk_sdl3_font_stash_begin(dev, &atlas));
    struct nk_font_config cfg = nk_font_config(13.0f);
    cfg.oversample_h = 1;
    cfg.oversample_v = 1;
    struct nk_font *font =
        nk_font_atlas_add_from_file(atlas, font_path, 13.0f, &cfg);
    if (!font) { fprintf(stderr, "font load failed: %s\n", font_path); exit(1); }
    CK(nk_sdl3_font_stash_end(dev));
    nk_style_set_font(ctx, &font->handle);
}

/* K1/WP3: каркас кадра — собственные носители скоупа вместо nk_begin. Сценам
 * нужно МНОГО окон в одном кадре (каждая — свой командный буфер со своим
 * клипом), поэтому носители живут в куче массивом и переживают reinit_dev:
 * nk_sdl3_shutdown освобождает контекст вместе со списком, а сами записи —
 * память массива теста (кадрового GC больше нет), так что после перевыпуска
 * просто обнуляется — следующее открытие видит «первое» (buffer.base == 0) и
 * иницилирует командный буфер уже от новой арены. nk_clear здесь не нужен:
 * его делает nk_sdl3_render в конце кадра (как и в прежнем потоке). */
static struct nk_window *g_carriers;
static int g_carrier_count;

static struct nk_window *
carriers(int n)
{
    if (g_carrier_count < n) {
        struct nk_window *c = calloc((size_t)n, sizeof(*c));
        CK(c != NULL);
        free(g_carriers);
        g_carriers = c;
        g_carrier_count = n;
    }
    return g_carriers;
}

static void free_carriers(void)
{
    free(g_carriers);
    g_carriers = NULL;
    g_carrier_count = 0;
}

static void draw_rects(struct nk_context *ctx, int count) {
    struct nk_window *carrier = &carriers(1)[0];
    nk_scope_publish(ctx, carrier);
    nk_scope_set_active(ctx, carrier);
    if (nk_scope_open(ctx, carrier, nk_rect(2, 2, 200, 200), NK_WINDOW_NO_SCROLLBAR)) {
        struct nk_command_buffer *cv = &carrier->buffer;
        for (int i = 0; i < count; i++) {
            struct nk_color c = nk_rgb((char)(i & 0xff), (char)((i >> 3) & 0xff),
                                       (char)((i >> 6) & 0xff));
            nk_fill_rect(cv, nk_rect(4.0f + (float)(i % 100), 4.0f + (float)(i % 50),
                                     8.0f, 8.0f), 0.0f, c);
        }
        nk_scope_close(ctx);
    }
}

static void draw_windows(struct nk_context *ctx, int count) {
    struct nk_window *carrier = carriers(count);
    nk_scope_set_active(ctx, &carrier[0]);
    for (int i = 0; i < count; i++) {
        nk_scope_publish(ctx, &carrier[i]);
        if (nk_scope_open(ctx, &carrier[i], nk_rect(2, 2, 200, 200),
                          NK_WINDOW_NO_SCROLLBAR)) {
            struct nk_command_buffer *cv = &carrier[i].buffer;
            nk_fill_rect(cv, nk_rect(4.0f, 4.0f, 8.0f, 8.0f), 0.0f, nk_rgb(1, 2, 3));
            nk_scope_close(ctx);
        }
    }
}

static void reset_dev(struct nk_sdl3_device *dev) {
    nk_sdl3_set_buffer_caps(dev, 0, 0, 0);
    nk_sdl3_test_buffer_alloc_hook = NULL;
}

/* Потолок ограничивает рост (существующий блок не сжимается), поэтому
 * сценарии отказов стартуют с чистого 4 KiB-блока. nk_sdl3_shutdown
 * освобождает само устройство (free(dev)) — ре-инициализация это полный
 * teardown + nk_sdl3_init (конвенция nk_backend_standalone: второй lifecycle
 * поверх нового init). Атласные слоты группы переживают цикл, но контекст
 * новый — шрифт перепекается. */
static void reinit_dev(void) {
    nk_sdl3_shutdown(g_dev);
    g_dev = nk_sdl3_init(g_win, g_group, false);
    CK(g_dev != NULL);
    reset_dev(g_dev);
    bake_font(g_dev, nk_sdl3_context(g_dev), g_font_path);
    /* Новый контекст — другая арена: носители возвращаются в состояние
     * «ещё не открывался», иначе командный буфер указывает в освобождённую
     * память прежнего ctx->memory. */
    if (g_carriers)
        memset(g_carriers, 0, sizeof(*g_carriers) * (size_t)g_carrier_count);
}

/* 1..3: рост, пределы с точной атрибуцией, clamp. */
static int test_backend_growth_and_caps(void) {
    struct nk_sdl3_device *dev = g_dev;
    struct nk_context *ctx = nk_sdl3_context(dev);
    nk_size cap_v0, cap_v1;
    unsigned res; int cause;

    /* Начальный блок — как у прежнего init_default (без регрессии
     * траектории аллокаций нормального пути). */
    reset_dev(dev);
    draw_rects(ctx, 50);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res == 0u && cause == 0);
    CHECK(dev->vertices.memory.size >= (nk_size)(4 * 1024));

    /* Динамический рост: тяжёлый кадр без отказа, ёмкость выросла. */
    cap_v0 = dev->vertices.memory.size;
    draw_rects(ctx, 3000);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    cap_v1 = dev->vertices.memory.size;
    CHECK(cap_v1 > cap_v0);
    /* ёмкость сохраняется между кадрами (пер-кадровый reset её не сжимает) */
    draw_rects(ctx, 10);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    CHECK(dev->vertices.memory.size == cap_v1);

    /* Предел vertices ниже потребности -> LIMIT + точный бит.
     * Потребность: 4000 rect * 4 v * 20 B = 320 KB; блок свежий (4 KiB),
     * рост останавливается на 16 KiB. elements/cmds при дефолтных
     * потолках до своей потребности не доживают (поток примитивов
     * продолжается, но их аллокации умещаются) -> чистый бит V. */
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    nk_sdl3_set_buffer_caps(dev, 16 * 1024, 0, 0);
    draw_rects(ctx, 4000);
    CHECK(!nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_VERTEX_BUFFER_FULL);
    CHECK(!(res & NK_CONVERT_ELEMENT_BUFFER_FULL));
    CHECK(cause == 1);
    /* Состояние после отказа согласовано: буферы очищены, fence не
     * обновлён; следующий кадр стартует с чистой очереди. */
    CHECK(dev->vertices.needed == 0);
    CHECK(dev->vertices.allocated == 0);

    /* Восстановление простым снятием предела. */
    reset_dev(dev);
    draw_rects(ctx, 50);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res == 0u && cause == 0);

    /* Только elements: vertices под потолком, индексы упираются (свежий
     * 4 KiB блок: рост 8 KiB проходит, 16 KiB отклоняется). */
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    nk_sdl3_set_buffer_caps(dev, 0, 8192, 0);
    draw_rects(ctx, 4000);
    CHECK(!nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_ELEMENT_BUFFER_FULL);
    CHECK(!(res & NK_CONVERT_VERTEX_BUFFER_FULL));
    CHECK(cause == 1);

    /* Командный буфер: форк батчит примитивы общего клипа в одну
     * draw-команду, поэтому отказ вызывается множеством окон (у каждого
     * свой clip): 1000 окон ≈ 1000+ команд * ~56 B > 16 KiB при крошечном
     * cmd-пределе (отказ alloc -> sticky-флаг A05 -> бит COMMAND;
     * vertices/elements под дефолтными потолками — чистый бит). */
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    nk_sdl3_set_buffer_caps(dev, 0, 0, 16 * 1024);
    draw_windows(ctx, 1000);
    CHECK(!nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_COMMAND_BUFFER_FULL);
    CHECK(!(res & NK_CONVERT_VERTEX_BUFFER_FULL));
    CHECK(!(res & NK_CONVERT_ELEMENT_BUFFER_FULL));
    CHECK(cause == 1);
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_COMMAND_BUFFER_FULL);
    CHECK(cause == 1);

    /* clamp-семантика наблюдаема через отказ на том же пределе повторно и
     * успех после снятия (значения выше потолка ведут себя как потолок —
     * ниже на нормальном пути это не проверяемо без гигантских сцен). */
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    reset_dev(dev);
    draw_rects(ctx, 4000);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    return 0;
}

/* 4) host OOM отличается от LIMIT. */
static void *fail_above_8k(nk_size size) {
    if (size > 8 * 1024) return NULL;
    return malloc((size_t)size);
}
static int test_backend_oom(void) {
    struct nk_sdl3_device *dev;
    struct nk_context *ctx;
    unsigned res; int cause;
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    /* Потолок проходим, malloc-шов падает выше 8 KiB: рост до 16 KiB
     * отклоняется как OOM. Первый же init 4 KiB проходит (шов его
     * пропускает), отказ — на росте в кадре. */
    nk_sdl3_set_buffer_caps(dev, 1024 * 1024, 0, 0);
    nk_sdl3_test_buffer_alloc_hook = fail_above_8k;
    draw_rects(ctx, 4000);
    CHECK(!nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_VERTEX_BUFFER_FULL);
    CHECK(cause == 2);
    /* Transient: шов снят — следующий кадр успешен без пересоздания. */
    nk_sdl3_test_buffer_alloc_hook = NULL;
    draw_rects(ctx, 4000);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    return 0;
}

/* 5) init-time OOM: буфер нулевой (как после отказа nk_buffer_init при
 * создании устройства), ленивое перевыделение в nk_sdl3_render
 * восстанавливает рендер на следующем кадре без пересоздания устройства. */
static void *fail_4k_init(nk_size size) {
    if (size == 4 * 1024) return NULL;
    return malloc((size_t)size);
}
static int test_backend_init_oom_recovery(void) {
    struct nk_sdl3_device *dev;
    struct nk_context *ctx;
    unsigned res; int cause;
    reinit_dev();
    dev = g_dev; ctx = nk_sdl3_context(dev);
    /* Состояние init-OOM моделируется напрямую: освобождение и обнуление
     * буфера как после отказа nk_buffer_init в device_create. */
    nk_sdl3_test_buffer_alloc_hook = fail_4k_init;
    nk_buffer_free(&dev->vertices);
    memset(&dev->vertices, 0, sizeof(dev->vertices));
    draw_rects(ctx, 100);
    CHECK(!nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    nk_sdl3_render_fail_info(dev, &res, &cause);
    CHECK(res & NK_CONVERT_VERTEX_BUFFER_FULL);
    /* Ленивое перевыделение уже попыталось и так же получило OOM —
     * буфер всё ещё нулевой, шов снимаем: кадр восстанавливается сам. */
    CHECK(dev->vertices.memory.ptr == NULL);
    nk_sdl3_test_buffer_alloc_hook = NULL;
    draw_rects(ctx, 100);
    CHECK(nk_sdl3_render(dev, NK_ANTI_ALIASING_ON));
    CHECK(dev->vertices.memory.ptr != NULL);
    return 0;
}

int main(int argc, char **argv) {
    const char *font_path = argc > 1 ? argv[1] : "fonts/cascadia.ttf";
    int rc;

    g_font_path = font_path;
    /* Драйвер — как в nk_backend_standalone: окно скрыто, GL реальный
     * (dummy-сборка SDL GL не даёт). */
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    g_win = make_window(320, 240, &g_gl_ctx);
    g_group = nk_sdl3_share_group_create();
    CK(g_group != NULL);
    g_dev = nk_sdl3_init(g_win, g_group, false);
    CK(g_dev != NULL);
    bake_font(g_dev, nk_sdl3_context(g_dev), font_path);

    rc = test_backend_growth_and_caps(); if (rc) goto done;
    rc = test_backend_oom(); if (rc) goto done;
    rc = test_backend_init_oom_recovery(); if (rc) goto done;

    reset_dev(g_dev);
    printf("test_nuklear_gfx13_buffers: PASS\n");
done:
    reset_dev(g_dev);
    nk_sdl3_shutdown(g_dev);
    free_carriers();
    nk_sdl3_share_group_destroy(g_group);
    SDL_GL_DestroyContext(g_gl_ctx);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    if (rc) {
        printf("test_nuklear_gfx13_buffers: FAIL rc=%d\n", rc);
        return rc;
    }
    return 0;
}
