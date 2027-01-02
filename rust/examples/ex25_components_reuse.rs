//! Пример 25: переиспользование компонентов (FormaUIComponent, Р-11).
//!
//! В C компонент — пара `{build, userdata}`, ставится в любую точку дерева
//! (`FuiComponent`) и строит содержимое через `forma_ui_add`. Safe-слой
//! отображает это 1:1: `FormaUIComponent::new(userdata, build)` — колбэк
//! `FnMut(&mut Widget, &mut T) -> Result<(), BuildFailure}`, содержимое —
//! через публичный `parent.ui_add(...)`, в `ui!` — узел
//! `FuiComponent[component: …]` (свойство, детей у узла нет). Здесь один и
//! тот же *код* сборки ставится в ТРИ места (header/body/footer), каждый
//! экземпляр различает родителя через `Widget::get_name()` и пишет имена
//! своих виджетов с суффиксом точки вставки.
//!
//! Второй контракт: повторная сборка дерева с ТЕМИ ЖЕ именами живых виджетов
//! даёт `FormaError::NameOccupied`, а старое дерево остаётся живым (атомарная
//! отказ-семантика `ui_build`).
//!
//! Кадров — 3, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex25_components_reuse.c`.

use std::cell::RefCell;
use std::rc::Rc;

use forma::prelude::*;

/// Фабрика одного и того же компонента для N мест вставки. Журналы сборки —
/// общие `Rc` внутри userdata (аналог общего состояния через userdata в C),
/// тег различает экземпляры.
type BadgeState = (Rc<RefCell<Vec<String>>>, Rc<RefCell<Vec<String>>>);

fn badge(tag: &'static str, state: BadgeState) -> FuiComponent {
    FuiComponent::new().component(FormaUIComponent::new(
        state,
        move |parent: &mut Widget, st: &mut BadgeState| {
            let (log, parents) = st;
            log.borrow_mut().push(format!("build:{tag}"));
            parents.borrow_mut().push(
                parent.get_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default(),
            );
            parent.ui_add(Tree::new(
                FuiBox::new()
                    .name(format!("badge_{tag}"))
                    .direction(FormaDirection::Horizontal)
                    .add(FuiLabel::new().name(format!("badge_{tag}_text")).text("component")),
            ))?;
            Ok(())
        },
    ))
}

fn main() {
    let mut window = FormaWindowConfig {
        title: "Andromeda — reusable components".into(),
        width: 440,
        height: 320,
        root_color: FormaColor::from_hex("#0b1020").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    let base = forma::handle_count();
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Ok(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0) {
        assert!(window.set_font(&f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт не найден");
    }

    let log: Rc<RefCell<Vec<String>>> = Rc::new(RefCell::new(Vec::new()));
    let parents: Rc<RefCell<Vec<String>>> = Rc::new(RefCell::new(Vec::new()));

    // Один код — три точки вставки; содержимое строит `parent.ui_add`.
    let mk = || (Rc::clone(&log), Rc::clone(&parents));
    window
        .ui_build(Tree::new(
            FuiBox::new()
                .name("root")
                .direction(FormaDirection::Vertical)
                .padding(12.0)
                .spacing(6.0)
                .add(FuiBox::new().name("header").add(badge("header", mk())))
                .add(FuiBox::new().name("body").add(badge("body", mk())))
                .add(FuiBox::new().name("footer").add(badge("footer", mk()))),
        ))
        .expect("forma_ui_build с тремя компонентами");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // 1) Один код — три экземпляра: build вызван трижды, родители разные.
    assert_eq!(log.borrow().as_slice(), ["build:header", "build:body", "build:footer"]);
    assert_eq!(parents.borrow().as_slice(), ["header", "body", "footer"]);
    println!("[ok] component builds = {} (родители: {:?})", log.borrow().len(), parents.borrow());

    // 2) Каждый экземпляр построил свои виджеты — проверяем обратным чтением.
    for tag in ["header", "body", "footer"] {
        let bx = window.find_widget(&format!("badge_{tag}")).expect("widget badge_*");
        let tx = window.find_widget(&format!("badge_{tag}_text")).expect("widget badge_*_text");
        assert!(bx.is_alive() && tx.is_alive());
        let cfg = tx.label_get().expect("forma_label_get внутри компонента");
        assert_eq!(cfg.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()), Some("component"));
    }
    let hb = window.find_widget("badge_header").unwrap().get_bounds().expect("bounds");
    let fb = window.find_widget("badge_footer").unwrap().get_bounds().expect("bounds");
    println!("[ok] badge rects: header y={:.0}, footer y={:.0} (разные места дерева)", hb.y, fb.y);
    assert!(fb.y > hb.y, "компоненты встали не в свои контейнеры");

    // 3) Повторная сборка с теми же именами → NameOccupied, старое дерево живо.
    let err = window
        .ui_build(Tree::new(
            FuiBox::new()
                .name("root") // занято живым виджетом прежнего дерева
                .add(badge("header", mk())),
        ))
        .expect_err("пересборка с тем же именем обязана отклоняться");
    println!("[ok] rebuild rejected: {:?}", err.error);
    assert!(matches!(err.error, FormaError::NameOccupied(_)), "ожидался NameOccupied, получено {:?}", err.error);
    assert!(window.find_widget("badge_body").unwrap().is_alive(), "отказавшая пересборка повредила живое дерево");
    assert_eq!(log.borrow().len(), 3, "компонент построился несмотря на отказ сборки");

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex25_components_reuse");
}
