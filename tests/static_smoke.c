/* Интеграционный smoke-тест FormaGUI::Static.
 *
 * Линкуется со статической библиотекой (FORMA_STATIC: без dllimport/
 * dllexport) и проверяет полный цикл публичного API — create/render/
 * destroy — без зависимости от FormaGUI.dll/libFormaGUI.so.
 * Зависимости SDL3 приходят потребителю транзитивно через INTERFACE
 * библиотеки FormaGUIStatic.
 */
#include <forma/forma.h>
#include <stdio.h>

int main(void) {
    FormaWindow *win = forma_window_create(forma_window_config(
        .title = forma_string("static smoke"), .width = 320, .height = 240));
    if (!win) {
        fprintf(stderr, "window create failed\n");
        return 1;
    }
    forma_window_render(win);
    forma_window_destroy(win);
    printf("static smoke OK\n");
    return 0;
}
