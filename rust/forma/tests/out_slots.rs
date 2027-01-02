//! §7 директивы: транзакционные out-слоты (`NodeExt::out`, Р-9) в трёх
//! операциях материализации — полный контракт против фактического поведения
//! ядра (FUI-05 V-A: forma_ui.c:1089 регистрация в журнале сессии,
//! :1141 очистка по границе компоненты, :1315-1316/:1409-1410/:1517 очистка
//! и освобождение журнала на отказе внешней сессии).
//!
//! Ключевая линия директивы — слоты, создаваемые ВНУТРИ компонентных
//! колбэков: ядро держит их kernel-ячейки (арена `Store` вложенной сессии)
//! в журнале до конца внешней операции и пишет в них при откате. Слой
//! паркует вложенные `Store` до дренажа внешней операции (node.rs
//! PARKED_STORES) и на выходе внешней операции сверяет пользовательские
//! out-цели припаркованных сессий с ядерной истиной (`settle_parked_outs`):
//! зануленные ядром по журналу ячейки дают `None`, живые виджеты — `Some`.
//! В C пользовательская ячейка та же, и `journal_clear` зануляет её сам.
//!
//! Ячейки внутри колбэков — `Rc<RefCell<Option<Widget>>>` (userdata-канал):
//! сырая ссылка из `out(&mut …)` живёт до конца операции, доступа извне в
//! этот промежуток нет — заём берётся на время вызова `ui_add` внутри
//! колбэка, а ядро пишет в ячейку синхронно в этом же вызове.

use forma::prelude::*;
use forma::{FormaUIComponent, FuiComponent};
use std::cell::RefCell;
use std::rc::Rc;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

type OutCell = Rc<RefCell<Option<Widget>>>;

/// Колбэк-компонента, отказанная публичным путём: вложенный `ui_add` с
/// дублированным именем даёт слойный отказ, колбэк возвращает его ядром как
/// `ERR_COMPONENT`. Без паники — паника покрывается отдельным сценарием.
fn failing_add(parent: &mut Widget) -> Result<(), BuildFailure> {
    parent.ui_add(Tree::new(
        FuiBox::new().name("dup_in_callback").add(FuiLabel::new().name("dup_in_callback")),
    ))?;
    Ok(())
}

/// 1. Успешное заполнение: все слоты получают живые дескрипторы, повторная
/// ячейка — последнюю запись; слоты корня, попапа и спутника тоже заполняются.
#[test]
fn success_fills_all_slots() {
    let mut w = win("out-success");
    let mut box_cell = None;
    let mut label_cell = None;
    let mut btn_cell = None;
    let mut twice_cell = None;
    let root = w
        .ui_build(Tree::new(
            FuiBox::new()
                .name("r")
                .out(&mut box_cell)
                .add(FuiLabel::new().name("l1").text("a").out(&mut label_cell))
                .add(FuiButton::new().name("b1").text("b").out(&mut btn_cell))
                .add(FuiLabel::new().name("t1").text("first").out(&mut twice_cell))
                .add(FuiLabel::new().name("t2").text("last").out(&mut twice_cell)),
        ))
        .expect("ui_build");

    assert!(box_cell.is_some_and(|d| d.is_alive() && d.get_id() == root.get_id()),
        "слот корня не получил корень");
    let label = label_cell.expect("слот метки");
    let btn = btn_cell.expect("слот кнопки");
    assert!(label.is_alive() && label.get_id() == w.find_widget("l1").unwrap().get_id());
    assert!(btn.is_alive() && btn.get_id() == w.find_widget("b1").unwrap().get_id());
    let last = twice_cell.expect("повторная ячейка пуста");
    assert!(last.is_alive(), "последняя запись не жива");
    assert_eq!(
        last.get_id(),
        w.find_widget("t2").unwrap().get_id(),
        "повторный out обязан разрешаться последней записью (t2)"
    );
    assert_ne!(last.get_id(), w.find_widget("t1").unwrap().get_id());

    // Слот в попапе и спутнике: та же модель, другое окно-носитель.
    let mut pop_cell = None;
    let p = w
        .ui_popup(FormaPopupConfig::default(),
                 Tree::new(FuiLabel::new().out(&mut pop_cell).text("panel")))
        .expect("ui_popup");
    assert!(pop_cell.as_ref().is_some_and(|d| d.is_alive()), "слот попапа пуст");
    drop(p);

    let mut sat_cell = None;
    let sat = w
        .ui_floatwin(
            FormaFloatWinConfig {
                window: FormaWindowConfig {
                    title: "sat".into(), width: 320, height: 240, ..Default::default()
                },
                ..Default::default()
            },
            Tree::new(FuiBox::new().out(&mut sat_cell)),
        )
        .expect("ui_floatwin");
    assert!(sat_cell.as_ref().is_some_and(|d| d.is_alive()), "слот спутника пуст");
    drop(sat);
}

/// 2. Отказ до материализации: слойный отказ (дубликат имени) — ядро не
/// вызывалось, прежнее дерево и его дескрипторы целы, ячейки None.
#[test]
fn layer_failure_before_materialization() {
    let mut w = win("out-layer");
    let root = w.ui_build(Tree::new(FuiBox::new().name("base").add(FuiLabel::new().text("x"))))
        .expect("ui_build");
    let before = w.widgets().len();

    let mut cell = None;
    let r = w.ui_build(Tree::new(
        FuiBox::new().name("base2").add(FuiLabel::new().name("base2").out(&mut cell)),
    ));
    let Err(e) = r else { panic!("дубликат имени обязан быть слойным отказом") };
    assert_eq!(e.error.name(), "duplicate_name", "фактический отказ: {e:?}");
    assert!(cell.is_none(), "слот заполнился при отказе до материализации");
    assert!(root.is_alive(), "прежнее дерево повреждено слойным отказом");
    assert_eq!(w.widgets().len(), before, "ядро создало виджеты при слойном отказе");
}

/// 3. Отказ после частичной материализации: первый ребёнок создан, компонента
/// отказывает — слойные ячейки пусты; в `ui_add` прежнее дерево цело, в
/// `ui_build` корень откачен (небезопасное окно без корня), окно пригодно.
#[test]
fn kernel_failure_after_partial_materialization() {
    let mut w = win("out-partial");
    let base = w.ui_build(Tree::new(FuiBox::new().name("base").add(FuiLabel::new().text("b"))))
        .expect("ui_build");

    // add: частично собранное поддерево уничтожается откатом, прежнее дерево живо.
    let mut add_cell = None;
    let r = base.ui_add(Tree::new(
        FuiBox::new()
            .add(FuiLabel::new().name("kept").text("a").out(&mut add_cell))
            .add(FuiComponent::new()
                .component(FormaUIComponent::new((), |p, _| failing_add(p)))),
    ));
    let Err(e) = r else { panic!("отказ компоненты обязан отказать add") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    assert!(add_cell.is_none(), "слот частичной сборки не очищен");
    assert!(base.is_alive(), "родитель повреждён откатом add");
    assert!(w.find_widget("kept").is_none(), "частичное поддерево пережило откат");

    // build: отказ после создания метки — ячейка None, прежний корень уже снят.
    let mut build_cell = None;
    let r = w.ui_build(Tree::new(
        FuiBox::new()
            .add(FuiLabel::new().out(&mut build_cell).text("a"))
            .add(FuiComponent::new()
                .component(FormaUIComponent::new((), |p, _| failing_add(p)))),
    ));
    let Err(e) = r else { panic!("отказ компоненты обязан отказать build") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    assert!(build_cell.is_none(), "слот не очищен при отказе build");
    assert!(!base.is_alive(), "прежний корень обязан быть снят при отказе build");
    assert!(w.widgets().is_empty(), "после отката build дерево не пусто");

    let rebuilt = w
        .ui_build(Tree::new(FuiBox::new().name("after_fail").add(FuiLabel::new().text("ok"))))
        .expect("пересборка после отказа");
    assert!(rebuilt.is_alive(), "окно непригодно после отката");
}

/// 4. Несколько выходных слотов в одной операции — независимо заполненные
/// ячейки (базовое покрытие повторной ячейки в сценарии 1).
#[test]
fn multiple_slots_fill_independently() {
    let mut w = win("out-multi");
    let mut cells: Vec<Option<Widget>> = vec![None, None, None, None, None];
    let tree = Tree::new(FuiBox::new().extend(cells.iter_mut().enumerate().map(|(i, c)| {
        let mut l = FuiLabel::new().name(format!("s{i}")).text(format!("s{i}"));
        if i % 2 == 1 {
            l = l.out(c);
        }
        l
    })));
    w.ui_build(tree).expect("ui_build");
    for (i, c) in cells.iter().enumerate() {
        if i % 2 == 1 {
            let d = c.as_ref().unwrap_or_else(|| panic!("слот {i} пуст"));
            assert!(d.is_alive(), "слот {i} мёртв");
            assert_eq!(d.get_id(), w.find_widget(&format!("s{i}")).unwrap().get_id());
        }
    }
}

/// 5. Слоты внутри компонентных колбэков: успех — вложенный `ui_add`
/// заполняет пользовательскую ячейку внешнего стека (директива: «слоты,
/// создаваемые внутри компонентных callback»).
#[test]
fn slot_inside_component_callback_succeeds() {
    let mut w = win("out-callback");
    let cell: OutCell = Rc::new(RefCell::new(None));
    let second: OutCell = Rc::new(RefCell::new(None));
    let c2 = Rc::clone(&second);
    w.ui_build(Tree::new(
        FuiBox::new()
            .name("cb_root")
            .add(FuiComponent::new().component(FormaUIComponent::new(Rc::clone(&cell), move |p, ud| {
                p.ui_add(Tree::new(FuiLabel::new().text("in").out(&mut *ud.borrow_mut())))?;
                Ok(())
            })))
            .add(FuiComponent::new().component(FormaUIComponent::new(c2, move |p, ud| {
                let box_ = p.ui_add(Tree::new(FuiBox::new()))?;
                box_.ui_add(Tree::new(FuiButton::new().text("deep").out(&mut *ud.borrow_mut())))?;
                Ok(())
            }))),
    ))
    .expect("ui_build с компонентами");

    let first = cell.borrow().clone().expect("слот первой компоненты пуст");
    assert!(first.is_alive(), "дескриптор из колбэка мёртв");
    let deep = second.borrow().clone().expect("слот второй компоненты пуст");
    assert!(deep.is_alive(), "дескриптор из вложенного add мёртв");
}

/// 6. Отказ внешней сессии после успешного вложенного вызова (регрессия
/// Р-9 V-A): ядро зануляет kernel-ячейки припаркованных сессий по журналу
/// (forma_ui.c:1315-1316), слой обязан сбросить и пользовательские out-цели
/// вложенных сессий — дескрипторы в них указывают на откаченные виджеты.
#[test]
fn outer_failure_clears_slots_of_succeeded_nested_calls() {
    let mut w = win("out-outer-fail");
    let nested: OutCell = Rc::new(RefCell::new(None));
    let n2 = Rc::clone(&nested);
    let mut outer_cell = None;
    let r = w.ui_build(Tree::new(
        FuiBox::new()
            .add(FuiComponent::new().component(FormaUIComponent::new(n2, move |p, ud| {
                p.ui_add(Tree::new(FuiLabel::new().text("ok").out(&mut *ud.borrow_mut())))?;
                Ok(())
            })))
            .add(FuiComponent::new()
                .component(FormaUIComponent::new((), |p, _| failing_add(p))))
            .add(FuiLabel::new().out(&mut outer_cell).text("never-built")),
    ));
    let Err(e) = r else { panic!("отказ второй компоненты обязан отказать сборку") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    assert!(
        nested.borrow().is_none(),
        "пользовательская ячейка успешной вложенной сессии пережила отказ внешней — \
         дескриптор указывает на уничтоженный откатом виджет"
    );
    assert!(outer_cell.is_none(), "слойная ячейка узла после отказа не очищена");
    assert!(w.widgets().is_empty(), "откат build обязан снять всё дерево");

    let rebuilt = w
        .ui_build(Tree::new(FuiBox::new().name("re").add(FuiLabel::new().text("ok"))))
        .expect("пересборка");
    assert!(rebuilt.is_alive());
}

/// 7. Повторная сборка: новые операции перезаписывают ячейки новыми
/// дескрипторами; отказ между сборками не оставляет мусора; окно пригодно.
#[test]
fn rebuild_rewrites_slots() {
    let mut w = win("out-rebuild");
    let mut cell = None;
    let first = w
        .ui_build(Tree::new(FuiBox::new().name("v1").out(&mut cell).add(FuiLabel::new().text("a"))))
        .expect("build 1");
    let h1 = cell.expect("слот после build 1");
    assert_eq!(h1.get_id(), first.get_id());

    let second = w
        .ui_build(Tree::new(FuiBox::new().name("v2").out(&mut cell).add(FuiLabel::new().text("b"))))
        .expect("build 2");
    let h2 = cell.expect("слот после build 2");
    assert_eq!(h2.get_id(), second.get_id(), "пересборка не перезаписала ячейку");
    assert_ne!(h1.get_id(), h2.get_id(), "разные сборки дали один id корня");
    assert!(!h1.is_alive(), "дескриптор прежнего корня пережил замену");

    // Отказ посередине: ячейка сбрасывается, следующая сборка заполняет заново.
    let r = w.ui_build(Tree::new(
        FuiBox::new().out(&mut cell)
            .add(FuiComponent::new()
                .component(FormaUIComponent::new((), |p, _| failing_add(p)))),
    ));
    assert!(r.is_err(), "отказ ожидался");
    assert!(cell.is_none(), "ячейка не очищена при отказе пересборки");
    let third = w
        .ui_build(Tree::new(FuiBox::new().name("v3").out(&mut cell)))
        .expect("build 3");
    assert_eq!(cell.unwrap().get_id(), third.get_id());
}

/// 8. Время жизни промежуточного ABI-хранилища: вложенная сессия с деревом,
/// переходящим границы чанков арены (`Store::cellz`, блоки 16→…→256) —
/// ядро держит все kernel-ячейки в журнале до конца внешней операции и пишет
/// в них при откате. Парковка `Store` обязана покрывать весь диапазон; до
/// неё дренаж по возвращении `ui_add` давал запись в освобождённую арену.
#[test]
fn nested_session_survives_kernel_journal_writes_across_chunks() {
    let mut w = win("out-arena");
    let marks: Vec<OutCell> = (0..3).map(|_| Rc::new(RefCell::new(None))).collect();
    let m = marks.clone();
    let mut outer_cell = None;
    let r = w.ui_build(Tree::new(
        FuiBox::new()
            .add(FuiComponent::new().component(FormaUIComponent::new(m, move |p, m| {
                // 300 узлов: ячейки распределяются по нескольким блокам арены;
                // заёмы ячеек — временные внутри map-замыкания, адреса значений
                // под `Rc` стабильны, слой пишет в них после возврата ядра.
                let big = FuiBox::new().extend((0..300).map(|i| {
                    let mut l = FuiLabel::new().text(format!("n{i}"));
                    if i == 50 {
                        l = l.out(&mut *m[0].borrow_mut());
                    }
                    if i == 150 {
                        l = l.out(&mut *m[1].borrow_mut());
                    }
                    if i == 250 {
                        l = l.out(&mut *m[2].borrow_mut());
                    }
                    l
                }));
                p.ui_add(Tree::new(big))?;
                Ok(())
            })))
            .add(FuiComponent::new()
                .component(FormaUIComponent::new((), |p, _| failing_add(p))))
            .add(FuiLabel::new().out(&mut outer_cell).text("x")),
    ));
    let Err(e) = r else { panic!("отказ ожидался") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    for (i, c) in marks.iter().enumerate() {
        assert!(c.borrow().is_none(), "ячейка {i} вложенной сессии не очищена");
    }
    assert!(outer_cell.is_none());
    assert!(w.widgets().is_empty(), "откат обязан снять всё дерево");
    let rebuilt = w
        .ui_build(Tree::new(FuiBox::new().name("re2").add(FuiLabel::new().text("ok"))))
        .expect("пересборка после записи журнала в припаркованную арену");
    assert!(rebuilt.is_alive());
}

/// 9. Время жизни пользовательских Rust-ссылок: ячейка — обычный
/// `Option<Widget>`, слой не держит заём после вызова: ячейку можно читать,
/// опустошать, перемещать между операциями; `Tree` не ссылается на неё.
#[test]
fn user_cell_lifetimes_are_plain_ownership() {
    let mut w = win("out-lifetime");
    let mut cell = None;
    let root = w
        .ui_build(Tree::new(FuiBox::new().name("u1").out(&mut cell)))
        .expect("build 1");
    // Ячейку можно опустошить и переместить — слой ничего не пишет после успеха.
    let h = cell.take().expect("слот опустошён пользователем");
    assert_eq!(h.get_id(), root.get_id());
    let mut moved = vec![cell];
    assert!(moved[0].is_none());

    // Следующая операция переиспользует ту же ячейку из другого места.
    w.ui_build(Tree::new(FuiBox::new().name("u2").out(&mut moved[0])))
        .expect("build 2");
    let h2 = moved[0].as_ref().expect("слот из vec заполнен");
    assert!(h2.is_alive());

    let mut pop_cell = None;
    let p = w
        .ui_popup(FormaPopupConfig::default(),
                 Tree::new(FuiLabel::new().out(&mut pop_cell).text("p")))
        .expect("ui_popup");
    assert!(pop_cell.is_some_and(|d| d.is_alive()));
    drop(p);

    // Ячейка в własном scope, умерщвлённом до конца окна: заём не тянется.
    {
        let mut short = None;
        let short_root = w
            .ui_build(Tree::new(FuiBox::new().name("u3").out(&mut short)))
            .expect("build 3");
        assert_eq!(short.as_ref().unwrap().get_id(), short_root.get_id());
    }
    assert!(w.find_widget("u3").is_some(), "виджет жив и без ячейки");
}

/// 10. Паника в колбэке: трамплин удерживает её (`ERR_COMPONENT`), сообщение
/// доходит в `BuildFailure::panic`; все ячейки — и слойные, и вложенных
/// сессий — очищены (журнал ядра + `settle_parked_outs`).
#[test]
fn panic_in_callback_clears_slots() {
    let mut w = win("out-panic");
    let nested: OutCell = Rc::new(RefCell::new(None));
    let n2 = Rc::clone(&nested);
    let mut outer_cell = None;
    let r = w.ui_build(Tree::new(
        FuiBox::new()
            .add(FuiComponent::new().component(FormaUIComponent::new(n2, move |p, ud| {
                p.ui_add(Tree::new(FuiLabel::new().text("filled").out(&mut *ud.borrow_mut())))?;
                panic!("boom");
            })))
            .add(FuiLabel::new().out(&mut outer_cell).text("never")),
    ));
    let Err(e) = r else { panic!("паника обязана отказать сборку") };
    assert_eq!(e.error.name(), "component", "фактическая классификация: {e:?}");
    assert_eq!(e.panic.as_deref(), Some("boom"), "сообщение паники потеряно");
    assert!(nested.borrow().is_none(), "ячейка вложенной сессии пережила панику");
    assert!(outer_cell.is_none());
    assert!(w.widgets().is_empty());
    let rebuilt = w
        .ui_build(Tree::new(FuiBox::new().name("re3").add(FuiLabel::new().text("ok"))))
        .expect("пересборка после паники");
    assert!(rebuilt.is_alive());
}

/// 11. Отсутствие UAF при обращении ядра к журналу: последовательность двух
/// разных очисток — по границе отказавшей компоненты (форма :1141, только её
/// слоты) и целиком при отказе add верхнего уровня (:1409-1410). Отказавший
/// add уводит всё поддерево вызова (forma_ui.c:1214), включая содержимое
/// успешных соседей-компонент; пользовательские ячейки всех вложенных сессий
/// при этом сброшены синхронно — висячих дескрипторов не остаётся.
#[test]
fn journal_boundary_and_session_clears_do_not_corrupt() {
    let mut w = win("out-uaf");
    let base = w.ui_build(Tree::new(FuiBox::new().name("host").add(FuiLabel::new().text("b"))))
        .expect("ui_build");

    let cells: Vec<OutCell> = (0..6).map(|_| Rc::new(RefCell::new(None))).collect();
    let (a1, a2) = (Rc::clone(&cells[0]), Rc::clone(&cells[1]));
    let (b1, b2) = (Rc::clone(&cells[2]), Rc::clone(&cells[3]));
    let (c1, c2) = (Rc::clone(&cells[4]), Rc::clone(&cells[5]));

    let r = base.ui_add(Tree::new(
        FuiBox::new()
            .add(FuiComponent::new().component(FormaUIComponent::new((a1, a2), move |p, (c, d)| {
                p.ui_add(Tree::new(FuiLabel::new().text("a1").out(&mut *c.borrow_mut())))?;
                p.ui_add(Tree::new(FuiLabel::new().text("a2").out(&mut *d.borrow_mut())))?;
                Ok(())
            })))
            .add(FuiComponent::new().component(FormaUIComponent::new((b1, b2), move |p, (c, d)| {
                p.ui_add(Tree::new(FuiLabel::new().text("b1").out(&mut *c.borrow_mut())))?;
                p.ui_add(Tree::new(FuiLabel::new().text("b2").out(&mut *d.borrow_mut())))?;
                Ok(())
            })))
            .add(FuiComponent::new().component(FormaUIComponent::new((c1, c2), move |p, (c, d)| {
                p.ui_add(Tree::new(FuiLabel::new().text("c1").out(&mut *c.borrow_mut())))?;
                p.ui_add(Tree::new(FuiLabel::new().text("c2").out(&mut *d.borrow_mut())))?;
                failing_add(p)
            }))),
    ));
    let Err(e) = r else { panic!("отказ компоненты C обязан отказать add") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    for (i, c) in cells.iter().enumerate() {
        assert!(c.borrow().is_none(), "ячейка {i} не очищена ({})", i);
    }
    // Откат add уводит всё поддерево вызова (forma_ui.c:1214) — содержимое
    // успешных соседей уничтожено вместе с корнем add; ячейки сброшены по
    // журналу (:1409-1410), дескрипторы не переживают откат.
    for name in ["a1", "a2", "b1", "b2", "c1", "c2", "dup_in_callback"] {
        assert!(w.find_widget(name).is_none(), "{name} пережил откат");
    }
    assert!(base.is_alive(), "родитель add повреждён");
}
