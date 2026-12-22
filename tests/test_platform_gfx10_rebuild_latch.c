/*
 * GFX-10: детерминированный отказ DPI-перепечения атласа не должен
 * превращать каждый кадр в полную перепечку. Фикс — латч по шкале:
 * первая неудача останавливает ретраи той же шкалы (следующие кадры —
 * no-op по font-ветке, геометрия при этом продолжает обновляться),
 * смена шкалы даёт ровно одну новую попытку, одна ERROR-запись на латч.
 *
 * Наблюдение — счётчик попыток через существующий шов
 * forma_platform_fonts_build_hook (срабатывает внутри build на каждой
 * попытке) и шов отказа forma_platform_fonts_build_fail_hook (valit bake
 * до GL-шагов, прежнее поколение остаётся живым). FORMA_UI_SCALE читается
 * live, поэтому SDL_setenv имитирует смену DPI (тот же приём, что
 * test_floatwin_dpi).
 *
 * Проверяется: 3 кадра под отказом на шкале 1.5 — ровно 1 попытка;
 * ERROR/CAT_RENDER в diag-курсоре на латч; масштаб поверхности обновляется
 * под латчем; новая шкала 2.0 — ровно 1 новая попытка и одна новая запись;
 * снятие отказа — попытка успешна и латч сброшен; в установившемся
 * состоянии перепечёт нет.
 */
#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

extern void (*forma_platform_fonts_build_hook)(void);
extern bool (*forma_platform_fonts_build_fail_hook)(void);

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx10_rebuild_latch: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

#define SETENV(name, value) do { if (SDL_setenv_unsafe((name), (value), 1) != 0) { \
	printf("test_platform_gfx10_rebuild_latch: FAIL setenv %s=%s (line %d)\n", name, value, __LINE__); \
	return __LINE__; \
} } while (0)

static int build_count;
static void hook_count(void) { build_count++; }
static bool hook_fail(void) { return true; }

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (label) forma_widget_add(box, label);
	return box;
}

static int pump_err(FormaWindow *window, int frames) {
	for (int i = 0; i < frames; i++) {
		forma_window_wait_event(window, 50);
		forma_window_render(window);
	}
	return forma_platform_gl_error_check(window->platform);
}

static int expect_render_error(void) {
	FormaDiagError err;
	if (!forma_diag_error_last(&err)) return 0;
	if (err.record.category != FORMA_DIAG_CAT_RENDER) return 0;
	if (err.record.kind != FORMA_DIAG_KIND_ERROR) return 0;
	forma_diag_error_clear();
	return 1;
}

int forma_test_entry_test_platform_gfx10_rebuild_latch(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	SETENV("FORMA_UI_SCALE", "1.0");

	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx10 root")));
	CHECK(root != NULL);
	FormaFont *font = forma_font_load(root, "fonts/sharetech.otf", 18.0f);
	CHECK(font != NULL);
	CHECK(panel(root, "R") != NULL);
	forma_window_show(root);
	CHECK(pump_err(root, 2));
	forma_diag_error_clear();

	forma_platform_fonts_build_hook = hook_count;
	forma_platform_fonts_build_fail_hook = hook_fail;
	build_count = 0;

	/* Отказ на 1.5: одна попытка на три кадра, не ретрай каждый кадр. */
	SETENV("FORMA_UI_SCALE", "1.5");
	CHECK(pump_err(root, 3));
	CHECK(build_count == 1);
	CHECK(expect_render_error());

	/* Под латчем геометрия обновляется: масштаб поверхности достиг цели. */
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 1.5f) < 0.001f);

	/* Новая шкала под тем же отказом: ровно одна новая попытка + запись. */
	SETENV("FORMA_UI_SCALE", "2.0");
	CHECK(pump_err(root, 2));
	CHECK(build_count == 2);
	CHECK(expect_render_error());
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 2.0f) < 0.001f);

	/* Снятие отказа сам по себе латч не снимает (тот же исход детерминирован);
	 * новая шкала даёт новую попытку — теперь успешную, она сбрасывает латч. */
	forma_platform_fonts_build_fail_hook = NULL;
	SETENV("FORMA_UI_SCALE", "1.5");
	CHECK(pump_err(root, 1));
	CHECK(build_count == 3);
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 1.5f) < 0.001f);

	/* Установившееся состояние на 1.5: перепечёт нет. */
	CHECK(pump_err(root, 3));
	CHECK(build_count == 3);

	/* Возврат к baseline — одна плановая перепечка, успех. */
	SETENV("FORMA_UI_SCALE", "1.0");
	CHECK(pump_err(root, 2));
	CHECK(build_count == 4);
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 1.0f) < 0.001f);

	forma_platform_fonts_build_hook = NULL;
	forma_window_destroy(root);
	printf("test_platform_gfx10_rebuild_latch: PASS\n");
	return 0;
}
