//! Пример 03: тулбар и выпадающее меню.
//!
//! Тулбар описан декларативно (`ui!`), пунктир меню — тоже декларативно, но в
//! отдельном popup-дереве (`FormaPopup::build` = `forma_ui_popup`); четвёртая
//! кнопка тулбара и обработчик клика добавляются императивно. Меню
//! якорится на кнопку (`forma_popup_set_anchor`), открывается, живёт кадр и
//! закрывается — без мыши и без ожидания ввода.
//!
//! C-двойник: `tests/rust_twins/twin_ex03_toolbar_menu.c`.

use std::cell::Cell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();
    let mut window = FormaWindowConfig {
        title: "Andromeda — flight deck".into(),
        width: 640,
        height: 400,
        root_color: FormaColor::from_hex("#0a0f1e").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Ok(f) = &font {
        assert!(window.set_font(f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден");
    }

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, spacing: 0.0,
                   padding: FormaPadding::trbl(8.0, 10.0, 8.0, 10.0)] {
                FuiBox[name: "toolbar", direction: FormaDirection::Horizontal, spacing: 6.0,
                       padding: FormaPadding::xy(6.0, 4.0), background: [18u8, 26, 48], rounding: 6.0] {
                    FuiButton[name: "tb_new", text: "New", rounding: 4.0],
                    FuiButton[name: "tb_open", text: "Open", rounding: 4.0],
                    FuiSeparator[width: 1.0, height: 22.0],
                    FuiButton[name: "tb_file", text: "File", rounding: 4.0,
                              background: [32u8, 46, 84]],
                },
                FuiLabel[name: "canvas", text: "main console", width: FormaSize::Fill,
                         height: FormaSize::Fill, horizontal_alignment: FormaHorizontalAlign::Center,
                         vertical_alignment: FormaVerticalAlign::Center],
            }
        })
        .expect("forma_ui_build");

    // Декларативное меню — отдельное дерево, прикреплённое к окну как панель.
    let mut menu = window.ui_popup(
        FormaPopupConfig {
            close_on_escape: forma_bool(true),
            close_on_outside_click: forma_bool(true),
            background: FormaColor::from_hex("#141d36").unwrap(),
            rounding: forma_rounding(8.0),
            ..Default::default()
        },
        ui! {
            FuiBox[name: "menu", direction: FormaDirection::Vertical, spacing: 2.0,
                   padding: FormaPadding::padding(6.0), width: FormaSize::Fixed(180.0)] {
                FuiButton[name: "mi_manifest", text: "Crew manifest", rounding: 4.0],
                FuiButton[name: "mi_charts", text: "Star charts", rounding: 4.0],
                FuiSeparator[],
                FuiButton[name: "mi_quit", text: "Dock and exit", rounding: 4.0,
                          text_color: [255u8, 120, 120]],
            }
        },
    )
    .expect("forma_ui_popup");

    let tb_file = window.find_widget("tb_file").expect("forma_window_find_widget(tb_file)");

    // Императивная часть: кнопка «Comms» в тот же тулбар + обработчик клика.
    let toolbar = window.find_widget("toolbar").expect("forma_window_find_widget(toolbar)");
    let clicks = Rc::new(Cell::new(0u32));
    let comms = window
        .button_create(&FormaButtonConfig {
            name: Some(FormaText::from("tb_comms")),
            text: Some(FormaText::from("Comms")),
            rounding: Some(forma_rounding(4.0)),
            ..Default::default()
        })
        .expect("forma_button_create");
    assert!(toolbar.add(&comms).is_ok(), "forma_widget_add отказал");
    let c = Rc::clone(&clicks);
    assert!(comms.button_set_on_click(Some(move |_w| {
        c.set(c.get() + 1);
    })).is_ok(), "forma_button_set_on_click отказал");
    assert!(comms.set_tooltip(Some("long-range array")).is_ok(), "forma_widget_set_tooltip отказал");

    // Подписка уровня окна: меню должно закрываться по Escape, даже когда
    // обработчик навешен на окно, а не на виджет.
    let sub = window.on(FormaEventType::KeyDown, move |_e| {}).expect("on");
    assert!(sub != 0, "forma_window_on вернул нулевой id");
    println!("[ok] subscriptions = {}", window.subscription_count());

    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // Панель — владеющая обёртка `FormaPopup`; содержимое — её собственность.
    assert!(!menu.is_open(), "панель открылась сама");
    // Контракт ядра: open и open_at требуют предварительный set_bounds —
    // якорь сам по себе bounds не задаёт (forma_popup.c:353, 406).
    assert!(menu.open().is_err(), "открытия без заданных bounds быть не должно");
    assert!(menu.set_bounds(8.0, 34.0, 220.0, 180.0).is_ok(), "forma_popup_set_bounds отказал");
    assert!(menu.set_anchor(&tb_file).is_ok(), "forma_popup_set_anchor отказал");
    assert!(menu.open().is_ok(), "forma_popup_open отказал");
    assert!(menu.is_open());
    let host = menu.get_content().expect("forma_popup_get_content");
    let n_handles = menu.handles().len();
    window.render();

    let hb = host.get_bounds().expect("forma_widget_get_bounds");
    println!("[ok] menu bounds = {}x{} @ {},{}", hb.width, hb.height, hb.x, hb.y);
    assert!(hb.width >= 170.0 && hb.height > 40.0, "меню не разложено");
    println!("[ok] menu handles = {n_handles}");
    assert!(n_handles >= 4, "декларативные пункты меню не связаны с панелью");

    // Пункт меню читается как обычный виджет окна.
    let quit = window.find_widget("mi_quit").expect("forma_window_find_widget(mi_quit)");
    let qcfg = quit.button_get().expect("forma_button_get");
    assert_eq!(
        qcfg.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("Dock and exit")
    );

    menu.close().expect("forma_popup_close отказал");
    assert!(!menu.is_open());
    window.render();

    // `forma_popup_close` снимает только overlay-open флаг и возвращает фокус
    // (forma_popup.c:448-457): панель остаётся живой и пригодной к повторному
    // открытию, а дескриптор — валидным (`Some(false)` выше, а не `None`).
    // Это и есть канон «закрыл → снова открыл».
    assert!(!menu.is_open(), "закрытая панель читается открытой");
    menu.open().expect("forma_popup_open после close отказал");
    window.render();
    assert!(menu.is_open(), "обёртка и дескриптор разошлись после reopen");
    println!("[ok] close → дескриптор жив → повторный open успешен");
    menu.close().expect("forma_popup_close");
    window.render();

    assert!(window.off(sub), "forma_window_off отказал");
    assert_eq!(window.subscription_count(), 0);
    assert_eq!(clicks.get(), 0, "клик пришёл без ввода");

    // Счётчик кнопок тулбара: декларативные + императивная сосуществуют.
    let mut n_tb = 0;
    for name in ["tb_new", "tb_open", "tb_file", "tb_comms"] {
        if window.find_widget(name).map(|w| w.is_alive()) == Some(true) {
            n_tb += 1;
        }
    }
    println!("[ok] toolbar buttons alive = {n_tb}/4");
    assert_eq!(n_tb, 4);

    window.request_close();
    window.render();
    assert!(!window.is_open(), "без подписки закрытие не произошло");

    drop(window);
    let after = forma::handle_count();
    assert_eq!(after, base, "реестр дескрипторов не вернулся к базе: {after} != {base}");
    println!("[ok] handles после drop = {after} == база {base}");
    println!("PASS ex03_toolbar_menu");
}
