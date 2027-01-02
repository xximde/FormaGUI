/* AL-09: единая политика disabled-визуала.
 *
 * До исправления dimming расходился по виджетам: checkbox/switch давили
 * alpha (полупрозрачность, вид зависит от фона под элементом), slider
 * давил RGB (alpha нетронута), button шёл через nk_widget_disable_begin
 * (RGB x NK_WIDGET_DISABLED_FACTOR), spinner не приглушался вовсе.
 * Единая политика — forma_nuklear_disabled(): RGB x 0.5, alpha сохраняется.
 *
 * Q2: nk_color несёт линейный float, поэтому «вдвое темнее» означает
 * умножение ЛИНЕЙНОГО света на 0.5 (раньше множились sRGB-байты).
 * Проверка: headless-кадр через vtable enter() на Forma-скоупе окна
 * (паттерн test_switch_geometry), в конфиге виджета задаётся явный цвет фона
 * forma_color_rgb(100,100,100,255); disabled-кадр обязан дать
 * 0.5*srgb_decode(100/255) в RGB (≈ sRGB 71) и alpha 1.0.
 *
 * usage: test_widget_disabled_dim
 * exit: 0 = pass, >0 = число упавших проверок
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/scope/forma_scope.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define EPS 0.01f

static FormaColor BASE;
static float EXPECT_DIM_R, EXPECT_DIM_G, EXPECT_DIM_B;
static float EXPECT_ALPHA = 1.0f;

/* RD-06: тот же кусочный sRGB-перенос в двойной точности, что и в
 * forma_color.c / nuklear.h — ожидание считается по формуле, а не пином. */
static double srgb_decode_byte(int b) {
	double c = (double)b / 255.0;
	return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static void test_colors_init(void) {
	BASE = forma_color_rgb(100, 100, 100);
	EXPECT_DIM_R = (float)srgb_decode_byte(100) * 0.5f;
	EXPECT_DIM_G = EXPECT_DIM_R;
	EXPECT_DIM_B = EXPECT_DIM_R;
}

/* Headless-кадр на Forma-скоупе окна (K1): носитель открывает forma_scope_open,
 * а не nk_begin по имени, - enter() получает canvas активного Forma-скоупа. */
static bool draw_frame(FormaWindow *window, struct nk_context *nk, FormaWidget *widget,
	float w, float h, FormaScope *scope) {
	bool padding_pushed, group_pushed;
	if (!nk) return false;
	nk_clear(nk);
	padding_pushed = nk_style_push_vec2(nk, &nk->style.window.padding, nk_vec2(0.0f, 0.0f));
	group_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(0.0f, 0.0f));
	if (!forma_scope_open(window, nk, scope, 0.0f, 0.0f, w + 30.0f, h + 30.0f,
		FORMA_SCOPE_NO_STRIP)) {
		if (group_pushed) nk_style_pop_vec2(nk);
		if (padding_pushed) nk_style_pop_vec2(nk);
		return false;
	}
	nk_layout_space_begin(nk, NK_STATIC, h + 30.0f, 1);
	nk_layout_space_push(nk, nk_rect(10.0f, 10.0f, w, h));
	widget->klass->enter(widget, nk);
	nk_layout_space_end(nk);
	forma_scope_close(window, nk, scope);
	if (group_pushed) nk_style_pop_vec2(nk);
	if (padding_pushed) nk_style_pop_vec2(nk);
	return true;
}

/* Ищет RECT_FILLED заданного размера и проверяет цвет: RGB вдвое темнее
 * BASE в линейном свете, alpha полностью сохранена (не полупрозрачность). */
static int check_dim_rect(struct nk_context *nk, const char *tag, float w, float h) {
	const struct nk_command *cmd;
	int found = 0, fails = 0;
	nk_foreach(cmd, nk) {
		if (cmd->type != NK_COMMAND_RECT_FILLED) continue;
		const struct nk_command_rect_filled *r = (const struct nk_command_rect_filled *)cmd;
		if (fabsf(r->w - w) > EPS || fabsf(r->h - h) > EPS) continue;
		found++;
		/* Линейный RGB x 0.5 (Q2): 0.5*srgb_decode(100/255) ≈ 0.063719. */
		if (fabsf(r->color.r - EXPECT_DIM_R) > 1e-6f ||
			fabsf(r->color.g - EXPECT_DIM_G) > 1e-6f ||
			fabsf(r->color.b - EXPECT_DIM_B) > 1e-6f) {
			printf("disabled-dim: FAIL %s rgb=(%.7f,%.7f,%.7f) expected (%.7f,%.7f,%.7f)\n",
				tag, r->color.r, r->color.g, r->color.b,
				EXPECT_DIM_R, EXPECT_DIM_G, EXPECT_DIM_B);
			fails++;
		}
		/* alpha сохранена: 1.0, а не 0.5 (старая alpha-политика). */
		if (r->color.a != EXPECT_ALPHA) {
			printf("disabled-dim: FAIL %s alpha=%.7f expected %.7f (RGB policy, alpha intact)\n",
				tag, r->color.a, EXPECT_ALPHA);
			fails++;
		}
	}
	if (found == 0) {
		printf("disabled-dim: FAIL %s rect %gx%g not found\n", tag, w, h);
		fails++;
	}
	return fails;
}

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI disabled dim AL-09"), .width = 300, .height = 300
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static int scenario_switch(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL switch window\n"); return 1; }
	FormaWidget *sw = forma_switch_create(window, forma_switch_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!sw || !forma_widget_add(forma_window_get_root(window), sw)) {
		printf("disabled-dim: FAIL switch create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScope scope;
	memset(&scope, 0, sizeof(scope));
	if (!draw_frame(window, nk, sw, 100.0f, 24.0f, &scope)) { printf("disabled-dim: FAIL switch frame\n"); forma_window_destroy(window); return 1; }
	int fails = check_dim_rect(nk, "switch track 100x24", 100.0f, 24.0f);
	(void)forma_scope_dispose(window, nk, &scope);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK switch (track RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_checkbox(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL checkbox window\n"); return 1; }
	FormaWidget *cb = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!cb || !forma_widget_add(forma_window_get_root(window), cb)) {
		printf("disabled-dim: FAIL checkbox create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScope scope;
	memset(&scope, 0, sizeof(scope));
	if (!draw_frame(window, nk, cb, 100.0f, 24.0f, &scope)) { printf("disabled-dim: FAIL checkbox frame\n"); forma_window_destroy(window); return 1; }
	/* Control 18x18 (default indicator_size), центрирован по вертикали. */
	int fails = check_dim_rect(nk, "checkbox control 18x18", 18.0f, 18.0f);
	(void)forma_scope_dispose(window, nk, &scope);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK checkbox (control RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_slider(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL slider window\n"); return 1; }
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(24.0f),
		.background = BASE, .track_height = forma_metric(8.0f), .disabled = forma_bool(true)
	));
	if (!slider || !forma_widget_add(forma_window_get_root(window), slider)) {
		printf("disabled-dim: FAIL slider create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScope scope;
	memset(&scope, 0, sizeof(scope));
	if (!draw_frame(window, nk, slider, 100.0f, 24.0f, &scope)) { printf("disabled-dim: FAIL slider frame\n"); forma_window_destroy(window); return 1; }
	/* Track инсеттирован на полthumb с каждого конца: (100 - 16) x 8. */
	int fails = check_dim_rect(nk, "slider track 84x8", 84.0f, 8.0f);
	(void)forma_scope_dispose(window, nk, &scope);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK slider (track RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_spinner(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL spinner window\n"); return 1; }
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!spinner || !forma_widget_add(forma_window_get_root(window), spinner)) {
		printf("disabled-dim: FAIL spinner create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	FormaScope scope;
	memset(&scope, 0, sizeof(scope));
	if (!draw_frame(window, nk, spinner, 100.0f, 24.0f, &scope)) { printf("disabled-dim: FAIL spinner frame\n"); forma_window_destroy(window); return 1; }
	int fails = check_dim_rect(nk, "spinner background 100x24", 100.0f, 24.0f);
	(void)forma_scope_dispose(window, nk, &scope);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK spinner (background RGB dimmed, alpha intact)\n");
	return fails;
}

int forma_test_entry_test_widget_disabled_dim(int argc, char **argv) {
    (void)argc; (void)argv;
	int fails = 0;
	test_colors_init();
	fails += scenario_switch();
	fails += scenario_checkbox();
	fails += scenario_slider();
	fails += scenario_spinner();
	if (fails == 0) printf("test_widget_disabled_dim: PASS\n");
	else printf("test_widget_disabled_dim: %d FAIL(s)\n", fails);
	return fails;
}
