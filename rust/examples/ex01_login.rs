//! Пример 01: форма входа «Andromeda».
//!
//! Дерево собирается декларативно (`ui!`), затем часть содержимого достраивается
//! императивно (`forma_label_create` + `forma_widget_add`): оба стиля SDK
//! показываются на одном сценарии. Кадров — три, бесконечного цикла нет; окна не
//! показываются (`forma_window_show` не вызывается), проверки детерминированные:
//! живой дескриптор, обратное чтение полей, отсутствие накопления реестра.
//!
//! C-двойник: `tests/rust_twins/twin_ex01_login.c` — та же последовательность вызовов
//! ядра через публичные заголовки.

use forma::prelude::*;

fn main() {
    let base = forma::handle_count();
    let mut window = FormaWindowConfig::new()
        .title("Andromeda — sign in")
        .width(420)
        .height(320)
        .min_width(320)
        .min_height(240)
        .resizable(true)
        .root_color(FormaColor::from_hex("#0b1020").unwrap())
        .create()
        .expect("forma_window_create");

    // Шрифт — до сборки дерева: ядро отклоняет font_size без default font окна.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Some(f) = &font {
        assert!(window.set_font(f), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден — font_size не задаётся");
    }

    window
        .set_ui(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 20.0, spacing: 10.0,
                   justify: FormaJustify::Start] {
                FuiLabel[name: "headline", text: "Andromeda", font_size: 22.0],
                FuiInput[name: "login", placeholder: "login", max_length: 32,
                         border_color: [70u8, 90, 140], border_width: 1.0, rounding: 6.0],
                FuiInput[name: "secret", placeholder: "password", filter: FormaInputFilter::Ascii,
                         read_only: false, rounding: 6.0],
                FuiButton[name: "signin", text: "Sign in", width: FormaSize::Fill,
                          background: [40u8, 120, 255], rounding: 8.0],
            }
        })
        .expect("forma_ui_build");

    // Императивная часть: строка статуса создаётся тем же окном и прикрепляется
    // к уже живому корню (`forma_label_create` + `forma_widget_add`).
    let root = window.root().expect("forma_window_get_root");
    let status = window
        .label_create(&FormaLabelConfig {
            name: Some(FormaText::from("status")),
            text: Some(FormaText::from("credentials required")),
            text_color: Some(FormaColor::from_hex("#ffb86b").unwrap()),
            ..Default::default()
        })
        .expect("forma_label_create");
    assert!(root.add(&status), "forma_widget_add");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let signin = window.widget("signin").expect("forma_window_find_widget(signin)");
    let login = window.widget("login").expect("forma_window_find_widget(login)");
    assert!(signin.is_alive() && login.is_alive() && status.is_alive());
    // Императивно созданному виджету тоже можно дать имя и найти его тем же
    // вызовом. Двойник сравнивает указатель с дескриптором напрямую; безопасный
    // слой равенства дескрипторов не даёт (Widget не реализует PartialEq),
    // поэтому проверка ограничивается живостью резолва.
    assert!(window.widget("status").expect("forma_window_find_widget(status)").is_alive());

    // Обратное чтение: поле поля = форма входа читает то, что задала.
    let login_cfg = login.input_get().expect("forma_input_get");
    assert_eq!(
        login_cfg.placeholder.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("login")
    );
    let st_cfg = status.label_get().expect("forma_label_get");
    assert_eq!(
        st_cfg.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("credentials required")
    );

    // Заполнение полей императивно — тот же путь, что у обработчика on_change.
    assert!(login.input_set(&FormaInputConfig {
        text: Some(FormaText::from("cmdr@andromeda")),
        ..Default::default()
    }), "forma_input_set");
    let filled = login.input_get().unwrap();
    assert_eq!(
        filled.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("cmdr@andromeda")
    );

    let b = signin.bounds().expect("forma_widget_get_bounds");
    println!("[ok] signin bounds = {}x{} @ {},{}", b.width, b.height, b.x, b.y);
    assert!(b.width > 100.0, "Fill не сработал: {}", b.width);
    println!("[ok] дескрипторов в реестре при живом дереве = {}", forma::handle_count());

    window.request_close();
    drop(window);
    let after = forma::handle_count();
    assert_eq!(after, base, "реестр дескрипторов не вернулся к базе: {after} != {base}");
    println!("[ok] handles после drop = {after} == база {base}");
    println!("PASS ex01_login");
}
