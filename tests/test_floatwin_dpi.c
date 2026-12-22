/*
 * Этап 7 (FloatWin): per-surface DPI спутника. FORMA_UI_SCALE читается
 * live на каждый вызов масштаба, поэтому SDL_setenv в середине прогона
 * имитирует смену DPI: масштаб спутника разморожен (этап 2 замораживал
 * его от root), приватный набор шрифтов спутника пере-печётся в масштабе
 * его поверхности (stash-путь routed на приватные слоты устройства,
 * слоты группы не трогаются — handles root остаются живыми), логический
 * размер set_size пере-применяется ядром каскада (floatwin_applied_scale).
 *
 * Проверяется переход 1.0 -> 1.5 -> 1.0: масштаб поверхности, нативный
 * размер (lround(логический x масштаб)), логический размер 200x80,
 * доставка RESIZED, перепечёт атласов (build-hook: root + минимум один
 * спутниковый приватный набор). set_font публичным handle root на
 * спутнике маппится по индексу в приватный набор (text рисуется из
 * собственного атласа спутника, картинки root продолжают приходить через
 * публикацию группы — каждый кадр рендерится, крэш/ассерт = провал).
 *
 * Ограничение среды (честно): FORMA_UI_SCALE — process-global, действует
 * на ВСЕ окна, поэтому расхождение масштабов спутник != root на одной
 * машине невоспроизводимо; проверяется поведение спутника при смене
 * его собственного масштаба. Per-monitor расхождение (satellite != root)
 * кодом поддержано (каждое окно читает свой SDL_GetWindowDisplayScale),
 * но на однодисплейной среде не проверяется.
 */
#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"

extern void (*forma_platform_fonts_build_hook)(void);

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_floatwin_dpi: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

/* SDL_setenv_unsafe: 0 = успех, -1 = отказ (проверяется на равенство). */
#define SETENV(name, value) do { if (SDL_setenv_unsafe((name), (value), 1) != 0) { \
	printf("test_floatwin_dpi: FAIL setenv %s=%s (line %d)\n", name, value, __LINE__); \
	return __LINE__; \
} } while (0)

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

/* Дамп причины отказа test_window: без него CI-лог даёт только
 * "root != NULL" — причина остаётся в diag-журнале умершего процесса.
 * CI (X11+llvmpipe) стоит на деградированном teardown-пути, здесь важен
 * каждый reason. */
static void fail_dump(const char *stage, const char *title) {
	char text[512];
	size_t described = forma_diag_error_describe(text, sizeof text);
	printf("test_floatwin_dpi: %s failed for '%s'\n", stage, title);
	printf("test_floatwin_dpi: diag last error: %s\n",
		described ? text : "(none)");
	forma_diag_print(stdout);
	printf("test_floatwin_dpi: SDL_GetError: %s\n", SDL_GetError());
}

static FormaWindow *test_window(const char *title) {
	SDL_ClearError();
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600));
	if (!window) {
		fail_dump("forma_window_create", title);
		return NULL;
	}
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) {
		fail_dump("forma_font_load", title);
		forma_window_destroy(window);
		return NULL;
	}
	if (!forma_window_set_font(window, font)) {
		fail_dump("forma_window_set_font", title);
		forma_window_destroy(window);
		return NULL;
	}
	/* Инструментированная сборка создаёт окна SDL-скрытыми при core
	 * hidden=false: show() был бы no-op. hide() синхронизирует core с
	 * нативной, последующий show() выполняет реальный переход видимости. */
	forma_window_hide(window);
	return window;
}

static void dpi_pump(FormaWindow *root, int frames) {
	for (int i = 0; i < frames; i++) {
		forma_window_wait_event(root, 50);
		forma_window_render(root);
	}
}

/* Качает каскад до достижения нативного размера спутника (или исчерпание). */
static bool dpi_settle_size(FormaWindow *root, FormaWindow *sat, int w, int h, int max_frames) {
	for (int i = 0; i < max_frames; i++) {
		int nw = 0, nh = 0;
		if (forma_platform_window_size(sat->platform, &nw, &nh) && nw == w && nh == h)
			return true;
		forma_window_wait_event(root, 50);
		forma_window_render(root);
	}
	int nw = 0, nh = 0;
	return forma_platform_window_size(sat->platform, &nw, &nh) && nw == w && nh == h;
}

static int resized_count = 0;
static void test_on_resized(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	resized_count++;
}

static int build_count = 0;
static void test_hook_count(void) {
	build_count++;
}

/* --- Переход 1.0 -> 1.5 -> 1.0 --------------------------------------------- */

static int test_dpi_transition(void) {
	/* Пин масштаба ДО создания окон: baseline детерминирован независимо
	 * от DPI хоста. */
	SETENV("FORMA_UI_SCALE", "1.0");

	FormaWindow *root = test_window("dpi root");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);

	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 200, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	CHECK(forma_window_on(sat, FORMA_EVENT_WINDOW_RESIZED, test_on_resized, NULL) != 0);
	forma_window_show(root);
	forma_window_show(sat);
	CHECK(forma_floatwin_set_size(sat, 200, 80));
	CHECK(dpi_settle_size(root, sat, 200, 80, 16));
	dpi_pump(root, 3);

	/* Baseline: масштаб 1.0, нативный и логический размер 200x80. */
	CHECK(fabsf(forma_platform_window_scale(sat->platform) - 1.0f) < 0.001f);
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 1.0f) < 0.001f);
	float lw = 0.0f, lh = 0.0f;
	CHECK(forma_platform_window_logical_size(sat->platform, &lw, &lh));
	CHECK(fabsf(lw - 200.0f) < 0.01f && fabsf(lh - 80.0f) < 0.01f);
	resized_count = 0;

	/* Переход 1.5: приватный набор спутника и root пере-пекутся,
	 * логический размер пере-применяется в масштабе новой поверхности. */
	forma_platform_fonts_build_hook = test_hook_count;
	build_count = 0;
	SETENV("FORMA_UI_SCALE", "1.5");
	CHECK(dpi_settle_size(root, sat, 300, 120, 16));
	dpi_pump(root, 3);

	CHECK(fabsf(forma_platform_window_scale(sat->platform) - 1.5f) < 0.001f);
	CHECK(fabsf(forma_platform_window_scale(root->platform) - 1.5f) < 0.001f);
	int nw = 0, nh = 0;
	CHECK(forma_platform_window_size(sat->platform, &nw, &nh));
	CHECK(nw == 300 && nh == 120);
	CHECK(forma_platform_window_logical_size(sat->platform, &lw, &lh));
	CHECK(fabsf(lw - 200.0f) < 0.01f && fabsf(lh - 80.0f) < 0.01f);
	/* RESIZED доставлен спутнику при пере-применении размера. */
	CHECK(resized_count >= 1);
	/* Перепечёт атласов: root-набор + минимум один приватный набор
	 * спутника (порядок frame_begin root/спутника даёт 2-4 сборки). */
	CHECK(build_count >= 2);

	/* set_font публичным handle root: индекс-маппинг в приватный набор
	 * спутника (handle нового поколения root, спутник пере-adopt'нут
	 * синхронно в root-rebuild). */
	FormaFont *font24 = forma_font_load(root, "fonts/sharetech.otf", 24.0f);
	CHECK(font24 != NULL);
	CHECK(build_count >= 4);
	CHECK(forma_window_set_font(sat, font24));
	dpi_pump(root, 3);

	/* Возврат 1.0: размер и масштаб восстановлены. */
	resized_count = 0;
	SETENV("FORMA_UI_SCALE", "1.0");
	CHECK(dpi_settle_size(root, sat, 200, 80, 16));
	dpi_pump(root, 3);

	CHECK(fabsf(forma_platform_window_scale(sat->platform) - 1.0f) < 0.001f);
	CHECK(forma_platform_window_size(sat->platform, &nw, &nh));
	CHECK(nw == 200 && nh == 80);
	CHECK(forma_platform_window_logical_size(sat->platform, &lw, &lh));
	CHECK(fabsf(lw - 200.0f) < 0.01f && fabsf(lh - 80.0f) < 0.01f);
	CHECK(resized_count >= 1);

	forma_platform_fonts_build_hook = NULL;
	SETENV("FORMA_UI_SCALE", "");

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- Отказоустойчивость override: мусорные значения игнорируются ------------ */

static int test_dpi_env_garbage(void) {
	FormaWindow *root = test_window("dpi garbage");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 200, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	forma_window_show(root);
	forma_window_show(sat);
	dpi_pump(root, 3);

	float base_scale = forma_platform_window_scale(sat->platform);
	CHECK(base_scale > 0.0f);

	/* Неположительное/мусорное значение override игнорируется целиком:
	 * масштаб остаётся прежним, кадровый цикл не падает. */
	SETENV("FORMA_UI_SCALE", "abc");
	dpi_pump(root, 3);
	CHECK(fabsf(forma_platform_window_scale(sat->platform) - base_scale) < 0.001f);
	SETENV("FORMA_UI_SCALE", "-2");
	dpi_pump(root, 3);
	CHECK(fabsf(forma_platform_window_scale(sat->platform) - base_scale) < 0.001f);

	SETENV("FORMA_UI_SCALE", "");
	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

int forma_test_entry_test_floatwin_dpi(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	/* Реальная видимость окон без активации (фокус не крадётся). */
	SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");

	int failed = 0;
	failed += test_dpi_transition();
	failed += test_dpi_env_garbage();
	if (failed) {
		printf("test_floatwin_dpi: FAILED (%d)\n", failed);
		return 1;
	}
	printf("test_floatwin_dpi: PASS\n");
	return 0;
}
