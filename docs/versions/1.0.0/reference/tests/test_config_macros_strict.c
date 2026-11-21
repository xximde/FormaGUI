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

	printf("test_config_macros_strict: OK\n");
	return 0;
}
