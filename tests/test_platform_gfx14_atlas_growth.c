/*
 * GFX-14: отказ упаковки глифа шире фиксированных ширин атласа {512,1024}
 * валил весь bake (непере-пробуемые ширины; ceiling coverage-наборов).
 * Фикс в nk_font_bake_pack: неполный pack повторяется на удвоенной ширине
 * до потолка 4096; итоговая высота — pow2 от фактической.
 *
 * Репродуктор — моноширинный Share Tech Mono, диапазон из одной 'M'
 * (U+004D) при растровом размере, где ink-прямоглильник гарантированно
 * шире 1024 (3000px): до фикса rebuild возвращал false, теперь — успешен
 * с шириной атласа 2048 (forma_platform_font_atlas_size).
 *
 * Дополнительно: второй rebuild на малом размере 18 возвращает атлас к
 * типичной ширине (проверка, что рост — на перепечку, а не залипание).
 */
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx14_atlas_growth: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

/* Плоский список пар [first,last,...] с терминатором 0 (формат nk_rune). */
static const uint32_t range_m[] = { 0x4Du, 0x4Du, 0x00u };

static int rebuild_atlas(FormaPlatformWindow *platform, float size, int *aw, int *ah) {
	FormaPlatformFontConfig cfg = {
		.path = "fonts/sharetech.otf",
		.size = size,
		.glyphs = FORMA_FONT_GLYPHS_TEXT,
		.ranges = range_m,
	};
	FormaPlatformFont *handles[1];
	if (!forma_platform_fonts_rebuild(platform, &cfg, handles, 1)) return 0;
	if (!handles[0]) return 0;
	return forma_platform_font_atlas_size(platform, aw, ah);
}

int forma_test_entry_test_platform_gfx14_atlas_growth(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);

	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx14 growth")));
	CHECK(root != NULL);
	FormaWidget *box = forma_box_create(root, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(box != NULL);
	CHECK(forma_window_set_root(root, box));

	/* Гигантский моноширинный глиф: ink rect > 1024 -> рост ширины. */
	int aw = 0, ah = 0;
	CHECK(rebuild_atlas(root->platform, 3000.0f, &aw, &ah));
	printf("test_platform_gfx14_atlas_growth: giant atlas %dx%d\n", aw, ah);
	CHECK(aw == 2048);        /* фиксированный потолок {512,1024} пройден */
	CHECK(ah >= 2048 && (ah & (ah - 1)) == 0); /* pow2 высота достаточна */
	CHECK(forma_platform_gl_error_check(root->platform));

	/* Кадры с печатным виджетом на новом поколении (атлас живёт в группе). */
	FormaWidget *label = forma_label_create(root, forma_label_config(
		.text = forma_string("M"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	CHECK(label != NULL);
	CHECK(forma_widget_add(box, label));
	forma_window_show(root);
	for (int i = 0; i < 2; i++) {
		forma_window_wait_event(root, 50);
		forma_window_render(root);
	}
	CHECK(forma_platform_gl_error_check(root->platform));
	CHECK(forma_platform_font_atlas_size(root->platform, &aw, &ah) && aw == 2048);

	/* Малый набор: перепечка возвращается к обычной ширине (не залипла). */
	int sw = 0, sh = 0;
	CHECK(rebuild_atlas(root->platform, 18.0f, &sw, &sh));
	printf("test_platform_gfx14_atlas_growth: small atlas %dx%d\n", sw, sh);
	CHECK(sw == 512 || sw == 1024);

	forma_window_destroy(root);
	printf("test_platform_gfx14_atlas_growth: PASS\n");
	return 0;
}
