//! Пример 23: несколько окон — владелец + спутники (floatwin).
//!
//! `forma_floatwin_create` (пустой спутник, root ставится императивно через
//! `forma_window_set_root`) и `forma_ui_floatwin` (спутник с декларативным
//! деревом) возвращают owned-обёртки `FormaWindow`; предикат `is_floatwin`
//! читается обратно, геометрия — `forma_floatwin_set_position/_size/_anchor`
//! (anchor — только проверенный дескриптор виджета владельца).
//!
//! Контракт уничтожения: спутник обязан умереть раньше/вместе с владельцем —
//! здесь это `drop` обёртки первого и автоматический релиз второго на
//! `drop(owner)` с возвратом реестра к базе. Плавающие окна обязаны иметь
//! явный положительный размер в config (иначе отказ ядра).
//!
//! Кадров — 3, окна не показываются. C-двойник:
//! `tests/rust_twins/twin_ex23_multi_window.c`.

use forma::prelude::*;

fn main() {
    let mut owner = FormaWindowConfig { title: "Andromeda — owner".into(), width: 480, height: 360, root_color: FormaColor::from_hex("#0b1020").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let base = forma::handle_count();
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Ok(f) = FormaFont::load(&owner, &format!("{fonts}/sharetech.otf"), 16.0) {
        assert!(owner.set_font(&f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт не найден");
    }

    owner
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0] {
                FuiLabel[name: "dock", text: "dock", width: FormaSize::Fill],
            }
        })
        .expect("forma_ui_build");

    // Спутник №1: пустой, явный положительный размер (контракт floatwin).
    let sat1 = owner
        .floatwin_create(&FormaFloatWinConfig { focusable: forma_bool(false), window: FormaWindowConfig { title: "sat A".into(), width: 260, height: 180, ..Default::default() }, ..Default::default() })
        .expect("forma_floatwin_create(A)");
    assert!(sat1.is_floatwin(), "спутник не распознан forma_floatwin_get_owner");
    // Спутник без содержимого живёт без root — ставим императивно.
    let body = sat1
        .box_create(&FormaBoxConfig {
            name: Some(FormaText::from("sat_a_box")),
            direction: Some(FormaDirection::Vertical),
            ..Default::default()
        })
        .expect("box_create в спутнике");
    assert!(sat1.set_root(&body).is_ok(), "forma_window_set_root в спутнике отказал");

    // Спутник №2: декларативное дерево.
    let mut sat2 = owner
        .ui_floatwin(
            FormaFloatWinConfig { focusable: forma_bool(true), window: FormaWindowConfig { title: "sat B".into(), width: 240, height: 160, ..Default::default() }, ..Default::default() },
            Tree::new(
                FuiBox::new()
                    .name("sat_b_box")
                    .direction(FormaDirection::Vertical)
                    .add(FuiLabel::new().name("sat_b_text").text("satellite payload")),
            ),
        )
        .expect("forma_ui_floatwin(B)");

    assert!(sat2.is_floatwin(), "спутник B не распознан");
    assert!(!owner.is_floatwin(), "владелец посчитал себя спутником");

    // Геометрия спутника: позиция/размер/привязка к виджету владельца.
    let dock = owner.find_widget("dock").expect("find(dock)");
    assert!(sat2.floatwin_set_position(FormaPos::Px(24.0), FormaPos::Px(24.0)).is_ok(),
        "forma_floatwin_set_position отказал");
    assert!(sat2.floatwin_set_size(280, 200).is_ok(), "forma_floatwin_set_size отказал");
    assert!(sat2.floatwin_set_anchor(&dock, FormaPos::End(0.0), FormaPos::Px(8.0)).is_ok(),
        "forma_floatwin_set_anchor отказал");
    // Собственный root спутника читается из его же окна.
    let sat_root = sat2.get_root().expect("root спутника");
    println!("[ok] sat B root = widget {}", sat_root.get_id());

    for _ in 0..3 {
        owner.invalidate();
        owner.render();
        let _ = owner.wait_event(1);
    }

    // Закрытие одного спутника: второй остаётся живым и findable.
    drop(sat1);
    owner.render();
    assert!(sat2.find_widget("sat_b_box").is_some(), "виджеты спутника B умерли раньше него");
    println!("[ok] спутник A снят drop'ом обёртки; спутник B жив");

    // Отказ: спутник спутника ядро не создаёт (плоская иерархия floatwin).
    let nested = sat2.floatwin_create(&FormaFloatWinConfig { window: FormaWindowConfig { title: "no".into(), width: 100, height: 100, ..Default::default() }, ..Default::default() }).map(|_| ());
    println!("[ok] floatwin у спутника = {nested:?} (ожидание Err)");
    assert!(nested.is_err(), "ядро позволило вложенный спутник");

    drop(owner);
    // Спутники крепятся к владельцу: после его смерти записей не остаётся.
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex23_multi_window");
}
