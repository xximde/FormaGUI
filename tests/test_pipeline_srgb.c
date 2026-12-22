/*
 * RD-08 (R03 этап 5): единый линейный pipeline — белая проверка по рецепту.
 *
 * Рецепт (§5.2): nk_rgb(188,188,188) с альфой 128 поверх белого. VS
 * декодирует rgb в линейный свет (188/255 -> 0.5027), альфа НЕ декодируется
 * (128/255 = 0.50196), blend premul over в линейном свете:
 * 0.50196*0.5027 + 0.49804*1.0 = 0.7504 linear. Запись в sRGB-кадровый
 * буфер кодирует HW: encode(0.7504) = 224.68 -> 225. Ожидание 225 (допуск
 * ±1 на HW-округление), вне плашки — 255 (encode(decode(255))).
 *
 * Проверяется:
 *  1) основной путь (щуп sRGB пройден): рецепт 225, фон 255;
 *  2) форс-фоллбек (шов forma_platform_pipeline_force_linear_fallback):
 *     тот же рецепт через 16F-кадр + encode-blit — 225±1, журнал содержит
 *     INFO PIPELINE_LINEAR_FALLBACK (97) один раз на окно.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/* Тестовые швы объявляются в тестах (конвенция forma_platform_test_pre_swap_hook). */
extern void (*forma_platform_test_pre_swap_hook)(FormaPlatformWindow *window);
extern bool (*forma_platform_pipeline_force_linear_fallback)(void);

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_pipeline_srgb: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static unsigned char *g_pixels;
static size_t g_capacity;
static int g_w, g_h;
static bool g_captured;

static void pre_swap_probe(FormaPlatformWindow *window) {
	int w = 0, h = 0;
	SDL_Window *handle = (SDL_Window *)forma_platform_test_window_handle(window);
	if (!handle || !SDL_GetWindowSizeInPixels(handle, &w, &h) || w <= 0 || h <= 0) return;
	size_t need = (size_t)w * (size_t)h * 4;
	if (need > g_capacity) {
		free(g_pixels);
		g_pixels = malloc(need);
		if (!g_pixels) { g_capacity = 0; return; }
		g_capacity = need;
	}
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_PACK_ROW_LENGTH, 0);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g_pixels);
	if (glGetError() != GL_NO_ERROR) return;
	g_w = w;
	g_h = h;
	g_captured = true;
}

static int capture_frame(FormaWindow *window) {
	forma_platform_test_pre_swap_hook = pre_swap_probe;
	g_captured = false;
	forma_window_render(window);
	forma_platform_test_pre_swap_hook = NULL;
	CHECK(g_captured);
	return 0;
}

static unsigned char probe_pixel(int x, int y) {
	return g_pixels[((size_t)y * g_w + x) * 4];
}

static int probe_alpha(int x, int y) {
	return g_pixels[((size_t)y * g_w + x) * 4 + 3];
}

/* Рецепт: root — белый fill/fill, ребёнок 160x120 — rgb(188,188,188)@128. */
static int build_recipe(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgb(255, 255, 255)));
	CHECK(root != NULL);
	FormaWidget *patch = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(160.0f), .size.height = forma_size_fixed(120.0f),
		.background = forma_color_rgba(188, 188, 188, 128)));
	CHECK(patch != NULL);
	CHECK(forma_widget_add(root, patch));
	CHECK(forma_window_set_root(window, root));
	return 0;
}

/* Ребёнок центрируется в fill-контейнере: зона плашки [80..240)x[120..240),
 * центр (160,180); фон — угол (40,40). Центры зон без AA-краёв. */
static int check_recipe_bytes(const char *label) {
	int rc = 0;
	unsigned char patch = probe_pixel(160, 180);
	unsigned char bg = probe_pixel(40, 40);
	int patch_a = probe_alpha(80, 60);
	printf("test_pipeline_srgb: %s patch=%d bg=%d alpha=%d\n", label, patch, bg, patch_a);
	if (patch < 224 || patch > 226) {
		printf("test_pipeline_srgb: FAIL %s patch %d outside 224..226 (encode(0.7504)=225)\n", label, patch);
		rc |= 1;
	}
	if (bg != 255) {
		printf("test_pipeline_srgb: FAIL %s bg %d != 255 (encode(decode(255)))\n", label, bg);
		rc |= 2;
	}
	if (patch_a != 255) {
		printf("test_pipeline_srgb: FAIL %s alpha %d != 255 (opaque window)\n", label, patch_a);
		rc |= 4;
	}
	return rc;
}

static int test_primary_recipe(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("rd08 recipe"), .width = 320, .height = 240));
	CHECK(window != NULL);
	CHECK(build_recipe(window) == 0);
	for (int i = 0; i < 3; i++) forma_window_render(window);
	CHECK(capture_frame(window) == 0);
	int rc = check_recipe_bytes("primary");
	/* Стабильность: тот же результат на повторном кадре. */
	CHECK(capture_frame(window) == 0);
	rc |= check_recipe_bytes("primary repeat");
	forma_window_destroy(window);
	return rc;
}

static bool records_reason_is_fallback(const FormaDiagRecord *r) {
	return r->reason == FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK &&
	       r->kind == FORMA_DIAG_KIND_INFO;
}

static size_t count_fallback_records(void) {
	static FormaDiagRecord recs[512];
	size_t n = forma_diag_journal_snapshot(recs, 512);
	size_t found = 0;
	for (size_t i = 0; i < n; i++) {
		if (records_reason_is_fallback(&recs[i])) found++;
	}
	return found;
}

static bool formafallback_true(void) {
	printf("test_pipeline_srgb: force hook CALLED\n");
	return true;
}

static int test_forced_fallback_recipe(void) {
	/* Полный уровень журнала: INFO-запись фоллбека проходит фильтр. */
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_platform_pipeline_force_linear_fallback = formafallback_true;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("rd08 fallback"), .width = 320, .height = 240));
	forma_platform_pipeline_force_linear_fallback = NULL;
	CHECK(window != NULL);
	CHECK(build_recipe(window) == 0);
	for (int i = 0; i < 3; i++) forma_window_render(window);
	CHECK(capture_frame(window) == 0);
	int rc = check_recipe_bytes("fallback");
	/* INFO-запись одна на окно: второй кадр не добавляет новую. */
	size_t after_first = count_fallback_records();
	CHECK(after_first >= 1);
	CHECK(capture_frame(window) == 0);
	rc |= check_recipe_bytes("fallback repeat");
	CHECK(count_fallback_records() == after_first);
	forma_window_destroy(window);
	return rc;
}

int forma_test_entry_test_pipeline_srgb(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);
	int rc = test_primary_recipe();
	if (!rc) rc = test_forced_fallback_recipe();
	free(g_pixels);
	if (rc) return rc;
	printf("test_pipeline_srgb: PASS\n");
	return 0;
}
