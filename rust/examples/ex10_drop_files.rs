//! Пример 10: drop файлов/текста — чтение через событийный слой.
//!
//! Ядро принимает дропы как SDL DROP-события; наружу они выходят только через
//! подписки `forma_window_on` (тип window-level). Публичный API не имеет точки
//! синтетической инъекции событий (SDL в `forma_test_shared` статически
//! связан и его символов не экспортирует), поэтому пример доказывает путь
//! чтения: корректное разделение матрицы доставки (DROP_* — только окну,
//! KEY_DOWN — виджету), копирование временного payload внутри колбэка и
//! конечный цикл без входа. C-двойник повторяет ту же последовательность.
//!
//! Кадров — четыре, `forma_window_show` не вызывается.
//! C-двойник: `tests/rust_twins/twin_ex10_drop_files.c`.

use std::cell::RefCell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();
    let mut window = FormaWindowConfig {
        title: "Andromeda — cargo bay".into(),
        width: 460,
        height: 300,
        root_color: FormaColor::from_hex("#0c1224").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    // Шрифт — до сборки дерева: ядро отклоняет font_size без default font окна.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Ok(f) = &font {
        assert!(window.set_font(f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден — font_size не задаётся");
    }

    // Строки обязано копировать внутри диспетча: `as.drop.data` и
    // `as.text_input.text` принадлежат dispatcher и живы только время колбэка
    // (forma_event.h:113-117, 198, 211). Безопасный слой это и делает —
    // `drop_data()`/`text()` отдают owned String.
    let drops: Rc<RefCell<Vec<String>>> = Rc::new(RefCell::new(Vec::new()));
    let texts: Rc<RefCell<Vec<String>>> = Rc::new(RefCell::new(Vec::new()));
    let t = Rc::clone(&texts);

    // Декларативная часть: подписка узла уходит в `forma_widget_on` после
    // сборки (TEXT_INPUT виджету разрешён — EVT-30).
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiLabel[name: "dropzone", text: "drop files here", font_size: 18.0,
                         text_color: [120u8, 190, 255]],
                FuiInput[name: "target", placeholder: "focused field",
                         events: Events::new().on(FormaEventType::TextInput, move |e| {
                             if let Some(s) = e.text() { t.borrow_mut().push(s); }
                         })],
            }
        })
        .expect("forma_ui_build");


    // Императивная часть: подписки уровня окна на оба drop-типа.
    let before_subs = forma::handle_count();
    let d1 = Rc::clone(&drops);
    let sub_file = window.on(FormaEventType::DropFile, move |e| {
        if let Some(p) = e.drop_data() { d1.borrow_mut().push(p); }
    }).expect("on");
    assert!(sub_file != 0, "forma_window_on(DROP_FILE) отказал");
    let d2 = Rc::clone(&drops);
    let sub_text = window.on(FormaEventType::DropText, move |e| {
        if let Some(s) = e.drop_data() { d2.borrow_mut().push(s); }
    }).expect("on");
    assert!(sub_text != 0, "forma_window_on(DROP_TEXT) отказал");

    // Матрица доставки (forma_event.h:73-81) двусторонняя: window-level типы
    // отклоняет forma_widget_on, widget-level отклоняет forma_window_on.
    assert!(window.on(FormaEventType::MouseUp, |_| {}).is_err(),
        "forma_window_on пропустил widget-level тип");
    let zone = window.find_widget("dropzone").expect("forma_window_find_widget(dropzone)");
    assert!(zone.on(FormaEventType::DropFile, |_| {}).is_err(),
        "forma_widget_on пропустил window-level DROP_FILE");
    let sub_key = zone.on(FormaEventType::KeyDown, |_| {}).expect("on");
    assert!(sub_key != 0, "forma_widget_on(KEY_DOWN) отказал");

    println!("[ok] window subscriptions = {}", window.subscription_count());
    assert_eq!(window.subscription_count(), 2, "отклонённые подписки не должны остаться в списке окна");

    for _ in 0..4 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // Без пользовательского ввода ни одно событие не доставлено: подписки
    // зарегистрированы, но не самопальны.
    println!("[ok] drops received = {}, text events = {}", drops.borrow().len(), texts.borrow().len());
    assert!(drops.borrow().is_empty(), "DROP пришёл без ввода");
    assert!(texts.borrow().is_empty(), "TEXT_INPUT пришёл без ввода");

    assert!(zone.off(sub_key), "forma_widget_off отказал");
    assert!(window.off(sub_file), "forma_window_off(DROP_FILE) отказал");
    assert!(window.off(sub_text), "forma_window_off(DROP_TEXT) отказал");
    assert_eq!(window.subscription_count(), 0);
    // Widget — Copy-ручка: копирование дескриптора не плодит записей слоя, а
    // снятая подписка виджета (`off`) освобождает свой payload сразу, не дожидаясь
    // уничтожения виджета или окна.
    assert_eq!(forma::handle_count(), before_subs,
        "отписки не освободили записи слоя: {} != {}", forma::handle_count(), before_subs);

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "уничтожение окна не освободило дескрипторы");
    println!("PASS ex10_drop_files");
}
