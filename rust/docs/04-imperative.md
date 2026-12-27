# Императивный API

Императивный слой — всё, что делается с уже живым деревом: создать виджет,
прикрепить, изменить, переставить, удалить, пересобрать. Он не противостоит
`ui!`, а продолжает его: макрос понижается в те же вызовы
(`rust/docs/03-declarative.md`).

## Создание виджетов окном

Тринадцать фабрик на `FormaWindow` — по одной на вид (`forma_*_create`) —
принимают конфиг-зеркало и возвращают `Option<Widget>`
(`rust/forma/src/gen_create.rs:22-139`): `box_create`, `button_create`,
`checkbox_create`, `float_create`, `image_create`, `input_create`,
`label_create`, `progress_create`, `recycler_create`, `separator_create`,
`slider_create`, `spinner_create`, `switch_create`. Тот же набор есть у
`FormaUiContext` (`rust/forma/src/gen_create.rs:142-258`) — см. Recycler.

```rust
let root = window.root().expect("forma_window_get_root");
let status = window
    .label_create(&FormaLabelConfig {
        name: Some(FormaText::from("status")),
        text: Some(FormaText::from("credentials required")),
        ..Default::default()
    })
    .expect("forma_label_create");
assert!(root.add(&status), "forma_widget_add");
```

(`rust/examples/ex01_login.rs:55-64`, `root()` — `rust/forma/src/window.rs:239`,
`Widget::add` — `rust/forma/src/gen_widgets.rs:411`.)

Порядок «создать — прикрепить» задан контрактом ядра: `create` строит виджет вне
дерева, в дерево его ставит `forma_widget_add` или `forma_window_set_root`, а
неприкреплённый уничтожается `forma_widget_destroy`
(`rust/forma/src/gen_create.rs:3-7`). Имя дескриптору не нужно: `created` читает
ядреный `FormaObjectId` из самого объекта, поэтому безымянный виджет получает
дескриптор без аллокации, переименования и обхода дерева
(`rust/forma/src/imperative.rs:24-36`, `rust/forma/src/gen_create.rs:8-10`).
Префикс `__fui_` остаётся закрытым для пользовательских имён: освободить
зарезервированное пространство означало бы менять публичный контракт
(`rust/forma/src/handle.rs:142-149`). Конфиги — зеркала с `Option`-полями,
незаполненное читается ядром как «не задано», поэтому форма записи —
`..Default::default()` (`rust/forma/src/gen_cfg.rs:474`, примеры —
`rust/examples/ex11_input_formats.rs:63-70`). Корень назначается явно через
`set_root(&Widget)` (`rust/forma/src/imperative.rs:97`, вызовы —
`rust/examples/ex08_floatwin_inspector.rs:140`,
`rust/examples/ex23_multi_window.rs:63`).

## Изменение и обратное чтение

На каждый вид — сеттер всей конфигурацией `*_set` и чтение `*_get`: `box_*`,
`button_*`, `checkbox_*`, `float_*`, `image_*`, `input_*`, `label_*`,
`progress_*`, `separator_*`, `slider_*`, `spinner_*`, `switch_*`
(`rust/forma/src/gen_widgets.rs:21-401`, `rust/forma/src/gen_get.rs:17-127`);
частичные сбросы — отдельными методами (`button_clear_*` —
`rust/forma/src/gen_widgets.rs:41-69`, `spinner_clear_*` — `:311-378`,
`image_clear_source` — `:134`, `label_clear_text_color` — `:181`).

```rust
let login = window.widget("login").expect("forma_window_find_widget");
let cfg = login.input_get().expect("forma_input_get");
login.input_set(&FormaInputConfig {
    text: Some(FormaText::from("cmdr@andromeda")),
    ..Default::default()
}).expect("forma_input_set");
```

(`rust/examples/ex01_login.rs:82-97`.) Текстовых сеттеров по одному полю в C API
нет — метка меняется всей конфигурацией, и зеркало сохраняет эту форму
(`rust/forma/examples/e01_imperative.rs:95-99`).

Дескриптор резолвится ядром перед каждым вызовом, поэтому метод не может работать
на уничтоженном виджете: приходит отказ, а не обращение в освобождённую память
(`rust/forma/src/gen_widgets.rs:3-9`, `Widget::is_alive` —
`rust/forma/src/handle.rs:458`).

Прочие операции над живым виджетом: `set_background`
(`rust/forma/src/handle.rs:521`), `set_weight` (`:528`), `set_tooltip` (`:535`),
`set_name` (`:548`), `set_focus` (`:514`), `delete` (`:558`), `set_font`
(`rust/forma/src/widget.rs:71`), геометрия и типографика — `set_dimensions`
(`rust/forma/src/gen_widgets.rs:435`), `set_position` (`:442`),
`clear_constraints` (`:449`), `set_rounding` (`:463`), `set_font_size` (`:476`),
`set_pivot` (`:524`), `reorder` (`:531`) с
`FormaWidgetReorder::{ToFront, ToBack, Forward, Backward}`
(`rust/forma/src/widget.rs:13-18`), чтение — `get_position`/`get_constraints`/
`get_pivot` (`rust/forma/src/gen_get.rs:137-166`). Ветку можно изъять и вернуть:
`detach`/`attach` с `is_detached` (`rust/forma/src/handle.rs:490-502`), `reparent`
(`rust/forma/src/gen_widgets.rs:419`), `destroy` (`:427`) — вызовы в
`rust/examples/ex07_popup_panel.rs:177-182`.

## Пересборка дерева: `set_ui`

`set_ui(tree)` отдаёт владение деревом окну (`self.tree = Some(tree)`) и
возвращает `Result<(), BuildFailure>` (`rust/forma/src/window.rs:162-201`).
Порядок освобождения жёсткий: ядро уничтожает старые виджеты внутри вызова,
старые замыкания и payload'ы падают после возврата из него, а transient-хранилище
дескрипторов живёт только время сборки (`rust/forma/src/window.rs:157-186`).

Слойные отказы прежнее дерево не трогают: зарезервированный префикс `__fui_`,
дубликат имени внутри собираемого дерева и занятое имя окна отклоняются до
обращения к ядру (`rust/forma/src/window.rs:169-173`,
`rust/forma/src/node.rs:169-192`), и прежние дескрипторы, подписки и записи слоя
остаются живыми (`rust/examples/ex06_rebuild_tabs.rs:71-88`, `131-146`). После
успешной пересборки дескрипторы прежнего поколения мертвы, `widget()` по старому
имени ничего не находит, а payload снят (`rust/forma/examples/e01_imperative.rs:102-138`).
Цикл пересборки на вкладках — `rust/examples/ex06_rebuild_tabs.rs`, там же
требование уникальности имени на окно
(`rust/examples/ex25_components_reuse.rs:108-120`).

## Внутри кадра: `post`

Во время dispatch ядро разрешает `forma_widget_delete`, но откладывает его на
конец кадра, а `forma_widget_add` к активному родителю отклоняет
(`WIDGET_ADD_FAILED` + причина `LIFECYCLE`); исключение — фаза заполнения
recycler. Каноническая форма «добавить из обработчика» — `forma_window_post`:
задача исполняется в drain-фазе следующего кадра, где `add` легален
(`rust/examples/ex09_dynamic_children.rs:3-11`, `186-199`).

```rust
window.post(move || {
    *added.borrow_mut() = Some(host.add(&spare));
});
```

(`rust/examples/ex09_dynamic_children.rs:186-199`, метод —
`rust/forma/src/window.rs:327`; из `WindowRef` внутри кадра легальны только
`invalidate`/`post`/`request_close` — `rust/forma/src/window.rs:476-485`.)
Запасной виджет создаётся заранее и лежит вне дерева: у виджета вне дерева
`is_detached() == Some(false)`, а отсутствие геометрии отличает его от
добавленного (`rust/examples/ex09_dynamic_children.rs:111-124`).

## Recycler: где императивность обязательна

Список — единственное место, где дерево нельзя описать заранее: `FuiRecycler`
задаёт число элементов (`rust/examples/ex02_recycler.rs:58-61`), а узлы для них
создаёт шаблон. `FormaTemplate::new(id, create, bind)` принимает
`create: FnMut(&FormaUiContext) -> Option<Widget>` (разметка строки) и
`bind: FnMut(Widget, u64)` (заполнение по индексу), далее `unbind` и `fill`
(`rust/forma/src/imperative.rs:226-266`, `Widget::add_template` — `:266`):

```rust
let tpl = FormaTemplate::new(
    1,
    move |ctx| ctx.box_create(&FormaBoxConfig {
        direction: Some(FormaDirection::Horizontal),
        padding: Some(FormaPadding::xy(8.0, 4.0)),
        ..Default::default()
    }),
    move |item, index| {
        let stripe = if index % 2 == 0 { [16u8, 24, 48] } else { [22u8, 32, 62] };
        let _ = item.set_background(FormaColor::from(stripe));
    },
).fill(move |ctx, root, _tid| {
    if let Some(num) = ctx.label_create(&FormaLabelConfig {
        width: Some(FormaSize::Fixed(46.0)),
        ..Default::default()
    }) {
        assert!(root.add(&num), "forma_widget_add внутри fill отказал");
    }
});
assert!(list.add_template(tpl), "forma_recycler_add_template");
assert!(list.recycler_set_count(200), "forma_recycler_set_count");
```

Сжатая версия `rust/examples/ex02_recycler.rs:76-133`. `FormaUiContext` — не
владеющее окном представление, через которое ядро вызывает create-колбэки
(`rust/forma/src/imperative.rs:65-95`). Управление содержимым — `recycler_set_count`
/`recycler_get_count`, `recycler_notify_inserted`/`_removed`/`_changed`,
`recycler_refresh`, `recycler_scroll_to`, `recycler_item_set_height`,
`recycler_destroy` (`rust/forma/src/gen_widgets.rs:208-264`); `notify_inserted`
сам увеличивает счётчик, поэтому `set_count` перед ним не нужен
(`rust/examples/ex02_recycler.rs:164-176`), а геометрия строки читается
`Widget::item_height` (`rust/forma/src/widget.rs:83`).

## Попапы, спутники, диалог

- `FormaWindow::popup_create(&FormaPopupConfig)` → `Option<u64>`, `popups()`,
  `popup(id)`, `close_popup(id)` — `rust/forma/src/popup.rs:182-210`,
  `FormaPopup::add` — `:227`, `FormaPopup::build(&mut окно, cfg, Tree)` — `:78`.
- Спутники: `floatwin_create`/`floatwin`/`floatwins`/`satellite`/
  `close_floatwin` (`rust/forma/src/popup.rs:318-382`), вызов с декларативным
  деревом — `rust/examples/ex08_floatwin_inspector.rs:189-197`.
- Нативный выбор файлов: `show_file_dialog(&FormaFileDialogConfig,
  &[FormaFileFilter], FnOnce(FormaFilePick))`
  (`rust/forma/src/imperative.rs:388`, `FormaFilePick::{Error, Cancel, Files}` —
  `:299`, `FormaFileFilter::new(name, pattern)` — `:308-317`).

## Дыры, о которых стоит знать заранее

Существуют в слое, но не показаны ни в одном файле `rust/examples`:
`Widget::reorder`, `Widget::reparent`, `Widget::add_ui`,
`FormaWindow::custom_titlebar`/`set_custom_titlebar`
(`rust/forma/src/imperative.rs:107-114`), `FormaWindow::handle()` и `WindowRef`
(`rust/forma/src/window.rs:330-332`, `486-540`), `imperative::name_valid`
(`rust/forma/src/imperative.rs:42`); `show_file_dialog` и `name_valid`
используются только в `rust/forma/tests/imperative.rs`, который требует
`--features internals` (`rust/forma/Cargo.toml:29-32`).

Отсутствует в слое: наполнение списка спиннера (у `FormaSpinnerConfig` нет поля
значений — `rust/forma/src/gen_cfg.rs:837-880`, имени `points` нет ни в билдерах,
ни в сеттерах, гэп зафиксирован в `rust/examples/ex04_settings.rs:64`);
перечисления детей виджета и удаления ребёнка по индексу
(`rust/examples/ex09_dynamic_children.rs:23`, `41`); примитива опроса событий
кроме `wait_event(timeout)` — `forma_window_poll_events` в ядре нет, ручной цикл
строится как `invalidate` → `wait_event` → `render`
(`rust/examples/ex24_manual_loop.rs:3-8`). Обращение не из UI-потока отклоняется
как `FormaError::Thread` (`rust/forma/src/error.rs:8-44`).
