//! Пример 13: тематизация — палитра через `FormaColor`-математику.
//!
//! Глобального объекта темы в ядре нет (проверено по списку публичных
//! заголовков): тема = набор цветов, который пример считает OKLab-операциями
//! ядра и раскладывает по виджетам `forma_button_set`/`forma_box_set`.
//! Все проверки — точное обратное чтение: ядро хранит цвет дословно, поэтому
//! round-trip обязан быть бит-в-бит.
//!
//! Кадров — три, `forma_window_show` не вызывается.
//! C-двойник: `tests/rust_twins/twin_ex13_theming.c`.

use forma::color::{FormaColorMix, FormaColorOps};
use forma::prelude::*;

fn main() {
    // База реестра — ДО построения дерева (правило 4 EXAMPLES-PLAN).
    let base_count = forma::handle_count();

    let mut window = FormaWindowConfig { title: "Andromeda — theme pass".into(), width: 420, height: 300, root_color: FormaColor::from_hex("#05070d").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Ok(f) = &font {
        assert!(window.set_font(f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден — font_size не задаётся");
    }

    // --- палитра: каждая операция = один вызов ядра (forma_color.h) ---------
    let base = FormaColor::from_hex("#2878ff").unwrap();
    assert_eq!(base.to_hex(), "#2878ff", "hex round-trip сломался");
    let light = base.lighten(0.12).expect("forma_color_lighten");
    let dark = base.darken(0.10).expect("forma_color_darken");
    assert!(light.luminance() > base.luminance(), "lighten не осветлил");
    assert!(dark.luminance() < base.luminance(), "darken не затемнил");
    let hover = base.mix(dark, 0.5, FormaColorMix::Oklab).expect("forma_color_mix");
    let active = base.darken(0.25).unwrap();
    // Поворот на 0° — тождество (расстояние OKLab ~ 0), на 120° — заметный сдвиг.
    assert!(base.distance(base.hue_rotate(0.0).unwrap()) < 1e-6, "hue_rotate(0) не тождественен");
    let rotated = base.hue_rotate(120.0).unwrap();
    assert!(base.distance(rotated) > 0.05, "hue_rotate(120) не изменил цвет");
    let white = FormaColor::from_hex("#ffffff").unwrap();
    assert!(white.contrast(base) > 1.5, "контраст бел/синий нечитаем");
    // invert меняет каналы, альфу сохраняет.
    let inv = base.invert().unwrap();
    assert!((inv.a - base.a).abs() < 1e-6, "invert задел альфу");
    println!("[ok] palette: base={} light={} dark={} hover={}", base.to_hex(), light.to_hex(), dark.to_hex(), hover.to_hex());

    let panel = FormaColor::from_hex("#101828").unwrap();
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 20.0, spacing: 10.0,
                   background: panel] {
                FuiLabel[name: "caption", text: "engine status", font_size: 16.0, text_color: light],
                FuiButton[name: "cta", text: "Ignite", width: FormaSize::Fill,
                          background: base, rounding: 8.0],
                FuiInput[name: "search", placeholder: "filter systems",
                         border: forma_border(Some(base), Some(forma_metric(1.5))), rounding: 6.0],
            }
        })
        .expect("forma_ui_build");

    // Декларативный цвет читается обратно без потерь.
    let search = window.find_widget("search").expect("forma_window_find_widget(search)");
    assert_eq!(search.input_get().expect("forma_input_get").border,
               Some(FormaBorder { color: Some(base), width: Some(forma_metric(1.5)) }));

    // Императивный проход темы: вешаем на готовую кнопку все состояния.
    let cta = window.find_widget("cta").expect("forma_window_find_widget(cta)");
    assert!(cta.button_set(&FormaButtonConfig {
        hover_background: Some(hover),
        active_background: Some(active),
        text_color: Some(white),
        hover_text_color: Some(light),
        active_text_color: Some(dark),
        border: Some(forma_border(Some(dark), Some(forma_metric(1.0)))),
        ..Default::default()
    }).is_ok(), "forma_button_set отказал");
    let themed = cta.button_get().expect("forma_button_get");
    assert_eq!(themed.background, Some(base), "declarative background потерян после set");
    assert_eq!(themed.hover_background, Some(hover));
    assert_eq!(themed.active_background, Some(active));
    assert_eq!(themed.text_color, Some(white));
    assert_eq!(themed.border.and_then(|b| b.color), Some(dark));
    assert_eq!(themed.border.and_then(|b| b.width), Some(forma_metric(1.0)));
    assert_eq!(themed.background.map(|c| c.to_hex()), Some("#2878ff".to_string()));

    // Контейнер: set → readback → clear. После clear_background поле должно
    // вернуться в UNSET (None), а не в чёрный — unset≠0.
    let root = window.find_widget("root").expect("forma_window_find_widget(root)");
    assert_eq!(root.box_get().expect("forma_box_get").background, Some(panel));
    assert!(root.box_set(&FormaBoxConfig { background: Some(active), ..Default::default() }).is_ok(),
        "forma_box_set отказал");
    assert_eq!(root.box_get().unwrap().background, Some(active));
    assert!(root.clear_background().is_ok(), "forma_widget_clear_background отказал");
    assert_eq!(root.box_get().unwrap().background, None, "clear_background оставил цвет");

    // Общие свойства виджетов.
    assert!(cta.set_rounding(10.0).is_ok(), "forma_widget_set_rounding отказал");
    assert_eq!(cta.get_rounding(), 10.0);
    let caption = window.find_widget("caption").expect("forma_window_find_widget(caption)");
    if font.is_ok() {
        assert!(caption.set_font_size(20.0).is_ok(), "forma_widget_set_font_size отказал");
        assert_eq!(caption.get_font_size(), 20.0);
    } else {
        eprintln!("[skip] set_font_size без loaded font");
    }

    // Лакуна безопасного слоя: `FormaEffects` (box/button .effects) не
    // отражены ни в одной Rust-конфигурации (gen_cfg/gen_nodes) — палитру
    // эффектов ядра показывает только C-двойник (gauss backdrop set/get/clear).

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    // Рендер не мутирует тему.
    assert_eq!(cta.button_get().unwrap().hover_background, Some(hover));
    let b = cta.get_bounds().expect("forma_widget_get_bounds");
    println!("[ok] cta bounds = {}x{}", b.width, b.height);
    assert!(b.width > 100.0);

    // Ресурс шрифта снимается до уничтожения окна (см. пример 11).
    drop(font);
    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base_count, "реестр не вернулся к базе");
    println!("PASS ex13_theming");
}
