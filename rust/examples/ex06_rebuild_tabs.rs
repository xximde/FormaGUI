//! Пример 06: переключение вкладок полной пересборкой дерева (`set_ui`).
//!
//! Контракт ядра (`forma_ui.h:820-825`): `forma_ui_build` создаёт новый корень ДО
//! освобождения прежнего, поэтому пересборка с тем же именем невозможна — имя
//! занято живым виджетом прежнего дерева. Безопасный слой замечает это до вызова
//! ядра (`FormaError::NameOccupied`) и отказывает атомарно: прежнее дерево, его
//! дескрипторы и записи слоя не трогаются. Отсюда правило для вкладок: уникальные имена
//! на каждую вкладку (или освобождение root перед пересборкой).
//!
//! Пример проходит цикл вкладок tab1 -> tab2 -> tab1 и попутно документирует два
//! других отказа сборки: `DuplicateName` (два узла одного дерева одним именем) и
//! `ReservedName` (имя из зарезервированного префикса `__fui_`). Оба — проверки
//! слоя, ядро в этом случае не вызывается.
//!
//! Кадров — конечное число, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex06_rebuild_tabs.c` (там же `FORMA_UI_ERR_ADD`/`NAME_OCCUPIED`
//! на уровне кода возврата ядра, без подсказок слоя).

use forma::prelude::*;

fn frame(w: &mut FormaWindow) {
    w.invalidate();
    w.render();
    let _ = w.wait_event(1);
}

fn main() {
    let base = forma::handle_count();

    let mut window = FormaWindowConfig::new()
        .title("Tabs")
        .width(440)
        .height(300)
        .root_color(FormaColor::from_hex("#141a22").unwrap())
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Some(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 15.0) {
        assert!(window.set_font(&f), "forma_window_set_font");
    }

    // Снимок «окно живо, дерева нет»: дальше сверяем записи слоя. В модели V3
    // это записи поведения — узлы дерева сами по себе их не плодят.
    let setup = forma::handle_count();

    // ── Вкладка 1: 4 узла.
    window
        .set_ui(ui! {
            FuiBox[name: "tab1_root", direction: FormaDirection::Vertical, padding: 14.0, spacing: 8.0] {
                FuiLabel[name: "tab1_title", text: "Сетка", font_size: 18.0],
                FuiInput[name: "tab1_name", placeholder: "имя пресета", max_length: 24],
                FuiButton[name: "tab1_ok", text: "Применить"],
            }
        })
        .expect("forma_ui_build (tab1)");
    frame(&mut window);
    let title = window.widget("tab1_title").expect("find(tab1_title)");
    assert_eq!(forma::handle_count(), setup, "дерево из 4 узлов без поведения не записывается в слой");
    // Единственная запись — поведение: подписка одного узла. Её и будем сверять с
    // пересборками (само ядро подписки не переживает смерть виджета).
    let ok = window.widget("tab1_ok").expect("find(tab1_ok)");
    let sub = ok.on(FormaEventType::MouseUp, |_| {});
    assert_ne!(sub, 0, "forma_widget_on отказал");
    assert_eq!(forma::handle_count(), setup + 1, "подписка узла не учтена слоем");
    println!("[ok] tab1: узлов = {}, слойных записей = {} (только поведение)",
             window.widgets().len(), forma::handle_count());

    // ── Отказ: пересборка с занятым именем. Прежнее дерево обязано выжить.
    let err = window
        .set_ui(ui! {
            FuiBox[name: "tab2_root", direction: FormaDirection::Vertical] {
                FuiLabel[name: "tab1_title", text: "конфликт"],
            }
        })
        .expect_err("пересборка с занятым именем обязана отклоняться");
    assert!(matches!(err.error, FormaError::NameOccupied(_)), "ожидался NameOccupied, получен {err:?}");
    assert!(title.is_alive(), "отказ сборки не должен снимать дескрипторы прежнего дерева");
    assert_eq!(forma::handle_count(), setup + 1, "отказ сборки обязан быть атомарным");
    assert!(window.widget("tab2_root").is_none(), "узлы отказавшей сборки не созданы");
    println!("[ok] NameOccupied: отказ до вызова ядра, дерево и слой ({}) не тронуты",
             forma::handle_count());

    // Кадр после отказа: окно продолжает рендериться прежним деревом.
    frame(&mut window);
    assert!(window.is_open());

    // ── Вкладка 2: обход через уникальные имена.
    window
        .set_ui(ui! {
            FuiBox[name: "tab2_root", direction: FormaDirection::Horizontal, spacing: 12.0] {
                FuiCheckbox[name: "tab2_grid", checked: true],
                FuiSlider[name: "tab2_scale", min: 1.0, max: 4.0, value: 2.0, step: 0.5],
            }
        })
        .expect("forma_ui_build (tab2)");
    frame(&mut window);
    assert_eq!(forma::handle_count(), setup, "смерть узла обязана снять его payload");
    assert!(!title.is_alive(), "дескриптор прежней вкладки обязан стать мёртвым");
    assert!(!ok.is_alive(), "дескриптор узла с подпиской обязан стать мёртвым");
    assert!(window.widget("tab1_title").is_none(), "имя прежней вкладки освобождено");
    let grid = window.widget("tab2_grid").expect("find(tab2_grid)");
    assert_eq!(grid.checkbox_get().expect("forma_checkbox_get").checked, Some(true));
    println!("[ok] tab2: слойных записей = {} (3 узла, payload подписки снят), дескриптор tab1 мёртв, имя свободно",
             forma::handle_count());

    // ── Возврат на вкладку 1: имена освобождены, сборка с ними снова законна.
    window
        .set_ui(ui! {
            FuiBox[name: "tab1_root", direction: FormaDirection::Vertical, padding: 14.0, spacing: 8.0] {
                FuiLabel[name: "tab1_title", text: "Сетка", font_size: 18.0],
                FuiInput[name: "tab1_name", placeholder: "имя пресета", max_length: 24],
                FuiButton[name: "tab1_ok", text: "Применить"],
            }
        })
        .expect("пересборка tab1 после освобождения имён");
    frame(&mut window);
    assert_eq!(forma::handle_count(), setup, "пересборка с прежними именами не копит записей слоя");
    let back = window.widget("tab1_name").expect("find(tab1_name)");
    assert_eq!(
        back.input_get().expect("forma_input_get").placeholder
            .as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("имя пресета")
    );
    println!("[ok] возврат на tab1: сборка тем же набором имён прошла, слойных записей = {}",
             forma::handle_count());

    // ── Два других отказа сборки (проверки слоя, ядро не вызывается).
    let dup = window
        .set_ui(ui! {
            FuiBox[name: "dup_root"] {
                FuiLabel[name: "same"],
                FuiLabel[name: "same"],
            }
        })
        .expect_err("два узла одним именем в одном дереве");
    assert!(matches!(dup.error, FormaError::DuplicateName(_)), "ожидался DuplicateName, получен {dup:?}");
    let res = window
        .set_ui(ui! {
            FuiBox[name: "__fui_sneak"] { FuiLabel[name: "inside"] }
        })
        .expect_err("имя из зарезервированного пространства");
    assert!(matches!(res.error, FormaError::ReservedName(_)), "ожидался ReservedName, получен {res:?}");
    assert_eq!(forma::handle_count(), setup, "оба отказа не меняют слой");
    assert!(back.is_alive(), "после отказа прежнее дерево обязано остаться живым");
    println!("[ok] DuplicateName и ReservedName: слой = {}, дерево прежнее",
             forma::handle_count());

    window.request_close();
    drop(window);
    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "слойные записи не вернулись к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex06_rebuild_tabs");
}
