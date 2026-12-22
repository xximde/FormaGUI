/* FORMA STUDIO — экран Appearance: темы, геометрия, эффекты, анимации. */
#include "../app.h"

#include <stdio.h>
#include <string.h>

enum { LBL_BRIGHT, LBL_DIM, LBL_FAINT };
static struct { FormaWidget *w; uint8_t role; } s_labels[64];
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

static struct {
	FormaWidget *root;

	/* тема */
	FormaWidget *theme_card, *theme_spinner, *theme_cap;
	FormaWidget *palette[10];

	/* геометрия */
	FormaWidget *geom_card, *corner_slider, *corner_echo;
	char corner_buf[24];

	/* движение */
	FormaWidget *motion_card, *fx_switch, *anim_switch, *fx_cap, *anim_cap;

	/* предпросмотр */
	FormaWidget *preview_card, *p_btn, *p_btn_accent, *p_btn_danger, *p_input;
	FormaWidget *p_check, *p_switch, *p_progress, *p_chips[4];

	FormaWidget *reset_btn;
} s;

static const char *const PALETTE_NAMES[10] = {
	"window", "sidebar", "card", "card_alt", "panel",
	"inset", "border", "accent", "ok", "warn"
};

/* ────────────────────────── колбэки ────────────────────────── */

static void theme_selected(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)value; (void)ud;
	if (index >= (size_t)FS_THEME_COUNT) return;
	FsThemeId id = (FsThemeId)index;
	if (id == fs_theme_id()) return;
	fs_set_theme(id);
	fs_apply_theme_all();
	fs_activity_push(&g_app.act, ACT_INFO, "appearance", "theme switched to %s",
		FS_THEME_NAMES[id]);
	fs_shell_update_badge();
	fs_shell_set_status("theme: %s", FS_THEME_NAMES[id]);
}

static void corner_changed(FormaWidget *w, float value, void *ud)
{
	(void)w; (void)ud;
	fs_set_corner(value);
	snprintf(s.corner_buf, sizeof s.corner_buf, "corner radius: %.0f", value);
	forma_label_set(s.corner_echo, forma_label_config(.text = forma_string(s.corner_buf)));
	fs_apply_theme_all();
}

static void fx_changed(FormaWidget *w, bool checked, void *ud)
{
	(void)w; (void)ud;
	fs_set_effects_enabled(checked);
	fs_apply_theme_all();
	fs_shell_set_status("gauss backdrop effects: %s", checked ? "on" : "off");
}

static void anim_changed(FormaWidget *w, bool checked, void *ud)
{
	(void)w; (void)ud;
	fs_set_animations_enabled(checked);
	fs_shell_set_status("overview animations: %s", checked ? "on" : "off");
}

static void preview_click(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_shell_set_status("appearance preview button clicked");
}

static void reset_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_set_corner(8.0f);
	fs_set_effects_enabled(true);
	fs_set_animations_enabled(true);
	snprintf(s.corner_buf, sizeof s.corner_buf, "corner radius: 8");
	forma_label_set(s.corner_echo, forma_label_config(.text = forma_string(s.corner_buf)));
	fs_apply_theme_all();
	fs_shell_set_status("appearance settings reset (theme kept)");
}

/* ────────────────────────── построение ────────────────────────── */

FormaWidget *fs_appearance_build(FormaWidget *host)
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
	track_label(fs_heading(head, "Appearance"), LBL_BRIGHT);
	c_caption(head, "runtime theme switching - no rebuilds, no lost callbacks");
	fs_spacer(head);
	s.reset_btn = fs_button(head, "Reset settings", reset_cb, NULL);

	/* ---- тема ---- */
	s.theme_card = fs_card(s.root, 14.0f, r + 2.0f);
	track_label(fs_label(s.theme_card, "THEME", t->text_dim), LBL_DIM);
	FormaWidget *trow = fs_box(s.theme_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.theme_spinner = forma_spinner_create(g_app.win, forma_spinner_config(
		.values = forma_spinner_values(FS_THEME_NAMES, FS_THEME_COUNT),
		.selected = forma_spinner_selection((size_t)fs_theme_id()),
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright,
		.item_height = forma_metric(26.0f), .max_visible_items = forma_count(5),
		.rounding = forma_rounding(r), .size.width = forma_size_fixed(220.0f),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f),
		.on_select = theme_selected));
	if (!s.theme_spinner || !forma_widget_add(trow, s.theme_spinner)) return NULL;
	s.theme_cap = c_caption(trow, "every surface re-colors in place");

	FormaWidget *prow = fs_box(s.theme_card, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	for (int i = 0; i < 10; i++) {
		FormaWidget *cell = fs_box(prow, FORMA_DIRECTION_VERTICAL, 2.0f);
		FormaColor colors[10] = {
			t->window, t->sidebar, t->card, t->card_alt, t->panel,
			t->inset, t->border, t->accent, t->ok, t->warn
		};
		s.palette[i] = forma_box_create(g_app.win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fixed(26.0f), .size.height = forma_size_fixed(26.0f),
			.background = colors[i], .rounding = forma_rounding(4.0f)));
		if (s.palette[i]) forma_widget_add(cell, s.palette[i]);
		c_caption(cell, PALETTE_NAMES[i]);
	}

	/* ---- геометрия ---- */
	s.geom_card = fs_card(s.root, 14.0f, r + 2.0f);
	track_label(fs_label(s.geom_card, "GEOMETRY", t->text_dim), LBL_DIM);
	FormaWidget *grow = fs_box(s.geom_card, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.corner_slider = forma_slider_create(g_app.win, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(16.0f),
		.value = forma_float(fs_corner()), .step = forma_float(1.0f),
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright, .thumb_rounding = forma_rounding(8.0f),
		.thumb_width = forma_metric(16.0f), .thumb_height = forma_metric(16.0f),
		.track_height = forma_metric(6.0f), .rounding = forma_rounding(3.0f),
		.size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(24.0f),
		.on_change = corner_changed));
	if (!s.corner_slider || !forma_widget_add(grow, s.corner_slider)) return NULL;
	snprintf(s.corner_buf, sizeof s.corner_buf, "corner radius: %.0f", fs_corner());
	s.corner_echo = c_caption(grow, s.corner_buf);
	c_dim(grow, "applies to cards, buttons, inputs, chips");

	/* ---- движение ---- */
	s.motion_card = fs_card(s.root, 14.0f, r + 2.0f);
	track_label(fs_label(s.motion_card, "MOTION AND EFFECTS", t->text_dim), LBL_DIM);
	FormaWidget *mrow = fs_box(s.motion_card, FORMA_DIRECTION_HORIZONTAL, 16.0f);
	s.fx_switch = forma_switch_create(g_app.win, forma_switch_config(
		.checked = forma_bool(fs_effects_enabled()), .on_change = fx_changed,
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .rounding = forma_rounding(10.0f),
		.size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f)));
	if (!s.fx_switch || !forma_widget_add(mrow, s.fx_switch)) return NULL;
	s.fx_cap = c_dim(mrow, "gaussian backdrop (hero card, dialogs, fx lab)");
	fs_fixed_spacer(mrow, true, 24.0f);
	s.anim_switch = forma_switch_create(g_app.win, forma_switch_config(
		.checked = forma_bool(fs_animations_enabled()), .on_change = anim_changed,
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .rounding = forma_rounding(10.0f),
		.size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f)));
	if (!s.anim_switch || !forma_widget_add(mrow, s.anim_switch)) return NULL;
	s.anim_cap = c_dim(mrow, "overview pulse (250 ms wake-up timer)");

	/* ---- предпросмотр ---- */
	s.preview_card = fs_card(s.root, 14.0f, r + 2.0f);
	track_label(fs_label(s.preview_card, "PREVIEW", t->text_dim), LBL_DIM);
	FormaWidget *vrow = fs_box(s.preview_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.p_btn = fs_button(vrow, "Normal", preview_click, NULL);
	s.p_btn_accent = fs_button_accent(vrow, "Accent", preview_click, NULL);
	s.p_btn_danger = fs_button_danger(vrow, "Danger", preview_click, NULL);
	s.p_input = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("input preview"),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .selection_color = t->selection,
		.rounding = forma_rounding(r), .size.width = forma_size_fixed(170.0f),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f)));
	if (!s.p_input || !forma_widget_add(vrow, s.p_input)) return NULL;
	s.p_check = forma_checkbox_create(g_app.win, forma_checkbox_config(
		.checked = forma_bool(true),
		.background = t->input_bg, .checked_background = t->accent,
		.mark_color = t->on_accent, .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fixed(18.0f), .size.height = forma_size_fixed(18.0f)));
	if (s.p_check) forma_widget_add(vrow, s.p_check);
	s.p_switch = forma_switch_create(g_app.win, forma_switch_config(
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .rounding = forma_rounding(10.0f),
		.size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f)));
	if (s.p_switch) forma_widget_add(vrow, s.p_switch);
	s.p_progress = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(62.0f),
		.background = t->inset, .fill_color = t->accent,
		.track_height = forma_metric(8.0f), .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(8.0f)));
	if (s.p_progress) forma_widget_add(vrow, s.p_progress);

	FormaWidget *crow = fs_box(s.preview_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	for (int i = 0; i < 4; i++) {
		FormaColor bg, fg;
		fs_severity_colors((FsSeverity)i, &bg, &fg);
		s.p_chips[i] = fs_chip(crow, FS_SEVERITY_NAMES[i], bg, fg);
	}

	return s.root;
}

/* ────────────────────────── тема ────────────────────────── */

void fs_appearance_apply_theme(void)
{
	if (!s.root) return;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_box_set(s.root, forma_box_config(.padding = forma_padding(16.0f)));

	for (int i = 0; i < s_label_count; i++) {
		FormaColor c = s_labels[i].role == LBL_BRIGHT ? t->text_bright
			: s_labels[i].role == LBL_DIM ? t->text_dim : t->text_faint;
		forma_label_set(s_labels[i].w, forma_label_config(.text_color = c));
	}

	FormaWidget *cards[] = { s.theme_card, s.geom_card, s.motion_card, s.preview_card };
	for (size_t i = 0; i < sizeof cards / sizeof cards[0]; i++)
		forma_box_set(cards[i], forma_box_config(
			.background = t->card, .rounding = forma_rounding(r + 2.0f)));

	forma_spinner_set(s.theme_spinner, forma_spinner_config(
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright));

	FormaColor colors[10] = {
		t->window, t->sidebar, t->card, t->card_alt, t->panel,
		t->inset, t->border, t->accent, t->ok, t->warn
	};
	for (int i = 0; i < 10; i++)
		forma_box_set(s.palette[i], forma_box_config(
			.background = colors[i]));

	forma_slider_set(s.corner_slider, forma_slider_config(
		.background = t->inset, .fill_color = t->accent,
		.thumb_color = t->text_bright));

	forma_switch_set(s.fx_switch, forma_switch_config(
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .checked = forma_bool(fs_effects_enabled())));
	forma_switch_set(s.anim_switch, forma_switch_config(
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright, .checked = forma_bool(fs_animations_enabled())));

	forma_button_set(s.p_btn, forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.p_btn_accent, forma_button_config(
		.background = t->accent, .hover_background = t->accent_dim,
		.active_background = t->accent_deep, .text_color = t->on_accent));
	forma_button_set(s.p_btn_danger, forma_button_config(
		.background = fs_alpha(t->err, 36), .hover_background = fs_alpha(t->err, 64),
		.active_background = t->err, .text_color = t->err,
		.hover_text_color = t->err, .active_text_color = t->on_accent));
	forma_input_set(s.p_input, forma_input_config(
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .selection_color = t->selection,
		.rounding = forma_rounding(r)));
	forma_checkbox_set(s.p_check, forma_checkbox_config(
		.background = t->input_bg, .checked_background = t->accent,
		.mark_color = t->on_accent));
	forma_switch_set(s.p_switch, forma_switch_config(
		.background = t->inset, .checked_background = t->accent,
		.thumb_color = t->text_bright));
	forma_progress_set(s.p_progress, forma_progress_config(
		.background = t->inset, .fill_color = t->accent));

	for (int i = 0; i < 4; i++) {
		FormaColor bg, fg;
		fs_severity_colors((FsSeverity)i, &bg, &fg);
		forma_label_set(s.p_chips[i], forma_label_config(
			.text_color = fg, .background = bg));
	}

	forma_slider_set(s.corner_slider, forma_slider_config(
		.value = forma_float(fs_corner())));
	forma_switch_set(s.fx_switch, forma_switch_config(
		.checked = forma_bool(fs_effects_enabled())));
	forma_switch_set(s.anim_switch, forma_switch_config(
		.checked = forma_bool(fs_animations_enabled())));
	snprintf(s.corner_buf, sizeof s.corner_buf, "corner radius: %.0f", fs_corner());
	forma_label_set(s.corner_echo, forma_label_config(.text = forma_string(s.corner_buf)));
}
