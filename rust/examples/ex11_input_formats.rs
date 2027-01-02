//! Пример 11: форматы ввода — filter / max_length / on_change.
//!
//! Проверяем, что ядро реально хранит, а не что конфигурация «выглядит
//! правдоподобно»: round-trip каждого поля через `forma_input_get`, отказ
//! `forma_input_set` при тексте длиннее лимита, неизменность поля при
//! UNSET-конфиге и то, что программный set не генерирует on_change
//! (forma_input.c:316 — только мутация активного редактора).
//!
//! Кадров — три, `forma_window_show` не вызывается.
//! C-двойник: `tests/rust_twins/twin_ex11_input_formats.c`.

use std::cell::RefCell;
use std::rc::Rc;

use forma::prelude::*;

/// Текст из mirror-конфига ядра в owned &str-представление.
fn text_of(cfg: &FormaInputConfig) -> Option<&str> {
    cfg.text.as_ref().map(|t| t.as_cstr().to_str().unwrap())
}

fn main() {
    // База реестра — ДО построения дерева (правило 4 EXAMPLES-PLAN).
    let base = forma::handle_count();

    let mut window = FormaWindowConfig { title: "Andromeda — navigation inputs".into(), width: 440, height: 300, root_color: FormaColor::from_hex("#101828").unwrap(), ..Default::default() }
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

    // Счётчик декларативного on_change: доказывает, что ядро зовёт его только
    // при пользовательской мутации, а не при forma_input_set.
    let changes: Rc<RefCell<i32>> = Rc::new(RefCell::new(0));
    let c1 = Rc::clone(&changes);

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 18.0, spacing: 10.0] {
                FuiLabel[name: "title", text: "fuel quantity", font_size: 18.0],
                FuiInput[name: "qty", placeholder: "integer, <= 5 chars", max_length: 5,
                         filter: FormaInputFilter::Integer, caret: FormaInputCaret::Block,
                         rounding: 6.0, on_change: move |_w| { *c1.borrow_mut() += 1; }],
                FuiInput[name: "mac", placeholder: "hex only", filter: FormaInputFilter::Hexadecimal,
                         read_only: true, rounding: 6.0],
            }
        })
        .expect("forma_ui_build");

    // Императивный путь: тот же конфиг создаётся тем же окном без ui!.
    let port = window
        .input_create(&FormaInputConfig {
            name: Some(FormaText::from("port")),
            filter: Some(FormaInputFilter::Ascii),
            max_length: Some(forma_count(8)),
            ..Default::default()
        })
        .expect("forma_input_create");
    let root = window.get_root().expect("forma_window_get_root");
    assert!(root.add(&port).is_ok(), "forma_widget_add");

    let qty = window.find_widget("qty").expect("forma_window_find_widget(qty)");
    let mac = window.find_widget("mac").expect("forma_window_find_widget(mac)");

    // 1. Round-trip декларативных полей. get всегда возвращает поля set=true
    //    (снимок состояния), поэтому сравниваем значения, а не флаги UNSET.
    let q = qty.input_get().expect("forma_input_get(qty)");
    assert_eq!(q.max_length, Some(forma_count(5)), "max_length не вернулся");
    assert_eq!(q.filter, Some(FormaInputFilter::Integer), "filter не вернулся");
    assert_eq!(q.caret, Some(FormaInputCaret::Block), "caret не вернулся");
    assert_eq!(q.placeholder.as_ref().map(|t| t.as_cstr().to_str().unwrap()), Some("integer, <= 5 chars"));
    assert_eq!(mac.input_get().unwrap().read_only, Some(forma_bool(true)), "read_only не вернулся");

    // 2. Текст длиннее лимита — ядро отказывает целиком (forma_input.c:
    //    max_length && length > max → false), поле не обрезается молча.
    assert!(qty.input_set(&FormaInputConfig {
        text: Some(FormaText::from("123456")),
        ..Default::default()
    }).is_err(), "forma_input_set принял текст сверх max_length");
    // Mirror-чтение всегда set=true (forma_input.c:557-558): «не изменилось»
    // проверяется значением, а не флагом.
    assert_eq!(text_of(&qty.input_get().unwrap()), Some(""),
        "отказавший set изменил текст");

    // 3. UNSET ≠ изменение: пустой конфиг проходит, но ничего не трогает.
    assert!(qty.input_set(&FormaInputConfig::default()).is_ok(), "пустой set отклонён");
    let q2 = qty.input_get().unwrap();
    assert_eq!(q2.max_length, Some(forma_count(5)));
    assert_eq!(q2.filter, Some(FormaInputFilter::Integer));

    // 4. Фильтр относится к интерактивному редактору; программный set
    //    пишется как есть (ядро не перефильтровывает text в input_set).
    assert!(qty.input_set(&FormaInputConfig {
        text: Some(FormaText::from("12a45")),
        ..Default::default()
    }).is_ok(), "forma_input_set отклонил валидный по длине текст");
    assert_eq!(text_of(&qty.input_get().unwrap()), Some("12a45"),
        "Integer-фильтр исказил программно записанный текст");

    // 5. Ужесточение лимита ниже текущей длины тоже отказывает — ядро
    //    сверяет max_length с фактическим содержимым.
    assert!(qty.input_set(&FormaInputConfig { max_length: Some(forma_count(3)), ..Default::default() }).is_err(),
        "max_length < текущей длины принят");

    // 6. Лимит вверх — текст внутри нового лимита проходит.
    assert!(qty.input_set(&FormaInputConfig {
        max_length: Some(forma_count(16)),
        text: Some(FormaText::from("12a45-manual")),
        ..Default::default()
    }).is_ok(), "forma_input_set отказал валидной паре (12 <= 16)");
    let q3 = qty.input_get().unwrap();
    assert_eq!(q3.max_length, Some(forma_count(16)));
    assert_eq!(text_of(&q3), Some("12a45-manual"));

    // 7. read_only переключаем императивно — unset-поля не сбрасывают остальные.
    assert!(mac.input_set(&FormaInputConfig { read_only: Some(forma_bool(false)), ..Default::default() }).is_ok(),
        "forma_input_set(read_only) отказал");
    let m2 = mac.input_get().unwrap();
    assert_eq!(m2.read_only, Some(forma_bool(false)));
    assert_eq!(m2.filter, Some(FormaInputFilter::Hexadecimal), "read_only задел соседнее поле");

    // 8. on_change: вешаем императивный счётчик на port, пишем текст, крутим
    //    кадры — ни один счётчик не дёрнется (нет живого фокуса/ввода).
    let port_changes: Rc<RefCell<i32>> = Rc::new(RefCell::new(0));
    let pc = Rc::clone(&port_changes);
    assert!(port.input_set_on_change(Some(move |_w| { *pc.borrow_mut() += 1; })).is_ok(),
        "forma_input_set_on_change отказал");
    assert!(port.input_set(&FormaInputConfig {
        text: Some(FormaText::from("8080")),
        ..Default::default()
    }).is_ok(), "forma_input_set(port) отказал");
    assert_eq!(text_of(&port.input_get().unwrap()), Some("8080"));

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    println!("[ok] on_change(declarative) = {}, on_change(imperative) = {}",
        *changes.borrow(), *port_changes.borrow());
    assert_eq!(*changes.borrow(), 0, "программный set вызвал декларативный on_change");
    assert_eq!(*port_changes.borrow(), 0, "программный set вызвал императивный on_change");

    let b = qty.get_bounds().expect("forma_widget_get_bounds");
    println!("[ok] qty bounds = {}x{}", b.width, b.height);
    assert!(b.width > 0.0 && b.height > 0.0, "layout не задался");

    // Widget — Copy-ручка, отдельные освобождения не нужны.
    // Ресурс шрифта снимается до уничтожения окна: Drop FormaFont зовёт
    // forma_font_destroy, который для destroy_pending/мёртвого окна уже не
    // работает корректно (лакуна порядка владения — см. EXAMPLES-I.md).
    drop(font);
    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе");
    println!("PASS ex11_input_formats");
}
