//! Пример 17: ограничения размеров (constraints) и их эхо.
//!
//! Три канала установки `FormaConstraints` — декларативные свойства узлов
//! (`min_width:`/`max_height:` в ui!), императивные `forma_widget_set_constraints`
//! и `forma_widget_clear_constraints` — плюс обязательное для контракта
//! обратное чтение `forma_widget_get_constraints`: незаданное ограничение
//! обязано читаться как `None`, а не как ноль (unset ≠ 0), а layout обязан
//! реально клампить bounds. `forma_widget_get_dimensions` возвращает
//! НАСТРОЙКУ размера (Percent/Fixed), а `get_bounds` — факт после клампинга;
//! разница двух чисел и есть доказательство работы constraints.
//!
//! Кадров — 3, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex17_constraints.c`.

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — size constraints".into(), width: 480, height: 360, root_color: FormaColor::from_hex("#0b1020").unwrap(), ..Default::default() }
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

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 20.0, spacing: 6.0] {
                // Настройка — Percent(60) от внутренней ширины 440 = 264, но
                // declared max_width=260 обязан урезать факт до 260.
                FuiBox[name: "panel", width: FormaSize::Percent(60.0), height: FormaSize::Fixed(24.0),
                       min_width: 120.0, max_width: 260.0, background: [30u8, 40, 70]],
                // Fixed(10) поднят до min_width=48; Fixed(400) срезан до
                // max_height=12 — обе границы заданы декларативно.
                FuiBox[name: "stubborn", width: FormaSize::Fixed(10.0), height: FormaSize::Fixed(400.0),
                       min_width: 48.0, max_height: 12.0, background: [70u8, 30, 30]],
                // Без ограничений вовсе — эталон «unset читается как None».
                FuiBox[name: "loose", width: FormaSize::Fixed(200.0), height: FormaSize::Fixed(60.0),
                       background: [30u8, 60, 40]],
            }
        })
        .expect("forma_ui_build");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let panel = window.find_widget("panel").expect("find(panel)");
    let stubborn = window.find_widget("stubborn").expect("find(stubborn)");
    let loose = window.find_widget("loose").expect("find(loose)");

    // 1) Эхо декларации: get_constraints возвращает ровно заданные числа,
    //    незадоминированные поля — None.
    let pc = panel.get_constraints().expect("forma_widget_get_constraints(panel)");
    assert_eq!(pc.min_width, Some(forma_metric(120.0)));
    assert_eq!(pc.max_width, Some(forma_metric(260.0)));
    assert_eq!(pc.min_height, None, "unset обязан быть None, не нулём");
    println!("[ok] panel constraints echo = {pc:?}");

    // 2) Факт layout: настройка Percent(60) → 264px, кламп max_width → 260px.
    let pd = panel.get_dimensions().expect("forma_widget_get_dimensions(panel)");
    assert!(matches!(pd.width, FormaSize::Percent(p) if (p - 60.0).abs() < 0.01),
        "настройка ширины не вернулась: {:?}", pd.width);
    let pb = panel.get_bounds().expect("forma_widget_get_bounds(panel)");
    println!("[ok] panel: настройка Percent(60) → bounds {:.1}x{:.1}", pb.width, pb.height);
    assert!((pb.width - 260.0).abs() < 1.5, "max_width не клампит: {pb:?}");
    assert!((pb.height - 24.0).abs() < 1.5);

    // 3) min_width поднимает Fixed(10), max_height режет Fixed(400).
    let sb = stubborn.get_bounds().expect("bounds(stubborn)");
    println!("[ok] stubborn: Fixed(10)xFixed(400) → bounds {:.1}x{:.1}", sb.width, sb.height);
    assert!(sb.width >= 47.0, "min_width не поднят: {sb:?}");
    assert!(sb.height <= 12.5, "max_height не срезан: {sb:?}");

    // 4) Императивный set/clear на «loose»: None → Some → снова «не мешает».
    // Ограничения хранятся как FormaMetric {value,set} (forma_types.h:32-38,
    // 249-261): unset — это Поле None, а не отказ вызова. forma_widget.h:216-222
    // обещает false только для NULL widget/NULL output, поэтому чистый виджет
    // даёт Some(пустой набор).
    let fresh = loose.get_constraints().expect("forma_widget_get_constraints на чистом виджете");
    assert_eq!(fresh, FormaConstraints { min_width: None, max_width: None,
                                         min_height: None, max_height: None },
        "у чистого виджета ограничения обязаны быть unset-полями");
    let c = FormaConstraints::new().min_width(220.0).max_height(40.0);
    assert!(loose.set_constraints(&c).is_ok(), "forma_widget_set_constraints");
    let echo = loose.get_constraints().expect("эхо после set");
    assert_eq!(echo, FormaConstraints { min_width: Some(forma_metric(220.0)), max_width: None,
                                        min_height: None, max_height: Some(forma_metric(40.0)) });
    window.invalidate();
    window.render();
    let lb = loose.get_bounds().expect("bounds(loose)");
    println!("[ok] loose: Fixed(200) с min_width(220) → bounds {:.1}x{:.1}", lb.width, lb.height);
    assert!(lb.width >= 219.0, "min_width проигнорирован layout: {lb:?}");
    assert!(lb.height <= 40.5, "max_height проигнорирован layout: {lb:?}");

    assert!(loose.clear_constraints().is_ok(), "forma_widget_clear_constraints");
    let after = loose.get_constraints();
    assert!(after.as_ref().map_or(true, |x| x == &FormaConstraints::new()),
        "constraints пережили clear: {after:?}");
    println!("[ok] clear_constraints → get = {after:?}");

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex17_constraints");
}
