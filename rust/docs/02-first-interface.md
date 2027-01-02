# Первый интерфейс

Страница собирает минимальное рабочее приложение: окно, дерево виджетов,
обработчик нажатия, кадр. Всё — только теми именами, которые есть в слое; рядом
с каждым утверждением — место в исходниках.

## Минимальная программа

```rust
use forma::prelude::*;

fn main() {
    // 1. Конфигурация окна -> живое окно (forma_window_create).
    //    Опциональные поля несут unset внутри своего типа (Р-13):
    //    не заданное поле = zero-init C-структуры.
    let mut window = FormaWindowConfig {
        title: forma_string("Andromeda"),
        width: 420,
        height: 320,
        resizable: forma_bool(true),
        root_color: FormaColor::from_hex("#0b1020").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    // 2. Базовый шрифт окна — до сборки дерева.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Some(font) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0) {
        window.set_font(&font);
    }

    // 3. Дерево виджетов одним вызовом.
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical,
                   padding: 20.0, spacing: 10.0] {
                FuiLabel[name: "headline", text: "Andromeda", font_size: 22.0],
                FuiButton[name: "connect", text: "Connect",
                          width: FormaSize::Fill, background: [40u8, 120, 255],
                          on_click: { println!("connect pressed"); }]
            }
        })
        .expect("forma_ui_build");

    // 4. Дежурный цикл: ожидание события + кадр, пока окно открыто.
    window.run().expect("forma run");
}
```

Та же форма (окно из `create()`, шрифт, затем `ui_build`) лежит в
`rust/forma/examples/e02_ui_macro.rs:31-59`, а развёрнутый вариант с проверками
— в `rust/examples/ex01_login.rs:13-64`.

## Что делает каждая строка

- `use forma::prelude::*` выносит в область видимости `FormaWindow`,
  `FormaWindowConfig`, `WindowRef`, все `Fui*`-билдеры, `Widget`, `Node`,
  `Tree`, `ui!`, `FormaColor`/`FormaSize`/`FormaText`, `BuildFailure` и
  `FormaError` (`rust/forma/src/lib.rs:97-124`). Без предлюда имена тоже
  достижимы: слой реэкспортирует `window::*`, `node::*`, `gen_*::*` из корня
  crate (`rust/forma/src/lib.rs:47-65`).
- `FormaWindowConfig { .. }` — конфигурация окна с публичными полями
  (`rust/forma/src/window.rs:36-48`): `title`, `width`, `height`,
  `min_width`, `min_height`, `max_width`, `max_height`, `resizable`,
  `root_color`, `transparent`, `rounding`.
- `create()` — ровно `forma_window_create`; отказ ядра (в том числе NULL у
  конфигурации) превращается в `FormaError::Create`
  (`rust/forma/src/window.rs:67-81`). Дерева у такого окна ещё нет:
  `get_root()` вернёт `None` (`rust/forma/src/window.rs:208`).
- `FormaFont::load(&window, path, size)` — `forma_font_load`, ресурс создаётся
  под окно и возвращается как `FormaResult` (`rust/forma/src/font.rs:182`);
  `set_font(&font)` делает его шрифтом по умолчанию и удерживает клон до конца
  жизни окна (`rust/forma/src/window.rs:501-515`).
- `ui! { FuiBox[…] { … } }` понижается в цепочку билдеров и обёртывается в
  `Tree::new` (`rust/forma-macros/src/lib.rs:493-519`); `ui_build` вызывает
  `forma_ui_build`, а при отказе возвращает `BuildFailure`
  (`rust/forma/src/window.rs:132-176`).
- `run()` — цикл `forma_window_wait_event(FORMA_WINDOW_WAIT_FOREVER)` +
  `render()` покуда окно открыто; паника пользовательского обработчика
  возвращается как `FormaError::Panicked`, а не раскручивается через C
  (`rust/forma/src/window.rs:297-313`).

Про окно: ядро создаёт видимое окно, а скрытым его делает `forma_window_hide`,
который выставляет флаг `window->hidden`
(`src/core/window/forma_window.c:1498-1512`); `show()` предназначен ранее
скрытому окну и для видимого является no-op
(`src/includes/forma/forma_window.h:382-386`). Отдельный метод `show()` «для
пробуждения» первого кадра не нужен: layout считается внутри `render()`
независимо от показа — `rust/forma/examples/e01_imperative.rs:74` проверяет
границы виджетов до `show()`.

Про шрифт: порядок «шрифт → дерево» обязателен, потому что `font_size` без
базового шрифта окна ядро отклоняет как отказ свойства
(`rust/examples/ex01_login.rs:27`, `rust/forma/examples/e01_imperative.rs:25-27`).
Загрузка шрифта не обязательна, если `font_size` нигде не задаётся.

## Кадры и чтение состояния

Вместо `run()` цикл можно вести вручную — `invalidate` → `wait_event(timeout)` →
`render` (`rust/forma/src/window.rs:294-314`); так сделаны
`rust/examples/ex24_manual_loop.rs` и `rust/examples/ex01_login.rs:68-71`:

```rust
for _ in 0..3 {
    window.invalidate();
    window.render();
    let _ = window.wait_event(1);
}

let btn = window.find_widget("connect").expect("forma_window_find_widget");
let bounds = btn.get_bounds().expect("после кадра геометрия есть");
println!("{}x{} @ {},{}", bounds.width, bounds.height, bounds.x, bounds.y);
```

`find_widget(name)` — поиск по имени, присвоенному в дереве
(`rust/forma/src/window.rs:303`), `get_root()` — корень текущего дерева
(`rust/forma/src/window.rs:233`). До первого `render()` дескрипторы уже живы, а
геометрии ещё нет: границы снимает traversal, поэтому `get_bounds()` возвращает `None`,
а не нулевой прямоугольник (`rust/forma/src/handle.rs:613-619`, `forma_widget.c:770-772`);
тот же ответ — у виджета, вынесенного из обхода (`forma_widget.c:784-789`,
`rust/forma/examples/e01_imperative.rs:71`). Возврат `Widget` — проверенный
дескриптор `(окно, ядреный id)`, а не указатель
(`rust/forma/src/handle.rs:535`), поэтому операция над уничтоженным виджетом
невозможна: дескриптор резолвится ядром перед каждым вызовом
(`rust/forma/src/gen_widgets.rs:3-9`).

Закрытие — `request_close()` (`rust/forma/src/window.rs:361`), после выхода из
цикла окно достаточно отдать: `Drop` снимает записи слоя и вызывает
`forma_window_destroy` (`rust/forma/src/window.rs:746-747`).

## То же дерево императивно

`ui!` — синтаксический сахар над билдерами, и тот же интерфейс собирается без
макроса (`rust/forma/src/node.rs:301-312` для `Tree::new`, `rust/forma/src/gen_nodes.rs:75`
для `FuiBox`):

```rust
let tree = Tree::new(
    FuiBox::new()
        .name("root")
        .direction(FormaDirection::Vertical)
        .padding(16.0)
        .spacing(8.0)
        .add(FuiLabel::new().name("headline").text("Andromeda").font_size(22.0))
        .add(
            FuiButton::new()
                .name("connect")
                .text("Connect")
                .width(FormaSize::fill())
                .background([40u8, 120, 255])
                .on_click(|_w| println!("connect pressed")),
        ),
);
window.ui_build(tree).expect("forma_ui_build");
```

Дословно этот вариант (с `Rc`-счётчиком вместо `println!`) работает в
`rust/forma/examples/e01_imperative.rs:44-55`, а его `ui!`-эквивалент описан в
шапке того же файла (`rust/forma/examples/e01_imperative.rs:1-3`). Совпадение не
случайно: макрос на каждый `prop: expr` порождает одноимённый метод билдера, а на
каждого ребёнка — `.add(child)` (`rust/forma-macros/src/lib.rs:21-28`), так что
обе формы дают один и тот же код.

Одно отличие формы записи: `width: FormaSize::Fill` внутри `ui!` — это путь к
варианту enum'а (`rust/forma/src/value.rs:294`), в цепочке билдеров тот же
смысл даёт `FormaSize::fill()` (`rust/forma/src/value.rs:305-316`).

## Дальше

- Окно создаётся `FormaWindowConfig { .. }.create()`, содержимое —
  `window.ui_build(ui! { … })` (`rust/docs/03-declarative.md`).
- Синтаксис `ui!`, свойства и композиция — `rust/docs/03-declarative.md`.
- Изменение живого дерева, пересборка, динамические списки —
  `rust/docs/04-imperative.md`.
- Оконные сценарии (владение, жизненный цикл, много окон) —
  `rust/docs/09-windows.md`.
