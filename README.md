# FormaGUI

GUI-фреймворк на C17: retained-дерево виджетов, layout-контейнеры Box и
Float, декларативный слой, события, экраны и overlay. Отрисовку выполняет
Nuklear (модифицированный форк) поверх SDL3 и OpenGL 3.3 Core. Публичные
заголовки самодостаточны, пригодны для потребителей на C17 и C++20.

**Версия:** 2.0.0 · **Лицензия:** MIT

## Возможности

- Виджеты: Button, Label, Input, Checkbox, Switch, Slider, Spinner,
  Progress, Image, Separator.
- Компоненты: RecyclerView, Popup, Tooltip.
- Окна: кастомный titlebar, спутниковые FloatingWindow, прозрачность и
  скругления, трей, файловые диалоги, буфер обмена, Drag & Drop.
- Шрифты: динамический размер, Unicode-диапазоны, кернинг; Gaussian
  blur-эффекты на GLSL.
- Каноническая цветовая модель: линейный свет RGBA32F (sRGB, Display P3),
  конверсии в HSL/HSV/HWB/Lab/LCh/OKLab/OKLCh/XYZ и hex, метрика ΔE2000.
- Императивный и декларативный (`Fui*`) API, событийная модель с
  фокусом и потокобезопасным `forma_window_post`.

## Платформы

Windows x86-64 (MinGW-w64 GCC/Clang) и Linux x86-64 (X11). Требуется
OpenGL 3.3 Core.

## Сборка

Нужны CMake ≥ 3.21, компилятор C17 и SDL3 из submodule (`vendor/SDL`,
тег `release-3.4.20`) — CMake собирает её сам.

```sh
git submodule update --init --recursive
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

На Windows — пресеты `windows-release` / `windows-debug`. Библиотека
собирается в двух вариантах (`FormaGUI::Shared` и `FormaGUI::Static`);
демо-приложения — в `build/<preset>/bin`.

## Подключение

```cmake
find_package(FormaGUI CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE FormaGUI::Shared)  # или FormaGUI::Static
```

Пакет устанавливается `cmake --install`; потребителю нужны только
заголовки и библиотека. Работает и подключение из исходников
(`add_subdirectory`, `FetchContent`).

## Пример

```c
#include <forma/forma.h>

int main(void) {
    FormaWindow *window = forma_window_create(forma_window_config(
        .title = forma_string("FormaGUI"), .width = 480, .height = 320));
    if (!window) return 1;

    FormaWidget *root = forma_box_create(window, forma_box_config(
        .direction = FORMA_DIRECTION_VERTICAL,
        .size.width = forma_size_fill(), .size.height = forma_size_fill(),
        .padding = forma_padding(20.0f), .spacing = forma_spacing(10.0f)));
    forma_window_set_root(window, root);

    forma_widget_add(root, forma_label_create(window,
        forma_label_config(.text = forma_string("Hello, FormaGUI"))));
    forma_widget_add(root, forma_button_create(window,
        forma_button_config(.text = forma_string("Press me"))));

    while (forma_window_is_open(window))
        forma_window_render(window);

    forma_window_destroy(window);
    return 0;
}
```

## Документация

Справочник API, руководства и примеры — на
[docs.xximde.tech](https://docs.xximde.tech/forma/getting-started.html).

## Сторонние компоненты

| Компонент | Лицензия |
|---|---|
| Nuklear (форк, `src/includes/nuklear`) | MIT/X11 |
| SDL3 3.4.20 (`vendor/SDL`) | zlib |
| glad, stb_image (`src/includes`) | (WTFPL OR CC0-1.0) AND Apache-2.0; public domain |

Шрифты `fonts/`: Cascadia Code и Share Tech (SIL OFL).