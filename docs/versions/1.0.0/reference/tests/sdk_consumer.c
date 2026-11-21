#include <forma/forma.h>

/* Минимальный SDK-потребитель для проверки линковки FormaGUI::Shared и
 * FormaGUI::Static. Ссылка на публичный символ протягивает зависимость
 * в образ, реального окна нет. */
int main(void) {
	return forma_widget_is_focused(NULL) ? 1 : 0;
}
