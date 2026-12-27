# Декларативный API

Декларативный способ описать интерфейс в SDK представлен одним макросом —
`ui!` (`rust/forma/src/lib.rs:48-49`, определение —
`rust/forma-macros/src/lib.rs:252-253`). Других декларативных entry point у
слоя нет: `#[proc_macro]` в `forma-macros` ровно один.

## Почему макросов один, а не по одному на виджет

`ui!` не знает семантики свойств: `prop: expr` он понижает в метод билдера с тем
же именем, а ребёнка — в `.add(child)`
(`rust/forma-macros/src/lib.rs:12-16`). Отсюда три следствия:

- список свойств не дублируется в макросе, а берётся из билдеров, сгенерированных
  из C-заголовков (`rust/forma/src/gen_nodes.rs`), поэтому контракт C API
  остаётся источником истины;
- несуществующее свойство отклоняется компилятором с перечислением реальных
  методов типа, а не сообщением макроса
  (`rust/forma-macros/src/lib.rs:14-16`);
- декларативная и императивная формы дают буквально один и тот же код, так что
  ни одна возможность не доступна только одной из них.

## Грамматика

```text
ui! { Root[prop: expr, …] { Child[…]{…}, Child[…], … } }
```

(`rust/forma-macros/src/lib.rs:9`.)

- Имя узла — один идентификатор; пути вида `forma::FuiBox` как имя узла не
  поддерживаются (`rust/forma-macros/src/lib.rs:114-120`).
- На узел приходится не более одного `[…]` и одного `{…}`, лишние токены —
  ошибка (`rust/forma-macros/src/lib.rs:161-186`).
- Список свойств и список детей разделяются по запятым верхнего уровня: внутри
  `[` … `]` и `{` … `}` запятые не считаются
  (`rust/forma-macros/src/lib.rs:78-95`), поэтому `background: [40u8, 120, 255]`
  остаётся одним значением, а висячая запятая перед закрывающей скобкой
  допустима (форма примеров — `rust/examples/ex01_login.rs:39-51`).
- Значение свойства — произвольное выражение, передаемое сеттеру как есть
  (`rust/forma-macros/src/lib.rs:27-31`, `51-57`). Сеттеры принимают
  `impl Into<…>`, поэтому `width: FormaSize::Fill`, `padding: 20.0`,
  `background: [40u8, 120, 255]` и `name: "root"` равноправны
  (`rust/forma/src/gen_nodes.rs:75-94`).
- Свойство без `:`, с пустым именем, с пустым значением и повтор одного имени в
  одном узле отвергаются (`rust/forma-macros/src/lib.rs:122-149`), пустой вход —
  `ui! требует корневую сущность` (`rust/forma-macros/src/lib.rs:255-257`).
  Пустое `{}` после имени допустимо.

## Корень определяет результат

Разбирается имя корневого узла (`rust/forma-macros/src/lib.rs:192-247`):

- `FormaWindow[…] { один контейнер }` → `forma::FormaWindowConfig::new()…
  .build(forma::Tree::new(…))`, то есть `FormaResult<FormaWindow>`
  (`rust/forma-macros/src/lib.rs:201-205`, `build` —
  `rust/forma/src/window.rs:107-111`). Ровно один корневой контейнер — иначе
  ошибка (`rust/forma-macros/src/lib.rs:194-200`). Реальный вызов —
  `rust/forma/examples/e02_ui_macro.rs:32-40`.
- `FormaPopup[…] { … }` → `forma::FormaPopup::build(&mut носитель, cfg,
  forma::Tree::new(…))`; свойство `window:` обязательно и снимается из цепочки
  сеттеров (`rust/forma-macros/src/lib.rs:207-231`), результат —
  `Result<u64, BuildFailure>` с id панели
  (`rust/forma/src/popup.rs:78`, живой вызов —
  `rust/examples/ex07_popup_panel.rs:72-73`).
- `Fui*`/`FormaUI*` корень → `forma::Tree::new(…)`, который передаётся в
  `set_ui` (`rust/forma-macros/src/lib.rs:237-243`,
  `rust/forma/src/window.rs:162`).
- Корень `FormaFloatWin` макрос отвергает прямо: `корень FormaFloatWin пока не
  понижается … используйте FormaWindow::floatwin`
  (`rust/forma-macros/src/lib.rs:233-236`, метод —
  `rust/forma/src/popup.rs:334`, вызов с `ui!` внутри —
  `rust/examples/ex08_floatwin_inspector.rs:189-197`).
- Любое другое имя корня — `неизвестная корневая сущность`
  (`rust/forma-macros/src/lib.rs:244-246`).

Конструктор выбирается по имени: `FormaWindow` →
`forma::FormaWindowConfig::new()`, `FormaPopup` →
`forma::FormaPopupConfig::new()`, иначе `forma::<Имя>::new()`
(`rust/forma-macros/src/lib.rs:42-48`). Префикс `forma::` зашит в макрос,
поэтому зависимость в манифесте обязана называться `forma`, а имена узлов должны
быть доступны из корня crate (`pub use gen_nodes::*` —
`rust/forma/src/lib.rs:55`). Свойства корня `FormaWindow` — это сеттеры билдера
конфигурации окна (`rust/forma/src/window.rs:46-56`); у узла `font:` есть
(`rust/forma/src/gen_nodes.rs:92`), но у корня `FormaWindow` свойства `font:`,
понимаемого как загрузка шрифта между create и build, нет
(`rust/forma/examples/e02_ui_macro.rs:24-26`), поэтому деревья с `font_size:`
собирают вторым проходом после `set_font`
(`rust/forma/examples/e02_ui_macro.rs:31-46`).

## Набор узлов

Дерево собирается из `FuiBox`, `FuiFloat`, `FuiLabel`, `FuiButton`, `FuiInput`,
`FuiCheckbox`, `FuiSwitch`, `FuiSlider`, `FuiSpinner`, `FuiProgress`, `FuiImage`,
`FuiSeparator`, `FuiRecycler` (`rust/forma/src/gen_nodes.rs` — `FuiBox` `:71`, `FuiLabel` `:266`,
`FuiRecycler` `:1528`, остальные в том же файле). У каждого — сеттеры и
`impl Node` (`rust/forma/src/node.rs:59-63`), поэтому ребёнком может быть любой
из них, вложенность не ограничена (`rust/forma-macros/src/lib.rs:60-66`).

## Дети и композиция

Ребёнок в `{…}` — всегда узел `Имя[…]`, и понижается он в
`forma::Имя::new()` плюс цепочка сеттеров и `.add(...)`
(`rust/forma-macros/src/lib.rs:42-48`, `60-66`). Отсюда форма записи: готовое
значение переменной, вызов функции или собранный билдер в детскую позицию внутри
`ui!` не подставить — скобка с аргументами после имени попадает в ветку
«лишний токен» (`rust/forma-macros/src/lib.rs:171-182`). Композиция бывает
трёх видов:

- вложенность прямо в дереве: `FuiBox[…] { FuiLabel[…], FuiButton[…] }`,
  глубина не ограничена (`rust/forma/examples/e02_ui_macro.rs:32-40`);
- цепочка билдеров, где `.add` принимает любой `Node`
  (`rust/forma/src/node.rs:66-78`) — здесь уместны функции, значения и
  компоненты (`rust/examples/ex25_components_reuse.rs:60-70`);
- `Widget::add_ui` — декларативный узел в живой виджет после сборки, тем же
  `forma_ui_add` (`rust/forma/src/widget.rs:96`).
- `FuiComponent` — переиспользуемый кусок дерева с замыканием-строителем
  (`rust/forma/src/component.rs:117-131`). Его макросом не построить: у
  `FuiComponent::new` обязателен аргумент-замыкание, а специальной ветки в
  `ui!` нет (`rust/examples/ex25_components_reuse.rs:14-16`, `65-67`);
  компонент вставляют цепочкой `.add(badge("header"))`, а дети, объявленные
  вокруг компонента, крепятся к узлу раньше тела компонента
  (`rust/forma/src/component.rs:10-13`).

## Свойства-обработчики

Именованные слоты событий C доступны как свойства узла:
`on_move`, `on_down`, `on_up`, `on_double_click`, `on_wheel`, `on_enter`,
`on_leave`, `on_drag_start`, `on_drag_move`, `on_drag_end`
(`rust/forma/src/events.rs:236-247`) — через `events:` с билдером `Events`
(`rust/forma/src/events.rs:249-265`):

```rust
FuiInput[name: "query", placeholder: "поиск",
         events: Events::new().on(FormaEventType::TextInput, move |e| {
             if let Some(s) = e.text() { println!("текст: {s}"); }
         })]
```

(форма — `rust/examples/ex10_drop_files.rs:58-61`; `FormaEventType::TextInput` —
`rust/forma/src/events.rs:27-49`.)

Кнопка/поле/слайдер имеют и свои, предметные сеттеры: `on_click` для
`FuiButton` (`rust/forma/src/gen_nodes.rs:413`), `on_change`/`on_submit` для
`FuiInput` (`rust/forma/src/gen_nodes.rs:562`, `567`), `on_change` для
`FuiCheckbox`/`FuiSwitch`/`FuiSlider`
(`rust/forma/src/gen_nodes.rs:686`, `799`, `948`), `on_select` для `FuiSpinner`
(`rust/forma/src/gen_nodes.rs:1139`). В `ui!` замыкание пишется и блоком, и
выражением — `on_change: { move |_w, _v| … }`
(`rust/examples/ex04_settings.rs:59`) и `on_change: move |_w| …`
(`rust/examples/ex11_input_formats.rs:55`). `events:` — метод трейта `NodeExt`,
поэтому он разрешается только когда тот в области видимости
(`use forma::prelude::*` — `rust/forma/src/lib.rs:78`).

Подписки `events:` ядро навешивает после сборки (`forma_widget_on`), чем
управляет слой (`rust/forma/src/popup.rs:398-414`), поэтому тип события доступен
любого из 21, а не только из 10 именованных слотов.

## Что видит компилятор после раскрытия

Пониженное выражение — обычная цепочка вызовов; включить его печать можно
переменной окружения `FORMA_UI_DEBUG` (`rust/forma-macros/src/lib.rs:264-266`):

```bash
FORMA_UI_DEBUG=1 cargo build --manifest-path rust/forma/Cargo.toml --example e02_ui_macro
# stderr: ui! => forma::FormaWindowConfig::new().title("Andromeda")…
```

Отладка полезна ровно потому, что раскрывшееся код-представление и есть
императивный API: `ui! { FuiBox[name: "root"] { FuiLabel[text: "x"] } }` →
`forma::Tree::new(forma::FuiBox::new().name("root").add(forma::FuiLabel::new().text("x")))`
(правила — `rust/forma-macros/src/lib.rs:51-57`, `237-243`).

## Про имена узлов

`name:` — то, по чему потом ищет `FormaWindow::widget`
(`rust/forma/src/window.rs:244-252`). Имя проверяется слоем до обращения к ядру:
префикс `__fui_` зарезервирован, дубликат в одном дереве и уже занятое имя
отклоняются, а прежнее дерево при этом остаётся живым
(`rust/forma/src/node.rs:169-192`, `rust/forma/src/window.rs:169-173`,
проверки — `rust/examples/ex06_rebuild_tabs.rs:71-88`, `131-146`). Имена
уникальны на окно, поэтому пересборка с прежним именем даёт `NameOccupied`
(`rust/forma/examples/e01_imperative.rs:102-112`).

Именованная ветка не обязательна: безымянные узлы живут на ядреном
`FormaObjectId`, а не на имени (`rust/forma/examples/e01_imperative.rs:125-128`,
`rust/forma/src/handle.rs:389-394`).
