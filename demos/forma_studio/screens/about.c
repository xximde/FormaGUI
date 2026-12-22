/* FORMA STUDIO — экран About: версия, возможности, архитектура, ограничения. */
#include "../app.h"

#include <stdio.h>
#include <string.h>

enum { LBL_BRIGHT, LBL_DIM, LBL_FAINT };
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

static FormaWidget *c_bullet(FormaWidget *parent, const char *text)
{
	return c_dim(parent, text);
}

static FormaWidget *c_para(FormaWidget *parent, const char *text)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(text), .text_color = fs_theme()->text_dim,
		.size.width = forma_size_fill(), .overflow = FORMA_TEXT_OVERFLOW_WRAP));
	track_label(l, LBL_DIM);
	if (l) forma_widget_add(parent, l);
	return l;
}

static struct {
	FormaWidget *root;
	FormaWidget *logo, *logo_core;
	FormaWidget *cards[6];
	FormaWidget *version_chips[3];
} s;

static const char *const CAP_LEFT[] = {
	"- six ScreenManager surfaces with deferred switching",
	"- runtime theme switching across five palettes",
	"- virtualized RecyclerView with a template pool",
	"- modal dialogs, context menus, anchored popups"
};
static const char *const CAP_RIGHT[] = {
	"- gaussian backdrop effects on demand",
	"- event-driven loop: zero idle redraws",
	"- custom titlebar with native dragging",
	"- keyboard shortcuts with input-focus guards"
};
static const char *const ARCH[] = {
	"- shell.c: titlebar, sidebar navigation, status chip",
	"- theme.c: five palettes, corner radius, effect gates",
	"- screens/*.c: builders plus apply_theme registries",
	"- app.c: deferred op-queue for in-frame mutations",
	"- data.c: synthetic estate and journal ring buffer"
};
static const char *const LIMITS[] = {
	"- no public minimize/maximize/restore API in 1.0.0: the custom titlebar provides Close only",
	"- one effect type exists (FORMA_EFFECT_GAUSS_BACKDROP); ripple and refraction are not part of the framework",
	"- window root color is fixed at creation; theme switches repaint the root Box instead",
	"- Event Core subscriptions are cleared when a recycled row re-enters the pool; rows use config callbacks"
};
static const char *const SHORTCUTS[] = {
	"- keys 1..6: switch screens",
	"- Tab: keyboard focus traversal between inputs",
	"- Enter: submit an input field",
	"- \"...\" button on a workspace row: context menu"
};

/* ────────────────────────── построение ────────────────────────── */

static FormaWidget *card(FormaWidget *parent, const char *title)
{
	FormaWidget *c = fs_card(parent, 14.0f, fs_corner() + 2.0f);
	track_label(fs_label(c, title, fs_theme()->text_dim), LBL_DIM);
	return c;
}

static void bullet_list(FormaWidget *parent, const char *const *items, int count)
{
	for (int i = 0; i < count; i++) {
		FormaWidget *row = fs_box(parent, FORMA_DIRECTION_HORIZONTAL, 6.0f);
		c_bullet(row, items[i]);
	}
}

FormaWidget *fs_about_build(FormaWidget *host)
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

	/* hero */
	FormaWidget *hero = fs_card(s.root, 16.0f, r + 4.0f);
	s.cards[0] = hero;
	FormaWidget *hrow = fs_box(hero, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	s.logo = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(30.0f), .size.height = forma_size_fixed(30.0f),
		.background = t->accent, .rounding = forma_rounding(9.0f)));
	if (s.logo) {
		forma_widget_add(hrow, s.logo);
		s.logo_core = forma_box_create(g_app.win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fixed(10.0f), .size.height = forma_size_fixed(10.0f),
			.background = t->on_accent, .rounding = forma_rounding(5.0f)));
		if (s.logo_core) {
			forma_widget_add(s.logo, s.logo_core);
			forma_widget_set_position(s.logo_core,
				forma_pos_center(0.5f), forma_pos_center(0.5f));
		}
	}
	FormaWidget *hcol = fs_box(hrow, FORMA_DIRECTION_VERTICAL, 2.0f);
	FormaWidget *htitle = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("FormaGUI Studio"), .text_color = t->text_bright));
	track_label(htitle, LBL_BRIGHT);
	if (htitle) {
		forma_widget_set_font(htitle, g_app.font_title);
		forma_widget_add(hcol, htitle);
	}
	c_caption(hcol, "FormaGUI 1.0.0 - flagship desktop demo");

	FormaWidget *chips = fs_box(hero, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.version_chips[0] = fs_chip(chips, "C17", fs_alpha(t->accent, 38), t->accent);
	s.version_chips[1] = fs_chip(chips, "SDL3 + GPU renderer", fs_alpha(t->accent, 38), t->accent);
	s.version_chips[2] = fs_chip(chips, "public API only", fs_alpha(t->accent, 38), t->accent);

	/* описание */
	FormaWidget *about = card(s.root, "ABOUT THIS DEMO");
	s.cards[1] = about;
	c_para(about, "Forma Studio is the flagship demo of FormaGUI 1.0.0: a desktop "
		"control center built entirely on the public API (<forma/forma.h>).");
	c_para(about, "All state is synthetic and lives in memory - nothing leaves the "
		"process, and every interaction produces a visible result.");
	c_para(about, "Layout is composed exclusively from Box and FloatLayout; every "
		"screen, dialog and menu here is ordinary widget code.");

	/* возможности */
	FormaWidget *caps = card(s.root, "CAPABILITIES SHOWCASED");
	s.cards[2] = caps;
	FormaWidget *cols = fs_box(caps, FORMA_DIRECTION_HORIZONTAL, 24.0f);
	FormaWidget *left = fs_box(cols, FORMA_DIRECTION_VERTICAL, 6.0f);
	forma_widget_set_dimensions(left, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_auto()});
	FormaWidget *right = fs_box(cols, FORMA_DIRECTION_VERTICAL, 6.0f);
	forma_widget_set_dimensions(right, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_auto()});
	bullet_list(left, CAP_LEFT, 4);
	bullet_list(right, CAP_RIGHT, 4);

	/* архитектура */
	FormaWidget *arch = card(s.root, "SOURCE ORGANIZATION");
	s.cards[3] = arch;
	bullet_list(arch, ARCH, 5);

	/* ограничения */
	FormaWidget *limits = card(s.root, "HONEST LIMITATIONS");
	s.cards[4] = limits;
	bullet_list(limits, LIMITS, 4);

	/* шорткаты */
	FormaWidget *keys = card(s.root, "KEYBOARD AND MOUSE");
	s.cards[5] = keys;
	bullet_list(keys, SHORTCUTS, 4);

	c_caption(s.root, "Forma Studio demo - shipped with FormaGUI 1.0.0");

	return s.root;
}

/* ────────────────────────── тема ────────────────────────── */

void fs_about_apply_theme(void)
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

	for (int i = 0; i < 6; i++)
		forma_box_set(s.cards[i], forma_box_config(
			.background = t->card, .rounding = forma_rounding(
				i == 0 ? r + 4.0f : r + 2.0f)));

	forma_box_set(s.logo, forma_box_config(
		.background = t->accent, .rounding = forma_rounding(9.0f)));
	forma_box_set(s.logo_core, forma_box_config(
		.background = t->on_accent, .rounding = forma_rounding(5.0f)));

	for (int i = 0; i < 3; i++)
		forma_label_set(s.version_chips[i], forma_label_config(
			.text_color = t->accent, .background = fs_alpha(t->accent, 38)));
}
