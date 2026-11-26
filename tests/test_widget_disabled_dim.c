/* AL-09: единая политика disabled-визуала.
 *
 * До исправления dimming расходился по виджетам: checkbox/switch давили
 * alpha (полупрозрачность, вид зависит от фона под элементом), slider
 * давил RGB (alpha нетронута), button шёл через nk_widget_disable_begin
 * (RGB x NK_WIDGET_DISABLED_FACTOR), spinner не приглушался вовсе.
 * Единая политика — forma_nuklear_disabled(): RGB x 0.5, alpha сохраняется.
 *
 * Проверка: headless-кадр через vtable enter() (паттерн
 * test_switch_geometry), в конфиге виджета задаётся явный цвет фона
 * forma_rgb(100,100,100,255); disabled-кадр обязан дать 50,50,50,255.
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
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define EPS 0.01f

static const FormaColor BASE = {100, 100, 100, 255, true};

static float probe_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)height; (void)text;
	return (float)len * 7.0f;
}

static bool draw_frame(struct nk_context *nk, FormaWidget *widget, float w, float h) {
	static struct nk_user_font font;
	memset(nk, 0, sizeof(*nk));
	nk_init_default(nk, 0);
	font.height = 13.0f;
	font.width = probe_font_width;
	nk->style.font = &font;
	nk->style.window.background = nk_rgba(0, 0, 0, 0);
	nk->style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
	nk->style.window.padding = nk_vec2(0.0f, 0.0f);
	nk->style.window.group_padding = nk_vec2(0.0f, 0.0f);
	if (!nk_begin(nk, "probe", nk_rect(0.0f, 0.0f, w + 30.0f, h + 30.0f),
		NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
		nk_free(nk);
		return false;
	}
	nk_layout_space_begin(nk, NK_STATIC, h + 30.0f, 1);
	nk_layout_space_push(nk, nk_rect(10.0f, 10.0f, w, h));
	widget->klass->enter(widget, nk);
	nk_layout_space_end(nk);
	nk_end(nk);
	return true;
}

/* Ищет RECT_FILLED заданного размера и проверяет цвет: RGB вдвое темнее
 * BASE, alpha полностью сохранена (не полупрозрачность). */
static int check_dim_rect(struct nk_context *nk, const char *tag, float w, float h) {
	const struct nk_command *cmd;
	int found = 0, fails = 0;
	nk_foreach(cmd, nk) {
		if (cmd->type != NK_COMMAND_RECT_FILLED) continue;
		const struct nk_command_rect_filled *r = (const struct nk_command_rect_filled *)cmd;
		if (fabsf((float)r->w - w) > EPS || fabsf((float)r->h - h) > EPS) continue;
		found++;
		/* RGB x 0.5: 100 -> 50. */
		if (r->color.r != 50 || r->color.g != 50 || r->color.b != 50) {
			printf("disabled-dim: FAIL %s rgb=(%u,%u,%u) expected (50,50,50)\n",
				tag, r->color.r, r->color.g, r->color.b);
			fails++;
		}
		/* alpha сохранена: 255, а не 127 (старая alpha-политика). */
		if (r->color.a != 255) {
			printf("disabled-dim: FAIL %s alpha=%u expected 255 (RGB policy, alpha intact)\n", tag, r->color.a);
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
		.title = "FormaGUI disabled dim AL-09", .width = 300, .height = 300
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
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
		.width = forma_size_fixed(100.0f), .height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!sw || !forma_widget_add(forma_window_get_root(window), sw)) {
		printf("disabled-dim: FAIL switch create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, sw, 100.0f, 24.0f)) { printf("disabled-dim: FAIL switch frame\n"); forma_window_destroy(window); return 1; }
	int fails = check_dim_rect(&nk, "switch track 100x24", 100.0f, 24.0f);
	nk_free(&nk);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK switch (track RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_checkbox(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL checkbox window\n"); return 1; }
	FormaWidget *cb = forma_checkbox_create(window, forma_checkbox_config(
		.width = forma_size_fixed(100.0f), .height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!cb || !forma_widget_add(forma_window_get_root(window), cb)) {
		printf("disabled-dim: FAIL checkbox create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, cb, 100.0f, 24.0f)) { printf("disabled-dim: FAIL checkbox frame\n"); forma_window_destroy(window); return 1; }
	/* Control 18x18 (default indicator_size), центрирован по вертикали. */
	int fails = check_dim_rect(&nk, "checkbox control 18x18", 18.0f, 18.0f);
	nk_free(&nk);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK checkbox (control RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_slider(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL slider window\n"); return 1; }
	FormaWidget *slider = forma_slider_create(window, forma_slider_config(
		.width = forma_size_fixed(100.0f), .height = forma_size_fixed(24.0f),
		.background = BASE, .track_height = forma_metric(8.0f), .disabled = forma_bool(true)
	));
	if (!slider || !forma_widget_add(forma_window_get_root(window), slider)) {
		printf("disabled-dim: FAIL slider create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, slider, 100.0f, 24.0f)) { printf("disabled-dim: FAIL slider frame\n"); forma_window_destroy(window); return 1; }
	/* Track инсеттирован на полthumb с каждого конца: (100 - 16) x 8. */
	int fails = check_dim_rect(&nk, "slider track 84x8", 84.0f, 8.0f);
	nk_free(&nk);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK slider (track RGB dimmed, alpha intact)\n");
	return fails;
}

static int scenario_spinner(void) {
	FormaWindow *window = test_window();
	if (!window) { printf("disabled-dim: FAIL spinner window\n"); return 1; }
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.width = forma_size_fixed(100.0f), .height = forma_size_fixed(24.0f),
		.background = BASE, .disabled = forma_bool(true)
	));
	if (!spinner || !forma_widget_add(forma_window_get_root(window), spinner)) {
		printf("disabled-dim: FAIL spinner create\n");
		forma_window_destroy(window);
		return 1;
	}
	struct nk_context nk;
	if (!draw_frame(&nk, spinner, 100.0f, 24.0f)) { printf("disabled-dim: FAIL spinner frame\n"); forma_window_destroy(window); return 1; }
	int fails = check_dim_rect(&nk, "spinner background 100x24", 100.0f, 24.0f);
	nk_free(&nk);
	forma_window_destroy(window);
	if (fails == 0) printf("disabled-dim: OK spinner (background RGB dimmed, alpha intact)\n");
	return fails;
}

int main(void) {
	int fails = 0;
	fails += scenario_switch();
	fails += scenario_checkbox();
	fails += scenario_slider();
	fails += scenario_spinner();
	if (fails == 0) printf("test_widget_disabled_dim: PASS\n");
	else printf("test_widget_disabled_dim: %d FAIL(s)\n", fails);
	return fails;
}
