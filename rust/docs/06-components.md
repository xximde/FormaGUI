# Компоненты

Компонент — переиспользуемый фрагмент дерева: не виджет, а узел-инструкция,
который в момент сборки строит содержимое под своим родителем. В ядре это
`FormaUIComponent { build, userdata }` (`forma_ui.h:160-164`), в Rust-слое —
`FormaUIComponent::new(userdata, build)`: типизированный userdata и
колбэк `FnMut(&mut Widget, &mut T) -> Result<(), BuildFailure>` (Р-11,
`rust/forma/src/component.rs:36-60`).

## Что такое компонент

Walker вызывает компонент в точке узла, и тот добавляет детей сам через
`forma_ui_add` (`forma_ui.h:139-141`). Свойств узла у компоненты нет: ядро явно
говорит, что узловых свойств (включая `font`/`font_size`) и `.out` для
`FormaUIComponentNode` не применяются (`forma_ui.h:781-787`), потому что слота
свойств у этого узла нет.

Слой повторяет C-пару 1:1: userdata живёт в компоненте (`Slot<T>` внутри
`Rc<RefCell<…>>`), колбэк получает его вторым аргументом — как `void *userdata`
в C (`rust/forma/src/component.rs:20-46`). Содержимое строится публичным
`parent.ui_add(…)` — тем же вызовом, что и императивная сборка
(`rust/forma/src/widget.rs:129`); скрытого слоя и реестра состояний нет.

## Как определить

```rust
// rust/examples/ex25_components_reuse.rs:27-47 (фрагмент)
type BadgeState = (Rc<RefCell<Vec<String>>>, Rc<RefCell<Vec<String>>>);

fn badge(tag: &'static str, state: BadgeState) -> FuiComponent {
    FuiComponent::new().component(FormaUIComponent::new(
        state,
        move |parent: &mut Widget, st: &mut BadgeState| {
            let (log, parents) = st;
            log.borrow_mut().push(format!("build:{tag}"));
            parent.ui_add(Tree::new(FuiBox::new().name(format!("badge_{tag}")) /* … */))?;
            Ok(())
        },
    ))
}
```

`FormaUIComponent::new` принимает `T: 'static` и
`F: FnMut(&mut Widget, &mut T) -> Result<(), BuildFailure> + 'static`
(`rust/forma/src/component.rs:50-61`); поддержаны именованные функции и
замыкания — тест обоих вариантов `rust/forma/tests/naming.rs:195`. Колбэк
вызывается синхронно трамплином `tr_build` внутри ядерного вызова
(`rust/forma/src/component.rs:91-122`). `Ok(())` — успех; `Err(BuildFailure)`
классифицируется ядром как отказ узла компоненты, паника удерживается
(см. «Отказ и паника»).

Общее состояние нескольких экземпляров — `Rc<RefCell<_>>` внутри userdata;
`Clone` у `FormaUIComponent` разделяет состояние: один клон в нескольких узлах —
аналог одного `static const` C-объекта в нескольких точках вставки
(`rust/forma/src/component.rs:45-48`, `rust/examples/ex25_components_reuse.rs:75`).

## Как вставить

Компонент — такой же узел-билдер, как `FuiBox`: его кладут в `.add()` родителя
(`rust/examples/ex25_components_reuse.rs:83-85`):

```rust
// rust/examples/ex25_components_reuse.rs:83
.add(FuiBox::new().name("header").add(badge("header", mk())))
```

В `ui!` компонент — узел `FuiComponent[component: c]`: единственное свойство —
готовый `FormaUIComponent`, детей у узла нет — содержимое строит колбэк через
`parent.ui_add` (`rust/forma-macros/src/lib.rs:462-483`, Р-11). Позиционное
замыкание в скобках (`FuiComponent[|h| …]`) удалено — макрос отклоняет его с
подсказкой миграции (`rust/forma-macros/src/lib.rs:470-474`); дети под узлом —
тоже ошибка разбора (`rust/forma-macros/src/lib.rs:480-482`). Понижение —
генерическое: узел строится `forma::FuiComponent::new()`, свойство даёт
`.component(c)`. Узел без свойства (`FuiComponent::new()` без `.component`)
материализуется с `component = NULL` — ядро даёт канонический
`ERR_CONFIG_MISSING` на этом узле (`rust/forma/src/component.rs:152-158`,
`src/core/ui/forma_ui.c:478`).

Дети у узла компоненты запрещены — `materialize` компоненты отклоняет
`base.kids` assert'ом, всё содержимое строит колбэк
(`rust/forma/src/component.rs:150-151`).

## Что даёт колбэк

- `parent: &mut Widget` — родительский виджет как проверенный дескриптор; через
  него доступны все публичные операции (`get_bounds`, `get_name`, `label_get`,
  `ui_add`, …). Пример различает точки вставки по имени родителя
  (`rust/examples/ex25_components_reuse.rs:35-38`).
- `userdata: &mut T` — состояние компонента; эксклюзивный доступ на время
  вызова, повторный вход в живой колбэк того же экземпляра паникует `RefCell` и
  классифицируется ядром как отказ компоненты (`rust/forma/src/component.rs:35-40`).
- Возврат `Ok(())` — содержимое построено и принято; `Err(BuildFailure)` —
  отказ: ядро уничтожит построенное колбэком и откажет узлу компоненты.

## `Tree`, `Store` и кто чем владеет

`Tree` — корень плюс набор дескрипторов сборки
(`rust/forma/src/node.rs:296-299`); он владеет и билдерами, и их payload'ами,
которые обязаны пережить `forma_ui_build` (`rust/forma/src/node.rs:156-166`).
Содержимое компоненты строится собственными `ui_add`-сессиями колбэка: каждый
`parent.ui_add` несёт своё дерево со своими payload'ами, которые живут до
явного `forget`/пересборки корня (`rust/forma/src/widget.rs:129-147`). Сам
`FormaUIComponent` (колбэк + userdata) живёт в узле `FuiComponent` внешнего
дерева, а его `Rc`-копия кладётся в `Store` сессии — ядро читает её в пределах
вызова (`rust/forma/src/component.rs:103-113`).

`Store` — временная арена одной materialize-сессии: C-дескрипторы, массивы детей,
имена, `.out`-ячейки (`rust/forma/src/node.rs:182-267`, `Chunks` `:116-155`).
`FuiComponent::materialize` кладёт туда `Rc<RefCell<dyn Call>>`,
`FormaUIComponent{build: Some(tr_build), userdata}` и `FormaUIComponentNode`
(`rust/forma/src/component.rs:136-171`); адреса стабильны, пока жив `Store`, а
сам дескриптор `FormaUIComponent` — не значение, а указатель на него
(`forma_ui.h:786`), поэтому он тоже в корзине.

Компонент материализуется по `&self`
(`rust/forma/src/component.rs:150`), а колбэк получает `&mut T` только на время
вызова, поэтому повторная сборка тем же `Tree` даёт то же содержимое.

## Как экземпляры остаются адресуемыми

Содержимое компоненты — обычные узлы: `parent.ui_add` идёт через
`forma_ui_add` в родителя (`rust/forma/src/widget.rs:129-147`), т.е. виджеты
строятся в том же дереве окна, что и остальное содержимое. Значит для узлов
внутри компоненты работают те же механизмы адресации:

- `name(...)` валидируется и регистрируется тем же механизмом, что и в
  декларативном дереве (резерв, дубликат, занятость)
  (`rust/forma/src/node.rs:228-249`; проверка в ex25
  `rust/examples/ex25_components_reuse.rs:101-103`);
- `.out` внутри содержимого разрешён ядром (FUI-05/V-A), слот обнуляется при
  отказе компонента (`forma_ui.h:152-158`);
- подписки из `events:` содержимого получают universal-подписку наравне с остальными
  слотами (`rust/forma/src/popup.rs:442-466`).

Отличие одно: адресуема *начинка*, но не сам узел-компонент — у него нет ни имени,
ни `.out` (`forma_ui.h:781-787`).

## Отказ и паника

Контракт при неудаче задаёт ядро: содержимое, добавленное колбэком этим вызовом,
уничтожается walker'ом (снапшот границы + проверка принадлежности по ObjectId);
отмена откатывается целиком, если в хвосте найден предсуществующий виджет
(re-parent) (`forma_ui.h:142-150`). Самостоятельная очистка не обязательна.
`Err(BuildFailure)` колбэка сохраняет ядерную классификацию: код отказа
переносится в `FormaUIResult` как есть, нулевой код (успех слоя) поднимается до
`FORMA_UI_ERR_COMPONENT` (`rust/forma/src/error.rs:313-323`).

Паника замыкания не уходит в C: `tr_build` оборачивает всё в
`catch_unwind(AssertUnwindSafe)`, запоминает payload через `node::note_panic` и
возвращает `FORMA_UI_ERR_COMPONENT` (`rust/forma/src/component.rs:158-173`,
`rust/forma/src/node.rs:457-464`, код ошибки — `forma_ui.h:115`). Наружу она
выходит в том же вызове: `ui_build` возвращает `BuildFailure`, у которого
`error` остаётся ядерной классификацией (`Component`), а `panic` несёт сообщение
(`rust/forma/src/window.rs:209-215`, `rust/forma/src/error.rs:177-184`);
сквозь `run()` та же паника проходит уже как `FormaError::Panicked`
(`rust/forma/src/window.rs:296-313`). Отказ атомарен для
дерева: сборка отклоняется, старое дерево остаётся живым, и компонент не
перестраивается (`rust/examples/ex25_components_reuse.rs:114-124`); утечки payload
при панике в компоненте нет — проверка в
`rust/forma/tests/leak.rs:337-373`.

## Чего в слое нет осознанно

- Нет макроса-обёртки над `FormaUIComponent` — наружу выходит пара типов
  `FormaUIComponent` + узел `FuiComponent`; в `ui!` компонент выражается узлом
  `FuiComponent[component: c]` (см. выше).
- Нет `Default` у `FuiComponent`-узла без компонента: пустой узел возможен
  (`FuiComponent::new()`), но содержательный — только через
  `.component(FormaUIComponent::new(…))`; для N мест нужна фабрика или `Clone`
  дескриптора (`rust/forma/src/component.rs:73-82`,
  `rust/examples/ex25_components_reuse.rs:30`).
- Нет узловых свойств у компоненты: `.name()` — метода нет, `.events(...)`
  компилируется через `NodeExt` (`rust/forma/src/node.rs:73-100`), но
  `materialize` компоненты таблицу событий не читает
  (`rust/forma/src/component.rs:136-171`) — подписки объявляйте у детей внутри
  `parent.ui_add`.
- Нет ре-парентинга узла-компоненты: перестроить место вставки можно только новой
  сборкой (`ui_build`, `Widget::ui_add`).
