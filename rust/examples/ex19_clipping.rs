//! Пример 19: геометрический клип контейнера.
//!
//! Ключевой контракт ядра (forma_widget.h:165): `forma_widget_get_bounds`
//! возвращает ПОЛНЫЙ прямоугольник виджета ДО обрезки родителем, а клип —
//! чисто рантайм-эффект растеризации. Значит «детект» клипа без пикселей —
//! это сравнение двух полных rect'ов: вылетающий ребёнок имеет bounds шире
//! родителя, и точка за краем родителя лежит в rect ребёнка. Флаг `clip`
//! читается обратно через `forma_box_get` (unset ≠ false). Переключение —
//! тем же `forma_box_set`, отдельного `forma_box_set_clip`-хука в ядре нет.
//!
//! Кадров — 3, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex19_clipping.c`.

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — clipping".into(), width: 480, height: 360, root_color: FormaColor::from_hex("#0b1020").unwrap(), ..Default::default() }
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
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 10.0] {
                FuiBox[name: "clipper", width: FormaSize::Fixed(160.0), height: FormaSize::Fixed(120.0),
                       clip: true, background: [20u8, 26, 50], padding: 4.0,
                       direction: FormaDirection::Vertical] {
                    FuiLabel[name: "inside", text: "visible", width: FormaSize::Fill],
                    // Полностью заведомо больше контейнера: 400x300 в 160x120.
                    FuiBox[name: "escapee", width: FormaSize::Fixed(400.0),
                           height: FormaSize::Fixed(300.0), background: [90u8, 40, 40]],
                },
            }
        })
        .expect("forma_ui_build");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let clipper = window.find_widget("clipper").expect("find(clipper)");
    let escapee = window.find_widget("escapee").expect("find(escapee)");

    // 1) Эхо флага: clip=true лёг, unset у child-бокса читается None.
    let cc = clipper.box_get().expect("forma_box_get(clipper)");
    assert_eq!(cc.clip, Some(forma_bool(true)), "декларативный clip не прочитался");
    let ec = escapee.box_get().expect("forma_box_get(escapee)");
    // Чтение форма-булевых флагов даёт эффективное состояние: forma_box.c:923
    // возвращает forma_bool(box->clip), поэтому unset-вход читается Some(false).
    assert_eq!(ec.clip, Some(forma_bool(false)), "эффективный clip не-заданного бокса обязан быть false");
    println!("[ok] clipper.clip = {:?}, escapee.clip = {:?} (эффективное unset=false)", cc.clip, ec.clip);

    // 2) Полные rect'ы до клипа: ребёнок шире и выше родителя (get_bounds
    //    намеренно НЕ обрезает — forma_widget.h:165).
    let cb = clipper.get_bounds().expect("bounds(clipper)");
    let eb = escapee.get_bounds().expect("bounds(escapee)");
    println!("[ok] clipper rect = {}x{} @ {},{}", cb.width, cb.height, cb.x, cb.y);
    println!("[ok] escapee rect = {}x{} @ {},{} (full, pre-clip)", eb.width, eb.height, eb.x, eb.y);
    assert!((cb.width - 160.0).abs() < 1.5, "контейнер не 160px: {cb:?}");
    assert!((eb.width - 400.0).abs() < 1.5, "bounds уже обрезаны ядром — контракт нарушен: {eb:?}");
    assert!(eb.width > cb.width && eb.height > cb.height, "переполнения нет");

    // 3) Клипируемая зона числимо: точка внутри rect ребёнка, но снаружи
    //    rect контейнера — это ровно те пиксели, которые режет clip.
    let px = cb.x + cb.width + 40.0; // за правым краем контейнера
    let py = cb.y + 20.0;
    assert!(eb.contains(px, py), "точка вне полного rect ребёнка — тест невалиден");
    assert!(!cb.contains(px, py), "точка внутри контейнера — переполнение не клипнуто");
    let lost_w = eb.width - cb.width;
    let lost_h = eb.height - cb.height;
    println!("[ok] area hidden by clip = {lost_w:.0}x{lost_h:.0} px overhang");
    assert!(lost_w > 200.0 && lost_h > 150.0);

    // 4) Переключение клипа императивно: box_set → box_get эхо false → true.
    assert!(clipper.box_set(&FormaBoxConfig { clip: Some(forma_bool(false)), ..Default::default() }).is_ok(),
        "forma_box_set(clip=false) отказал");
    assert_eq!(clipper.box_get().unwrap().clip, Some(forma_bool(false)), "unset ≠ false: false обязан читаться");
    assert!(clipper.box_set(&FormaBoxConfig { clip: Some(forma_bool(true)), ..Default::default() }).is_ok(),
        "возврат clip=true отказал");
    assert_eq!(clipper.box_get().unwrap().clip, Some(forma_bool(true)));
    println!("[ok] clip toggle true→false→true через box_set/box_get");

    // Полные rect'ы не изменились от выключения клипа — геометрический клип
    // влияет только на растеризацию, layout живёт в собственных координатах.
    window.invalidate();
    window.render();
    let eb2 = escapee.get_bounds().unwrap();
    assert!((eb2.width - eb.width).abs() < 0.01, "bounds зависит от флага клипа");
    println!("[ok] escapee width stable = {:.1}", eb2.width);

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex19_clipping");
}
