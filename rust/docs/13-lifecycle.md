# Владение и жизненный цикл объектов

Safe-слой различает три области владения, и ни одна из них не передаёт наружу
указатель: описание UI (`Tree` и билдеры узлов) принадлежит приложению, объекты
виджетов принадлежат ядру, а записи о поведении (замыкания обработчиков,
подписки, ресурсы) — thread-local таблице слоя (`rust/forma/src/handle.rs:139-152`).
Сшивает их проверенный дескриптор `Widget`.

## Дескриптор вместо ручки

`Widget` — это `Copy`-пара (номер живого окна, ядерный `FormaObjectId`), без
указателя на виджет (`rust/forma/src/handle.rs:535-540`):

```rust
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Widget {
    pub(crate) win_seq: u64,
    /// Ядреный `FormaObjectId`; `0` — дескриптор-заглушка, нерезолвимый никогда.
    pub(crate) id: u64,
    _ui_thread: PhantomData<*mut ()>,
}
```

`FormaObjectId` — `uint64_t`, выдаётся монотонно, никогда не переиспользуется,
`0` означает «объекта нет» (`src/includes/forma/forma_types.h:27`,
`src/core/forma.c:165-171`); id присваивается при инициализации виджета и
переживает reparent, смену имени, скрытие и пересборку
(`src/core/object/forma_object.c`, `tests/test_widget_identity.c:83-118`).
Живость отвечает ядро: `forma_widget_resolve(window, id)`
(`src/includes/forma/forma_widget.h:44`), обёртка — `Widget::is_alive`
(`rust/forma/src/handle.rs:594-596`). Реестра дескрипторов в слое нет вовсе,
поэтому `forma::handle_count()` считает только поведенческие записи
(`rust/forma/src/handle.rs:215-230`). Окна и панели несут ту же ядерную
идентичность (Р-4): `FormaWindow::id` и `forma::resolve_window` читают и
разрешают `forma_window_get_id`/`forma_window_resolve`
(`rust/forma/src/window.rs:338`, `:668`), обёртка панели хранит ядерный id,
живость подтверждает `forma_popup_resolve` (`rust/forma/src/popup.rs:95`,
`rust/forma/src/handle.rs:460`); номер окна в дескрипторах — внутренний
ключ слоя, источник идентичности для всех трёх типов — ядро.

## Три области владения

| Область | Владелец | Освобождается |
| --- | --- | --- |
| билдеры узлов и их замыкания | `Tree` (`rust/forma/src/node.rs:443-452`) | `ui_build` (новое дерево), `Drop` окна |
| transient-данные сборки: имена, массивы детей, `.out`-ячейки | `Store` — bump-арена `Chunks` (`rust/forma/src/node.rs:182-267`, `:130-155`) | конец вызова `ui_build` (`rust/forma/src/window.rs:132-176`) |
| объекты виджетов, дерево, layout | ядро | `forma_ui_build` при замене корня, `forma_widget_delete`, уничтожение окна |
| payload'и поведения, привязанные ресурсы | таблица слоя `REG` (`rust/forma/src/handle.rs:152`) | `prune`, `forget_widget`, `unreg_window`, `unpin` |

`Store` живёт только внутри одной materialize-сессии: ядро читает указатели на
имена и `.out`-ячейки во время `forma_ui_build`, поэтому блоки арены не
перемещаются при росте (`rust/forma/src/node.rs:113-115`).

## Что делает дескриптор мёртвым

Дескриптор гаснет, когда ядро перестало разрешать его id: виджет удалён, дерево
замещено, окно уничтожено, панель попапа закрыта, спутник снят. Обращение к
мёртвому дескриптору безопасно: getters отдают `None`, мутации — `false`, ни
паники, ни обращения к освобождённой памяти
(`rust/forma/src/handle.rs:500-569`). Единственное место, где мёртвый
дескриптор превращается в типизированную ошибку, — `Widget::ui_add`
(`rust/forma/src/widget.rs:96-106`, `FormaError::Stale`).

Границы закреплены тестами: `rust/forma/tests/naming.rs:54` (безымянные узлы
живы без имени), `rust/forma/tests/imperative.rs:80` (безымянный созданный
виджет забывается со смертью окна), `rust/forma/tests/multi_window.rs:144`
(дескриптор разрешается только в своём окне).

## Отложенное уничтожение

`forma_widget_delete` вне кадра снимает узел сразу, внутри активного кадра или
`mutation_scope` — ставит в очередь мутаций (`src/includes/forma/forma_widget.h:137`,
`src/core/widgets/forma_widget.c:601-640`), а фиксация идёт в
`forma_tree_commit_mutations` в порядке REPARENT → DELETE → VISIBILITY
(`src/core/tree/forma_tree.c:444-488`). Пока запись в очереди, виджет не
резолвится по id и не находится по имени
(`tests/test_widget_identity.c:182-207`) — то есть «уже мёртв» для слоя, хотя
память ещё не освобождена.

Слой не ждёт фиксации: успешный `Widget::delete` снимает payload'ы сразу
(`rust/forma/src/handle.rs:468-472`), а остальное добирает сборщик. Из-за
очереди освобождение у линкованного Recycler видно после ближайшего кадра, а не
внутри вызова (`rust/forma/tests/imperative.rs:392-401`,
`src/core/components/recycler/forma_recycler.c:1979-1983`).

## Пересборка и имена

`forma_ui_build` не атомарна: прежний корень снимается до сборки детей, отказ
валидации после установки оставляет окно без корня
(`src/includes/forma/forma_ui.h:820-839`), а отказ создания корня или
`set_root` прежнее дерево не трогает. Слой добавляет проверку до входа в ядро:
`name_occupied` — имя держит живой виджет прежнего дерева, поэтому пересборка с
тем же именем отклоняется и старое UI сохраняется
(`rust/forma/src/error.rs:57-60`, `rust/forma/tests/naming.rs:188`).

Пространство имён окна: имена уникальны в пределах дерева, грамматика ядра
`^[a-z0-9_]+$` (`src/includes/forma/forma_widget.h:54`); резервов слой не
добавляет — `__fui_` разрешён как любое имя, проходящее грамматику
(`rust/forma/src/imperative.rs:38-46`, `rust/forma/tests/naming.rs:212-216`).

После каждой сборки слой безусловно запускает сборщик таблицы
(`rust/forma/src/window.rs:160-176`): стоимость —
O(число поведенческих виджетов) одиночных ядерных резолвов, независимо от
размера дерева (`rust/forma/src/handle.rs:442-450`). Прежнее описание дерева
освобождается присваиванием `self.tree = Some(tree)`
(`rust/forma/src/window.rs:177-183`).

## Переиспользование адреса

Три механизма закрывают три разных способа «оживить» старую ручку:

- адрес `FormaWindow` переиспользуется аллокатором — слой выдаёт окну
  монотонный номер `win_seq` и снимает его до `forma_window_destroy`
  (`rust/forma/src/handle.rs:176-206`, `rust/forma/src/window.rs:604-612`);
- `FormaObjectId` не переиспользуется ядром никогда, насыщение счётчика даёт id
  `0` и отказ создания (`src/core/forma.c:165-171`);
- спутники и панели несут ядерную идентичность (Р-4): их `FormaObjectId`
  назначается ядром монотонно и не переиспользуется — `FormaWindow::id`
  (`rust/forma/src/window.rs:338`), `FormaPopup::id`
  (`rust/forma/src/popup.rs:95`).

Уничтоженное окно не оживляет дескрипторы прежнего, а освободившееся имя не
делает старый дескриптор валидным — закреплено в
`tests/test_widget_identity.c:209-244`.

## Drop против сборщика

Замыкания, снятые во время dispatch, освободить на месте нельзя: под этим
кадром ещё лежит исполняемое тело, поэтому они паркуются (`release`) и
выгружаются на безопасной точке — выходе из `wait_event`, `render` или
уничтожении окна (`rust/forma/src/handle.rs:49-98`,
`rust/forma/src/window.rs:301, 289, 556`).

```rust
impl Drop for FormaWindow {
    fn drop(&mut self) {
        self.popups.clear();
        drop(std::mem::take(&mut self.sats));
        handle::unreg_window(self.seq);
        unsafe { f::forma_window_destroy(self.win) };
        self.subs.borrow_mut().clear();
        self.pins.borrow_mut().clear();
        self.tree = None;
        handle::flush_parked();
    }
}
```

Порядок здесь — часть контракта: панели и спутники умирают до владельца, номер
окна снимается до уничтожения (иначе разбор таблицы живых окон обратился бы к
уже мёртвому дереву), а припаркованные коробки выгружаются последними — иначе
остались бы висеть до следующего окна на этом потоке
(`rust/forma/src/window.rs:442-462`). `FormaPopup::Drop` повторяет ту же
логику: `forma_popup_destroy` → `forget_popup` → снятие дескрипторов
(`rust/forma/src/popup.rs:208-215`).

Поскольку `Widget` — `Copy`, `Vec::clear()` ничего в слое не освобождает:
учёт ведётся по ядреной живости, а не по числу копий дескриптора.

## Как убедиться, что накопления нет

`rust/forma/tests/leak.rs` подменяет аллокатор счётчиком живых выделений и
освобождений (`rust/forma/tests/leak.rs:27-92`) и сравнивает до/после цикла три
величины: живые аллокации, живые байты, `handle_count()`. Тесты
`rebuild_does_not_accumulate`, `rejected_build_releases_payload`,
`popup_destroy_releases_payload`, `floatwin_destroy_releases_payload`,
`window_destroy_releases_everything`, `subscriptions_do_not_accumulate`,
`widget_delete_does_not_accumulate`, `mixed_lifecycle_stays_flat`,
`owner_destroy_releases_live_vassals` требуют нулевую дельту. Прогон — из
`rust/`, однопоточный, потому что runtime ядра — процессный синглтон:

```bash
cargo test --test leak -- --test-threads=1 --nocapture
```

## См. также

- `09-windows.md` — владение окном; `10-floating.md`, `11-popup.md`.
- `12-dynamic.md` — инкрементальные мутации; `14-threads.md`, `15-errors.md`.
