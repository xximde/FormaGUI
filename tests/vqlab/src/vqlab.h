#ifndef VQLAB_SHARED_H
#define VQLAB_SHARED_H

/* Production Visual Quality Lab (spec section 5): every scene runs against
 * the real production FormaGUI sources (statically linked production copy,
 * see tests/vqlab/CMakeLists.txt — forma_test_instrumented), never an
 * experimental copy. One run = one scene, one window, settle frames, one
 * artifact. */

#include <stdbool.h>

typedef struct {
    const char *scene;
    const char *out;
    const char *font_dir;
    const char *image_path;
    int frames;
    /* P3 §1: лабораторный A/B oversample (--oversample H[xV]); 0 = не задан */
    int oversample_h;
    int oversample_v;
    bool oversample_set;
    bool subpixel_x;
} VqlabArgs;

/* Hidden-window regime (default): the test build creates every forma-path
 * window with SDL_WINDOW_HIDDEN (FORMA_TEST_WINDOWS_HIDDEN on the test
 * libraries), so automated runs never take foreground focus and the cursor
 * is not moved. VQLAB_VISIBLE=1 restores the visible regime (widgets_hover
 * and visible-vs-hidden validation runs need it). */
extern int g_vqlab_visible;

/* Shows every lab-owned SDL window (title prefix "vqlab-"). Only for the
 * manual visible regime — windows are created hidden, nothing is ever
 * hidden after create. */
void vqlab_show_lab_windows(void);

/* FormaGUI public-API widget scenes (static BMP goldens, layout probes). */
bool vqlab_scene_forma(const char *scene, const VqlabArgs *args);
/* Raw Nuklear primitive scenes through the production nk_sdl3 backend.
 * width/height are logical scene units; cap_w/cap_h are the device-pixel
 * window/capture size (logical * synthetic ui_scale). */
bool vqlab_scene_raw(const char *scene, void *sdl_window, const VqlabArgs *args,
                     int width, int height, int cap_w, int cap_h);
/* Dynamic / temporal scenes: per-frame hash manifests. */
bool vqlab_scene_dyn(const char *scene, const VqlabArgs *args);
/* Performance scenes: CPU percentiles, RAM/VRAM, allocation counters. */
bool vqlab_scene_prof(const char *scene, const VqlabArgs *args);

#endif
