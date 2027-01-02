//! Пример 16: таблица с несколькими шаблонами строк и разной высотой.
//!
//! К recycler регистрируются ДВА шаблона (`forma_recycler_add_template`,
//! template_id 1 и 2), высота строк задаётся переопределением
//! `forma_recycler_item_set_height` с обратным эхом
//! `forma_recycler_item_get_height`, затем модель мутируется
//! (`set_count`/`notify_changed`/`refresh`) и переиспользование читается по
//! разрыву счётчиков create/bind.
//!
//! Ключевая находка: ядро выбирает шаблон через `template_fn`, но safe-слой
//! НЕ отдаёт этот крючок (в `FormaTemplate`/`add_template` его нет), поэтому
//! все записи обслуживает ПЕРВЫЙ зарегистрированный шаблон — контракт
//! forma_recycler.h («template_fn == NULL → первый шаблон»). Второй шаблон
//! собирается реестром, но не инстанцируется. C-двойник делает то же самое
//! через настоящий `template_fn` — там оба шаблона живые, это и есть
//! доказательство гэпа.
//!
//! Кадров — 4, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex16_table_multi.c`.

use std::cell::RefCell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — multi-template table".into(), width: 520, height: 420, root_color: FormaColor::from_hex("#070b18").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Ok(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0) {
        assert!(window.set_font(&f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт не найден — font_size в дереве не задаётся");
    }

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0, spacing: 8.0,
                   clip: true] {
                FuiLabel[name: "title", text: "CARGO MANIFEST", font_size: 18.0,
                         text_color: [120u8, 190, 255]],
                FuiRecycler[name: "grid", width: FormaSize::Fill, height: FormaSize::Fill,
                            direction: FormaDirection::Vertical, spacing: 2.0,
                            default_item_height: 26.0, max_instances: 10,
                            scrollable: true, clip: true, overscan: 40.0],
            }
        })
        .expect("forma_ui_build");

    let grid = window.find_widget("grid").expect("find(grid)");

    // База — до регистрации payload шаблонов.
    let base = forma::handle_count();

    let t1_created = Rc::new(RefCell::new(0usize));
    let t1_bound = Rc::new(RefCell::new(0usize));
    let t2_created = Rc::new(RefCell::new(0usize));
    // Эхо высот: (индекс, запрошенная, прочитанная) — считаем из bind.
    let height_log: Rc<RefCell<Vec<(u64, f32, f32)>>> = Rc::new(RefCell::new(Vec::new()));

    // Шаблон 1: узкая строка-заголовок, высота 40 на чётных, 20 на нечётных.
    let (c1, b1, hl) = (Rc::clone(&t1_created), Rc::clone(&t1_bound), Rc::clone(&height_log));
    let tpl1 = FormaTemplate::new(
        1,
        move |ctx| {
            *c1.borrow_mut() += 1;
            ctx.box_create(&FormaBoxConfig {
                direction: Some(FormaDirection::Horizontal),
                padding: Some(FormaPadding::xy(8.0, 3.0)),
                ..Default::default()
            }).ok()
        },
        move |item, index| {
            *b1.borrow_mut() += 1;
            let want = if index % 2 == 0 { 40.0 } else { 20.0 };
            assert!(item.recycler_item_set_height(want).is_ok(), "forma_recycler_item_set_height");
            let got = item.get_item_height().unwrap_or(-1.0);
            hl.borrow_mut().push((index, want, got));
            let _ = item.set_background(FormaColor::from(if index % 2 == 0 {
                [24u8, 34, 66]
            } else {
                [14u8, 20, 40]
            }));
        },
    );

    // Шаблон 2: второй registered — ядро обязано держать его в своей переписи, но
    // без template_fn ни один вызов create не придёт (контракт forma_recycler.h).
    let c2 = Rc::clone(&t2_created);
    let tpl2 = FormaTemplate::new(
        2,
        move |ctx| {
            *c2.borrow_mut() += 1;
            ctx.box_create(&FormaBoxConfig {
                direction: Some(FormaDirection::Horizontal),
                ..Default::default()
            }).ok()
        },
        move |_item, _index| {},
    );

    assert!(grid.add_template(tpl1).is_ok(), "forma_recycler_add_template(1) отказал");
    assert!(grid.add_template(tpl2).is_ok(), "forma_recycler_add_template(2) отказал");

    assert!(grid.recycler_set_count(30).is_ok(), "forma_recycler_set_count(30) отказал");
    assert_eq!(grid.recycler_get_count(), 30);

    for _ in 0..4 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let n1c = *t1_created.borrow();
    let n1b = *t1_bound.borrow();
    let n2c = *t2_created.borrow();
    println!("[ok] templates: #1 create={n1c} bind={n1b}, #2 create={n2c}");
    assert!(n1c > 0 && n1b > 0, "шаблон №1 не инстанцирован");
    // Единственный легальный путь выбора шаблона — template_fn; его в safe-слое
    // нет → ядро использует первый шаблон для ВСЕХ записей.
    assert_eq!(n2c, 0, "шаблон №2 инстанцирован без template_fn — контракт сломан");

    // Разная высота: каждая строка вернула то, что ей задали (echo ядра), и
    // чередование 40/20 действительно отличимо от default_item_height=26.
    let (even, odd, logged) = {
        let log = height_log.borrow();
        assert!(!log.is_empty(), "эхо высот пустое");
        for (index, want, got) in log.iter() {
            assert!((want - got).abs() < 0.51, "строка {index}: задано {want}, эхо {got}");
        }
        let even = log.iter().filter(|(i, _, _)| i % 2 == 0).count();
        (even, log.len() - even, log.len())
    };
    println!("[ok] heights: {} строк по 40px, {} строк по 20px (default был 26px)", even, odd);
    assert!(even > 0 && odd > 0, "чередование высот не покрыто");

    // Переиспользование при мутировании модели: уменьшили count — binds
    // пересчитались; вернули — те же экземпляры привязались заново.
    let b_before = *t1_bound.borrow();
    let c_before = *t1_created.borrow();
    assert!(grid.recycler_set_count(6).is_ok(), "set_count(6) отказал");
    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    assert!(grid.recycler_set_count(30).is_ok(), "set_count(30) отказал");
    assert!(grid.recycler_notify_changed(0, 30).is_ok(), "notify_changed отказал");
    assert!(grid.recycler_refresh().is_ok(), "refresh отказал");
    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    let b_after = *t1_bound.borrow();
    let c_after = *t1_created.borrow();
    println!("[ok] rebind: binds {b_before}→{b_after}, instances {c_before}→{c_after}");
    assert!(b_after > b_before, "rebind не произошёл");
    // Каждый bind обязан долиться в height_log: молча проглоченный паникой
    // callback оставил бы счётчик bind'ов растущим, а лог — пустым.
    assert_eq!(height_log.borrow().len(), b_after,
        "потери в логе bind: записей {}, bind вызван {}", height_log.borrow().len(), b_after);
    assert!(logged > 0);
    // pool ограничен max_instances=10 — переиспользование обязано удерживать
    // число созданных экземпляров ниже числа перепривязок.
    assert!(c_after - c_before <= b_after - b_before, "создано больше, чем переиспользовано");

    // Геометрия после прокрутки: строка, привязанная к индексу 20+, видима.
    assert!(grid.recycler_scroll_to(24).is_ok(), "scroll_to(24) отказал");
    window.render();
    let gb = grid.get_bounds().expect("bounds(grid)");
    assert!(gb.height > 100.0, "viewport списка схлопнулся: {gb:?}");
    println!("[ok] viewport = {}x{} @ {},{}", gb.width, gb.height, gb.x, gb.y);

    // Уничтожение освобождает оба payload-шаблона и экземпляры (отсрочка до
    // render уже выполнена выше; сам destroy — перед drop окна).
    assert!(grid.recycler_destroy().is_ok(), "recycler_destroy отказал");
    window.render();
    println!("[ok] handles after destroy = {} (base {base})", forma::handle_count());
    // Счётчик слоя = число записей поведения, а не число виджетов: destroy грида
    // снимает payload'ы шаблонов целиком, поэтому база восстанавливается точно.
    assert_eq!(forma::handle_count(), base, "payload шаблонов остались в слое");

    window.request_close();
    drop(window);
    println!("PASS ex16_table_multi");
}
