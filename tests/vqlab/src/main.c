/* Production Visual Quality Lab entry point.
 * Modes:
 *   raw_*    : raw Nuklear primitives through the production nk_sdl3 backend
 *              (same fork, same nk_convert config), pre-swap GL capture
 *   forma_*  : FormaGUI public-API widget scenes, post-swap GL capture
 *   dyn_*    : temporal scenes, per-frame hash manifests
 *   prof_*   : performance scenes (CPU percentiles, RAM/VRAM, allocations)
 * Capture is GL-readback only: no DWM / PrintWindow dependency.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "platform/platform.h"

#include "capture.h"
#include "vqlab.h"

/* P3 §1: лабораторный A/B oversample запекания шрифтов (--oversample H[xV]);
 * применяется до создания окна, пока forma_test_instrumented собран с
 * FORMA_TEST_WINDOWS_HIDDEN (production-сборки шов не имеют). */
static bool vqlab_parse_oversample(const char *arg, int *oh, int *ov) {
    char *end = NULL;
    long h = strtol(arg, &end, 10);
    if (end == arg || h < 1 || h > 8) return false;
    *oh = (int)h;
    *ov = (int)h;
    if (*end == 'x' || *end == ',') {
        char *end2 = NULL;
        long v = strtol(end + 1, &end2, 10);
        if (end2 == end + 1 || v < 1 || v > 8) return false;
        *ov = (int)v;
        end = end2;
    }
    return *end == '\0';
}

static bool vqlab_parse_args(int argc, char **argv, VqlabArgs *args) {
    memset(args, 0, sizeof(*args));
    args->frames = 8;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            args->scene = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            args->out = argv[++i];
        } else if (strcmp(argv[i], "--font-dir") == 0 && i + 1 < argc) {
            args->font_dir = argv[++i];
        } else if (strcmp(argv[i], "--image") == 0 && i + 1 < argc) {
            args->image_path = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            args->frames = atoi(argv[++i]);
            if (args->frames < 1) args->frames = 1;
        } else if (strcmp(argv[i], "--subpixel-x") == 0) {
            args->subpixel_x = true;
        } else if (strcmp(argv[i], "--oversample") == 0 && i + 1 < argc) {
            if (!vqlab_parse_oversample(argv[++i], &args->oversample_h, &args->oversample_v)) {
                fprintf(stderr, "invalid --oversample value (1..8, H or HxV)\n");
                return false;
            }
            args->oversample_set = true;
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            return false;
        }
    }
    return args->scene != NULL;
}

static void vqlab_print_display_info(void) {
    int count = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&count);
    printf("[info] displays=%d\n", count);
    for (int i = 0; i < count; i++) {
        const SDL_DisplayMode *mode = SDL_GetDesktopDisplayMode(ids[i]);
        float scale = SDL_GetDisplayContentScale(ids[i]);
        printf("[info] display=%d content_scale=%.3f mode=%dx%d\n",
               i, scale, mode ? mode->w : -1, mode ? mode->h : -1);
    }
    SDL_free(ids);
}

/* Golden-set environment probe (regress.py --scene info): the GL strings
 * identify the rasterizer that produced the pixels, so they are read from a
 * real context on the same window class the scenes use. */
static void vqlab_print_env_probe(void) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_Window *window = SDL_CreateWindow("vqlab-info", 64, 64,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window) {
        fprintf(stderr, "info: SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(window);
    if (!ctx) {
        fprintf(stderr, "info: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
    } else {
        vqlab_print_env_info();
        SDL_GL_DestroyContext(ctx);
    }
    SDL_DestroyWindow(window);
}

static bool vqlab_scene_is_raw(const char *scene) {
    return strncmp(scene, "raw_", 4) == 0;
}

static void vqlab_scene_size(const char *scene, int *width, int *height) {
    (void)scene;
    *width = 1000;
    *height = 800;
    if (!vqlab_scene_is_raw(scene)) {
        *width = 980;
        *height = 760;
    }
}

/* Synthetic HiDPI (spec section 7): FORMA_UI_SCALE overrides the display
 * scale the same way it does in forma_platform; raw scenes get a window
 * scaled up in device pixels so logical scene coordinates stay unchanged. */
static float vqlab_env_ui_scale(void) {
    const char *raw = SDL_getenv("FORMA_UI_SCALE");
    if (!raw || !*raw) return 1.0f;
    float v = (float)SDL_atof(raw);
    return (v > 0.0f && v < 64.0f) ? v : 1.0f;
}

int main(int argc, char **argv) {
    VqlabArgs args;
    if (!vqlab_parse_args(argc, argv, &args)) {
        fprintf(stderr, "usage: forma_vqlab --scene NAME [--out FILE]"
                        " [--font-dir DIR] [--image PATH] [--frames N]\n");
        return 2;
    }

    {
        const char *vis = SDL_getenv("VQLAB_VISIBLE");
        g_vqlab_visible = (vis && *vis && *vis != '0');
    }

#ifdef FORMA_TEST_WINDOWS_HIDDEN
    if (args.oversample_set)
        forma_platform_test_set_oversample(args.oversample_h, args.oversample_v);
    if (args.subpixel_x)
        forma_platform_test_set_text_subpixel(1);
#endif

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    if (strcmp(args.scene, "info") == 0) {
        vqlab_print_display_info();
        vqlab_print_env_probe();
        SDL_Quit();
        return 0;
    }
    if (!args.out) {
        fprintf(stderr, "--out is required\n");
        return 2;
    }

    bool ok;
    if (vqlab_scene_is_raw(args.scene)) {
        int width, height;
        float ui_scale = vqlab_env_ui_scale();
        vqlab_scene_size(args.scene, &width, &height);
        int cap_w = (int)(width * ui_scale + 0.5f);
        int cap_h = (int)(height * ui_scale + 0.5f);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
        SDL_Window *window = SDL_CreateWindow("vqlab-raw", cap_w, cap_h,
                                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                              (g_vqlab_visible ? 0 : SDL_WINDOW_HIDDEN));
        if (!window) {
            fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        ok = vqlab_scene_raw(args.scene, window, &args, width, height, cap_w, cap_h);
        SDL_DestroyWindow(window);
    } else if (strncmp(args.scene, "dyn_", 4) == 0) {
        ok = vqlab_scene_dyn(args.scene, &args);
    } else if (strncmp(args.scene, "prof_", 5) == 0) {
#ifdef FORMA_VQLAB_NO_PROF
        fprintf(stderr, "prof scenes are not built under sanitizers\n");
        ok = false;
#else
        ok = vqlab_scene_prof(args.scene, &args);
#endif
    } else {
        ok = vqlab_scene_forma(args.scene, &args);
    }

    if (!ok) {
        fprintf(stderr, "scene '%s' failed\n", args.scene);
        SDL_Quit();
        return 1;
    }

    SDL_Quit();
    printf("[done] scene=%s out=%s\n", args.scene, args.out);
    return 0;
}
