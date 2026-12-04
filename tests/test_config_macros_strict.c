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
	if (empty_popup->modal || empty_popup->close_on_outside_click || empty_popup->close_on_escape) return 1;
	if (empty_tray->icon_path || empty_tray->tooltip || empty_tray->entries || empty_tray->entry_count) return 2;

	/* Смешанное designated-использование не пересекается с sentinel. */
	const FormaPopupConfig *full_popup = forma_popup_config(.modal = true, .close_on_escape = true);
	if (!full_popup->modal || !full_popup->close_on_escape || full_popup->close_on_outside_click) return 3;
	const FormaTrayConfig *full_tray = forma_tray_config(.tooltip = "t");
	if (!full_tray->tooltip || full_tray->icon_path || full_tray->entry_count) return 4;

	/* --- FUI-11 (SONUS): безаргументные FUI_<kind>() — строгий C17 ---------
	 * До фикса раскрытие давало {} (compound literal), недопустимый до C23;
	 * под -Werror=pedantic это отказ компиляции. Основной контроль — сама
	 * компиляция цели; ниже — точечные рантайм-проверки дефолтов. */
	const FormaUINode *nb = FUI_BOX();
	const FormaUINode *nl = FUI_LABEL();
	if (nb->kind != FORMA_UI_BOX || !nb->box) return 5;
	if (nl->kind != FORMA_UI_LABEL || !nl->label) return 6;
	if (nb->box->children || nb->box->out || nb->box->name || nb->box->events) return 7;
	if (nl->label->text || nl->label->children || nl->label->out) return 8;
	const FormaUINode *zero_nodes[] = {
		FUI_BOX(), FUI_FLOAT(), FUI_LABEL(), FUI_BUTTON(), FUI_INPUT(),
		FUI_CHECKBOX(), FUI_SWITCH(), FUI_SLIDER(), FUI_SPINNER(),
		FUI_PROGRESS(), FUI_IMAGE(), FUI_SEPARATOR(), FUI_RECYCLER(),
	};
	for (unsigned i = 0; i < sizeof(zero_nodes) / sizeof(zero_nodes[0]); ++i)
		if (!zero_nodes[i]) return 9;

	/* --- FUI-31 (SONUS): пустой FUI_CHILDREN() ---------------------------
	 * Раньше FUI_CHILDREN() раскрывался в пустой инициализатор списка и
	 * давал count из пустого {} — недопустимо до C23 и смысловой мусор.
	 * Теперь: явный NULL-терминатор, count = 0. */
	const FormaUIChildren *empty = FUI_CHILDREN();
	if (empty->count != 0) return 10;
	/* Явный NULL-элемент сохраняется: это материал для ERR_NULL на обходе,
	 * а не терминатор — count обязан его учитывать. */
	const FormaUIChildren *one_null = FUI_CHILDREN(NULL);
	if (one_null->count != 1 || one_null->items[0] != NULL) return 11;
	const FormaUIChildren *two = FUI_CHILDREN(FUI_LABEL(.text = "a"), FUI_BOX(.name = "b"));
	if (two->count != 2 || !two->items[0] || !two->items[1]) return 12;
	/* Переопределение .children пользователем не конфликтует с раскрытием. */
	const FormaUINode *with_children = FUI_BOX(.children = FUI_CHILDREN(FUI_LABEL()));
	if (!with_children->box->children || with_children->box->children->count != 1) return 13;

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
	if (forma_label_config()->text || forma_label_config()->name) return 15;
	if (forma_button_config()->text || forma_button_config()->on_click) return 16;
	if (forma_constraints()->min_width.set || forma_constraints()->max_height.set) return 17;
	/* Ведущий sentinel не мешает designated-переопределению реальных членов. */
	if (!forma_label_config(.text = "t", .name = "n")->text) return 18;
	if (!forma_constraints(.min_width = forma_metric(4.0f))->min_width.set) return 19;

	printf("test_config_macros_strict: OK\n");
	return 0;
}
