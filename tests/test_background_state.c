/*
 * Регрессия фонов (этап E1): unset background — допустимое состояние.
 *
 * До исправления commit каждого составного widget безусловно вызывал
 * forma_widget_set_background(state.background); после
 * forma_widget_clear_background состояние содержало unset-цвет, и любой
 * частичный set падал целиком ("повторный commit unset-background").
 *
 * Контракт для Checkbox, Switch, Slider, ProgressBar, Spinner:
 *  - частичный set без background после clear проходит и не трогает фон;
 *  - set с явным background устанавливает его;
 *  - отклонённый set (невалидные ограничения) сохраняет предыдущий фон;
 *  - clear сохраняется после последующих set;
 *  - кадр отрисовки с unset-фоном проходит без ошибок.
 */
#include <stdio.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static bool test_color_eq(FormaColor a, FormaColor b) {
	return a.set == b.set && a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

typedef bool (*FormaTestSetFn)(FormaWidget *widget);

static const FormaColor TEST_MARKED = {10, 20, 30, 255, true};
static const FormaColor TEST_EXPLICIT = {1, 2, 3, 255, true};

static int background_scenario(const char *tag, FormaWidget *widget,
	FormaTestSetFn partial_set, FormaTestSetFn background_set, FormaTestSetFn invalid_set) {
	if (!widget) {
		fprintf(stderr, "%s: create failed\n", tag);
		return 1;
	}
	if (!forma_widget_set_background(widget, TEST_MARKED) ||
		!test_color_eq(widget->background, TEST_MARKED)) {
		fprintf(stderr, "%s: set_background\n", tag);
		return 2;
	}
	if (!forma_widget_clear_background(widget) || forma_color_is_set(widget->background)) {
		fprintf(stderr, "%s: clear_background\n", tag);
		return 3;
	}

	/* Регрессия: частичный set после clear обязан пройти и сохранить unset. */
	if (!partial_set(widget) || forma_color_is_set(widget->background)) {
		fprintf(stderr, "%s: partial set after clear (unset-commit failure)\n", tag);
		return 4;
	}
	if (!background_set(widget) || !test_color_eq(widget->background, TEST_EXPLICIT)) {
		fprintf(stderr, "%s: set with explicit background\n", tag);
		return 5;
	}

	/* Отклонённый set сохраняет предыдущее валидное состояние. */
	if (invalid_set(widget) || !test_color_eq(widget->background, TEST_EXPLICIT)) {
		fprintf(stderr, "%s: invalid set must fail and keep background\n", tag);
		return 6;
	}

	/* Clear сохраняется после последующего частичного set. */
	if (!forma_widget_clear_background(widget) || !partial_set(widget) ||
		forma_color_is_set(widget->background)) {
		fprintf(stderr, "%s: clear persists after partial set\n", tag);
		return 7;
	}
	return 0;
}

/* ---------- Адаптеры set для каждого widget ---------- */

static bool checkbox_partial(FormaWidget *w) {
	return forma_checkbox_set(w, forma_checkbox_config(.radius = forma_metric(6.0f)));
}
static bool checkbox_background(FormaWidget *w) {
	return forma_checkbox_set(w, forma_checkbox_config(.background = TEST_EXPLICIT));
}
static bool checkbox_invalid(FormaWidget *w) {
	return forma_checkbox_set(w, forma_checkbox_config(
		.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f)));
}

static bool switch_partial(FormaWidget *w) {
	return forma_switch_set(w, forma_switch_config(.radius = forma_metric(6.0f)));
}
static bool switch_background(FormaWidget *w) {
	return forma_switch_set(w, forma_switch_config(.background = TEST_EXPLICIT));
}
static bool switch_invalid(FormaWidget *w) {
	return forma_switch_set(w, forma_switch_config(
		.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f)));
}

static bool slider_partial(FormaWidget *w) {
	return forma_slider_set(w, forma_slider_config(.radius = forma_metric(6.0f)));
}
static bool slider_background(FormaWidget *w) {
	return forma_slider_set(w, forma_slider_config(.background = TEST_EXPLICIT));
}
static bool slider_invalid(FormaWidget *w) {
	return forma_slider_set(w, forma_slider_config(
		.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f)));
}

static bool progress_partial(FormaWidget *w) {
	return forma_progress_set(w, forma_progress_config(.radius = forma_metric(6.0f)));
}
static bool progress_background(FormaWidget *w) {
	return forma_progress_set(w, forma_progress_config(.background = TEST_EXPLICIT));
}
static bool progress_invalid(FormaWidget *w) {
	return forma_progress_set(w, forma_progress_config(
		.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f)));
}

static bool spinner_partial(FormaWidget *w) {
	return forma_spinner_set(w, forma_spinner_config(.radius = forma_metric(6.0f)));
}
static bool spinner_background(FormaWidget *w) {
	return forma_spinner_set(w, forma_spinner_config(.background = TEST_EXPLICIT));
}
static bool spinner_invalid(FormaWidget *w) {
	return forma_spinner_set(w, forma_spinner_config(
		.min_width = forma_metric(100.0f), .max_width = forma_metric(50.0f)));
}

int main(void) {
	int code;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "FormaGUI backgrounds", .width = 400, .height = 300
	));
	if (!window) return 90;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return 91;
	}

	/* Сценарии на автономных widget: set работает до присоединения к дереву. */
	if ((code = background_scenario("checkbox", forma_checkbox_create(window, NULL),
		checkbox_partial, checkbox_background, checkbox_invalid)) != 0) {
		forma_window_destroy(window);
		return code;
	}
	if ((code = background_scenario("switch", forma_switch_create(window, NULL),
		switch_partial, switch_background, switch_invalid)) != 0) {
		forma_window_destroy(window);
		return code;
	}
	if ((code = background_scenario("slider", forma_slider_create(window, NULL),
		slider_partial, slider_background, slider_invalid)) != 0) {
		forma_window_destroy(window);
		return code;
	}
	if ((code = background_scenario("progress", forma_progress_create(window, NULL),
		progress_partial, progress_background, progress_invalid)) != 0) {
		forma_window_destroy(window);
		return code;
	}
	if ((code = background_scenario("spinner", forma_spinner_create(window, NULL),
		spinner_partial, spinner_background, spinner_invalid)) != 0) {
		forma_window_destroy(window);
		return code;
	}

	/* Кадр отрисовки: все пять widget с unset-фоном в дереве. */
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *checkbox = forma_checkbox_create(window, NULL);
	FormaWidget *sw = forma_switch_create(window, NULL);
	FormaWidget *slider = forma_slider_create(window, NULL);
	FormaWidget *progress = forma_progress_create(window, NULL);
	FormaWidget *spinner = forma_spinner_create(window, NULL);
	if (!root || !checkbox || !sw || !slider || !progress || !spinner ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, checkbox) || !forma_widget_add(root, sw) ||
		!forma_widget_add(root, slider) || !forma_widget_add(root, progress) ||
		!forma_widget_add(root, spinner)) {
		forma_window_destroy(window);
		return 92;
	}
	forma_window_render(window);
	forma_window_render(window);

	forma_window_destroy(window);
	printf("background state: OK\n");
	return 0;
}
