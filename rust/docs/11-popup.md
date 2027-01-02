# Popup

`FormaPopup` — плавающая панель поверх основного дерева окна-носителя. Один
тип ядра покрывает три сценария (`src/includes/forma/forma_popup.h:14-44`):

- **Popup** — немодальная панель с anchor-привязкой к виджету или абсолютными
  координатами;
- **Context Menu** — та же панель, открытая у курсора (`open_at`) с
  `close_on_outside_click`;
- **Dialog** — `modal = true`: fullscreen-щит перехватывает весь указатель вне
  панели, Tab-порядок ограничен содержимым.

Safe-слой: owning-обёртка `FormaPopup` и `FormaPopupConfig`
(`rust/forma/src/popup.rs`).

## Конфигурация

`FormaPopupConfig` — точное зеркало полей C-структуры
(`rust/forma/src/popup.rs:28-46`, `src/includes/forma/forma_popup.h:47-69`):
`modal`, `close_on_outside_click`, `close_on_escape`, `background`, `rounding`.
Опциональные доменные поля несут unset внутри своего типа (Р-13): не заданное
поле (`FormaBool` с `set: false` и т.д.) ведёт себя как `false`/стиль окна
по умолчанию.

## Создание

Два пути, оба закрепляют панель за окном:

```rust
// Декларативно: window.ui_popup(config, tree) — owning-обёртка панели.
let mut panel = window.ui_popup(
    FormaPopupConfig { close_on_escape: forma_bool(true), ..Default::default() },
    ui_content_tree)?;

// Императивно: панель без содержимого, наполнение через add.
let mut p2 = window.popup_create(&FormaPopupConfig {
    close_on_outside_click: forma_bool(true),
    ..Default::default()
})?;
```

(`rust/forma/src/popup.rs:246`, `:274`.) Контракт ядра для
`forma_ui_popup`: панель создаётся, единственный корень материализуется под
её контент-хост, но сама панель НЕ открывается; при отказе панель
уничтожается вместе с частичным содержимым, а при dispatch событий вызов
возвращает NULL (`src/includes/forma/forma_ui.h:866-879`). В Rust отказ —
`BuildFailure`, замыкания переданного `Tree` освобождаются вместе с ним
(`rust/forma/src/popup.rs:1-7`).

Контент-хост (`forma_popup_get_content`) — отдельный корень дерева окна,
присоединённый ядром помимо основного (`src/core/components/popup/forma_popup.c:205-220`);
главный traversal его не обходит (`src/includes/forma/forma_popup.h:80-83`),
поэтому наполнение панели идёт через `FormaPopup::add` = `forma_widget_add`
к хосту (`rust/forma/src/popup.rs:227`), а `get_content()` отдаёт его
проверенным дескриптором (`rust/forma/src/popup.rs:138-140`).

Имена содержимого живут в одном пространстве имён с окном: виджеты панели —
узлы дерева носителя. `window.find_widget("pop1_ok")` находит пункт открытой
панели (`rust/examples/ex07_popup_panel.rs:116`), а после уничтожения
панели имя освобождается (`rust/examples/ex07_popup_panel.rs:195-196`).

## Владение: owning-обёртка

`FormaPopup` владеет панелью: `drop` обёртки снимает её
`forma_popup_destroy`'ом вместе с дескрипторами содержимого
(`rust/forma/src/popup.rs:206-225`). Окно-носитель при своей смерти снимает
панели само (`src/core/window/forma_window.c:306`) — `drop` обёртки после
этого гаснет без destroy. Панель живёт до явного `drop`; её идентичность —
ядерный `FormaObjectId` (Р-4), который обёртка хранит, а ядро подтверждает
живость `forma_popup_resolve` по этому id (`rust/forma/src/popup.rs:79`,
`rust/forma/src/handle.rs:460`). Состояние читается `is_open()`
(`rust/forma/src/popup.rs:123`, `false` после `close()` — панель жива и
пригодна к повторному `open()`). Счётчик слоя растёт ровно на одну запись на
панель: содержимое без поведения записей не имеет
(`rust/examples/ex07_popup_panel.rs:92`).

## Геометрия: bounds, anchor, placement area

Открытие требует предварительного успешного `set_bounds` — ядро не выбирает
геометрию само: `forma_popup_open` без bounds отказывает
(`src/includes/forma/forma_popup.h:90-96`, реализация — проверка `bounds_set`,
`src/core/components/popup/forma_popup.c:386-390`; наблюдаемый отказ —
`rust/examples/ex07_popup_panel.rs:95`). Канонический порядок:
`set_bounds` → `set_anchor` → `open`, где x/y из `set_bounds` становятся
смещениями от bounds якоря (`rust/examples/ex07_popup_panel.rs:102-106`).

```rust
let mut p = window.ui_popup(cfg, tree)?;
p.set_bounds(0.0, 4.0, 220.0, 120.0)?;   // origin + размер
p.set_anchor(&anchor_btn)?;              // дескриптор виджета того же окна
p.open()?;
```

`set_anchor` принимает только проверенный дескриптор: нерезолвимый (чужое
окно, мёртвый) — отказ ещё до обращения к ядру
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
  (`src/core/components/popup/forma_popup.c:483-492`, канон «close → reopen» —
  `rust/examples/ex03_toolbar_menu.rs:141-154`).
- Автоматическое: клик вне открытой панели (`MOUSE_DOWN`, встроенный press
  отменяется), `Escape` при `close_on_escape`
  (`src/includes/forma/forma_popup.h:59-64`), а также смерть/детач/скрытие
  owner-виджета (корня контента) закрывают панель
  (`src/includes/forma/forma_popup.h:31-34`).
- Уничтожение: `forma_popup_destroy` снимает отписки окна, overlay и поддерево
  контента; вызов из callback traversal исполняется отложенно
  (`src/includes/forma/forma_popup.h:135-139`).

Флаги закрытия переключаются на лету: `set_close_on_outside_click`,
`set_close_on_escape` (`rust/forma/src/popup.rs:242`, `:183`).

## Реентерабельность: обработчик попапа против дерева владельца

Колбэк события исполняется внутри dispatch (`render_depth > 0`), и в этой
фазе ядро отсекает структурные правки активного дерева:
`forma_ui_build`/`forma_ui_add`/`forma_widget_add` отклоняются
(`src/core/ui/forma_ui.c:1255, 1354-1366`), `forma_widget_delete` принимается
отложенно (commit в конце кадра), `forma_ui_popup` в dispatch возвращает NULL
(`src/includes/forma/forma_ui.h:875-877`). Поэтому обработчик кнопки внутри
панели не может «на месте» пересобрать дерево владельца или создать новую
панель — попытка add даст `false` с записью `WIDGET_ADD_FAILED` в
диагностике (`rust/examples/ex09_dynamic_children.rs:155-165`).

Разрешённые действия из callback — `invalidate`, `post`, `request_close`
через `WindowRef` (`rust/forma/src/window.rs:629-647`). Канон мутации из
обработчика:

```rust
// WindowRef берётся ДО подписки: у колбэка нет &mut FormaWindow.
let wref = window.handle();
window.on(FormaEventType::KeyDown, move |_e| {
    wref.post(move || { /* add/delete/ui_build — в drain-фазе следующего кадра */ });
});
```

Задача, поставленная из callback, исполнится в drain-фазе следующего
`render` (до открытия кадра), где структурные мутации законны и видны
traversal этого же кадра (`src/includes/forma/forma_window.h:225-228`).
Пример без `WindowRef` — флаг `Rc<Cell<bool>>` + `window.post` между кадрами
(`rust/examples/ex09_dynamic_children.rs:185-190`, лакуна стенда описана в
шапке файла).

Отдельный риск — уничтожение панели из колбэка её собственного содержимого:
оно откладывается ядром до конца traversal (`src/includes/forma/forma_popup.h:135-139`),
а слой паркует снятые payload'ы до выхода из кадра
(`rust/forma/src/handle.rs:60-104`), так что разрывов нет; закрытая
и уничтоженная панель опознаётся `is_open() == false` и `get_content() == None`.

## Примеры и C-двойники

- `rust/examples/ex03_toolbar_menu.rs` — выпадающее меню на якоре, close/reopen
  цикла; `tests/rust_twins/twin_ex03_toolbar_menu.c`.
- `rust/examples/ex07_popup_panel.rs` — декларативная (`ui_popup`) и
  императивная (`popup_create`) панели, add к хосту, open_at, `drop` со
  сверкой `handle_count`;
  `tests/rust_twins/twin_ex07_popup_panel.c`.
