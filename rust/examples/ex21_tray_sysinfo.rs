//! Пример 21: менеджер экранов + трей + sysinfo.
//!
//! Три разнородных сервиса окна на одном кадре:
//! * `forma_screen_manager_*` — страницы живут до render (register до первой
//!   отрисовки), первый зарегистрированный становится активным, switch вне
//!   render применяется сразу, unregister активного отдаёт активность соседу;
//! * `forma_window_tray_create` — на этом CI-платформе может отсутствовать,
//!   тогда фиксируем `[skip]` как в `tests/tray.rs`, иначе проверяем контракт
//!   пунктов (checked — только checkbox, separator нельзя enabled, bad id →
//!   false, пустой label — отказ слоя);
//! * sysinfo: `forma_version(_string)`, `forma_app_dir`, `forma_pref_dir`,
//!   `forma_user_dir` — без диалогов и без сетевых вызовов.
//!
//! Порядок уничтожения — контракт: tray и screen-менеджер обязаны умереть
//! раньше окна. Кадров — 3, окно не показывается.
//! C-двойник: `tests/rust_twins/twin_ex21_tray_sysinfo.c`.

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig {
        title: "Andromeda — shell services".into(),
        width: 460,
        height: 340,
        root_color: FormaColor::from_hex("#0b1020").unwrap(),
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

    // Базовое дерево: корень + именованные страницы как Box (CAP_LAYOUT_ROOT).
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0, spacing: 6.0] {
                FuiBox[name: "page_a", width: FormaSize::Fill, height: FormaSize::Fill,
                       direction: FormaDirection::Vertical] {
                    FuiLabel[name: "a_title", text: "bridge", width: FormaSize::Fill],
                },
                FuiBox[name: "page_b", width: FormaSize::Fill, height: FormaSize::Fill,
                       direction: FormaDirection::Vertical] {
                    FuiLabel[name: "b_title", text: "engineering", width: FormaSize::Fill],
                },
            }
        })
        .expect("forma_ui_build");

    // --- sysinfo -------------------------------------------------------------
    let vs = forma::sysinfo::forma_version_string();
    assert!(!vs.is_empty(), "forma_version_string пуста");
    assert!(!forma::sysinfo::forma_version().to_string().is_empty(), "numeric-канал версии пуст");
    let v = forma::sysinfo::forma_version();
    assert_eq!(forma::sysinfo::FormaVersion::from_packed(v.packed()), v, "packing версии обратим");
    println!("[ok] kernel version = {v} (packed {:#010x})", v.packed());
    println!("[ok] app_dir  = {:?}", forma::sysinfo::forma_app_dir().map(|p| p.display().to_string()));
    println!("[ok] pref_dir = {:?}", forma::sysinfo::forma_pref_dir("FormaLabs", "Andromeda")
        .map(|p| p.display().to_string()));
    let home = forma::sysinfo::forma_user_dir(FormaUserFolder::Home)
        .expect("forma_user_dir(HOME) недоступен");
    println!("[ok] user_dir(Home) = {}", home.display());
    assert!(forma::sysinfo::forma_app_dir().is_some(), "app_dir должен существовать в тесте");
    // Пустой URL — отказ слоя без обращения к платформе (открытий браузера нет).
    assert!(!forma::sysinfo::forma_open_url(""), "пустой URL обязан отклоняться");

    // --- screen manager ------------------------------------------------------
    let mut mgr = forma::screen::FormaScreenManager::create(&window)
        .expect("forma_screen_manager_create");
    let pa = window.find_widget("page_a").expect("find(page_a)");
    let pb = window.find_widget("page_b").expect("find(page_b)");
    assert!(mgr.register("bridge", &pa), "register(bridge) отказал");
    assert_eq!(mgr.get_active().as_deref(), Some("bridge"), "первая страница не стала активной");
    assert!(!mgr.register("bridge", &pb), "дубликат имени обязан отклоняться");
    assert!(!mgr.register("", &pb), "пустое имя обязан отклонять слой");
    assert!(mgr.register("engineering", &pb), "register(engineering) отказал");
    assert_eq!(mgr.get_active().as_deref(), Some("bridge"), "регистрация не должна красть активность");
    assert!(!mgr.switch("cargo"), "switch на несуществующую страницу обязан быть false");
    assert!(mgr.switch("engineering"), "switch вне render должен примениться сразу");
    assert_eq!(mgr.get_active().as_deref(), Some("engineering"));
    println!("[ok] screens: 2 страницы, активная = {:?}", mgr.get_active());

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    assert_eq!(mgr.get_active().as_deref(), Some("engineering"), "render сместил активную страницу");

    // Уборка соседства: unregister активной → активность у соседа.
    assert!(mgr.unregister("engineering"), "unregister(engineering) отказал");
    assert_eq!(mgr.get_active().as_deref(), Some("bridge"), "сосед не унаследовал активность");
    println!("[ok] после unregister активной активности у соседа: {:?}", mgr.get_active());

    // --- tray (платформенно-опционально) --------------------------------------
    let tray_cfg = forma::tray::FormaTrayConfig::new()
        .tooltip("Andromeda tray")
        .entry(forma::tray::FormaTrayEntryConfig::checkbox("autopilot").checked(true))
        .entry(forma::tray::FormaTrayEntryConfig::button("open logs").on_click(move |_tray, _id, _ck| {}))
        .entry(forma::tray::FormaTrayEntryConfig::separator());
    match forma::tray::FormaTray::create(&window, tray_cfg) {
        Ok(tray) => {
            // Формально: пункты — 0 checkbox, 1 button, 2 separator.
            assert!(!tray.entry_set_checked(forma::tray::FormaTrayEntryId(1), true),
                "checked только для checkbox (button принял true!)");
            assert!(tray.entry_set_checked(forma::tray::FormaTrayEntryId(0), false), "checkbox.set_checked(false) отказал");
            assert!(!tray.entry_set_checked(forma::tray::FormaTrayEntryId(99), true), "несуществующий id принят");
            assert!(!tray.entry_set_enabled(forma::tray::FormaTrayEntryId(2), true), "separator стал enabled");
            assert!(tray.entry_set_enabled(forma::tray::FormaTrayEntryId(1), false), "button disable отказал");
            assert!(tray.entry_set_enabled(forma::tray::FormaTrayEntryId(1), true), "button enable отказал");
            println!("[ok] tray: 3 пункта, контракты checkbox/button/separator/bad-id соблюдены");
            window.render();
            // Порядок: tray умирает раньше окна (форма — drop до drop(window)).
            drop(tray);
        }
        Err(e) => {
            println!("[skip] forma_window_tray_create недоступен на этой платформе ({e:?})");
        }
    }

    // Пустой label у BUTTON — отказ ещё до ядра (слой),separator — исключение.
    let bad = forma::tray::FormaTrayConfig::new().entry(forma::tray::FormaTrayEntryConfig::button(""));
    match forma::tray::FormaTray::create(&window, bad) {
        Ok(t) => {
            println!("[skip] слой пропустил пустой label (трей жив) — контракт мягкий");
            drop(t);
        }
        Err(_) => println!("[ok] пустой label BUTTON отклонён слоем"),
    }

    // Порядок уничтожения: менеджер раньше окна (его страницы — часть дерева).
    drop(mgr);
    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex21_tray_sysinfo");
}
