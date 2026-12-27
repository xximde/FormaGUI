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

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig::new()
        .title(tag)
        .width(480)
        .height(360)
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
    assert!(w.set_root(&root));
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
    assert!(extra.bounds().is_none(), "detached-узел имеет геометрию до присоединения");

    assert!(w.post(move || {
        assert!(root.add(&extra), "forma_widget_add в drain-фазе отклонён");
    }));
    // Один кадр: задачи разгружены до открытия frame, поэтому обход этого же
    // кадра уже видит новый узел (forma_window.c:937-951).
    w.render();
    let b = extra.bounds().expect("bounds после кадра");
    assert!(b.height > 0.0, "узел не участвовал в layout кадра, открывшего задачу: {b:?}");
    assert_eq!(w.widget("late").map(|x| x.id()), Some(extra.id()), "имя не в индексе");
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
        assert!(h.post(move || inner.borrow_mut().push("inner")), "пост из задачи отклонён");
    }));
    let o3 = Rc::clone(&order);
    assert!(w.post(move || o3.borrow_mut().push("second")), "пост до drain отклонён");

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
        .recycler_create(&FormaRecyclerConfig {
            name: Some("list".into()),
            direction: Some(FormaDirection::Vertical),
            height: Some(FormaSize::fill()),
            default_item_height: Some(24.0),
            ..Default::default()
        })
        .expect("recycler_create");
    assert!(w.set_root(&list));

    let refusals = Rc::new(RefCell::new(Vec::<(bool, bool, bool, bool)>::new()));
    let l = list;
    let log = Rc::clone(&refusals);
    let tpl = FormaTemplate::new(
        1,
        |ctx| ctx.box_create(&abox()),
        move |_item, index| {
            let mut r = log.borrow_mut();
            r.push((
                !l.recycler_set_count(9),
                !l.recycler_refresh(),
                !l.recycler_notify_changed(index, 1),
                !l.add_template(FormaTemplate::new(
                    2 + index as u32,
                    |ctx| ctx.box_create(&abox()),
                    |_i, _n| {},
                )),
            ));
        },
    );
    assert!(list.add_template(tpl), "первая регистрация шаблона отказала");
    assert!(list.recycler_set_count(2), "set_count вне кадра отказал");
    w.render();

    let r = refusals.borrow();
    assert_eq!(r.len(), 2, "bind вызван не на каждый экземпляр: {r:?}");
    assert!(
        r.iter().all(|(c, f, n, a)| *c && *f && *n && *a),
        "реентерабельная мутация списка не отклонена: {r:?}"
    );
    assert_eq!(list.recycler_get_count(), 2, "отклонённая мутация изменила счётчик");
    // Отклонение не сломало список: легитимная правка вне кадра проходит.
    assert!(list.recycler_set_count(5), "set_count после кадра отказал");
    assert_eq!(list.recycler_get_count(), 5);
    w.render();
    assert!(list.is_alive(), "список потерял идентичность");
    assert!(list.recycler_destroy(), "forma_recycler_destroy отказал");
    w.render();
}

/// Удаление виджета изнутри обхода принимается отложенно: узел перестаёт
/// резолвиться сразу, освобождается на выходе из области мутаций, а итерация
/// кадра доходит до конца в валидном состоянии.
#[test]
fn widget_delete_from_bind_is_deferred_to_frame_commit() {
    let mut w = win("reentr-deferred-delete");
    let root = w.box_create(&vbox("root")).expect("box_create");
    assert!(w.set_root(&root));
    let list = w
        .recycler_create(&FormaRecyclerConfig {
            name: Some("list2".into()),
            direction: Some(FormaDirection::Vertical),
            width: Some(FormaSize::fill()),
            height: Some(FormaSize::fixed(120.0)),
            default_item_height: Some(24.0),
            ..Default::default()
        })
        .expect("recycler_create");
    assert!(root.add(&list));
    let side = w.box_create(&vbox("side")).expect("box_create");
    assert!(root.add(&side));
    w.render();

    let snap = Rc::new(RefCell::new(Vec::<(bool, bool, bool)>::new()));
    let doomed = side;
    let log = Rc::clone(&snap);
    let tpl = FormaTemplate::new(
        1,
        |ctx| ctx.box_create(&abox()),
        move |item, index| {
            assert!(item.is_alive(), "bind[{index}]: экземпляр не резолвится");
            // Правка боковой ветки, а не своего экземпляра: иначе проверка
            // ломала бы тот самый узел, чей обход исполняет колбэк.
            let ok = index == 0 && doomed.delete();
            log.borrow_mut().push((ok, doomed.is_alive(), item.is_alive()));
        },
    );
    assert!(list.add_template(tpl), "add_template отказал");
    assert!(list.recycler_set_count(3), "set_count отказал");
    w.render();

    let s = snap.borrow();
    assert_eq!(s.len(), 3, "bind вызван не на каждый экземпляр: {s:?}");
    assert_eq!(s[0], (true, false, true), "отложенное удаление неверно внутри кадра: {:?}", s[0]);
    assert!(s.iter().all(|(_, _, alive)| *alive), "обход оборвался на удалении соседней ветки: {s:?}");
    assert!(!side.is_alive(), "отложенное удаление не закоммичено на выходе из кадра");
    assert!(list.is_alive() && root.is_alive(), "обход повредил живые узлы");
    assert_eq!(w.widget("side").map(|x| x.id()), None);
}

/// Сборка не атомарна: паника тела компоненты даёт отказ сборки с ядерной
/// классификацией (`Component`, `root_lost`) и сообщением паники, окно
/// остаётся без корня, а флаг не переходит на следующий вызов.
#[test]
fn panicking_component_build_is_reported_and_window_stays_usable() {
    quiet_expected_panics();
    let mut w = win("reentr-build-panic");
    let good = Tree::new(FuiBox::new().name("first").add(FuiLabel::new().name("firstlabel").text("one")));
    w.set_ui(good).expect("базовая сборка");
    let old = w.root().expect("корень базовой сборки");
    assert!(w.widget("firstlabel").is_some());

    let bad = Tree::new(FuiBox::new().name("second").add(FuiComponent::new(|_| {
        panic!("reentr-panic: component body")
    })));
    let err = w.set_ui(bad).expect_err("паника компоненты обязана дать отказ сборки");
    assert_eq!(err.error, FormaError::Component, "отказ компоненты не классифицирован");
    assert!(
        err.panic.as_deref().is_some_and(|m| m.contains("component body")),
        "паника не названа в отказе: {:?}",
        err.panic
    );
    assert!(err.root_lost, "отказ после установки корня обязан помечать потерю дерева");
    assert!(w.root().is_none(), "откат сборки оставил окно с корнем");
    assert!(!old.is_alive(), "дескриптор прежнего корня пережил откат");

    // Регрессия: непро поднятая паника не имеет права отравить следующий вызов.
    assert!(take_panic().is_none(), "флаг паники остался после отказа сборки");
    let again = Tree::new(FuiBox::new().name("third").add(FuiLabel::new().name("thirdlabel").text("three")));
    w.set_ui(again).expect("окно после отказа сборки не пересобирается");
    assert!(w.widget("thirdlabel").is_some());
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
        .recycler_create(&FormaRecyclerConfig {
            name: Some("plist".into()),
            direction: Some(FormaDirection::Vertical),
            height: Some(FormaSize::fill()),
            default_item_height: Some(24.0),
            ..Default::default()
        })
        .expect("recycler_create");
    assert!(w.set_root(&list));

    let bound = Rc::new(RefCell::new(Vec::<u64>::new()));
    let log = Rc::clone(&bound);
    let tpl = FormaTemplate::new(
        1,
        |ctx| ctx.box_create(&abox()),
        move |item, index| {
            log.borrow_mut().push(index);
            if index == 1 {
                panic!("reentr-panic: bind body");
            }
            assert!(item.is_alive());
        },
    );
    assert!(list.add_template(tpl), "add_template отказал");
    assert!(list.recycler_set_count(4), "set_count отказал");
    w.render();

    assert_eq!(&*bound.borrow(), &[0, 1, 2, 3], "паника прервала итерацию по экземплярам");
    assert_eq!(take_panic().as_deref(), Some("reentr-panic: bind body"), "паника не поднята слоем");
    assert!(take_panic().is_none(), "флаг паники не однократный");
    assert!(list.is_alive(), "список не пережил панику колбэка");
    w.render();
    assert_eq!(w.root().map(|r| r.id()), Some(list.id()), "корень сместился");
    assert!(list.recycler_destroy());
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
    assert!(w.set_root(&root));
    let alt = w.box_create(&vbox("kalt")).expect("box_create");
    assert!(root.add(&alt));
    let lab = w
        .label_create(&FormaLabelConfig {
            name: Some("kold".into()),
            text: Some("x".into()),
            ..Default::default()
        })
        .expect("label_create");
    assert!(root.add(&lab));
    w.render();
    let id = lab.id();

    assert!(lab.set_name("knew"), "forma_widget_set_name отказал");
    assert!(w.widget("kold").is_none(), "старое имя осталось в индексе");
    assert_eq!(w.widget("knew").map(|x| x.id()), Some(id), "rename дал новый объект");

    assert!(lab.reparent(&alt), "forma_widget_reparent отказал");
    assert_eq!(lab.id(), id, "reparent изменил идентификатор");
    assert!(lab.is_alive() && alt.is_alive() && root.is_alive());

    // Пересборка с другими именами: прежнее дерево снято, его идентификаторы
    // больше не разрешаются, и новый объект не получает освобождённый id.
    let stale = lab;
    w.set_ui(Tree::new(FuiBox::new().name("zroot").add(FuiLabel::new().name("zlabel").text("z"))))
        .expect("пересборка");
    w.render();
    assert!(!stale.is_alive(), "дескриптор прежней сборки разрешился");
    assert!(stale.name().is_none() && stale.bounds().is_none(), "мёртвый дескриптор читает ядро");
    assert_eq!(w.widget("knew"), None, "имя прежней сборки осталось в индексе");
    let fresh = w.label_create(&FormaLabelConfig { name: Some("knew".into()), ..Default::default() }).expect("label_create");
    assert_ne!(fresh.id(), id, "идентификатор переиспользован после освобождения узла");
    assert!(fresh.id() > id, "выдача идентификаторов не монотонна");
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
        w.set_ui(Tree::new(FuiBox::new().name("aroot").add(FuiLabel::new().name("alabel").text("x"))))
            .expect("сборка");
        w.render();
        h = w.handle();
        root = w.widget("aroot").expect("aroot");
        assert!(h.is_open());
        assert!(root.is_alive());
    }
    assert!(!h.is_open(), "ручка пережила уничтожение окна");
    assert!(!h.invalidate(), "invalidate по мёртвой ручке прошёл");
    assert!(!h.request_close(), "request_close по мёртвой ручке прошёл");
    assert!(h.find("aroot").is_none(), "поиск по мёртвой ручке дал дескриптор");

    let fired = Rc::new(RefCell::new(false));
    let f = Rc::clone(&fired);
    assert!(!h.post(move || *f.borrow_mut() = true), "пост в мёртвое окно принят");
    assert!(!*fired.borrow(), "задача мёртвого окна исполнилась");

    assert!(!root.is_alive());
    assert!(root.name().is_none());
    assert!(root.bounds().is_none());
    assert!(!root.delete());
    assert!(!root.set_name("later"));
    assert_eq!(handle_count(), base, "мёртвое окно оставило записи слоя");
}
