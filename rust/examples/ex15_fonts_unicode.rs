//! Пример 15: набор шрифтов, ranges/spans, кириллица и fallback.
//!
//! Показаны все четыре формы загрузки глифов (`forma_font_load`,
//! `forma_font_load_ranges`, `forma_font_load_glyphs`, `forma_font_load_spans`),
//! пакетная загрузка `forma_font_load_many` (открывшийся файл и отсутствующий —
//! в одном ответе ядра), пересборка покрытия на живом ресурсе
//! (`forma_font_set_size/set_ranges/set_spans`) и три уровня применения шрифта:
//! default окна, узловой `font:` и императивный `forma_widget_set_font` с
//! обратными предикатами `font_is`/`has_own_font`. Кириллица проверяется
//! побайтовым round-trip через `forma_label_get`/`forma_input_get`.
//!
//! Кадров — три, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex15_fonts_unicode.c`.

use forma::prelude::*;

// Значения маски — из forma_font.h (enum FormaFontRange); safe-слой константы
// не реэкспортирует, числа зафиксированы контрактом заголовка.
const RANGE_LATIN: forma::FormaFontRange = forma::FormaFontRange::LATIN;
const RANGE_CYRILLIC: forma::FormaFontRange = forma::FormaFontRange::CYRILLIC;
const RANGE_PUNCTUATION: forma::FormaFontRange = forma::FormaFontRange::PUNCTUATION;

fn main() {
    let mut window = FormaWindowConfig {
        title: "Andromeda — fonts & unicode".into(),
        width: 460,
        height: 360,
        resizable: forma_bool(true),
        root_color: FormaColor::from_hex("#0b1020").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    // База реестра — до построения дерева и до загрузки шрифтов.
    let base = forma::handle_count();
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });

    // 1) Default шрифт окна (полный набор текста) — до сборки дерева: ядро
    //    отклоняет font_size без default font окна.
    let default_font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0)
        .expect("forma_font_load(sharetech)");
    assert!(window.set_font(&default_font).is_ok(), "forma_window_set_font");
    assert!(window.has_own_font() && window.font_is(&default_font), "default font окна");

    // 2) Целевой кириллический набор: маска диапазонов вместо полного текста.
    //    Файлы берутся только из поставляемых с репозиторием (`sharetech.otf`,
    //    `cascadia.ttf`): проприетарные фикстуры `atom.ttf`/`text.ttf` в tree нет,
    //    и CI на свежем clone обязан проходить тем же прогоном, что и локально.
    let cyr = FormaFont::load_ranges(
        &window,
        &format!("{fonts}/sharetech.otf"),
        14.0,
        RANGE_LATIN | RANGE_CYRILLIC | RANGE_PUNCTUATION,
    )
    .expect("forma_font_load_ranges(sharetech)");
    assert!(cyr.set_ranges(RANGE_CYRILLIC | RANGE_PUNCTUATION).is_ok(), "forma_font_set_ranges");
    assert!(cyr.set_size(15.5).is_ok(), "forma_font_set_size");

    // 3) Явные spans (диапазон кодовых точек 0x400..=0x52F): доменный
    //    FormaFontSpan, а не тип из forma-sys, — конструктор обычный, `unsafe`
    //    не нужен.
    let mut d = forma::FormaFontDesc::default();
    d.spans.push(FormaFontSpan::new(0x400, 0x52F));
    let spans_font = FormaFont::load_spans(&window, &format!("{fonts}/cascadia.ttf"), 16.0, &d.spans)
        .expect("forma_font_load_spans(cascadia)");
    d.spans[0].first = 0x460;
    d.spans[0].last = 0x52F;
    assert!(spans_font.set_spans(&d.spans).is_ok(), "forma_font_set_spans");

    // 4) Иконки: forma_font_load_glyphs(FORMA_FONT_GLYPHS_ICONS).
    let icons = FormaFont::load_glyphs(
        &window, &format!("{fonts}/cascadia.ttf"), 16.0, FormaFontGlyphs::Icons)
        .expect("forma_font_load_glyphs(cascadia, ICONS)");
    // Разные ресурсы, а не клон одного: сверка идентичности идёт безопасным
    // `same_as` — сырые указатели в примерах по умолчанию недоступны.
    assert!(!icons.same_as(&default_font), "ресурсы различны");
    assert!(icons.clone().same_as(&icons), "клон ссылается на тот же ресурс");

    // 5) Пакетная загрузка. Контракт ядра ТРАНЗАКЦИОННЫЙ
    //    (src/core/resources/forma_font.c:419-442):
    //    любой неоткрытый файл откатывает ВЕСЬ пакет (staged/unstage), out_fonts
    //    при false не трогается; count == 0 — успешный no-op. Строки `None`
    //    внутри успешного пакета не бывает.
    let ok_pair = vec![
        forma::FormaFontDesc { path: format!("{fonts}/sharetech.otf"), size: 13.0,
                               ..Default::default() },
        forma::FormaFontDesc { path: format!("{fonts}/cascadia.ttf"), size: 13.0,
                               ranges: RANGE_CYRILLIC, ..Default::default() },
    ];
    let many = FormaFont::load_many(&window, &ok_pair).expect("валидный пакет отвергнут");
    assert_eq!(many.len(), 2, "размер пакета не совпал с count");
    println!("[ok] load_many валидного пакета: {} строк, ни одна не None",
        many.iter().filter(|f| f.is_some()).count());
    assert!(many.iter().all(Option::is_some), "успешный пакет обязан дать все шрифты");

    let hc_after_good = forma::handle_count();
    let bad_pair = vec![
        forma::FormaFontDesc { path: format!("{fonts}/cascadia.ttf"), size: 13.0,
                               ..Default::default() },
        forma::FormaFontDesc { path: format!("{fonts}/definitely-missing-font.ttf"), size: 13.0,
                               ..Default::default() },
    ];
    assert!(FormaFont::load_many(&window, &bad_pair).is_err(),
        "пакет с отсутствующим файлом обязан дать общий отказ, а не частичный успех");
    assert_eq!(forma::handle_count(), hc_after_good,
        "откат пакета оставил дескрипторы в реестре: {} != {}",
        forma::handle_count(), hc_after_good);
    assert!(FormaFont::load_many(&window, &[]).map(|v| v.is_empty()) == Ok(true),
        "пустой пакет — успешный no-op (forma_font.c:425)");
    println!("[ok] load_many: отказ откатил пакет целиком, реестр = {hc_after_good}");

    // Дерево: кириллические строки + font_size на узле (работает, т.к. default
    // font окна задан выше).
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 6.0] {
                FuiLabel[name: "headline", text: "ЭКИПАЖ «АНДРОМЕДА»", font_size: 22.0,
                         text_color: [120u8, 190, 255]],
                FuiLabel[name: "subhead", text: "Ёж йу ьъ — буквы №42", font_size: 14.0,
                         font: &cyr],
                FuiInput[name: "callsign", placeholder: "позывной", max_length: 24],
            }
        })
        .expect("forma_ui_build");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // Побайтовый round-trip кириллицы через обратное чтение ядра.
    let head = window.find_widget("headline").expect("find(headline)");
    let sub = window.find_widget("subhead").expect("find(subhead)");
    let callsign = window.find_widget("callsign").expect("find(callsign)");
    let head_cfg = head.label_get().expect("forma_label_get");
    assert_eq!(
        head_cfg.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("ЭКИПАЖ «АНДРОМЕДА»")
    );
    println!("[ok] headline text round-trip = {} байт UTF-8",
        head_cfg.text.as_ref().unwrap().as_cstr().to_bytes().len());

    // Узловой font: subhead построен с явным `font: &cyr` — предикаты
    // различают «свой» шрифт и наследование default окна.
    assert!(sub.has_own_font() && sub.font_is(&cyr), "узловой font не привязан");
    assert!(!head.has_own_font(), "у label без font: своего шрифта быть не может");
    let root = window.get_root().expect("forma_window_get_root");
    assert!(!root.has_own_font(), "корень наследует default font окна");

    // Императивная подмена шрифта + кегль (forma_widget_set_font / _size).
    assert!(head.set_font(&spans_font).is_ok(), "forma_widget_set_font");
    assert!(head.font_is(&spans_font) && !head.font_is(&default_font));
    assert!(head.set_font_size(20.0).is_ok(), "forma_widget_set_font_size");
    println!("[ok] headline font_size echo = {}", head.get_font_size());
    assert!((head.get_font_size() - 20.0).abs() < 0.01, "kegel echo рассогласован");

    // Кириллица в поле ввода: та же проверка через forma_input_set/get.
    assert!(callsign.input_set(&FormaInputConfig {
        text: Some(FormaText::from("Щукапей-42")),
        ..Default::default()
    }).is_ok(), "forma_input_set");
    let filled = callsign.input_get().expect("forma_input_get");
    assert_eq!(
        filled.text.as_ref().map(|t| t.as_cstr().to_str().unwrap()),
        Some("Щукапей-42")
    );

    // Fallback-контракт на уровне API: глифы вне загруженного диапазона не
    // считаются ошибкой загрузки (forma_font.h) — проверяем, что узкий
    // spans-ресурс всё равно привязывается и строка разложена.
    let b = head.get_bounds().expect("forma_widget_get_bounds");
    println!("[ok] headline bounds = {}x{} @ {},{}", b.width, b.height, b.x, b.y);
    assert!(b.width > 50.0 && b.height > 5.0, "кириллическая строка не разложена: {b:?}");

    window.request_close();
    drop(window);
    // Шрифты живут Arc-ом владельца (окно/узел) — после смерти окна их пинов
    // нет; реестр обязан вернуться к базе.
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex15_fonts_unicode");
}
