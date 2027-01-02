# Userdata

C-контракт асимметричен: ядро копирует запись подписки, но не то, на что указывает
`void *userdata` — «userdata не копируются никогда» (`src/includes/forma/forma_ui.h:57`).
Владение payload'ом целиком остаётся на стороне клиента, и клиент обязан гарантировать
две вещи: объект живее ссылки, которую ядро хранит, и освобождается вместе со снятием
подписки, а не после неё.

Safe-слой забирает эту обязанность себе. Ни одна публичная функция слоя не принимает и
не отдаёт `*mut c_void` — измеряет это гейт `rust/tools/pub_surface_scan.py` (RAW=0), а
единственный путь к сырому указателю собран отдельной фичей
(`rust/forma/src/raw.rs:1-8`, `--features internals`). Приложение передаёт только
замыкание `'static`; коробка с ним и есть тот `userdata`, который уходит в ядро.

## Механизмы и их владельцы

| Что связано | Что уходит в C как `userdata` | Владелец коробки | Момент освобождения |
|---|---|---|---|
| именованные слоты декларативного узла (`FuiButton::on_click`) | адрес `Handler` из `Base.h` (`rust/forma/src/gen_nodes.rs:424`, заполнение — `rust/forma/src/gen_nodes.rs:448-449`) | билдер узла → `Tree` → окно (`rust/forma/src/node.rs:18-29`, `rust/forma/src/node.rs:443-452`) | `ui_build` (новое дерево) либо `Drop` окна |
| декларативная таблица событий узла (`.on(...)`) | адрес `EvTable` (`rust/forma/src/events.rs:375-385`, `rust/forma/src/events.rs:410-420`) | тот же билдер (`rust/forma/src/events.rs:329-333`) | вместе с деревом |
| точечный сеттер виджета (`button_set_on_click`) | адрес `Handler` (`rust/forma/src/gen_widgets.rs:76-82`) | sparse-запись слоя `payloads[id].pins` (`rust/forma/src/handle.rs:270-277`) | смерть виджета |
| подписка виджета `Widget::on` | адрес внутренней коробки `BoxedHandler` (`rust/forma/src/widget.rs:47-63`) | `payloads[id].res`, ключ — (виджет, `FormaSubscription`) (`rust/forma/src/handle.rs:408-423`) | `off` — сразу (`rust/forma/src/gen_widgets.rs:119-123`, `rust/forma/src/handle.rs:425-440`), иначе смерть виджета |
| подписка окна `FormaWindow::on` | та же схема | реестр окна (`rust/forma/src/window.rs:402-411`) | `off`/уничтожение окна |
| ресурс на виджете (`set_font`) | не указатель на замыкание, а `Arc`-клон ресурса | `payloads[id].res` (`rust/forma/src/handle.rs:389-395`, `rust/forma/src/widget.rs:71-80`) | смерть виджета |
| шаблон recycler (4 колбэка) | один `RecTpl` на `create`/`bind`/`unbind`/`fill` (`rust/forma/src/handler.rs:150-163`) | запись списка-виджета | снятие шаблона/смерть списка |
| задача `post` | `Box<Task>` (`rust/forma/src/window.rs:619-629`) | ядро до деструктора (`src/includes/forma/forma_window.h:195-221`) | `tr_task_dtor` (`rust/forma/src/window.rs:759-764`) либо отказ постановки |
| колбэк файлового диалога | `PickFn = Option<Box<dyn FnOnce>>` (`rust/forma/src/handler.rs:228-240`) | `pins` окна (`rust/forma/src/window.rs:526-535`, `rust/forma/src/imperative.rs:430-446`) | уничтожение окна |
| публикация в буфер обмена | `Payload` с boxed provider/cleanup и владельцевыми MIME (`rust/forma/src/clipboard.rs:124-141`) | ядро до `cleanup` (`src/includes/forma/forma_clipboard.h:59-68`) | RAII-обёртка `FormaClipboardPublication` (`rust/forma/src/clipboard.rs:164-171`) |

## Почему двойная коробка

В C уходит адрес *внутренней* `Box`, и он стабилен только пока жива внешняя: вектор
билдеров переезжает при росте (`rust/forma/src/handler.rs:17-25`), поэтому одинарная
коробка внутри `Vec` дала бы висячий `userdata` на первом же `push`. Тот же мотив
повторяется в трёх местах, где адрес должен пережить следующий аллоцирующий вызов:
`kids: Vec<Box<dyn Node>>` (`rust/forma/src/node.rs:19`),
`tab: RefCell<Box<EvTable>>` (`rust/forma/src/events.rs:332`) и
`mimes`/`ptrs` публикации буфера обмена (`rust/forma/src/clipboard.rs:130-140`).

## Отказ — не утечка

Коробка пинится только после успешного ответа ядра, а на отказе освобождается в том же
вызове: `if __r { pin(...) }` (`rust/forma/src/gen_widgets.rs:81`),
`if id != 0 { pin_sub(...) }` (`rust/forma/src/widget.rs:59-62`), возврат
`Box::from_raw` при `false` из `forma_window_post_with_dtor`
(`rust/forma/src/window.rs:624-627`), `if ok { self.pin(payload) }`
(`rust/forma/src/imperative.rs:430-446`). Проверка —
`rejected_build_releases_payload` (`rust/forma/tests/leak.rs:168-195`).

## Parking: payload нельзя снять под собственным телом

Ядро копирует запись подписки перед вызовом и перепроверяет живость цели после
(`src/core/events/forma_event.c:410-421`), поэтому колбэк законно уничтожает собственный
виджет. Но тело замыкания в этот момент лежит в коробке, которую `unpin`/prune хотели бы
освободить — вместе с ещё не вызванными подписчиками того же батча. Значит снятие
внутри dispatch паркуется:

```rust
pub(crate) fn release<T: std::any::Any>(v: T) {
    if DISPATCH.with(|d| d.get()) == 0 { drop(v); return; }
    PARKED.with(|p| p.borrow_mut().push(Box::new(v)));
}
```

(`rust/forma/src/handle.rs:82-91`, счётчик входа — `rust/forma/src/handle.rs:59-80`.)
Парк сливается там, где стека ядра под ним уже нет: на выходах из `render`/`wait_event`
и в `Drop` окна (`rust/forma/src/handle.rs:92-98`, `rust/forma/src/window.rs:612-614`).
Каждая точка входа в пользовательский код из ядра поднимает глубину: `guard`
(`rust/forma/src/handler.rs:81-95`), `tr_decl` (`rust/forma/src/events.rs:433-448`),
`tr_task` (`rust/forma/src/window.rs:750-756`).

## Нулевой и чужой указатель

`guard` отвергает нулевой `userdata` до разыменования
(`rust/forma/src/handler.rs:81-85`) — это защита от рассинхронизации связки, а не от
пользовательской ошибки: слой сам решает, какой адрес отдать ядру, и отдаёт ненулевой.
Обратная сторона того же правила — указатель, полученный через `raw`, живёт ровно
столько, сколько объект, чей внутренний мост он раскрывает, и ядром не отслеживается
(`rust/forma/src/raw.rs:9-13`).

## Что захватывать

`'static` обязателен: payload переживает вызов сеттера. `Send` не требуется — и не
помог бы: ядро проверяет поток-владелец и чужому потоку отвечает
`FORMA_UI_ERR_THREAD`, так что общий состояние делят через
`Rc<RefCell<…>>` в пределах UI-потока (`rust/examples/ex05_progress_tasks.rs:31-32`,
`rust/examples/ex02_recycler.rs`), а из рабочего потока передают данные через
`std::sync::mpsc` и `WindowRef::post` (`14-threads.md`). За пределы кадра событие
не выносится: `Event<'a>` живёт на стеке диспетча, наружу выносят скопированные значения
(`07-events.md`).

## Регрессии

`rust/forma/tests/leak.rs` считает записи слоя (`handle_count`,
`rust/forma/src/handle.rs:477`), а не наносекунды:
`subscriptions_do_not_accumulate` (`rust/forma/tests/leak.rs:296`),
`widget_unsubscription_releases_record_at_once` (`rust/forma/tests/leak.rs:322`),
`widget_delete_does_not_accumulate` (`rust/forma/tests/leak.rs:376`),
`popup_destroy_releases_payload` (`rust/forma/tests/leak.rs:196`),
`floatwin_destroy_releases_payload` (`rust/forma/tests/leak.rs:229`),
`owner_destroy_releases_live_vassals` (`rust/forma/tests/leak.rs:483`),
`panic_in_component_releases_payload_once`
(`rust/forma/tests/leak.rs:348-374`). Прогон однопоточный: runtime ядра — процессный
синглтон.

## Чего в слое нет осознанно

- Нет произвольного `userdata`: нельзя прикрепить к виджету `*mut c_void` «как в C» и
  нельзя прочитать payload обратно — связь односторонняя, только `FnMut`/`FnOnce`.
- Нет `take`/`replace` обработчика: замена — это снятие подписки (`off`) и новая
  подписка; старая коробка освобождается по правилу выше.
- Нет ручного освобождения: ядро не вызывает деструктор чужой памяти (кроме `dtor` у
  `post_with_dtor` и `cleanup` у буфера обмена), и слой не заводит для этого публичного
  API — всё привязано к жизненному циклу дескриптора.
- Нет кросс-поточных payload'ов: `Widget`, `WindowRef`, `Popup` — `!Send`, поэтому
  `Box<dyn FnOnce + Send>` поверх ядра не публикуется (`14-threads.md`).

## См. также

- `07-events.md` — два механизма подписки; `13-lifecycle.md` — области владения.
- `12-dynamic.md` — инкрементальные мутации и снимок дескрипторов.
- `14-threads.md` — `post` как единственный кросс-поточный вход.
