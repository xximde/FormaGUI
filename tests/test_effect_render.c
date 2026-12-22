#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Smoke-тест Gaussian Backdrop: единственная фича rendering без других
 * end-to-end покрытий. Проверяет контракт эффекта (валидация, round-trip,
 * явное снятие) и два реальных render-кадра с активным эффектом: путь
 * маркера -> bridge -> GL blur выполняется в живом контексте, сбой GL
 * деградирует в no-op через blur_failed latch и не должен ронять кадр.
 */
static int test_effect_validation_and_render(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI effect smoke"),
		.width = 400,
		.height = 300
	));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(120.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(24.0f)))
	));
	if (!root || !panel || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, panel)) {
		forma_window_destroy(window);
		return 11;
	}

	forma_window_render(window);
	forma_window_render(window);

	FormaBoxConfig snapshot = {0};
	if (!forma_box_get(panel, &snapshot)) {
		forma_window_destroy(window);
		return 12;
	}
	if (!snapshot.effects.set || snapshot.effects.count != 1 ||
		snapshot.effects.items[0].type != FORMA_EFFECT_GAUSS_BACKDROP ||
		!snapshot.effects.items[0].value.gauss_backdrop.radius.set ||
		snapshot.effects.items[0].value.gauss_backdrop.radius.value != 24.0f) {
		fprintf(stderr, "effect round-trip broken: set=%d count=%zu\n",
			(int)snapshot.effects.set, snapshot.effects.count);
		forma_window_destroy(window);
		return 13;
	}

	/* Недопустимые варианты отклоняются целиком, прежний эффект остаётся. */
	const FormaEffect two_effects[2] = {
		forma_effect_gauss_backdrop(forma_metric(8.0f)),
		forma_effect_gauss_backdrop(forma_metric(8.0f))
	};
	struct {
		FormaEffects effects;
		const char *name;
	} invalid[] = {
		{ (FormaEffects){.items = two_effects, .count = 2, .set = true}, "two effects" },
		{ (FormaEffects){.items = NULL, .count = 1, .set = true}, "items NULL with count" },
		{ forma_effects(forma_effect_gauss_backdrop(forma_metric(65.0f))), "radius over max" },
		{ forma_effects(forma_effect_gauss_backdrop(forma_metric(-1.0f))), "negative radius" },
		{ forma_effects(forma_effect_gauss_backdrop(forma_metric(NAN))), "NaN radius" },
		{ forma_effects(forma_effect_gauss_backdrop(forma_metric(INFINITY))), "inf radius" }
	};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		if (forma_box_set(panel, forma_box_config(.effects = invalid[i].effects))) {
			fprintf(stderr, "invalid effect accepted: %s\n", invalid[i].name);
			forma_window_destroy(window);
			return 14;
		}
	}
	if (!forma_box_get(panel, &snapshot) || snapshot.effects.count != 1) {
		forma_window_destroy(window);
		return 15;
	}

	/* Кадр после каждого отказа остаётся валидным. */
	forma_window_render(window);

	/* Явное снятие: forma_effects_clear() выключает эффект. */
	if (!forma_box_set(panel, forma_box_config(.effects = forma_effects_clear())) ||
		!forma_box_get(panel, &snapshot) ||
		!snapshot.effects.set || snapshot.effects.count != 0) {
		forma_window_destroy(window);
		return 16;
	}
	forma_window_render(window);

	/* Радиус 0 валиден, но эффект выключен. */
	if (!forma_box_set(panel, forma_box_config(
			.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(0.0f))))) ||
		!forma_box_get(panel, &snapshot) || snapshot.effects.count != 0) {
		forma_window_destroy(window);
		return 17;
	}
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/*
 * H02: экстремальная, но валидная геометрия (fixed-размеры и popup bounds
 * принимают любой finite float) не должна вызывать UB float→int: gaussian
 * получает marker bounds за диапазоном int, popup даёт clip_rect за
 * диапазоном int обычному draw-пути. Фикс — сатурация до конверсии.
 */
static int test_extreme_geometry_render(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI effect extreme"),
		.width = 400,
		.height = 300
	));
	if (!window) return 30;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *huge = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(1.0e30f), .size.height = forma_size_fixed(1.0e30f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(24.0f)))
	));
	if (!root || !huge || !forma_window_set_root(window, root) || !forma_widget_add(root, huge)) {
		forma_window_destroy(window);
		return 31;
	}
	forma_window_render(window);
	forma_window_render(window);

	/* Обычный draw-путь (non-effect команды): clip_rect повторяет popup
	 * bounds и проходит через те же конверсии в nuklear_sdl3_gl3.h. */
	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	FormaWidget *content = popup ? forma_popup_get_content(popup) : NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(.text = forma_string("x")));
	if (!popup || !content || !button || !forma_widget_add(content, button) ||
		!forma_popup_set_bounds(popup, 0.0f, 0.0f, 1.0e30f, 1.0e30f) ||
		!forma_popup_open(popup)) {
		forma_window_destroy(window);
		return 32;
	}
	forma_window_render(window);
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_effect_render(int argc, char **argv) {
    (void)argc; (void)argv;
	int status = test_effect_validation_and_render();
	if (status) return status;
	status = test_extreme_geometry_render();
	if (status) { fprintf(stderr, "extreme geometry FAIL %d\n", status); return status; }
	printf("gaussian backdrop effect: OK\n");
	return 0;
}
