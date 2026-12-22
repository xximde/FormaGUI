/* FORMA STUDIO — оболочка: custom titlebar, навигация, ScreenManager. */
#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *const FS_SCREEN_NAMES[FS_SCREEN_COUNT] = {
	"overview", "workspace", "components", "appearance", "activity", "about"
};

const char *const FS_SCREEN_TITLES[FS_SCREEN_COUNT] = {
	"Overview", "Workspace", "Components", "Appearance", "Activity", "About"
};

/* ────────────────────────── titlebar ────────────────────────── */

static struct {
	FormaWidget *bar;
	FormaWidget *logo, *logo_core;
	FormaWidget *title, *sep, *indicator, *drag_spacer, *chip, *close_btn;
	FormaWidget *sidebar, *side_sep;
} s;

static void close_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_activity_push(&g_app.act, ACT_INFO, "window", "close requested — shutting down");
	fprintf(stdout, "[forma-studio] close requested, exiting\n");
	forma_window_destroy(g_app.win);   /* в кадре: только destroy_pending */
}

static bool build_titlebar(FormaWidget *root)
{
	const FsTheme *t = fs_theme();

	s.bar = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(44.0f),
		.background = t->titlebar,
		.justify = FORMA_JUSTIFY_CENTER));
	if (!s.bar || !forma_widget_add(root, s.bar)) return false;

	FormaWidget *row = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(10.0f),
		.padding = forma_padding(8.0f)));
	if (!row || !forma_widget_add(s.bar, row)) return false;

	/* логотип: акцентный квадрат с ядром */
	s.logo = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(22.0f), .size.height = forma_size_fixed(22.0f),
		.background = t->accent, .rounding = forma_rounding(6.0f),
		.justify = FORMA_JUSTIFY_CENTER));
	if (!s.logo || !forma_widget_add(row, s.logo)) return false;
	s.logo_core = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(8.0f), .size.height = forma_size_fixed(8.0f),
		.background = t->on_accent, .rounding = forma_rounding(2.0f)));
	if (!s.logo_core || !forma_widget_add(s.logo, s.logo_core)) return false;
	forma_widget_set_position(s.logo_core, forma_pos_px(0.0f), forma_pos_center(0.5f));

	s.title = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("FORMA STUDIO"), .text_color = t->text_bright,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	if (!s.title || !forma_widget_add(row, s.title)) return false;
	forma_widget_set_font(s.title, g_app.font_title);

	s.sep = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fixed(1.0f), .size.height = forma_size_fixed(18.0f),
		.orientation = FORMA_SEPARATOR_VERTICAL,
		.style = FORMA_SEPARATOR_STYLE_SOLID, .color = t->border));
	if (!s.sep || !forma_widget_add(row, s.sep)) return false;

	s.indicator = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(FS_SCREEN_TITLES[FS_SCREEN_OVERVIEW]), .text_color = t->text_dim,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	if (!s.indicator || !forma_widget_add(row, s.indicator)) return false;

	s.drag_spacer = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto()));
	if (!s.drag_spacer || !forma_widget_add(row, s.drag_spacer)) return false;

	s.chip = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(""), .text_color = t->text_dim, .background = t->inset,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.padding = forma_padding_xy(10.0f, 4.0f),
		.rounding = forma_rounding(6.0f)));
	if (!s.chip || !forma_widget_add(row, s.chip)) return false;
	g_app.status_badge = s.chip;

	s.close_btn = forma_button_create(g_app.win, forma_button_config(
		.text = forma_string("x"), .on_click = close_cb,
		.background = forma_color_rgba(0, 0, 0, 0),
		.hover_background = fs_alpha(t->err, 70),
		.active_background = t->err,
		.text_color = t->text_dim, .hover_text_color = t->text_bright,
		.active_text_color = t->on_accent,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
		.size.width = forma_size_fixed(38.0f), .size.height = forma_size_fixed(30.0f),
		.rounding = forma_rounding(6.0f)));
	if (!s.close_btn || !forma_widget_add(row, s.close_btn)) return false;

	/* drag-регионы внутри titlebar: сам bar уже draggable native; эти
	 * children перекрывают его hit-регион и включают drag явно. */
	forma_widget_set_draggable(s.logo, true);
	forma_widget_set_draggable(s.title, true);
	forma_widget_set_draggable(s.indicator, true);
	forma_widget_set_draggable(s.drag_spacer, true);
	forma_widget_set_draggable(s.chip, true);
	return true;
}

/* ────────────────────────── sidebar ────────────────────────── */

static void nav_cb(FormaWidget *w, void *ud)
{
	(void)w;
	fs_navigate((FsScreenId)(intptr_t)ud);
}

typedef struct {
	FormaWidget *button;
	FormaWidget *badge;
} FsNavRow;
static FsNavRow g_nav_rows[FS_SCREEN_COUNT];

static bool build_sidebar(FormaWidget *body)
{
	const FsTheme *t = fs_theme();

	s.sidebar = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(214.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(12.0f), .spacing = forma_spacing(6.0f),
		.background = t->sidebar));
	if (!s.sidebar || !forma_widget_add(body, s.sidebar)) return false;

	fs_caption(s.sidebar, "WORKSPACE");
	fs_fixed_spacer(s.sidebar, false, 4.0f);

	for (int i = 0; i < FS_SCREEN_COUNT; i++) {
		FsNavRow *nr = &g_nav_rows[i];
		FormaWidget *row = forma_box_create(g_app.win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(38.0f),
			.spacing = forma_spacing(6.0f)));
		if (!row || !forma_widget_add(s.sidebar, row)) return false;

		nr->button = forma_button_create(g_app.win, forma_button_config(
			.text = forma_string(FS_SCREEN_TITLES[i]), .on_click = nav_cb, .userdata = (void *)(intptr_t)i,
			.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT,
			.background = forma_color_rgba(0, 0, 0, 0),
			.hover_background = fs_alpha(t->text, 12),
			.active_background = fs_alpha(t->text, 20),
			.text_color = t->text_dim,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(38.0f),
			.padding = forma_padding_xy(12.0f, 8.0f),
			.rounding = forma_rounding(8.0f)));
		if (!nr->button || !forma_widget_add(row, nr->button)) return false;

		if (i == FS_SCREEN_ACTIVITY) {
			nr->badge = forma_label_create(g_app.win, forma_label_config(
				.text = forma_string(""), .text_color = t->on_accent, .background = t->accent,
				.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
				.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
				.size.width = forma_size_fixed(28.0f), .size.height = forma_size_fixed(20.0f),
				.rounding = forma_rounding(10.0f)));
			if (!nr->badge || !forma_widget_add(row, nr->badge)) return false;
			forma_widget_set_font(nr->badge, g_app.font_body);
			g_app.nav_badge = nr->badge;
			forma_widget_detach(nr->badge);
		}
		g_app.nav_buttons[i] = nr->button;
	}

	fs_spacer(s.sidebar);
	fs_fixed_spacer(s.sidebar, false, 6.0f);
	s.side_sep = forma_separator_create(g_app.win, forma_separator_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(1.0f),
		.orientation = FORMA_SEPARATOR_HORIZONTAL,
		.style = FORMA_SEPARATOR_STYLE_SOLID, .color = t->border_soft));
	if (!s.side_sep || !forma_widget_add(s.sidebar, s.side_sep)) return false;
	fs_fixed_spacer(s.sidebar, false, 8.0f);
	fs_caption(s.sidebar, "FormaGUI 1.0.0");
	fs_caption(s.sidebar, "C17 - SDL3 - OpenGL 3.3");
	return true;
}

/* ────────────────────────── навигация ────────────────────────── */

static void apply_nav_states(void)
{
	const FsTheme *t = fs_theme();
	for (int i = 0; i < FS_SCREEN_COUNT; i++) {
		bool active = (i == (int)g_app.current);
		forma_button_set(g_app.nav_buttons[i], forma_button_config(
			.background = active ? t->accent_deep : forma_color_rgba(0, 0, 0, 0),
			.text_color = active ? t->text_bright : t->text_dim,
			.hover_background = active ? t->accent_deep : fs_alpha(t->text, 12),
			.active_background = active ? t->accent_deep : fs_alpha(t->text, 20)));
	}
	if (s.indicator)
		forma_label_set(s.indicator, forma_label_config(
			.text = forma_string(FS_SCREEN_TITLES[g_app.current])));
}

void fs_shell_refresh_nav(void) { apply_nav_states(); }

void fs_navigate(FsScreenId id)
{
	if (id < 0 || id >= FS_SCREEN_COUNT) return;
	if (!forma_screen_manager_switch(g_app.screens, FS_SCREEN_NAMES[id])) return;
	g_app.current = id;
	if (id == FS_SCREEN_ACTIVITY) {
		g_app.nav_badge_count = 0;
		fs_shell_update_badge();
	}
	apply_nav_states();
}

void fs_shell_update_badge(void)
{
	if (!g_app.nav_badge) return;
	if (g_app.current == FS_SCREEN_ACTIVITY) g_app.nav_badge_count = 0;
	if (g_app.nav_badge_count > 0) {
		snprintf(g_app.nav_badge_buf, sizeof g_app.nav_badge_buf, "%d",
			g_app.nav_badge_count > 99 ? 99 : g_app.nav_badge_count);
		forma_label_set(g_app.nav_badge, forma_label_config(.text = forma_string(g_app.nav_badge_buf)));
		if (forma_widget_is_detached(g_app.nav_badge))
			forma_widget_attach(g_app.nav_badge);
	} else {
		if (!forma_widget_is_detached(g_app.nav_badge))
			forma_widget_detach(g_app.nav_badge);
	}
}

/* ────────────────────────── статус-строка ────────────────────────── */

void fs_shell_set_status(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_app.status_buf, sizeof g_app.status_buf, fmt, ap);
	va_end(ap);
	if (g_app.status_badge)
		forma_label_set(g_app.status_badge, forma_label_config(.text = forma_string(g_app.status_buf)));
}

/* ────────────────────────── клавиатура ────────────────────────── */

static FormaWidget *g_key_blockers[12];
static int g_key_blocker_count;

void fs_register_key_blocker(FormaWidget *input)
{
	if (input && g_key_blocker_count < 12)
		g_key_blockers[g_key_blocker_count++] = input;
}

void fs_unregister_key_blocker(FormaWidget *input)
{
	int keep = 0;
	for (int i = 0; i < g_key_blocker_count; i++)
		if (g_key_blockers[i] != input)
			g_key_blockers[keep++] = g_key_blockers[i];
	g_key_blocker_count = keep;
}

bool fs_input_would_capture_keys(void)
{
	FormaWidget *focused = forma_window_get_focused(g_app.win);
	if (!focused) return false;
	for (int i = 0; i < g_key_blocker_count; i++)
		if (g_key_blockers[i] == focused) return true;
	return false;
}

static void key_cb(FormaEvent *ev, void *ud)
{
	(void)ud;
	if (ev->as.key.repeat) return;
	if (fs_input_would_capture_keys()) return;
	if (ev->as.key.keycode >= '1' && ev->as.key.keycode <= '6') {
		FsScreenId id = (FsScreenId)(ev->as.key.keycode - '1');
		fs_navigate(id);
		fs_shell_set_status("shortcut: %s", FS_SCREEN_TITLES[id]);
	}
}

/* ────────────────────────── тема ────────────────────────── */

void fs_shell_apply_theme(void)
{
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_box_set(g_app.root, forma_box_config(.background = t->window));
	forma_box_set(s.bar, forma_box_config(.background = t->titlebar));
	forma_box_set(s.logo, forma_box_config(.background = t->accent, .rounding = forma_rounding(6.0f)));
	forma_box_set(s.logo_core, forma_box_config(.background = t->on_accent));
	forma_label_set(s.title, forma_label_config(.text_color = t->text_bright));
	forma_separator_set(s.sep, forma_separator_config(.color = t->border));
	forma_label_set(s.indicator, forma_label_config(.text_color = t->text_dim));
	forma_label_set(s.chip, forma_label_config(
		.text_color = t->text_dim, .background = t->inset, .rounding = forma_rounding(6.0f)));
	forma_button_set(s.close_btn, forma_button_config(
		.hover_background = fs_alpha(t->err, 70), .active_background = t->err,
		.text_color = t->text_dim, .hover_text_color = t->text_bright,
		.active_text_color = t->on_accent));

	forma_box_set(s.sidebar, forma_box_config(.background = t->sidebar));
	forma_separator_set(s.side_sep, forma_separator_config(.color = t->border_soft));

	for (int i = 0; i < FS_SCREEN_COUNT; i++) {
		forma_button_set(g_app.nav_buttons[i], forma_button_config(
			.hover_background = fs_alpha(t->text, 12),
			.active_background = fs_alpha(t->text, 20)));
		if (g_nav_rows[i].badge)
			forma_label_set(g_nav_rows[i].badge, forma_label_config(
				.text_color = t->on_accent, .background = t->accent));
	}
	(void)r;
	apply_nav_states();
}

/* ────────────────────────── сборка ────────────────────────── */

bool fs_shell_build(void)
{
	const FsTheme *t = fs_theme();

	g_app.root = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = t->window));
	if (!g_app.root || !forma_window_set_root(g_app.win, g_app.root)) return false;

	if (!build_titlebar(g_app.root)) return false;

	FormaWidget *body = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!body || !forma_widget_add(g_app.root, body)) return false;

	if (!build_sidebar(body)) return false;

	FormaWidget *host = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!host || !forma_widget_add(body, host)) return false;
	g_app.screen_host = host;

	/* custom titlebar: native decorations отключаются, bar = drag-регион */
	if (!forma_window_set_custom_titlebar(g_app.win, s.bar)) return false;

	g_app.screens = forma_screen_manager_create(g_app.win);
	if (!g_app.screens) return false;

	forma_window_on(g_app.win, FORMA_EVENT_KEY_DOWN, key_cb, NULL);
	return true;
}
