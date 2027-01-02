#![cfg(feature = "internals")]
//! §6 повторной приёмки блока B: контракт четырёх декларативных операций
//! (`ui_build`/`ui_add`/`ui_popup`/`ui_floatwin`) в трёх контекстах вызова —
//! на живом ядре, тем же способом, что C-двойник `tests/test_ui_dispatch_ops.c`.
//!
//! Фактический контракт ядра (установлен по коду и подтверждён C-двойником):
//!  - вне dispatch — разрешены все четыре;
//!  - posted-задача (drain-фаза, `render_depth == 0`, `forma_window.h:182-190`)
//!    — разрешены все четыре;
//!  - dispatch (кадр): `ui_build` -> `ERR_ROOT_INSTALL` (forma_ui.c:1255);
//!    `ui_add` под active-родителя -> `ERR_ADD` с ослаблением D02 только при
//!    `factory_depth > 0` (forma_ui.c:1366-1372, forma_widget.c:408);
//!    `ui_popup` -> NULL (контент-хост панели — active корень леса, add
//!    отклоняется, вызов откатывается forma_popup_destroy,
//!    forma_ui.c:1506-1520); `ui_floatwin` -> успех: спутник — отдельное окно
//!    с пустой build-сессией (forma_ui.c:1578-1581, forma_ui.h:894-895).
//!  - D02-исключение действует только в fill-колбэке Recycler: `factory_depth`
//!    ставится вокруг fill, а не create (forma_recycler.c:988-991).
//!
//! Каналы dispatch в Rust — колбэки, которые ядро вызывает без синтеза ввода
//! (дисциплина `tests/reentrancy.rs`): fill-фаза шаблона Recycler. Строку
//! чистого dispatch (`factory_depth == 0`) закрывает C-двойник. Слой не
//! добавляет собственных запретов: `ui_add` в fill проходит публичным API,
//! а операции, недостижимые из `&mut FormaWindow` (заимствование занято
//! кадром), проверяются тем же FFI, что вызывают обёртки слоя, — любой
//! layer-гейт на этом пути был бы виден как расхождение с C.

use forma::prelude::*;
use forma::raw;
use forma_sys as f;
use std::cell::RefCell;
use std::rc::Rc;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

/// Корень экземпляра Recycler без имени: имя заявляется один раз на виджет
/// (дисциплина `tests/reentrancy.rs::abox`).
fn abox() -> FormaBoxConfig {
    FormaBoxConfig { direction: Some(FormaDirection::Vertical), ..Default::default() }
}

/// Box-узел для прямых FFI-вызовов: zero-init = значения по умолчанию
/// (forma_ui.h:196-200). Конфиг создаёт вызывающий и держит в своём кадре —
/// поле `box_` в биндинге сырой указатель, ссылка на локал helper-функции
/// висла бы после move. Узел обязан жить на точке вызова.
fn raw_box_node(b: &f::FormaUIBoxNode) -> f::FormaUINode {
    f::FormaUINode { kind: f::FORMA_UI_BOX, anon: f::FormaUINode_anon { box_: b } }
}

/// Конфиг спутника для прямых FFI-вызовов. CString живёт на точке вызова
/// вместе с конфигом.
fn raw_floatwin_cfg(title: &str) -> (std::ffi::CString, f::FormaFloatWinConfig) {
    let t = std::ffi::CString::new(title).unwrap();
    let mut wc = f::FormaWindowConfig::default();
    wc.title = f::FormaString { value: t.as_ptr(), set: true };
    wc.width = 320;
    wc.height = 240;
    let cfg = f::FormaFloatWinConfig::default();
    (t, f::FormaFloatWinConfig { forma_reserved: false, window: wc, ..cfg })
}

type SatPtr = Rc<RefCell<*mut f::FormaWindow>>;
type PopPtr = Rc<RefCell<*mut f::FormaPopup>>;

fn take_raw_results(sat: &SatPtr, pop: &PopPtr) {
    let p = *pop.borrow();
    let s = *sat.borrow();
    if !p.is_null() {
        assert!(unsafe { f::forma_popup_destroy(p) }, "forma_popup_destroy отказал");
    }
    if !s.is_null() {
        unsafe { f::forma_window_destroy(s) };
    }
}

/// Вне dispatch: все четыре операции публичным API проходят, панель создаётся
/// закрытой, спутник принадлежит окну-владельцу.
#[test]
fn outside_dispatch_all_four_ops_succeed() {
    let mut w = win("ops-outside");
    let root = w.ui_build(Tree::new(FuiBox::new().name("ops_root"))).expect("ui_build");
    let added = root.ui_add(Tree::new(FuiLabel::new().name("late").text("late"))).expect("ui_add");
    assert!(added.is_alive(), "дескриптор добавленного поддерева не резолвится");

    let p = w
        .ui_popup(FormaPopupConfig::default(), Tree::new(FuiLabel::new().text("panel")))
        .expect("ui_popup");
    assert!(!p.is_open(), "ui_popup обязан создавать закрытую панель");

    let sat = w
        .ui_floatwin(
            FormaFloatWinConfig {
                window: FormaWindowConfig {
                    title: "sat-out".into(),
                    width: 320,
                    height: 240,
                    ..Default::default()
                },
                ..Default::default()
            },
            Tree::new(FuiBox::new().add(FuiLabel::new().text("sat content"))),
        )
        .expect("ui_floatwin");
    unsafe {
        assert_ne!(raw::window(&sat), raw::window(&w), "спутник вернул указатель владельца");
        assert_eq!(
            f::forma_floatwin_get_owner(raw::window(&sat)),
            raw::window(&w),
            "forma_floatwin_get_owner указывает не на владельца"
        );
    }

    drop(p);
    drop(sat);
}

/// Posted-задача (drain-фаза, `render_depth == 0`): все четыре операции
/// разрешены — `ui_add` публичным API, остальные тем же FFI, что вызывают
/// обёртки. Панель создаётся закрытой, спутник — владелец окна.
#[test]
fn posted_tasks_all_four_ops_succeed() {
    let mut w = win("ops-posted");
    let root = w.ui_build(Tree::new(FuiBox::new().name("posted_root"))).expect("ui_build");
    w.render();

    let raw_w = raw::window(&w);
    let log = Rc::new(RefCell::new((false, false, false, false)));
    let sat_cell: SatPtr = Rc::new(RefCell::new(std::ptr::null_mut()));
    let pop_cell: PopPtr = Rc::new(RefCell::new(std::ptr::null_mut()));

    let (l, s, p) = (Rc::clone(&log), Rc::clone(&sat_cell), Rc::clone(&pop_cell));
    let task_root = root;
    assert!(w
        .post(move || {
            let add_ok = task_root.ui_add(Tree::new(FuiLabel::new().text("late"))).is_ok();
            let b = f::FormaUIBoxNode::default();
            let n = raw_box_node(&b);
            let build_ok = unsafe { f::forma_ui_build(raw_w, &n) }.error == f::FORMA_UI_OK;
            let pcfg = f::FormaPopupConfig::default();
            let mut err = f::FormaUIResult::default();
            let popup = unsafe { f::forma_ui_popup(raw_w, &pcfg, &n, &mut err) };
            let popup_ok = !popup.is_null() && !unsafe { f::forma_popup_is_open(popup as *const _) };
            let (_t, fcfg) = raw_floatwin_cfg("sat-posted");
            let mut ferr = f::FormaUIResult::default();
            let sat = unsafe { f::forma_ui_floatwin(raw_w, &fcfg, &n, &mut ferr) };
            let float_ok =
                !sat.is_null() && unsafe { f::forma_floatwin_get_owner(sat) } == raw_w;
            *l.borrow_mut() = (add_ok, build_ok, popup_ok, float_ok);
            *p.borrow_mut() = popup;
            *s.borrow_mut() = sat;
        })
        .is_ok(), "post отклонён");

    w.render();

    let (add_ok, build_ok, popup_ok, float_ok) = *log.borrow();
    assert!(add_ok, "ui_add из posted-задачи отклонён");
    assert!(build_ok, "ui_build из posted-задачи отклонён");
    assert!(popup_ok, "ui_popup из posted-задачи отклонён или панель открыта");
    assert!(float_ok, "ui_floatwin из posted-задачи отклонён");
    take_raw_results(&sat_cell, &pop_cell);
}

/// Dispatch через fill-фазу Recycler (`factory_depth > 0`, D02): `ui_add`
/// проходит публичным API — слой не добавляет запретов; `ui_build` ядро
/// отклоняет `ERR_ROOT_INSTALL`; `ui_popup` проходит закрытой панелью;
/// `ui_floatwin` создаёт спутника владельца.
#[test]
fn dispatch_fill_matrix_matches_c() {
    let mut w = win("ops-dispatch");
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

    let raw_w = raw::window(&w);
    let log = Rc::new(RefCell::new((false, 0i32, false, false)));
    let sat_cell: SatPtr = Rc::new(RefCell::new(std::ptr::null_mut()));
    let pop_cell: PopPtr = Rc::new(RefCell::new(std::ptr::null_mut()));

    let (l, s, p) = (Rc::clone(&log), Rc::clone(&sat_cell), Rc::clone(&pop_cell));
    let tpl = FormaTemplate::new(
        1,
        |ctx| Some(ctx.box_create(&abox()).expect("box")),
        |_, _| {},
    )
    .fill(move |_ctx, root, _tid| {
        let add_ok = root.ui_add(Tree::new(FuiLabel::new().text("row"))).is_ok();
        let b = f::FormaUIBoxNode::default();
        let n = raw_box_node(&b);
        let build_err = unsafe { f::forma_ui_build(raw_w, &n) }.error;
        let pcfg = f::FormaPopupConfig::default();
        let mut err = f::FormaUIResult::default();
        let popup = unsafe { f::forma_ui_popup(raw_w, &pcfg, &n, &mut err) };
        let popup_ok = !popup.is_null() && !unsafe { f::forma_popup_is_open(popup as *const _) };
        let (_t, fcfg) = raw_floatwin_cfg("sat-fill");
        let mut ferr = f::FormaUIResult::default();
        let sat = unsafe { f::forma_ui_floatwin(raw_w, &fcfg, &n, &mut ferr) };
        let float_ok =
            !sat.is_null() && unsafe { f::forma_floatwin_get_owner(sat) } == raw_w;
        *l.borrow_mut() = (add_ok, build_err, popup_ok, float_ok);
        *p.borrow_mut() = popup;
        *s.borrow_mut() = sat;
    });
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(1).is_ok(), "set_count отказал");

    w.render();

    let (add_ok, build_err, popup_ok, float_ok) = *log.borrow();
    assert!(add_ok, "ui_add в fill-фазе отклонён — D02 не проходит через слой");
    assert_eq!(
        build_err, f::FORMA_UI_ERR_ROOT_INSTALL,
        "ui_build в fill-фазе: неверный код отказа ({build_err})"
    );
    assert!(popup_ok, "ui_popup в fill-фазе отклонён или панель открыта");
    assert!(float_ok, "ui_floatwin в fill-фазе отклонён");
    assert!(list.is_alive(), "кадр повредил список");
    take_raw_results(&sat_cell, &pop_cell);
}
