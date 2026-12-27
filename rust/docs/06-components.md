# Компоненты

Компонент — переиспользуемый фрагмент дерева: не виджет, а узел-инструкция,
который в момент сборки строит содержимое под своим родителем. В ядре это
`FormaUIComponent { build, userdata }` (`forma_ui.h:160-164`), в Rust-слое —
замыкание `FnMut(&mut Host)` (`rust/forma/src/component.rs:22`).

## Что такое компонент

Walker вызывает компонент в точке узла, и тот добавляет детей сам через
`forma_ui_add` (`forma_ui.h:139-141`). Свойств узла у компоненты нет: ядро явно
говорит, что узловых свойств (включая `font`/`font_size`) и `.out` для
`FormaUIComponentNode` не применяются (`forma_ui.h:781-787`), потому что слота
свойств у этого узла нет.

Слой сохраняет эту форму, ничего не добавив сверху: нет обязательного trait, нет
реестра состояний, нет `Default`. Состояние живёт в захватах замыкания — ровно
как в C в `userdata` (`rust/forma/src/component.rs:6-8`).

## Как определить

```rust
// rust/examples/ex25_components_reuse.rs:28-41 (фрагмент)
fn badge(tag: &'static str, log: Rc<RefCell<Vec<String>>>,
         parents: Rc<RefCell<Vec<String>>>) -> FuiComponent {
    FuiComponent::new(move |h: &mut Host| {
        log.borrow_mut().push(format!("build:{tag}"));
        parents.borrow_mut().push(
            h.parent().name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default(),
        );
        h.add(
            FuiBox::new()
                .name(format!("badge_{tag}"))
                .direction(FormaDirection::Horizontal)
                .add(FuiLabel::new().name(format!("badge_{tag}_text")).text("component")),
        );
    })
}
```

`FuiComponent::new` требует `F: FnMut(&mut Host) + 'static`
(`rust/forma/src/component.rs:123-128`): аргумент-замыкание обязателен, нулевого
`new()` нет. Замыкание вызывается синхронно внутри той же materialize-сессии, в
которой строится остальное дерево (`rust/forma/src/component.rs:5-6`).
`from_boxed` (`rust/forma/src/component.rs:131-133`) принимает уже упакованное
замыкание — им пользуется внутренний путь, а не приложение.

Общее состояние нескольких экземпляров — `Rc<RefCell<_>>` в захватах
(`rust/examples/ex25_components_reuse.rs:62-63`); ядро не видит его вообще.

## Как вставить

Компонент — такой же узел-билдер, как `FuiBox`: его кладут в `.add()` родителя
(`rust/examples/ex25_components_reuse.rs:78-80`):

```rust
// rust/examples/ex25_components_reuse.rs:78
.add(FuiBox::new().name("header").add(badge("header", l1, p1)))
```

В `ui!` компонент построить нельзя — это задокументированный гэп SDK, а не
запрет ядра: понижение `Имя[..]` в макете всегда даёт `forma::Имя::new()` без
аргументов (`rust/forma-macros/src/lib.rs:44-52`), а `FuiComponent::new()` без
замыкания не существует; спец-ветки для компонента в макросе нет
(`rust/examples/ex25_components_reuse.rs:14-16`). Значит содержимое компоненты и
места её вставки строятся builder-цепочками; смешивать `ui!` и компоненты в одном
дереве можно — через `.add()` на уже собранном узле.

Дети, объявленные вокруг компоненты, добавляются первыми: `tr_build` сначала
проходит `base.kids` через `add_ref`, потом вызывает замыкание
(`rust/forma/src/component.rs:195-196`, `217-224`). Понижение идёт
последовательными вызовами `forma_ui_add`, а не полем `children`
(`rust/forma/src/component.rs:10-13`).

## Что даёт `Host`

- `parent()` — родительский виджет как проверенный дескриптор
  (`rust/forma/src/component.rs:44-46`); через него доступны все императивные
  операции (`bounds`, `name`, `label_get`, …). Пример различает точки вставки по
  имени родителя (`rust/examples/ex25_components_reuse.rs:31-33`).
- `add(n)` — `forma_ui_add` в родителя (`rust/forma/src/component.rs:60-81`).
  Первая же ошибка ядра запоминается в `err`, и все последующие вызовы `add`
  молча пропускаются: компонент не пытается достраивать отказанное дерево
  (`rust/forma/src/component.rs:61-63`, `77-79`).
- `failed()` — был ли отказ (`rust/forma/src/component.rs:107-110`).
- `window()` — внутренний мост, наружу не отдаётся; сырой указатель окна доступен
  только как `forma::raw::host_window` под фичей `internals`
  (`rust/forma/src/component.rs:48-55`).

## `Tree`, `Store` и кто чем владеет

`Tree` — корень плюс набор дескрипторов сборки
(`rust/forma/src/node.rs:213-216`); он владеет и билдерами, и их payload'ами,
которые обязаны пережить `forma_ui_build` (`rust/forma/src/node.rs:127-140`).
Замыкание компоненты живёт в самом билдере `FuiComponent`, то есть в дереве,
поэтому payload переживает build и умирает вместе с деревом
(`rust/forma/src/component.rs:113-120`).

`Store` — временная арена одной materialize-сессии: C-дескрипторы, массивы детей,
имена, `.out`-ячейки (`rust/forma/src/node.rs:127-140`, `Chunks` 91-125).
`FuiComponent::materialize` кладёт туда три объекта — `Ud{f, kids}`,
`FormaUIComponent{build: Some(tr_build), userdata}` и `FormaUIComponentNode`
(`rust/forma/src/component.rs:145-167`); адреса стабильны, пока жив `Store`, а
сама структура `FormaUIComponent` — не значение, а указатель на него
(`forma_ui.h:786`), поэтому она тоже в корзине.

Компонент материализуется по `&self` (`rust/forma/src/component.rs:145`), а
`add_ref` не изменяет дерево билдера (`rust/forma/src/component.rs:83-85`),
поэтому повторная сборка тем же `Tree` даёт то же содержимое.

## Как экземпляры остаются адресуемыми

Содержимое компоненты — обычные узлы: `Host::add` идёт через `node::cur_store()`
(`rust/forma/src/component.rs:65`), т.е. тем же `Store`, что и остальное дерево.
Значит для узлов внутри компоненты работают те же механизмы адресации:

- `name(...)` попадает в `Store::slot` с той же валидацией (резерв, дубликат,
  занятость) и регистрирует слот
  (`rust/forma/src/node.rs:162-192`; проверка в ex25
  `rust/examples/ex25_components_reuse.rs:95-101`);
- `.out` внутри содержимого разрешён ядром (FUI-05/V-A), слот обнуляется при
  отказе компонента (`forma_ui.h:152-158`);
- подписки из `events:` содержимого получают universal-подписку наравне с остальными
  слотами (`rust/forma/src/popup.rs:398-412`).

Отличие одно: адресуема *начинка*, но не сам узел-компонент — у него нет ни имени,
ни `.out` (`forma_ui.h:781-787`).

## Отказ и паника

Контракт при неудаче задаёт ядро: содержимое, добавленное колбэком этим вызовом,
уничтожается walker'ом (снапшот границы + проверка принадлежности по ObjectId);
отмена откатывается целиком, если в хвосте найден предсуществующий виджет
(re-parent) (`forma_ui.h:142-150`). Самостоятельная очистка не обязательна.

Паника замыкания не уходит в C: `tr_build` оборачивает всё в
`catch_unwind(AssertUnwindSafe)`, запоминает payload через `node::note_panic` и
возвращает `FORMA_UI_ERR_COMPONENT` (`rust/forma/src/component.rs:210-235`,
код ошибки — `forma_ui.h:115`). Наружу она выходит в том же вызове:
`set_ui` возвращает `BuildFailure`, у которого `error` остаётся ядерной
классификацией (`Component`), а `panic` несёт сообщение
(`rust/forma/src/window.rs:192-194`, `rust/forma/src/error.rs:160-164`);
сквозь `run()` та же паника проходит уже как `FormaError::Panicked`
(`rust/forma/src/window.rs:264-281`). Отказ атомарен для
дерева: сборка отклоняется, старое дерево остаётся живым, и компонент не
перестраивается (`rust/examples/ex25_components_reuse.rs:108-121`); утечки payload
при панике в компоненте нет — проверка в
`rust/forma/tests/leak.rs:348-374`.

## Чего в слое нет осознанно

- Нет поддержки компонентов в `ui!` (см. выше) и нет макроса-обёртки над
  `FormaUIComponent` — наружу выходит только тип `FuiComponent`.
- Нет `Default` и `Clone` у `FuiComponent`
  (`rust/forma/src/component.rs:117-120`): экземпляр вставляется в одно место,
  для N мест нужна фабрика (`rust/examples/ex25_components_reuse.rs:28`).
- Нет узловых свойств у компоненты: `.name()` — метода нет, `.events(...)`
  компилируется через `NodeExt` (`rust/forma/src/node.rs:66-78`), но
  `materialize` компоненты таблицу событий не читает
  (`rust/forma/src/component.rs:145-167`) — подписки объявляйте у детей внутри
  `Host::add`.
- Нет ре-парентинга узла-компоненты: перестроить место вставки можно только новой
  сборкой (`set_ui`, `Widget::add_ui`).
