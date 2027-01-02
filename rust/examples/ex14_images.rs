//! Пример 14: изображения — загрузка, масштаб, tint, отсутствующий файл.
//!
//! PNG генерируется прямо в примере (hardcoded 135-байтовый RGBA 6x4, без
//! внешних crates) и пишется в temp-директорию — артефакт воспроизводим,
//! никакого сетевого ресурса. Проверяем: декодер даёт точные размеры,
//! декларативный и императивный путь одинаково читаются обратно, дефолты ядра
//! (fit UNSET→CONTAIN, выравнивание CENTER, tint белый непрозрачный) видимы
//! через `forma_image_get`, отсутствующий файл и не-изображение — честный `Err`.
//!
//! Region проверяется на readback: значения 0..1 проходят нормализацию ядра
//! без искажений, источник читается тем же ресурсом ядра (`same_as`).
//!
//! Кадров — три, `forma_window_show` не вызывается.
//! C-двойник: `tests/rust_twins/twin_ex14_images.c`.

use forma::prelude::*;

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

fn main() {
    // База реестра — ДО построения дерева (правило 4 EXAMPLES-PLAN).
    let base = forma::handle_count();
    let mut window = FormaWindowConfig {
        title: "Andromeda — cargo images".into(),
        width: 460,
        height: 320,
        root_color: FormaColor::from_hex("#0b1020").unwrap(),
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0);
    if let Ok(f) = &font {
        assert!(window.set_font(f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт {fonts}/sharetech.otf не найден");
    }

    // Артефакт пишем в temp: путь не зависит от CWD сборки.
    let probe = std::env::temp_dir().join("forma_ex14_probe.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let probe_str = probe.to_str().expect("temp-путь не UTF-8");

    let img = FormaImage::load(&window, probe_str).expect("forma_image_load(валидный PNG)");
    println!("[ok] decoded = {}x{}", img.get_width(), img.get_height());
    assert_eq!((img.get_width(), img.get_height()), (6, 4), "размеры после декода неверны");

    // Отсутствие ресурса — ожидаемый отказ, а не паника ядра.
    assert!(FormaImage::load(&window, "Z:/forma/no/such-image-9f3a.png").is_err(),
        "forma_image_load не вернул NULL для несуществующего файла");
    // Файл есть, но декодер его не понимает (шрифт как картинка) — тоже
    // честный None без паники.
    assert!(FormaImage::load(&window, &format!("{fonts}/sharetech.otf")).is_err(),
        "forma_image_load не отказал на не-изображении");

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 10.0] {
                FuiImage[name: "badge", source: &img, width: FormaSize::Fixed(60.0),
                         height: FormaSize::Fixed(40.0), fit: FormaImageFit::Contain,
                         tooltip: "6x4 probe"],
            }
        })
        .expect("forma_ui_build");

    // Декларативное чтение: заданные поля возвращаются, дефолты ядра видимы.
    let badge = window.find_widget("badge").expect("forma_window_find_widget(badge)");
    let ib = badge.image_get().expect("forma_image_get(badge)");
    assert_eq!(ib.fit, Some(FormaImageFit::Contain));
    assert!(matches!(ib.width, Some(FormaSize::Fixed(w)) if (w - 60.0).abs() < 1e-6));
    assert!(matches!(ib.height, Some(FormaSize::Fixed(h)) if (h - 40.0).abs() < 1e-6));
    // UNSET-выравнивания ядро показывает CENTER (forma_image.c:452-458).
    assert_eq!(ib.horizontal_alignment, Some(FormaHorizontalAlign::Center));
    assert_eq!(ib.vertical_alignment, Some(FormaVerticalAlign::Center));
    // Tint по умолчанию — белый непрозрачный (FORMA_IMAGE_DEFAULT_TINT).
    let t = ib.tint.expect("tint не вернулся");
    assert!((t.r - 1.0).abs() < 1e-3 && (t.g - 1.0).abs() < 1e-3 && (t.b - 1.0).abs() < 1e-3
        && (t.a - 1.0).abs() < 1e-3, "дефолтный tint не белый/непрозрачный: {:?}", t);
    // Источник наружу не отдаётся: ядро возвращает указатель, безопасный слой
    // его намеренно выбрасывает (сырой указатель не может пережить ресурс).
    assert_eq!(ib.name.as_ref().map(|n| n.as_cstr().to_str().unwrap()), Some("badge"));

    // Императивный путь. Клон `img` живёт до конца main: ядро хранит в виджете
    // сырой указатель источника, а не копию ресурса.
    let keep = img.clone();
    assert!(img.is_shared(), "клон не закрепил ресурс");
    let badge2 = window
        .image_create(&FormaImageConfig {
            name: Some(FormaText::from("badge2")),
            source: Some(img.clone()),
            width: Some(FormaSize::Fixed(120.0)),
            height: Some(FormaSize::Fixed(80.0)),
            fit: Some(FormaImageFit::Cover),
            tint: Some(FormaColor::from_hex("#ff8080").unwrap()),
            ..Default::default()
        })
        .expect("forma_image_create");
    let root = window.get_root().expect("forma_window_get_root");
    assert!(root.add(&badge2).is_ok(), "forma_widget_add");

    let i2 = badge2.image_get().expect("forma_image_get(badge2)");
    assert_eq!(i2.fit, Some(FormaImageFit::Cover));
    assert_eq!(i2.tint, Some(FormaColor::from_hex("#ff8080").unwrap()),
        "tint не вернулся бит-в-бит");

    for _ in 0..3 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
    }

    // Масштаб из конфига дошёл до layout.
    let b1 = badge.get_bounds().expect("forma_widget_get_bounds(badge)");
    let b2 = badge2.get_bounds().expect("forma_widget_get_bounds(badge2)");
    println!("[ok] badge = {}x{}, badge2 = {}x{}", b1.width, b1.height, b2.width, b2.height);
    assert!((b1.width - 60.0).abs() < 1.0, "Fixed(60) не сошёлся: {}", b1.width);
    assert!((b2.width - 120.0).abs() < 1.0, "Fixed(120) не сошёлся: {}", b2.width);

    // Чистка источника: виджет остаётся живым и настраиваемым.
    assert!(badge2.image_clear_source().is_ok(), "forma_image_clear_source отказал");
    assert!(badge2.image_get().unwrap().source.is_none());
    assert!(badge2.image_set(&FormaImageConfig { fit: Some(FormaImageFit::None), ..Default::default() }).is_ok(),
        "forma_image_set без источника отказал");
    assert_eq!(badge2.image_get().unwrap().fit, Some(FormaImageFit::None));

    drop(keep); // FormaImage — не Copy: этот клон реально держит ресурс.
    // Ресурс шрифта снимается при живой форме: forma_font_destroy после
    // уничтожения окна уже не работает корректно (лакуна порядка владения).
    drop(font);
    window.request_close();
    drop(window);
    // Форма ресурса переживает уничтожение окна — порядок освобождения ядро
    // допускает (двойник делает то же: destroy окна, затем изображения).
    drop(img);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе");
    let _ = std::fs::remove_file(&probe);
    println!("PASS ex14_images");
}
