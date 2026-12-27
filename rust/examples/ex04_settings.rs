//! Пример 04: панель настроек — двусторонняя связь чекбокса/свитча/слайдера/спиннера.
//!
//! Оба направления связи проверяются без подмены ввода:
//!  • модель -> интерфейс: программный `forma_*_set` читается обратно тем же
//!    `forma_*_get`, частичный `set` не затирает соседние поля, именованные слоты
//!    `on_change` при этом молчат (счётчики 0) — ядро не превращает set в событие;
//!  • интерфейс -> модель: `forma_window_on` получает настоящую поставку ядра
//!    (WINDOW_CLOSE_REQUESTED после `forma_window_request_close`) и видит внутри
//!    dispatch уже зафиксированное состояние виджетов; `prevent_default` удерживает
//!    окно от закрытия, повторный запрос доставляется заново.
//!
//! Публичный API не даёт способа подать синтетический ввод (гэп — см.
//! audit/EXAMPLES-E.md), поэтому направление «клик -> on_change» здесь не имитируется:
//! оно проверяется только регистрацией/снятием подписки виджета.
//!
//! Гэп SDK: `FormaSpinnerConfig`/`FuiSpinner` не раскрывают `values` (в C это
//! `FormaSpinnerValues`) и не выставляют флаг `selected.set`, поэтому выбор пункта
//! из Rust не закрепляется — это зафиксировано assert'ом ниже и показано
//! правильным вызовом в C-двойнике `tests/rust_twins/twin_ex04_settings.c`.

use forma::prelude::*;
use std::cell::RefCell;
use std::rc::Rc;

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();

    let mut window = FormaWindowConfig::new()
        .title("Settings")
        .width(480)
        .height(360)
        .root_color(FormaColor::from_hex("#101418").unwrap())
        .create()
        .expect("forma_window_create");

    // Шрифт до сборки дерева: ядро отвергает font_size без default font окна.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Some(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 15.0) {
        assert!(window.set_font(&f), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден");
    }

    let chk_events = Rc::new(RefCell::new(0usize));
    let sld_events = Rc::new(RefCell::new(0usize));
    let c1 = Rc::clone(&chk_events);
    let c2 = Rc::clone(&sld_events);

    window
        .set_ui(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiCheckbox[name: "chk_autostart", checked: false,
                            checked_background: [40u8, 120, 255],
                            on_change: { move |_w, _v| { *c1.borrow_mut() += 1; } }],
                FuiSwitch[name: "sw_dark", checked: true],
                FuiSlider[name: "sl_volume", min: 0.0, max: 100.0, value: 40.0, step: 5.0,
                          width: FormaSize::Fill,
                          on_change: { move |_w, _v| { *c2.borrow_mut() += 1; } }],
                // Гэп: points (values) из Rust недоступны — index здесь бессмыслен.
                FuiSpinner[name: "sp_layout", placeholder: "Layout", item_height: 22.0],
            }
        })
        .expect("forma_ui_build");

    // Императивная ветка тех же видов: тот же конфиг, другой способ создания.
    let root = window.root().expect("forma_window_get_root");
    let im_chk = window
        .checkbox_create(&FormaCheckboxConfig {
            name: Some(FormaText::from("chk_im")),
            checked: Some(true),
            ..Default::default()
        })
        .expect("forma_checkbox_create");
    assert!(root.add(&im_chk), "forma_widget_add");
    let im_sld = window
        .slider_create(&FormaSliderConfig {
            name: Some(FormaText::from("sl_im")),
            min: Some(0.0),
            max: Some(10.0),
            value: Some(2.0),
            step: Some(1.0),
            ..Default::default()
        })
        .expect("forma_slider_create");
    assert!(root.add(&im_sld), "forma_widget_add");

    for _ in 0..2 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let chk = window.widget("chk_autostart").expect("find(chk_autostart)");
    let sw = window.widget("sw_dark").expect("find(sw_dark)");
    let sl = window.widget("sl_volume").expect("find(sl_volume)");
    let sp = window.widget("sp_layout").expect("find(sp_layout)");

    // 1. Эхо декларации: поля читются ровно как заданы.
    assert_eq!(chk.checkbox_get().expect("forma_checkbox_get").checked, Some(false));
    assert_eq!(sw.switch_get().expect("forma_switch_get").checked, Some(true));
    let decl = sl.slider_get().expect("forma_slider_get");
    assert_eq!((decl.min, decl.max, decl.value, decl.step),
               (Some(0.0), Some(100.0), Some(40.0), Some(5.0)));
    println!("[ok] декларация: checkbox=false switch=true slider=40 в [0..100] step=5");

    // 2. Чтение `*_get` — ЭФФЕКТИВНОЕ состояние, а не история записи. Метрики
    //    (FormaMetric{value,set}, forma_types.h:249-261) сохраняют unset как
    //    None, а цвета и forma_bool-флаги ядро проставляет set=true при чтении
    //    (ср. forma_box.c:922-923). Поэтому: max_width=None (не задавали),
    //    width=Some(Fill) (задал декларативный узел), hover/fill — тематические
    //    значения, а не None и не нули.
    assert_eq!(decl.max_width, None, "незаданная метрика обязана читаться None");
    assert_eq!(decl.width, Some(FormaSize::Fill), "декларативный Fill обязан читаться эхом");
    assert!(decl.hover_background.is_some() && decl.fill_color.is_some(),
        "цвета резолвятся из темы, а не остаются unset");
    let plain = im_sld.slider_get().expect("forma_slider_get (императивный слайдер)");
    assert_eq!(decl.fill_color, plain.fill_color,
        "тема одна на окно — эффективный fill совпадает: {:?} vs {:?}",
        decl.fill_color, plain.fill_color);
    println!("[ok] effective-чтение: max_width=None, width=Fill, fill={:?} == императивный {:?}",
             decl.fill_color.map(|c| (c.r as i32, c.g as i32, c.b as i32)),
             plain.fill_color.map(|c| (c.r as i32, c.g as i32, c.b as i32)));

    // 3. Частичный программный set: меняется только выставленное поле.
    assert!(sl.slider_set(&FormaSliderConfig { value: Some(75.0), ..Default::default() }),
            "forma_slider_set");
    let after = sl.slider_get().unwrap();
    assert_eq!((after.min, after.max, after.step), (Some(0.0), Some(100.0), Some(5.0)),
               "частичный set не должен трогать соседние поля");
    assert_eq!(after.value, Some(75.0));
    assert!(chk.checkbox_set(&FormaCheckboxConfig { checked: Some(true), ..Default::default() }));
    assert!(sw.switch_set(&FormaSwitchConfig { checked: Some(false), ..Default::default() }));
    // Значение проходит квантование по шагу: forma_slider_set → snap_values
    // (forma_slider.c:230, реализация :109-133) выбирает кратное шагу
    // ближайший узел, а при равных расстояниях — нижний (:127 строгое `<`).
    // Поэтому 7.5 при step=1.0 читается как 7.0, а 7.6 — как 8.0.
    assert!(im_sld.slider_set(&FormaSliderConfig { value: Some(7.5), ..Default::default() }));
    assert_eq!(im_sld.slider_get().unwrap().value, Some(7.0),
               "шаг квантует значение: ожидался нижний узел 7.0");
    assert!(im_sld.slider_set(&FormaSliderConfig { value: Some(7.6), ..Default::default() }));
    assert_eq!(im_sld.slider_get().unwrap().value, Some(8.0),
               "ближайший узел при 7.6/step=1.0 — 8.0");
    println!("[ok] квантование по шагу: 7.5 -> 7.0 (tie -> нижний), 7.6 -> 8.0");
    window.invalidate();
    window.render();
    let _ = window.wait_event(1);

    // 4. Программный set не порождает событий — счётчики on_change остаются нулевыми.
    assert_eq!(*chk_events.borrow(), 0, "checkbox_set не должен звать on_change");
    assert_eq!(*sld_events.borrow(), 0, "slider_set не должен звать on_change");
    assert_eq!(chk.checkbox_get().unwrap().checked, Some(true));
    assert_eq!(sw.switch_get().unwrap().checked, Some(false));
    println!("[ok] set без событий: on_change вызовов = 0/0, состояния прочитаны");

    // 5. Гэп спиннера: значения (values) из Rust не задаются, а selected.set не
    // выставляется, поэтому ядро держит NO_SELECTION независимо от index.
    let sp_cfg = sp.spinner_get().expect("forma_spinner_get");
    assert_eq!(sp_cfg.placeholder.as_ref().map(|t| t.as_cstr().to_str().unwrap()), Some("Layout"));
    sp.spinner_set(&FormaSpinnerConfig { index: Some(2), ..Default::default() });
    assert_eq!(sp.spinner_get().unwrap().index, Some(usize::MAX),
               "lakuna: selected.set не маршалируется — выбор не закрепляется");
    println!("[ok] спиннер: index после set = NO_SELECTION (гэп selected.set)");

    // 6. Подписка виджета: регистрация и возврат слота (поставку мыши без ввода
    // проверить нельзя, поэтому проверяется контракт владения id).
    let sub = chk.on(FormaEventType::MouseDown, {
        let seen = Rc::new(RefCell::new(0usize));
        move |_e| { *seen.borrow_mut() += 1; }
    });
    assert_ne!(sub, 0, "forma_widget_on вернула 0");
    assert!(chk.off(sub), "forma_widget_off");
    assert!(!chk.off(sub), "повторное снятие должно отказывать");
    println!("[ok] forma_widget_on -> id {sub}, off = true, повторный off = false");

    // 7. Настоящая поставка события ядра: close-requested читает живую модель.
    let deliveries = Rc::new(RefCell::new(0usize));
    let seen_checked = Rc::new(RefCell::new(None));
    let sat = {
        let d = Rc::clone(&deliveries);
        let sc = Rc::clone(&seen_checked);
        window.on(FormaEventType::WindowCloseRequested, move |mut e| {
            // Внутри dispatch состояние виджетов уже зафиксировано — это и есть
            // направление «интерфейс -> модель»: колбэк видит результат set'а.
            *sc.borrow_mut() = chk.checkbox_get().and_then(|c| c.checked);
            if e.kind() == Some(FormaEventType::WindowCloseRequested) {
                *d.borrow_mut() += 1;
            }
            e.prevent_default();
        })
    };
    assert_ne!(sat, 0, "forma_window_on");
    assert_eq!(window.subscription_count(), 1);

    window.request_close();
    window.render();
    assert_eq!(*deliveries.borrow(), 1, "WINDOW_CLOSE_REQUESTED не доставлен");
    assert_eq!(*seen_checked.borrow(), Some(true), "колбэк не увидел зафиксированную модель");
    assert!(window.is_open(), "prevent_default не удержал окно от закрытия");
    println!("[ok] close-requested: доставка = 1, модель в колбэке = checked true, окно живо");

    window.request_close();
    window.render();
    assert_eq!(*deliveries.borrow(), 2, "повторный запрос не доставлен");
    assert!(window.off(sat), "forma_window_off");
    assert!(!window.off(sat), "повторное снятие должно отказывать");
    println!("[ok] повторный запрос доставлен (2), подписка снята, subscription_count = {}",
             window.subscription_count());

    window.request_close();
    window.render();
    assert!(!window.is_open(), "без подписки закрытие не произошло");

    drop(window);
    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "реестр дескрипторов не вернулся к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex04_settings");
}
