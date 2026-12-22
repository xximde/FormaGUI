/* FONT-04: стоимость покрытия Unicode-диапазонов.
 *
 * Замеряет на одном окне (ровно один logical font за прогон, полный
 * перестрой atlas на каждый load):
 *   - wall-clock load (bake + raster + upload) по пресетам LATIN / TEXT /
 *     EUROPEAN / CJK,
 *   - размеры atlas (пиксели) и память (ALPHA8 = 1 байт/пиксель: столько же
 *     занимает GPU-текстура R8),
 *   - время destroy (перестрой остатка),
 *   - комбинированный atlas двух font'ов с разными покрытиями (TEXT + ICONS),
 *   - отсутствие per-frame перестроений после set_size (5 кадров, 0 попыток
 *     build).
 *
 * Не pass/fail тест, в CTest не регистрируется: времена зависят от машины.
 * usage: bench_font_ranges [путь к CJK font'у]
 *   (по умолчанию C:/Windows/Fonts/msyh.ttc; запуск из корня репозитория)
 */
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "platform/platform.h"
#include "core/window/forma_window_internal.h"
#include "core/resources/forma_font_internal.h"

extern void (*forma_platform_fonts_build_hook)(void);

static int g_builds;
static void hook_count(void) { g_builds++; }

static double g_pc_freq;

static double ms_since(double start_pc) {
	return (SDL_GetPerformanceCounter() - start_pc) * 1000.0 / g_pc_freq;
}

static void atlas_report(FormaWindow *window, const char *label) {
	int width = 0, height = 0;
	if (forma_platform_font_atlas_size(window->platform, &width, &height)) {
		printf("  %-28s atlas: %4d x %4d px, ~%7.1f KB (ALPHA8/R8: CPU atlas = GPU texture)\n",
			label, width, height, (double)width * (double)height / 1024.0);
	} else {
		printf("  %-28s atlas: read failed\n", label);
	}
}

int main(int argc, char **argv) {
	const char *cjk_path = argc > 1 ? argv[1] : "C:/Windows/Fonts/msyh.ttc";

	g_pc_freq = (double)SDL_GetPerformanceFrequency();
	forma_platform_fonts_build_hook = hook_count;

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("font ranges bench"), .width = 400, .height = 300
	));
	if (!window) { fprintf(stderr, "window create failed (no graphics context?)\n"); return 3; }
	forma_window_render(window);
	printf("bench_font_ranges: coverage cost of forma_font_load_ranges (window 400x300, one font per run)\n");

	struct { const char *name; unsigned ranges; const char *path; } variants[] = {
		{ "LATIN (0x20-0xFF)", FORMA_FONT_RANGE_LATIN, "fonts/sharetech.otf" },
		{ "TEXT (Latin+Cyr+Punct)", FORMA_FONT_RANGE_TEXT, "fonts/sharetech.otf" },
		{ "EUROPEAN (+Ext,Greek,Sym)", FORMA_FONT_RANGE_EUROPEAN, "fonts/cascadia.ttf" },
		{ "CJK (zh+ja+ko coverage)", FORMA_FONT_RANGE_CJK, cjk_path }
	};

	for (size_t i = 0; i < sizeof(variants) / sizeof(variants[0]); i++) {
		printf("- %s [%s]\n", variants[i].name, variants[i].path);
		g_builds = 0;
		double t = SDL_GetPerformanceCounter();
		FormaFont *font = forma_font_load_ranges(window, variants[i].path, 18.0f, variants[i].ranges);
		double load_ms = ms_since(t);
		if (!font) { printf("  load FAILED\n"); continue; }
		printf("  load (bake+upload):        %8.1f ms  (builds=%d)\n", load_ms, g_builds);
		atlas_report(window, "after load");
		t = SDL_GetPerformanceCounter();
		forma_window_render(window);
		printf("  first render:              %8.1f ms\n", ms_since(t));

		t = SDL_GetPerformanceCounter();
		if (!forma_font_destroy(font)) { printf("  destroy FAILED\n"); continue; }
		printf("  destroy (rebuild empty):   %8.1f ms\n", ms_since(t));
	}

	/* Два font'а с разными покрытиями в одном окне: один bake на пакет. */
	printf("- multi-font window: TEXT 14 + ICONS 20 (fonts/sharetech.otf + fonts/cascadia.ttf)\n");
	FormaFontDesc descs[2] = {
		{.path = "fonts/sharetech.otf", .size = 14.0f, .ranges = FORMA_FONT_RANGE_TEXT},
		{.path = "fonts/cascadia.ttf", .size = 20.0f, .ranges = FORMA_FONT_RANGE_ICONS}
	};
	FormaFont *fonts[2] = {0};
	g_builds = 0;
	double t = SDL_GetPerformanceCounter();
	if (forma_font_load_many(window, descs, 2, fonts)) {
		printf("  load_many (one bake):      %8.1f ms  (builds=%d)\n", ms_since(t), g_builds);
		atlas_report(window, "combined atlas");
		forma_window_render(window);
	} else {
		printf("  load_many FAILED\n");
	}

	/* set_size: ровно один bake, ни одного per-frame перестроения. */
	if (fonts[0]) {
		g_builds = 0;
		t = SDL_GetPerformanceCounter();
		if (!forma_font_set_size(fonts[0], 22.0f)) printf("  set_size FAILED\n");
		printf("  set_size 14 -> 22:         %8.1f ms  (builds=%d)\n", ms_since(t), g_builds);
		g_builds = 0;
		for (int frame = 0; frame < 5; frame++) forma_window_render(window);
		printf("  5 renders after set_size:  builds=%d (0 = atlas не перестраивается по кадру)\n", g_builds);
	}

	for (size_t i = 0; i < 2; i++) if (fonts[i]) forma_font_destroy(fonts[i]);
	forma_window_destroy(window);
	printf("done\n");
	return 0;
}
