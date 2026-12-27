//! Пример 12: тултипы — per-widget текст и стиль окна.
//!
//! Проверяются unset-семантика и точное обратное чтение: `set_tooltip_style(None)`
//! хранит all-unset стиль, `get_tooltip_style` возвращает ровно те поля, которые
//! были заданы. Для текста виджета: пустая строка — это значение (хранится, но
//! не отображается), а не удаление; удаление через NULL в безопасном слое
//! недоступно (`set_tooltip` принимает &str) — зафиксировано в отчёте.
//!
//! Кадров — три, `forma_window_show` не вызывается.
//! C-двойник: `tests/rust_twins/twin_ex12_tooltips.c`.

use forma::prelude::*;

fn main() {
    // База реестра — ДО построения дерева (правило 4 EXAMPLES-PLAN).
    let base = forma::handle_count();

    let mut window = FormaWindowConfig::new()
        .title("Andromeda — tooltips")
        .width(420)
        .height(280)
        .root_color(FormaColor::from_hex("#0e1526").unwrap())
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Some(f) = &font {
        assert!(window.set_font(f), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден — font_size не задаётся");
    }

    window
        .set_ui(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiLabel[name: "head", text: "telemetry bus", font_size: 18.0,
                         tooltip: "primary telemetry bus"],
                FuiButton[name: "act", text: "Engage", tooltip: "declared tooltip", rounding: 6.0],
                FuiInput[name: "note", placeholder: "remarks"],
            }
        })
        .expect("forma_ui_build");

    // Стиль по умолчанию: ни одно поле не помечено set — ядро рисует встроенные
    // дефолты, но зеркало отдаёт ровно stored-состояние (forma_tooltip.c).
    let fresh = window.get_tooltip_style().expect("forma_window_get_tooltip_style");
    println!("[ok] default style set-fields = {:?}",
        [fresh.background.is_some(), fresh.text_color.is_some(), fresh.font.is_some(),
         fresh.font_size.is_some(), fresh.padding.is_some(), fresh.rounding.is_some(),
         fresh.max_width.is_some(), fresh.delay.is_some()]);
    assert!(
        fresh.background.is_none() && fresh.text_color.is_none() && fresh.font.is_none()
            && fresh.font_size.is_none() && fresh.padding.is_none() && fresh.rounding.is_none()
            && fresh.max_width.is_none() && fresh.delay.is_none(),
        "нетронутый стиль вернул set-флаги"
    );

    // Кастомный стиль: заполняем всё, кроме font — безопасный слой не умеет
    // восстанавливать FormaFont из readback (зазор SDK, см. отчёт).
    let want = FormaTooltipStyle {
        background: Some(FormaColor::from_hex("#101828").unwrap()),
        text_color: Some(FormaColor::from_hex("#e6edf7").unwrap()),
        font: None,
        font_size: Some(14.0),
        padding: Some(FormaPadding::xy(8.0, 4.0)),
        rounding: Some(4.0),
        max_width: Some(240.0),
        delay: Some(0.2),
    };
    assert!(window.set_tooltip_style(Some(&want)), "forma_window_set_tooltip_style отказал");
    let got = window.get_tooltip_style().expect("forma_window_get_tooltip_style");
    assert_eq!(got.background, Some(FormaColor::from_hex("#101828").unwrap()));
    assert_eq!(got.text_color, Some(FormaColor::from_hex("#e6edf7").unwrap()));
    assert_eq!(got.font_size, Some(14.0));
    assert_eq!(got.padding, want.padding);
    assert_eq!(got.rounding, Some(4.0));
    assert_eq!(got.max_width, Some(240.0));
    assert_eq!(got.delay, Some(0.2), "FormaDuration не вернулся секундами в точности");

    // Декларативный tooltip читается тем же вызовом, что императивный.
    let act = window.widget("act").expect("forma_window_find_widget(act)");
    assert_eq!(act.get_tooltip().as_deref(), Some("declared tooltip"));

    // Императивная запись поверх декларативной — перезапись, а не добавление.
    let head = window.widget("head").expect("forma_window_find_widget(head)");
    assert!(head.set_tooltip("secondary bus"), "forma_widget_set_tooltip отказал");
    assert_eq!(head.get_tooltip().as_deref(), Some("secondary bus"));

    // Пустая строка — хранимое значение (форма "set but invisible"), NULL в
    // Rust не передать: путь удаления зафиксирован как недоступный.
    let note = window.widget("note").expect("forma_window_find_widget(note)");
    assert!(note.set_tooltip(""), "forma_widget_set_tooltip(\"\") отказал");
    assert_eq!(note.get_tooltip().as_deref(), Some(""), "пустой tooltip не сохранён");

    // UTF-8: ядро хранит байты как есть.
    head.set_tooltip("телеметрия · главный модуль").expect_ok();
    assert_eq!(head.get_tooltip().as_deref(), Some("телеметрия · главный модуль"));

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }
    // Рендер не съедает ни стиль, ни тексты.
    assert_eq!(act.get_tooltip().as_deref(), Some("declared tooltip"));
    assert_eq!(head.get_tooltip().as_deref(), Some("телеметрия · главный модуль"));

    // Сброс NULL-аргументом (в C — forma_window_set_tooltip_style(NULL)):
    // все поля снова unset.
    assert!(window.set_tooltip_style(None), "сброс стиля отказал");
    let reset = window.get_tooltip_style().unwrap();
    assert!(reset.background.is_none() && reset.padding.is_none() && reset.delay.is_none(),
        "после сброса остались set-поля");

    println!("[ok] tooltips survive 3 frames = true");
    // Ресурс шрифта снимается до уничтожения окна (см. пример 11).
    drop(font);
    window.request_close();
    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе");
    println!("PASS ex12_tooltips");
}

/// Мини-хелпер: `.expect("...")` для bool-результата без panic-макроса в строке.
trait ExpectOk { fn expect_ok(self); }
impl ExpectOk for bool {
    fn expect_ok(self) { assert!(self, "forma_widget_set_tooltip отказал"); }
}
