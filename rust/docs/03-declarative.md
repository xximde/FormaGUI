# Декларативный API

Декларативный способ описать интерфейс в SDK представлен одним макросом —
`ui!` (`rust/forma/src/lib.rs:48-49`, определение —
`rust/forma-macros/src/lib.rs:522`). Других декларативных entry point у
слоя нет: `#[proc_macro]` в `forma-macros` ровно один.

`ui!` понижает дерево в `forma::Tree::new(...)` — значение без привязки к
окну. Материализация — отдельный шаг одной из четырёх операций, зеркалящих
канонический C API:

| Операция | Сигнатура | Результат |
|---|---|---|
| `FormaWindow::ui_build` (`rust/forma/src/window.rs:132`) | `ui_build(&mut self, tree: Tree) -> Result<Widget, BuildFailure>` | корень дерева |
| `Widget::ui_add` (`rust/forma/src/widget.rs:129`) | `ui_add(&self, tree: Tree) -> Result<Widget, BuildFailure>` | корень добавленного поддерева |
| `FormaWindow::ui_popup` (`rust/forma/src/popup.rs:246`) | `ui_popup(&mut self, config: FormaPopupConfig, tree: Tree) -> Result<FormaPopup, BuildFailure>` | owning-обёртка панели |
| `FormaWindow::ui_floatwin` (`rust/forma/src/popup.rs:334`) | `ui_floatwin(&mut self, config: FormaFloatWinConfig, tree: Tree) -> Result<FormaWindow, BuildFailure>` | owning-обёртка спутника |

`ui!` не создаёт окон, панелей и спутников: корень `FormaWindow`,
`FormaPopup`, `FormaFloatWin` макросом не выражается — он отвергается на
компиляции с подсказкой миграции (`rust/forma-macros/src/lib.rs:493-510`).
Создание носителя остаётся императивным API
(`FormaWindowConfig { .. }.create()`), декларативным описывается только
содержимое.

## Почему макросов один, а не по одному на виджет

`ui!` не знает семантики свойств: `prop: expr` он понижает в метод билдера с тем
же именем, а ребёнка — в `.add(child)`
(`rust/forma-macros/src/lib.rs:21-28`). Отсюда три следствия:

- список свойств не дублируется в макросе, а берётся из билдеров, сгенерированных
  из C-заголовков (`rust/forma/src/gen_nodes.rs`), поэтому контракт C API
  остаётся источником истины;
- несуществующее свойство отклоняется компилятором с перечислением реальных
  методов типа, а не сообщением макроса;
- декларативная и императивная формы дают буквально один и тот же код, так что
  ни одна возможность не доступна только одной из них.

## Грамматика

```text
ui! { Type[props] { children… } }
```

- Имя узла — один идентификатор; пути вида `forma::FuiBox` как имя узла не
  поддерживаются (`rust/forma-macros/src/lib.rs:123-128`).
- Скобки `[]` обязательны даже без свойств (`rust/forma-macros/src/lib.rs:441-442`).
- Список свойств и список детей разделяются по запятым верхнего уровня: внутри
  `[` … `]` и `{` … `}` запятые не считаются
  (`rust/forma-macros/src/lib.rs:94`), поэтому `background: [40u8, 120, 255]`
  остаётся одним значением, а висячая запятая перед закрывающей скобкой
  допустима.
- Значение свойства — произвольное выражение, передаваемое сеттеру как есть
  (`rust/forma-macros/src/lib.rs:263-272`). Сеттеры принимают `impl Into<…>`,
  поэтому `width: FormaSize::Fill`, `padding: 20.0`, `background: [40u8, 120, 255]`
  и `name: "root"` равноправны (`rust/forma/src/gen_nodes.rs:79-99`).
- Свойство без `:`, с некорректным именем, без значения и повтор одного имени
  в одном узле отвергаются макросом
  (`rust/forma-macros/src/lib.rs:144`, `148`, `153`, `157-160`). Пустой вход —
  ошибка с перечислением четырёх операций материализации
  (`rust/forma-macros/src/lib.rs:524-526`).

### Дети: узлы, выражения, структурные конструкции

Ребёнок — узел-литерал `Имя[…]`, произвольное выражение, дающее билдер, или
структурная конструкция (`rust/forma-macros/src/lib.rs:288-300`):

- `for паттерн in итератор { … }` — тело повторяется для каждого элемента
  (`rust/forma-macros/src/lib.rs:324`);
- `if cond { … } else { … }` (включая `else if`) — выбирается одна ветка;
  `if` без `else` — ошибка: ребёнок обязан быть ровно одним значением
  (`rust/forma-macros/src/lib.rs:354-356`);
- `match scrutinee { PAT => …, … }` — тела рук понижаются, полнота покрытия —
  ограничение самого Rust (`rust/forma-macros/src/lib.rs:404`).

Выражение (переменная, вызов функции, собранный билдер, ветвление) понижается
как есть и крепится тем же `.add(...)` — готовый узел в детскую позицию
подставлять можно. А вот вызвать конструктор с аргументами через скобки после
имени узла нельзя: `FuiLabel("x")[…]` попадает в ветку «лишний токен»
(`rust/forma-macros/src/lib.rs:486`) — свойства задаются только через `[…]`.

## Четыре операции материализации

- `window.ui_build(ui! { … })` — сборка содержимого окна: прежнее дерево
  уничтожается, новое устанавливается как корень; возвращает дескриптор корня.
  Пример — `rust/forma/examples/e02_ui_macro.rs:36-42`.
- `widget.ui_add(ui! { … })` — добавление поддерева внутрь живого виджета
  (контейнер, панель) (`rust/forma/src/widget.rs:129`).
- `window.ui_popup(config, ui! { … })` — создание закрытой панели с деревом
  (`rust/forma/src/popup.rs:246`, вызов — `rust/examples/ex07_popup_panel.rs:71-75`).
  Возвращает owning-обёртку `FormaPopup`: `drop` снимает панель вместе с
  деревом; показать/скрыть — `open`/`close`.
- `window.ui_floatwin(config, ui! { … })` — создание плавающего окна-спутника
  (`rust/forma/src/popup.rs:126`, пример `rust/examples/ex23_multi_window.rs:58-68`).
  Возвращает owning-обёртку `FormaWindow`: спутник умирает раньше/вместе с
  владельцем — `drop` обёртки снимает его, `drop` владельца снимает каскадом;
  геометрия — `floatwin_set_position`/`floatwin_set_size`/`floatwin_set_anchor`
  (`rust/forma/src/popup.rs:312-330`).

Отказ любой операции даёт `BuildFailure` и не оставляет частичных
дескрипторов: out-слоты сборщика очищаются, прежнее дерево `ui_build` при
отказе остаётся живым (`rust/forma/src/window.rs:133-209`). Причина отказа
(код `FormaError`, глубина, индекс ребёнка) доступна в полях `BuildFailure`,
а сопоставление с диагностической записью ядра — через
`BuildFailure::diag_record()` (`rust/forma/src/error.rs`; см. [15-errors](15-errors.md)).

## Набор узлов

Дерево собирается из `FuiBox`, `FuiFloat`, `FuiLabel`, `FuiButton`, `FuiInput`,
`FuiCheckbox`, `FuiSwitch`, `FuiSlider`, `FuiSpinner`, `FuiProgress`, `FuiImage`,
`FuiSeparator`, `FuiRecycler` (`rust/forma/src/gen_nodes.rs` — `FuiBox` `:71`, `FuiLabel` `:266`,
`FuiRecycler` `:1528`, остальные в том же файле). У каждого — сеттеры и
`impl Node` (`rust/forma/src/node.rs:66-70`), поэтому ребёнком может быть любой
из них, вложенность не ограничена (`rust/forma-macros/src/lib.rs:73-78`).

Узловые свойства `font:`/`font_size:` есть у текстовых узлов
(`rust/forma/src/gen_nodes.rs:112-113`); у носителя (`FormaWindowConfig`) их
нет — шрифт загружают между `create` и `ui_build`, а деревья со своим
`font_size:` собирают вторым проходом после `set_font`
(`rust/forma/examples/e02_ui_macro.rs:19-26`, `44-59`).

## Дети и композиция

Ребёнок в `{…}` — узел `Имя[…]` или выражение; узел понижается в
`forma::Имя::new()` плюс цепочка сеттеров и `.add(...)`; выражение крепится
как есть (`rust/forma-macros/src/lib.rs:59`, `288-300`). Композиция бывает
четырёх видов:

- вложенность прямо в дереве: `FuiBox[…] { FuiLabel[…], FuiButton[…] }`,
  глубина не ограничена (`rust/forma/examples/e02_ui_macro.rs:36-42`);
- структурные конструкции в детской позиции: `for`, `if/else`, `match`
  (`rust/forma-macros/src/lib.rs:291-293`);
- цепочка билдеров, где `.add` принимает любой `Node`
  (`rust/forma/src/node.rs:73-100`) — здесь уместны функции, значения и
  компоненты (`rust/examples/ex25_components_reuse.rs:80-82`);
- `Widget::ui_add` — декларативный узел в живой виджет после сборки, тем же
  `forma_ui_add` (`rust/forma/src/widget.rs:96`).
- `FuiComponent` — переиспользуемый кусок дерева с замыканием-строителем
  (`rust/forma/src/component.rs`). В `ui!` — узел
  `FuiComponent[|h: &mut Host| { … }]`: скобки содержат замыкание вместо
  свойств, детей у узла компонента нет — содержимое строит замыкание через
  `Host::add` (`rust/forma-macros/src/lib.rs:458-470`). В builder-цепочку
  компонент вставляют тем же `.add(badge("header"))`
  (`rust/examples/ex25_components_reuse.rs:80-82`).

## Свойства-обработчики

Именованные слоты событий C доступны как свойства узла:
`on_move`, `on_down`, `on_up`, `on_double_click`, `on_wheel`, `on_enter`,
`on_leave`, `on_drag_start`, `on_drag_move`, `on_drag_end`
(`rust/forma/src/events.rs:427-437`) — по одному, либо через `events:` с
билдером `Events` (`rust/forma/src/events.rs:438-462`):

```rust
FuiInput[name: "query", placeholder: "поиск",
         events: FuiEvents[on_text_input: move |e| {
             if let Some(s) = e.text() { println!("текст: {s}"); }
         }]]
```

(в примерах та же сборка записана старой формой `events: Events::new().on(...)`
(`rust/examples/ex10_drop_files.rs:58-61`) — `FuiEvents[…]` понижается ровно
в неё (`rust/forma-macros/src/lib.rs:263-271`); неизвестное имя слота в
`FuiEvents[…]` — ошибка разбора, а не мусор в пониженном коде —
`rust/forma-macros/src/lib.rs:231-261`).

Кнопка/поле/слайдер имеют и свои, предметные сеттеры: `on_click` для
`FuiButton`, `on_change`/`on_submit` для `FuiInput`, `on_change` для
`FuiCheckbox`/`FuiSwitch`/`FuiSlider`, `on_select` для `FuiSpinner`
(сеттеры — `rust/forma/src/gen_nodes.rs`). В `ui!` замыкание пишется и блоком,
и выражением — `on_change: { move |_w, _v| … }`
(`rust/examples/ex04_settings.rs:61`) и `on_change: move |_w| …`
(`rust/examples/ex11_input_formats.rs:55`). `events:` — метод трейта `NodeExt`
(`rust/forma/src/node.rs:105`), поэтому он разрешается только когда тот в
области видимости (`use forma::prelude::*` — `rust/forma/src/lib.rs:97`).

Подписки `events:` ядро навешивает после сборки (`forma_widget_on`), чем
управляет слой (`rust/forma/src/popup.rs:442-466`), поэтому тип события доступен
любого из 21, а не только из 10 именованных слотов (`FormaEventType::TextInput` —
`rust/forma/src/events.rs:174`).

## Что видит компилятор после раскрытия

Пониженное выражение — обычная цепочка вызовов; включить его печать можно
переменной окружения `FORMA_UI_DEBUG` (`rust/forma-macros/src/lib.rs:533`):

```bash
FORMA_UI_DEBUG=1 cargo build --manifest-path rust/forma/Cargo.toml --example e02_ui_macro
# stderr: ui! => forma::Tree::new(forma::FuiBox::new().name("root")…)
```

Отладка полезна ровно потому, что раскрывшееся код-представление и есть
императивный API: `ui! { FuiBox[name: "root"] { FuiLabel[text: "x"] } }` →
`forma::Tree::new(forma::FuiBox::new().name("root").add(forma::FuiLabel::new().text("x")))`
(правила понижения — `rust/forma-macros/src/lib.rs:59`, `71-79`, `493-519`).

## Про имена узлов

`name:` — то, по чему потом ищет `FormaWindow::find_widget`
(`rust/forma/src/window.rs:303`). Грамматику задаёт ядро
(`^[a-z0-9_]+$`, отказ — ERR_CREATE при сборке; префикс `__fui_` разрешён),
дубликат в одном дереве и уже занятое имя отклоняются слоем до обращения
к ядру, а прежнее дерево при этом остаётся живым
(`rust/forma/src/node.rs:236-246`,
проверки — `rust/examples/ex06_rebuild_tabs.rs:71-79`, `131-146`). Имена
уникальны на окно, поэтому пересборка с прежним именем даёт `NameOccupied`
(`rust/forma/examples/e01_imperative.rs:111-119`).

Именованная ветка не обязательна: безымянные узлы живут на ядреном
`FormaObjectId`, а не на имени (`rust/forma/examples/e01_imperative.rs:129-135`,
`rust/forma/src/handle.rs`).
