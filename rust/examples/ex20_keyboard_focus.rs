//! Пример 20: клавиатурный фокус и подписки на события.
//!
//! Два независимых механизма C — декларативные именованные слоты и всепокрывающий
//! `forma_widget_on`/`forma_window_on` — и контракт маршрутизации: KEY_DOWN/
//! KEY_UP/TEXT_INPUT уходят и окну, и виджету в фокусе (forma_event.h).
//! Фокус: `forma_widget_set_focus`/`clear_focus`/`is_focused` +
//! `forma_window_get_focus`-эхо через `window.get_focused()`.
//!
//! Гэп SDK/ядра: отдельного виджетного FOCUS-события нет (21 тип, только
//! WindowFocus с фокус-булем), поэтому Tab-навигация доказывается сменой
//! фокус-виджета, а не событием. Синтетических событий ядро не имеет: в
//! headless-кадрах счётчики подписок остаются нулевыми — это проверяемое
//! утверждение (falsifiable), а не отсутствие теста.
//!
//! Кадров — 3, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex20_keyboard_focus.c`.

use std::cell::Cell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — keyboard focus".into(), width: 420, height: 300, root_color: FormaColor::from_hex("#0b1020").unwrap(), ..Default::default() }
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
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiInput[name: "f_name", placeholder: "name", width: FormaSize::Fill],
                FuiInput[name: "f_mail", placeholder: "mail", width: FormaSize::Fill],
                FuiButton[name: "go", text: "launch", width: FormaSize::Fixed(120.0)],
            }
        })
        .expect("forma_ui_build");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    let f_name = window.find_widget("f_name").expect("find(f_name)");
    let f_mail = window.find_widget("f_mail").expect("find(f_mail)");
    let go = window.find_widget("go").expect("find(go)");

    // Подписки: id != 0 — ядро приняло; payload живёт в реестре дескриптора.
    let win_keys = Rc::new(Cell::new(0u32));
    let focus_flips = Rc::new(Cell::new(0u32));
    let mail_texts = Rc::new(Cell::new(0u32));
    let name_keys = Rc::new(Cell::new(0u32));

    let h = Rc::clone(&win_keys);
    let s_key = window.on(FormaEventType::KeyDown, move |_ev| h.set(h.get() + 1)).expect("on");
    let h = Rc::clone(&focus_flips);
    let s_focus = window.on(FormaEventType::WindowFocus, move |ev| {
        h.set(h.get() + 1);
        let _ = ev.focus_gained(); // контракт: у WindowFocus есть буль фокуса
    }).expect("on");
    let h = Rc::clone(&mail_texts);
    let s_mail_txt = f_mail.on(FormaEventType::TextInput, move |_ev| h.set(h.get() + 1)).expect("on");
    let h = Rc::clone(&name_keys);
    let s_name_key = f_name.on(FormaEventType::KeyDown, move |_ev| h.set(h.get() + 1)).expect("on");

    println!("[ok] subscription ids: win.key={s_key} win.focus={s_focus} mail.text={s_mail_txt} name.key={s_name_key}");
    assert_ne!(s_key, 0, "forma_window_on(KeyDown) отказал");
    assert_ne!(s_focus, 0, "forma_window_on(WindowFocus) отказал");
    assert_ne!(s_mail_txt, 0, "forma_widget_on(TextInput) отказал");
    assert_ne!(s_name_key, 0, "forma_widget_on(KeyDown) отказал");
    let subs_before = window.subscription_count();
    assert!(subs_before >= 2, "учёт подписок окна не видит две новые: {subs_before}");

    // Переключение фокуса: ровно один виджет в фокусе, старый его теряет.
    assert!(f_name.set_focus().is_ok(), "forma_widget_set_focus(f_name) отказал");
    window.render();
    assert_eq!(f_name.is_focused(), Some(true));
    assert_eq!(f_mail.is_focused(), Some(false), "unset ≠ 0: второй input обязан вернуть false");
    assert_eq!(window.get_focused().map(|w| w.get_id()), Some(f_name.get_id()), "focus-эхо окна не совпадает");
    println!("[ok] focus → f_name (widget id {})", f_name.get_id());

    // 2а) Ловушка контракта: programmatic set_focus без снятия старого фокуса
    //     откатывается. `forma_focus_begin_dispatch` сравнивает edit_focus_id с
    //     превью прошлого кадра (forma_focus.c:64-68), а edit активируется уже
    //     в обходе — то есть незакрытый adoption прошлого кадра перебивает
    //     новый set_focus в текущем.
    assert!(f_mail.set_focus().is_ok(), "set_focus(f_mail) отказал");
    window.render();
    assert_eq!(f_mail.is_focused(), Some(false),
        "ожидался откат на старый Input — контракт click-to-focus adoption");
    assert_eq!(f_name.is_focused(), Some(true), "adoption не вернул старый фокус");
    println!("[ok] без clear_focus set_focus на другой Input откатился (forma_focus.c:64-68)");

    // 2б) Детерминированный порядок, документированный ядром: снятие фокуса
    //     отменяет незавершённый adoption (forma_focus.c:107-111), затем —
    //     программа установка нового.
    assert!(f_name.clear_focus(), "forma_widget_clear_focus(f_name) отказал");
    assert!(f_mail.set_focus().is_ok(), "повторный set_focus(f_mail) отказал");
    window.render();
    assert_eq!(f_mail.is_focused(), Some(true), "фокус не переехал");
    assert_eq!(f_name.is_focused(), Some(false), "старый Input остался сфокусирован");
    assert_eq!(window.get_focused().map(|w| w.get_id()), Some(f_mail.get_id()));
    println!("[ok] focus → f_mail (clear_focus + set_focus: adoption снят)");

    assert!(f_mail.clear_focus(), "forma_widget_clear_focus отказал");
    window.render();
    assert_eq!(f_mail.is_focused(), Some(false));
    assert!(window.get_focused().is_none(), "после clear_focus окно держит фокус-виджет");
    println!("[ok] clear_focus → окно без фокуса");

    // Маршрутизация в headless: без ОС-ввода колбэки не зовём. Это строгое
    // утверждение: протёкшее синтетическое событие или self-dispatch ломает его.
    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    println!("[ok] counters: win.key={} win.focus-flips={} mail.text={} name.key={}",
        win_keys.get(), focus_flips.get(), mail_texts.get(), name_keys.get());
    assert_eq!(win_keys.get(), 0, "KeyDown пришёл без источника ОС");
    assert_eq!(mail_texts.get(), 0, "TextInput пришёл без источника ОС");
    assert_eq!(name_keys.get(), 0, "widget-KeyDown пришёл без источника ОС");

    // Отписка: окно снимает свои подписки, виджет — свою; счётчик падает.
    assert!(window.off(s_key), "forma_window_off(win.key) отказал");
    assert!(window.off(s_focus), "forma_window_off(win.focus) отказал");
    assert!(f_mail.off(s_mail_txt), "forma_widget_off отказал");
    let subs_after = window.subscription_count();
    println!("[ok] window subscriptions: {subs_before} → {subs_after}");
    assert!(subs_after <= subs_before - 2, "отписка не уменьшила учёт подписок");
    assert!(!window.off(s_key), "двойная отписка обязана вернуть false");

    // Кнопка остаётся живой после churn подписок.
    assert!(go.is_alive(), "go умер после churn");

    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base} (пин подписок?)");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex20_keyboard_focus");
}
