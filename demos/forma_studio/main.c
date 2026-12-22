/* FORMA STUDIO — точка входа: окно, шрифты, экраны, событийный цикл. */
#include "app.h"

#include <stdio.h>
#include <string.h>

FsApp g_app;

static void resized_cb(FormaEvent *ev, void *ud)
{
	(void)ud;
	g_app.win_w = (int)ev->as.window_resized.width;
	g_app.win_h = (int)ev->as.window_resized.height;
}

static void close_requested_cb(FormaEvent *ev, void *ud)
{
	(void)ud;
	if (!ev->default_prevented)
		fprintf(stdout, "[forma-studio] close requested by platform\n");
}

static void focus_cb(FormaEvent *ev, void *ud)
{
	(void)ud;
	fs_shell_set_status(ev->as.window_focus.gained ? "window focused" : "window unfocused");
}

int main(void)
{
	memset(&g_app, 0, sizeof g_app);
	g_app.win_w = 1280;
	g_app.win_h = 800;
	g_app.current = FS_SCREEN_OVERVIEW;

	g_app.win = forma_window_create(forma_window_config(
		.title = forma_string("FORMA STUDIO - FormaGUI 1.0.0"),
		.width = 1280, .height = 800,
		.min_width = 1000, .min_height = 640,
		.resizable = forma_bool(true),
		.root_color = fs_theme()->window));
	if (!g_app.win) {
		fprintf(stderr, "[forma-studio] window creation failed\n");
		return 1;
	}

	/* шрифты одним пакетом: одна пересборка atlas (пути от exe — PLAT-28) */
	char font_paths[5][1024];
	FormaFontDesc descs[] = {
		{fs_asset_path("fonts/sharetech.otf", font_paths[0], sizeof font_paths[0]), 13.0f, FORMA_FONT_GLYPHS_TEXT},
		{fs_asset_path("fonts/sharetech.otf", font_paths[1], sizeof font_paths[1]), 14.0f, FORMA_FONT_GLYPHS_TEXT},
		{fs_asset_path("fonts/sharetech.otf", font_paths[2], sizeof font_paths[2]), 19.0f, FORMA_FONT_GLYPHS_TEXT},
		{fs_asset_path("fonts/sharetech.otf", font_paths[3], sizeof font_paths[3]), 26.0f, FORMA_FONT_GLYPHS_TEXT},
		{fs_asset_path("fonts/cascadia.ttf", font_paths[4], sizeof font_paths[4]), 13.0f, FORMA_FONT_GLYPHS_TEXT},
	};
	FormaFont *fonts[5] = {0};
	if (!forma_font_load_many(g_app.win, descs, 5, fonts)) {
		fprintf(stderr, "[forma-studio] font loading failed\n");
		forma_window_destroy(g_app.win);
		return 1;
	}
	g_app.font_body = fonts[0];
	g_app.font_ui = fonts[1];
	g_app.font_title = fonts[2];
	g_app.font_hero = fonts[3];
	g_app.font_mono = fonts[4];
	forma_window_set_font(g_app.win, g_app.font_ui);

	fs_data_init(&g_app.ws, &g_app.act);

	if (!fs_shell_build()) {
		fprintf(stderr, "[forma-studio] shell build failed\n");
		forma_window_destroy(g_app.win);
		return 1;
	}

	FormaWidget *roots[FS_SCREEN_COUNT] = {0};
	roots[FS_SCREEN_OVERVIEW] = fs_overview_build(g_app.screen_host);
	roots[FS_SCREEN_WORKSPACE] = fs_workspace_build(g_app.screen_host);
	roots[FS_SCREEN_COMPONENTS] = fs_components_build(g_app.screen_host);
	roots[FS_SCREEN_APPEARANCE] = fs_appearance_build(g_app.screen_host);
	roots[FS_SCREEN_ACTIVITY] = fs_activity_build(g_app.screen_host);
	roots[FS_SCREEN_ABOUT] = fs_about_build(g_app.screen_host);
	for (int i = 0; i < FS_SCREEN_COUNT; i++) {
		if (!roots[i]) {
			fprintf(stderr, "[forma-studio] screen '%s' build failed\n", FS_SCREEN_NAMES[i]);
			forma_window_destroy(g_app.win);
			return 1;
		}
		if (!forma_screen_manager_register(g_app.screens, FS_SCREEN_NAMES[i], roots[i])) {
			fprintf(stderr, "[forma-studio] screen '%s' registration failed\n", FS_SCREEN_NAMES[i]);
			forma_window_destroy(g_app.win);
			return 1;
		}
	}

	fs_shell_apply_theme();
	fs_overview_apply_theme();
	fs_workspace_apply_theme();
	fs_components_apply_theme();
	fs_appearance_apply_theme();
	fs_activity_apply_theme();
	fs_about_apply_theme();
	fs_workspace_refresh();
	fs_activity_refresh();
	fs_shell_refresh_nav();

	forma_window_on(g_app.win, FORMA_EVENT_WINDOW_RESIZED, resized_cb, NULL);
	forma_window_on(g_app.win, FORMA_EVENT_WINDOW_CLOSE_REQUESTED, close_requested_cb, NULL);
	forma_window_on(g_app.win, FORMA_EVENT_WINDOW_FOCUS, focus_cb, NULL);

	fs_shell_set_status("ready - keys 1..6 switch screens");
	fs_activity_push(&g_app.act, ACT_INFO, "system", "window opened at %dx%d", g_app.win_w, g_app.win_h);
	fs_shell_update_badge();

	/* Событийный цикл: wait_event блокирует до события либо invalidate;
	 * таймаут нужен только для живых метрик Overview. */
	while (g_app.win && forma_window_is_open(g_app.win)) {
		bool animated = fs_animations_enabled() &&
			g_app.current == FS_SCREEN_OVERVIEW && !g_app.dialog.open;
		uint32_t timeout = animated ? 250u : FORMA_WINDOW_WAIT_FOREVER;

		if (!forma_window_wait_event(g_app.win, timeout)) {
			g_app.hero_pulse += 0.25f;
			if (g_app.hero_pulse >= 1.0f) g_app.hero_pulse -= 1.0f;
			fs_workspace_sync_step();
			fs_overview_tick();
			forma_window_invalidate(g_app.win);
			continue;
		}

		forma_window_render(g_app.win);
		/* Очередь применяется после render: если операция изменила UI
		 * (попап, диалог), без invalidate она будет отрисована только
		 * после следующего ввода. */
		if (fs_apply_pending())
			forma_window_invalidate(g_app.win);
	}

	if (g_app.ctx_menu) forma_popup_destroy(g_app.ctx_menu);
	if (g_app.dialog.popup) forma_popup_destroy(g_app.dialog.popup);
	for (int i = 0; i < 5; i++)
		if (fonts[i]) forma_font_destroy(fonts[i]);
	if (g_app.win) forma_window_destroy(g_app.win);

	fprintf(stdout, "[forma-studio] shutdown clean\n");
	return 0;
}

void fs_apply_theme_all(void)
{
	fs_shell_apply_theme();
	fs_overview_apply_theme();
	fs_workspace_apply_theme();
	fs_components_apply_theme();
	fs_appearance_apply_theme();
	fs_activity_apply_theme();
	fs_about_apply_theme();
}
