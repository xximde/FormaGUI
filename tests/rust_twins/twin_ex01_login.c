/*
 * twin_ex01_login.c — C-двойник примера 01 (форма входа «Andromeda»).
 *
 * Повторяет ровно ту же последовательность вызовов ядра, что и
 * rust/examples/ex01_login.rs: forma_window_create -> forma_font_load +
 * forma_window_set_font -> forma_ui_build (декларативно, Fui-макросы) ->
 * forma_label_create + forma_widget_add -> 3 кадра -> forma_window_find_widget ->
 * forma_input_get / forma_label_get -> forma_input_set -> forma_widget_get_bounds
 * -> forma_window_request_close -> forma_window_destroy.
 *
 * Окно не показывается (сборка forma_test_shared создаёт окна скрытыми),
 * нативные диалоги не поднимаются, foreground не меняется.
 *
 * Сборка (из корня репозитория):
 *   gcc twin_ex01_login.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex01_login.exe
 * Запуск: PATH должен содержать каталог с forma_test_shared.dll; FORMA_FONTS_DIR — каталог
 * шрифтов ядра (тот же контракт, что у Rust-примера).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — sign in"),
		.width = 420,
		.height = 320,
		.min_width = 320,
		.min_height = 240,
		.resizable = forma_bool(true),
		.root_color = forma_color_hex("#0b1020")));
	if (!win) {
		fprintf(stderr, "forma_window_create отказал\n");
		return 1;
	}

	/* Шрифт — до сборки дерева: форма входа печатает font_size. */
	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) {
			fprintf(stderr, "forma_window_set_font отказал\n");
			return 1;
		}
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);
	}

	FormaWidget *root_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(20.0f),
		.spacing = forma_spacing(10.0f),
		.justify = FORMA_JUSTIFY_START,
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.name = forma_string("headline"), .text = forma_string("Andromeda"), .font_size = forma_metric(22.0f)),
			FuiInput(.name = forma_string("login"), .placeholder = forma_string("login"),
				.max_length = forma_count(32),
				.border = forma_border(forma_color_rgb((uint8_t)70, (uint8_t)90, (uint8_t)140), forma_metric(1.0f)),
				.rounding = forma_rounding(6.0f)),
			FuiInput(.name = forma_string("secret"), .placeholder = forma_string("password"),
				.filter = FORMA_INPUT_FILTER_ASCII, .read_only = forma_bool(false),
				.rounding = forma_rounding(6.0f)),
			FuiButton(.name = forma_string("signin"), .text = forma_string("Sign in"),
				.size.width = forma_size_fill(),
				.background = forma_color_rgb((uint8_t)40, (uint8_t)120, (uint8_t)255),
				.rounding = forma_rounding(8.0f)))));
	if (built.error != FORMA_UI_OK) {
		fprintf(stderr, "forma_ui_build отказал: %s\n", forma_ui_error_name(built.error));
		return 1;
	}

	/* Императивная часть: строка статуса в тот же корень. */
	FormaWidget *status = forma_label_create(win, &(FormaLabelConfig){
		.name = forma_string("status"),
		.text = forma_string("credentials required"),
		.text_color = forma_color_hex("#ffb86b")});
	if (!status || !forma_widget_add(root_slot, status)) {
		fprintf(stderr, "forma_label_create / forma_widget_add отказали\n");
		return 1;
	}

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	FormaWidget *signin = forma_window_find_widget(win, "signin");
	FormaWidget *login = forma_window_find_widget(win, "login");
	if (!signin || !login || !status) {
		fprintf(stderr, "дескрипторы не резолвятся\n");
		return 1;
	}
	/* Императивно созданному виджету тоже можно дать имя и найти его тем же
	 * вызовом — тот же контракт, что у window.widget("status") в Rust. */
	if (forma_window_find_widget(win, "status") != status) {
		fprintf(stderr, "forma_window_find_widget(status) не совпал с дескриптором\n");
		return 1;
	}

	FormaInputConfig login_cfg = {0};
	if (!forma_input_get(login, &login_cfg) || !login_cfg.placeholder.set
		|| strcmp(login_cfg.placeholder.value, "login") != 0) {
		fprintf(stderr, "forma_input_get: placeholder прочитан не тот\n");
		return 1;
	}
	FormaLabelConfig status_cfg = {0};
	if (!forma_label_get(status, &status_cfg) || strcmp(status_cfg.text.value, "credentials required") != 0) {
		fprintf(stderr, "forma_label_get: текст прочитан не тот\n");
		return 1;
	}

	if (!forma_input_set(login, &(FormaInputConfig){ .text = forma_string("cmdr@andromeda") })) {
		fprintf(stderr, "forma_input_set отказал\n");
		return 1;
	}
	FormaInputConfig filled = {0};
	if (!forma_input_get(login, &filled) || strcmp(filled.text.value, "cmdr@andromeda") != 0) {
		fprintf(stderr, "forma_input_get после set: текст не обновился\n");
		return 1;
	}

	FormaRect bounds;
	if (!forma_widget_get_bounds(signin, &bounds)) {
		fprintf(stderr, "forma_widget_get_bounds отказал\n");
		return 1;
	}
	printf("[ok] signin bounds = %fx%f @ %g,%g\n", bounds.width, bounds.height, bounds.x, bounds.y);
	if (!(bounds.width > 100.0f)) {
		fprintf(stderr, "Fill не сработал: %f\n", bounds.width);
		return 1;
	}

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex01_login\n");
	return 0;
}
