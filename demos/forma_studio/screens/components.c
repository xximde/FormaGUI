/* FORMA STUDIO — экран Components: интерактивная лаборатория виджетов. */
#include "../app.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct {
	FormaWidget *root;

	/* buttons */
	FormaWidget *btn_card, *btns[5], *btn_echo;
	int click_count;
	char btn_buf[32];

	/* inputs */
	FormaWidget *in_card, *in_text, *in_echo, *in_int, *in_dec, *in_ro, *in_multi;
	char echo_buf[96];

	/* toggles */
	FormaWidget *tg_card, *cb1, *sw1, *sw2, *cb2, *tg_echo;
	char toggle_buf[64];

	/* selector */
	FormaWidget *sel_card, *spinner, *sel_echo;

	/* sliders */
	FormaWidget *sl_card, *slider, *slider_echo, *progress1, *progress2;
	char slider_buf[24];

	/* separators */
	FormaWidget *sep_card, *seps[3], *sep_v1, *sep_v2;

	/* image */
	FormaWidget *img_card, *image;

	/* overflow */
	FormaWidget *ov_card, *ov_labels[3];

	/* layout lab */
	FormaWidget *lay_card, *lay_a, *lay_b, *lay_c, *lay_w1, *lay_w2, *lay_pct;
	FormaWidget *float_stage, *float_dots[3];
	bool heavy_weight;

	/* events */
	FormaWidget *ev_card, *hover_pad, *hover_echo, *click_pad;
	FormaWidget *click_echo, *dbl_echo, *drag_stage, *drag_dot, *drag_echo;
	char hover_buf[40], click_buf[40], dbl_buf[40], drag_buf[64];
	float drag_x, drag_y;
	int dbl_count;

	/* effects */
	FormaWidget *fx_card, *fx_panel, *fx_inner, *fx_toggle, *fx_radius, *fx_echo;
	bool fx_on;
	float fx_radius_value;
	char fx_buf[48];

	/* focus */
	FormaWidget *fc_card, *fc_a, *fc_b, *fc_echo;
	char fc_buf[48];
} s;

static const char *const SEL_ITEMS[] = {
	"Obsidian profile", "Arctic profile", "Ember profile", "Emerald profile", "Porcelain profile"
};

/* ────────── реестр подписей: перекраска при смене темы ────────── */

enum { LBL_BRIGHT, LBL_DIM, LBL_FAINT, LBL_ON_ACCENT };
static struct { FormaWidget *w; uint8_t role; } s_labels[96];
static int s_label_count;

static FormaWidget *track_label(FormaWidget *w, int role)
{
	if (w && s_label_count < (int)(sizeof s_labels / sizeof s_labels[0])) {
		s_labels[s_label_count].w = w;
		s_labels[s_label_count].role = (uint8_t)role;
		s_label_count++;
	}
	return w;
}

static FormaWidget *c_caption(FormaWidget *parent, const char *text)
{
	return track_label(fs_caption(parent, text), LBL_FAINT);
}

static FormaWidget *c_dim(FormaWidget *parent, const char *text)
{
	return track_label(fs_label(parent, text, fs_theme()->text_dim), LBL_DIM);
}

/* ────────────────────────── колбэки ────────────────────────── */

static void btn_click(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	s.click_count++;
	snprintf(s.btn_buf, sizeof s.btn_buf, "button clicks: %d", s.click_count);
	forma_label_set(s.btn_echo, forma_label_config(.text = forma_string(s.btn_buf)));
	fs_shell_set_status("component button clicked (%d)", s.click_count);
}

static void in_text_changed(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	FormaInputConfig cfg;
	if (!forma_input_get(s.in_text, &cfg)) return;
	snprintf(s.echo_buf, sizeof s.echo_buf, "live: %s", cfg.text.value ? cfg.text.value : "");
	forma_label_set(s.in_echo, forma_label_config(.text = forma_string(s.echo_buf)));
}

static void in_submit(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	FormaInputConfig cfg;
	if (!forma_input_get(s.in_text, &cfg)) return;
	fs_activity_push(&g_app.act, ACT_INFO, "components", "input submitted: '%s'",
		cfg.text.value && cfg.text.value[0] ? cfg.text.value : "(empty)");
	fs_shell_update_badge();
	fs_shell_set_status("input submitted");
}

static void toggle_changed(FormaWidget *w, bool checked, void *ud)
{
	(void)ud;
	/* простое эхо по источнику события */
	if (w == s.cb1 || w == s.cb2)
		snprintf(s.toggle_buf, sizeof s.toggle_buf, "checkbox -> %s", checked ? "ON" : "OFF");
	else
		snprintf(s.toggle_buf, sizeof s.toggle_buf, "switch -> %s", checked ? "ON" : "OFF");
	forma_label_set(s.tg_echo, forma_label_config(.text = forma_string(s.toggle_buf)));
}

static void sel_changed(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)value; (void)ud;
	char buf[64];
	snprintf(buf, sizeof buf, "selected: %s (index %d)", SEL_ITEMS[index], (int)index);
	forma_label_set(s.sel_echo, forma_label_config(.text = forma_string(buf)));
	fs_shell_set_status("spinner: %s", SEL_ITEMS[index]);
}

static void slider_changed(FormaWidget *w, float value, void *ud)
{
	(void)w; (void)ud;
	snprintf(s.slider_buf, sizeof s.slider_buf, "%.0f / 100", value);
	forma_label_set(s.slider_echo, forma_label_config(.text = forma_string(s.slider_buf)));
	forma_progress_set(s.progress1, forma_progress_config(.value = forma_float(value)));
}

/* ────────── события уровня виджетов (hover / click / drag) ────────── */

static void hover_enter(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	snprintf(s.hover_buf, sizeof s.hover_buf, "hover: ENTER");
	forma_label_set(s.hover_echo, forma_label_config(.text = forma_string(s.hover_buf)));
	forma_box_set(s.hover_pad, forma_box_config(.background = fs_alpha(fs_theme()->accent, 40)));
}

static void hover_leave(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	snprintf(s.hover_buf, sizeof s.hover_buf, "hover: leave");
	forma_label_set(s.hover_echo, forma_label_config(.text = forma_string(s.hover_buf)));
	forma_box_set(s.hover_pad, forma_box_config(.background = fs_theme()->card_alt));
}

static void pad_down(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	snprintf(s.click_buf, sizeof s.click_buf, "press at %.0f, %.0f",
		ev->as.mouse_button.x, ev->as.mouse_button.y);
	forma_label_set(s.click_echo, forma_label_config(.text = forma_string(s.click_buf)));
}

static void pad_up(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	snprintf(s.click_buf, sizeof s.click_buf, "release at %.0f, %.0f",
		ev->as.mouse_button.x, ev->as.mouse_button.y);
	forma_label_set(s.click_echo, forma_label_config(.text = forma_string(s.click_buf)));
}

static void pad_dbl(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	s.dbl_count++;
	snprintf(s.dbl_buf, sizeof s.dbl_buf, "double clicks: %d", s.dbl_count);
	forma_label_set(s.dbl_echo, forma_label_config(.text = forma_string(s.dbl_buf)));
}

static void drag_update_echo(const char *phase)
{
	snprintf(s.drag_buf, sizeof s.drag_buf, "%s: dx %.0f dy %.0f", phase, s.drag_x, s.drag_y);
	forma_label_set(s.drag_echo, forma_label_config(.text = forma_string(s.drag_buf)));
}

static void drag_start(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	drag_update_echo("drag start");
	forma_box_set(s.drag_dot, forma_box_config(.background = fs_theme()->accent_dim));
}

static void drag_move(FormaEvent *ev, void *ud)
{
	(void)ud;
	FormaRect stage;
	if (!forma_widget_get_bounds(s.drag_stage, &stage)) return;
	s.drag_x += ev->as.drag.last_dx;
	s.drag_y += ev->as.drag.last_dy;
	if (s.drag_x < 0) s.drag_x = 0;
	if (s.drag_y < 0) s.drag_y = 0;
	if (s.drag_x > stage.width - 16.0f) s.drag_x = stage.width - 16.0f;
	if (s.drag_y > stage.height - 16.0f) s.drag_y = stage.height - 16.0f;
	forma_widget_set_position(s.drag_dot, forma_pos_px(s.drag_x), forma_pos_px(s.drag_y));
	drag_update_echo("drag");
}

static void drag_end(FormaEvent *ev, void *ud)
{
	(void)ev; (void)ud;
	drag_update_echo("drag end");
	forma_box_set(s.drag_dot, forma_box_config(.background = fs_theme()->accent));
}

/* ────────── effects / focus ────────── */

static void fx_toggle_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	s.fx_on = !s.fx_on;
	fs_components_apply_theme();
	snprintf(s.fx_buf, sizeof s.fx_buf, "gauss backdrop: %s", s.fx_on ? "on" : "off");
	forma_label_set(s.fx_echo, forma_label_config(.text = forma_string(s.fx_buf)));
}

static void fx_radius_cb(FormaWidget *w, float value, void *ud)
{
	(void)w; (void)ud;
	s.fx_radius_value = value;
	if (s.fx_on) fs_components_apply_theme();
	snprintf(s.fx_buf, sizeof s.fx_buf, "gauss backdrop r=%.0f", value);
	forma_label_set(s.fx_echo, forma_label_config(.text = forma_string(s.fx_buf)));
}

static void focus_a_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (forma_widget_set_focus(s.fc_a)) {
		snprintf(s.fc_buf, sizeof s.fc_buf, "focus -> input A");
		forma_label_set(s.fc_echo, forma_label_config(.text = forma_string(s.fc_buf)));
	}
}

static void focus_b_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (forma_widget_set_focus(s.fc_b)) {
		snprintf(s.fc_buf, sizeof s.fc_buf, "focus -> input B");
		forma_label_set(s.fc_echo, forma_label_config(.text = forma_string(s.fc_buf)));
	}
}

static void weights_toggle_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	s.heavy_weight = !s.heavy_weight;
	forma_widget_set_weight(s.lay_w1, s.heavy_weight ? 3.0f : 1.0f);
	fs_shell_set_status("FILL weights: %s", s.heavy_weight ? "3 : 1" : "1 : 1");
}

/* ────────────────────────── построение ────────────────────────── */

static FormaWidget *section(FormaWidget *parent, const char *title)
{
	FormaWidget *card = fs_card(parent, 14.0f, fs_corner() + 2.0f);
	track_label(fs_label(card, title, fs_theme()->text_dim), LBL_DIM);
	return card;
}

static FormaWidget *stage_box(FormaWidget *parent, FormaColor color, const char *text)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.height = forma_size_fixed(30.0f),
		.background = color, .rounding = forma_rounding(6.0f),
		.justify = FORMA_JUSTIFY_CENTER));
	forma_widget_add(parent, b);
	if (b && text) {
		FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string(text), .text_color = fs_theme()->on_accent));
		forma_widget_add(b, l);
		track_label(l, LBL_ON_ACCENT);
	}
	return b;
}

FormaWidget *fs_components_build(FormaWidget *host)
{
	memset(&s, 0, sizeof s);
	memset(s_labels, 0, sizeof s_labels);
	s_label_count = 0;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	s.root = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(16.0f), .spacing = forma_spacing(12.0f),
		.scrollable = forma_bool(true)));
	if (!s.root || !forma_widget_add(host, s.root)) return NULL;

	FormaWidget *head = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	track_label(fs_heading(head, "Components"), LBL_BRIGHT);
	c_caption(head, "every widget type, organized by purpose");

	/* ---- кнопки ---- */
	s.btn_card = section(s.root, "BUTTONS - variants and states");
	FormaWidget *brow = fs_box(s.btn_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.btns[0] = fs_button(brow, "Normal", btn_click, NULL);
	s.btns[1] = fs_button_accent(brow, "Accent", btn_click, NULL);
	s.btns[2] = fs_button_danger(brow, "Danger", btn_click, NULL);
	s.btns[3] = forma_button_create(g_app.win, forma_button_config(
		.text = forma_string("Ghost"), .on_click = btn_click,
		.background = forma_color_rgba(0, 0, 0, 0), .border.color = t->border,
		.border.width = forma_metric(1.0f),
		.hover_background = fs_alpha(t->text, 12),
		.text_color = t->text_dim, .hover_text_color = t->text,
		.size.height = forma_size_fixed(30.0f), .padding = forma_padding_xy(14.0f, 0.0f),
		.rounding = forma_rounding(r)));
	forma_widget_add(brow, s.btns[3]);
	s.btns[4] = forma_button_create(g_app.win, forma_button_config(
		.text = forma_string("Disabled"), .disabled = forma_bool(true),
		.background = t->inset, .text_color = t->text_faint,
		.size.height = forma_size_fixed(30.0f), .padding = forma_padding_xy(14.0f, 0.0f),
		.rounding = forma_rounding(r)));
	forma_widget_add(brow, s.btns[4]);
	s.btn_echo = c_caption(s.btn_card, "button clicks: 0");

	/* ---- поля ввода ---- */
	s.in_card = section(s.root, "INPUTS - filters, modes, live echo");
	FormaWidget *irow1 = fs_box(s.in_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.in_text = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("type here, Enter submits"),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .selection_color = t->selection,
		.rounding = forma_rounding(r), .size.width = forma_size_fill(),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f),
		.on_change = in_text_changed, .on_submit = in_submit));
	forma_widget_add(irow1, s.in_text);
	s.in_echo = c_caption(irow1, "live:");
	FormaWidget *irow2 = fs_box(s.in_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.in_int = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("integer"), .filter = FORMA_INPUT_FILTER_INTEGER,
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .rounding = forma_rounding(r),
		.size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f)));
	forma_widget_add(irow2, s.in_int);
	s.in_dec = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("decimal"), .filter = FORMA_INPUT_FILTER_DECIMAL,
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .rounding = forma_rounding(r),
		.size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f)));
	forma_widget_add(irow2, s.in_dec);
	s.in_ro = forma_input_create(g_app.win, forma_input_config(
		.text = forma_string("read-only field"), .read_only = forma_bool(true),
		.background = t->inset, .text_color = t->text_dim,
		.border.color = t->border_soft, .cursor_color = t->text_faint,
		.rounding = forma_rounding(r), .size.width = forma_size_fill(),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f)));
	forma_widget_add(irow2, s.in_ro);
	s.in_multi = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("multiline input: Enter adds a line, Tab inserts a tab"),
		.multiline = forma_bool(true),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .rounding = forma_rounding(r),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
		.padding = forma_padding_xy(10.0f, 8.0f)));
	forma_widget_add(s.in_card, s.in_multi);
	fs_register_key_blocker(s.in_text);
	fs_register_key_blocker(s.in_int);
	fs_register_key_blocker(s.in_dec);
	fs_register_key_blocker(s.in_multi);
	fs_register_key_blocker(s.in_ro);

	/* ---- переключатели ---- */
	s.tg_card = section(s.root, "TOGGLES - checkbox and switch");
	FormaWidget *trow = fs_box(s.tg_card, FORMA_DIRECTION_HORIZONTAL, 16.0f);
	s.cb1 = forma_checkbox_create(g_app.win, forma_checkbox_config(
		.checked = forma_bool(true), .on_change = toggle_changed,
		.background = t->input_bg, .checked_background = t->accent,
		.mark_color = t->on_accent, .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fixed(18.0f), .size.height = forma_size_fixed(18.0f)));
	forma_widget_add(trow, s.cb1);
	c_dim(trow, "checkbox");
	s.sw1 = forma_switch_create(g_app.win, forma_switch_config(
		.checked = forma_bool(true), .on_change = toggle_changed,
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .rounding = forma_rounding(10.0f),
		.size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f)));
	forma_widget_add(trow, s.sw1);
	c_dim(trow, "switch");
	s.cb2 = forma_checkbox_create(g_app.win, forma_checkbox_config(
		.disabled = forma_bool(true), .checked = forma_bool(true),
		.background = t->input_bg, .checked_background = t->border_soft,
		.mark_color = t->text_faint, .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fixed(18.0f), .size.height = forma_size_fixed(18.0f)));
	forma_widget_add(trow, s.cb2);
	c_caption(trow, "disabled");
	s.tg_echo = c_caption(trow, "checkbox -> ON");

	/* ---- селектор ---- */
	s.sel_card = section(s.root, "SELECTOR - spinner with popup");
	FormaWidget *selrow = fs_box(s.sel_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.spinner = forma_spinner_create(g_app.win, forma_spinner_config(
		.values = forma_spinner_values(SEL_ITEMS, 5),
		.selected = forma_spinner_selection(0),
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright,
		.item_height = forma_metric(26.0f), .max_visible_items = forma_count(5),
		.rounding = forma_rounding(r), .size.width = forma_size_fixed(210.0f),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f),
		.on_select = sel_changed));
	forma_widget_add(selrow, s.spinner);
	s.sel_echo = c_caption(selrow, "selected: Obsidian profile (index 0)");

	/* ---- слайдеры и прогресс ---- */
	s.sl_card = section(s.root, "SLIDERS AND PROGRESS");
	FormaWidget *slrow = fs_box(s.sl_card, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	s.slider = forma_slider_create(g_app.win, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(65.0f),
		.step = forma_float(1.0f),
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright, .thumb_rounding = forma_rounding(8.0f),
		.thumb_width = forma_metric(16.0f), .thumb_height = forma_metric(16.0f),
		.track_height = forma_metric(6.0f), .rounding = forma_rounding(3.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(24.0f),
		.on_change = slider_changed));
	forma_widget_add(slrow, s.slider);
	s.slider_echo = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("65 / 100"), .text_color = t->text_dim,
		.size.width = forma_size_fixed(70.0f),
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_RIGHT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	track_label(s.slider_echo, LBL_DIM);
	forma_widget_set_font(s.slider_echo, g_app.font_mono);
	forma_widget_add(slrow, s.slider_echo);
	s.progress1 = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(65.0f),
		.background = t->inset, .fill_color = t->accent,
		.track_height = forma_metric(8.0f), .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f)));
	forma_widget_add(s.sl_card, s.progress1);
	s.progress2 = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(30.0f),
		.background = t->inset, .fill_color = t->warn,
		.track_height = forma_metric(8.0f), .rounding = forma_rounding(4.0f),
		.size.width = forma_size_percent(0.5f), .size.height = forma_size_fixed(8.0f)));
	forma_widget_add(s.sl_card, s.progress2);

	/* ---- разделители ---- */
	s.sep_card = section(s.root, "SEPARATORS - solid, dashed, dotted");
	fs_fixed_spacer(s.sep_card, false, 2.0f);
	s.seps[0] = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f),
		.style = FORMA_SEPARATOR_STYLE_SOLID, .color = t->border));
	forma_widget_add(s.sep_card, s.seps[0]);
	s.seps[1] = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f),
		.style = FORMA_SEPARATOR_STYLE_DASHED, .color = t->border,
		.dash_length = forma_metric(6.0f), .gap_length = forma_metric(4.0f)));
	forma_widget_add(s.sep_card, s.seps[1]);
	s.seps[2] = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f),
		.style = FORMA_SEPARATOR_STYLE_DOTTED, .color = t->border,
		.dash_length = forma_metric(1.0f), .gap_length = forma_metric(3.0f)));
	forma_widget_add(s.sep_card, s.seps[2]);
	FormaWidget *vrow = fs_box(s.sep_card, FORMA_DIRECTION_HORIZONTAL, 20.0f);
	s.sep_v1 = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fixed(1.0f), .size.height = forma_size_fixed(24.0f),
		.orientation = FORMA_SEPARATOR_VERTICAL, .color = t->border));
	forma_widget_add(vrow, s.sep_v1);
	c_caption(vrow, "vertical");
	s.sep_v2 = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fixed(1.0f), .size.height = forma_size_fixed(24.0f),
		.orientation = FORMA_SEPARATOR_VERTICAL,
		.style = FORMA_SEPARATOR_STYLE_DASHED, .color = t->border,
		.dash_length = forma_metric(4.0f), .gap_length = forma_metric(3.0f)));
	forma_widget_add(vrow, s.sep_v2);
	c_caption(vrow, "dashed");

	/* ---- изображение ---- */
	s.img_card = section(s.root, "IMAGE - fit modes");
	char hero_path[1024];
	s.image = forma_image_create(g_app.win, forma_image_config(
		.source = forma_image_load(g_app.win, fs_asset_path("forma_studio/assets/hero_nebula.png", hero_path, sizeof hero_path)),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
		.fit = FORMA_IMAGE_FIT_COVER));
	if (s.image) forma_widget_add(s.img_card, s.image);
	c_caption(s.img_card, "FormaImage FIT_COVER over the card surface");

	/* ---- переполнение текста ---- */
	s.ov_card = section(s.root, "TEXT OVERFLOW - clip, ellipsis, wrap");
	const char *long_text = "The quick brown fox keeps typing far beyond the visible width of this label";
	const char *ov_names[3] = { "CLIP", "ELLIPSIS", "WRAP" };
	for (int i = 0; i < 3; i++) {
		FormaWidget *row = fs_box(s.ov_card, FORMA_DIRECTION_HORIZONTAL, 10.0f);
		c_caption(row, ov_names[i]);
		s.ov_labels[i] = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string(long_text),
			.text_color = t->text_dim,
			.size.width = forma_size_fixed(260.0f),
			.overflow = i == 0 ? FORMA_TEXT_OVERFLOW_CLIP
				: i == 1 ? FORMA_TEXT_OVERFLOW_ELLIPSIS
				: FORMA_TEXT_OVERFLOW_WRAP));
		track_label(s.ov_labels[i], LBL_DIM);
		forma_widget_add(row, s.ov_labels[i]);
	}

	/* ---- layout lab ---- */
	s.lay_card = section(s.root, "LAYOUT - auto / fixed / fill, weights, percent, float");
	FormaWidget *lrow = fs_box(s.lay_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.lay_a = stage_box(lrow, t->card_alt, "AUTO");
	s.lay_b = stage_box(lrow, t->accent_deep, "FIXED");
	forma_widget_set_dimensions(s.lay_b, (FormaDimensions){
		.width = forma_size_fixed(110.0f), .height = forma_size_fixed(30.0f)});
	s.lay_c = stage_box(lrow, t->accent, "FILL");
	forma_widget_set_dimensions(s.lay_c, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
	FormaWidget *wrow = fs_box(s.lay_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.lay_w1 = stage_box(wrow, t->card_alt, "weight 1");
	forma_widget_set_dimensions(s.lay_w1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
	forma_widget_set_weight(s.lay_w1, 1.0f);
	s.lay_w2 = stage_box(wrow, t->accent_deep, "weight 1");
	forma_widget_set_dimensions(s.lay_w2, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
	forma_widget_set_weight(s.lay_w2, 1.0f);
	fs_button(wrow, "3:1", weights_toggle_cb, NULL);
	FormaWidget *prow = fs_box(s.lay_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.lay_pct = stage_box(prow, t->ok, "width 50%");
	forma_widget_set_dimensions(s.lay_pct, (FormaDimensions){
		.width = forma_size_percent(0.5f), .height = forma_size_fixed(30.0f)});
	c_caption(prow, "percent of the parent width");

	s.float_stage = forma_float_create(g_app.win, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(86.0f),
		.background = t->inset, .rounding = forma_rounding(r)));
	forma_widget_add(s.lay_card, s.float_stage);
	for (int i = 0; i < 3; i++) {
		s.float_dots[i] = forma_box_create(g_app.win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fixed(14.0f), .size.height = forma_size_fixed(14.0f),
			.background = i == 0 ? t->accent : i == 1 ? t->warn : t->info,
			.rounding = forma_rounding(7.0f)));
		forma_widget_add(s.float_stage, s.float_dots[i]);
	}
	/* percent-точка: 25% ширины, центр по вертикали */
	forma_widget_set_position(s.float_dots[0], forma_pos_percent(0.25f), forma_pos_center(0.5f));
	forma_widget_set_position(s.float_dots[1], forma_pos_center(0.6f), forma_pos_center(0.5f));
	forma_widget_set_pivot(s.float_dots[2], 1.0f, 0.5f);
	forma_widget_set_position(s.float_dots[2], forma_pos_end(12.0f), forma_pos_center(0.5f));
	FormaWidget *lcap = fs_box(s.lay_card, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	c_caption(lcap, "FloatLayout: percent 25% / center 60% / end-anchored");

	/* ---- события ---- */
	s.ev_card = section(s.root, "EVENTS - hover, press, double click, drag");
	s.hover_pad = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
		.background = t->card_alt, .rounding = forma_rounding(r),
		.justify = FORMA_JUSTIFY_CENTER));
	forma_widget_add(s.ev_card, s.hover_pad);
	s.hover_echo = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("hover: move the cursor here"), .text_color = t->text_dim));
	forma_widget_add(s.hover_pad, s.hover_echo);
	track_label(s.hover_echo, LBL_DIM);
	forma_widget_on(s.hover_pad, FORMA_EVENT_MOUSE_ENTER, hover_enter, NULL);
	forma_widget_on(s.hover_pad, FORMA_EVENT_MOUSE_LEAVE, hover_leave, NULL);

	FormaWidget *crow = fs_box(s.ev_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.click_pad = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.background = t->card_alt, .rounding = forma_rounding(r),
		.justify = FORMA_JUSTIFY_CENTER));
	forma_widget_add(crow, s.click_pad);
	s.click_echo = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("click me"), .text_color = t->text_dim));
	forma_widget_add(s.click_pad, s.click_echo);
	track_label(s.click_echo, LBL_DIM);
	s.dbl_echo = c_caption(crow, "double clicks: 0");
	forma_widget_on(s.click_pad, FORMA_EVENT_MOUSE_DOWN, pad_down, NULL);
	forma_widget_on(s.click_pad, FORMA_EVENT_MOUSE_UP, pad_up, NULL);
	forma_widget_on(s.click_pad, FORMA_EVENT_MOUSE_DOUBLE_CLICK, pad_dbl, NULL);

	s.drag_stage = forma_float_create(g_app.win, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(72.0f),
		.background = t->inset, .rounding = forma_rounding(r)));
	forma_widget_add(s.ev_card, s.drag_stage);
	s.drag_dot = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(16.0f), .size.height = forma_size_fixed(16.0f),
		.background = t->accent, .rounding = forma_rounding(8.0f)));
	forma_widget_add(s.drag_stage, s.drag_dot);
	s.drag_x = 24.0f;
	s.drag_y = 28.0f;
	forma_widget_set_position(s.drag_dot, forma_pos_px(s.drag_x), forma_pos_px(s.drag_y));
	s.drag_echo = c_caption(s.ev_card, "drag: drag the dot with the left button");
	forma_widget_on(s.drag_dot, FORMA_EVENT_DRAG_START, drag_start, NULL);
	forma_widget_on(s.drag_dot, FORMA_EVENT_DRAG_MOVE, drag_move, NULL);
	forma_widget_on(s.drag_dot, FORMA_EVENT_DRAG_END, drag_end, NULL);

	/* ---- эффекты ---- */
	s.fx_card = section(s.root, "EFFECTS - gaussian backdrop");
	FormaWidget *fxrow = fs_box(s.fx_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.fx_panel = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
		.background = fs_alpha(t->accent, 70), .rounding = forma_rounding(r + 4.0f),
		.justify = FORMA_JUSTIFY_CENTER,
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(16.0f)))));
	forma_widget_add(fxrow, s.fx_panel);
	s.fx_inner = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(44.0f),
		.background = fs_theme()->card, .rounding = forma_rounding(r),
		.justify = FORMA_JUSTIFY_CENTER));
	forma_widget_add(s.fx_panel, s.fx_inner);
	forma_widget_set_position(s.fx_inner, forma_pos_center(0.5f), forma_pos_center(0.5f));
	FormaWidget *fxl = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("backdrop blur"), .text_color = t->text_dim,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER));
	track_label(fxl, LBL_DIM);
	forma_widget_add(s.fx_inner, fxl);
	s.fx_on = true;
	s.fx_radius_value = 16.0f;
	FormaWidget *fxctl = fs_box(s.fx_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.fx_toggle = fs_button(fxctl, "Toggle effect", fx_toggle_cb, NULL);
	s.fx_radius = forma_slider_create(g_app.win, forma_slider_config(
		.min = forma_float(4.0f), .max = forma_float(48.0f), .value = forma_float(16.0f),
		.step = forma_float(2.0f),
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright, .thumb_rounding = forma_rounding(7.0f),
		.thumb_width = forma_metric(14.0f), .thumb_height = forma_metric(14.0f),
		.track_height = forma_metric(6.0f), .rounding = forma_rounding(3.0f),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(24.0f),
		.on_change = fx_radius_cb));
	forma_widget_add(fxctl, s.fx_radius);
	s.fx_echo = c_caption(fxctl, "gauss backdrop r=16");

	/* ---- фокус ---- */
	s.fc_card = section(s.root, "FOCUS - keyboard traversal and programmatic focus");
	FormaWidget *fcrow = fs_box(s.fc_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.fc_a = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("input A (Tab to reach B)"),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .rounding = forma_rounding(r),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f)));
	forma_widget_add(fcrow, s.fc_a);
	s.fc_b = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("input B"),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .rounding = forma_rounding(r),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f)));
	forma_widget_add(fcrow, s.fc_b);
	fs_register_key_blocker(s.fc_a);
	fs_register_key_blocker(s.fc_b);
	FormaWidget *fcrow2 = fs_box(s.fc_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	fs_button(fcrow2, "Focus A", focus_a_cb, NULL);
	fs_button(fcrow2, "Focus B", focus_b_cb, NULL);
	s.fc_echo = c_caption(fcrow2, "Tab walks A -> B -> ...");

	return s.root;
}

/* ────────────────────────── тема ────────────────────────── */

void fs_components_apply_theme(void)
{
	if (!s.root) return;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_box_set(s.root, forma_box_config(.padding = forma_padding(16.0f)));

	for (int i = 0; i < s_label_count; i++) {
		FormaColor c = s_labels[i].role == LBL_BRIGHT ? t->text_bright
			: s_labels[i].role == LBL_DIM ? t->text_dim
			: s_labels[i].role == LBL_ON_ACCENT ? t->on_accent
			: t->text_faint;
		forma_label_set(s_labels[i].w, forma_label_config(.text_color = c));
	}

	FormaWidget *cards[] = { s.btn_card, s.in_card, s.tg_card, s.sel_card, s.sl_card,
		s.sep_card, s.img_card, s.ov_card, s.lay_card, s.ev_card, s.fx_card, s.fc_card };
	for (size_t i = 0; i < sizeof cards / sizeof cards[0]; i++)
		forma_box_set(cards[i], forma_box_config(
			.background = t->card, .rounding = forma_rounding(r + 2.0f)));

	/* кнопки: пять исходных вариантов */
	forma_button_set(s.btns[0], forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.btns[1], forma_button_config(
		.background = t->accent, .hover_background = t->accent_dim,
		.active_background = t->accent_deep, .text_color = t->on_accent));
	forma_button_set(s.btns[2], forma_button_config(
		.background = fs_alpha(t->err, 36), .hover_background = fs_alpha(t->err, 64),
		.active_background = t->err, .text_color = t->err,
		.hover_text_color = t->err, .active_text_color = t->on_accent));
	forma_button_set(s.btns[3], forma_button_config(
		.background = forma_color_rgba(0, 0, 0, 0), .border.color = t->border,
		.border.width = forma_metric(1.0f),
		.hover_background = fs_alpha(t->text, 12),
		.text_color = t->text_dim, .hover_text_color = t->text));
	forma_button_set(s.btns[4], forma_button_config(
		.background = t->inset, .text_color = t->text_faint));

	/* поля ввода: обычные и read-only */
	FormaWidget *inputs[] = { s.in_text, s.in_int, s.in_dec, s.in_ro, s.in_multi, s.fc_a, s.fc_b };
	for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
		bool ro = inputs[i] == s.in_ro;
		forma_input_set(inputs[i], forma_input_config(
			.background = ro ? t->inset : t->input_bg,
			.text_color = ro ? t->text_dim : t->text,
			.placeholder_color = t->text_faint,
			.border.color = t->border_soft,
			.cursor_color = ro ? t->text_faint : t->accent,
			.selection_color = t->selection,
			.rounding = forma_rounding(r)));
	}

	/* переключатели */
	forma_checkbox_set(s.cb1, forma_checkbox_config(
		.background = t->input_bg, .checked_background = t->accent,
		.mark_color = t->on_accent));
	forma_checkbox_set(s.cb2, forma_checkbox_config(
		.background = t->input_bg, .checked_background = t->border_soft,
		.mark_color = t->text_faint));
	forma_switch_set(s.sw1, forma_switch_config(
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright));

	/* селектор */
	forma_spinner_set(s.spinner, forma_spinner_config(
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright));

	/* слайдеры и прогресс */
	forma_slider_set(s.slider, forma_slider_config(
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright));
	forma_slider_set(s.fx_radius, forma_slider_config(
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright));
	forma_progress_set(s.progress1, forma_progress_config(
		.background = t->inset, .fill_color = t->accent));
	forma_progress_set(s.progress2, forma_progress_config(
		.background = t->inset, .fill_color = t->warn));

	/* разделители */
	for (int i = 0; i < 3; i++)
		forma_separator_set(s.seps[i], forma_separator_config(.color = t->border));
	forma_separator_set(s.sep_v1, forma_separator_config(.color = t->border));
	forma_separator_set(s.sep_v2, forma_separator_config(.color = t->border));

	/* layout-лаборатория: сцены, точки, float-стейдж */
	forma_box_set(s.lay_a, forma_box_config(.background = t->card_alt));
	forma_box_set(s.lay_b, forma_box_config(.background = t->accent_deep));
	forma_box_set(s.lay_c, forma_box_config(.background = t->accent));
	forma_box_set(s.lay_w1, forma_box_config(.background = t->card_alt));
	forma_box_set(s.lay_w2, forma_box_config(.background = t->accent_deep));
	forma_box_set(s.lay_pct, forma_box_config(.background = t->ok));
	forma_box_set(s.float_stage, forma_box_config(.background = t->inset));
	forma_box_set(s.float_dots[0], forma_box_config(.background = t->accent));
	forma_box_set(s.float_dots[1], forma_box_config(.background = t->warn));
	forma_box_set(s.float_dots[2], forma_box_config(.background = t->info));

	/* события: площадки */
	forma_box_set(s.hover_pad, forma_box_config(.background = t->card_alt));
	forma_box_set(s.click_pad, forma_box_config(.background = t->card_alt));
	forma_box_set(s.drag_stage, forma_box_config(.background = t->inset));
	forma_box_set(s.drag_dot, forma_box_config(.background = t->accent));

	/* эффекты: гауссов фон honoring локальный и глобальный переключатели */
	bool fx_active = s.fx_on && fs_effects_enabled();
	forma_box_set(s.fx_panel, forma_box_config(
		.background = fs_alpha(t->accent, 70), .rounding = forma_rounding(r + 4.0f),
		.effects = fx_active
			? forma_effects(forma_effect_gauss_backdrop(forma_metric(s.fx_radius_value)))
			: forma_effects_clear()));
	forma_box_set(s.fx_inner, forma_box_config(
		.background = t->card, .rounding = forma_rounding(r)));
}
