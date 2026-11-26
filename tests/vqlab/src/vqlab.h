#ifndef VQLAB_SHARED_H
#define VQLAB_SHARED_H

/* Production Visual Quality Lab (spec section 5): every scene runs against
 * the real production FormaGUI sources (statically linked production copy,
 * see tests/vqlab/CMakeLists.txt — forma_test_instrumented), never an
 * experimental copy. One run = one scene, one window, settle frames, one
 * artifact. */

typedef struct {
    const char *scene;
    const char *out;
    const char *font_dir;
    const char *image_path;
    int frames;
} VqlabArgs;

/* FormaGUI public-API widget scenes (static BMP goldens, layout probes). */
bool vqlab_scene_forma(const char *scene, const VqlabArgs *args);
/* Raw Nuklear primitive scenes through the production nk_sdl3 backend. */
bool vqlab_scene_raw(const char *scene, void *sdl_window, const VqlabArgs *args,
                     int width, int height);
/* Dynamic / temporal scenes: per-frame hash manifests. */
bool vqlab_scene_dyn(const char *scene, const VqlabArgs *args);
/* Performance scenes: CPU percentiles, RAM/VRAM, allocation counters. */
bool vqlab_scene_prof(const char *scene, const VqlabArgs *args);

#endif
