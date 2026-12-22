#include <stdio.h>

#include <forma/forma.h>
#include "platform/platform.h"
#include "core/window/forma_window_internal.h"
#include "core/resources/forma_font_internal.h"

/*
 * P11: пакетная загрузка fonts и поколенная валидация platform handles.
 *
 * forma_font_load_many обязана перестраивать atlas один раз на пакет
 * (последовательные forma_font_load перестраивают на каждый font), быть
 * транзакционной при отказе (пакет либо целиком, либо ничего) и
 * формировать handles, валидные только для текущего поколения набора:
 * handle прежнего поколения отклоняется forma_platform_font_set.
 *
 * Наблюдаемость — forma_platform_fonts_build_hook (счёт попыток build).
 */

extern void (*forma_platform_fonts_build_hook)(void);

static int g_builds;

static void hook_count(void) { g_builds++; }

static int font_count(FormaWindow *window) {
	int n = 0;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) n++;
	return n;
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return NULL; }
	return window;
}

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

/* ---------- 1. Пакет против последовательной загрузки ---------- */

static int test_batch_vs_sequential(void) {
	/* Последовательная: 3 fonts - 3 перестроения. */
	FormaWindow *sequential = test_window("P11 sequential");
	if (!sequential) return 1;
	FormaWidget *seq_root = test_root(sequential);
	if (!seq_root) { forma_window_destroy(sequential); return 2; }

	g_builds = 0;
	FormaFont *a = forma_font_load(sequential, "fonts/sharetech.otf", 14.0f);
	FormaFont *b = forma_font_load(sequential, "fonts/sharetech.otf", 16.0f);
	FormaFont *c = forma_font_load_glyphs(sequential, "fonts/sharetech.otf", 20.0f, FORMA_FONT_GLYPHS_ICONS);
	if (!a || !b || !c) { forma_window_destroy(sequential); return 3; }
	if (g_builds != 3) {
		fprintf(stderr, "sequential builds=%d\n", g_builds);
		forma_window_destroy(sequential);
		return 4;
	}
	forma_window_render(sequential);
	forma_window_destroy(sequential);

	/* Пакетная: те же 3 fonts - одно перестроение. */
	FormaWindow *window = test_window("P11 batch");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }

	/* test_window уже загрузил один font: фиксируем точку отсчёта. */
	g_builds = 0;
	FormaFontDesc descs[3] = {
		{.path = "fonts/sharetech.otf", .size = 14.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/sharetech.otf", .size = 16.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/sharetech.otf", .size = 20.0f, .glyphs = FORMA_FONT_GLYPHS_ICONS}
	};
	FormaFont *fonts[3] = {0};
	if (!forma_font_load_many(window, descs, 3, fonts)) { forma_window_destroy(window); return 6; }
	if (g_builds != 1) {
		fprintf(stderr, "batch builds=%d\n", g_builds);
		forma_window_destroy(window);
		return 7;
	}
	for (int i = 0; i < 3; i++) {
		if (!fonts[i] || fonts[i]->window != window ||
			!forma_platform_font_set(window->platform, fonts[i]->platform)) {
			fprintf(stderr, "batch font %d unusable\n", i);
			forma_window_destroy(window);
			return 8;
		}
	}
	forma_window_render(window);
	if (font_count(window) != 4) { forma_window_destroy(window); return 10; }

	/* set после успешной загрузки принял последний handle - вернуть дефолт. */
	if (!forma_platform_font_set(window->platform, NULL)) { forma_window_destroy(window); return 11; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Транзакционность пакета при отказе build ---------- */

static int test_batch_rollback(void) {
	FormaWindow *window = test_window("P11 batch rollback");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	if (font_count(window) != 1) { forma_window_destroy(window); return 3; }

	g_builds = 0;
	FormaFontDesc descs[3] = {
		{.path = "fonts/sharetech.otf", .size = 12.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/missing_font.ttf", .size = 14.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/sharetech.otf", .size = 16.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT}
	};
	FormaFont *fonts[3] = {0};
	if (forma_font_load_many(window, descs, 3, fonts)) { forma_window_destroy(window); return 4; }
	if (g_builds != 1) { forma_window_destroy(window); return 5; }
	/* Откат: ни один font пакета не остался, ранее загруженный жив. */
	if (font_count(window) != 1) { forma_window_destroy(window); return 6; }
	forma_window_render(window);

	/* Нулевой пакет и невалидные дескрипторы не трогают окно. */
	if (!forma_font_load_many(window, descs, 0, fonts)) { forma_window_destroy(window); return 8; }
	if (forma_font_load_many(window, descs, 3, NULL)) { forma_window_destroy(window); return 8; }
	FormaFontDesc bad_size = {.path = "fonts/sharetech.otf", .size = -1.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT};
	if (forma_font_load_many(window, &bad_size, 1, fonts)) { forma_window_destroy(window); return 9; }
	FormaFontDesc bad_glyphs = {.path = "fonts/sharetech.otf", .size = 12.0f, .glyphs = (FormaFontGlyphs)7};
	if (forma_font_load_many(window, &bad_glyphs, 1, fonts)) { forma_window_destroy(window); return 9; }
	if (font_count(window) != 1) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Уничтожение активного font: поколения обновляются ----------
 *
 * Destroy не печёт атлас синхронно: перестроение откладывается до ближайшего
 * кадра, поэтому до render прежнее поколение atlas (включая запись удалённого
 * font) остаётся применимым, после render handles прежнего поколения
 * отклоняются проверкой поколения. */
static int test_destroy_active_font(void) {
	FormaWindow *window = test_window("P11 destroy active");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }

	FormaFontDesc descs[2] = {
		{.path = "fonts/sharetech.otf", .size = 14.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT},
		{.path = "fonts/sharetech.otf", .size = 18.0f, .glyphs = FORMA_FONT_GLYPHS_TEXT}
	};
	FormaFont *fonts[2] = {0};
	if (!forma_font_load_many(window, descs, 2, fonts)) { forma_window_destroy(window); return 3; }
	if (!forma_window_set_font(window, fonts[1])) { forma_window_destroy(window); return 4; }

	/* Handle до перестроения: после кадра с отложенным rebuild отклоняется. */
	FormaPlatformFont *stale_a = fonts[0]->platform;
	FormaPlatformFont *stale_b = fonts[1]->platform;

	if (!forma_font_destroy(fonts[1])) { forma_window_destroy(window); return 5; }
	if (forma_window_get_font(window)) { forma_window_destroy(window); return 6; }
	if (font_count(window) != 2) { forma_window_destroy(window); return 7; }

	/* До кадра атлас не менялся: живые записи прежнего поколения принимаются. */
	if (!forma_platform_font_set(window->platform, stale_a)) { forma_window_destroy(window); return 8; }
	if (!forma_platform_font_set(window->platform, NULL)) { forma_window_destroy(window); return 8; }
	forma_window_render(window); /* отложенный rebuild: 2 -> 1 font в атласе */

	if (forma_platform_font_set(window->platform, stale_a)) { forma_window_destroy(window); return 8; }
	if (forma_platform_font_set(window->platform, stale_b)) { forma_window_destroy(window); return 8; }
	if (!forma_platform_font_set(window->platform, fonts[0]->platform)) { forma_window_destroy(window); return 9; }
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Перекрёстные окна ---------- */
/* Пропущено: FormaGUI поддерживает единственное нативное окно приложения
 * (forma_platform_window_create), второго окна публичный API не даёт.
 * Отказ чужих window-handles покрыт проверкой членства в forma_platform_font_set. */

int forma_test_entry_test_font_batch(int argc, char **argv) {
    (void)argc; (void)argv;
	forma_platform_fonts_build_hook = hook_count;

	int rc = test_batch_vs_sequential();
	if (rc) { fprintf(stderr, "font batch FAIL %d (batch_vs_sequential)\n", rc); return rc; }
	rc = test_batch_rollback();
	if (rc) { fprintf(stderr, "font batch FAIL %d (batch_rollback)\n", rc); return 100 + rc; }
	rc = test_destroy_active_font();
	if (rc) { fprintf(stderr, "font batch FAIL %d (destroy_active_font)\n", rc); return 200 + rc; }

	puts("OK font batch: one atlas rebuild per batch, transactional rollback keeps prior fonts live, stale-generation handles rejected by generation check");
	return 0;
}
