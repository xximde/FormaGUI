//! Пример 2: декларативная форма `ui!` (окно + тулбар + форма входа).
//!
//! ```text
//! FormaWindow[title:"Andromeda", width:800, height:600] {
//!   FuiBox[direction: FormaDirection::Vertical, padding:16.0, spacing:8.0] {
//!     FuiLabel[text:"Welcome", font_size:24.0],
//!     FuiButton[text:"Connect", width: FormaSize::Fill, color:[40,120,255]]
//!   }
//! };
//! ```
//!
//! Два отступления от наивной записи, оба продиктованы C API:
//!  1. `color:` у кнопки -> `background:`. В `FormaUIButtonNode` поля `background`
//!     / `text_color`; свойства `color` у кнопки нет (`color` есть у `FuiSeparator`).
//!     Менять контракт ради примера нельзя, поэтому пример получает корректную форму.
//!  2. Окно создаётся императивно (`FormaWindowConfig { .. }.create()`), а `ui!`
//!     описывает содержимое: первый аргумент C-операции — Rust-приёмник
//!     (`window.ui_build(tree)`), корень `FormaWindow` макросу недоступен.
//!  3. `font_size:` убран из ПЕРВОГО (одношагового) построения. Ядро отклоняет
//!     `forma_widget_set_font_size` без шрифта окна (`forma_widget.c:926-951` ->
//!     `FORMA_UI_ERR_PROPERTY`), а шрифт можно загрузить только в уже созданное
//!     окно. В C тот же порядок: create -> font_load/set_font -> build. Поэтому
//!     остеклённое дерево собирается вторым проходом, после `set_font`.
//!     Вариант снять это ограничение — свойство `font:` у корня, понижаемое в
//!     `forma_font_load` + `forma_window_set_font` между create и build; он
//!     требует согласования с владельцем, здесь не реализован.

use forma::prelude::*;

fn main() {
    // Первый проход: только то, что ядро принимает до загрузки шрифта.
    let mut window = FormaWindowConfig { title: "Andromeda".into(), width: 800, height: 600, ..Default::default() }
        .create()
        .expect("forma_window_create");
    window
        .ui_build(ui! {
            FuiBox[direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiLabel[text: "Welcome"],
                FuiButton[text: "Connect", width: FormaSize::Fill, background: [40u8, 120, 255]]
            }
        })
        .expect("forma_ui_build");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{}/sharetech.otf", fonts), 18.0).expect("font");
    assert!(window.set_font(&font).is_ok(), "forma_window_set_font");

    // Пересборка тем же `ui!` с новым содержимым: декларативный путь полностью
    // эквивалентен императивному (e01) по построенному дереву.
    window
        .ui_build(ui! {
            FuiBox[direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiLabel[name: "title", text: "Welcome", font_size: 24.0],
                FuiButton[name: "connect", text: "Connect", width: FormaSize::Fill, background: [40u8, 120, 255]]
            }
        })
        .expect("forma_ui_build (declarative Tree)");

    let btn = window.find_widget("connect").expect("именованный поиск");
    let label = window.find_widget("title").expect("именованный поиск");
    window.show();
    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(16);
    }
    let b = btn.get_bounds().expect("bounds");
    let l = label.get_bounds().expect("bounds");
    println!("[ok] ui! button   {}x{} @ {},{}", b.width, b.height, b.x, b.y);
    println!("[ok] ui! label    {}x{} @ {},{}", l.width, l.height, l.x, l.y);
    assert!(b.width > 700.0, "Fill по горизонтали не сработал: {}", b.width);

    window.request_close();
    drop(window);
    println!("PASS e02_ui_macro");
}
