# Оконная архитектура

Окно — единица владения всем UI: деревом виджетов, подписками, payload'ами
обработчиков и ресурсами. Safe-слой оборачивает `FormaWindow` ядра типом
`forma::FormaWindow` и не отдаёт наружу ни один указатель: все операции идут
через проверенные дескрипторы (`rust/forma/src/handle.rs`).

## Создание и конфигурация

`FormaWindowConfig` — структура со всеми полями C-структуры `FormaWindowConfig`
без сокращений (`rust/forma/src/window.rs:38`): `title`, `width`, `height`,
`min_width`/`min_height`, `max_width`/`max_height`, `resizable`, `root_color`,
`transparent`, `rounding`. Опциональные доменные поля несут unset внутри своего
типа (`FormaText::Unset`, `FormaBool`/`FormaColor`/`FormaRounding` с `set: false`,
Р-13 — см. `05-types.md`): не заданное поле = zero-init C-структуры, пишется
литералом `resizable: forma_bool(true)`. Значения понижаются до C-дескриптора
только в момент вызова ядра, поэтому строка заголовка не может повиснуть
(`rust/forma/src/window.rs:21-25`).

- `create()` — окно без UI-дерева, эквивалент `forma_window_create`
  (`rust/forma/src/window.rs:79`). Содержимое — отдельный шаг
  `window.ui_build(ui! { … })` (`rust/docs/03-declarative.md`); корень
  `FormaWindow` в `ui!` не поддерживается — макрос отклоняет его с подсказкой
  миграции (`rust/forma-macros/src/lib.rs:495`).

Контракт ядра: config обязателен, NULL отклоняется — в отличие от
`forma_<вид>_create`, где NULL означает умолчания
(`src/includes/forma/forma_window.h:102-106`).

## Единственное основное окно

Runtime ядра — процессный синглтон: `forma_window_create` поднимает его через
`forma_runtime_start` (`src/core/forma.c:61`), а при уже активном runtime
второе основное окно отказывает с `WINDOW_RUNTIME_ALREADY_ACTIVE`
(`src/core/window/forma_window.c:393-405`). Safe-слой превращает NULL в
`FormaError::Create`. Многооконность обеспечивается спутниками
(`10-floating.md`) и попапами (`11-popup.md`). После уничтожения первого окна
runtime возвращается в IDLE (`src/core/window/forma_window.c:343`) и новое
основное окно снова создаётся — поведение закреплено тестом
`rust/forma/tests/multi_window.rs:71-83`.

## Владение окном и деревом

`FormaWindow` владеет:

- деревом `Tree` — владельцем всех замыканий сборки (`rust/forma/src/window.rs:98`);
- подписками окна (`forma_window_on`), которые переживают пересборку дерева и
  потому закреплены за окном, а не за `Tree` (`rust/forma/src/window.rs:100-101`);
- клоном шрифтов, переданных окну как default: ядро хранит указатель на
  ресурс, поэтому Rust обязан держать `Arc`-клон дольше ссылки
  (`rust/forma/src/window.rs:379-387`);
- payload'ами асинхронных операций (нативный диалог) — они освобождаются
  уничтожением окна, даже если колбэк не пришёл (`rust/forma/src/window.rs:105-107`);
- записями панелей попапов в таблице слоя (`rust/forma/src/handle.rs:133-155`);
  owning-обёртка панели хранит ядерный `FormaObjectId` (Р-4). Спутники —
  owning-обёртки в руках приложения, каскадное снятие делает ядро.

`Drop` фиксирует порядок: записи слоя снимаются до `forma_window_destroy`
(`rust/forma/src/window.rs:746-747`). Ядро делает тот же каскад само —
панели и спутники умирают внутри `forma_window_destroy`
(`src/core/window/forma_window.c:279-288`), поэтому двойного
освобождения не бывает, а висячих указателей — тем более.

## ui_build и пересборка

`ui_build(tree)` вызывает `forma_ui_build`. Ядро уничтожает прежнее дерево в
момент установки нового корня (`src/includes/forma/forma_ui.h:822-824`), отказ
создания корня или отказ `set_root` прежнее дерево не трогает
(`rust/forma/src/window.rs:174-188`). Слой добавляет проверки до вызова ядра:
занятость и дубликат имени отсекаются атомарно, дерево остаётся живым
(`FormaError::NameOccupied`, `DuplicateName`); имя вне ядерной грамматики
(включая разрешённый `__fui_*`) отклоняет ядро ERR_CREATE. Подробности и
стоимость — в `12-dynamic.md`.

## Цикл: run() и ручной контур

`run()` — обёртка над дежурным циклом ядра
(`rust/forma/src/window.rs:302-319`):

```rust
window.ui_build(ui! {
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
`run()` как `FormaError::Panicked` (`rust/forma/src/window.rs:296-313`,
`rust/forma/src/node.rs:457-464`); та же паника на границе `ui_build` остаётся
полем `BuildFailure.panic`, а не кодом ядра (`rust/forma/src/error.rs:186-190`).

## Состояния и команды окна

`show`/`hide`/`is_hidden` — запрошенная видимость; `minimize`/`maximize`/
`restore` — асинхронные запросы оконному менеджеру, факт перехода приходит
событием (`src/includes/forma/forma_window.h:394-451`). `get_state()` читает
актуальные флаги (`rust/forma/src/window.rs:349-351`). `request_close()` —
программный аналог кнопки «X»: доставка `WINDOW_CLOSE_REQUESTED`, подписчик
может отменить через `prevent_default`; payload'ы, снятые в обработчике,
освобождаются на выходе из кадра (`rust/forma/src/handle.rs:60-104`). Полный жизненный цикл с проверкой угасания
`is_open` и чистоты реестра — `rust/examples/ex22_window_lifecycle.rs`
(C-двойник `tests/rust_twins/twin_ex22_window_lifecycle.c`).

Resize в отдельном API не нуждается: окно предоставляет корню всю клиентскую
область (`src/includes/forma/forma_window.h:244-268`), а приложение
подписывается на `FormaEventType::WindowResized` — событие несёт логический
размер (`rust/forma/src/events.rs:265`, `src/includes/forma/forma_window.h:503-504`).

## Потоковая модель

Window и всё его содержимое принадлежат одному UI-потоку — тому, который
вызывает `forma_window_render`; прямые вызовы из другого потока не
поддерживаются, единственный потокобезопасный вход — `forma_window_post`
(`src/includes/forma/forma_window.h:175-213`). Ядро проверяет поток-владелец
(`src/core/forma.c:112`) и чужому потоку отказывает через
`FORMA_THREAD_REJECT` (`src/core/forma_internal.h:33`). Поэтому дескрипторы
слоя намеренно не `Send`/`Sync`: `Widget` и `WindowRef` держат
`PhantomData<*mut ()>` (`rust/forma/src/handle.rs:535-540`,
`rust/forma/src/window.rs:585-588`), `FormaPopup` — через владение деревом
`Tree`, а реестры слоя — thread-local (`rust/forma/src/handle.rs:151`).

Из worker-потока легален только `post`: задача исполняется в UI-потоке в
drain-фазе ближайшего `render`, ровно один раз либо с отменой через деструктор
`forma_window_post_with_dtor` (`rust/forma/src/window.rs:622-628`, `:562-577`,
`:680-705`; очередь под блокировкой —
`src/core/window/forma_window.c:1209-1223`). Задача
может выполнять структурные мутации дерева: `forma_widget_add/delete`,
`forma_ui_add/build`, `forma_window_set_root` — до открытия кадра
(`src/includes/forma/forma_window.h:182-190`).

## Защита от use-after-destroy

Идентичность виджета даёт ядро: `Widget` — пара (номер живого окна,
ядёрный `FormaObjectId`), живость подтверждает `forma_widget_resolve`
(`rust/forma/src/handle.rs:570-580`). Ядро выдаёт id монотонно и не
переиспользует их (`src/core/forma.c:159-171`), а переиспользование адреса
окна не оживляет дескрипторы прежнего: номер снимается до destroy
(`rust/forma/src/handle.rs:198-210`). Окна и панели несут ту же ядерную
идентичность (Р-4): `FormaWindow::id` читает `forma_window_get_id`
(`rust/forma/src/window.rs:338`), `forma::resolve_window` отвечает
`forma_window_resolve` (`rust/forma/src/window.rs:668`), обёртка панели
хранит `FormaObjectId`, и живость подтверждает `forma_popup_resolve`
(`rust/forma/src/popup.rs:79`, `rust/forma/src/handle.rs:460`) — панель,
пересозданная на том же адресе памяти, прежний id не оживляет. Обращение к
мёртвому виджету, окну или панели безопасно возвращает `false`/`None` — ни
UB, ни паники. Замыкания, снятые во время dispatch, паркуются и
освобождаются на выходе из кадра, когда стека ядра под ними уже нет
(`rust/forma/src/handle.rs:151`).

## См. также

- `rust/examples/ex23_multi_window.rs` — владелец плюс два спутника (`tests/rust_twins/twin_ex23_multi_window.c`).
- `10-floating.md`, `11-popup.md`, `12-dynamic.md`.
