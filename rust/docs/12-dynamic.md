# Динамические интерфейсы

Интерфейс меняется в рантайме пятью способами разного калибра — от точечного
сеттера до полной пересборки дерева. Выбор определяет цену: по числу
аллокаций, по живости дескрипторов и по требованиям к имени.

1. Свойство виджета: `label_set`, `button_set`, `box_set`, `set_background`,
   `set_tooltip` — каждое обращение резолвит дескриптор, мёртвый объект даёт
   `false` (никакой устаревший указатель не разыменовывается).
2. Структурная правка: `Widget::add`, `reparent`, `delete`, `detach`/`attach`
   (`forma_widget_*`), `ui_add` — декларативный узел в живой parent (`rust/forma/src/widget.rs:129`).
3. Полная пересборка: `FormaWindow::ui_build`.
4. Виртуализированный список: `FuiRecycler` + `FormaTemplate`.
5. Компоненты: `FuiComponent` — переиспользуемый фрагмент сборки.

## Полная пересборка: ui_build

Контракт ядра: `forma_ui_build` создаёт новый корень ДО замены прежнего,
прежнее дерево уничтожается в момент установки, rebuild не атомарен — отказ в
середине отката не даёт (`src/includes/forma/forma_ui.h:820-839`). Отсюда
следствия, которые слой делает наблюдаемыми:

- Имена уникальны на окно, новый корень создаётся до гибели старого дерева,
  поэтому пересборка с тем же именем отклоняется: слой проверяет это до вызова
  ядра и возвращает `FormaError::NameOccupied` атомарно — прежнее дерево и
  дескрипторы живы (`rust/forma/src/node.rs:236-246`,
  `rust/forma/src/node.rs:236-246`). Правило для вкладок: уникальные имена на
  каждую вкладку, освобождённые пересборкой имена снова свободны
  (`rust/examples/ex06_rebuild_tabs.rs:88-128`, `tests/rust_twins/twin_ex06_rebuild_tabs.c`).
- `DuplicateName` (два узла одним именем в одном дереве) — проверка слоя,
  ядро не вызывается
  (`rust/forma/src/node.rs:236-246`, `rust/examples/ex06_rebuild_tabs.rs:131-146`);
  имена вне ядерной грамматики `^[a-z0-9_]+$` отклоняет ядро при сборке
  (ERR_CREATE; префикс `__fui_` разрешён).
- Отказ ядра после установки корня оставляет окно без дерева; это видно по
  `BuildFailure::root_lost` (`rust/forma/src/error.rs:140-154`). Если потеря
  текущего UI недопустима, ядро рекомендует инкрементальные правки вместо
  пересборки (`src/includes/forma/forma_ui.h:836-839`). Причину отказа ищут в
  diag-журнале через `BuildFailure::diag_record()` (`rust/forma/src/error.rs`).

## Живость дескрипторов после пересборки

Дескриптор `Widget` — пара (окно, ядерный `FormaObjectId`), а не имя и не
указатель (`rust/forma/src/handle.rs:532-540`). Ядро выдаёт id монотонно и не
переиспользует (`src/core/forma.c:159-171`), поэтому:

```rust
let title = window.find_widget("tab1_title").unwrap(); // до пересборки
window.ui_build(tab2_tree)?;                            // tab1 умер
assert!(!title.is_alive());                             // forma_widget_resolve = NULL
let back = window.find_widget("tab1_title");            // после возврата tab1 — новый объект, новый id
```

Старый дескриптор после смерти никогда «не обновится» виджетом с тем же id —
ложной живости нет по построению (`rust/forma/src/handle.rs:5-23`). Дескрипторы
последней успешной сборки, в порядке обхода, лежат в `window.widgets()`
(`rust/forma/src/window.rs:262-266`); повторный поиск по имени выдаёт новый
дескриптор того же ядреного id — дескриптор это значение `(окно, id)`, а не запись
в реестре, поэтому накапливаться нечему (`rust/forma/src/window.rs:264-266`).
Содержимое открытой popup-панели пересборку не касается: хост панели —
отдельный корень дерева окна (`rust/forma/src/popup.rs:229-234`).

## Стоимость пересборки

За один `ui_build`: materialize-сессия (bump-арена `Store` с transient-временем
жизни — дескрипторы, массивы детей, имена живут только внутри вызова,
`rust/forma/src/node.rs:156-166`), создание новых и уничтожение старых виджетов
в ядре, затем `handle::prune` — снятие payload'ов умерших. Стоимость сборщика —
O(число поведенческих виджетов) одиночных ядерных резолвов, а не O(размера
дерева); виджеты без поведения в слое не записаны вовсе
(`rust/forma/src/handle.rs:442-450`). Узлы без имени не аллоцируют ничего сверх
слота materialize (`rust/forma/src/node.rs:162-168`). Для частых изменений
выгоднее `add`/`delete`/`ui_add` и Recycler, чем полная пересборка.

## Правки из обработчиков событий

Внутри dispatch (`render_depth > 0`) расслоение по риску фиксировано ядром:
`forma_widget_add` к активному родителю отклонён (кроме fill-фазы Recycler),
`forma_ui_add` и `forma_ui_build` в кадре тоже (`src/core/ui/forma_ui.c:1255,
1354-1366`); `forma_widget_delete` принят отложенно с commit в конце кадра.
Канонический путь добавления — `window.post`: задача исполняется в drain-фазе
следующего кадра, где add законен и попадает в layout того же кадра
(`src/includes/forma/forma_window.h:159-172`).

Всё это прогоняет `rust/examples/ex09_dynamic_children.rs`
(`tests/rust_twins/twin_ex09_dynamic_children.c`): наблюдаемый отказ add из
callback (`WIDGET_ADD_FAILED`/`LIFECYCLE`, `rust/examples/ex09_dynamic_children.rs:155-165`),
отложенный delete, добавление через post с проверкой `get_bounds()` строки. Из
колбэка доступен `WindowRef::post` — ручка окна, переживающая заимствование,
но не уничтожение окна (`rust/forma/src/window.rs:529-537`).

## Виртуализированные списки: Recycler

`FormaRecycler` — специализированный Box: в дереве существуют только
экземпляры видимой области плюс overscan, логические записи виджетов не
имеют, данными ядро не владеет и не копирует — bind читает запись по индексу
из пользовательского хранилища (`src/includes/forma/forma_recycler.h:16-47`).
Диапазон видимых записей — бинарный поиск по префиксным суммам, линейного
обхода на кадр нет (`src/includes/forma/forma_recycler.h:38-40`).

Каркас описывается декларативно, строки — шаблоном:

```rust
window.ui_build(ui! {
    FuiBox[name: "root", direction: FormaDirection::Vertical] {
        FuiRecycler[name: "crew", width: FormaSize::Fill, height: FormaSize::Fill,
                    direction: FormaDirection::Vertical, default_item_height: 28.0,
                    max_instances: 6, scrollable: true, clip: true, overscan: 60.0],
    }
})?;
let list = window.find_widget("crew").unwrap();
list.add_template(FormaTemplate::new(
    1,                                   // template_id > 0, уникален в списке
    |ctx| ctx.box_create(&FormaBoxConfig { ..Default::default() }),
    |item, index| { /* bind: читаем запись data[index] */ },
).fill(|ctx, root, _tid| { /* композитная строка: ctx.label_create + root.add */ }))?;
list.recycler_set_count(40);
```

Поля `FuiRecycler` — `rust/forma/src/gen_nodes.rs:1527-1568`, шаблон —
`rust/forma/src/imperative.rs:261-295`, регистрация —
`Widget::add_template` (`rust/forma/src/imperative.rs:416`). `create` — фабрика корня экземпляра
(NULL = отказ, запись пропускается), `bind` обязателен, `fill` достраивает
поддерево после attach — единственное место render-фазы, где `forma_widget_add`
разрешён (`src/includes/forma/forma_recycler.h:59-86`); `unbind` — перед
переиспользованием/пулом/удалением, но НЕ при уничтожении списка
(`src/includes/forma/forma_recycler.h:52-57`). Фабрика и fill получают
`FormaUiContext` — невладеющее представление окна сборки: колбэк `'static`, а
настоящее окно у него быть не может, контекст живёт только внутри вызова ядра
(`rust/forma/src/imperative.rs:52-87`).

Изменения модели — точечными уведомлениями (каждое перестраивает префикс за
O(n), `src/includes/forma/forma_recycler.h:301-328`):

- `recycler_set_count(n)` — геометрия: высоты существующих индексов не
  меняются;
- `recycler_notify_inserted(index, count)` / `recycler_notify_removed` —
  сдвиг записей; `notify_inserted` сам увеличивает число логических записей,
  `set_count` перед ним не вызывается (`rust/examples/ex02_recycler.rs:164-168`);
- `recycler_notify_changed(index, count)` — перепривязка диапазона;
- `recycler_refresh()` — полный пересчёт после произвольной правки height_fn;
- `recycler_scroll_to(index)` — прокрутка к записи;
- `recycler_item_set_height` — явный размер ЛОГИЧЕСКОЙ записи (override >
  height_fn > default_item_height, переживает bind и refresh, умирает с
  записью; `src/includes/forma/forma_recycler.h:104-131, 345-378`).

Всё это `Widget`-методы со слоем живости: мёртвый список → `false`/`0`,
`recycler_destroy()` снимает и слойный payload шаблона
(`rust/forma/src/gen_widgets.rs:293-300`). `max_instances` ограничивает
pool мягко, не число видимых строк (`src/includes/forma/forma_recycler.h:239-247`).
Переиспользование экземпляров — разрыв счётчиков create/bind после `scroll_to`
в сценарии с 40 записями: `rust/examples/ex02_recycler.rs`
(`tests/rust_twins/twin_ex02_recycler.c`).

## Компоненты

`FuiComponent::new(move |h: &mut Host| ...)` — замыкание, вызываемое синхронно
внутри materialize-сессии; содержимое строится через `h.add(...)` (тот же
`forma_ui_add`), состояние живёт в захватах `Rc`, как userdata в C
(`rust/forma/src/component.rs:1-20`). Один код вставки ставится в несколько мест
дерева, экземпляр различает родителя через `Host::parent()` —
`rust/examples/ex25_components_reuse.rs` (`tests/rust_twins/twin_ex25_components_reuse.c`).
В `ui!` компонент — узел `FuiComponent[|h| { … }]`: скобки содержат замыкание,
детей у узла нет (`rust/forma-macros/src/lib.rs:458-470`); builder-эквивалент
той же сборки — `rust/examples/ex25_components_reuse.rs:80-82`.

## Что выбрать

| Паттерн | Инструмент | Пример |
|---|---|---|
| Вкладки, смена экрана | `ui_build` + уникальные имена | ex06 |
| Список из сотен записей | `FuiRecycler` + `FormaTemplate` | ex02 |
| Одна добавленная строка по клику | `post` + `Widget::add`/`ui_add` | ex09 |
| Повторяющийся фрагмент сборки | `FuiComponent` | ex25 |
| Фоновые данные → UI | `WindowRef::post` из worker-потока | ex05, `09-windows.md` |
