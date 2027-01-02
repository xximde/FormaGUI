//! Семантика сбросов и владения (A2/A4/A8/A9): `None` слоя = NULL ядра;
//! «свойство отсутствует» = «не трогать»; пустой список = явная очистка;
//! отказ конфига без обязательных полей; уничтожение ресурса идемпотентно.
//!
//! Прогон по живому ядру на скрытом окне (гейт — явный `forma_window_hide`,
//! `forma_window.c:1035`), кадры не показываются.

use forma::prelude::*;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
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

/// `set_name(None)`/`set_tooltip(None)` = сброс (forma_widget.c: name_clear,
/// free+NULL), а не «не менять»: после сброса имени у виджета его нет.
#[test]
fn name_and_tooltip_none_clear() {
    let w = win("null-name");
    let b = w.box_create(&FormaBoxConfig::default()).expect("forma_box_create");
    assert!(b.set_name(Some("node_a")).is_ok());
    assert_eq!(b.get_name().as_deref().and_then(|s| s.to_str().ok()), Some("node_a"));
    assert!(b.set_name(None).is_ok(), "NULL ядра = сброс, вызов успешен");
    assert!(b.get_name().is_none(), "имя очищено, а не сохранено");
    assert!(b.set_tooltip(Some("hint")).is_ok());
    assert!(b.set_tooltip(None).is_ok());
}

/// `set_root(None)` = очистка корня окна (forma_window.c:1349: NULL — снять и
/// вернуть true); после сброса `forma_window_get_root` пуст.
#[test]
fn set_root_none_clears() {
    let w = win("null-root");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    assert!(w.get_root().is_some());
    assert!(w.set_root(None::<&Widget>).is_ok());
    assert!(w.get_root().is_none(), "корень снят");
}

/// Панель: `set_anchor(None)`/`set_placement_area(None)` = отвязка
/// (forma_popup.c:282-288, SONUS D15); обратная установка на закрытой панели
/// легальна — sync коротко замыкается на true без overlay.
#[test]
fn popup_anchor_and_area_none_detach() {
    let mut w = win("null-popup");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    let mut p = w.popup_create(&FormaPopupConfig::default()).expect("forma_popup_create");
    assert!(p.set_anchor(&root).is_ok());
    assert!(p.set_anchor(None::<&Widget>).is_ok(), "NULL отвязывает");
    assert!(p.set_placement_area(&root).is_ok());
    assert!(p.set_placement_area(None::<&Widget>).is_ok(), "NULL снимает область");
}

/// Обработчики: повторная регистрация и сброс `None` (NULL ядра) без крушения.
#[test]
fn handler_none_reset_and_reregister() {
    let w = win("null-handler");
    let btn = w
        .button_create(&FormaButtonConfig::default())
        .expect("forma_button_create");
    assert!(btn.button_set_on_click(Some(|_w| {})).is_ok());
    assert!(btn.button_set_on_click(None::<fn(Widget)>).is_ok(), "сброс обработчика");
    assert!(btn.button_set_on_click(Some(|_w| {})).is_ok(), "повторная регистрация");

    let sp = w
        .spinner_create(&FormaSpinnerConfig::default())
        .expect("forma_spinner_create");
    assert!(sp.spinner_set_on_select(None::<fn(Widget, usize, &std::ffi::CStr)>).is_ok());
    assert!(sp.spinner_set_on_select(Some(|_w, _i: usize, _s: &std::ffi::CStr| {})).is_ok());
}

/// Эффекты (A4.1): список ставится и читается; конфиг без свойства «не трогает»;
/// пустой список — явная очистка (`Some(vec![])` на readback).
#[test]
fn effects_absent_keeps_empty_clears() {
    let w = win("null-effects");
    let b = w
        .box_create(&FormaBoxConfig {
            effects: Some(vec![forma_effect_gauss_backdrop(4.0)]),
            ..Default::default()
        })
        .expect("forma_box_create");
    let g = b.box_get().expect("forma_box_get");
    assert_eq!(g.effects.as_ref().map(Vec::len), Some(1));

    assert!(b.box_set(
        &FormaBoxConfig { width: Some(FormaSize::fixed(24.0)), ..Default::default() }
    ).is_ok());
    let g = b.box_get().unwrap();
    assert_eq!(g.effects.as_ref().map(Vec::len), Some(1), "свойство отсутствует — не трогать");

    assert!(b.box_set(
        &FormaBoxConfig { effects: Some(Vec::new()), ..Default::default() }
    ).is_ok());
    let g = b.box_get().unwrap();
    assert_eq!(g.effects, Some(Vec::new()), "пустой список = явная очистка");
}

/// Спутник без размеров отвергается (forma_window.c:27 config_valid: width<=0
/// недопустим) — отказ приходит как `Err`, а не паника слоя.
#[test]
fn floatwin_without_size_rejected() {
    let mut w = win("null-floatwin");
    assert!(
        w.floatwin_create(&FormaFloatWinConfig { window: FormaWindowConfig::default(), ..Default::default() }).is_err(),
        "конфиг без width/height ядро отклоняет"
    );
}

/// Явное уничтожение изображения (A8.3/A8.4): после `destroy` ресурс погашен
/// (is_alive false, размеры 0), повторный `destroy` идемпотентен, падение
/// дескрипторов-клонов после уничтожения не двойно освобождает ресурс.
#[test]
fn image_destroy_lifecycle() {
    let w = win("null-image");
    let probe = std::env::temp_dir().join("forma_null_probe.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let img = FormaImage::load(&w, probe.to_str().expect("temp-путь не UTF-8"))
        .expect("forma_image_load");
    assert!(img.is_alive());
    assert_eq!((img.get_width(), img.get_height()), (6, 4));

    let clone = img.clone();
    img.destroy().expect("forma_image_destroy");
    assert!(!img.is_alive(), "после destroy ресурс погашен");
    assert_eq!((img.get_width(), img.get_height()), (0, 0), "погашенный дескриптор читает нули");
    img.destroy().expect("повторный destroy идемпотентен");
    drop(clone);
    drop(img);
}

/// A8: ядро отказывает в уничтожении изображения с чужого потока
/// (`FORMA_THREAD_REJECT`, forma_image.c:185), дескриптор остаётся живым,
/// повтор на UI-потоке успешен. Ядро вызывается напрямую через `raw::image`
/// (только internals): слой в чужой поток не переносим (`FormaImage` не
/// `Send`), отказ доказывается на самом ядре.
#[cfg(feature = "internals")]
#[test]
fn image_destroy_foreign_thread_is_refused_and_retry_succeeds() {
    let w = win("null-img-thread");
    let probe = std::env::temp_dir().join("forma_null_thread_probe.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let img = FormaImage::load(&w, probe.to_str().expect("temp-путь не UTF-8"))
        .expect("forma_image_load");
    let ptr = forma::raw::image(&img) as usize;
    assert_ne!(ptr, 0, "сырой указатель живого изображения нулевой");

    let refused = std::thread::scope(|s| {
        s.spawn(move || unsafe { forma_sys::forma_image_destroy(ptr as *mut _) })
            .join()
            .expect("join чужого потока")
    });
    assert!(!refused, "ядро обязано отказать в уничтожении с чужого потока");
    assert!(img.is_alive(), "отказ инвалидовал дескриптор");
    assert_eq!((img.get_width(), img.get_height()), (6, 4));

    img.destroy().expect("повторное уничтожение на UI-потоке");
    assert!(!img.is_alive());
    assert_eq!((img.get_width(), img.get_height()), (0, 0));
}

/// A8/A10.1: живые клоны ресурсов переживают окно только как мёртвые
/// дескрипторы. Ядро освобождает все изображения окна при его уничтожении
/// (`forma_image_destroy_all`, forma_window.c:287); слой помечает дескрипторы
/// мёртвыми ДО этого (`sweep_window` из `FormaWindow::drop`), поэтому `Drop`
/// клонов после смерти окна не вызывает `forma_image_destroy` на
/// освобождённой памяти (UAF).
#[test]
fn image_and_font_clones_die_with_window() {
    let probe = std::env::temp_dir().join("forma_null_sweep.png");
    std::fs::write(&probe, &PNG).expect("запись probe.png");
    let img = {
        let w = win("null-sweep");
        let i = FormaImage::load(&w, probe.to_str().expect("temp-путь не UTF-8"))
            .expect("forma_image_load");
        let c = i.clone();
        drop(w);
        assert!(!c.is_alive(), "клон изображения жив после смерти окна");
        assert_eq!((c.get_width(), c.get_height()), (0, 0), "погашенный дескриптор обязан читать нули");
        c
    };
    drop(img); // погашенный дескриптор: Raw::drop не вызывает forma_image_destroy
}

/// A9 (таксономия отказов): сеттер по мёртвому дескриптору виджета —
/// `Err` (`Stale`), а не паника и не `bool`; отказавшая фабрика — `Err`.
/// Имена узлов — по ядерной грамматике (`forma_widget_name_valid`): `-`
/// недопустим, сборка даёт ERR_CREATE.
#[test]
fn error_taxonomy_stale_setter_and_failed_factory() {
    let mut w = win("null-taxonomy");
    w.ui_build(Tree::new(
        FuiBox::new()
            .name("tax_root")
            .add(FuiLabel::new().name("tax_label").text("x")),
    ))
    .expect("сборка");
    w.render();
    let lbl = w.find_widget("tax_label").expect("tax_label");
    w.ui_build(Tree::new(FuiBox::new().name("tax_root2"))).expect("замена дерева");
    w.render();
    assert!(!lbl.is_alive(), "дескриптор обязан быть мёртв после замены дерева");
    assert!(
        lbl.label_set(&FormaLabelConfig { text: Some("y".into()), ..Default::default() }).is_err(),
        "сеттер по мёртвому дескриптору прошёл"
    );
    assert!(
        FormaImage::load(&w, "no/such/dir/missing-taxonomy.png").is_err(),
        "фабрика загрузки приняла несуществующий файл"
    );
}
