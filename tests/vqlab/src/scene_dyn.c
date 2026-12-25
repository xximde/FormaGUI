/* Dynamic scenes: frame-by-frame analysis of FormaGUI under state
 * mutations. Production public API only. Every frame is captured via GL
 * readback, hashed (FNV-1a) and diffed against the previous frame;
 * results go to a per-scene manifest, keyframes as BMPs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "capture.h"
#include "vqlab.h"

#define DYN_TITLE "vqlab-forma-dyn"
#define DYN_W 800
#define DYN_H 600

typedef struct {
    const char *out_dir;
    const char *font_dir;
    const char *image_path;
    int frames; /* settle frames per mutation */
    FILE *manifest;
    unsigned char *prev;
    int prev_w, prev_h;
    int frame_idx;
} DynEnv;

/* ------------------------------------------------------------------ */
/* Frame capture + hash + diff                                        */

static SDL_Window *dyn_sdl_window(void) {
    int count = 0;
    SDL_Window **wins = SDL_GetWindows(&count);
    SDL_Window *found = NULL;
    for (int i = 0; i < count; i++) {
        int w, h;
        SDL_GetWindowSize(wins[i], &w, &h);
        const char *t = SDL_GetWindowTitle(wins[i]);
        printf("[dyn] sdl win %d: '%s' %dx%d\n", i, t ? t : "?", w, h);
        if (w == DYN_W || (w >= DYN_W - 4 && w <= DYN_W + 4)) { found = wins[i]; break; }
    }
    SDL_free(wins);   /* SDL allocates the array on every call */
    return found;
}

static unsigned fnv1a(const unsigned char *p, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static bool dyn_frame(FormaWindow *window, DynEnv *env, const char *tag,
                      bool save_bmp) {
    (void)window;
    /* GL readback of the just-presented frame. The FormaGUI GL context
     * is still current after forma_window_render. */
    unsigned char *pix = NULL;
    int w = 0, h = 0;
    if (!vqlab_read_gl_backbuffer_mem(&pix, &w, &h)) {
        fprintf(stderr, "dyn_frame: capture failed (tag=%s)\n", tag);
        return false;
    }
    unsigned hash = fnv1a(pix, (size_t)w * h * 4);
    int diff_px = 0, bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    if (env->prev && env->prev_w == w && env->prev_h == h) {
        const unsigned char *a = pix, *b = env->prev;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                const unsigned char *pa = a + ((size_t)y * w + x) * 4;
                const unsigned char *pb = b + ((size_t)y * w + x) * 4;
                if (abs(pa[0] - pb[0]) > 2 || abs(pa[1] - pb[1]) > 2 ||
                    abs(pa[2] - pb[2]) > 2) {
                    diff_px++;
                    if (x < bx0) bx0 = x;
                    if (x > bx1) bx1 = x;
                    if (y < by0) by0 = y;
                    if (y > by1) by1 = y;
                }
            }
        }
    }
    char bmp_name[128] = "-";
    if (save_bmp) {
        snprintf(bmp_name, sizeof(bmp_name), "%s.bmp", tag);
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", env->out_dir, bmp_name);
        if (!vqlab_write_bmp_mem(path, pix, w, h))
            fprintf(stderr, "dyn_frame: bmp write failed: %s\n", path);
    }
    fprintf(env->manifest,
            "FRAME %d tag=%s hash=%08x diff_px=%d bbox=%d,%d,%d,%d bmp=%s\n",
            env->frame_idx, tag, hash, diff_px,
            diff_px ? bx0 : -1, diff_px ? by0 : -1,
            diff_px ? bx1 + 1 : -1, diff_px ? by1 + 1 : -1, bmp_name);
    fflush(env->manifest);
    env->frame_idx++;
    free(env->prev);
    env->prev = pix;
    env->prev_w = w;
    env->prev_h = h;
    return true;
}

static void dyn_settle(FormaWindow *window, DynEnv *env) {
    for (int i = 0; i < env->frames; i++) forma_window_render(window);
}

/* ------------------------------------------------------------------ */
/* Synthetic input helpers                                            */

/* Позиция последнего motion-события: реальный SDL3 заполняет mouse_x/mouse_y
 * у wheel/button тем же курсором, синтетика обязана воспроизводить это,
 * иначе EVT-16 роутинг резолвит колесо по служебным аргументам дельты. */
static float g_last_mx = 0.0f, g_last_my = 0.0f;

static void push_mouse(float x, float y, bool down, bool up) {
    SDL_Event ev;
    g_last_mx = x;
    g_last_my = y;
    SDL_zero(ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.x = x;
    ev.motion.y = y;
    SDL_PushEvent(&ev);
    if (down) {
        SDL_zero(ev);
        ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.x = x;
        ev.button.y = y;
        ev.button.button = SDL_BUTTON_LEFT;
        SDL_PushEvent(&ev);
    }
    if (up) {
        SDL_zero(ev);
        ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
        ev.button.x = x;
        ev.button.y = y;
        ev.button.button = SDL_BUTTON_LEFT;
        SDL_PushEvent(&ev);
    }
}

static void push_wheel(float dx, float dy) {
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = SDL_EVENT_MOUSE_WHEEL;
    ev.wheel.mouse_x = g_last_mx;
    ev.wheel.mouse_y = g_last_my;
    ev.wheel.x = dx;
    ev.wheel.y = dy;
    SDL_PushEvent(&ev);
}

static void push_key(int keycode, bool down) {
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.key = (SDL_Keycode)keycode;
    ev.key.scancode = SDL_GetScancodeFromKey((SDL_Keycode)keycode, NULL);
    ev.key.down = down;
    SDL_PushEvent(&ev);
}

static bool widget_center(FormaWidget *w, float *cx, float *cy) {
    FormaRect r;
    if (!w || !forma_widget_get_bounds(w, &r)) return false;
    *cx = r.x + r.width * 0.5f;
    *cy = r.y + r.height * 0.5f;
    return true;
}

static bool dyn_hover(FormaWindow *window, DynEnv *env, FormaWidget *w,
                      const char *tag, bool save) {
    float cx, cy;
    if (!widget_center(w, &cx, &cy)) return false;
    push_mouse(cx, cy, false, false);
    dyn_settle(window, env);
    return dyn_frame(window, env, tag, save);
}

/* ------------------------------------------------------------------ */
/* Shared colors                                                      */

static FormaColor band(int i) {
    static FormaColor k[8];
    static bool init = false;
    if (!init) {
        k[0] = forma_color_rgb(72, 120, 200);   k[1] = forma_color_rgb(196, 130, 60);
        k[2] = forma_color_rgb(96, 170, 110);   k[3] = forma_color_rgb(170, 90, 160);
        k[4] = forma_color_rgb(210, 190, 80);   k[5] = forma_color_rgb(80, 90, 130);
        k[6] = forma_color_rgb(130, 70, 70);    k[7] = forma_color_rgb(70, 130, 130);
        init = true;
    }
    return k[i & 7];
}

/* ------------------------------------------------------------------ */
/* dyn_popups: popup at all window edges, tooltip, tooltip over        */
/* popup, modal shield, escape close.                                  */
static bool scene_dyn_popups(FormaWindow *window, DynEnv *env) {
    forma_window_set_tooltip_style(window, forma_tooltip_style(
        .background = forma_color_rgb(24, 26, 34), .delay = forma_duration_ms(0.0f)));

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)));
    for (int i = 0; i < 4; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fill(), .size.height = forma_size_fill(),
            .background = band(i)));
        forma_widget_add(root, b);
    }
    FormaWidget *btn = forma_button_create(window, forma_button_config(
        .name = forma_string("tip_btn"), .text = forma_string("Hover me"),
        .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(40.0f)));
    forma_widget_set_tooltip(btn, "Base tooltip text");
    forma_widget_add(root, btn);
    forma_window_set_root(window, root);

    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "p_base", true)) return false;

    FormaPopup *popup = forma_popup_create(window, forma_popup_config(
        .background = forma_color_rgb(40, 44, 60), .rounding = forma_rounding(8.0f)));
    if (!popup) return false;
    FormaWidget *pc = forma_popup_get_content(popup);
    FormaWidget *pb = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(10.0f), .spacing = forma_spacing(6.0f)));
    forma_widget_add(pc, pb);
    forma_widget_add(pb, forma_label_create(window, forma_label_config(
        .text = forma_string("Popup panel"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(28.0f))));
    FormaWidget *pbtn = forma_button_create(window, forma_button_config(
        .name = forma_string("popup_btn"), .text = forma_string("Popup action"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(36.0f)));
    forma_widget_set_tooltip(pbtn, "Popup tooltip text");
    forma_widget_add(pb, pbtn);

    /* Corners: exact inside, then overflowing each edge. */
    static const struct { const char *tag; float x, y; } corners[] = {
        {"p_tl", 4.0f, 4.0f}, {"p_tr", DYN_W - 224.0f, 4.0f},
        {"p_bl", 4.0f, DYN_H - 144.0f}, {"p_br", DYN_W - 224.0f, DYN_H - 144.0f},
        {"p_neg", -60.0f, -60.0f}, {"p_right", DYN_W - 160.0f, 200.0f},
        {"p_bottom", 200.0f, DYN_H - 60.0f},
    };
    for (size_t i = 0; i < sizeof(corners) / sizeof(corners[0]); i++) {
        forma_popup_set_bounds(popup, corners[i].x, corners[i].y, 220.0f, 140.0f);
        forma_popup_open(popup);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, corners[i].tag, true)) return false;
        forma_popup_close(popup);
        dyn_settle(window, env);
    }

    /* Placement area: bounds overflowing the right edge must be clamped
     * into the area (contract: flip/clamp/shrink per frame). */
    forma_popup_set_placement_area(popup, root);
    forma_popup_set_bounds(popup, DYN_W - 120.0f, 200.0f, 220.0f, 140.0f);
    forma_popup_open(popup);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "p_area_clamp", true)) return false;
    FormaRect ppb;
    if (forma_widget_get_bounds(forma_popup_get_content(popup), &ppb))
        printf("[popup] area-clamped panel bounds x=%.1f y=%.1f w=%.1f h=%.1f\n",
               ppb.x, ppb.y, ppb.width, ppb.height);
    forma_popup_clear_anchor(popup);
    forma_popup_set_placement_area(popup, NULL);
    forma_popup_close(popup);
    dyn_settle(window, env);

    /* Tooltip over base content. Multi-frame probe: tooltip show is
     * time-based (deadline = now + delay), so capture every settle frame
     * to catch the exact appearance frame; report focus flags once. */
    forma_popup_close(popup);
    dyn_settle(window, env);
    float tx, ty;
    widget_center(btn, &tx, &ty);
    SDL_Window *sdlw = dyn_sdl_window();
    if (sdlw) {
        Uint32 fl = SDL_GetWindowFlags(sdlw);
        printf("[tip] winflags mouse_focus=%d input_focus=%d hidden=%d\n",
               (fl & SDL_WINDOW_MOUSE_FOCUS) != 0,
               (fl & SDL_WINDOW_INPUT_FOCUS) != 0,
               (fl & SDL_WINDOW_HIDDEN) != 0);
    }
    push_mouse(tx, ty, false, false);
    for (int k = 0; k < 8; k++) {
        dyn_settle(window, env);
        char ttag[32];
        snprintf(ttag, sizeof(ttag), k == 7 ? "p_tooltip" : "p_tipq%d", k);
        if (!dyn_frame(window, env, ttag, k == 7)) return false;
    }

    /* Tooltip over popup content. Also probe: does a synthetic click reach
     * popup content at all (overlay input routing)? */
    push_mouse(DYN_W * 0.5f - 300.0f, DYN_H * 0.5f, false, false); /* park off btn */
    dyn_settle(window, env);
    forma_popup_set_bounds(popup, 100.0f, 100.0f, 220.0f, 140.0f);
    forma_popup_open(popup);
    dyn_settle(window, env);
    if (!dyn_hover(window, env, pbtn, "p_hover_pbtn", true)) return false;
    for (int k = 0; k < 4; k++) {
        dyn_settle(window, env);
        char ttag[32];
        snprintf(ttag, sizeof(ttag), "p_tipq%d", k);
        if (!dyn_frame(window, env, ttag, k == 3)) return false;
    }
    float px_, py_;
    if (widget_center(pbtn, &px_, &py_)) {
        push_mouse(px_, py_, true, true);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, "p_click_pbtn", true)) return false;
    }
    forma_popup_close(popup);
    dyn_settle(window, env);
    push_mouse(2.0f, 2.0f, false, false);
    dyn_settle(window, env);

    /* Modal shield blocks a click on the base button beneath. */
    FormaPopup *modal = forma_popup_create(window, forma_popup_config(
        .modal = forma_bool(true), .close_on_escape = forma_bool(true),
        .background = forma_color_rgb(46, 50, 66), .rounding = forma_rounding(10.0f)));
    if (!modal) return false;
    FormaWidget *mc = forma_popup_get_content(modal);
    FormaWidget *mb = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f)));
    forma_widget_add(mc, mb);
    forma_widget_add(mb, forma_label_create(window, forma_label_config(
        .text = forma_string("Modal dialog"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(28.0f))));
    forma_widget_add(mb, forma_button_create(window, forma_button_config(
        .text = forma_string("Modal OK"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(36.0f))));
    forma_popup_set_bounds(modal, 290.0f, 230.0f, 220.0f, 140.0f);
    forma_popup_open(modal);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "p_modal", true)) return false;
    float bx, by;
    widget_center(btn, &bx, &by);
    push_mouse(bx, by, true, true); /* click beneath the shield */
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "p_modal_block", true)) return false;
    push_key(SDLK_ESCAPE, true);
    push_key(SDLK_ESCAPE, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "p_modal_esc", true)) return false;
    forma_popup_destroy(modal);
    forma_popup_destroy(popup);
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_recycler: 3000 items, scroll_to jumps, wheel flick, notify      */
/* mutations, count shrink; bind/unbind counters prove reuse.          */
static int g_rc_created = 0, g_rc_binds = 0, g_rc_unbinds = 0;
/* 4 templates by index bucket (0-749 / 750-1499 / 1500-2249 / 2250+):
 * distinct static text + hue so scrolling is visible in content pixels. */
static unsigned rc_template_fn(uint64_t index, void *ud) {
    (void)ud;
    return (unsigned)(index / 750) + 1;
}
static FormaWidget *rc_create_fn(unsigned tid, void *ud) {
    g_rc_created++;
    static const char *texts[4] = {"Bucket 0-749", "Bucket 750-1499",
                                   "Bucket 1500-2249", "Bucket 2250-2999"};
    FormaColor bgs[4];
    bgs[0] = forma_color_rgb(58, 62, 78);
    bgs[1] = forma_color_rgb(70, 74, 92);
    bgs[2] = forma_color_rgb(52, 78, 70);
    bgs[3] = forma_color_rgb(78, 60, 72);
    FormaWindow *window = (FormaWindow *)ud;
    FormaWidget *row = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(36.0f),
        .padding = forma_padding(10.0f), .background = bgs[tid - 1]));
    forma_widget_add(row, forma_label_create(window, forma_label_config(
        .text = forma_string(texts[tid - 1]), .size.width = forma_size_fixed(160.0f),
        .size.height = forma_size_fill())));
    return row;
}
static void rc_bind_fn(FormaWidget *item, uint64_t index, void *ud) {
    (void)ud;
    g_rc_binds++;
    forma_widget_set_background(item, (index & 1) ? band(0) : band(2));
}
static void rc_unbind_fn(FormaWidget *item, uint64_t index, void *ud) {
    (void)item; (void)index; (void)ud;
    g_rc_unbinds++;
}

static bool scene_dyn_recycler(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f)));
    FormaWidget *rc = forma_recycler_create(window, forma_recycler_config(
        .name = forma_string("rc"), .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .spacing = forma_spacing(6.0f), .scrollable = forma_bool(true),
        .default_item_height = forma_metric(36.0f),
        .template_fn = rc_template_fn,
        .max_instances = forma_count(64), .overscan = forma_metric(2.0f)));
    if (!rc) return false;
    forma_widget_add(root, rc);
    forma_window_set_root(window, root);

    FormaRecyclerTemplate tmpl[4] = {
        {.template_id = 1, .create = rc_create_fn, .bind = rc_bind_fn,
         .unbind = rc_unbind_fn, .userdata = window},
        {.template_id = 2, .create = rc_create_fn, .bind = rc_bind_fn,
         .unbind = rc_unbind_fn, .userdata = window},
        {.template_id = 3, .create = rc_create_fn, .bind = rc_bind_fn,
         .unbind = rc_unbind_fn, .userdata = window},
        {.template_id = 4, .create = rc_create_fn, .bind = rc_bind_fn,
         .unbind = rc_unbind_fn, .userdata = window},
    };
    for (int i = 0; i < 4; i++) forma_recycler_add_template(rc, &tmpl[i]);
    forma_recycler_set_count(rc, 3000);

    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_base", true)) return false;
    printf("[rc] created=%d binds=%d unbinds=%d\n", g_rc_created, g_rc_binds,
           g_rc_unbinds);

    forma_recycler_scroll_to(rc, 500);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_mid", true)) return false;
    forma_recycler_scroll_to(rc, 1500);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_late", true)) return false;
    forma_recycler_scroll_to(rc, 2999);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_end", true)) return false;

    /* Fast wheel flick over the list. */
    push_mouse(DYN_W * 0.5f, DYN_H * 0.5f, false, false);
    dyn_settle(window, env);
    for (int k = 0; k < 6; k++) {
        push_wheel(0.0f, -240.0f);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, k == 5 ? "r_flick_end" : "r_flick",
                       k == 5)) return false;
    }

    forma_recycler_notify_removed(rc, 1000, 1);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_removed", false)) return false;
    forma_recycler_notify_inserted(rc, 0, 5);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_inserted", false)) return false;
    forma_recycler_notify_changed(rc, 100, 300);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_changed", true)) return false;
    forma_recycler_set_count(rc, 50);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "r_shrink", true)) return false;
    printf("[rc] final created=%d binds=%d unbinds=%d\n", g_rc_created,
           g_rc_binds, g_rc_unbinds);
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_states: hover/press/focus/toggle/drag/edit/overflow/disabled.   */
static bool scene_dyn_states(FormaWindow *window, DynEnv *env,
                             const VqlabArgs *args) {
    (void)args;
    const char *spinner_items[] = {"Alpha", "Beta", "Gamma"};

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)));

    FormaWidget *row1 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, row1);
    FormaWidget *btn = forma_button_create(window, forma_button_config(
        .name = forma_string("st_btn"), .text = forma_string("Button"),
        .size.width = forma_size_fixed(110.0f), .size.height = forma_size_fill()));
    forma_widget_add(row1, btn);
    FormaWidget *cb = forma_checkbox_create(window, forma_checkbox_config(
        .name = forma_string("st_cb"), .size.width = forma_size_fixed(28.0f),
        .size.height = forma_size_fill()));
    forma_widget_add(row1, cb);
    FormaWidget *sw = forma_switch_create(window, forma_switch_config(
        .name = forma_string("st_sw"), .size.width = forma_size_fixed(56.0f),
        .size.height = forma_size_fill()));
    forma_widget_add(row1, sw);
    FormaWidget *inp = forma_input_create(window, forma_input_config(
        .name = forma_string("st_input"), .text = forma_string("type here"),
        .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fill()));
    forma_widget_add(row1, inp);

    FormaWidget *row2 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, row2);
    FormaWidget *slider = forma_slider_create(window, forma_slider_config(
        .name = forma_string("st_slider"), .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(50.0f), .size.width = forma_size_fixed(240.0f),
        .size.height = forma_size_fill()));
    forma_widget_add(row2, slider);
    forma_widget_add(row2, forma_progress_create(window, forma_progress_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(40.0f), .size.width = forma_size_fixed(160.0f),
        .size.height = forma_size_fill())));
    FormaWidget *sp = forma_spinner_create(window, forma_spinner_config(
        .name = forma_string("st_spinner"), .values = forma_spinner_values(spinner_items, 3),
        .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fill()));
    forma_widget_add(row2, sp);

    /* Overflow row: fixed narrow label + input with long text. */
    FormaWidget *row3 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, row3);
    forma_widget_add(row3, forma_label_create(window, forma_label_config(
        .text = forma_string("Overflow label text that is way too long for its box"),
        .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(38, 42, 56))));
    forma_widget_add(row3, forma_input_create(window, forma_input_config(
        .name = forma_string("st_input_long"),
        .text = forma_string("a very long edited content string exceeding the box width"),
        .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fill())));
    FormaWidget *img_label = forma_label_create(window, forma_label_config(
        .text = forma_string("disable row"), .size.width = forma_size_fixed(110.0f),
        .size.height = forma_size_fill(), .background = forma_color_rgb(38, 42, 56)));
    forma_widget_add(row3, img_label);

    /* Disabled row. */
    FormaWidget *row4 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, row4);
    forma_widget_add(row4, forma_button_create(window, forma_button_config(
        .text = forma_string("Disabled"), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(110.0f), .size.height = forma_size_fill())));
    forma_widget_add(row4, forma_checkbox_create(window, forma_checkbox_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(28.0f), .size.height = forma_size_fill())));
    forma_widget_add(row4, forma_switch_create(window, forma_switch_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(56.0f), .size.height = forma_size_fill())));
    forma_widget_add(row4, forma_slider_create(window, forma_slider_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(70.0f), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(160.0f), .size.height = forma_size_fill())));

    /* Draggable float panel over a band. */
    FormaWidget *farea = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(140.0f),
        .background = band(5)));
    forma_widget_add(root, farea);
    FormaWidget *panel = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(60.0f),
        .background = band(3)));
    forma_widget_add(farea, panel);
    forma_widget_set_position(panel, forma_pos_px(480.25f), forma_pos_px(40.5f));
    forma_widget_set_draggable(panel, true);

    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_base", true)) return false;

    if (!dyn_hover(window, env, btn, "s_hover_btn", true)) return false;
    float cx, cy;
    widget_center(btn, &cx, &cy);
    push_mouse(cx, cy, true, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_press_btn", true)) return false;
    push_mouse(cx, cy, false, true);
    dyn_settle(window, env);

    if (!dyn_hover(window, env, cb, "s_hover_cb", true)) return false;
    widget_center(cb, &cx, &cy);
    push_mouse(cx, cy, true, true);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_toggle_cb", true)) return false;
    widget_center(sw, &cx, &cy);
    push_mouse(cx, cy, true, true);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_toggle_sw", false)) return false;

    /* Slider press + drag. */
    widget_center(slider, &cx, &cy);
    push_mouse(cx, cy, true, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_slider_press", true)) return false;
    push_mouse(cx + 60.0f, cy, false, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_slider_drag", true)) return false;
    push_mouse(cx + 60.0f, cy, false, true);
    dyn_settle(window, env);

    /* Input focus + programmatic edit. */
    forma_widget_set_focus(inp);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_input_focus", true)) return false;
    forma_input_set(inp, forma_input_config(.text = forma_string("edited 42")));
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_input_text", true)) return false;
    push_key(SDLK_BACKSPACE, true);
    push_key(SDLK_BACKSPACE, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_input_del", false)) return false;
    forma_widget_clear_focus(inp);

    /* Overflow + long text states. */
    forma_input_set(inp, forma_input_config(
        .text = forma_string("a very long edited content string exceeding the box width")));
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_overflow", true)) return false;

    /* Drag the float panel: draggable = SDL_HITTEST_DRAGGABLE window-drag
     * region (contract: moves the OS window like a custom titlebar). That
     * path is OS-message driven and cannot be driven by synthetic events;
     * we document the attempt + verify client rendering is unaffected. */
    FormaRect pr0;
    if (forma_widget_get_bounds(panel, &pr0))
        printf("[drag] panel bounds x=%.3f y=%.3f (draggable=window-drag region)\n",
               pr0.x, pr0.y);
    SDL_Window *dw = dyn_sdl_window();
    int wx0 = 0, wy0 = 0, wx1 = 0, wy1 = 0;
    if (dw) SDL_GetWindowPosition(dw, &wx0, &wy0);
    float dcx, dcy;
    if (!widget_center(panel, &dcx, &dcy)) {
        fprintf(stderr, "[drag] widget_center(panel) FAILED\n");
        return false;
    }
    push_mouse(dcx, dcy, true, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_drag_press", true)) return false;
    push_mouse(dcx + 60.0f, dcy + 30.0f, false, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_drag_mid", true)) return false;
    push_mouse(dcx + 120.0f, dcy + 50.0f, false, false);
    dyn_settle(window, env);
    push_mouse(dcx + 120.0f, dcy + 50.0f, false, true);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_drag_end", true)) return false;
    if (dw) {
        SDL_GetWindowPosition(dw, &wx1, &wy1);
        printf("[drag] window pos before=(%d,%d) after=(%d,%d) moved=%d\n",
               wx0, wy0, wx1, wy1, wx0 != wx1 || wy0 != wy1);
    }
    FormaRect pr;
    if (forma_widget_get_bounds(panel, &pr))
        printf("[drag] panel bounds after x=%.3f y=%.3f\n", pr.x, pr.y);

    /* Spinner dropdown popup. */
    widget_center(sp, &cx, &cy);
    push_mouse(cx, cy, true, true);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_spinner_open", true)) return false;
    push_key(SDLK_ESCAPE, true);
    push_key(SDLK_ESCAPE, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "s_spinner_close", false)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_font: window font swap, dynamic size, spans, per-widget font.   */
static bool scene_dyn_font(FormaWindow *window, DynEnv *env,
                           const VqlabArgs *args) {
    if (!args->font_dir) return false;
    char path[512];

    FormaFontRangeSpan spans_latin[1] = {{.first = 0x20, .last = 0x7E}};
    FormaFontRangeSpan spans_cyr[2] = {{.first = 0x20, .last = 0x7E},
                                       {.first = 0x400, .last = 0x45F}};

    snprintf(path, sizeof(path), "%s/text.ttf", args->font_dir);
    FormaFont *fontA = forma_font_load_spans(window, path, 14.0f, spans_latin, 1);
    snprintf(path, sizeof(path), "%s/cascadia.ttf", args->font_dir);
    FormaFont *fontB = forma_font_load_spans(window, path, 14.0f, spans_latin, 1);
    snprintf(path, sizeof(path), "%s/sharetech.otf", args->font_dir);
    FormaFont *fontC = forma_font_load_spans(window, path, 15.0f, spans_latin, 1);
    if (!fontA || !fontB || !fontC) return false;
    forma_window_set_font(window, fontA);

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(10.0f)));
    FormaWidget *l1 = forma_label_create(window, forma_label_config(
        .text = forma_string("Latin label Hamburgefonstiv 12345"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
        .background = forma_color_rgb(38, 42, 56)));
    forma_widget_add(root, l1);
    FormaWidget *l2 = forma_label_create(window, forma_label_config(
        .text = forma_string("Кириллица строка 67890"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
        .background = forma_color_rgb(38, 42, 56)));
    forma_widget_add(root, l2);
    forma_widget_add(root, forma_label_create(window, forma_label_config(
        .text = forma_string("Third label for size sweep"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
        .background = forma_color_rgb(38, 42, 56))));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_base", true)) return false;

    forma_window_set_font(window, fontB);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_swap", true)) return false;

    forma_font_set_size(fontB, 22.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_size22", true)) return false;
    forma_font_set_size(fontB, 16.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_size16", true)) return false;

    forma_font_set_spans(fontB, spans_cyr, 2);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_spans", true)) return false;

    forma_widget_set_font(l2, fontC);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_perwidget", true)) return false;

    /* Atlas rebuild stress: consecutive size changes. */
    forma_widget_set_font_size(l2, 20.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_wsize20", false)) return false;
    forma_widget_set_font_size(l2, 15.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "f_wsize15", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_tree: incremental mutations of the widget tree.                 */
static bool scene_dyn_tree(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f)));
    forma_window_set_root(window, root);
    FormaWidget *rows[8] = {0};
    for (int i = 0; i < 2; i++) {
        rows[i] = forma_button_create(window, forma_button_config(
            .text = forma_string("Seed row"), .size.width = forma_size_fixed(160.0f),
            .size.height = forma_size_fixed(40.0f)));
        forma_widget_add(root, rows[i]);
    }
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "t_base", true)) return false;

    char buf[32];
    for (int i = 2; i < 8; i++) {
        snprintf(buf, sizeof(buf), "Added row %d", i);
        rows[i] = forma_button_create(window, forma_button_config(
            .text = forma_string(buf), .size.width = forma_size_fixed(160.0f),
            .size.height = forma_size_fixed(40.0f)));
        forma_widget_add(root, rows[i]);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, i == 4 || i == 7 ? "t_add" : "t_addq",
                       i == 4 || i == 7)) return false;
    }
    forma_widget_delete(rows[3]);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "t_del", true)) return false;

    /* Float overlay + reparent row 5 into it. */
    FormaWidget *fa = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(90.0f),
        .background = band(1)));
    forma_widget_add(root, fa);
    forma_widget_reparent(rows[5], fa);
    forma_widget_set_position(rows[5], forma_pos_px(30.5f), forma_pos_px(25.25f));
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "t_reparent", true)) return false;

    forma_widget_reorder(rows[0], FORMA_WIDGET_REORDER_TO_BACK);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "t_reorder", true)) return false;

    forma_widget_detach(rows[1]); /* detach = visibility flag (0.9.x) */
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "t_hide", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_resize: REAL system resize path, +1px steps and oscillation.    */
static bool scene_dyn_resize(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(8.0f)));
    for (int i = 0; i < 5; i++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fill(),
            .size.height = i == 4 ? forma_size_fill() : forma_size_fixed(70.0f),
            .spacing = forma_spacing(8.0f), .background = band(i)));
        forma_widget_add(root, row);
        for (int j = 0; j < 3; j++) {
            FormaWidget *c = forma_box_create(window, forma_box_config(
                .direction = FORMA_DIRECTION_HORIZONTAL,
                .size.width = j == 2 ? forma_size_fill() : forma_size_fixed(180.0f),
                .size.height = forma_size_fill(),
                .background = band(i + 3)));
            forma_widget_add(row, c);
        }
    }
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "z_base", true)) return false;

    SDL_Window *sdl = dyn_sdl_window();
    if (!sdl) return false;
    for (int i = 1; i <= 12; i++) {
        SDL_SetWindowSize(sdl, DYN_W, DYN_H + i);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, i % 4 == 0 ? "z_grow" : "z_growq",
                       i % 4 == 0)) return false;
    }
    for (int i = 11; i >= 0; i--) {
        SDL_SetWindowSize(sdl, DYN_W, DYN_H + i);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, i % 4 == 0 ? "z_shrink" : "z_shrinkq",
                       i % 4 == 0)) return false;
    }
    /* Oscillate +1: idempotence check (final hash must equal z_base). */
    for (int k = 0; k < 6; k++) {
        SDL_SetWindowSize(sdl, DYN_W, DYN_H + (k % 2));
        dyn_settle(window, env);
        if (!dyn_frame(window, env, "z_osc", k == 5)) return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* clip_dyn_resize: rounded-clip container tracks window resizes;      */
/* chain geometry updates every frame (temporal stability, no trails). */
static bool scene_dyn_clip_resize(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f)));
    FormaWidget *a = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(60, 70, 90),
        .rounding = forma_rounding(12.0f), .clip = forma_bool(true),
        .spacing = forma_spacing(6.0f)));
    forma_widget_add(root, a);
    for (int i = 0; i < 3; i++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .size.width = forma_size_fixed(600.0f), .size.height = forma_size_fixed(60.0f),
            .background = band(i)));
        forma_widget_add(a, row);
    }
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "c_base", true)) return false;

    SDL_Window *sdl = dyn_sdl_window();
    if (!sdl) return false;
    for (int i = 1; i <= 12; i++) {
        SDL_SetWindowSize(sdl, DYN_W + i, DYN_H + i);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, i % 4 == 0 ? "c_grow" : "c_growq",
                       i % 4 == 0)) return false;
    }
    for (int i = 11; i >= 0; i--) {
        SDL_SetWindowSize(sdl, DYN_W + i, DYN_H + i);
        dyn_settle(window, env);
        if (!dyn_frame(window, env, i % 4 == 0 ? "c_shrink" : "c_shrinkq",
                       i % 4 == 0)) return false;
    }
    /* Oscillate +1: idempotence check (final hash must equal c_base). */
    for (int k = 0; k < 6; k++) {
        SDL_SetWindowSize(sdl, DYN_W + (k % 2), DYN_H + (k % 2));
        dyn_settle(window, env);
        if (!dyn_frame(window, env, "c_osc", k == 5)) return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* iso_owner: минимальная сцена владельца — красный r=100 родитель с   */
/* clip=true, непрозрачный синий потомок fill/fill, серый фон окна.     */
/* Эталон (iso_ref) — одиночный синий r=100 Box на том же фоне: итог    */
/* обязан совпасть с ним попиксельно (красный нигде не виден).         */
static bool scene_dyn_iso_owner(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_owner", true)) return false;
    return true;
}

static bool scene_dyn_iso_ref(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(root, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(100.0f),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f))));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_ref", true)) return false;
    return true;
}

/* Полупрозрачные потомки под clip-родителем: вклад нижележащего фона   */
/* обязан сохраниться, ореолов нет.                                     */
static bool scene_dyn_iso_translucent(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(255, 0, 0, 255),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(0, 100, 255, 128),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_translucent", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* K4b: ребро потомка пересекает дугу маски. Красный r=100 клип +       */
/* синий 250x300 (центрируется, края x=275/525 проходят через дуги).    */
static bool scene_dyn_iso_edge(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fixed(250.0f),
        .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_edge", true)) return false;
    return true;
}

/* K4-коридор: ребёнок концентрично внутри маски (инсет 5, r=95),       */
/* параллельные рёбра в AA-полосе — тест нормировки покрытий буфера.    */
static bool scene_dyn_iso_inset(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .padding = forma_padding(5.0f),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(95.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_inset", true)) return false;
    return true;
}

/* Полупрозрачные bg (a=0.6) и потомок (a=0.5) под одним клипом:        */
/* дважды прозрачный стек через композит, вклад dst сохраняется.        */
static bool scene_dyn_iso_tbg(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(255, 0, 0, 153),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(0, 100, 255, 128),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_tbg", true)) return false;
    return true;
}

/* Несколько перекрывающихся полупрозрачных потомков в одной группе     */
/* (float-позиционирование внутри клип-контейнера).                     */
static bool scene_dyn_iso_multi(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    FormaWidget *fl = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(red, fl);
    FormaWidget *t1 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(0, 100, 255, 128),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fixed(200.0f),
        .size.height = forma_size_fixed(200.0f)));
    forma_widget_add(fl, t1);
    forma_widget_set_position(t1, forma_pos_px(0.0f), forma_pos_px(0.0f));
    FormaWidget *t2 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgba(0, 200, 0, 128),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fixed(200.0f),
        .size.height = forma_size_fixed(200.0f)));
    forma_widget_add(fl, t2);
    forma_widget_set_position(t2, forma_pos_px(100.0f), forma_pos_px(100.0f));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_multi", true)) return false;
    return true;
}

/* K7: вложенные изолированные группы, дуги пересекаются                */
/* (внешний r=8 против внутреннего r=6, центры дуг на sqrt(2)*8/2).     */
static bool scene_dyn_iso_nested_cross(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *outer = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(8.0f), .clip = forma_bool(true),
        .padding = forma_padding(8.0f),
        .size.width = forma_size_fixed(100.0f),
        .size.height = forma_size_fixed(100.0f)));
    forma_widget_add(root, outer);
    forma_widget_add(outer, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(6.0f), .clip = forma_bool(true),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_nested_cross", true)) return false;
    return true;
}

/* K8: вложенные группы, внутренняя целиком внутри внешней (инсет 15).  */
static bool scene_dyn_iso_nested_in(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *outer = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(8.0f), .clip = forma_bool(true),
        .padding = forma_padding(15.0f),
        .size.width = forma_size_fixed(100.0f),
        .size.height = forma_size_fixed(100.0f)));
    forma_widget_add(root, outer);
    forma_widget_add(outer, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(6.0f), .clip = forma_bool(true),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_nested_in", true)) return false;
    return true;
}

/* K10: изолированная группа под bgless-цепью (внешний клип без фона    */
/* r=20 режет композит группы r=8; область между дугами = чистый dst).  */
static bool scene_dyn_iso_bgless(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *shell = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .rounding = forma_rounding(20.0f), .clip = forma_bool(true),
        .padding = forma_padding(30.0f),
        .size.width = forma_size_fixed(200.0f),
        .size.height = forma_size_fixed(200.0f)));
    forma_widget_add(root, shell);
    FormaWidget *inner = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(8.0f), .clip = forma_bool(true),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(shell, inner);
    forma_widget_add(inner, forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(0, 100, 255),
        .rounding = forma_rounding(0.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_bgless", true)) return false;
    return true;
}

/* K9: текст вдоль границы маски. Числовая проверка = чистота снаружи   */
/* (sd>2 => ровно dst) и отсутствие серой утечки глубоко внутри;        */
/* визуальная приёмка — отдельно.                                       */
static bool scene_dyn_iso_text(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .padding = forma_padding(100.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(true),
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f)));
    forma_widget_add(root, red);
    forma_widget_add(red, forma_label_create(window, forma_label_config(
        .text = forma_string("The quick brown fox jumps over the lazy dog 0123456789"),
        .text_color = forma_color_rgb(255, 255, 255),
        .size.width = forma_size_fill(), .size.height = forma_size_fill())));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_iso_text", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_move: fractional trajectory, frame-by-frame quantization.       */
static bool scene_dyn_move(FormaWindow *window, DynEnv *env) {
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    FormaWidget *b1 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = band(0)));
    forma_widget_add(root, b1);
    FormaWidget *fa = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(root, fa);
    FormaWidget *panel = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(80.0f),
        .background = band(4)));
    forma_widget_add(fa, panel);
    FormaWidget *blurp = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(60.0f),
        .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(6.0f)))));
    forma_widget_add(fa, blurp);
    forma_widget_set_position(panel, forma_pos_px(100.0f), forma_pos_px(200.0f));
    forma_widget_set_position(blurp, forma_pos_px(350.0f), forma_pos_px(300.5f));
    forma_window_set_root(window, root);
    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "m_base", true)) return false;

    char tag[32];
    for (int f = 1; f <= 40; f++) {
        float dx = 0.13f * f;
        float dy = 0.07f * f;
        forma_widget_set_position(panel, forma_pos_px(100.0f + dx),
                                  forma_pos_px(200.0f + dy));
        forma_widget_set_position(blurp, forma_pos_px(350.0f + dy),
                                  forma_pos_px(300.5f + dx));
        dyn_settle(window, env);
        snprintf(tag, sizeof(tag), "m_f%02d", f);
        if (!dyn_frame(window, env, tag, true)) return false;
    }
    /* Hold: hashes must be identical, diff_px 0 (no trails). */
    for (int f = 0; f < 5; f++) {
        dyn_settle(window, env);
        if (!dyn_frame(window, env, "m_hold", f == 4)) return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_overlap: translucent compositions, nested clipping, effects.    */
static bool scene_dyn_overlap(FormaWindow *window, DynEnv *env) {
    forma_window_set_tooltip_style(window, forma_tooltip_style(
        .background = forma_color_rgb(24, 26, 34), .delay = forma_duration_ms(0.0f)));
    /* Root FloatLayout: every child is positioned absolutely, so the
     * composition covers the whole window instead of one Box slot. */
    FormaWidget *root = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    for (int i = 0; i < 3; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fixed((float)DYN_W),
            .size.height = forma_size_fixed(200.0f),
            .background = band(i)));
        forma_widget_add(root, b);
        forma_widget_set_position(b, forma_pos_px(0.0f),
                                  forma_pos_px(200.0f * (float)i));
    }
    /* Overlapping translucent panels straddling band boundaries. */
    FormaWidget *t1 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(160.0f),
        .background = forma_color_rgba(255, 255, 255, 120)));
    forma_widget_add(root, t1);
    forma_widget_set_position(t1, forma_pos_px(80.0f), forma_pos_px(120.0f));
    FormaWidget *t2 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(160.0f),
        .background = forma_color_rgba(255, 80, 40, 120)));
    forma_widget_add(root, t2);
    forma_widget_set_position(t2, forma_pos_px(220.0f), forma_pos_px(200.0f));
    /* Blur panel across the band2/band3 boundary (y 330..450). */
    FormaWidget *blurp = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(220.0f), .size.height = forma_size_fixed(120.0f),
        .background = forma_color_rgba(30, 30, 40, 200),
        .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(8.0f)))));
    forma_widget_add(root, blurp);
    forma_widget_set_position(blurp, forma_pos_px(20.0f), forma_pos_px(330.0f));

    /* Nested clipping: scrollable box inside scrollable box, fully on-screen
     * at (430,60)..(750,230). Two 500px-wide children overflow horizontally
     * (clipped at the box edge); three rows overflow vertically. */
    FormaWidget *outer = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fixed(320.0f), .size.height = forma_size_fixed(170.0f),
        .scrollable = forma_bool(true), .spacing = forma_spacing(6.0f),
        .padding = forma_padding(8.0f), .background = forma_color_rgb(24, 26, 34)));
    forma_widget_add(root, outer);
    forma_widget_set_position(outer, forma_pos_px(430.0f), forma_pos_px(60.0f));
    for (int k = 0; k < 2; k++) {
        FormaWidget *wide = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fixed(500.0f), .size.height = forma_size_fixed(40.0f),
            .background = band(2)));
        forma_widget_add(outer, wide);
        if (k == 0) {
            FormaWidget *inner = forma_box_create(window, forma_box_config(
                .direction = FORMA_DIRECTION_VERTICAL,
                .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(100.0f),
                .scrollable = forma_bool(true), .spacing = forma_spacing(4.0f),
                .background = forma_color_rgb(40, 44, 60)));
            forma_widget_add(outer, inner);
            for (int i = 0; i < 6; i++) {
                forma_widget_add(inner, forma_box_create(window, forma_box_config(
                    .direction = FORMA_DIRECTION_HORIZONTAL,
                    .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
                    .background = band(i))));
            }
        }
    }
    forma_window_set_root(window, root);

    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_base", true)) return false;

    /* Translucent popup over translucent panels. Label goes directly into
     * the content host: an alpha-0 wrapper box inherits the popup bg and
     * would composite the panel twice. */
    FormaPopup *popup = forma_popup_create(window, forma_popup_config(
        .background = forma_color_rgba(40, 44, 60, 190)));
    forma_widget_add(forma_popup_get_content(popup), forma_label_create(window,
        forma_label_config(.text = forma_string("Translucent popup"),
                           .size.width = forma_size_fill(),
                           .size.height = forma_size_fixed(26.0f))));
    forma_popup_set_bounds(popup, 150.0f, 330.0f, 240.0f, 120.0f);
    forma_popup_open(popup);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_popup", true)) return false;
    forma_popup_close(popup);
    forma_popup_destroy(popup);

    /* Wheel contract probes: step.y = 0.10 * bounds.h per 1.0 delta unit;
     * routing = first scrollable ancestor of the topmost hit; remainder
     * chains to ancestors; offsets clamp at scroll_max. */
    /* (1) One notch over the inner box: inner +10, no chain. */
    push_mouse(530.0f, 180.0f, false, false);
    dyn_settle(window, env);
    push_wheel(0.0f, -1.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_wheel_inner1", true)) return false;
    /* (2) Three more notches: inner +40 total, outer still unmoved. */
    for (int n = 0; n < 3; n++) {
        push_wheel(0.0f, -1.0f);
        dyn_settle(window, env);
    }
    if (!dyn_frame(window, env, "o_wheel_inner4", true)) return false;
    /* (3) One notch over the wide row (outer target): outer +17, inner unmoved. */
    push_mouse(500.0f, 90.0f, false, false);
    dyn_settle(window, env);
    push_wheel(0.0f, -1.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_wheel_outer1", true)) return false;
    /* (4) Large delta over the inner box: inner clamps at scroll_max,
     * the remainder chains to the outer box. */
    push_mouse(530.0f, 180.0f, false, false);
    dyn_settle(window, env);
    push_wheel(0.0f, -60.0f);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_wheel_chain", true)) return false;
    /* (5) Hover over the inner scrollbar column: hover thumb appears
     * (idle track/thumb colors are transparent by theme design). */
    push_mouse(680.0f, 120.0f, false, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_hover_bar", true)) return false;
    /* (5b) Hover over the outer box right column (reserved track zone):
     * outer thumb appears only if the outer box has an active bar_v. */
    push_mouse(737.0f, 140.0f, false, false);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "o_hover_outer_bar", true)) return false;
    /* (6) Long-settle frame: bar flag steady state many frames after scroll. */
    for (int i = 0; i < 30; i++) forma_window_render(window);
    if (!dyn_frame(window, env, "o_settled", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* dyn_screen: ScreenManager register/switch/state preservation.       */
static bool scene_dyn_screen(FormaWindow *window, DynEnv *env) {
    FormaScreenManager *mgr = forma_screen_manager_create(window);
    if (!mgr) {
        fprintf(stderr, "screen: manager create failed\n");
        return false;
    }

    /* Host container: screens must be contiguous layout-root siblings and
     * must not be the window root itself. */
    FormaWidget *host = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));

    /* Screen "menu": label + slider + text input (state carriers). */
    FormaWidget *menu = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .spacing = forma_spacing(12.0f), .padding = forma_padding(20.0f),
        .background = forma_color_rgb(30, 34, 46)));
    forma_widget_add(host, menu);
    forma_widget_add(menu, forma_label_create(window, forma_label_config(
        .text = forma_string("Menu screen"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(30.0f), .background = forma_color_rgb(40, 46, 62))));
    forma_widget_add(menu, forma_slider_create(window, forma_slider_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(25.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f))));
    FormaWidget *minp = forma_input_create(window, forma_input_config(
        .text = forma_string("screen state"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(30.0f)));
    forma_widget_add(menu, minp);

    /* Screen "settings": different layout + checkbox (state carrier). */
    FormaWidget *settings = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .spacing = forma_spacing(10.0f), .padding = forma_padding(16.0f),
        .background = forma_color_rgb(46, 30, 34)));
    forma_widget_add(host, settings);
    forma_widget_add(settings, forma_label_create(window, forma_label_config(
        .text = forma_string("Settings screen"), .size.width = forma_size_fixed(160.0f),
        .size.height = forma_size_fill(), .background = forma_color_rgb(58, 40, 46))));
    FormaWidget *scheck = forma_checkbox_create(window, forma_checkbox_config(
        .checked = forma_bool(false), .size.width = forma_size_fixed(28.0f),
        .size.height = forma_size_fill()));
    forma_widget_add(settings, scheck);

    forma_window_set_root(window, host);

    bool ok_reg1 = forma_screen_manager_register(mgr, "menu", menu);
    bool ok_reg2 = forma_screen_manager_register(mgr, "settings", settings);
    const char *act0 = forma_screen_manager_get_active(mgr);
    fprintf(env->manifest, "ASSERT register_menu=%d register_settings=%d active_initial=%s\n",
            ok_reg1, ok_reg2, act0 ? act0 : "(null)");

    vqlab_park_cursor();
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_initial", true)) return false;

    /* Switch to settings: full-window swap. */
    bool ok_sw1 = forma_screen_manager_switch(mgr, "settings");
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_settings", true)) return false;
    const char *act1 = forma_screen_manager_get_active(mgr);
    fprintf(env->manifest, "ASSERT switch_settings=%d active=%s\n",
            ok_sw1, act1 ? act1 : "(null)");

    /* Toggle the settings checkbox: the screen carries its own state. */
    float cx, cy;
    widget_center(scheck, &cx, &cy);
    push_mouse(cx, cy, true, true);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_check", true)) return false;

    /* Back to menu: visuals must match sc_initial exactly (untouched). */
    bool ok_sw2 = forma_screen_manager_switch(mgr, "menu");
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_back", true)) return false;
    const char *act2 = forma_screen_manager_get_active(mgr);
    fprintf(env->manifest, "ASSERT switch_menu=%d active=%s\n",
            ok_sw2, act2 ? act2 : "(null)");

    /* Unknown name: switch must fail without visual change. */
    bool ok_bad = forma_screen_manager_switch(mgr, "does_not_exist");
    fprintf(env->manifest, "ASSERT switch_unknown=%d\n", ok_bad);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_noop", false)) return false;

    /* Edit the menu input, leave, return: typed state survives switching. */
    forma_widget_set_focus(minp);
    dyn_settle(window, env);
    forma_input_set(minp, forma_input_config(.text = forma_string("persisted 77")));
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_edited", true)) return false;
    forma_screen_manager_switch(mgr, "settings");
    dyn_settle(window, env);
    forma_screen_manager_switch(mgr, "menu");
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_preserved", true)) return false;

    /* Unregister the inactive screen, then try switching to it. */
    bool ok_unreg = forma_screen_manager_unregister(mgr, "settings");
    bool ok_sw3 = forma_screen_manager_switch(mgr, "settings");
    fprintf(env->manifest, "ASSERT unregister_settings=%d switch_after_unregister=%d\n",
            ok_unreg, ok_sw3);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_unregistered", false)) return false;

    /* Destroy the manager: per contract it re-attaches every screen, so
     * both screens become visible stacked in the host Box. */
    forma_screen_manager_destroy(mgr);
    dyn_settle(window, env);
    if (!dyn_frame(window, env, "sc_destroyed", true)) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* Dispatcher                                                          */
static bool dyn_dirname(const char *out_path, char *buf, size_t cap) {
    const char *slash = strrchr(out_path, '/');
    const char *bslash = strrchr(out_path, '\\');
    const char *p = slash > bslash ? slash : bslash;
    if (!p) {
        snprintf(buf, cap, ".");
        return true;
    }
    size_t n = (size_t)(p - out_path);
    if (n >= cap) n = cap - 1;
    memcpy(buf, out_path, n);
    buf[n] = '\0';
    return true;
}

bool vqlab_scene_dyn(const char *scene, const VqlabArgs *args) {
    char dir[512];
    dyn_dirname(args->out, dir, sizeof(dir));
    char mpath[600];
    snprintf(mpath, sizeof(mpath), "%s/dyn_%s.txt", dir, scene);

    FormaWindow *window = forma_window_create(forma_window_config(
        .title = forma_string(DYN_TITLE), .width = DYN_W, .height = DYN_H,
        .resizable = forma_bool(true),
        .root_color = strncmp(scene, "dyn_iso_", 8) == 0
            ? forma_color_rgb(220, 220, 220) : forma_color_rgb(28, 30, 38)));
    if (!window) {
        fprintf(stderr, "dyn: forma_window_create failed\n");
        return false;
    }
    if (g_vqlab_visible) vqlab_show_lab_windows();
    SDL_GL_SetSwapInterval(0); /* бенчмаркинг: без vsync, как в scene_prof */

    FILE *m = fopen(mpath, "w");
    if (!m) {
        fprintf(stderr, "dyn: manifest open failed: %s\n", mpath);
        forma_window_destroy(window);
        return false;
    }
    DynEnv env = {dir, args->font_dir, args->image_path, args->frames,
                  m, NULL, 0, 0, 0};
    printf("[dyn] scene=%s manifest=%s\n", scene, mpath);

    bool ok = false;
    if (strcmp(scene, "dyn_popups") == 0) ok = scene_dyn_popups(window, &env);
    else if (strcmp(scene, "dyn_recycler") == 0) ok = scene_dyn_recycler(window, &env);
    else if (strcmp(scene, "dyn_states") == 0) ok = scene_dyn_states(window, &env, args);
    else if (strcmp(scene, "dyn_font") == 0) ok = scene_dyn_font(window, &env, args);
    else if (strcmp(scene, "dyn_tree") == 0) ok = scene_dyn_tree(window, &env);
    else if (strcmp(scene, "dyn_resize") == 0) ok = scene_dyn_resize(window, &env);
    else if (strcmp(scene, "dyn_clip_resize") == 0) ok = scene_dyn_clip_resize(window, &env);
    else if (strcmp(scene, "dyn_move") == 0) ok = scene_dyn_move(window, &env);
    else if (strcmp(scene, "dyn_overlap") == 0) ok = scene_dyn_overlap(window, &env);
    else if (strcmp(scene, "dyn_iso_owner") == 0) ok = scene_dyn_iso_owner(window, &env);
    else if (strcmp(scene, "dyn_iso_ref") == 0) ok = scene_dyn_iso_ref(window, &env);
    else if (strcmp(scene, "dyn_iso_translucent") == 0) ok = scene_dyn_iso_translucent(window, &env);
    else if (strcmp(scene, "dyn_iso_edge") == 0) ok = scene_dyn_iso_edge(window, &env);
    else if (strcmp(scene, "dyn_iso_inset") == 0) ok = scene_dyn_iso_inset(window, &env);
    else if (strcmp(scene, "dyn_iso_tbg") == 0) ok = scene_dyn_iso_tbg(window, &env);
    else if (strcmp(scene, "dyn_iso_multi") == 0) ok = scene_dyn_iso_multi(window, &env);
    else if (strcmp(scene, "dyn_iso_nested_cross") == 0) ok = scene_dyn_iso_nested_cross(window, &env);
    else if (strcmp(scene, "dyn_iso_nested_in") == 0) ok = scene_dyn_iso_nested_in(window, &env);
    else if (strcmp(scene, "dyn_iso_bgless") == 0) ok = scene_dyn_iso_bgless(window, &env);
    else if (strcmp(scene, "dyn_iso_text") == 0) ok = scene_dyn_iso_text(window, &env);
    else if (strcmp(scene, "dyn_screen") == 0) ok = scene_dyn_screen(window, &env);
    else fprintf(stderr, "unknown dyn scene: %s\n", scene);

    fclose(m);
    free(env.prev);
    forma_window_destroy(window);
    return ok;
}
