//! Реентерабельность: что ядро разрешает делать из собственных колбэков и что
//! остаётся целым, когда пользовательский код в колбэке паникует.
//!
//! Фаза вызова задаёт три разных контракта, слой их не смешивает:
//!  * **drain задач** (`forma_window.c:937-951`): `render_depth == 0` и mutation
//!    scope не активен, поэтому структурные правки из задачи применяются сразу и
//!    видны обходу этого же кадра; партия на один `render` ровно одна — пост из
//!    задачи уходит на следующий кадр, FIFO сохраняется вместе с «posted-из-posted»;
//!  * **обход/кадр** (`forma_widget.c:401-413`, `forma_recycler.c:454-474`):
//!    реентерабельные операции списка (`set_count`, `refresh`, `notify_*`,
//!    `add_template`) отбиваются гейтом `S03`, а удаление принимается и
//!    откладывается до конца области мутаций (`forma_tree.c:836-885`): узел
//!    перестаёт резолвиться сразу и освобождается на выходе из кадра;
//!  * **сессия сборки** (`forma_ui.c:1255-1259`, `:1302-1328`): вложенный build
//!    отклоняется, а отказ после установки корня оставляет окно без корня —
//!    это `root_lost`, а не «ничего не произошло».
//!
//! Паника пользовательского кода сквозь C-стек не раскручивается: трамплины
//! держат её в флаге слоя (`handler.rs:69-83`, `component.rs:210-235`), и наружу
//! она выходит значением — `FormaError::Panicked` из `run()`, `BuildFailure::panic`
//! из сборки. Флаг снимается тем же вызовом, который его поднял (регрессия
//! против «отравленного» следующего вызова).
//!
//! Реальный ввод (курсор/клавиши) здесь не синтезируется: публичной точки
//! доставки события у ядра нет, а `SDL_PushEvent` обошёл бы его собственный
//! порядок dispatch. Dispatch-фаза поэтому закрыта колбэками, которые ядро
//! вызывает без ввода — сборка компоненты, `create`/`bind` Recycler и очередь
//! `forma_window_post`; подписки на настоящие события покрыты поведенческим
//! паритетом C-двойников (`tests/rust_twins`) и ручной приёмкой.

use forma::handle_count;
use forma::prelude::*;
use forma::take_panic;
use std::cell::RefCell;
use std::rc::Rc;

const PNG: [u8; 135] = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x04, 0x08, 0x06, 0x00, 0x00, 0x00, 0xad,
    0x04, 0x4e, 0x43, 0x00, 0x00, 0x00, 0x4e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x05, 0xc1,
    0x31, 0x01, 0xc0, 0x20, 0x00, 0x03, 0xc1, 0x28, 0xe9, 0x8c, 0x88, 0x88, 0x60, 0x46, 0x49,
    0x94, 0x30, 0x23, 0x22, 0x22, 0x98, 0xab, 0xa4, 0x0e, 0xbe, 0x77, 0x92, 0xc4, 0xd0, 0xc3,
    0x94, 0x89, 0x16, 0x47, 0xe1, 0x6a, 0x23, 0xf9, 0x61, 0xd8, 0x4c, 0x2f, 0xe2, 0x70, 0xbc,
    0xb9, 0x2e, 0x52, 0xcc, 0xc8, 0x62, 0x26, 0x24, 0x9b, 0x93, 0x72, 0xf3, 0x22, 0x75, 0x31,
    0x1a, 0x66, 0x37, 0x69, 0x39, 0x7d, 0xb9, 0xfd, 0xf8, 0x01, 0xed, 0xdc, 0x34, 0xf9, 0xc4,
    0x15, 0x12, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
];

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn vbox(name: &str) -> FormaBoxConfig {
    FormaBoxConfig {
        name: Some(name.into()),
        direction: Some(FormaDirection::Vertical),
        ..Default::default()
    }
}

/// Корень экземпляра строки без имени: `create` вызывается на каждый
/// переиспользуемый экземпляр, а второе заявление того же имени ядро
/// отклоняет — строки просто перестали бы привязываться.
fn abox() -> FormaBoxConfig {
    FormaBoxConfig {
        direction: Some(FormaDirection::Vertical),
        ..Default::default()
    }
}

/// Ожидаемые паники глушат штатный хук (иначе прогон читает их как сбой теста);
/// чужой panic печатается как обычно.
fn quiet_expected_panics() {
    use std::sync::Once;
    static ON: Once = Once::new();
    ON.call_once(|| {
        let prev = std::panic::take_hook();
        std::panic::set_hook(Box::new(move |info| {
            let msg = info
                .payload()
                .downcast_ref::<&str>()
                .map(|s| (*s).to_string())
                .or_else(|| info.payload().downcast_ref::<String>().cloned())
                .unwrap_or_default();
            if msg.starts_with("reentr-panic:") {
                return;
            }
            prev(info);
        }));
    });
}

/// Контракт drain-фазы: правка из задачи живёт в этом же кадре, а не в следующем.
#[test]
fn task_runs_before_frame_and_mutation_applies_same_frame() {
    let mut w = win("reentr-task-drain");
    let root = w.box_create(&vbox("root")).expect("box_create");
    assert!(w.set_root(&root).is_ok());
    w.render();

    let extra = w
        .label_create(&FormaLabelConfig {
            name: Some("late".into()),
            text: Some("late".into()),
            height: Some(FormaSize::fixed(20.0)),
            ..Default::default()
        })
        .expect("label_create");
    // Вне активного дерева узел не измеряется: отказ запроса границ — это «не
    // участвовал в кадре», а не потерянная форма (`Widget::bounds`).
    assert!(extra.get_bounds().is_none(), "detached-узел имеет геометрию до присоединения");

    assert!(w.post(move || {
        assert!(root.add(&extra).is_ok(), "forma_widget_add в drain-фазе отклонён");
    }).is_ok());
    // Один кадр: задачи разгружены до открытия frame, поэтому обход этого же
    // кадра уже видит новый узел (forma_window.c:937-951).
    w.render();
    let b = extra.get_bounds().expect("bounds после кадра");
    assert!(b.height > 0.0, "узел не участвовал в layout кадра, открывшего задачу: {b:?}");
    assert_eq!(w.find_widget("late").map(|x| x.get_id()), Some(extra.get_id()), "имя не в индексе");
}

/// Одна партия постов на `render`: пост из задачи исполняется следующим кадром,
/// порядок внутри партии — FIFO.
#[test]
fn task_posted_from_task_waits_next_frame_fifo() {
    let mut w = win("reentr-task-batch");
    let order = Rc::new(RefCell::new(Vec::<&'static str>::new()));
    let h = w.handle();
    let (o1, o2) = (Rc::clone(&order), Rc::clone(&order));
    assert!(w.post(move || {
        o1.borrow_mut().push("outer");
        let inner = Rc::clone(&o2);
        assert!(h.post(move || inner.borrow_mut().push("inner")).is_ok(), "пост из задачи отклонён");
    }).is_ok());
    let o3 = Rc::clone(&order);
    assert!(w.post(move || o3.borrow_mut().push("second")).is_ok(), "пост до drain отклонён");

    w.render();
    assert_eq!(&*order.borrow(), &["outer", "second"], "drain исполнил больше одной партии");
    w.render();
    assert_eq!(&*order.borrow(), &["outer", "second", "inner"], "вложенный пост не дожил до следующего кадра");
}

/// `S03`: реентерабельная мутация списка из `bind` отклоняется, состояние
/// списка не меняется, а список остаётся работоспособным.
#[test]
fn recycler_reentrant_mutation_from_bind_is_refused() {
    let mut w = win("reentr-rec-refusal");
    let list = w
        .recycler_create(
            &FormaRecyclerConfig {
                name: Some("list".into()),
                direction: Some(FormaDirection::Vertical),
                height: Some(FormaSize::fill()),
                default_item_height: Some(forma_metric(24.0)),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("recycler_create");
    assert!(w.set_root(&list).is_ok());

    let refusals = Rc::new(RefCell::new(Vec::<(bool, bool, bool, bool)>::new()));
    let l = list;
    let log = Rc::clone(&refusals);
    let tpl = FormaTemplate::new(
        1,
        |ctx| Some(ctx.box_create(&abox()).expect("box")),
        move |_item, index| {
            let mut r = log.borrow_mut();
            r.push((
                l.recycler_set_count(9).is_err(),
                l.recycler_refresh().is_err(),
                l.recycler_notify_changed(index, 1).is_err(),
                l.add_template(FormaTemplate::new(
                    2 + index as u32,
                    |ctx| Some(ctx.box_create(&abox()).expect("box")),
                    |_i, _n| {},
                )).is_err(),
            ));
        },
    );
    assert!(list.add_template(tpl).is_ok(), "первая регистрация шаблона отказала");
    assert!(list.recycler_set_count(2).is_ok(), "set_count вне кадра отказал");
    w.render();

    let r = refusals.borrow();
    assert_eq!(r.len(), 2, "bind вызван не на каждый экземпляр: {r:?}");
    assert!(
        r.iter().all(|(c, f, n, a)| *c && *f && *n && *a),
        "реентерабельная мутация списка не отклонена: {r:?}"
    );
    assert_eq!(list.recycler_get_count(), 2, "отклонённая мутация изменила счётчик");
    // Отклонение не сломало список: легитимная правка вне кадра проходит.
    assert!(list.recycler_set_count(5).is_ok(), "set_count после кадра отказал");
    assert_eq!(list.recycler_get_count(), 5);
    w.render();
    assert!(list.is_alive(), "список потерял идентичность");
    assert!(list.recycler_destroy().is_ok(), "forma_recycler_destroy отказал");
    w.render();
}

/// Удаление виджета изнутри обхода принимается отложенно: узел перестаёт
/// резолвиться сразу, освобождается на выходе из области мутаций, а итерация
/// кадра доходит до конца в валидном состоянии.
#[test]
fn widget_delete_from_bind_is_deferred_to_frame_commit() {
    let mut w = win("reentr-deferred-delete");
    let root = w.box_create(&vbox("root")).expect("box_create");
    assert!(w.set_root(&root).is_ok());
    let list = w
        .recycler_create(
            &FormaRecyclerConfig {
                name: Some("list2".into()),
                direction: Some(FormaDirection::Vertical),
                width: Some(FormaSize::fill()),
                height: Some(FormaSize::fixed(120.0)),
                default_item_height: Some(forma_metric(24.0)),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("recycler_create");
    assert!(root.add(&list).is_ok());
    let side = w.box_create(&vbox("side")).expect("box_create");
    assert!(root.add(&side).is_ok());
    w.render();

    let snap = Rc::new(RefCell::new(Vec::<(bool, bool, bool)>::new()));
    let doomed = side;
    let log = Rc::clone(&snap);
    let tpl = FormaTemplate::new(
        1,
        |ctx| Some(ctx.box_create(&abox()).expect("box")),
        move |item, index| {
            assert!(item.is_alive(), "bind[{index}]: экземпляр не резолвится");
            // Правка боковой ветки, а не своего экземпляра: иначе проверка
            // ломала бы тот самый узел, чей обход исполняет колбэк.
            let ok = index == 0 && doomed.delete().is_ok();
            log.borrow_mut().push((ok, doomed.is_alive(), item.is_alive()));
        },
    );
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(3).is_ok(), "set_count отказал");
    w.render();

    let s = snap.borrow();
    assert_eq!(s.len(), 3, "bind вызван не на каждый экземпляр: {s:?}");
    assert_eq!(s[0], (true, false, true), "отложенное удаление неверно внутри кадра: {:?}", s[0]);
    assert!(s.iter().all(|(_, _, alive)| *alive), "обход оборвался на удалении соседней ветки: {s:?}");
    assert!(!side.is_alive(), "отложенное удаление не закоммичено на выходе из кадра");
    assert!(list.is_alive() && root.is_alive(), "обход повредил живые узлы");
    assert_eq!(w.find_widget("side").map(|x| x.get_id()), None);
}

/// Сборка не атомарна: паника тела компоненты даёт отказ сборки с ядерной
/// классификацией (`Component`, `root_lost`) и сообщением паники, окно
/// остаётся без корня, а флаг не переходит на следующий вызов.
#[test]
fn panicking_component_build_is_reported_and_window_stays_usable() {
    quiet_expected_panics();
    let mut w = win("reentr-build-panic");
    let good = Tree::new(FuiBox::new().name("first").add(FuiLabel::new().name("firstlabel").text("one")));
    w.ui_build(good).expect("базовая сборка");
    let old = w.get_root().expect("корень базовой сборки");
    assert!(w.find_widget("firstlabel").is_some());

    let bad = Tree::new(FuiBox::new().name("second").add(FuiComponent::new().component(
        FormaUIComponent::new((), |_, _| panic!("reentr-panic: component body")),
    )));
    let err = w.ui_build(bad).expect_err("паника компоненты обязана дать отказ сборки");
    assert_eq!(err.error, FormaError::Component, "отказ компоненты не классифицирован");
    assert!(
        err.panic.as_deref().is_some_and(|m| m.contains("component body")),
        "паника не названа в отказе: {:?}",
        err.panic
    );
    assert!(err.root_lost, "отказ после установки корня обязан помечать потерю дерева");
    assert!(w.get_root().is_none(), "откат сборки оставил окно с корнем");
    assert!(!old.is_alive(), "дескриптор прежнего корня пережил откат");

    // Регрессия: непро поднятая паника не имеет права отравить следующий вызов.
    assert!(take_panic().is_none(), "флаг паники остался после отказа сборки");
    let again = Tree::new(FuiBox::new().name("third").add(FuiLabel::new().name("thirdlabel").text("three")));
    w.ui_build(again).expect("окно после отказа сборки не пересобирается");
    assert!(w.find_widget("thirdlabel").is_some());
    w.render();
}

/// Флаг `root_lost` обязан отражать фактическое состояние ядерного корня,
/// а не код отказа: отказ валидации ROOT_KIND прежнее дерево не трогает
/// (forma_ui.c:1252-1260 — окно сохраняет корень), а post-install-потеря
/// корня приходит терминальным ROOT_INSTALL (forma_ui.c:1327-1328) —
/// компонент удалил корень и вернул успех.
#[test]
fn root_lost_flag_matches_kernel_root_state() {
    let mut w = win("reentr-root-lost-flag");
    let root = w
        .ui_build(Tree::new(
            FuiBox::new().name("keep").add(FuiLabel::new().name("keeplabel").text("x")),
        ))
        .expect("базовая сборка");

    // ROOT_KIND: label-корень для build недопустим; прежнее дерево живо.
    let err = w
        .ui_build(Tree::new(FuiLabel::new().name("lbl").text("x")))
        .expect_err("label-корень обязан отказать ROOT_KIND");
    assert_eq!(err.error, FormaError::RootKind, "получен {:?}", err.error);
    assert!(!err.root_lost, "ROOT_KIND не трогает прежний корень — флаг лжёт");
    assert!(root.is_alive() && w.get_root().is_some(), "прежний корень потерян на ROOT_KIND");
    assert!(w.find_widget("keeplabel").is_some(), "поддерево прежнего корня повреждено");

    // Post-install потеря корня: компонент удаляет родителя (корень окна)
    // и возвращает Ok — ядро отвечает терминальным ROOT_INSTALL.
    let err = w
        .ui_build(Tree::new(FuiBox::new().name("doomed").add(FuiComponent::new().component(
            FormaUIComponent::new((), |parent, _| {
                parent.delete().map_err(BuildFailure::from)?;
                Ok(())
            }),
        ))))
        .expect_err("удаление корня компонентом обязано отказать сборку");
    assert_eq!(err.error, FormaError::RootInstall, "получен {:?}", err.error);
    assert!(err.root_lost, "потеря корня post-install не помечена");
    assert!(w.get_root().is_none(), "окно осталось с корнем после отката");
    assert!(!root.is_alive(), "дескриптор прежнего корня жив после отката");
    w.render();
}

/// Паника `bind` не выходит наружу через C: кадр доходит до конца, остальные
/// экземпляры привязаны, сообщение поднимается из слоя ровно один раз.
#[test]
fn panicking_recycler_callback_does_not_cross_ffi() {
    quiet_expected_panics();
    let mut w = win("reentr-bind-panic");
    let base = handle_count();
    let list = w
        .recycler_create(
            &FormaRecyclerConfig {
                name: Some("plist".into()),
                direction: Some(FormaDirection::Vertical),
                height: Some(FormaSize::fill()),
                default_item_height: Some(forma_metric(24.0)),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("recycler_create");
    assert!(w.set_root(&list).is_ok());

    let bound = Rc::new(RefCell::new(Vec::<u64>::new()));
    let log = Rc::clone(&bound);
    let tpl = FormaTemplate::new(
        1,
        |ctx| Some(ctx.box_create(&abox()).expect("box")),
        move |item, index| {
            log.borrow_mut().push(index);
            if index == 1 {
                panic!("reentr-panic: bind body");
            }
            assert!(item.is_alive());
        },
    );
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(4).is_ok(), "set_count отказал");
    w.render();

    assert_eq!(&*bound.borrow(), &[0, 1, 2, 3], "паника прервала итерацию по экземплярам");
    assert_eq!(take_panic().as_deref(), Some("reentr-panic: bind body"), "паника не поднята слоем");
    assert!(take_panic().is_none(), "флаг паники не однократный");
    assert!(list.is_alive(), "список не пережил панику колбэка");
    w.render();
    assert_eq!(w.get_root().map(|r| r.get_id()), Some(list.get_id()), "корень сместился");
    assert!(list.recycler_destroy().is_ok());
    w.render();
    drop(w);
    assert_eq!(handle_count(), base, "паника оставила записи слоя");
}

/// Идентичность живёт в объекте, а не в имени, родителе или памяти: reparent и
/// rename её не меняют, пересборка дерева — снимает, а новый объект получает
/// собственный идентификатор.
#[test]
fn identity_survives_rename_and_reparent_and_dies_with_the_tree() {
    let mut w = win("reentr-identity");
    let root = w.box_create(&vbox("kroot")).expect("box_create");
    assert!(w.set_root(&root).is_ok());
    let alt = w.box_create(&vbox("kalt")).expect("box_create");
    assert!(root.add(&alt).is_ok());
    let lab = w
        .label_create(&FormaLabelConfig {
            name: Some("kold".into()),
            text: Some("x".into()),
            ..Default::default()
        })
        .expect("label_create");
    assert!(root.add(&lab).is_ok());
    w.render();
    let id = lab.get_id();

    assert!(lab.set_name(Some("knew")).is_ok(), "forma_widget_set_name отказал");
    assert!(w.find_widget("kold").is_none(), "старое имя осталось в индексе");
    assert_eq!(w.find_widget("knew").map(|x| x.get_id()), Some(id), "rename дал новый объект");

    assert!(lab.reparent(&alt).is_ok(), "forma_widget_reparent отказал");
    assert_eq!(lab.get_id(), id, "reparent изменил идентификатор");
    assert!(lab.is_alive() && alt.is_alive() && root.is_alive());

    // Пересборка с другими именами: прежнее дерево снято, его идентификаторы
    // больше не разрешаются, и новый объект не получает освобождённый id.
    let stale = lab;
    w.ui_build(Tree::new(FuiBox::new().name("zroot").add(FuiLabel::new().name("zlabel").text("z"))))
        .expect("пересборка");
    w.render();
    assert!(!stale.is_alive(), "дескриптор прежней сборки разрешился");
    assert!(stale.get_name().is_none() && stale.get_bounds().is_none(), "мёртвый дескриптор читает ядро");
    assert_eq!(w.find_widget("knew"), None, "имя прежней сборки осталось в индексе");
    let fresh = w.label_create(&FormaLabelConfig { name: Some("knew".into()), ..Default::default() }).expect("label_create");
    assert_ne!(fresh.get_id(), id, "идентификатор переиспользован после освобождения узла");
    assert!(fresh.get_id() > id, "выдача идентификаторов не монотонна");
    assert!(!root.is_alive() && !alt.is_alive());
}

/// Уничтоженное окно: ручка и дескрипторы его виджетов инертны — `false`/`None`,
/// а не обращение к освобождённой памяти.
#[test]
fn window_ref_and_handles_are_inert_after_drop() {
    let base = handle_count();
    let h;
    let root;
    {
        let mut w = win("reentr-inert");
        w.ui_build(Tree::new(FuiBox::new().name("aroot").add(FuiLabel::new().name("alabel").text("x"))))
            .expect("сборка");
        w.render();
        h = w.handle();
        root = w.find_widget("aroot").expect("aroot");
        assert!(h.is_open());
        assert!(root.is_alive());
    }
    assert!(!h.is_open(), "ручка пережила уничтожение окна");
    assert!(h.invalidate().is_err(), "invalidate по мёртвой ручке прошёл");
    assert!(h.request_close().is_err(), "request_close по мёртвой ручке прошёл");
    assert!(h.find_widget("aroot").is_none(), "поиск по мёртвой ручке дал дескриптор");

    let fired = Rc::new(RefCell::new(false));
    let f = Rc::clone(&fired);
    assert!(h.post(move || *f.borrow_mut() = true).is_err(), "пост в мёртвое окно принят");
    assert!(!*fired.borrow(), "задача мёртвого окна исполнилась");

    assert!(!root.is_alive());
    assert!(root.get_name().is_none());
    assert!(root.get_bounds().is_none());
    assert!(root.delete().is_err());
    assert!(root.set_name(Some("later")).is_err());
    assert_eq!(handle_count(), base, "мёртвое окно оставило записи слоя");
}

/// A8/A10.1 — обязательный 6-шаговый сценарий: отказ ядра при уничтожении
/// изображения из кадра -> Rust `Err` -> ресурс жив -> повтор вне кадра `Ok` ->
/// все дескрипторы отражают уничтожение -> `Drop` не двойно освобождает.
///
/// Отказ из кадра даёт гейт `forma_window_group_rendering` (forma_image.c:190):
/// bind-колбэк выполняется в обходе при `render_depth > 0`. Слой возвращает
/// `Err(Busy)`, реестр и дескриптор не тронуты (image.rs `destroy`).
#[test]
fn image_destroy_from_bind_is_refused_and_retry_succeeds() {
    let mut w = win("reentr-img-refusal");
    let list = w
        .recycler_create(
            &FormaRecyclerConfig {
                name: Some("imglist".into()),
                direction: Some(FormaDirection::Vertical),
                height: Some(FormaSize::fill()),
                default_item_height: Some(forma_metric(24.0)),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("recycler_create");
    assert!(w.set_root(&list).is_ok());

    let probe = std::env::temp_dir().join("forma_reentr_probe.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let img = FormaImage::load(&w, probe.to_str().expect("temp-путь не UTF-8"))
        .expect("forma_image_load");
    let observer = img.clone();

    let refused = Rc::new(RefCell::new(None::<bool>));
    let log = Rc::clone(&refused);
    let in_bind = img.clone();
    let tpl = FormaTemplate::new(
        1,
        |ctx| Some(ctx.box_create(&abox()).expect("box")),
        move |_item, _index| {
            *log.borrow_mut() = Some(in_bind.destroy().is_err());
        },
    );
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(1).is_ok());
    w.render();

    assert_eq!(*refused.borrow(), Some(true), "уничтожение из кадра обязано отклоняться");
    // Шаг 3: ресурс остаётся действительным.
    assert!(img.is_alive(), "отказ инвалидовал дескриптор");
    assert_eq!((img.get_width(), img.get_height()), (6, 4), "отказ повредил readback");

    // Шаги 4-5: повтор вне кадра успешен, все дескрипторы отражают уничтожение.
    img.destroy().expect("повторное уничтожение вне кадра");
    assert!(!img.is_alive(), "успех не погасил дескриптор");
    assert!(!observer.is_alive(), "клон не отражает уничтожение");
    assert_eq!((img.get_width(), img.get_height()), (0, 0), "погашенный дескриптор обязан читать нули");

    // Шаг 6: Drop погашенных клонов не повторяет forma_image_destroy.
    drop(observer);
    w.render();
    assert!(list.is_alive());
}
