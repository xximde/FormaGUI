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
		.title = "FormaGUI effect smoke",
		.width = 400,
		.height = 300
	));
	if (!window) return 10;

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f)
	));
	FormaWidget *panel = forma_box_create(window, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fixed(200.0f), .height = forma_size_fixed(120.0f),
		.padding = forma_metric(0.0f), .spacing = forma_metric(0.0f),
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

int main(void) {
	int status = test_effect_validation_and_render();
	if (status) return status;
	printf("gaussian backdrop effect: OK\n");
	return 0;
}
