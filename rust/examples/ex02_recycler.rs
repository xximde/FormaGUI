//! Пример 02: список экипажа с переиспользованием строк (Recycler).
//!
//! Декларативно описывается каркас (заголовок + `FuiRecycler`), а строки
//! наполняются императивно через `FormaTemplate`: `create` собирает контейнер
//! строки, `fill` достраивает в нём виджеты, `bind` переписывает содержимое под
//! индекс. После `scroll_to` те же физические экземпляры привязываются к другим
//! записям — переиспользование доказывается разрывом счётчиков create/bind
//! (`max_instances` при этом ограничивает pool, а не число видимых строк).
//!
//! Кадров — несколько, бесконечного цикла нет; `forma_window_show` не
//! вызывается. C-двойник: `tests/rust_twins/twin_ex02_recycler.c`.

use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;

use forma::prelude::*;

const CREW: [&str; 40] = [
    "Cmdr. Vega", "Nav. Ilyushin", "Eng. Okonkwo", "Med. Sato", "Comms. Duarte",
    "Pilot. Novak", "Sci. Almeida", "Tech. Brenner", "Gunn. Mbeki", "Ops. Larsen",
    "Dr. Petrova", "Astro. Kaur", "Mech. Osei", "Sensor. Ruiz", "Dock. Ivanov",
    "Reactor. Haddad", "Life-supp. Lund", "Comms. Tanaka", "EVA. Moreau", "Med. Ali",
    "Nav. Chen", "Pilot. Silva", "Sci. Kowalski", "Tech. Nguyen", "Gunn. Diallo",
    "Ops. Ferreira", "Dr. Shah", "Astro. Bianchi", "Mech. Weber", "Sensor. Park",
    "Dock. Volkov", "Reactor. Mensah", "Life-supp. Berg", "Comms. Serrano", "EVA. Popov",
    "Med. Nkemdi", "Nav. Rossi", "Pilot. Haugen", "Sci. Yusuf", "Tech. Marchetti",
];

fn main() {
    let mut window = FormaWindowConfig {
        title: "Andromeda — crew manifest".into(),
        width: 480,
        height: 420,
        root_color: FormaColor::from_hex("#070b18").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    // Шрифт — до сборки дерева: без default font окна ядро отклоняет font_size.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Ok(f) = &font {
        assert!(window.set_font(f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден — font_size не задаётся");
    }

    // Единственный декларативный узел-список: размеры, переиспользование и
    // клип задаются прямо в дереве.
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0, spacing: 8.0,
                   background: [7u8, 11, 24], clip: true] {
                FuiLabel[name: "title", text: "CREW MANIFEST", font_size: 18.0,
                         text_color: [120u8, 190, 255]],
                FuiRecycler[name: "crew", width: FormaSize::Fill, height: FormaSize::Fill,
                            direction: FormaDirection::Vertical,
                            spacing: 3.0, default_item_height: 28.0, max_instances: 6,
                            scrollable: true, clip: true, overscan: 60.0],
            }
        })
        .expect("forma_ui_build");

    let list = window.find_widget("crew").expect("forma_window_find_widget(crew)");

    // Счётчики и карта «корень строки -> её виджеты». Payload живёт в Rc,
    // потому что колбэки слоя регистрируются как 'static.
    let created = Rc::new(RefCell::new(0usize));
    let bound = Rc::new(RefCell::new(0usize));
    let rows: Rc<RefCell<HashMap<u64, Vec<Widget>>>> = Rc::new(RefCell::new(HashMap::new()));

    let (c, b, r) = (Rc::clone(&created), Rc::clone(&bound), Rc::clone(&rows));
    let rf = Rc::clone(&rows);
    let tpl = FormaTemplate::new(
        1,
        move |ctx| {
            *c.borrow_mut() += 1;
            ctx.box_create(&FormaBoxConfig {
                direction: Some(FormaDirection::Horizontal),
                padding: Some(FormaPadding::xy(8.0, 4.0)),
                spacing: Some(forma_spacing(10.0)),
                rounding: Some(forma_rounding(4.0)),
                ..Default::default()
            }).ok()
        },
        move |item, index| {
            *b.borrow_mut() += 1;
            let Some(row) = r.borrow().get(&item.get_id()).cloned() else { return };
            let (Some(num), Some(name)) = (row.first(), row.get(1)) else { return };
            let name_text = CREW[(index as usize) % CREW.len()];
            let _ = num.label_set(&FormaLabelConfig {
                text: Some(FormaText::from(format!("{:03}", index + 1))),
                ..Default::default()
            });
            let _ = name.label_set(&FormaLabelConfig {
                text: Some(FormaText::from(name_text)),
                ..Default::default()
            });
            let _ = name.set_tooltip(Some(name_text));
            let stripe = if index % 2 == 0 { [16u8, 24, 48] } else { [22u8, 32, 62] };
            let _ = item.set_background(FormaColor::from(stripe));
        },
    )
    .fill(move |ctx, root, _tid| {
        let mut made = Vec::new();
        if let Ok(num) = ctx.label_create(&FormaLabelConfig {
            width: Some(FormaSize::Fixed(46.0)),
            text_color: Some(FormaColor::from_hex("#5f7fbf").unwrap()),
            ..Default::default()
        }) {
            made.push(num);
        }
        if let Ok(name) = ctx.label_create(&FormaLabelConfig {
            width: Some(FormaSize::Fill),
            ..Default::default()
        }) {
            made.push(name);
        }
        for w in &made {
            assert!(root.add(w).is_ok(), "forma_widget_add внутри fill отказал");
        }
        rf.borrow_mut().insert(root.get_id(), made);
    });

    // Отсчёт слоя — до регистрации payload шаблона: payload шаблона, коробки
    // колбэков и экземпляры обязаны исчезнуть вместе со списком. В модели
    // модели V3 это записи поведения: сами экземпляры-виджеты записей не имеют.
    let base = forma::handle_count();
    assert!(list.add_template(tpl).is_ok(), "forma_recycler_add_template отказал");

    assert!(list.recycler_set_count(CREW.len() as u64).is_ok(), "forma_recycler_set_count отказал");
    assert_eq!(list.recycler_get_count(), CREW.len() as u64);

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let n_created = *created.borrow();
    let n_bound = *bound.borrow();
    println!("[ok] viewport: instances created = {n_created}, binds = {n_bound}");
    assert!(n_created > 0 && n_bound > 0, "строки не построены");
    assert_eq!(n_created, n_bound, "до прокрутки каждый экземпляр привязан ровно раз");

    // Прокрутка к середине списка: видимые записи меняются, а экземпляры
    // остаются — переиспользование видно по разрыву create/bind.
    assert!(list.recycler_scroll_to(20).is_ok(), "forma_recycler_scroll_to отказал");
    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    let reused_created = *created.borrow();
    let reused_bound = *bound.borrow();
    println!("[ok] after scroll_to(20): created = {reused_created}, binds = {reused_bound}");
    assert!(reused_bound > reused_created, "bind не вызван повторно — переиспользования нет");
    assert!(reused_bound - reused_created >= 10, "переиспользовано слишком мало строк");
    assert!(reused_created <= 2 * n_created, "экземпляры плодятся вместо переиспользования");

    // Вставка в начало: модель выросла на 5 записей, индекс сдвигается notify.
    // Замечание по контракту: `forma_recycler_notify_inserted` сам увеличивает
    // число логических записей, поэтому `set_count` перед ним не вызывается —
    // иначе count растёт дважды.
    assert!(list.recycler_notify_inserted(0, 5).is_ok(), "forma_recycler_notify_inserted отказал");
    window.render();
    assert_eq!(list.recycler_get_count(), 45);

    // Отмена вставки + точечное уведомление об изменении записи.
    assert!(list.recycler_notify_removed(0, 5).is_ok(), "forma_recycler_notify_removed отказал");
    window.render();
    assert_eq!(list.recycler_get_count(), 40);
    assert!(list.recycler_notify_changed(20, 1).is_ok(), "forma_recycler_notify_changed отказал");
    assert!(list.recycler_refresh().is_ok(), "forma_recycler_refresh отказал");
    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // Обратное чтение геометрии: `forma_widget_get_dimensions` возвращает
    // настройки размера (FormaSize), фактический размер — `get_bounds`.
    let dims = list.get_dimensions().expect("forma_widget_get_dimensions");
    let b = list.get_bounds().expect("forma_widget_get_bounds");
    println!("[ok] recycler size = {:?}x{:?}, bounds = {}x{}", dims.width, dims.height, b.width, b.height);
    assert!(b.height > 100.0 && b.width > 100.0);

    // Уничтожение списка освобождает payload шаблона и экземпляры.
    assert!(list.recycler_destroy().is_ok(), "forma_recycler_destroy отказал");
    window.render();
    drop(rows);
    println!("[ok] handles after destroy = {} (base {base})", forma::handle_count());
    // Записей слоя было ровно столько, сколько поведения: destroy списком снимает
    // их все, поэтому счётчик возвращается к базе без вычитаний.
    assert_eq!(forma::handle_count(), base, "payload шаблона или экземпляры остались в слое");

    window.request_close();
    drop(window);
    println!("PASS ex02_recycler");
}
