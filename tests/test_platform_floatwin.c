/* Этап 2 (FloatWin): платформенный слой спутников и share group.
 * Проверяется: все спутники root в одной GL share group; adopt шрифтов root
 * (равенство atlas size, font_set с handle'ами производителя, дисциплина
 * поколений без разыменования устаревших handle'ов); независимый рендер всех
 * поверхностей (32 устройства); shared image (adopt + идемпотентность +
 * destroy с unadopt); публикации атласа при «скрытом» потребителе (рендер
 * потребителя отсутствует между публикациями); новый потребитель после
 * нескольких публикаций; уничтожение в разном порядке; повторные
 * create/destroy циклы; fault injection глубочайшей точки частичной
 * инициализации (полный rollback, восстановление работы). */
#include <SDL3/SDL.h>
#include <stdio.h>

#include "nuklear/nuklear.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

static const uint32_t LATIN[] = {0x20, 0x7E, 0};

static int render_frame(FormaPlatformWindow *window, const char *label) {
	struct nk_context *ctx = forma_platform_frame_begin(window);
	if (!ctx) return -1;
	if (nk_begin(ctx, label, nk_rect(0, 0, 150, 110), 0)) {
		nk_layout_row_static(ctx, 20, 60, 2);
		nk_button_label(ctx, "btn");
		nk_label(ctx, "s", NK_TEXT_LEFT);
		nk_end(ctx);
	}
	int commands = 0;
	const struct nk_command *cmd = NULL;
	nk_foreach(cmd, ctx) commands++;
	forma_platform_frame_end(window);
	CHECK(forma_platform_gl_error_check(window));
	return commands;
}

static bool satellite_fail_hook(void) { return true; }

int main(void) {
	CHECK(forma_platform_runtime_start());

	FormaPlatformWindow *root = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = "fw-root"));
	CHECK(root != NULL);

	/* --- 1: 32 спутника, все в одной share group -------------------------- */
	enum { SATS = 32 };
	FormaPlatformWindow *sats[SATS] = {0};
	char title[32];
	for (int i = 0; i < SATS; i++) {
		snprintf(title, sizeof(title), "fw-s%02d", i);
		sats[i] = forma_platform_window_create_satellite(root,
			forma_window_config(.width = 160, .height = 120, .title = title));
		CHECK(sats[i] != NULL);
		CHECK(forma_platform_same_share_group(root, sats[i]));
	}
	for (int i = 0; i < SATS; i++)
		for (int j = i + 1; j < SATS; j++)
			CHECK(forma_platform_same_share_group(sats[i], sats[j]));

	/* --- 2: default-bake атласа при создании согласован в группе ----------- */
	{
		int rw = 0, rh = 0, sw = 0, sh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh) && rw > 0 && rh > 0);
		CHECK(forma_platform_font_atlas_size(sats[0], &sw, &sh));
		CHECK(sw == rw && sh == rh);
	}

	/* --- 3: независимый рендер всех поверхностей --------------------------- */
	for (int f = 0; f < 3; f++) {
		CHECK(render_frame(root, "root") > 0);
		for (int i = 0; i < SATS; i++)
			CHECK(render_frame(sats[i], "sat") > 0);
	}

	/* --- 4: общий atlas: rebuild root, adopt спутниками, font_set --------- */
	FormaPlatformFont *fonts[1] = {0};
	FormaPlatformFontConfig cfg = {.path = "fonts/text.ttf", .size = 13.0f,
		.glyphs = FORMA_FONT_GLYPHS_TEXT, .ranges = LATIN};
	CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
	CHECK(forma_platform_font_nuklear(fonts[0]) != NULL);
	{
		int rw = 0, rh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(rw > 0 && rh > 0);
		for (int i = 0; i < SATS; i++) {
			int sw = 0, sh = 0;
			CHECK(forma_platform_font_atlas_size(sats[i], &sw, &sh));
			CHECK(sw == rw && sh == rh);
			CHECK(forma_platform_font_set(sats[i], fonts[0]));
		}
	}
	CHECK(forma_platform_font_set(root, fonts[0]));

	/* --- 5: дисциплина поколений: handle прошлого массива отклоняется ----- */
	{
		FormaPlatformFont *stale = fonts[0];     /* указатель старого массива */
		CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
		CHECK(stale != fonts[0]);
		CHECK(forma_platform_font_set(root, fonts[0]));
		/* отказ по членству без разыменования освобождённого массива */
		CHECK(forma_platform_font_set(root, stale) == false);
		CHECK(forma_platform_font_set(sats[0], stale) == false);
		for (int i = 0; i < SATS; i++)
			CHECK(forma_platform_font_set(sats[i], fonts[0]));
	}

	/* --- 6: shared image: load на root, adopt, отрисовка, destroy --------- */
	{
		FormaPlatformImage *img =
			forma_platform_image_load(root, "demos/assets/studio_image.png");
		CHECK(img != NULL);
		CHECK(forma_platform_image_adopt(sats[0], img));
		CHECK(forma_platform_image_adopt(sats[0], img));   /* идемпотент */
		CHECK(forma_platform_image_adopt(sats[1], img));
		struct nk_context *ctx = forma_platform_frame_begin(sats[0]);
		CHECK(ctx != NULL);
		if (nk_begin(ctx, "img", nk_rect(0, 0, 150, 110), 0)) {
			nk_layout_row_static(ctx, 32, 32, 1);
			nk_image(ctx, *forma_platform_image_nuklear(img));
			nk_end(ctx);
		}
		forma_platform_frame_end(sats[0]);
		forma_platform_image_destroy(root, img);
		CHECK(render_frame(sats[0], "sat") > 0);
		CHECK(render_frame(sats[1], "sat") > 0);
	}

	/* --- 7: публикации атласа при «скрытом» потребителе --------------------- */
	{
		CHECK(render_frame(sats[2], "sat") > 0);   /* потребитель активен */
		for (int i = 0; i < 3; i++)
			CHECK(forma_platform_fonts_rebuild(root, &cfg, fonts, 1));
		int rw = 0, rh = 0, sw = 0, sh = 0;
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(forma_platform_font_atlas_size(sats[2], &sw, &sh));
		CHECK(sw == rw && sh == rh);               /* re-adopt без рендера */
		CHECK(render_frame(sats[2], "sat") > 0);   /* восстановление */
	}

	/* --- 8: новый потребитель после нескольких публикаций ------------------ */
	{
		FormaPlatformWindow *late = forma_platform_window_create_satellite(root,
			forma_window_config(.width = 160, .height = 120, .title = "fw-late"));
		CHECK(late != NULL);
		int lw = 0, lh = 0, rw = 0, rh = 0;
		CHECK(forma_platform_font_atlas_size(late, &lw, &lh));
		CHECK(forma_platform_font_atlas_size(root, &rw, &rh));
		CHECK(lw == rw && lh == rh);               /* adopt при создании */
		CHECK(forma_platform_font_set(late, fonts[0]));
		CHECK(render_frame(late, "sat") > 0);
		forma_platform_window_destroy(late);
	}

	/* --- 9: уничтожение в разном порядке ------------------------------------ */
	{
		forma_platform_window_destroy(sats[5]);
		sats[5] = NULL;                            /* reverse loop skips it */
		CHECK(render_frame(root, "root") > 0);
		CHECK(render_frame(sats[6], "sat") > 0);
		/* обратный порядок, root последним */
		for (int i = SATS - 1; i >= 0; i--)
			if (sats[i]) forma_platform_window_destroy(sats[i]);
		CHECK(render_frame(root, "root") > 0);
		forma_platform_window_destroy(root);
	}

	/* --- 10: повторные create/destroy циклы --------------------------------- */
	for (int round = 0; round < 3; round++) {
		FormaPlatformWindow *r = forma_platform_window_create(
			forma_window_config(.width = 320, .height = 240, .title = "fw-r"));
		CHECK(r != NULL);
		FormaPlatformWindow *a = forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = "fw-ra"));
		CHECK(a != NULL);
		CHECK(forma_platform_same_share_group(r, a));
		CHECK(render_frame(r, "root") > 0);
		CHECK(render_frame(a, "sat") > 0);
		forma_platform_window_destroy(a);
		CHECK(render_frame(r, "root") > 0);
		forma_platform_window_destroy(r);
	}

	/* --- 11: fault injection глубочайшей точки частичной инициализации ----- */
	{
		FormaPlatformWindow *r = forma_platform_window_create(
			forma_window_config(.width = 320, .height = 240, .title = "fw-f"));
		CHECK(r != NULL);
		forma_platform_satellite_init_fail_hook = satellite_fail_hook;
		CHECK(forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = "fw-fx")) == NULL);
		forma_platform_satellite_init_fail_hook = NULL;
		CHECK(render_frame(r, "root") > 0);
		FormaPlatformWindow *a = forma_platform_window_create_satellite(r,
			forma_window_config(.width = 160, .height = 120, .title = "fw-fy"));
		CHECK(a != NULL);
		CHECK(render_frame(r, "root") > 0);
		CHECK(render_frame(a, "sat") > 0);
		forma_platform_window_destroy(a);
		forma_platform_window_destroy(r);
	}

	forma_platform_runtime_stop();
	printf("test_platform_floatwin: PASS\n");
	return 0;
}
