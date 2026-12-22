#include <stdio.h>

#include <forma/forma.h>

/*
 * D13 (SONUS): пустые config-макросы обязаны соответствовать строгому
 * C17. До фикса forma_popup_config()/forma_tray_config() без аргументов
 * раскрывались в compound literal с {} - недопустимыми до C23; под
 * -Werror=pedantic это отказ компиляции. Фикс: ведущий designated-член
 * forma_reserved, поэтому раскрытие всегда непустое (trailing comma
 * валиден в C17).
 *
 * Проверка выполняется самой компиляцией: цель собирается со strict
 * -std=c17 и -Werror=pedantic (см. tests/CMakeLists.txt). Рантайм-часть
 * подтверждает, что дефолт раскрытия эквивалентен нулевой конфигурации.
 */

int main(void) {
	/* Пустые вызовы: единственный сценарий, ловившийся педаком. */
	const FormaPopupConfig *empty_popup = forma_popup_config();
	const FormaTrayConfig *empty_tray = forma_tray_config();
	if (empty_popup->modal.value || empty_popup->close_on_outside_click.value || empty_popup->close_on_escape.value) return 1;
	if (empty_tray->icon_path.value || empty_tray->tooltip.value || empty_tray->entries || empty_tray->entry_count) return 2;

	/* Смешанное designated-использование не пересекается с sentinel. */
	const FormaPopupConfig *full_popup = forma_popup_config(.modal = forma_bool(true), .close_on_escape = forma_bool(true));
	if (!full_popup->modal.value || !full_popup->close_on_escape.value || full_popup->close_on_outside_click.value) return 3;
	const FormaTrayConfig *full_tray = forma_tray_config(.tooltip = forma_string("t"));
	if (!full_tray->tooltip.value || full_tray->icon_path.value || full_tray->entry_count) return 4;

	/* --- FUI-11 (SONUS): безаргументные FUI_<kind>() — строгий C17 ---------
	 * До фикса раскрытие давало {} (compound literal), недопустимый до C23;
	 * под -Werror=pedantic это отказ компиляции. Основной контроль — сама
	 * компиляция цели; ниже — точечные рантайм-проверки дефолтов. */
	const FormaUINode *nb = FuiBox();
	const FormaUINode *nl = FuiLabel();
	if (nb->kind != FORMA_UI_BOX || !nb->box) return 5;
	if (nl->kind != FORMA_UI_LABEL || !nl->label) return 6;
	if (nb->box->children || nb->box->out || nb->box->name.value || nb->box->events) return 7;
	if (nl->label->text.value || nl->label->children || nl->label->out) return 8;
	const FormaUINode *zero_nodes[] = {
		FuiBox(), FuiFloat(), FuiLabel(), FuiButton(), FuiInput(),
		FuiCheckbox(), FuiSwitch(), FuiSlider(), FuiSpinner(),
		FuiProgress(), FuiImage(), FuiSeparator(), FuiRecycler(),
	};
	for (unsigned i = 0; i < sizeof(zero_nodes) / sizeof(zero_nodes[0]); ++i)
		if (!zero_nodes[i]) return 9;

	/* --- FUI-31 (SONUS): пустой FuiChildren() ---------------------------
	 * Раньше FUI_CHILDREN() раскрывался в пустой инициализатор списка и
	 * давал count из пустого {} — недопустимо до C23 и смысловой мусор.
	 * Теперь: явный NULL-терминатор, count = 0. FuiChildren —
	 * дизайнатор-инжектор .children, поэтому контракт читается через
	 * собранный узел (node->box->children), а не присваиванием переменной. */
	const FormaUINode *empty_node = FuiBox(FuiChildren());
	if (!empty_node->box->children || empty_node->box->children->count != 0) return 10;
	/* Явный NULL-элемент сохраняется: это материал для ERR_NULL на обходе,
	 * а не терминатор — count обязан его учитывать. */
	const FormaUINode *one_null_node = FuiBox(FuiChildren(NULL));
	if (one_null_node->box->children->count != 1 ||
		one_null_node->box->children->items[0] != NULL) return 11;
	const FormaUINode *two_node = FuiBox(FuiChildren(
		FuiLabel(.text = forma_string("a")), FuiBox(.name = forma_string("b"))));
	if (two_node->box->children->count != 2 ||
		!two_node->box->children->items[0] ||
		!two_node->box->children->items[1]) return 12;
	/* Инжектор .children и ручная сборка FormaUIChildren дают тот же
	 * результат: children-структура остаётся публичной (бенчмарки, тесты
	 * циклов собирают её вручную). */
	{
		static const FormaUINode manual_child;
		static const FormaUINode *const manual_items[] = {&manual_child};
		static const FormaUIChildren manual = {.items = manual_items, .count = 1};
		const FormaUINode *with_children = FuiBox(.children = &manual);
		if (!with_children->box->children ||
			with_children->box->children->count != 1) return 13;
	}

	/* --- D13-инвентарь (5b): все imperative config-макросы и forma_constraints
	 * без аргументов. До фиксации пустой __VA_ARGS__ давал {} — отказ строгого
	 * C17 (тот же класс, что popup/tray/FUI). Основной контроль — сама
	 * компиляция цели; ниже — дефолты раскрытия и designated-совместимость. */
	const void *zero_configs[] = {
		forma_window_config(), forma_box_config(), forma_float_config(),
		forma_label_config(), forma_button_config(), forma_input_config(),
		forma_checkbox_config(), forma_switch_config(), forma_slider_config(),
		forma_spinner_config(), forma_progress_config(), forma_image_config(),
		forma_separator_config(), forma_recycler_config(), forma_floatwin_config(),
		forma_file_dialog_config(), forma_constraints(),
	};
	for (unsigned i = 0; i < sizeof(zero_configs) / sizeof(zero_configs[0]); ++i)
		if (!zero_configs[i]) return 14;
	if (forma_label_config()->text.value || forma_label_config()->name.value) return 15;
	if (forma_button_config()->text.value || forma_button_config()->on_click) return 16;
	if (forma_constraints()->min_width.set || forma_constraints()->max_height.set) return 17;
	/* Ведущий sentinel не мешает designated-переопределению реальных членов. */
	if (!forma_label_config(.text = forma_string("t"), .name = forma_string("n"))->text.value) return 18;
	if (!forma_constraints(.min_width = forma_metric(4.0f))->min_width.set) return 19;

	printf("test_config_macros_strict: OK\n");
	return 0;
}
