# Оконная архитектура

Окно — единица владения всем UI: деревом виджетов, подписками, payload'ами
обработчиков и ресурсами. Safe-слой оборачивает `FormaWindow` ядра типом
`forma::FormaWindow` и не отдаёт наружу ни один указатель: все операции идут
через проверенные дескрипторы (`rust/forma/src/handle.rs`).

## Создание и конфигурация

`FormaWindowConfig` — билдер со всеми полями C-структуры `FormaWindowConfig`
без сокращений (`rust/forma/src/window.rs:27`): `title`, `width`, `height`,
`min_width`/`min_height`, `max_width`/`max_height`, `resizable`, `root_color`,
`transparent`, `rounding`. Значения понижляются до C-дескриптора только в
момент вызова ядра, поэтому строка заголовка не может повиснуть
(`rust/forma/src/window.rs:21-25`).

- `create()` — окно без UI-дерева, эквивалент `forma_window_create`
  (`rust/forma/src/window.rs:86`).
- `build(tree)` — создать и сразу собрать дерево (`rust/forma/src/window.rs:107`).
- `ui! { FormaWindow[…] { … } }` понижается ровно в `create() + set_ui()`
  (`rust/forma-macros/src/lib.rs:201-205`); значение макроса —
  `FormaResult<FormaWindow>` (см. `rust/forma/examples/e02_ui_macro.rs:32-39`).

Контракт ядра: config обязателен, NULL отклоняется — в отличие от
`forma_<вид>_create`, где NULL означает умолчания
(`src/includes/forma/forma_window.h:102-106`).

## Единственное основное окно

Runtime ядра — процессный синглтон: `forma_window_create` поднимает его через
`forma_runtime_start` (`src/core/forma.c:61`), а при уже активном runtime
второе основное окно отказывает с `WINDOW_RUNTIME_ALREADY_ACTIVE`
(`src/core/window/forma_window.c:362-374`). Safe-слой превращает NULL в
`FormaError::Create`. Многооконность обеспечивается спутниками
(`10-floating.md`) и попапами (`11-popup.md`). После уничтожения первого окна
runtime возвращается в IDLE (`src/core/window/forma_window.c:317`) и новое
основное окно снова создаётся — поведение закреплено тестом
`rust/forma/tests/multi_window.rs:71-83`.

## Владение окном и деревом

`FormaWindow` владеет:

- деревом `Tree` — владельцем всех замыканий сборки (`rust/forma/src/window.rs:122`);
- подписками окна (`forma_window_on`), которые переживают пересборку дерева и
  потому закреплены за окном, а не за `Tree` (`rust/forma/src/window.rs:124-125`);
- клоном шрифтов, переданных окну как default: ядро хранит указатель на
  ресурс, поэтому Rust обязан держать `Arc`-клон дольше ссылки
  (`rust/forma/src/window.rs:379-387`);
- payload'ами асинхронных операций (нативный диалог) — они освобождаются
  уничтожением окна, даже если колбэк не пришёл (`rust/forma/src/window.rs:129-131`);
- спутниками и панелями попапов (`rust/forma/src/window.rs:137, 142`).

`Drop` фиксирует порядок: панели и спутники умирают до
`forma_window_destroy` владельца, номер окна снимается с таблицы живых окон
перед уничтожением (`rust/forma/src/window.rs:442-461`). Ядро делает тот же
каскад само (`src/core/window/forma_window.c:261, 279`), поэтому двойного
освобождения не бывает, а висячих указателей — тем более.

## set_ui и пересборка

`set_ui(tree)` вызывает `forma_ui_build`. Ядро уничтожает прежнее дерево в
момент установки нового корня (`src/includes/forma/forma_ui.h:822-824`), отказ
создания корня или отказ `set_root` прежнее дерево не трогает
(`rust/forma/src/window.rs:174-188`). Слой добавляет проверки до вызова ядра:
занятость/дубликат/резерв имени отсекаются атомарно, дерево остаётся живым
(`FormaError::NameOccupied`, `DuplicateName`, `ReservedName`). Подробности и
стоимость — в `12-dynamic.md`.

## Цикл: run() и ручной контур

`run()` — обёртка над дежурным циклом ядра
(`rust/forma/src/window.rs:270-287`):

```rust
window.set_ui(ui! {
    FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0] {
        FuiLabel[name: "tick", text: "nominal", width: FormaSize::Fill],
    }
})?;
window.run()?; // wait_event(FORMA_WINDOW_WAIT_FOREVER) + render, пока is_open
```

`wait_event`, `render`, `invalidate` и `post` остаются публичными, чтобы цикл
можно было собрать самому (`rust/forma/src/window.rs:294-314`); рабочий
пример — `rust/examples/ex24_manual_loop.rs` (C-двойник
`tests/rust_twins/twin_ex24_manual_loop.c`). Контракт ядра: `invalidate`
обязательна после любых изменений между кадрами, иначе `wait_event` не
проснётся (`src/includes/forma/forma_window.h:113-152`). Паника
пользовательского обработчика через C-стек не выпускается и поднимается из
`run()` как `FormaError::Panicked` (`rust/forma/src/window.rs:264-281`,
`rust/forma/src/node.rs:393-402`); та же паника на границе `set_ui` остаётся
полем `BuildFailure.panic`, а не кодом ядра (`rust/forma/src/error.rs:160-164`).

## Состояния и команды окна

`show`/`hide`/`is_hidden` — запрошенная видимость; `minimize`/`maximize`/
`restore` — асинхронные запросы оконному менеджеру, факт перехода приходит
событием (`src/includes/forma/forma_window.h:380-430`). `state()` читает
актуальные флаги (`rust/forma/src/window.rs:349-351`). `request_close()` —
программный аналог кнопки «X»: доставка `WINDOW_CLOSE_REQUESTED`, подписчик
может отменить через `prevent_default`; освобождение — на выходе из кадра
(`rust/forma/src/window.rs:320`). Полный жизненный цикл с проверкой угасания
`is_open` и чистоты реестра — `rust/examples/ex22_window_lifecycle.rs`
(C-двойник `tests/rust_twins/twin_ex22_window_lifecycle.c`).

Resize в отдельном API не нуждается: окно предоставляет корню всю клиентскую
область (`src/includes/forma/forma_window.h:229-232`), а приложение
подписывается на `FormaEventType::WindowResized` — событие несёт логический
размер (`rust/forma/src/events.rs:178`, `src/includes/forma/forma_window.h:482-486`).

## Потоковая модель

Window и всё его содержимое принадлежат одному UI-потоку — тому, который
вызывает `forma_window_render`; прямые вызовы из другого потока не
поддерживаются, единственный потокобезопасный вход — `forma_window_post`
(`src/includes/forma/forma_window.h:154-191`). Ядро проверяет поток-владелец
(`src/core/forma.c:112`) и чужому потоку отказывает через
`FORMA_THREAD_REJECT` (`src/core/forma_internal.h:33`). Поэтому дескрипторы
слоя намеренно не `Send`/`Sync`: `Widget`, `Popup` и `WindowRef` держат
`PhantomData<*mut ()>` (`rust/forma/src/handle.rs:391-396`,
`rust/forma/src/window.rs:489`), а реестры слоя — thread-local
(`rust/forma/src/handle.rs:128`).

Из worker-потока легален только `post`: задача исполняется в UI-потоке в
drain-фазе ближайшего `render`, ровно один раз либо с отменой через деструктор
`forma_window_post_with_dtor` (`rust/forma/src/window.rs:327, 466-474`;
очередь под блокировкой — `src/core/window/forma_window.c:1121`). Задача
может выполнять структурные мутации дерева: `forma_widget_add/delete`,
`forma_ui_add/build`, `forma_window_set_root` — до открытия кадра
(`src/includes/forma/forma_window.h:160-168`).

## Защита от use-after-destroy

Идентичность виджета даёт ядро: `Widget` — пара (номер живого окна,
ядёрный `FormaObjectId`), живость подтверждает `forma_widget_resolve`
(`rust/forma/src/handle.rs:434-444`). Ядро выдаёт id монотонно и не
переиспользует их (`src/core/forma.c:159-171`), а переиспользование адреса
окна не оживляет дескрипторы прежнего: номер снимается до destroy
(`rust/forma/src/handle.rs:171-206`). Обращение к мёртвому виджету или мёртвому
окну безопасно возвращает `false`/`None` — ни UB, ни паники. Замыкания, снятые
во время dispatch, паркуются и освобождаются на выходе из кадра, когда стека
ядра под ними уже нет (`rust/forma/src/handle.rs:47-96`).

## См. также

- `rust/examples/ex23_multi_window.rs` — владелец плюс два спутника (`tests/rust_twins/twin_ex23_multi_window.c`).
- `10-floating.md`, `11-popup.md`, `12-dynamic.md`.
