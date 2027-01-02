//! Ядерная идентичность окон и панелей (Р-4): `forma_window_get_id`,
//! `forma_popup_get_id` и резолверы — единая идентичность слоя с ядром.
//!
//! Контракт: идентичность назначается при создании, не переиспользуется;
//! после уничтожения объекта его id перестаёт разрешаться, а новый объект
//! (даже по переиспользованному адресу памяти) получает собственный —
//! старый дескриптор в него не резолвится. Уничтожение окна-носителя
//! снимает его панели: обёртки инертны (`Err(Stale)`/`false`), записи слоя
//! не накапливаются.

use forma::handle_count;
use forma::prelude::*;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn root_tree() -> Tree {
    Tree::new(FuiBox::new().name("iroot").add(FuiLabel::new().text("identity")))
}

fn sat_config(tag: &str) -> FormaFloatWinConfig {
    FormaFloatWinConfig {
        window: FormaWindowConfig {
            title: tag.into(),
            width: 320,
            height: 240,
            ..Default::default()
        },
        ..Default::default()
    }
}

/// Окно: идентичность живёт в ядре и не подменяется новичком по адресу.
#[test]
fn window_identity_survives_address_reuse() {
    let base = handle_count();
    let first_id;
    let h;
    {
        let mut w = win("identity-first");
        w.ui_build(root_tree()).expect("сборка");
        first_id = w.id();
        assert!(first_id != 0, "id назначен");
        assert_eq!(w.id(), first_id, "id устойчив между чтениями");
        h = w.handle();
        assert_eq!(h.id(), first_id, "ручка несёт ту же идентичность");
        assert!(forma::resolve_window(first_id).is_some(), "живое окно резолвится");
        assert!(forma::resolve_window(0).is_none(), "нулевая идентичность не резолвится");
    }
    assert!(forma::resolve_window(first_id).is_none(), "id уничтоженного окна не разрешается");
    assert!(!h.is_open(), "ручка пережила уничтожение окна");
    assert!(h.invalidate().is_err(), "op по мёртвой ручке — Err(Stale)");
    assert_eq!(handle_count(), base, "мёртвое окно не оставило записей слоя");

    // Новое окно — вероятно по тому же адресу памяти — обязано иметь
    // собственную идентичность; дескриптор прежнего окна в него не резолвится.
    let mut w2 = win("identity-second");
    let second_id = w2.id();
    assert!(second_id != 0 && second_id != first_id, "новичок получает собственный id");
    assert!(forma::resolve_window(second_id).is_some());
    assert!(forma::resolve_window(first_id).is_none(), "старый id не указывает на новое окно");
    w2.ui_build(root_tree()).expect("сборка второго");
}

/// Панель: идентичность решается ядром (`forma_popup_resolve`), закрытие —
/// не уничтожение, чужие панели не резолвятся.
#[test]
fn popup_identity_resolves_by_kernel_id() {
    let base = handle_count();
    let mut w = win("identity-popup");
    w.ui_build(root_tree()).expect("сборка");
    let h = w.handle();

    let mut p = w.popup_create(&FormaPopupConfig::default()).expect("panel");
    let id = p.id();
    assert!(id != 0, "id назначен");
    assert_eq!(p.id(), id, "id устойчив между чтениями");
    assert!(h.popup_alive(id), "закрытая панель жива: закрытие — не уничтожение");
    assert!(!p.is_open());
    assert!(!h.popup_alive(0), "нулевая идентичность не резолвится");

    p.set_bounds(10.0, 10.0, 80.0, 40.0).expect("bounds");
    p.open().expect("open");
    assert!(p.is_open() && h.popup_alive(id), "открытая панель резолвится");
    p.close().expect("close");
    assert!(h.popup_alive(id), "после close панель жива");

    // Панель другого окна не резолвится в этом: реестр панелей per-window.
    let mut sat = w.floatwin_create(&sat_config("identity-sat")).expect("sat");
    let sat_p = sat.popup_create(&FormaPopupConfig::default()).expect("panel in sat");
    let sat_id = sat_p.id();
    assert!(sat_id != 0 && sat_id != id, "идентичности панелей различаются");
    assert!(!h.popup_alive(sat_id), "чужая панель не резолвится в основном окне");
    assert!(sat.handle().popup_alive(sat_id));

    // Уничтожение снимает идентичность; новая панель получает собственную.
    drop(sat_p);
    drop(sat);
    assert!(!h.popup_alive(sat_id), "id уничтоженной панели не разрешается");
    drop(p);
    assert!(!h.popup_alive(id));
    let p2 = w.popup_create(&FormaPopupConfig::default()).expect("panel again");
    assert!(p2.id() != id, "идентичность не переиспользуется");
    drop(p2);
    assert_eq!(handle_count(), base, "панели не оставили записей слоя");
}

/// Уничтожение владельца каскадом снимает спутник и его панели: id перестают
/// разрешаться, обёртки инертны, слой не накапливает записи.
#[test]
fn owner_destruction_invalidates_satellite_and_popup() {
    let base = handle_count();
    let sat_id;
    let p_id;
    let h_sat;
    let mut p;
    {
        let mut w = win("identity-owner");
        w.ui_build(root_tree()).expect("сборка");
        let mut sat = w.floatwin_create(&sat_config("identity-sat")).expect("sat");
        sat_id = sat.id();
        h_sat = sat.handle();
        p = sat.popup_create(&FormaPopupConfig::default()).expect("panel in sat");
        p_id = p.id();
        assert!(h_sat.popup_alive(p_id));
        // Каскад: владелец уничтожается первым, спутник и панель — ядром.
        drop(w);
        assert!(
            forma::resolve_window(sat_id).is_none(),
            "id спутника после смерти владельца не разрешается"
        );
        assert!(!h_sat.is_open(), "ручка спутника инертна");
        assert!(p.open().is_err(), "op по панели умершего окна — Err(Stale)");
        assert!(!p.is_open());
    }
    // Drop обёртки спутника после смерти ядра не трогает указатель.
    assert_eq!(handle_count(), base, "каскад не оставил записей слоя");
    assert!(p_id != 0 && sat_id != 0, "идентичности были назначены");
}

/// Резолвер окна: нулевой и посторонний идентификаторы не резолвятся
/// (`forma::resolve_window`).
#[test]
fn resolve_window_refuses_zero_id() {
    assert!(forma::resolve_window(0).is_none());
    assert!(forma::resolve_window(u64::MAX).is_none(), "чужой id не резолвится");
}
