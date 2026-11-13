#include <stddef.h>

#include <forma/forma.h>

/*
 * C++20-потребитель SDK: проверяет компилируемость и линковку полной
 * C++-поверхности публичного API — config-фабрики (&static_cast<const T&>),
 * forma_effects/FormaTempArray, FUI-узлы и FUI_CHILDREN — против
 * Shared/Static вариантов установленного пакета.
 *
 * Окно не создаётся: тест проверяет сборку и запуск потребителя, а не
 * runtime-графику; детерминированность важнее покрытия.
 *
 * Временные объекты макросов живут до конца полного выражения — все
 * обращения к .items/.children выполняются в том же выражении, где
 * временные ещё живы; скопированные значения (count) читаются и после.
 */

namespace {

bool check_config_macros() {
	const FormaWindowConfig *wc = forma_window_config(
		.title = "cpp", .width = 1280, .height = 720, .resizable = true);
	if (!wc || wc->width != 1280 || !wc->title) return false;

	const FormaBoxConfig *bc = forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fill(), .height = forma_size_fixed(64.0f),
		.spacing = forma_metric(8.0f));
	if (!bc) return false;

	const FormaInputConfig *ic = forma_input_config(
		.text = "hello", .placeholder = "ph",
		.width = forma_size_fill(), .height = forma_size_fixed(40.0f));
	if (!ic || !ic->text) return false;

	const FormaConstraints *constraints = forma_constraints(
		.min_width = forma_metric(10.0f), .max_width = forma_metric(100.0f));
	if (!constraints) return false;

	return true;
}

bool check_effects_macro() {
	/* forma_effects возвращает FormaEffects по значению; items указывает в
	 * временный FormaTempArray, живущий до конца полного выражения. */
	const FormaEffects effects = forma_effects(
		forma_effect_gauss_backdrop(forma_metric(8.0f)));
	if (effects.count != 1 || !effects.items) return false;
	if (effects.items->type != FORMA_EFFECT_GAUSS_BACKDROP) return false;

	const FormaEffects cleared = forma_effects_clear();
	if (cleared.count != 0 || !cleared.set) return false;
	return true;
}

bool check_fui_macros() {
	/* C++ не имеет compound literals: компонент задаётся именованным
	 * const-объектом (обычный паттерн FUI_COMPONENT — static const). */
	static const FormaUIComponent k_component = {NULL, NULL};
	const FormaUINode *root = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.width = forma_size_fill(), .height = forma_size_fill()),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(.text = "Hello")),
			FUI_INPUT(.input = forma_input_config(
				.text = "", .width = forma_size_fill(),
				.height = forma_size_fixed(40.0f))),
			FUI_COMPONENT(&k_component)));
	if (!root || root->kind != FORMA_UI_BOX) return false;
	if (!root->children || root->children->count != 3) return false;

	const FormaUINode *single = FUI_LABEL(
		.label = forma_label_config(.text = "Solo"),
		.pos_x = forma_pos_center(0.5f), .weight = 1.0f, .margin = 2.0f);
	if (!single || single->kind != FORMA_UI_LABEL) return false;
	return true;
}

}  // namespace

int main() {
	if (forma_version() != FORMA_VERSION) return 1;
	if (!forma_version_string()) return 2;
	if (!check_config_macros()) return 3;
	if (!check_effects_macro()) return 4;
	if (!check_fui_macros()) return 5;
	return 0;
}
