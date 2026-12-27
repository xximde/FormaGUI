//! Пример 23: несколько окон — владелец + спутники (floatwin).
//!
//! `forma_floatwin_create` (пустой спутник, root ставится императивно через
//! `forma_window_set_root`) и `forma_ui_floatwin` (спутник с декларативным
//! деревом) живут в владельце; предикаты `is_floatwin`/список `floatwins()`
//! читаются обратно, геометрия — `forma_floatwin_set_position/_size/_anchor`
//! (anchor — только проверенный дескриптор виджета владельца).
//!
//! Контракт уничтожения: спутник обязан умереть раньше/вместе с владельцем —
//! здесь это закрытие одного через `close_floatwin` и автоматический релиз
//! второго на `drop(owner)` с возвратом реестра к базе. Плавающие окна
//! обязаны иметь явный положительный размер в config (иначе отказ ядра).
//!
//! Кадров — 3, окна не показываются. C-двойник:
//! `tests/rust_twins/twin_ex23_multi_window.c`.

use forma::prelude::*;

fn main() {
    let mut owner = FormaWindowConfig::new()
        .title("Andromeda — owner")
        .width(480)
        .height(360)
        .root_color(FormaColor::from_hex("#0b1020").unwrap())
        .create()
        .expect("forma_window_create");

    let base = forma::handle_count();
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Some(f) = FormaFont::load(&owner, &format!("{fonts}/sharetech.otf"), 16.0) {
        assert!(owner.set_font(&f), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт не найден");
    }

    owner
        .set_ui(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0] {
                FuiLabel[name: "dock", text: "dock", width: FormaSize::Fill],
            }
        })
        .expect("forma_ui_build");

    // Спутник №1: пустой, явный положительный размер (контракт floatwin).
    let fid1 = owner
        .floatwin_create(&FormaFloatWinConfig::new()
            .focusable(false)
            .window(FormaWindowConfig::new().title("sat A").width(260).height(180)))
        .expect("forma_floatwin_create(A)");
    // Спутник без содержимого живёт без root — ставим императивно.
    {
        let sat = owner.satellite(fid1).expect("satellite(fid1)");
        assert!(sat.is_floatwin(), "спутник не распознан forma_floatwin_get_owner");
        let body = sat
            .box_create(&FormaBoxConfig {
                name: Some(FormaText::from("sat_a_box")),
                direction: Some(FormaDirection::Vertical),
                ..Default::default()
            })
            .expect("box_create в спутнике");
        assert!(sat.set_root(&body), "forma_window_set_root в спутнике отказал");
    }

    // Спутник №2: декларативное дерево.
    let fid2 = owner
        .floatwin(
            FormaFloatWinConfig::new()
                .focusable(true)
                .window(FormaWindowConfig::new().title("sat B").width(240).height(160)),
            Tree::new(
                FuiBox::new()
                    .name("sat_b_box")
                    .direction(FormaDirection::Vertical)
                    .add(FuiLabel::new().name("sat_b_text").text("satellite payload")),
            ),
        )
        .expect("forma_ui_floatwin(B)");

    let list = owner.floatwins();
    println!("[ok] floatwins of owner = {list:?} (fid1={fid1}, fid2={fid2})");
    assert_eq!(list, vec![fid1, fid2], "forma_window_get_floatwins не эхо создавания");
    assert!(!owner.is_floatwin(), "владелец посчитал себя спутником");

    // Геометрия спутника: позиция/размер/привязка к виджету владельца.
    // dock берётся до satellite: Widget — owned-дескриптор, спутник — заим.
    let dock = owner.widget("dock").expect("find(dock)");
    {
        let mut sat = owner.satellite(fid2).expect("satellite(fid2)");
        assert!(sat.set_position(FormaPos::Px(24.0), FormaPos::Px(24.0)),
            "forma_floatwin_set_position отказал");
        assert!(sat.set_size(280, 200), "forma_floatwin_set_size отказал");
        assert!(sat.set_anchor(&dock, FormaPos::End(0.0), FormaPos::Px(8.0)),
            "forma_floatwin_set_anchor отказал");
        // Собственный root спутника читается из его же окна.
        let sat_root = sat.root().expect("root спутника");
        println!("[ok] sat B root = widget {}", sat_root.id());
    }

    for _ in 0..3 {
        owner.invalidate();
        owner.render();
        let _ = owner.wait_event(1);
    }

    // Закрытие одного спутника: второй остаётся живым и findable.
    assert!(owner.close_floatwin(fid1), "forma_floatwin_close(1) отказал");
    owner.render();
    assert!(owner.satellite(fid1).is_none(), "закрытый спутник остался в реестре владельца");
    assert_eq!(owner.floatwins(), vec![fid2]);
    {
        let mut sat2 = owner.satellite(fid2).expect("спутник B потерян");
        assert!(sat2.widget("sat_b_box").is_some(), "виджеты спутника B умерли раньше него");
    }
    println!("[ok] close_floatwin(A): осталось {:?}", owner.floatwins());

    // Отказ: спутник спутника ядро не создаёт (плоская иерархия floatwin).
    {
        let mut sat = owner.satellite(fid2).expect("satellite(fid2)");
        let nested = sat.floatwin_create(&FormaFloatWinConfig::new()
            .window(FormaWindowConfig::new().title("no").width(100).height(100)));
        println!("[ok] floatwin у спутника = {nested:?} (ожидание None)");
        assert!(nested.is_none(), "ядро позволило вложенный спутник");
    }

    drop(owner);
    // Спутники крепятся к владельцу: после его смерти записей не остаётся.
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex23_multi_window");
}
