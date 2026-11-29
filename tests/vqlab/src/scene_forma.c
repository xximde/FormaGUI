/* FormaGUI widget scenes built from the public API only.
 * Every scene: create window, build tree, settle frames, capture.
 * Capture = GL readback of the just-presented frame (no PrintWindow/DWM). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <forma/forma.h>

/* Lab seam: FormaWindow is opaque here; the accessor only forwards. */
extern bool forma_platform_font_atlas_size(const void *window, int *width,
                                           int *height);

#include <SDL3/SDL.h>

#include "capture.h"
#include "vqlab.h"

typedef struct {
    const char *out;
    const char *font_dir;
    const char *image_path;
    int frames;
} FormaEnv;

static bool forma_settle_and_capture(FormaWindow *window, const FormaEnv *env,
                                     int extra_frames) {
    int frames = env->frames + extra_frames;
    for (int i = 0; i < frames; i++) forma_window_render(window);
    vqlab_park_cursor();
    for (int i = 0; i < 2; i++) forma_window_render(window);
    unsigned char *pix = NULL;
    int w = 0, h = 0;
    /* Post-swap readback: the FormaGUI GL context is still current after
     * forma_window_render; the presented frame stays readable. */
    if (!vqlab_read_gl_backbuffer_mem(&pix, &w, &h)) return false;
    bool ok = vqlab_write_bmp_mem(env->out, pix, w, h);
    free(pix);
    return ok;
}

static FormaFont *forma_load_font(FormaWindow *window, const char *font_dir,
                                  const char *file, float size) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", font_dir, file);
    FormaFontRangeSpan spans[2] = {
        {.first = 0x20, .last = 0x7E}, /* latin + punctuation */
        {.first = 0x400, .last = 0x45F} /* cyrillic */
    };
    return forma_font_load_spans(window, path, size, spans, 2);
}

/* ------------------------------------------------------------------ */
/* Widget grid: label, button, input, checkbox, switch, slider,       */
/* spinner, progress, separator — default theme, dark root.           */
static bool scene_widgets_grid(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    const char *spinner_items[] = {"First", "Second", "Third"};

    for (int row = 0; row < 4; row++) {
        FormaWidget *line = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fill(), .height = forma_size_fixed(64.0f),
            .spacing = forma_spacing(8.0f)));
        forma_widget_add(root, line);

        FormaWidget *w = NULL;

        w = forma_label_create(window, forma_label_config(
            .text = row % 2 ? "Лейбл cyr" : "Label lat",
            .width = forma_size_fixed(150.0f), .height = forma_size_fill(),
            .background = forma_rgb(38, 42, 56),
            .padding_x = forma_metric(8.0f), .padding_y = forma_metric(8.0f)));
        forma_widget_add(line, w);

        w = forma_button_create(window, forma_button_config(
            .text = "Button",
            .width = forma_size_fixed(120.0f), .height = forma_size_fill(),
            .border_width = forma_metric((float)(row % 3)),
            .radius = forma_metric(row == 3 ? 0.0f : 6.0f)));
        forma_widget_add(line, w);

        w = forma_input_create(window, forma_input_config(
            .text = "text 123",
            .placeholder = "placeholder",
            .width = forma_size_fixed(180.0f), .height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_checkbox_create(window, forma_checkbox_config(
            .checked = forma_bool(row >= 2),
            .width = forma_size_fixed(28.0f), .height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_switch_create(window, forma_switch_config(
            .checked = forma_bool(row >= 2),
            .width = forma_size_fixed(56.0f), .height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_slider_create(window, forma_slider_config(
            .min = forma_float(0.0f), .max = forma_float(100.0f),
            .value = forma_float(row * 33.0f),
            .width = forma_size_fill(), .height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_spinner_create(window, forma_spinner_config(
            .values = forma_spinner_values(spinner_items, 3),
            .selected = forma_spinner_selection(row < 3 ? (size_t)row : 0),
            .width = forma_size_fixed(140.0f), .height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_progress_create(window, forma_progress_config(
            .min = forma_float(0.0f), .max = forma_float(100.0f),
            .value = forma_float(row * 30.0f + 10.0f),
            .width = forma_size_fixed(140.0f), .height = forma_size_fill()));
        forma_widget_add(line, w);
    }

    FormaWidget *sep_solid = forma_separator_create(window, forma_separator_config(
        .width = forma_size_fill(), .height = forma_size_fixed(8.0f),
        .orientation = FORMA_SEPARATOR_HORIZONTAL,
        .style = FORMA_SEPARATOR_STYLE_SOLID,
        .thickness = forma_metric(1.0f)));
    forma_widget_add(root, sep_solid);

    FormaWidget *sep_dash = forma_separator_create(window, forma_separator_config(
        .width = forma_size_fill(), .height = forma_size_fixed(8.0f),
        .orientation = FORMA_SEPARATOR_HORIZONTAL,
        .style = FORMA_SEPARATOR_STYLE_DASHED,
        .thickness = forma_metric(1.0f), .dash_length = forma_metric(6.0f),
        .gap_length = forma_metric(4.0f)));
    forma_widget_add(root, sep_dash);

    FormaWidget *sep_dot = forma_separator_create(window, forma_separator_config(
        .width = forma_size_fill(), .height = forma_size_fixed(8.0f),
        .orientation = FORMA_SEPARATOR_HORIZONTAL,
        .style = FORMA_SEPARATOR_STYLE_DOTTED,
        .thickness = forma_metric(2.0f)));
    forma_widget_add(root, sep_dot);

    forma_window_set_root(window, root);
    return true;
}

/* Disabled variants of the same widgets. */
static bool scene_widgets_disabled(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *line = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line);

    FormaWidget *w = forma_button_create(window, forma_button_config(
        .text = "Disabled", .width = forma_size_fixed(120.0f),
        .height = forma_size_fill(), .disabled = forma_bool(true)));
    forma_widget_add(line, w);

    w = forma_checkbox_create(window, forma_checkbox_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .width = forma_size_fixed(28.0f), .height = forma_size_fill()));
    forma_widget_add(line, w);

    w = forma_switch_create(window, forma_switch_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .width = forma_size_fixed(56.0f), .height = forma_size_fill()));
    forma_widget_add(line, w);

    w = forma_slider_create(window, forma_slider_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(55.0f), .disabled = forma_bool(true),
        .width = forma_size_fill(), .height = forma_size_fill()));
    forma_widget_add(line, w);

    FormaWidget *line2 = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line2);

    w = forma_progress_create(window, forma_progress_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(40.0f),
        .width = forma_size_fixed(220.0f), .height = forma_size_fill()));
    forma_widget_add(line2, w);

    forma_window_set_root(window, root);
    return true;
}

/* Hover state: warp the OS cursor onto the button before capture. */
static bool scene_widgets_hover(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *line = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(64.0f),
        .padding = forma_padding(8.0f), .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line);

    FormaWidget *hover_btn = forma_button_create(window, forma_button_config(
        .text = "Hover target", .width = forma_size_fixed(200.0f),
        .height = forma_size_fill(), .name = "hover_btn",
        .hover_background = forma_rgb(110, 130, 200)));
    forma_widget_add(line, hover_btn);

    forma_window_set_root(window, root);
    return true;
}

/* Text sweep: sizes 8..96, dark and light rows, cyrillic + latin. */
static bool scene_text_sweep(FormaWindow *window, const FormaEnv *env) {
    if (!env->font_dir) return false;

    const int sizes[] = {8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 24, 32, 48, 64, 96};
    const int size_count = (int)(sizeof(sizes) / sizeof(sizes[0]));

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .spacing = forma_spacing(2.0f)));

    for (int i = 0; i < size_count; i++) {
        float size = (float)sizes[i];
        FormaFont *font = forma_load_font(window, env->font_dir, "text.ttf", size);
        if (!font) return false;

        char text[128];
        snprintf(text, sizeof(text), "Size %d The quick 0123 ЛЗЖЫщё", sizes[i]);

        FormaWidget *dark_row = forma_label_create(window, forma_label_config(
            .text = text,
            .width = forma_size_fill(), .height = forma_size_fixed(size + 8.0f),
            .background = forma_rgb(24, 26, 34), .text_color = forma_rgb(235, 238, 245),
            .padding_x = forma_metric(4.0f), .padding_y = forma_metric(4.0f)));
        forma_widget_set_font(dark_row, font);
        forma_widget_add(root, dark_row);

        FormaWidget *light_row = forma_label_create(window, forma_label_config(
            .text = text,
            .width = forma_size_fill(), .height = forma_size_fixed(size + 8.0f),
            .background = forma_rgb(240, 240, 244), .text_color = forma_rgb(20, 20, 28),
            .padding_x = forma_metric(4.0f), .padding_y = forma_metric(4.0f)));
        forma_widget_set_font(light_row, font);
        forma_widget_add(root, light_row);
    }

    forma_window_set_root(window, root);
    return true;
}

/* Fractional geometry: same labels at .5px offsets and a fractional size. */
static bool scene_text_fractional(FormaWindow *window, const FormaEnv *env) {
    if (!env->font_dir) return false;

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding_trbl(10.5f, 10.5f, 10.5f, 10.5f),
        .spacing = forma_spacing(0.5f)));

    FormaFont *int_font = forma_load_font(window, env->font_dir, "text.ttf", 13.0f);
    FormaFont *frac_font = forma_load_font(window, env->font_dir, "text.ttf", 13.5f);
    if (!int_font || !frac_font) return false;

    const char *lines[] = {"Integer 13px abcdef", "Integer 13px ABCDEF"};
    for (int i = 0; i < 2; i++) {
        FormaWidget *l = forma_label_create(window, forma_label_config(
            .text = lines[i],
            .width = forma_size_fill(), .height = forma_size_fixed(20.0f),
            .background = forma_rgb(30, 32, 42)));
        forma_widget_set_font(l, int_font);
        forma_widget_add(root, l);
    }
    const char *flines[] = {"Fraction 13.5px abcdef", "Fraction 13.5px ABCDEF"};
    for (int i = 0; i < 2; i++) {
        FormaWidget *l = forma_label_create(window, forma_label_config(
            .text = flines[i],
            .width = forma_size_fill(), .height = forma_size_fixed(20.0f),
            .background = forma_rgb(30, 32, 42)));
        forma_widget_set_font(l, frac_font);
        forma_widget_add(root, l);
    }

    /* Half-pixel offset boxes: fill backgrounds at fractional bounds. */
    for (int i = 0; i < 3; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fill(), .height = forma_size_fixed(33.0f),
            .background = forma_rgb(46 + i * 20, 52, 70),
            .padding = forma_padding(0.5f + (float)i)));
        forma_widget_add(root, b);
    }

    forma_window_set_root(window, root);
    return true;
}

/* Backdrop blur sweep: glasses OVERLAY the busy tiles via a float root. */
static bool scene_effects_backdrop(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_float_create(window, forma_float_config(
        .width = forma_size_fill(), .height = forma_size_fill()));

    /* Busy backdrop: alternating bright/dark tiles + text. */
    for (int i = 0; i < 6; i++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
            .width = forma_size_fill(), .height = forma_size_fixed(60.0f),
            .spacing = forma_spacing(6.0f)));
        forma_widget_add(root, row);
        forma_widget_set_position(row, forma_pos_px(10.0f), forma_pos_px(10.0f + i * 66.0f));
        for (int j = 0; j < 8; j++) {
            FormaColor c = (i + j) % 2 ? forma_rgb(230, 120, 40)
                                       : forma_rgb(30, 60, 160);
            FormaWidget *tile = forma_label_create(window, forma_label_config(
                .text = (i + j) % 3 == 0 ? "BACKDROP TEXT" : "текст фон",
                .width = forma_size_fill(), .height = forma_size_fill(),
                .background = c, .text_color = forma_rgb(255, 255, 255)));
            forma_widget_add(row, tile);
        }
    }

    /* Blurred glass panels at increasing radii, laid over the tile area. */
    const float radii[] = {2, 4, 8, 16, 32, 64};
    const float corners[] = {0, 8, 16, 32};
    for (int i = 0; i < 6; i++) {
        FormaWidget *glass = forma_box_create(window, forma_box_config(
            .width = forma_size_fixed(140.0f), .height = forma_size_fixed(70.0f),
            .background = forma_rgba(255, 255, 255, 60),
            .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(radii[i])))));
        forma_widget_add(root, glass);
        forma_widget_set_position(glass, forma_pos_px(30.0f + i * 150.0f),
                                  forma_pos_px(40.0f + (i % 3) * 100.0f));
        if (i < 4) {
            FormaWidget *corner_glass = forma_box_create(window, forma_box_config(
                .width = forma_size_fixed(90.0f), .height = forma_size_fixed(50.0f),
                .background = forma_rgba(40, 90, 220, 90),
                .radius = forma_metric(corners[i]),
                .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(12.0f)))));
            forma_widget_add(root, corner_glass);
            forma_widget_set_position(corner_glass, forma_pos_px(120.0f + i * 150.0f),
                                      forma_pos_px(120.0f + (i % 2) * 110.0f));
        }
    }

    forma_window_set_root(window, root);
    return true;
}

/* Nested / overlapping blur panels over each other and over text. */
static bool scene_effects_nested(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill()));

    /* Float root: busy banner and glasses as positioned siblings, glasses
     * added last so they draw over the banner. */
    FormaWidget *backdrop = forma_float_create(window, forma_float_config(
        .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(20, 24, 40)));
    forma_widget_add(root, backdrop);

    FormaWidget *busy = forma_label_create(window, forma_label_config(
        .text = "DENSE BACKDROP TEXT DENSE 0123456789",
        .width = forma_size_fill(), .height = forma_size_fixed(220.0f),
        .background = forma_rgb(200, 80, 30)));
    forma_widget_add(backdrop, busy);
    forma_widget_set_position(busy, forma_pos_px(0.0f), forma_pos_px(0.0f));

    FormaWidget *glass_a = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(260.0f), .height = forma_size_fixed(160.0f),
        .background = forma_rgba(255, 255, 255, 70),
        .radius = forma_metric(12.0f),
        .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(16.0f)))));
    forma_widget_add(backdrop, glass_a);
    forma_widget_set_position(glass_a, forma_pos_px(40.0f), forma_pos_px(120.0f));

    FormaWidget *glass_b = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(260.0f), .height = forma_size_fixed(160.0f),
        .background = forma_rgba(80, 160, 255, 90),
        .radius = forma_metric(24.0f),
        .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(32.0f)))));
    forma_widget_add(backdrop, glass_b);
    forma_widget_set_position(glass_b, forma_pos_px(180.0f), forma_pos_px(180.0f));

    forma_window_set_root(window, root);
    return true;
}

/* Scrollable box: scrollbar geometry and fractional content offsets. */
static bool scene_scroll(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(12.0f)));

    FormaWidget *scroll = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .scrollable = forma_bool(true),
        .background = forma_rgb(28, 30, 40),
        .spacing = forma_spacing(7.0f)));
    forma_widget_add(root, scroll);

    for (int i = 0; i < 30; i++) {
        FormaWidget *item = forma_label_create(window, forma_label_config(
            .text = "SCROLL ROW", .width = forma_size_fill(),
            .height = forma_size_fixed(47.0f),
            .background = forma_rgb(50 + (i % 4) * 12, 110, 170)));
        forma_widget_add(scroll, item);
    }

    forma_window_set_root(window, root);
    return true;
}

/* Image scaling: CONTAIN/FILL/STRETCH/COVER at fractional sizes. */
static bool scene_images(FormaWindow *window, const FormaEnv *env) {
    if (!env->image_path) return false;
    FormaImage *image = forma_image_load(window, env->image_path);
    if (!image) {
        fprintf(stderr, "image load failed: %s\n", env->image_path);
        return false;
    }

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f)));

    const FormaImageFit fits[] = {FORMA_IMAGE_FIT_CONTAIN, FORMA_IMAGE_FIT_FILL,
                                  FORMA_IMAGE_FIT_COVER, FORMA_IMAGE_FIT_SCALE_DOWN};
    for (int i = 0; i < 4; i++) {
        FormaWidget *w = forma_image_create(window, forma_image_config(
            .source = image, .width = forma_size_fill(),
            .height = forma_size_fixed(120.0f),
            .fit = fits[i]));
        forma_widget_add(root, w);
    }

    /* Region is normalized 0..1; production rejects invalid regions at
     * forma_image_create (forma_image_region_valid is internal to
     * core/widgets/image). 8 quadrant crops, 64px source -> 24px dest:
     * 2.67x minification without mipmaps - deliberate aliasing probe. */
    for (int i = 0; i < 8; i++) {
        FormaWidget *w = forma_image_create(window, forma_image_config(
            .source = image, .width = forma_size_fixed(24.0f),
            .height = forma_size_fixed(24.0f),
            .region = forma_image_region((i % 4) * 0.25f, (i / 4) * 0.5f,
                                         0.25f, 0.25f)));
        forma_widget_add(root, w);
    }

    forma_window_set_root(window, root);
    return true;
}

/* Layout probe: deterministic widget tree, bounds printed as PROBE lines.
 * CPU-side layout math only — portable invariant suite (level 2), runs on
 * any GPU/driver including llvmpipe CI. */
static bool scene_layout_probe(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .name = "p_root",
        .width = forma_size_fill(), .height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *fixed = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .name = "p_row_fixed",
        .width = forma_size_fill(), .height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, fixed);

    FormaWidget *lbl = forma_label_create(window, forma_label_config(
        .text = "Probe", .name = "p_label",
        .width = forma_size_fixed(150.0f), .height = forma_size_fill(),
        .padding_x = forma_metric(8.0f), .padding_y = forma_metric(8.0f)));
    forma_widget_add(fixed, lbl);

    FormaWidget *btn = forma_button_create(window, forma_button_config(
        .text = "B", .name = "p_button",
        .width = forma_size_fixed(120.0f), .height = forma_size_fill()));
    forma_widget_add(fixed, btn);

    FormaWidget *stretch = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .name = "p_row_fill",
        .width = forma_size_fill(), .height = forma_size_fixed(40.0f)));
    forma_widget_add(root, stretch);

    FormaWidget *half_a = forma_box_create(window, forma_box_config(
        .name = "p_half_a", .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(40, 44, 60)));
    forma_widget_add(stretch, half_a);
    FormaWidget *half_b = forma_box_create(window, forma_box_config(
        .name = "p_half_b", .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(46, 50, 66)));
    forma_widget_add(stretch, half_b);

    FormaWidget *scroll = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .name = "p_scroll", .width = forma_size_fill(),
        .height = forma_size_fixed(100.0f),
        .scrollable = forma_bool(true), .spacing = forma_spacing(7.0f)));
    forma_widget_add(root, scroll);
    for (int i = 0; i < 5; i++) {
        FormaWidget *item = forma_label_create(window, forma_label_config(
            .text = "ROW", .name = i == 0 ? "p_scroll_first" : NULL,
            .width = forma_size_fill(), .height = forma_size_fixed(47.0f)));
        forma_widget_add(scroll, item);
    }

    FormaWidget *frac = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .name = "p_frac_root",
        .width = forma_size_fill(), .height = forma_size_fixed(80.0f),
        .padding = forma_padding_trbl(10.5f, 10.5f, 10.5f, 10.5f),
        .spacing = forma_spacing(0.5f)));
    forma_widget_add(root, frac);
    FormaWidget *frac_child = forma_box_create(window, forma_box_config(
        .name = "p_frac_child", .width = forma_size_fill(),
        .height = forma_size_fixed(20.0f),
        .background = forma_rgb(30, 32, 42)));
    forma_widget_add(frac, frac_child);

    forma_window_set_root(window, root);
    return true;
}

static void forma_emit_probes(FormaWindow *window) {
    static const char *names[] = {
        "p_root", "p_row_fixed", "p_label", "p_button", "p_row_fill",
        "p_half_a", "p_half_b", "p_scroll", "p_scroll_first",
        "p_frac_root", "p_frac_child",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        FormaWidget *w = forma_window_find_widget(window, names[i]);
        FormaRect r;
        if (w && forma_widget_get_bounds(w, &r)) {
            printf("PROBE %s %.4f %.4f %.4f %.4f\n",
                   names[i], r.x, r.y, r.width, r.height);
        }
    }
}

/* ------------------------------------------------------------------ */
/* box_props: pixel-property audit of the Box face rasterization      */
/* (render regression 2026-11-29). Prints PROP <name> <value> lines   */
/* for the props suite; values are thresholded invariants, not        */
/* goldens-by-trust: fractional Box edges must produce a crisp        */
/* single-column transition (rect edge snap), integer adjacency       */
/* seams stay crisp, centered fractional edges are symmetric, and     */
/* text soft-pixel counts pin the oversample default per size.        */
/* Analysis assumes the default logical viewport 980x760 (no          */
/* FORMA_UI_SCALE): device scale = captured width / 980.              */

static int props_count_cols(const unsigned char *pix, int w,
                            int x0, int x1, int y0, int y1,
                            int lo, int hi) {
    int cols = 0;
    if (x0 < 0) x0 = 0;
    if (x1 > w) x1 = w;
    if (x0 >= x1 || y0 >= y1) return -1;
    for (int x = x0; x < x1; x++) {
        for (int y = y0; y < y1; y++) {
            int v = pix[((size_t)y * (size_t)w + (size_t)x) * 4]; /* BGRA, gray */
            if (v > lo && v < hi) { cols++; break; }
        }
    }
    return cols;
}

static int props_count_soft(const unsigned char *pix, int w,
                            int x0, int x1, int y0, int y1) {
    int n = 0;
    if (x0 < 0) x0 = 0;
    if (x1 > w) x1 = w;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int v = pix[((size_t)y * (size_t)w + (size_t)x) * 4];
            if (v > 32 && v < 222) n++;
        }
    return n;
}

static int props_dev(float logical, float s) {
    int v = (int)(logical * s + 0.5f);
    return v < 0 ? 0 : v;
}

static void props_edge_window(float logical_edge, float s, int w, int *x0, int *x1) {
    int a = (int)(logical_edge * s - 6.0f);
    int b = (int)(logical_edge * s + 6.0f) + 1;
    *x0 = a < 0 ? 0 : a;
    *x1 = b > w ? w : b;
}

static void props_analyze_and_print(const unsigned char *pix, int w, int h) {
    float s = (float)w / 980.0f;
    int x0, x1;

    printf("PROP scale %.2f\n", s);

    /* row 1 (y 0..120): spacer 100.5 | A 200.5 rgb(40) | B 200.5 rgb(64) */
    {
        int y0 = props_dev(2.0f, s), y1 = props_dev(118.0f, s);
        props_edge_window(100.5f, s, w, &x0, &x1);
        printf("PROP edge_frac_a_left %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 30, 34));
        props_edge_window(301.0f, s, w, &x0, &x1);
        printf("PROP seam_int_ab %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 46, 58));
        props_edge_window(501.5f, s, w, &x0, &x1);
        printf("PROP edge_frac_b_right %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 30, 58));
    }

    /* row 2 (y 120..240): centered panel C 301 -> edges 339.5 / 640.5 */
    {
        int y0 = props_dev(122.0f, s), y1 = props_dev(238.0f, s);
        int cl, cr;
        props_edge_window(339.5f, s, w, &x0, &x1);
        printf("PROP center_left %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 30, 34));
        props_edge_window(640.5f, s, w, &x0, &x1);
        printf("PROP center_right %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 30, 34));
        props_edge_window(340.0f, s, w, &x0, &x1); /* wide 30px window */
        cl = props_count_cols(pix, w, x0, x0 + 30, y0, y1, 30, 34);
        cr = props_count_cols(pix, w, x0 + 300, x0 + 330, y0, y1, 30, 34);
        printf("PROP center_sym_delta %d\n", cl < 0 || cr < 0 ? -1 : (cl > cr ? cl - cr : cr - cl));
    }

    /* row 3 (y 240..360): spacer 50.5 + rounded r=8 panel D 300.5;
     * scan the straight run only (12..108), corners are arc-landed. */
    {
        int y0 = props_dev(252.0f, s), y1 = props_dev(348.0f, s);
        props_edge_window(50.5f, s, w, &x0, &x1);
        printf("PROP rounded_left %d\n",
               props_count_cols(pix, w, x0, x1, y0, y1, 30, 34));
    }

    /* text block (y 360..666): nine sizes, soft-pixel counts pin the
     * rasterization per size (oversample regression = sharp increase). */
    {
        static const float sizes[] = { 10.0f, 12.0f, 13.0f, 14.0f, 16.0f,
                                       18.0f, 24.0f, 32.0f, 11.11f };
        for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
            float top = 360.0f + 34.0f * (float)i;
            int y0 = props_dev(top + 5.0f, s), y1 = props_dev(top + 29.0f, s);
            char name[32];
            snprintf(name, sizeof(name), "text_soft_%.2f", sizes[i]);
            printf("PROP %s %d\n", name,
                   props_count_soft(pix, w, 0, w, y0, y1));
        }
    }
}

static bool scene_box_props(FormaWindow *window, const FormaEnv *env) {
    if (!env->font_dir) return false;

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(24, 24, 24)));

    /* row 1: fractional outer edges on A (100.5) and B (501.5), integer
     * adjacency seam A|B at 301.0 — A and B touch exactly. */
    FormaWidget *row1 = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(120.0f),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(root, row1);
    FormaWidget *sp1 = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(100.5f), .height = forma_size_fill(),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(row1, sp1);
    FormaWidget *pa = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(200.5f), .height = forma_size_fill(),
        .background = forma_rgb(40, 40, 40), .radius = forma_metric(0.0f)));
    forma_widget_add(row1, pa);
    FormaWidget *pb = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(200.5f), .height = forma_size_fill(),
        .background = forma_rgb(64, 64, 64), .radius = forma_metric(0.0f)));
    forma_widget_add(row1, pb);

    /* row 2: centered 301-wide panel C — both edges fractional (339.5 / 640.5) */
    FormaWidget *row2 = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(120.0f),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(root, row2);
    FormaWidget *sp2a = forma_box_create(window, forma_box_config(
        .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(row2, sp2a);
    FormaWidget *pc = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(301.0f), .height = forma_size_fill(),
        .background = forma_rgb(40, 40, 40), .radius = forma_metric(0.0f)));
    forma_widget_add(row2, pc);
    FormaWidget *sp2b = forma_box_create(window, forma_box_config(
        .width = forma_size_fill(), .height = forma_size_fill(),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(row2, sp2b);

    /* row 3: fractional left edge + rounded r=8 panel D (300.5 wide) */
    FormaWidget *row3 = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
        .width = forma_size_fill(), .height = forma_size_fixed(120.0f),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(root, row3);
    FormaWidget *sp3 = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(50.5f), .height = forma_size_fill(),
        .background = forma_rgb(24, 24, 24)));
    forma_widget_add(row3, sp3);
    FormaWidget *pd = forma_box_create(window, forma_box_config(
        .width = forma_size_fixed(300.5f), .height = forma_size_fill(),
        .background = forma_rgb(40, 40, 40), .radius = forma_metric(8.0f)));
    forma_widget_add(row3, pd);

    /* text block: the nine audit sizes including 11.11 px */
    static const float sizes[] = { 10.0f, 12.0f, 13.0f, 14.0f, 16.0f,
                                   18.0f, 24.0f, 32.0f, 11.11f };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        FormaFont *font = forma_load_font(window, env->font_dir, "text.ttf", sizes[i]);
        if (!font) return false;
        char text[96];
        snprintf(text, sizeof(text), "Hamburg AV Wa 0123 - %.2fpx", sizes[i]);
        FormaWidget *row = forma_label_create(window, forma_label_config(
            .text = text,
            .width = forma_size_fill(), .height = forma_size_fixed(34.0f),
            .background = forma_rgb(24, 24, 24),
            .text_color = forma_rgb(230, 230, 230),
            .padding_x = forma_metric(8.0f)));
        forma_widget_set_font(row, font);
        forma_widget_add(root, row);
    }

    forma_window_set_root(window, root);
    return true;
}

bool vqlab_scene_forma(const char *scene, const VqlabArgs *args) {
    FormaEnv env = {args->out, args->font_dir, args->image_path, args->frames};

    FormaColor root_bg = forma_rgb(28, 30, 38);

    FormaWindow *window = forma_window_create(forma_window_config(
        .title = "vqlab-forma", .width = 980, .height = 760, .resizable = true,
        .root_color = root_bg));
    if (!window) {
        fprintf(stderr, "forma_window_create failed\n");
        return false;
    }

    /* Windows are created hidden by the test build; the manual visible
     * regime (VQLAB_VISIBLE=1) shows them after create. */
    if (g_vqlab_visible)
        vqlab_show_lab_windows();

    bool ok;
    if (strcmp(scene, "widgets_grid") == 0) ok = scene_widgets_grid(window, &env);
    else if (strcmp(scene, "widgets_disabled") == 0) ok = scene_widgets_disabled(window, &env);
    else if (strcmp(scene, "widgets_hover") == 0) ok = scene_widgets_hover(window, &env);
    else if (strcmp(scene, "text_sweep") == 0) ok = scene_text_sweep(window, &env);
    else if (strcmp(scene, "text_fractional") == 0) ok = scene_text_fractional(window, &env);
    else if (strcmp(scene, "effects_backdrop") == 0) ok = scene_effects_backdrop(window, &env);
    else if (strcmp(scene, "effects_nested") == 0) ok = scene_effects_nested(window, &env);
    else if (strcmp(scene, "scroll") == 0) ok = scene_scroll(window, &env);
    else if (strcmp(scene, "images") == 0) ok = scene_images(window, &env);
    else if (strcmp(scene, "layout_probe") == 0) ok = scene_layout_probe(window, &env);
    else if (strcmp(scene, "box_props") == 0) ok = scene_box_props(window, &env);
    else {
        fprintf(stderr, "unknown forma scene: %s\n", scene);
        forma_window_destroy(window);
        return false;
    }

    if (!ok) {
        forma_window_destroy(window);
        return false;
    }

    if (strcmp(scene, "layout_probe") == 0) {
        for (int i = 0; i < env.frames; i++) forma_window_render(window);
        forma_emit_probes(window);
        forma_window_destroy(window);
        return true;
    }

    if (strcmp(scene, "box_props") == 0) {
        unsigned char *pix = NULL;
        int w = 0, h = 0;
        for (int i = 0; i < env.frames; i++) forma_window_render(window);
        vqlab_park_cursor();
        for (int i = 0; i < 2; i++) forma_window_render(window);
        if (!vqlab_read_gl_backbuffer_mem(&pix, &w, &h)) {
            forma_window_destroy(window);
            return false;
        }
        props_analyze_and_print(pix, w, h);
        bool captured = vqlab_write_bmp_mem(env.out, pix, w, h);
        free(pix);
        forma_window_destroy(window);
        return captured;
    }

    /* Hover scene: park first, settle, then warp onto the named button. */
    if (strcmp(scene, "widgets_hover") == 0) {
        for (int i = 0; i < env.frames; i++) forma_window_render(window);
        FormaWidget *btn = forma_window_find_widget(window, "hover_btn");
        if (btn) {
            FormaRect bounds;
            if (forma_widget_get_bounds(btn, &bounds)) {
                /* SDL3's Windows backend ignores WM_MOUSEMOVE (raw input is
                 * registered), so only warps targeting the foreground window
                 * update SDL's mouse state. Raise + warp via SDL itself. */
                int count = 0;
                SDL_Window **wins = SDL_GetWindows(&count);
                SDL_Window *sdl = NULL;
                for (int i = 0; i < count; i++) {
                    int w, h;
                    SDL_GetWindowSize(wins[i], &w, &h);
                    if (w == 980 && h == 760) { sdl = wins[i]; break; }
                }
#ifdef _WIN32
                HWND hwnd = FindWindowA(NULL, "vqlab-forma");
                if (hwnd) {
                    SetForegroundWindow(hwnd);
                    SetFocus(hwnd);
                }
#else
                HWND hwnd = NULL;
#endif
                if (sdl) SDL_RaiseWindow(sdl);
                for (int i = 0; i < 3; i++) forma_window_render(window);
                if (sdl) SDL_WarpMouseInWindow(sdl, bounds.x + bounds.width / 2.0f,
                                               bounds.y + bounds.height / 2.0f);
                else if (hwnd) {
                    POINT origin = {0, 0};
                    ClientToScreen(hwnd, &origin);
                    SetCursorPos(origin.x + (int)bounds.x + (int)bounds.width / 2,
                                 origin.y + (int)bounds.y + (int)bounds.height / 2);
                }
            }
        }
    } else {
        vqlab_park_cursor();
    }

    for (int i = 0; i < 4; i++) forma_window_render(window);
    {
        /* Lab probe: atlas dims after scene fonts are baked (stdout). */
        int aw = 0, ah = 0;
        if (forma_platform_font_atlas_size(window, &aw, &ah))
            printf("[atlas] %dx%d (%.2fMB rgba32)\n", aw, ah,
                   (double)aw * (double)ah * 4.0 / (1024.0 * 1024.0));
    }
    if (strcmp(scene, "widgets_hover") == 0) {
        float mx, my; Uint32 state = SDL_GetMouseState(&mx, &my);
        printf("[hover-debug] sdl mouse=(%.1f,%.1f) state=%u\n", mx, my, state);
    }
    unsigned char *pix = NULL;
    int w = 0, h = 0;
    bool captured = vqlab_read_gl_backbuffer_mem(&pix, &w, &h);
    if (captured) {
        captured = vqlab_write_bmp_mem(env.out, pix, w, h);
        free(pix);
    }
    forma_window_destroy(window);
    return captured;
}
