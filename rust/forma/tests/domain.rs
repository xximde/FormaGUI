//! Доменные типы (A1) и их зеркала через ядро: конструкторы ставят `set=true`,
//! unset-состояния и частично установленные поля переживают round-trip.
//!
//! Прогон по живому ядру на скрытом окне (гейт — явный `forma_window_hide`,
//! `forma_window.c:1035`), кадры не показываются. Readback везде через
//! `forma_*_get`: ядро — единственный арбитр сохранённых значений.

use forma::prelude::*;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn fonts_dir() -> String {
    std::env::var("FORMA_FONTS_DIR")
        .unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string())
}

/// PNG 6x4 RGBA (bit depth 8, без фильтров строки — filter 0), байты
/// сгенерированы детерминированно: pixel(x,y) = (x*40, y*60, (x+y)*30, 255).
const PNG: [u8; 135] = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x04, 0x08, 0x06, 0x00, 0x00, 0x00, 0xad,
    0x04, 0x4e, 0x43, 0x00, 0x00, 0x00, 0x4e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x05, 0xc1,
    0x31, 0x01, 0xc0, 0x20, 0x00, 0x03, 0xc1, 0x28, 0xe9, 0x8c, 0x88, 0x88, 0x60, 0x46, 0x49,
    0x94, 0x30, 0x23, 0x22, 0x22, 0x98, 0xab, 0xa4, 0x0e, 0xbe, 0x77, 0x92, 0xc4, 0xd0, 0xc3,
    0x94, 0x89, 0x16, 0x47, 0xe1, 0x6a, 0x23, 0xf9, 0x61, 0xd8, 0x4c, 0x2f, 0xe2, 0x70, 0xbc,
    0xb9, 0x2e, 0x52, 0xcc, 0xc8, 0x62, 0x26, 0x24, 0x9b, 0x93, 0x72, 0xf3, 0x22, 0x75, 0x31,
    0x1a, 0x66, 0x37, 0x69, 0x39, 0x7d, 0xb9, 0xfd, 0xf8, 0x01, 0xed, 0xdc, 0x34, 0xf9, 0xc4,
    0x15, 0x12, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
];

/// Скалярные домены в конфигах: `FormaPadding`/`FormaSpacing`/`FormaRounding`
/// (A1.7), `FormaBool` (A1.1), `FormaFloat` (слайдер).
#[test]
fn scalar_domain_fields_roundtrip() {
    let w = win("dom-scalar");
    let b = w
        .box_create(&FormaBoxConfig {
            padding: Some(FormaPadding::xy(6.0, 4.0)),
            spacing: Some(forma_spacing(5.0)),
            rounding: Some(forma_rounding(8.0)),
            clip: Some(forma_bool(true)),
            ..Default::default()
        })
        .expect("forma_box_create");
    let g = b.box_get().expect("forma_box_get");
    assert_eq!(g.padding, Some(FormaPadding::xy(6.0, 4.0)));
    assert_eq!(g.spacing, Some(forma_spacing(5.0)));
    assert_eq!(g.rounding, Some(forma_rounding(8.0)));
    assert_eq!(g.clip, Some(forma_bool(true)));

    let sl = w
        .slider_create(
            &FormaSliderConfig {
                min: Some(forma_float(2.0)),
                max: Some(forma_float(9.0)),
                value: Some(forma_float(4.5)),
                step: Some(forma_float(0.5)),
                ..Default::default()
            },
            None::<fn(Widget, f32)>,
        )
        .expect("forma_slider_create");
    let sg = sl.slider_get().expect("forma_slider_get");
    assert_eq!(sg.value, Some(forma_float(4.5)));
    assert_eq!(sg.min, Some(forma_float(2.0)));
    assert_eq!(sg.max, Some(forma_float(9.0)));
}

/// Частично установленные ограничения: заданное поле читается, unset-поля
/// остаются unset (ядро хранит set-флаги, forma_widget_get_constraints).
#[test]
fn constraints_partial_readback() {
    let w = win("dom-constraints");
    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(b.set_constraints(&FormaConstraints {
        min_width: Some(forma_metric(64.0)),
        max_width: None,
        min_height: None,
        max_height: None,
    }).is_ok());
    let c = b.get_constraints().expect("forma_widget_get_constraints");
    assert_eq!(c.min_width, Some(forma_metric(64.0)));
    assert_eq!(c.max_width, None, "unset-ограничение не читается как ноль");
    assert_eq!(c.min_height, None);
}

/// Позиция по осям независима: `Unset` читается `None`, `Center` хранит долю
/// области привязки (forma_types.h:315).
#[test]
fn pos_unset_and_center_roundtrip() {
    let w = win("dom-pos");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    let kid = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(root.add(&kid).is_ok());
    assert!(kid.set_position(FormaPos::Unset, FormaPos::Px(12.0)).is_ok());
    let (x, y) = kid.get_position().expect("forma_widget_get_position");
    assert_eq!(x, FormaPos::Unset, "Unset-ось читается Unset (set=false ядра)");
    assert_eq!(y, FormaPos::Px(12.0));
    assert!(kid.set_position(FormaPos::Center(0.25), FormaPos::Unset).is_ok());
    let (x, y) = kid.get_position().unwrap();
    assert_eq!(x, FormaPos::Center(0.25), "Center сохраняет долю");
    assert_eq!(y, FormaPos::Unset, "сброс одной оси не трогает прошлое значение второй");
}

/// `FormaBorder` (A1.3): поля независимы (forma_button.c:287-288,377) и
/// ведут себя как «свойство отсутствует = не трогать»: unset-цвет не читается
/// как чёрный, а обновление одного поля сохраняет ранее заданное другое.
#[test]
fn border_partial_fields_survive_roundtrip() {
    let w = win("dom-border");
    let b = w
        .button_create(
            &FormaButtonConfig {
                border: Some(forma_border(None, Some(forma_metric(2.5)))),
                ..Default::default()
            },
        )
        .expect("forma_button_create");
    let bd = b.button_get().expect("forma_button_get").border.expect("border прочитан");
    assert_eq!(bd.color, None, "unset-цвет не читается как чёрный");
    assert_eq!(bd.width, Some(forma_metric(2.5)));

    assert!(b.button_set(
        &FormaButtonConfig {
            border: Some(forma_border(Some(FormaColor::from([200u8, 120, 60, 255])), None)),
            ..Default::default()
        },
    ).is_ok());
    let bd = b.button_get().unwrap().border.expect("border");
    assert_eq!(bd.width, Some(forma_metric(2.5)), "unset-ширина не сбрасывает заданное значение");
    let c = bd.color.expect("цвет прочитан");
    let want = FormaColor::from([200u8, 120, 60, 255]);
    assert!(
        [(c.r - want.r), (c.g - want.g), (c.b - want.b), (c.a - want.a)]
            .iter()
            .all(|d| d.abs() < 1e-6),
        "цвет прошёл через ядро искажённым: {c:?} != {want:?}"
    );
}

/// Три состояния выделения Spinner (A3.2): `Index` читается индексом, явный
/// `None` — сброс, отсутствие свойства в конфиге — «не трогать».
#[test]
fn spinner_selection_tri_state() {
    let w = win("dom-spinner");
    let sp = w
        .spinner_create(
            &FormaSpinnerConfig {
                values: Some(vec!["Alpha".into(), "Beta".into(), "Gamma".into()]),
                selected: FormaSpinnerSelection::Index(1),
                ..Default::default()
            },
        )
        .expect("forma_spinner_create");
    let g = sp.spinner_get().expect("forma_spinner_get");
    assert_eq!(g.selected, FormaSpinnerSelection::Index(1));

    // «Не трогать» (свойство Unset) сохраняет выделение.
    assert!(sp.spinner_set(
        &FormaSpinnerConfig { width: Some(FormaSize::fixed(120.0)), ..Default::default() },
    ).is_ok());
    assert_eq!(sp.spinner_get().unwrap().selected, FormaSpinnerSelection::Index(1));

    // Явный сброс выделения (None как значение, forma_spinner.c:330).
    assert!(sp.spinner_set(
        &FormaSpinnerConfig { selected: FormaSpinnerSelection::None, ..Default::default() },
    ).is_ok());
    assert_eq!(sp.spinner_get().unwrap().selected, FormaSpinnerSelection::None);

    // Валидный индекс принимается; вне диапазона ядро отклоняет (c:334).
    assert!(sp.spinner_set(
        &FormaSpinnerConfig { selected: FormaSpinnerSelection::Index(2), ..Default::default() },
    ).is_ok());
    assert_eq!(sp.spinner_get().unwrap().selected, FormaSpinnerSelection::Index(2));
    assert!(
        sp.spinner_set(
            &FormaSpinnerConfig { selected: FormaSpinnerSelection::Index(9), ..Default::default() },
        ).is_err(),
        "индекс вне диапазона обязан отклоняться"
    );
}

/// Регион изображения (A5.1): значения 0..1 читаются без искажений, источник
/// читается тем же ресурсом ядра (A5.2).
#[test]
fn image_region_and_source_roundtrip() {
    let w = win("dom-image");
    let probe = std::env::temp_dir().join("forma_domain_probe.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let img = FormaImage::load(&w, probe.to_str().expect("temp-путь не UTF-8"))
        .expect("forma_image_load");
    assert_eq!((img.get_width(), img.get_height()), (6, 4), "декодер дал точные размеры");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    let badge = w
        .image_create(&FormaImageConfig {
            source: Some(img.clone()),
            width: Some(FormaSize::fixed(64.0)),
            height: Some(FormaSize::fixed(64.0)),
            region: Some(forma_image_region(0.25, 0.5, 0.5, 0.25)),
            ..Default::default()
        })
        .expect("forma_image_create");
    let g = badge.image_get().expect("forma_image_get");
    assert_eq!(
        g.region,
        Some(forma_image_region(0.25, 0.5, 0.5, 0.25)),
        "нормализация (forma_image.c:96-100) не искажает значения 0..1"
    );
    let src = g.source.expect("источник читается из forma_image_get");
    assert!(src.same_as(&img), "readback источника — тот же ресурс ядра");
}

/// Маска диапазонов Unicode (A10.2): константы `FORMA_FONT_RANGE_*` доступны
/// из корня SDK и принимаются `load_ranges`.
#[test]
fn font_ranges_mask_loads() {
    let mut w = win("dom-ranges");
    let fonts = fonts_dir();
    let f = match FormaFont::load_ranges(
        &w,
        &format!("{fonts}/sharetech.otf"),
        16.0,
        FormaFontRange::LATIN | FormaFontRange::CYRILLIC,
    ) {
        Ok(f) => f,
        Err(FormaError::Create) => {
            eprintln!("[skip] нет шрифтов в {fonts} (FORMA_FONTS_DIR)");
            return;
        }
        Err(e) => panic!("forma_font_load_ranges: {e:?}"),
    };
    assert!(w.set_font(&f).is_ok(), "шрифт с усечённым покрытием принимается окном");
}

/// Вес виджета (A10.5): дефолт ядра 1.0 (forma_widget.c:127), set/get —
/// простой float без слояного дефолта. Мёртвый дескриптор зеркалит C
/// `forma_widget_get_weight(NULL)` → 1.0 (forma_widget.c:705).
#[test]
fn weight_default_one_and_set_get() {
    let w = win("dom-weight");
    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!((b.get_weight() - 1.0).abs() < 1e-6, "дефолт веса ядра 1.0");
    assert!(b.set_weight(2.5).is_ok());
    assert!((b.get_weight() - 2.5).abs() < 1e-6);
    drop(w);
    assert!((b.get_weight() - 1.0).abs() < 1e-6, "мёртвый дескриптор: C NULL→1, не 0.0");
}

/// Поиск виджета по ядерному id (A10.6): `forma_widget_resolve` NULL → `None`.
#[test]
fn widget_by_id_resolves() {
    let w = win("dom-byid");
    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&b).is_ok());
    let got = w.widget_by_id(b.get_id()).expect("свой корень резолвится по id");
    assert_eq!(got.get_id(), b.get_id());
    assert!(w.widget_by_id(0x7fff_0000_0000).is_none(), "чужой id — None");
}

/// Шрифт как ресурс (A8.1): set → get возвращает тот же ресурс; сброс NULL
/// (`forma_widget.h:273`) возвращает виджет к default-шрифту окна.
#[test]
fn font_set_get_and_null_reset() {
    let mut w = win("dom-font");
    let fonts = fonts_dir();
    let f = match FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0) {
        Ok(f) => f,
        Err(FormaError::Create) => {
            eprintln!("[skip] нет шрифтов в {fonts} (FORMA_FONTS_DIR)");
            return;
        }
        Err(e) => panic!("forma_font_load: {e:?}"),
    };
    assert!(w.set_font(&f).is_ok());
    let got = w.get_font().expect("окно возвращает шрифт");
    assert!(got.same_as(&f), "readback — тот же ресурс ядра");

    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(b.set_font(&f).is_ok());
    assert!(b.has_own_font());
    let wg = b.get_font().expect("виджет возвращает шрифт");
    assert!(wg.same_as(&f));

    assert!(b.set_font(None::<&FormaFont>).is_ok(), "сброс к default-шрифту");
    assert!(!b.has_own_font(), "после NULL у виджета своего шрифта нет");
    assert!(b.get_font().is_none(), "дескриптора после сброса нет");
    assert!(w.get_font().map(|g| g.same_as(&f)).unwrap_or(false), "шрифт окна не задет сбросом виджета");
}

/// Один неявный путь на сущность (A1.2): From-конверсии доменов.
#[test]
fn domain_conversions_single_path() {
    assert_eq!(FormaMetric::from(12.0), forma_metric(12.0));
    assert_eq!(FormaRounding::from(3.0), forma_rounding(3.0));
    assert_eq!(FormaBool::from(true), forma_bool(true));
    assert_eq!(FormaPadding::from(7.0), FormaPadding::padding(7.0));
    assert_eq!(FormaSpacing::from(2.0), forma_spacing(2.0));
    assert_eq!(FormaSpinnerSelection::from(3usize), FormaSpinnerSelection::Index(3));
    assert!((FormaDuration::ms(700.0).seconds - 0.7).abs() < 1e-9);
    assert_eq!(FormaDuration::sec(0.7), FormaDuration::ms(700.0));
}
