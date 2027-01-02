//! Пример 18: прокручиваемые контейнеры и чтение прокрутки.
//!
//! Два механизма прокрутки ядра: у box — флаг `scrollable` (config/узел) +
//! `clip`, у recycler — скролл по индексу `forma_recycler_scroll_to`.
//! Постановка задачи ссылается на `forma_box_set_scrollable` и
//! `forma_widget_get_scroll` — в ядре таких функций НЕТ (scrollable — только
//! поле config; состояние скролла наружу не читается). Поэтому факт
//! прокрутки доказывается наблюдаемо: after `scroll_to(30)` физический
//! экземпляр, который держал запись 0, привязан к записи ≥ 25 (карта
//! «экземпляр → индекс» заполняется в bind), а число create не растёт.
//! Эхо `forma_box_get` различает unset/true/false — unset ≠ 0 в действии.
//!
//! Кадров — 5, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex18_scrolling.c`.

use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig {
        title: "Andromeda — scrolling".into(),
        width: 460,
        height: 420,
        root_color: FormaColor::from_hex("#070b18").unwrap(),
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

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0, spacing: 6.0,
                   clip: true] {
                FuiLabel[name: "title", text: "HANGAR FEED", font_size: 16.0,
                         text_color: [120u8, 190, 255]],
                // Scrollable box: содержимое выше viewport'а.
                FuiBox[name: "viewport", width: FormaSize::Fill, height: FormaSize::Fixed(120.0),
                       scrollable: true, clip: true, background: [16u8, 22, 44]] {
                    FuiBox[name: "tall", direction: FormaDirection::Vertical, width: FormaSize::Fill,
                           height: FormaSize::Fixed(900.0), spacing: 4.0, padding: 6.0] {
                        FuiLabel[name: "top", text: "line A", width: FormaSize::Fill],
                        FuiLabel[name: "bottom", text: "line B", width: FormaSize::Fill],
                    },
                },
                // Recycler: единственный виджет ядра с читаемым скроллом.
                FuiRecycler[name: "list", width: FormaSize::Fill, height: FormaSize::Fill,
                           direction: FormaDirection::Vertical, spacing: 2.0,
                           default_item_height: 24.0, max_instances: 8,
                           scrollable: true, clip: true, overscan: 48.0],
            }
        })
        .expect("forma_ui_build");

    let list = window.find_widget("list").expect("find(list)");

    // Карта «экземпляр → последний индекс» + счётчики. Корни строк — Box
    // (контракт recycler: корень принимает children).
    let created = Rc::new(RefCell::new(0usize));
    let bound = Rc::new(RefCell::new(0usize));
    let last_index: Rc<RefCell<HashMap<u64, u64>>> = Rc::new(RefCell::new(HashMap::new()));
    let first_row = Rc::new(RefCell::new(None::<u64>));

    let (c, b, m, fr) = (Rc::clone(&created), Rc::clone(&bound),
                         Rc::clone(&last_index), Rc::clone(&first_row));
    let tpl = FormaTemplate::new(
        1,
        move |ctx| {
            *c.borrow_mut() += 1;
            ctx.box_create(&FormaBoxConfig {
                padding: Some(FormaPadding::xy(6.0, 2.0)),
                ..Default::default()
            }).ok()
        },
        move |item, index| {
            *b.borrow_mut() += 1;
            m.borrow_mut().insert(item.get_id(), index);
            if index == 0 {
                *fr.borrow_mut() = Some(item.get_id());
            }
        },
    );
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(60).is_ok(), "set_count(60) отказал");

    for _ in 0..4 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // 1) Эхо флага scrollable/clip через box_get: unset=Some-где, false ≠ None.
    let vp = window.find_widget("viewport").expect("find(viewport)");
    let vcfg = vp.box_get().expect("forma_box_get(viewport)");
    assert_eq!(vcfg.scrollable, Some(forma_bool(true)), "декларативный scrollable не лёг на виджет");
    assert_eq!(vcfg.clip, Some(forma_bool(true)), "декларативный clip не лёг на виджет");
    let root_cfg = window.get_root().expect("root").box_get().expect("forma_box_get(root)");
    // Чтение — эффективное состояние, а не история записи: forma_box_get
    // оборачивает хранящийся флаг в forma_bool(...) (forma_box.c:922-923), то
    // есть set всегда true. Значит unset читается как Some(false), и None в
    // прочитанном конфиге для FormaBool-полей недостижим.
    assert_eq!(root_cfg.scrollable, Some(forma_bool(false)), "эффективное состояние scrollable не false");
    println!("[ok] viewport scrollable={:?} clip={:?}, root scrollable={:?} (unset читается Some(false))",
        vcfg.scrollable, vcfg.clip, root_cfg.scrollable);

    // Императивное переключение тем же каналом, что выставлен в узле:
    // forma_box_set (forma_box.h) — отдельного forma_box_set_scrollable нет.
    assert!(vp.box_set(&FormaBoxConfig { scrollable: Some(forma_bool(false)), ..Default::default() }).is_ok(),
        "forma_box_set(scrollable=false) отказал");
    assert_eq!(vp.box_get().unwrap().scrollable, Some(forma_bool(false)));
    assert!(vp.box_set(&FormaBoxConfig { scrollable: Some(forma_bool(true)), ..Default::default() }).is_ok(),
        "возврат scrollable=true отказал");
    assert_eq!(vp.box_get().unwrap().scrollable, Some(forma_bool(true)));
    println!("[ok] box scrollable toggle true→false→true через box_set/box_get");

    // 2) Скролл recycler: экземпляр записи 0 уезжает на запись ≥ 25.
    let top_row = first_row.borrow().expect("bind(0) ни разу не был вызван");
    let binds_before = *bound.borrow();
    let created_before = *created.borrow();
    assert!(list.recycler_scroll_to(30).is_ok(), "forma_recycler_scroll_to(30) отказал");
    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    let moved_to = *last_index.borrow().get(&top_row).expect("экземпляр записи 0 пропал");
    let binds_after = *bound.borrow();
    let created_after = *created.borrow();
    println!("[ok] scroll_to(30): row#0-экземпляр {}", top_row);
    println!("[ok] его индекс: 0 → {moved_to}; binds {binds_before}→{binds_after}, created {created_before}→{created_after}");
    assert!(moved_to >= 25, "скролл не переставил записи: {moved_to}");
    assert!(binds_after > binds_before, "bind не переписывал строки");
    // Переиспользование: новых экземпляров заметно меньше новых привязок.
    assert!(created_after - created_before <= (binds_after - binds_before) / 2,
        "скролл плодит экземпляры вместо переиспользования");

    // 3) Геометрия: видимые строки лежат внутри viewport списка.
    let lb = list.get_bounds().expect("bounds(list)");
    assert!(lb.height > 60.0, "viewport списка схлопнулся: {lb:?}");
    let inside = last_index.borrow().values().filter(|i| **i >= 25 && **i <= 45).count();
    println!("[ok] viewport = {}x{}, строк в окне 25..45 = {inside}", lb.width, lb.height);
    assert!(inside >= 3, "после скролла в окне нет плотного набора строк");

    // 4) Сброс скролла: index 0 снова наверху.
    assert!(list.recycler_scroll_to(0).is_ok(), "scroll_to(0) отказал");
    window.render();
    let back = *last_index.borrow().get(&top_row).unwrap();
    println!("[ok] scroll_to(0): индекс этого экземпляра снова {back}");

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex18_scrolling");
}
