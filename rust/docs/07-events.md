# События

Слой отдаёт оба механизма ядра — именованные слоты дескрипторов и универсальную
подписку — одним набором типов: `FormaEventType`, `FormaEventTargetKind`,
`Event<'a>`, `Events`, `Pointer`, `KeyInfo`, `Wheel`, `DragInfo`
(`rust/forma/src/events.rs`, ре-экспорт `rust/forma/src/lib.rs:51`).

## Два механизма C

1. Именованные слоты: 10 мышино-драговых полей `FormaUIEvents`
   (`src/includes/forma/forma_ui.h:174-191`) и точечные сеттеры вида
   `forma_button_set_on_click`. Один общий `userdata` на все слоты узла.
2. Универсальная подписка: `forma_widget_on`/`forma_window_on` с `FormaEventType`
   и `FormaSubscription` — покрывает все 21 тип (`forma_event.h:236-257`,
   `rust/forma/src/events.rs:1-11`).

В Rust оба доступны, и у каждого есть императивный двойник:
`Events::on` <-> `Widget::on`/`FormaWindow::on`,
`FuiButton::on_click` <-> `Widget::button_set_on_click`.

## Типы событий

`FormaEventType` — зеркало 21 значения, дискриминанты взяты из C
(`rust/forma/src/events.rs:66-88`). Разделение по адресу доставки задаёт ядро
(`forma_event.h:21-36`):

- widget-level: `MouseMove`, `MouseDown`, `MouseUp`, `MouseDoubleClick`,
  `MouseWheel`, `MouseEnter`, `MouseLeave`, `DragStart`, `DragMove`, `DragEnd`;
- window-level: `KeyDown`, `KeyUp`, `TextInput`, `WindowFocus`, `WindowResized`,
  `WindowCloseRequested`, `DropFile`, `DropText`, `WindowMinimized`,
  `WindowMaximized`, `WindowRestored`.

Смешивать нельзя: `forma_widget_on` с window-level типом отклоняется, кроме
`KeyDown`/`KeyUp`/`TextInput` (исключение EVT-30), а `forma_window_on` с
widget-level типом отклоняется всегда
(`rust/examples/ex10_drop_files.rs:81-88`). Отклонение видно по `Err`
(`FormaError::Event`; мёртвый дескриптор — `FormaError::Stale`):
`Widget::on`/`FormaWindow::on` возвращают `FormaResult<u64>`.

## Что даёт `Event`

`Event<'a>` заимует событие ядра на время диспетча — параметр жизни равен стеку
вызова, наружу обработчик ничего не выносит (`rust/forma/src/events.rs:144-152`,
мотив — `13-15`).

- `kind()` — `Option<FormaEventType>`: число вне 0..=20 даёт `None`
  (`rust/forma/src/events.rs:94-99`, `88-90`).
- `target()` — виджет-мишень как проверенный дескриптор, `None` если мишень окно,
  событие блокировано или мишени не было; `target_kind()` различает `None`/`Blocked`/
  `Widget` (`FormaEventTargetKind`, зеркало forma_event.h:85-89).
- `handled()/set_handled()`, `default_prevented()/prevent_default()`
  (`rust/forma/src/events.rs:177-191`) — два независимых флага: остановка доставки
  остальным подписчикам этого уровня и отмена built-in действия
  (`forma_event.h:176-177`).
- payload-геттеры возвращают `Option` и согласованы с типом: `pointer()`,
  `button()`, `clicks()` (счётчик платформы, `2` — double-click), `wheel() ->
  Option<Wheel>` (`x`/`y`/`flipped`), `key() -> Option<KeyInfo>` (включая `down`),
  `focus_gained()`, `size()`, `drag() -> Option<DragInfo>` (полный payload,
  включая `last_dx`/`last_dy` — forma_event.h:200-211).
- `text()` и `drop_data()` копируют строку в `String`, потому что указатель C
  валиден только до следующего pump-цикла SDL3
  (`rust/forma/src/events.rs:269-290`, `forma_event.h:196-204`).

`KeyInfo` — `keycode: u32`, `scancode: i32`, `mods: u32`, `down: bool`,
`repeat: bool` (полное зеркало union-члена `key`); констант модификаторов слой не
добавляет, `mods` — битовая маска ядра.

## Регистрация

Декларативно, через `.events(...)` узла:

```rust
// Каноническая форма (Р-10): `FuiEvents[…]` понижается в
// `.events(Events::new().on(...))` (rust/forma-macros/src/lib.rs:263-271).
FuiInput[name: "target", placeholder: "focused field",
         events: FuiEvents[on_text_input: move |e| {
             if let Some(s) = e.text() { t.borrow_mut().push(s); }
         }]],
```

Прежняя форма `events: Events::new().on(FormaEventType::TextInput, move |e| …)`
тоже принимается — именно она записана в примере
(`rust/examples/ex10_drop_files.rs:58-61`).

`Events::on` принимает `for<'e> FnMut(Event<'e>) + 'static`
(`rust/forma/src/events.rs:359-365`); повторная подписка на тот же тип заменяет
обработчик, а не добавляет второй (`insert` — `HashMap::insert`,
`rust/forma/src/events.rs:367-372`).

Декларативно, через точечный слот вида (сигнатура — как у C-колбэка, виджет
приходит проверенным дескриптором):

```rust
// rust/examples/ex04_settings.rs:57-58
FuiCheckbox[name: "chk_autostart", checked: false,
            on_change: { move |_w, _v| { *c1.borrow_mut() += 1; } }],
```

Такие сеттеры есть у видов с соответствующим полем дескриптора:
`FuiButton::on_click(Widget)`, `FuiCheckbox::on_change(Widget, bool)`,
`FuiSlider::on_change(Widget, f32)`, `FuiSpinner::on_select(Widget, usize, &CStr)`
(`rust/forma/src/gen_nodes.rs:423-426`, `rust/forma/src/handler.rs:22-25`).

Императивно — `Widget::on`/`FormaWindow::on` с возвратом `FormaResult<u64>`
(отказ ядра не глотается) и
`off` для снятия (`rust/examples/ex10_drop_files.rs:105-108`):

```rust
// rust/examples/ex20_keyboard_focus.rs:76-78
let s_mail_txt = f_mail.on(FormaEventType::TextInput, move |_ev| h.set(h.get() + 1)).expect("подписка");
let s_name_key = f_name.on(FormaEventType::KeyDown, move |_ev| h.set(h.get() + 1)).expect("подписка");
```

## Как таблицы попадают в ядро

`Events` держит `RefCell<Box<EvTable>>` с `HashMap<i32, BoxedHandler>`
(`rust/forma/src/events.rs:315-333`): `Box` даёт стабильный адрес, который уходит
в C как общий `userdata`. При materialize заполняются только те именованные слоты,
на которые есть подписка, и все они указывают на один трамплин `tr_decl`
(`rust/forma/src/events.rs:319-333`), а типы без именованного слота добираются до
`forma_widget_on` уже после сборки (`universal()` —
`rust/forma/src/events.rs:410-420`, постановка — `rust/forma/src/popup.rs:442-466`).
Заполненный слот повторно не подписывается, иначе обработчик вызывался бы дважды
за кадр (`rust/forma/src/events.rs:419-421`).

## Порядок доставки

Событие получает каждый подписчик целевого виджета в порядке регистрации; одно
raw-событие доставляется один раз, дублирования с `on_click`/`on_change` нет
(`forma_event.h:245-249`). `set_handled()` обрезает доставку остальным подписчикам
*этого же уровня* (`forma_event.h:176`), всплытия нет — до родителей событие не
доходит вообще.

Window-level типы идут sink'у и window-подпискам; `KeyDown`/`KeyUp`/`TextInput`
дополнительно попадают виджету с клавиатурным фокусом — после sink и
window-подписок и только если событие не `handled` (мишень в событии остаётся
пустой) (`forma_event.h:21-33`). `WindowCloseRequested` отменяется через
`prevent_default` (`forma_event.h:36-43`, использование
`rust/examples/ex09_dynamic_children.rs:136-143`); для `WindowMinimized`/
`WindowMaximized`/`WindowRestored` и `Drop*` отменять нечего
(`forma_event.h:45-52`).

Отписка изнутри диспетча откладывается до конца кадра, вне диспетча действует
сразу; подписка, сделанная во время доставки, текущее событие не получает
(`forma_event.h:253`, `264-268`).

## Реентерабельность

Из обработчикаStructural-мутации расслоены по риску (`forma_widget.c:380-397`,
проверено в `rust/examples/ex09_dynamic_children.rs:133-160`):

- `delete()` — разрешён, исполняется отложенно (commit в конце кадра);
- `add()` к активному родителю — отклонён (в журнале
  `FormaDiagReason::WIDGET_ADD_FAILED` + cause LIFECYCLE,
  `rust/examples/ex09_dynamic_children.rs:160-164`);
- `on`/`off`, focus API — разрешены (`forma_event.h:228-231`);
- `forma_window_render` повторно — запрещён, отклоняется render guard
  (`forma_event.h:230-231`);
- замена корня из обработчика — `FORMA_UI_ERR_ROOT_INSTALL`
  (`forma_ui.h:843-844`), `forma_ui_add` в диспетче — `FORMA_UI_ERR_ADD`
  (`forma_ui.h:856-863`).

Канонический путь «добавить из обработчика» — задача на drain-фазу следующего
кадра. `FormaWindow::post` требует `&FormaWindow`, которого у колбэка нет
(`rust/examples/ex09_dynamic_children.rs:15-18`), для этого слой даёт ручку
`WindowRef`: `window.handle()` (`rust/forma/src/window.rs:333-337`), методы
`invalidate`/`request_close`/`post`/`find` (`rust/forma/src/window.rs:680-742`).
Ручка — ядерный `FormaObjectId` окна, а не указатель: после уничтожения окна
ядерный реестр её больше не разрешает, и методы ручки отвечают
`false`/`None`/`Err(Stale)`.

## Паники

Каждый трамплин обернут в `catch_unwind(AssertUnwindSafe)`, паника не
раскручивается сквозь C-стек: `guard` для именованных обработчиков и подписок
(`rust/forma/src/handler.rs:81-95`), `tr_event` (`rust/forma/src/handler.rs:139-148`),
`tr_decl` (`rust/forma/src/events.rs:433-448`), `tr_build` для компоненты
(`rust/forma/src/component.rs:158-173`). Записанный payload откладывается через
`node::note_panic` (`rust/forma/src/node.rs:521-533`) и поднимается наружу на
выходе из ядра: `run()` отдаёт `FormaError::Panicked`, а сборочные точки
(`ui_build()`, `ui_add()`, `ui_floatwin()`) — `BuildFailure` с обоими фактами,
ядерным `error` и `panic` (`rust/forma/src/window.rs:209-215`,
`rust/forma/src/widget.rs:174-180`, `rust/forma/src/error.rs:43-45`). Снимается
корзина целиком тем же вызовом, который её поднял
(`node::first_panic`, `rust/forma/src/node.rs:531-545`), иначе остаток был бы
приписан следующему, успешному вызову. Обработчик,
вызванный ядром напрямую, не имеет где вернуться: паника в подписке
декларативного слота видна только как `Panicked` на ближайшей точке выхода.

## Чего в слое нет осознанно

- Нет события о фокусе виджета: 21 тип включают только `WindowFocus`
  (`forma_event.h:54-78`), Tab-навигация доказывается сменой фокус-виджета
  (`rust/examples/ex20_keyboard_focus.rs:10-14`).
- Нет синтетического ввода: обработчики в headless-кадрах не вызываются
  (`rust/examples/ex09_dynamic_children.rs:19-20`).
- Нет всплытия, capture-фазы и приоритетов подписок — только порядок регистрации.
- Нет `Send`/`'static` для `Event`: он живёт на стеке диспетча
  (`rust/forma/src/events.rs:144-147`); за пределы кадра выносите скопированные
  данные.

## Чем проверено

Подписки, отказ по скоупу типа и reentrancy закрыты батареями
(`rust/forma/tests/reentrancy.rs`, `rust/forma/tests/imperative.rs`,
`rust/forma/tests/leak.rs`) и живым прогоном: 26 потребительских примеров
(`rust/examples`) плюс два примера самого слоя — `e01_imperative` (цепочка
«`on_click` на builder'е → dispatch → счётчик в замыкании»,
`rust/forma/examples/e01_imperative.rs:51`) и `e02_ui_macro`. Прогон —
`python rust/tools/run_examples.py`, где `[skip]` засчитывается как неуспех.
