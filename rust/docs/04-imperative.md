# Императивный API

Императивный слой — всё, что делается с уже живым деревом: создать виджет,
прикрепить, изменить, переставить, удалить, пересобрать. Он не противостоит
`ui!`, а продолжает его: макрос понижается в те же вызовы
(`rust/docs/03-declarative.md`).

## Создание виджетов окном

Тринадцать фабрик на `FormaWindow` — по одной на вид (`forma_*_create`) —
принимают конфиг-зеркало и возвращают `FormaResult<Widget>`
(`rust/forma/src/gen_create.rs:26`, `box_create`): `box_create`, `button_create`,
`checkbox_create`, `float_create`, `image_create`, `input_create`,
`label_create`, `progress_create`, `recycler_create`, `separator_create`,
`slider_create`, `spinner_create`, `switch_create`. Тот же набор есть у
`FormaUiContext` (`rust/forma/src/gen_create.rs:202-253`) — см. Recycler.

```rust
let root = window.get_root().expect("forma_window_get_root");
let status = window
    .label_create(&FormaLabelConfig {
        name: Some(FormaText::from("status")),
        text: Some(FormaText::from("credentials required")),
        ..Default::default()
    })
    .expect("forma_label_create");
assert!(root.add(&status), "forma_widget_add");
```

(`rust/examples/ex01_login.rs:57-69`, `get_root()` — `rust/forma/src/window.rs:216`,
`Widget::add` — `rust/forma/src/gen_widgets.rs:411`.)

Порядок «создать — прикрепить» задан контрактом ядра: `create` строит виджет вне
дерева, в дерево его ставит `forma_widget_add` или `forma_window_set_root`, а
неприкреплённый уничтожается `forma_widget_destroy`
(`rust/forma/src/gen_create.rs:3-7`). Имя дескриптору не нужно: `created` читает
ядреный `FormaObjectId` из самого объекта, поэтому безымянный виджет получает
дескриптор без аллокации, переименования и обхода дерева
(`rust/forma/src/imperative.rs:26-38`, `rust/forma/src/gen_create.rs:8-10`).
Префикс `__fui_` разрешён наравне с любым именем ядерной грамматики
`^[a-z0-9_]+$`: слой резервов не держит, единственный гейт — ядро
(`rust/forma/src/imperative.rs:43`, `rust/forma/tests/naming.rs:213-220`).
Конфиги — зеркала с `Option`-полями,
незаполненное читается ядром как «не задано», поэтому форма записи —
`..Default::default()` (`rust/forma/src/gen_cfg.rs:453`, примеры —
`rust/examples/ex11_input_formats.rs:63-70`). Корень назначается явно через
`set_root(&Widget)` (`rust/forma/src/imperative.rs:97`, вызовы —
`rust/examples/ex08_floatwin_inspector.rs:136`,
`rust/examples/ex23_multi_window.rs:55`).

## Изменение и обратное чтение

На каждый вид — сеттер всей конфигурацией `*_set` и чтение `*_get`: `box_*`,
`button_*`, `checkbox_*`, `float_*`, `image_*`, `input_*`, `label_*`,
`progress_*`, `separator_*`, `slider_*`, `spinner_*`, `switch_*`
(`rust/forma/src/gen_widgets.rs:21-401`, `rust/forma/src/gen_get.rs:17-127`);
частичные сбросы — отдельными методами (`button_clear_*` —
`rust/forma/src/gen_widgets.rs:41-69`, `spinner_clear_*` — `:311-378`,
`image_clear_source` — `:134`, `label_clear_text_color` — `:181`).

```rust
let login = window.find_widget("login").expect("forma_window_find_widget");
let cfg = login.input_get().expect("forma_input_get");
login.input_set(&FormaInputConfig {
    text: Some(FormaText::from("cmdr@andromeda")),
    ..Default::default()
}).expect("forma_input_set");
```

(`rust/examples/ex01_login.rs:83-97`.) Текстовых сеттеров по одному полю в C API
нет — метка меняется всей конфигурацией, и зеркало сохраняет эту форму
(`rust/forma/examples/e01_imperative.rs:101-105`).

Дескриптор резолвится ядром перед каждым вызовом, поэтому метод не может работать
на уничтоженном виджете: приходит отказ, а не обращение в освобождённую память
(`rust/forma/src/gen_widgets.rs:3-9`, `Widget::is_alive` —
`rust/forma/src/handle.rs:594`).

Прочие операции над живым виджетом: `set_background`
(`rust/forma/src/handle.rs:663-668`), `set_weight`
(`rust/forma/src/gen_widgets.rs:584`), `set_tooltip`
(`rust/forma/src/handle.rs:624`), `set_name` (`:641`), `set_focus` (`:604`),
`delete` (`:655`), `set_font`
(`rust/forma/src/widget.rs:71`), геометрия и типографика — `set_dimensions`
(`rust/forma/src/gen_widgets.rs:556`), `set_position` (`:502`),
`clear_constraints` (`:510`), `set_rounding` (`:526`), `set_font_size` (`:540`),
`set_pivot` (`:598`), `reorder` (`:606`) с
`FormaWidgetReorder::{ToFront, ToBack, Forward, Backward}`
(`rust/forma/src/widget.rs:13-18`), чтение — `get_position`/`get_constraints`/
`get_pivot` (`rust/forma/src/gen_get.rs:137-166`). Ветку можно изъять и вернуть:
`detach`/`attach` с `is_detached` (`rust/forma/src/handle.rs:492-501`), `reparent`
(`rust/forma/src/gen_widgets.rs:476`), `destroy` (`:485`) — вызовы в
`rust/examples/ex07_popup_panel.rs:177-182`.

## Пересборка дерева: `ui_build`

`window.ui_build(tree)` отдаёт владение деревом окну (`self.tree = Some(tree)`) и
возвращает `Result<Widget, BuildFailure>` — дескриптор корня нового дерева
(`rust/forma/src/window.rs:132-176`). Порядок освобождения жёсткий: ядро
уничтожает старые виджеты внутри вызова, старые замыкания и payload'ы падают
после возврата из него, а transient-хранилище дескрипторов живёт только время
сборки (`rust/forma/src/window.rs:157-176`).

Слойные отказы прежнее дерево не трогают: дубликат имени внутри собираемого
дерева и занятое имя окна отклоняются до обращения к ядру
(`rust/forma/src/node.rs:236-246`, `rust/forma/src/node.rs:236-246`); имя вне
ядерной грамматики `^[a-z0-9_]+$` (включая `__fui_*`, который разрешён)
отклоняет уже ядро при сборке (ERR_CREATE). Прежние дескрипторы, подписки и
записи слоя остаются живыми (`rust/examples/ex06_rebuild_tabs.rs:71-79`,
`131-146`). После успешной пересборки дескрипторы прежнего поколения мертвы,
`find_widget()` по старому имени ничего не находит, а payload снят
(`rust/forma/examples/e01_imperative.rs:129-145`). Цикл пересборки на вкладках —
`rust/examples/ex06_rebuild_tabs.rs`, там же требование уникальности имени на окно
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

(`rust/examples/ex09_dynamic_children.rs:185-190`, метод —
`rust/forma/src/window.rs:366`; те же `invalidate`/`post`/`request_close`
доступны и через `WindowRef` от `handle()` — `rust/forma/src/window.rs:597-615`.)
Запасной виджет создаётся заранее и лежит вне дерева: у виджета вне дерева
`is_detached() == Some(false)`, а отсутствие геометрии отличает его от
добавленного (`rust/examples/ex09_dynamic_children.rs:119-124`).

## Recycler: где императивность обязательна

Список — единственное место, где дерево нельзя описать заранее: `FuiRecycler`
задаёт число элементов (`rust/examples/ex02_recycler.rs:55-61`), а узлы для них
создаёт шаблон. `FormaTemplate::new(id, create, bind)` принимает
`create: FnMut(&FormaUiContext) -> FormaResult<Widget>` (разметка строки) и
`bind: FnMut(Widget, u64)` (заполнение по индексу), далее `unbind` и `fill`
(`rust/forma/src/imperative.rs:304-345`, `Widget::add_template` — `:302`):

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
(`rust/examples/ex02_recycler.rs:164-168`), а геометрия строки читается
`Widget::get_item_height` (`rust/forma/src/widget.rs:99`).

## Попапы, спутники, диалог

- Панели: `FormaWindow::popup_create(&FormaPopupConfig) -> FormaResult<FormaPopup>`
  (`rust/forma/src/popup.rs:275`) — owning-обёртка: контент — `get_content`
  (`:192`), добавление — `add` (`:235`), показ — `open`/`open_at` (`:102`, `:108`),
  `close` (`:115`), `is_open` (`:123`); `drop` обёртки снимает панель вместе с
  деревом. Декларативный вход — `window.ui_popup(config, tree)`
  (`rust/forma/src/popup.rs:246`), вызов — `rust/examples/ex07_popup_panel.rs:71-75`.
- Спутники: `floatwin_create(&FormaFloatWinConfig) -> FormaResult<FormaWindow>`
  (`rust/forma/src/popup.rs:334`) и `ui_floatwin(config, tree)` (`:348`) —
  owning-обёртка `FormaWindow`; предикат `is_floatwin`, геометрия —
  `floatwin_set_position`/`floatwin_set_size`/`floatwin_set_anchor`
  (`rust/forma/src/popup.rs:312-330`); спутник умирает с `drop`'ом обёртки или
  каскадом с владельцем — `rust/examples/ex08_floatwin_inspector.rs:180-193`,
  `rust/examples/ex23_multi_window.rs`.
- Нативный выбор файлов: `show_file_dialog(&FormaFileDialogConfig,
  &[FormaFileFilter], FnOnce(FormaFilePick))`
  (`rust/forma/src/imperative.rs:388`, `FormaFilePick::{Error, Cancel, Files}` —
  `:337`, `FormaFileFilter::new(name, pattern)` — `:351-352`).

## Дыры, о которых стоит знать заранее

Существуют в слое, но не показаны ни в одном файле `rust/examples`:
`Widget::reorder`, `Widget::reparent`, `Widget::ui_add`,
`FormaWindow::get_custom_titlebar`/`set_custom_titlebar`
(`rust/forma/src/imperative.rs:107-114`), `FormaWindow::handle()` и `WindowRef`
(`rust/forma/src/window.rs:326`, `585-617`), `forma_widget_name_valid`
(`rust/forma/src/imperative.rs:43`); `show_file_dialog` и `forma_widget_name_valid`
используются только в `rust/forma/tests/imperative.rs`, который требует
`--features internals` (`rust/forma/Cargo.toml:29-32`).

Отсутствует в слое: перечисления детей виджета и удаления ребёнка по индексу
(`rust/examples/ex09_dynamic_children.rs:23`, `41`); примитива опроса событий
кроме `wait_event(timeout)` — `forma_window_poll_events` в ядре нет, ручной цикл
строится как `invalidate` → `wait_event` → `render`
(`rust/examples/ex24_manual_loop.rs:3-8`). Обращение не из UI-потока отклоняется
как `FormaError::Thread` (`rust/forma/src/error.rs:25-67`).
