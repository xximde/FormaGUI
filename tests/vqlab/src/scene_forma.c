/* FormaGUI widget scenes built from the public API only.
 * Every scene: create window, build tree, settle frames, capture.
 * Capture = GL readback of the just-presented frame (no PrintWindow/DWM). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "platform/platform.h"
#include "core/window/forma_window_internal.h"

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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    const char *spinner_items[] = {"First", "Second", "Third"};

    for (int row = 0; row < 4; row++) {
        FormaWidget *line = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
            .spacing = forma_spacing(8.0f)));
        forma_widget_add(root, line);

        FormaWidget *w = NULL;

        w = forma_label_create(window, forma_label_config(
            .text = forma_string(row % 2 ? "Лейбл cyr" : "Label lat"),
            .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fill(),
            .background = forma_color_rgb(38, 42, 56),
            .padding = forma_padding_xy(8.0f, 8.0f)));
        forma_widget_add(line, w);

        w = forma_button_create(window, forma_button_config(
            .text = forma_string("Button"),
            .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fill(),
            .border.width = forma_metric((float)(row % 3)),
            .rounding = forma_rounding(row == 3 ? 0.0f : 6.0f)));
        forma_widget_add(line, w);

        w = forma_input_create(window, forma_input_config(
            .text = forma_string("text 123"),
            .placeholder = forma_string("placeholder"),
            .size.width = forma_size_fixed(180.0f), .size.height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_checkbox_create(window, forma_checkbox_config(
            .checked = forma_bool(row >= 2),
            .size.width = forma_size_fixed(28.0f), .size.height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_switch_create(window, forma_switch_config(
            .checked = forma_bool(row >= 2),
            .size.width = forma_size_fixed(56.0f), .size.height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_slider_create(window, forma_slider_config(
            .min = forma_float(0.0f), .max = forma_float(100.0f),
            .value = forma_float(row * 33.0f),
            .size.width = forma_size_fill(), .size.height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_spinner_create(window, forma_spinner_config(
            .values = forma_spinner_values(spinner_items, 3),
            .selected = forma_spinner_selection(row < 3 ? (size_t)row : 0),
            .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fill()));
        forma_widget_add(line, w);

        w = forma_progress_create(window, forma_progress_config(
            .min = forma_float(0.0f), .max = forma_float(100.0f),
            .value = forma_float(row * 30.0f + 10.0f),
            .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fill()));
        forma_widget_add(line, w);
    }

    FormaWidget *sep_solid = forma_separator_create(window, forma_separator_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f),
        .orientation = FORMA_SEPARATOR_HORIZONTAL,
        .style = FORMA_SEPARATOR_STYLE_SOLID,
        .thickness = forma_metric(1.0f)));
    forma_widget_add(root, sep_solid);

    FormaWidget *sep_dash = forma_separator_create(window, forma_separator_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f),
        .orientation = FORMA_SEPARATOR_HORIZONTAL,
        .style = FORMA_SEPARATOR_STYLE_DASHED,
        .thickness = forma_metric(1.0f), .dash_length = forma_metric(6.0f),
        .gap_length = forma_metric(4.0f)));
    forma_widget_add(root, sep_dash);

    FormaWidget *sep_dot = forma_separator_create(window, forma_separator_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f),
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *line = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line);

    FormaWidget *w = forma_button_create(window, forma_button_config(
        .text = forma_string("Disabled"), .size.width = forma_size_fixed(120.0f),
        .size.height = forma_size_fill(), .disabled = forma_bool(true)));
    forma_widget_add(line, w);

    w = forma_checkbox_create(window, forma_checkbox_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(28.0f), .size.height = forma_size_fill()));
    forma_widget_add(line, w);

    w = forma_switch_create(window, forma_switch_config(
        .checked = forma_bool(true), .disabled = forma_bool(true),
        .size.width = forma_size_fixed(56.0f), .size.height = forma_size_fill()));
    forma_widget_add(line, w);

    w = forma_slider_create(window, forma_slider_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(55.0f), .disabled = forma_bool(true),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(line, w);

    FormaWidget *line2 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line2);

    w = forma_progress_create(window, forma_progress_config(
        .min = forma_float(0.0f), .max = forma_float(100.0f),
        .value = forma_float(40.0f),
        .size.width = forma_size_fixed(220.0f), .size.height = forma_size_fill()));
    forma_widget_add(line2, w);

    forma_window_set_root(window, root);
    return true;
}

/* Hover state: warp the OS cursor onto the button before capture. */
static bool scene_widgets_hover(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *line = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
        .padding = forma_padding(8.0f), .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, line);

    FormaWidget *hover_btn = forma_button_create(window, forma_button_config(
        .text = forma_string("Hover target"), .size.width = forma_size_fixed(200.0f),
        .size.height = forma_size_fill(), .name = forma_string("hover_btn"),
        .hover_background = forma_color_rgb(110, 130, 200)));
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .spacing = forma_spacing(2.0f)));

    for (int i = 0; i < size_count; i++) {
        float size = (float)sizes[i];
        FormaFont *font = forma_load_font(window, env->font_dir, "text.ttf", size);
        if (!font) return false;

        char text[128];
        snprintf(text, sizeof(text), "Size %d The quick 0123 ЛЗЖЫщё", sizes[i]);

        FormaWidget *dark_row = forma_label_create(window, forma_label_config(
            .text = forma_string(text),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(size + 8.0f),
            .background = forma_color_rgb(24, 26, 34), .text_color = forma_color_rgb(235, 238, 245),
            .padding = forma_padding_xy(4.0f, 4.0f)));
        forma_widget_set_font(dark_row, font);
        forma_widget_add(root, dark_row);

        FormaWidget *light_row = forma_label_create(window, forma_label_config(
            .text = forma_string(text),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(size + 8.0f),
            .background = forma_color_rgb(240, 240, 244), .text_color = forma_color_rgb(20, 20, 28),
            .padding = forma_padding_xy(4.0f, 4.0f)));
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding_trbl(10.5f, 10.5f, 10.5f, 10.5f),
        .spacing = forma_spacing(0.5f)));

    FormaFont *int_font = forma_load_font(window, env->font_dir, "text.ttf", 13.0f);
    FormaFont *frac_font = forma_load_font(window, env->font_dir, "text.ttf", 13.5f);
    if (!int_font || !frac_font) return false;

    const char *lines[] = {"Integer 13px abcdef", "Integer 13px ABCDEF"};
    for (int i = 0; i < 2; i++) {
        FormaWidget *l = forma_label_create(window, forma_label_config(
            .text = forma_string(lines[i]),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
            .background = forma_color_rgb(30, 32, 42)));
        forma_widget_set_font(l, int_font);
        forma_widget_add(root, l);
    }
    const char *flines[] = {"Fraction 13.5px abcdef", "Fraction 13.5px ABCDEF"};
    for (int i = 0; i < 2; i++) {
        FormaWidget *l = forma_label_create(window, forma_label_config(
            .text = forma_string(flines[i]),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
            .background = forma_color_rgb(30, 32, 42)));
        forma_widget_set_font(l, frac_font);
        forma_widget_add(root, l);
    }

    /* Half-pixel offset boxes: fill backgrounds at fractional bounds. */
    for (int i = 0; i < 3; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(33.0f),
            .background = forma_color_rgb(46 + i * 20, 52, 70),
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
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));

    /* Busy backdrop: alternating bright/dark tiles + text. */
    for (int i = 0; i < 6; i++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_HORIZONTAL,
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
            .spacing = forma_spacing(6.0f)));
        forma_widget_add(root, row);
        forma_widget_set_position(row, forma_pos_px(10.0f), forma_pos_px(10.0f + i * 66.0f));
        for (int j = 0; j < 8; j++) {
            FormaColor c = (i + j) % 2 ? forma_color_rgb(230, 120, 40)
                                       : forma_color_rgb(30, 60, 160);
            FormaWidget *tile = forma_label_create(window, forma_label_config(
                .text = forma_string((i + j) % 3 == 0 ? "BACKDROP TEXT" : "текст фон"),
                .size.width = forma_size_fill(), .size.height = forma_size_fill(),
                .background = c, .text_color = forma_color_rgb(255, 255, 255)));
            forma_widget_add(row, tile);
        }
    }

    /* Blurred glass panels at increasing radii, laid over the tile area. */
    const float radii[] = {2, 4, 8, 16, 32, 64};
    const float corners[] = {0, 8, 16, 32};
    for (int i = 0; i < 6; i++) {
        FormaWidget *glass = forma_box_create(window, forma_box_config(
            .size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(70.0f),
            .background = forma_color_rgba(255, 255, 255, 60),
            .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(radii[i])))));
        forma_widget_add(root, glass);
        forma_widget_set_position(glass, forma_pos_px(30.0f + i * 150.0f),
                                  forma_pos_px(40.0f + (i % 3) * 100.0f));
        if (i < 4) {
            FormaWidget *corner_glass = forma_box_create(window, forma_box_config(
                .size.width = forma_size_fixed(90.0f), .size.height = forma_size_fixed(50.0f),
                .background = forma_color_rgba(40, 90, 220, 90),
                .rounding = forma_rounding(corners[i]),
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));

    /* Float root: busy banner and glasses as positioned siblings, glasses
     * added last so they draw over the banner. */
    FormaWidget *backdrop = forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(20, 24, 40)));
    forma_widget_add(root, backdrop);

    FormaWidget *busy = forma_label_create(window, forma_label_config(
        .text = forma_string("DENSE BACKDROP TEXT DENSE 0123456789"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(220.0f),
        .background = forma_color_rgb(200, 80, 30)));
    forma_widget_add(backdrop, busy);
    forma_widget_set_position(busy, forma_pos_px(0.0f), forma_pos_px(0.0f));

    FormaWidget *glass_a = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(160.0f),
        .background = forma_color_rgba(255, 255, 255, 70),
        .rounding = forma_rounding(12.0f),
        .effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(16.0f)))));
    forma_widget_add(backdrop, glass_a);
    forma_widget_set_position(glass_a, forma_pos_px(40.0f), forma_pos_px(120.0f));

    FormaWidget *glass_b = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(160.0f),
        .background = forma_color_rgba(80, 160, 255, 90),
        .rounding = forma_rounding(24.0f),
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f)));

    FormaWidget *scroll = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .scrollable = forma_bool(true),
        .background = forma_color_rgb(28, 30, 40),
        .spacing = forma_spacing(7.0f)));
    forma_widget_add(root, scroll);

    for (int i = 0; i < 30; i++) {
        FormaWidget *item = forma_label_create(window, forma_label_config(
            .text = forma_string("SCROLL ROW"), .size.width = forma_size_fill(),
            .size.height = forma_size_fixed(47.0f),
            .background = forma_color_rgb(50 + (i % 4) * 12, 110, 170)));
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f)));

    const FormaImageFit fits[] = {FORMA_IMAGE_FIT_CONTAIN, FORMA_IMAGE_FIT_FILL,
                                  FORMA_IMAGE_FIT_COVER, FORMA_IMAGE_FIT_SCALE_DOWN};
    for (int i = 0; i < 4; i++) {
        FormaWidget *w = forma_image_create(window, forma_image_config(
            .source = image, .size.width = forma_size_fill(),
            .size.height = forma_size_fixed(120.0f),
            .fit = fits[i]));
        forma_widget_add(root, w);
    }

    /* Region is normalized 0..1; production rejects invalid regions at
     * forma_image_create (forma_image_region_valid is internal to
     * core/widgets/image). 8 quadrant crops, 64px source -> 24px dest:
     * 2.67x minification without mipmaps - deliberate aliasing probe. */
    for (int i = 0; i < 8; i++) {
        FormaWidget *w = forma_image_create(window, forma_image_config(
            .source = image, .size.width = forma_size_fixed(24.0f),
            .size.height = forma_size_fixed(24.0f),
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .name = forma_string("p_root"),
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(16.0f), .spacing = forma_spacing(10.0f)));

    FormaWidget *fixed = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .name = forma_string("p_row_fixed"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
        .spacing = forma_spacing(8.0f)));
    forma_widget_add(root, fixed);

    FormaWidget *lbl = forma_label_create(window, forma_label_config(
        .text = forma_string("Probe"), .name = forma_string("p_label"),
        .size.width = forma_size_fixed(150.0f), .size.height = forma_size_fill(),
        .padding = forma_padding_xy(8.0f, 8.0f)));
    forma_widget_add(fixed, lbl);

    FormaWidget *btn = forma_button_create(window, forma_button_config(
        .text = forma_string("B"), .name = forma_string("p_button"),
        .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fill()));
    forma_widget_add(fixed, btn);

    FormaWidget *stretch = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .name = forma_string("p_row_fill"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)));
    forma_widget_add(root, stretch);

    FormaWidget *half_a = forma_box_create(window, forma_box_config(
        .name = forma_string("p_half_a"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 44, 60)));
    forma_widget_add(stretch, half_a);
    FormaWidget *half_b = forma_box_create(window, forma_box_config(
        .name = forma_string("p_half_b"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(46, 50, 66)));
    forma_widget_add(stretch, half_b);

    FormaWidget *scroll = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .name = forma_string("p_scroll"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(100.0f),
        .scrollable = forma_bool(true), .spacing = forma_spacing(7.0f)));
    forma_widget_add(root, scroll);
    for (int i = 0; i < 5; i++) {
        FormaWidget *item = forma_label_create(window, forma_label_config(
            .text = forma_string("ROW"), .name = forma_string(i == 0 ? "p_scroll_first" : NULL),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(47.0f)));
        forma_widget_add(scroll, item);
    }

    FormaWidget *frac = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .name = forma_string("p_frac_root"),
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f),
        .padding = forma_padding_trbl(10.5f, 10.5f, 10.5f, 10.5f),
        .spacing = forma_spacing(0.5f)));
    forma_widget_add(root, frac);
    FormaWidget *frac_child = forma_box_create(window, forma_box_config(
        .name = forma_string("p_frac_child"), .size.width = forma_size_fill(),
        .size.height = forma_size_fixed(20.0f),
        .background = forma_color_rgb(30, 32, 42)));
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
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(24, 24, 24)));

    /* row 1: fractional outer edges on A (100.5) and B (501.5), integer
     * adjacency seam A|B at 301.0 — A and B touch exactly. */
    FormaWidget *row1 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(root, row1);
    FormaWidget *sp1 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(100.5f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(row1, sp1);
    FormaWidget *pa = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(200.5f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 40, 40), .rounding = forma_rounding(0.0f)));
    forma_widget_add(row1, pa);
    FormaWidget *pb = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(200.5f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(64, 64, 64), .rounding = forma_rounding(0.0f)));
    forma_widget_add(row1, pb);

    /* row 2: centered 301-wide panel C — both edges fractional (339.5 / 640.5) */
    FormaWidget *row2 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(root, row2);
    FormaWidget *sp2a = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(row2, sp2a);
    FormaWidget *pc = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(301.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 40, 40), .rounding = forma_rounding(0.0f)));
    forma_widget_add(row2, pc);
    FormaWidget *sp2b = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(row2, sp2b);

    /* row 3: fractional left edge + rounded r=8 panel D (300.5 wide) */
    FormaWidget *row3 = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(root, row3);
    FormaWidget *sp3 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(50.5f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(24, 24, 24)));
    forma_widget_add(row3, sp3);
    FormaWidget *pd = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(300.5f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 40, 40), .rounding = forma_rounding(8.0f)));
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
            .text = forma_string(text),
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(34.0f),
            .background = forma_color_rgb(24, 24, 24),
            .text_color = forma_color_rgb(230, 230, 230),
            .padding = forma_padding_xy(8.0f, 0.0f)));
        forma_widget_set_font(row, font);
        forma_widget_add(root, row);
    }

    forma_window_set_root(window, root);
    return true;
}

/* ------------------------------------------------------------------ */
/* clipping scenes (этап 4): rounded-маски, роли композиции, глубина   */
/* цепи за лимитом (D9), скроллбар под собственной маской, приёмочные  */
/* сценарии владельца. Все сцены прямоугольные боксы — шрифты не нужны. */
static FormaWidget *clip_float_root(FormaWindow *window) {
    return forma_float_create(window, forma_float_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
}

static FormaWidget *clip_place(FormaWindow *window, FormaWidget *root,
                               float x, float y, float w, float h, float r,
                               FormaBool clip_flag, FormaColor bg) {
    FormaWidget *b = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h),
        .background = bg, .rounding = forma_rounding(r), .clip = clip_flag));
    forma_widget_add(root, b);
    forma_widget_set_position(b, forma_pos_px(x), forma_pos_px(y));
    return b;
}

/* Канонический titlebar: r=8, три прямоугольные кнопки прижаты к правому
 * краю, close пересекает верхнюю и нижнюю дуги (приёмка владельца). */
static bool scene_clip_titlebar(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *bar = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(260.0f),
        .size.height = forma_size_fixed(40.0f),
        .background = forma_color_rgb(40, 44, 56),
        .rounding = forma_rounding(8.0f), .clip = forma_bool(true)));
    forma_widget_add(root, bar);
    forma_widget_set_position(bar, forma_pos_px(40.0f), forma_pos_px(40.0f));
    FormaWidget *filler = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(bar, filler);
    const unsigned char btn_col[3][3] = {{70, 76, 92}, {70, 76, 92}, {170, 60, 60}};
    for (int i = 0; i < 3; i++) {
        FormaWidget *b = forma_box_create(window, forma_box_config(
            .size.width = forma_size_fixed(46.0f), .size.height = forma_size_fill(),
            .background = forma_color_rgb(btn_col[i][0], btn_col[i][1], btn_col[i][2])));
        forma_widget_add(bar, b);
    }
    forma_window_set_root(window, root);
    return true;
}

/* Частичный и полный выход из маски: широкий/высокий дети выходят за
 * границы частично, угловой квадрат лежит внутри AABB, но за скруглением
 * (AABB-fallback бы его показал). clip=false — контроль A/B. */
static bool clip_rect_overflow_scene(FormaWindow *window, FormaBool clip_flag) {
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = clip_place(window, root, 40.0f, 40.0f, 400.0f, 300.0f, 12.0f,
        clip_flag, forma_color_rgb(60, 70, 90));
    FormaWidget *corner_row = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(16.0f)));
    forma_widget_add(a, corner_row);
    FormaWidget *cfill = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(corner_row, cfill);
    FormaWidget *csq = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(10.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(60, 170, 220)));
    forma_widget_add(corner_row, csq);
    FormaWidget *wide = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(500.0f), .size.height = forma_size_fixed(100.0f),
        .background = forma_color_rgb(170, 120, 60)));
    forma_widget_add(a, wide);
    FormaWidget *tall = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(500.0f),
        .background = forma_color_rgb(120, 170, 60)));
    forma_widget_add(a, tall);
    forma_window_set_root(window, root);
    return true;
}

static bool scene_clip_rect_on(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    return clip_rect_overflow_scene(window, forma_bool(true));
}

static bool scene_clip_rect_off(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    return clip_rect_overflow_scene(window, forma_bool(false));
}

/* Вложенные радиусы и смешанные флаги: внутренний r=4 клипует, второй
 * r=8 не клипует — его ребёнок рисует за его границей, но остаётся в
 * цепи внешнего. */
static bool scene_clip_nested_radii(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *outer = clip_place(window, root, 40.0f, 40.0f, 400.0f, 300.0f, 12.0f,
        forma_bool(true), forma_color_rgb(60, 70, 90));
    FormaWidget *inner = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(200.0f),
        .background = forma_color_rgb(90, 110, 140),
        .rounding = forma_rounding(4.0f), .clip = forma_bool(true)));
    forma_widget_add(outer, inner);
    FormaWidget *wide = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(360.0f), .size.height = forma_size_fixed(100.0f),
        .background = forma_color_rgb(170, 120, 60)));
    forma_widget_add(inner, wide);
    FormaWidget *inner2 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(80.0f),
        .background = forma_color_rgb(110, 90, 140),
        .rounding = forma_rounding(8.0f), .clip = forma_bool(false)));
    forma_widget_add(outer, inner2);
    FormaWidget *wide2 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(360.0f), .size.height = forma_size_fixed(60.0f),
        .background = forma_color_rgb(60, 170, 120)));
    forma_widget_add(inner2, wide2);
    forma_window_set_root(window, root);
    return true;
}

/* Глубина цепи 10 > NK_SDL3_CLIP_MAX_LAYERS=8: слои сверх лимита несёт
 * layer-текстура (D9 — геометрические маски не отбрасываются). Кромки
 * (rim) на всю ширину пересекают дуги всех предков. */
static bool scene_clip_chain_depth(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *parent = root;
    FormaWidget *cur = NULL;
    for (int i = 0; i < 10; i++) {
        cur = forma_box_create(window, forma_box_config(
            .direction = FORMA_DIRECTION_VERTICAL,
            .size.width = i == 0 ? forma_size_fixed(420.0f) : forma_size_fill(),
            .size.height = i == 0 ? forma_size_fixed(320.0f) : forma_size_fill(),
            .background = forma_color_rgb((unsigned char)(48 + i * 10),
                (unsigned char)(52 + i * 10), (unsigned char)(66 + i * 10)),
            .rounding = forma_rounding(6.0f), .clip = forma_bool(true)));
        forma_widget_add(parent, cur);
        if (i > 0) {
            FormaWidget *rim = forma_box_create(window, forma_box_config(
                .size.width = forma_size_fill(), .size.height = forma_size_fixed(6.0f),
                .background = forma_color_rgb((unsigned char)(200 - i * 12), 90, 90)));
            forma_widget_add(cur, rim);
        }
        parent = cur;
    }
    FormaWidget *leaf = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(220, 225, 120)));
    forma_widget_add(cur, leaf);
    forma_window_set_root(window, root);
    return true;
}

/* Контейнер без фона (роль none): рисуются только дети, срезанные дугой. */
static bool scene_clip_bgless_group(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f),
        .rounding = forma_rounding(12.0f), .clip = forma_bool(true)));
    forma_widget_add(root, a);
    forma_widget_set_position(a, forma_pos_px(40.0f), forma_pos_px(40.0f));
    FormaWidget *wide = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(500.0f), .size.height = forma_size_fixed(100.0f),
        .background = forma_color_rgb(170, 120, 60)));
    forma_widget_add(a, wide);
    FormaWidget *corner_row = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(16.0f)));
    forma_widget_add(a, corner_row);
    FormaWidget *cfill = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(corner_row, cfill);
    FormaWidget *csq = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(10.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(60, 170, 220)));
    forma_widget_add(corner_row, csq);
    forma_window_set_root(window, root);
    return true;
}

/* Полупрозрачная база (граница D8) в двух уровнях альфы: opaque ребёнок
 * пересекает дугу поверх полупрозрачного фона. */
static bool clip_translucent_scene(FormaWindow *window, unsigned char alpha, float y) {
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = clip_place(window, root, 40.0f, y, 400.0f, 300.0f, 12.0f,
        forma_bool(true), forma_color_rgba(120, 150, 200, alpha));
    FormaWidget *wide = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(500.0f), .size.height = forma_size_fixed(100.0f),
        .background = forma_color_rgb(230, 235, 240)));
    forma_widget_add(a, wide);
    FormaWidget *corner_row = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(16.0f)));
    forma_widget_add(a, corner_row);
    FormaWidget *cfill = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(corner_row, cfill);
    FormaWidget *csq = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(10.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(60, 170, 220)));
    forma_widget_add(corner_row, csq);
    forma_window_set_root(window, root);
    return true;
}

static bool scene_clip_translucent_base(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    return clip_translucent_scene(window, 150, 40.0f);
}

/* Скроллбар под собственной маской (требование владельца): полоса прокрутки
 * рисуется внутри group_end с CLIP-Id контейнера — не выходит за скруглённый
 * контур; поверх угла рисуется overlay-панель — она вне цепи и не срезается. */
static bool scene_clip_scroll_overlay(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(260.0f),
        .background = forma_color_rgb(60, 70, 90),
        .rounding = forma_rounding(12.0f), .clip = forma_bool(true),
        .scrollable = forma_bool(true),
        .padding = forma_padding(10.0f), .spacing = forma_spacing(6.0f)));
    forma_widget_add(root, a);
    forma_widget_set_position(a, forma_pos_px(40.0f), forma_pos_px(40.0f));
    for (int i = 0; i < 6; i++) {
        FormaWidget *row = forma_box_create(window, forma_box_config(
            .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
            .background = forma_color_rgb((unsigned char)(70 + i * 14),
                (unsigned char)(90 + i * 8), 110)));
        forma_widget_add(a, row);
    }
    clip_place(window, root, 400.0f, 40.0f, 60.0f, 60.0f, 0.0f,
        forma_bool(false), forma_color_rgba(255, 255, 255, 140));
    forma_window_set_root(window, root);
    return true;
}

/* Асимметричный padding (приёмка владельца): маска по внешней геометрии
 * контейнера, внутренняя AABB (content area) сохраняется — ребёнок
 * выходит за content box, но срезается только внешней маской. */
static bool scene_clip_pad_asym(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fixed(420.0f), .size.height = forma_size_fixed(300.0f),
        .background = forma_color_rgb(50, 60, 80),
        .rounding = forma_rounding(12.0f), .clip = forma_bool(true),
        .padding = forma_padding_trbl(10.0f, 6.0f, 40.0f, 24.0f)));
    forma_widget_add(root, a);
    forma_widget_set_position(a, forma_pos_px(40.0f), forma_pos_px(40.0f));
    FormaWidget *content = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(90, 110, 140)));
    forma_widget_add(a, content);
    FormaWidget *wide = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(500.0f), .size.height = forma_size_fixed(100.0f),
        .background = forma_color_rgb(170, 120, 60)));
    forma_widget_add(content, wide);
    FormaWidget *tall = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(400.0f),
        .background = forma_color_rgb(120, 170, 60)));
    forma_widget_add(content, tall);
    forma_window_set_root(window, root);
    return true;
}

/* Скруглённое окно (OS-маска SDL_SetWindowShape) с прямоугольным
 * root-контейнером без clip (приёмка владельца). */
static bool scene_clip_win_rect_root(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *bg = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 44, 56)));
    forma_widget_add(root, bg);
    clip_place(window, root, 0.0f, 0.0f, 30.0f, 30.0f, 0.0f,
        forma_bool(false), forma_color_rgb(220, 80, 80));
    forma_window_set_root(window, root);
    return true;
}

/* Скруглённое окно со скруглённым root-контейнером с clip: границы масок
 * окна и root совпадают (приёмка владельца — одинарная AA-рамка, без
 * артефактов повторного покрытия). */
static bool scene_clip_win_round_root(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(40, 44, 56),
        .rounding = forma_rounding(14.0f), .clip = forma_bool(true)));
    FormaWidget *csq = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(30.0f), .size.height = forma_size_fixed(30.0f),
        .background = forma_color_rgb(220, 80, 80)));
    forma_widget_add(root, csq);
    forma_window_set_root(window, root);
    return true;
}

/* Совпадающие рёбра: дети прижаты к правому и нижнему рёбрам контейнера —
 * AA-рампа обязана остаться одинарной (анализ BMP вне сцены). */
static bool scene_clip_bitexact_edge(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    FormaWidget *a = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(300.0f),
        .background = forma_color_rgb(220, 225, 235),
        .rounding = forma_rounding(10.0f), .clip = forma_bool(true)));
    forma_widget_add(root, a);
    forma_widget_set_position(a, forma_pos_px(40.0f), forma_pos_px(40.0f));
    FormaWidget *right_row = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(a, right_row);
    FormaWidget *filler = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(right_row, filler);
    FormaWidget *rc = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(60.0f), .size.height = forma_size_fill(),
        .background = forma_color_rgb(170, 60, 60)));
    forma_widget_add(right_row, rc);
    FormaWidget *bottom = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f),
        .background = forma_color_rgb(60, 120, 170)));
    forma_widget_add(a, bottom);
    forma_window_set_root(window, root);
    return true;
}

/* Числовая приёмка полосы (§3.3): одиночная маска r=8, непрозрачная база;
 * |кадр − эталон модели| <= 1 уровень проверяет внешняя сверка BMP. */
static bool scene_clip_norm_band(FormaWindow *window, const FormaEnv *env) {
    (void)env;
    FormaWidget *root = clip_float_root(window);
    clip_place(window, root, 40.0f, 40.0f, 400.0f, 300.0f, 8.0f,
        forma_bool(true), forma_color_rgb(200, 210, 230));
    forma_window_set_root(window, root);
    return true;
}

/* Репродукция ShadowsocksWrapper: прозрачное окно r=8, прямоугольная рамка
 * (50,50,50) с padding 1, скруглённый контейнер r=7 (20,20,20) с clip,
 * прямоугольный titlebar (20,20,20) вплотную к верхним дугам, контент без
 * фона ниже — нижние углы остаются эталоном качества. */
static bool scene_clip_ssw(FormaWindow *window, const FormaEnv *env, bool clip_on) {
    (void)env;
    FormaWidget *frame = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(50, 50, 50),
        .padding = forma_padding(1.0f)));
    FormaWidget *inner = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(20, 20, 20),
        .rounding = forma_rounding(7.0f), .clip = forma_bool(clip_on)));
    forma_widget_add(frame, inner);
    FormaWidget *bar = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
        .background = forma_color_rgb(20, 20, 20)));
    forma_widget_add(inner, bar);
    forma_window_set_custom_titlebar(window, bar);
    FormaWidget *label = forma_label_create(window, forma_label_config(
        .text = forma_string("ShadowsocksWrapper"),
        .horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT,
        .text_color = forma_color_rgb(190, 190, 190),
        .padding = forma_padding_xy(10.0f, 0.0f),
        .size.width = forma_size_fill(), .size.height = forma_size_fill()));
    forma_widget_add(bar, label);
    FormaWidget *btn_box = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_HORIZONTAL,
        .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fill()));
    forma_widget_add(bar, btn_box);
    for (int i = 0; i < 3; i++) {
        FormaWidget *b = forma_button_create(window, forma_button_config(
            .text = forma_string(i == 2 ? "\xEE\xAA\xB8" : (i == 1 ? "\xEE\xAA\xB9" : "\xEE\xAA\xBA")),
            .text_color = forma_color_rgb(190, 190, 190),
            .background = forma_color_rgba(0, 0, 0, 0),
            .hover_background = i == 2 ? forma_color_rgb(115, 44, 44)
                                       : forma_color_rgb(50, 50, 50),
            .size.width = forma_size_fill(), .size.height = forma_size_fill()));
        forma_widget_add(btn_box, b);
    }
    FormaWidget *content = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(10.0f), .spacing = forma_spacing(10.0f),
        .direction = FORMA_DIRECTION_HORIZONTAL));
    forma_widget_add(inner, content);
    FormaWidget *p1 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(30, 30, 30)));
    forma_widget_add(content, p1);
    FormaWidget *p2 = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(30, 30, 30)));
    forma_widget_add(content, p2);
    forma_window_set_root(window, frame);
    return true;
}

/* Минимальный репро владельца: непрозрачное окно 500x500 (220,220,220),
 * паддинг-обёртка 100, красный контейнер 300x300 r=100 с clip, прямоугольный
 * синий потомок fill/fill - дуги контейнера против непрозрачного потомка. */
static bool scene_clip_halo(FormaWindow *window, const FormaEnv *env, bool clip_on) {
    (void)env;
    FormaWidget *pad = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(100.0f)));
    FormaWidget *red = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fixed(300.0f),
        .size.height = forma_size_fixed(300.0f),
        .background = forma_color_rgb(255, 0, 0),
        .rounding = forma_rounding(100.0f), .clip = forma_bool(clip_on)));
    forma_widget_add(pad, red);
    FormaWidget *blue = forma_box_create(window, forma_box_config(
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .background = forma_color_rgb(0, 100, 255)));
    forma_widget_add(red, blue);
    forma_window_set_root(window, pad);
    return true;
}

bool vqlab_scene_forma(const char *scene, const VqlabArgs *args) {
    FormaEnv env = {args->out, args->font_dir, args->image_path, args->frames};

    FormaColor root_bg = forma_color_rgb(28, 30, 38);

    /* Сцены скруглённых окон: transparent + rounding (маска окна на уровне
     * SDL_SetWindowShape); для остальных сцен создание не меняется.
     * clip_ssw_* повторяет окно ShadowsocksWrapper: 800x500, r=8. */
    bool rounded_window = strcmp(scene, "clip_win_rect_root") == 0 ||
                          strcmp(scene, "clip_win_round_root") == 0 ||
                          strcmp(scene, "clip_ssw_on") == 0 ||
                          strcmp(scene, "clip_ssw_off") == 0;
    bool ssw_window = strcmp(scene, "clip_ssw_on") == 0 ||
                      strcmp(scene, "clip_ssw_off") == 0;
    bool halo_window = strcmp(scene, "clip_halo_on") == 0 ||
                       strcmp(scene, "clip_halo_off") == 0;
    FormaWindow *window = forma_window_create(forma_window_config(
        .title = forma_string("vqlab-forma"),
        .width = ssw_window ? 800 : (halo_window ? 500 : 980),
        .height = ssw_window ? 500 : (halo_window ? 500 : 760),
        .resizable = forma_bool(true),
        .root_color = ssw_window ? forma_color_rgb(20, 20, 20)
                     : (halo_window ? forma_color_rgb(220, 220, 220) : root_bg),
        .transparent = forma_bool(rounded_window),
        .rounding = rounded_window ? (ssw_window ? forma_rounding(8.0f)
                                                 : forma_rounding(14.0f))
                                   : forma_rounding(0.0f)));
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
    else if (strcmp(scene, "clip_titlebar") == 0) ok = scene_clip_titlebar(window, &env);
    else if (strcmp(scene, "clip_rect_on") == 0) ok = scene_clip_rect_on(window, &env);
    else if (strcmp(scene, "clip_rect_off") == 0) ok = scene_clip_rect_off(window, &env);
    else if (strcmp(scene, "clip_nested_radii") == 0) ok = scene_clip_nested_radii(window, &env);
    else if (strcmp(scene, "clip_chain_depth") == 0) ok = scene_clip_chain_depth(window, &env);
    else if (strcmp(scene, "clip_bgless_group") == 0) ok = scene_clip_bgless_group(window, &env);
    else if (strcmp(scene, "clip_translucent_base") == 0) ok = scene_clip_translucent_base(window, &env);
    else if (strcmp(scene, "clip_scroll_overlay") == 0) ok = scene_clip_scroll_overlay(window, &env);
    else if (strcmp(scene, "clip_pad_asym") == 0) ok = scene_clip_pad_asym(window, &env);
    else if (strcmp(scene, "clip_win_rect_root") == 0) ok = scene_clip_win_rect_root(window, &env);
    else if (strcmp(scene, "clip_win_round_root") == 0) ok = scene_clip_win_round_root(window, &env);
    else if (strcmp(scene, "clip_bitexact_edge") == 0) ok = scene_clip_bitexact_edge(window, &env);
    else if (strcmp(scene, "clip_norm_band") == 0) ok = scene_clip_norm_band(window, &env);
    else if (strcmp(scene, "clip_ssw_on") == 0) ok = scene_clip_ssw(window, &env, true);
    else if (strcmp(scene, "clip_ssw_off") == 0) ok = scene_clip_ssw(window, &env, false);
    else if (strcmp(scene, "clip_halo_on") == 0) ok = scene_clip_halo(window, &env, true);
    else if (strcmp(scene, "clip_halo_off") == 0) ok = scene_clip_halo(window, &env, false);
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
                SDL_free(wins);
                if (sdl) SDL_RaiseWindow(sdl);
                for (int i = 0; i < 3; i++) forma_window_render(window);
                if (sdl) SDL_WarpMouseInWindow(sdl, bounds.x + bounds.width / 2.0f,
                                               bounds.y + bounds.height / 2.0f);
            }
        }
    } else {
        vqlab_park_cursor();
    }

    for (int i = 0; i < 4; i++) forma_window_render(window);
    {
        /* Lab probe: atlas dims after scene fonts are baked (stdout). */
        int aw = 0, ah = 0;
        if (forma_platform_font_atlas_size(window->platform, &aw, &ah))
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
