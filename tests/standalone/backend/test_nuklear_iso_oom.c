/* Этап 1 §0.3: отказ аллокации цели изоляции не латчится — восстановление в
 * том же/следующем кадре, без пересоздания устройства.
 * Standalone-TU по конвенции nk_backend_standalone: без FormaGUI-источников,
 * GL объявлен mini_gl.h, бэкенд-форк компилируется здесь же. Шов инъекции —
 * внутреннее поле устройства iso_fail_inject (production не выставляет).
 *
 * Проверяется:
 *  1) регион planned, уровень 1 аллоцируется, поверхность живая;
 *  2) инъекция отказа: проход уровня не открывается, iso_alloc_fails растёт,
 *     состояние пула согласовано (поверхности отказа нет);
 *  3) повторная попытка без отказа succeeds в том же кадре — поверхность
 *     создаётся, латча нет;
 *  4) глубокий уровень (10 > бывшего потолка 4) аллоцируется по требованию;
 *  5) reset пула (пустой регион) освобождает все поверхности. */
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

static int g_rc;
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "iso_oom: FAIL #%d %s (line %d)\n", g_rc, #cond, __LINE__); \
    return ++g_rc; \
} } while (0)

static SDL_Window *make_window(int w, int h, SDL_GLContext *out_ctx) {
    SDL_Window *win = SDL_CreateWindow("iso_oom", w, h,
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

int main(void) {
    SDL_GLContext gl_ctx;
    struct nk_sdl3_share_group *group;
    struct nk_sdl3_device *dev;
    struct nk_sdl3_iso_pass p1, p10;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    SDL_Window *win = make_window(800, 600, &gl_ctx);
    group = nk_sdl3_share_group_create();
    CHECK(group != NULL);
    dev = nk_sdl3_init(win, group, false);
    CHECK(dev != NULL);

    /* 1) план из одной группы глубины 1 → регион включён, уровень 1 открывается.
     * iso_plan — обычный realloc/free массив устройства; в тесте заполняем
     * напрямую (тот же контур, что пишет предскан). */
    dev->iso_plan = (struct nk_sdl3_iso_pass *)calloc(8, sizeof(*dev->iso_plan));
    CHECK(dev->iso_plan != NULL);
    dev->iso_plan_cap = 8;
    dev->iso_plan_count = 1;
    dev->iso_plan[0].floor_slot = 0;
    dev->iso_plan[0].mask_id = 1;
    dev->iso_plan[0].level = 1;
    dev->iso_plan[0].bbox[0] = 100.0f;
    dev->iso_plan[0].bbox[1] = 100.0f;
    dev->iso_plan[0].bbox[2] = 300.0f;
    dev->iso_plan[0].bbox[3] = 200.0f;
    nk_sdl3_iso_region_plan(dev, 800, 600, 1.0f, 1.0f);
    CHECK(dev->iso_rgn.on == 1);
    CHECK(dev->iso_rgn.w > 0 && dev->iso_rgn.h > 0);

    p1 = dev->iso_plan[0];
    dev->iso_alloc_fails = 0;
    CHECK(nk_sdl3_iso_pass_open(dev, &p1, 800, 600, 1.0f, 1.0f));
    CHECK(dev->iso_pool.tex[0] != 0 && dev->iso_pool.fbo[0] != 0);
    CHECK(dev->iso_alloc_fails == 0);

    /* 2) инъекция отказа на уровень 2: проход не открывается, поверхности нет */
    dev->iso_fail_inject = 1;
    struct nk_sdl3_iso_pass p2 = p1;
    p2.level = 2;
    CHECK(!nk_sdl3_iso_pass_open(dev, &p2, 800, 600, 1.0f, 1.0f));
    CHECK(dev->iso_alloc_fails == 1);
    CHECK(dev->iso_fail_inject == 0);
    if (dev->iso_pool.cap >= 2) CHECK(dev->iso_pool.tex[1] == 0);

    /* 3) без латча: повторная попытка в том же кадре создаёт поверхность */
    CHECK(nk_sdl3_iso_pass_open(dev, &p2, 800, 600, 1.0f, 1.0f));
    CHECK(dev->iso_pool.tex[1] != 0);
    CHECK(dev->iso_alloc_fails == 1); /* счётчик не сбрасывается успешно в кадре */

    /* 4) уровень глубже бывшего потолка аллоцируется по требованию */
    p10 = p1;
    p10.level = 10;
    CHECK(nk_sdl3_iso_pass_open(dev, &p10, 800, 600, 1.0f, 1.0f));
    CHECK(dev->iso_pool.cap >= 10);
    CHECK(dev->iso_pool.tex[9] != 0);

    /* 6) §0.4: событийная пауза (settle_gap) выдерживает streak усадки
     * первым же кадром — без неё тот же план обязан держать размер. */
    dev->settle_gap = 0;
    dev->iso_small_frames = 0;
    dev->iso_plan[0].bbox[0] = 120.0f;
    dev->iso_plan[0].bbox[1] = 120.0f;
    dev->iso_plan[0].bbox[2] = 60.0f;
    dev->iso_plan[0].bbox[3] = 40.0f;
    nk_sdl3_iso_region_plan(dev, 800, 600, 1.0f, 1.0f);
    int pool_w_before = dev->iso_pool.w;
    CHECK(dev->iso_small_frames == 1);
    CHECK(dev->iso_rgn.w == pool_w_before); /* удержание: регион = ёмкость */
    CHECK(nk_sdl3_iso_pass_open(dev, &p1, 800, 600, 1.0f, 1.0f));
    CHECK(dev->iso_pool.w == pool_w_before);
    dev->settle_gap = 1;
    nk_sdl3_iso_region_plan(dev, 800, 600, 1.0f, 1.0f);
    CHECK(dev->iso_small_frames == 0); /* streak закрыт одним кадром */
    CHECK(dev->iso_rgn.on == 1);
    CHECK(dev->iso_rgn.w < pool_w_before);
    CHECK(dev->iso_rgn.h < dev->iso_pool.h);
    {
        int want_w = dev->iso_rgn.w, want_h = dev->iso_rgn.h;
        CHECK(nk_sdl3_iso_pass_open(dev, &p1, 800, 600, 1.0f, 1.0f));
        CHECK(dev->iso_pool.w == want_w && dev->iso_pool.h == want_h);
        CHECK(dev->iso_pool.tex[0] != 0 && dev->iso_pool.fbo[0] != 0);
    }
    dev->settle_gap = 0;

    /* 5) reset освобождает всё (путь «нет изолируемых проходов в кадре») */
    nk_sdl3_iso_pool_reset(dev, 0, 0);
    CHECK(dev->iso_pool.w == 0 && dev->iso_pool.h == 0);
    for (int i = 0; i < dev->iso_pool.cap; i++) {
        CHECK(dev->iso_pool.tex[i] == 0 && dev->iso_pool.fbo[i] == 0);
    }

    nk_sdl3_shutdown(dev);
    nk_sdl3_share_group_destroy(group);
    SDL_GL_DestroyContext(gl_ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("iso_oom: OK\n");
    return 0;
}
