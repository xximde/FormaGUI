/* HIGH-3 measurement harness: wall-clock cost of forma_font_load/destroy.
 * Load печёт atlas немедленно; destroy снимает ссылки и откладывает rebuild
 * до ближайшего кадра (одно перестроение на партию удалений), поэтому
 * измеряется и следующий render с отложенным bake. Not a pass/fail test.
 */
#include <forma/forma.h>

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double ms_since(clock_t start) {
	return (double)(clock() - start) * 1000.0 / (double)CLOCKS_PER_SEC;
}

int forma_test_entry_test_font_atlas_cost(int argc, char **argv) {
	const char *paths[3] = {
		argc > 1 ? argv[1] : "fonts/cascadia.ttf",
		argc > 2 ? argv[2] : "fonts/sharetech.otf",
		argc > 3 ? argv[3] : "fonts/cascadia.ttf"
	};
	FormaFont *fonts[3] = {0};
	FormaWindow *window;
	int i;

	window = forma_window_create(forma_window_config(.title = forma_string("font atlas cost"), .width = 400, .height = 300));
	if (!window) { fprintf(stderr, "window create failed (no graphics context?)\n"); return 3; }
	forma_window_render(window); /* initialize GL + atlas */

	printf("--- FORMA_FONT_GLYPHS_TEXT ---\n");
	for (i = 0; i < 3; i++) {
		clock_t t = clock();
		fonts[i] = forma_font_load_glyphs(window, paths[i], 16.0f, FORMA_FONT_GLYPHS_TEXT);
		printf("load %s: %.0f ms (%s)\n", paths[i], ms_since(t), fonts[i] ? "ok" : "FAILED");
		if (!fonts[i]) return 4;
	}
	{
		clock_t t = clock();
		if (!forma_font_destroy(fonts[2])) return 5;
		printf("destroy one text font (deferred): %.0f ms\n", ms_since(t));
		t = clock();
		if (!forma_font_destroy(fonts[1]) || !forma_font_destroy(fonts[0])) return 5;
		printf("destroy remaining text fonts (deferred): %.0f ms\n", ms_since(t));
		t = clock();
		forma_window_render(window);
		printf("next render (deferred rebuild, empty atlas): %.0f ms\n", ms_since(t));
	}

	printf("--- FORMA_FONT_GLYPHS_ICONS ---\n");
	for (i = 0; i < 3; i++) {
		clock_t t = clock();
		fonts[i] = forma_font_load_glyphs(window, paths[i], 16.0f, FORMA_FONT_GLYPHS_ICONS);
		printf("load %s: %.0f ms (%s)\n", paths[i], ms_since(t), fonts[i] ? "ok" : "FAILED");
		if (!fonts[i]) return 4;
	}
	{
		clock_t t = clock();
		forma_window_render(window);
		printf("render with 3 icon fonts: %.0f ms\n", ms_since(t));

		t = clock();
		if (!forma_font_destroy(fonts[2])) return 5;
		printf("destroy one icon font (deferred): %.0f ms\n", ms_since(t));
		if (!forma_font_destroy(fonts[1]) || !forma_font_destroy(fonts[0])) return 5;
		t = clock();
		forma_window_render(window);
		printf("next render (deferred rebuild, empty atlas): %.0f ms\n", ms_since(t));
	}

	forma_window_destroy(window);
	printf("done\n");
	return 0;
}
