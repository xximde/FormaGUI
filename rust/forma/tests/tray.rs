//! Tray на живом окне (Windows). Доставка кликов — только через реальное
//! меню в системном трее, поэтому колбэки в тесте не срабатывают осмысленно:
//! проверяем состояние пунктов и безопасное уничтожение. Если платформа не
//! даёт трей — тест молча пропускается (eprintln), это зафиксировано в MAP-SYS.

use forma::prelude::*;
use forma::tray::{FormaTray, FormaTrayConfig, FormaTrayEntryConfig, FormaTrayEntryId};
use std::sync::atomic::{AtomicUsize, Ordering};

static CLICKS: AtomicUsize = AtomicUsize::new(0);

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() }.create().expect("forma_window_create")
}

#[test]
fn tray_lifecycle_and_entry_state() {
    let mut w = win("tray-proto");
    let cfg = FormaTrayConfig::new()
        .tooltip("FormaGUI proto tray")
        .entry(FormaTrayEntryConfig::button("Open").on_click(|tray, _id, _c| {
            CLICKS.fetch_add(1, Ordering::SeqCst);
            // Дескриптор из колбэка валиден для kernel-вызовов (window-поле у
            // стекового просмотра не заполняется — C-сигнатура доставляет только
            // trей: owner_is по нему не работает, kernel-методы пунктов работают).
            let _ = tray.entry_set_enabled(FormaTrayEntryId(0), true);
        }))
        .entry(FormaTrayEntryConfig::checkbox("Toggle").checked(true).on_click(|_tray, _id, _c| {
            CLICKS.fetch_add(1, Ordering::SeqCst);
        }))
        .entry(FormaTrayEntryConfig::separator());
    let t = match FormaTray::create(&w, cfg) {
        Ok(t) => t,
        Err(e) => {
            eprintln!("forma_window_tray_create недоступен на этой платформе: {e:?} — тест пропущен");
            return;
        }
    };
    assert!(t.owner_is(&w));
    w.render(); // pumped: пост-create задачи доставки уже нельзя, кликов не было
    assert_eq!(CLICKS.load(Ordering::SeqCst), 0, "без реального клика колбэк не зовётся");

    // CHECKBOX (idx 1): managed state flips; BUTTON (0)/SEPARATOR (2) — нет.
    assert!(t.entry_set_checked(FormaTrayEntryId(1), false), "checkbox set_checked");
    assert!(t.entry_set_checked(FormaTrayEntryId(1), true));
    assert!(!t.entry_set_checked(FormaTrayEntryId(0), true), "button — не checkbox");
    assert!(!t.entry_set_checked(FormaTrayEntryId(2), true), "separator — не checkbox");
    assert!(!t.entry_set_checked(FormaTrayEntryId(9), true), "нет такого id");

    // ENABLED: BUTTON/CHECKBOX да; SEPARATOR и неверный id — нет.
    assert!(t.entry_set_enabled(FormaTrayEntryId(0), false));
    assert!(t.entry_set_enabled(FormaTrayEntryId(0), true));
    assert!(t.entry_set_enabled(FormaTrayEntryId(1), false));
    assert!(!t.entry_set_enabled(FormaTrayEntryId(2), false), "separator не включается/выключается");
    assert!(!t.entry_set_enabled(FormaTrayEntryId(9), true), "нет такого id");
    w.render();

    // Порядок: трей умирает раньше окна (контракт слоя), рендер после destroy
    // не должен ни упасть, ни дёрнуть освобождённый payload.
    drop(t);
    w.render();
}

#[test]
fn tray_rejects_empty_label_at_layer() {
    let w = win("tray-empty");
    let r = FormaTray::create(&w, FormaTrayConfig::new().entry(FormaTrayEntryConfig::button("")));
    assert!(r.is_err(), "пустой label BUTTON отвергается слоем без входа в ядро");
    let r2 = FormaTray::create(&w, FormaTrayConfig::new().entry(FormaTrayEntryConfig::checkbox("bad\0name")));
    assert!(r2.is_err(), "NUL в label — Err до ядра");
}

#[test]
fn tray_no_entries_and_double_render() {
    let mut w = win("tray-bare");
    let t = match FormaTray::create(&w, FormaTrayConfig::new().tooltip("no items")) {
        Ok(t) => t,
        Err(e) => {
            eprintln!("tray unsupported: {e:?} — пропущен");
            return;
        }
    };
    w.render();
    w.render();
    drop(t);
    w.render();
}
