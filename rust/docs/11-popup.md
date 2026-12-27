# Popup

`FormaPopup` — плавающая панель поверх основного дерева окна-носителя. Один
тип ядра покрывает три сценария (`src/includes/forma/forma_popup.h:14-44`):

- **Popup** — немодальная панель с anchor-привязкой к виджету или абсолютными
  координатами;
- **Context Menu** — та же панель, открытая у курсора (`open_at`) с
  `close_on_outside_click`;
- **Dialog** — `modal = true`: fullscreen-щит перехватывает весь указатель вне
  панели, Tab-порядок ограничен содержимым.

Safe-слой: `FormaPopup` / `FormaPopupConfig` и спутник-обёртки `Popup`
(`rust/forma/src/popup.rs`).

## Конфигурация

`FormaPopupConfig` — точное зеркало полей C-структуры
(`rust/forma/src/popup.rs:18-47`, `src/includes/forma/forma_popup.h:47-69`):
`modal`, `close_on_outside_click`, `close_on_escape`, `background`, `rounding`.
Каждое unset-поле ведёт себя как `false`/стиль окна по умолчанию.

## Создание

Два пути, оба закрепляют панель за окном:

```rust
// Декларативно: ui! { FormaPopup[window: window, ...] { FuiBox[…] } }
// понижается в FormaPopup::build и возвращает id панели (Result<u64>).
let pid = FormaPopup::build(&mut window,
    FormaPopupConfig::new().close_on_escape(true).rounding(8.0),
    ui_content_tree)?;

// Императивно: панель без содержимого, наполнение через add.
let pid2 = window.popup_create(&FormaPopupConfig::new()
    .close_on_outside_click(true)).unwrap();
```

(`rust/forma/src/popup.rs:78-102, 182-195`.) Контракт ядра для
`forma_ui_popup`: панель создаётся, единственный корень материализуется под
её контент-хост, но сама панель НЕ открывается; при отказе панель
уничтожается вместе с частичным содержимым, а при dispatch событий вызов
возвращает NULL (`src/includes/forma/forma_ui.h:866-879`). В Rust отказ —
`BuildFailure`, замыкания переданного `Tree` освобождаются вместе с ним
(`rust/forma/src/popup.rs:1-7`).

Контент-хост (`forma_popup_get_content`) — отдельный корень дерева окна,
присоединённый ядром помимо основного (`src/core/components/popup/forma_popup.c:203-215`);
главный traversal его не обходит (`src/includes/forma/forma_popup.h:80-83`),
поэтому наполнение панели идёт через `FormaPopup::add` = `forma_widget_add`
к хосту (`rust/forma/src/popup.rs:227-231`), а `content()` отдаёт его
проверенным дескриптором (`rust/forma/src/popup.rs:138-140`).

Имена содержимого живут в одном пространстве имён с окном: виджеты панели —
узлы дерева носителя. `window.widget("pop1_ok")` находит пункт открытой
панели (`rust/examples/ex07_popup_panel.rs:109-115`), а после уничтожения
панели имя освобождается (`rust/examples/ex07_popup_panel.rs:188-193`).

## Владение: id и короткое заимствование

Наружу не отдаётся обёртка, переживающая окно: ядро снимает панели вместе с
носителем (`src/core/window/forma_window.c:279`), поэтому владение остаётся у
окна. Приложение оперирует id из локального монотонного счётчика окна:

- `window.popups()` — список id живых панелей;
- `window.popup(id)` — `Option<&mut FormaPopup>` на время операции;
- `window.close_popup(id)` — снятие раньше окна: `Drop` панели вызывает
  `forma_popup_destroy` и снимает её дескрипторы (`rust/forma/src/popup.rs:158-172, 198-218`).

Для замыканий, живущих дольше заимствования, есть дескриптор `Popup`
(`p.handle()`): `id()`, `is_open()` (`Some(false)` после закрытия — панель
жива), `close()` (`rust/forma/src/handle.rs:572-604`). Счётчик слоя при этом
растёт ровно на одну запись на панель: содержимое без поведения записей не
имеет (`rust/examples/ex07_popup_panel.rs:82-84`).

## Геометрия: bounds, anchor, placement area

Открытие требует предварительного успешного `set_bounds` — ядро не выбирает
геометрию само: `forma_popup_open` без bounds отказывает
(`src/includes/forma/forma_popup.h:90-96`, реализация — проверка `bounds_set`,
`src/core/components/popup/forma_popup.c:350-354`; наблюдаемый отказ —
`rust/examples/ex07_popup_panel.rs:86-101`). Канонический порядок:
`set_bounds` → `set_anchor` → `open`, где x/y из `set_bounds` становятся
смещениями от bounds якоря (`rust/examples/ex07_popup_panel.rs:96-100`).

```rust
let p = window.popup(pid).unwrap();
p.set_bounds(0.0, 4.0, 220.0, 120.0);   // origin + размер
p.set_anchor(&anchor_btn);              // дескриптор виджета того же окна
p.open();
```

`set_anchor` принимает только проверенный дескриптор: нерезолвимый (чужое
окно, мёртвый) — `false` ещё до обращения к ядру
(`rust/forma/src/popup.rs:113-118`). Невидимый или удалённый anchor закрывает
панель (`src/includes/forma/forma_popup.h:98-103`). `set_placement_area`
включает умное размещение: bounds заданного виджета — допустимая область,
origin флипается у краёв, панель клампится и ужимается, переполнившееся
содержимое остаётся доступным прокруткой; результат пересчитывается каждый
кадр (`src/includes/forma/forma_popup.h:36-44, 106-114`). `clear_anchor` —
отвязка (`rust/forma/src/popup.rs:120`).

## Закрытие

- Программное: `close()` снимает только overlay-флаг и возвращает фокус —
  объект жив и пригоден к повторному `open()` с последними bounds
  (`src/core/components/popup/forma_popup.c:448-457`, канон «close → reopen» —
  `rust/examples/ex03_toolbar_menu.rs:150-166`).
- Автоматическое: клик вне открытой панели (`MOUSE_DOWN`, встроенный press
  отменяется), `Escape` при `close_on_escape`
  (`src/includes/forma/forma_popup.h:59-64`), а также смерть/детач/скрытие
  owner-виджета (корня контента) закрывают панель
  (`src/includes/forma/forma_popup.h:31-34`).
- Уничтожение: `forma_popup_destroy` снимает отписки окна, overlay и поддерево
  контента; вызов из callback traversal исполняется отложенно
  (`src/includes/forma/forma_popup.h:135-139`).

Флаги закрытия переключаются на лету: `set_close_on_outside_click`,
`set_close_on_escape` (`rust/forma/src/popup.rs:129-135`).

## Реентерабельность: обработчик попапа против дерева владельца

Колбэк события исполняется внутри dispatch (`render_depth > 0`), и в этой
фазе ядро отсекает структурные правки активного дерева:
`forma_ui_build`/`forma_ui_add`/`forma_widget_add` отклоняются
(`src/core/ui/forma_ui.c:1255, 1354-1366`), `forma_widget_delete` принимается
отложенно (commit в конце кадра), `forma_ui_popup` в dispatch возвращает NULL
(`src/includes/forma/forma_ui.h:875-877`). Поэтому обработчик кнопки внутри
панели не может «на месте» пересобрать дерево владельца или создать новую
панель — попытка add даст `false` с записью `WIDGET_ADD_FAILED` в
диагностике (`rust/examples/ex09_dynamic_children.rs:136-164`).

Разрешённые действия из callback — `invalidate`, `post`, `request_close`
(`rust/forma/src/window.rs:476-485`). Канон мутации из обработчика:

```rust
// WindowRef берётся ДО подписки: у колбэка нет &mut FormaWindow.
let wref = window.handle();
window.on(FormaEventType::KeyDown, move |_e| {
    wref.post(move || { /* add/delete/set_ui — в drain-фазе следующего кадра */ });
});
```

Задача, поставленная из callback, исполнится в drain-фазе следующего
`render` (до открытия кадра), где структурные мутации законны и видны
traversal этого же кадра (`src/includes/forma/forma_window.h:159-172`).
Пример без `WindowRef` — флаг `Rc<Cell<bool>>` + `window.post` между кадрами
(`rust/examples/ex09_dynamic_children.rs:182-199`, лакуна стенда описана в
шапке файла).

Отдельный риск — уничтожение панели из колбэка её собственного содержимого:
оно откладывается ядром до конца traversal (`src/includes/forma/forma_popup.h:135-139`),
а слой паркует снятые payload'ы до выхода из кадра
(`rust/forma/src/handle.rs:47-96`), так что разрывов нет; id панели после
этого просто перестаёт находиться (`close_popup` — снятие обёртки,
`rust/forma/src/popup.rs:210-218`).

## Примеры и C-двойники

- `rust/examples/ex03_toolbar_menu.rs` — выпадающее меню на якоре, close/reopen
  цикла; `tests/rust_twins/twin_ex03_toolbar_menu.c`.
- `rust/examples/ex07_popup_panel.rs` — декларативная и императивная панели,
  add к хосту, open_at, destroy со сверкой `handle_count`;
  `tests/rust_twins/twin_ex07_popup_panel.c`.
