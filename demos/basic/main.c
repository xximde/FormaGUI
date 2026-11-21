#include <forma/forma.h>

int main(void) {
    FormaWindow *window = forma_window_create(forma_window_config(
        .title = "FormaGUI Scroll Test",
        .width = 600,
        .height = 600,
        .resizable = true
    ));
    if (!window) return 1;

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(),
        .height = forma_size_fill(),
        .padding = forma_padding(20.0f)
    ));

    FormaWidget *scroll = forma_box_create(window, forma_box_config(
        .direction = forma_box_direction(FORMA_BOX_VERTICAL),
        .width = forma_size_fill(),
        .height = forma_size_fixed(350.0f),
        .padding = forma_padding(20.0f),
        .spacing = forma_spacing(10.0f),
        .scrollable = forma_bool(true),
        .background = forma_rgb(40, 45, 60)
    ));

    forma_window_set_root(window, root);
    forma_widget_add(root, scroll);

    for (int i = 0; i < 10; i++) {
        FormaWidget *item = forma_label_create(window, forma_label_config(
            .text = "SCROLL ITEM",
            .width = forma_size_fill(),
            .height = forma_size_fixed(50.0f),
            .background = forma_rgb(50 + i*3, 110, 170)
        ));
        forma_widget_add(scroll, item);
    }

    while (forma_window_is_open(window))
        forma_window_render(window);

    forma_window_destroy(window);
    return 0;
}