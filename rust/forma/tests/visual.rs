//! Пиксельная приёмка безопасного слоя на живом ядре (замечание 5).
//!
//! Проверенное здесь же контрактное основание, ради которого переписан файл:
//! гейт traversal/отрисовки/swap в ядре стоит по флагу `window->hidden`
//! (`forma_window.c:1035-1044`), а он у корневого окна при создании равен false
//! (`forma_window_create` флаг не пишет; true ставят только `forma_window_hide`
//! и спутники при создании — `forma_window.c:482`, `:1512`). Нативная скрытость
//! поверхности на этот гейт не влияет. Значит визуальная приёмка не обязана
//! поднимать окно: `render()` + `glReadPixels` дают настоящий кадр, и прогон не
//! перехватывает фокус (стенд линкует `forma_test_shared` — окна с
//! `SDL_WINDOW_HIDDEN | SDL_WINDOW_NOT_FOCUSABLE`, см. `.cargo/config.toml`).
//! Ранние «чёрные» проверки были следствием не скрытости, а отсутствия
//! вызова `render()` до readback: кадр снимается только после рендера.
//!
//! Отрицательный контроль того же гейта — `explicit_hide_withholds_traversal`:
//! явный `hide()` действительно гасит отрисовку, и это отдельный контракт,
//! а не состояние «окно не на переднем плане».

mod common;

use common as px;
use forma::prelude::*;

/// Ширина окна стенда: одинакова во всех тестах, чтобы числа приёмки были
/// сопоставимы с замером 2026-12-25 (420x320, тот же набор виджетов: фон
/// `#181a22`, кнопка `#2878ff`, полоса `#787a8c`).
const WIN_W: i32 = 420;
const WIN_H: i32 = 320;

fn tree() -> Tree {
    Tree::new(
        FuiBox::new()
            .name("root")
            .direction(FormaDirection::Vertical)
            .padding(16.0)
            .spacing(8.0)
            // Явное преобразование hex-строки: `TryFrom<&str> for FormaColor`.
            .background(FormaColor::try_from("#181a22").unwrap())
            .add(FuiLabel::new().name("title").text("Andromeda").font_size(24.0))
            .add(
                FuiButton::new()
                    .name("connect")
                    .text("Connect")
                    .width(FormaSize::fill())
                    .background([40u8, 120, 255]),
            )
            // Сепаратор и слайдер по контракту LAY-33 (`forma_separator.c:58-66`):
            // собственный размер равен толщине, длину задаёт пользователь.
            .add(
                FuiSeparator::new()
                    .name("sep")
                    .width(FormaSize::fill())
                    .height(9.0)
                    .color([120u8, 122, 140]),
            )
            .add(FuiSlider::new().name("slider").width(FormaSize::fill()).height(22.0).value(0.4)),
    )
}

/// То же дерево, но с заливкой кнопки другим цветом: маркер «перерисовано после
/// hide()» в тесте гейта. Имена другие: прежнее дерево живёт (ядро создаёт новое
/// до замены старого, `forma_ui.c:1232-1330`), поэтому повторить его имена —
/// легитимный отказ `name_occupied`, а не намерение теста.
fn tree_repainted() -> Tree {
    Tree::new(
        FuiBox::new()
            .name("root_b")
            .direction(FormaDirection::Vertical)
            .padding(16.0)
            .spacing(8.0)
            .background(FormaColor::try_from("#181a22").unwrap())
            .add(
                FuiButton::new()
                    .name("connect_b")
                    .text("Connect")
                    .width(FormaSize::fill())
                    .background([0u8, 255, 120]),
            ),
    )
}

/// Окно с собранным деревом и несколькими кадрами, но **без** `show()`: кадр
/// считается, surface существует, фокус не перехватывается.
fn built_window() -> FormaWindow {
    let mut w = FormaWindowConfig { title: "forma-sdk-visual".into(), width: WIN_W, height: WIN_H, ..Default::default() }
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let f = FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 18.0).expect("forma_font_load");
    assert!(w.set_font(&f).is_ok(), "forma_window_set_font");

    // Порядок как в C: шрифт окна -> сборка (font_size без шрифта ядро отклоняет).
    w.ui_build(tree()).expect("forma_ui_build");
    for _ in 0..px::SETTLE_FRAMES {
        w.invalidate();
        w.render();
        let _ = w.wait_event(1);
    }
    w
}

fn frames(w: &mut FormaWindow, n: usize, ms: u32) {
    for _ in 0..n {
        w.invalidate();
        w.render();
        let _ = w.wait_event(ms);
    }
}

fn save(tag: &str, shot: &px::Shot) -> String {
    // Каталог вне дерева исходников и вне рабочего каталога запуска: путь вшит
    // из CARGO_MANIFEST_DIR, `build/` игнорируется Git.
    let dir = std::env::var("FORMA_ARTIFACT_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../build/rust-gates/artifacts")
            .to_string()
    });
    let _ = std::fs::create_dir_all(&dir);
    let path = format!("{dir}/{tag}.bmp");
    shot.write_bmp(&path).unwrap_or_else(|e| panic!("не удалось записать {path}: {e}"));
    path
}

/// Основной контракт: кадр не показанного окна содержит ожидаемые цвета.
/// После `show()` raster обязан остаться тем же — скрытость поверхности пиксели
/// не меняет (инвариант, записанный в `platform/sdl3.c:1117-1121`).
#[test]
fn unshown_window_paints_expected_colors() {
    let mut w = built_window();
    let shot = px::grab();
    let path = save("sdk_visual_unshown", &shot);
    let (ver, renderer) = px::gl_identity();
    println!(
        "[visual] {}x{} GL '{}' / '{}', снимок: {path}",
        shot.w, shot.h, ver, renderer
    );

    assert!(!shot.is_empty(), "непустой области нет — кадр не отрисован");
    // 100% масштаб при 420x320; на HiDPI-стенде экстент кратен логическому
    // размеру, и проверить это можно только по readback: публичного запроса
    // пиксельного размера/масштаба у ядра нет.
    assert!(
        shot.w >= WIN_W as usize && shot.h >= WIN_H as usize,
        "область кадра {}x{} меньше логического окна {WIN_W}x{WIN_H}",
        shot.w,
        shot.h
    );

    let black = shot.black_fraction();
    assert!(black < 0.02, "кадр на {:.1}% чёрный — кадр не отрендерен", black * 100.0);

    let bg = px::Rgb::hex("181a22");
    let bg_px = shot.hits(bg, 2);
    assert!(
        bg_px * 100 / shot.len() >= 20,
        "фон окна занимает {} px из {} — дерево не отрисовано",
        bg_px,
        shot.len()
    );

    let blue = px::Rgb::hex("2878ff");
    let blue_px = shot.hits(blue, 3);
    assert!(blue_px > 5_000, "заливка кнопки `#2878ff`: {} px (ожидалось > 5000)", blue_px);

    let band = px::Rgb::hex("787a8c");
    let band_px = shot.hits(band, 6);
    assert!(band_px > 300, "полоса сепаратора `#787a8c`: {} px (ожидалось > 300)", band_px);

    // Цвет текста — не выдуманный: метка без явного стиля рисуется дефолтом
    // вилки `NK_COLOR_TEXT = 175,175,175` (includes/nuklear/nuklear.h:14848),
    // т.е. `#afafaf`; замер по полосе метки даёт ровно его (190 px точно + AA-рампа).
    let text = px::Rgb::hex("afafaf");
    let text_px = shot.hits(text, 8);
    assert!(text_px > 100, "пиксели текста метки: {} px (шрифт не применился?)", text_px);

    let btn = w.find_widget("connect").expect("кнопка");
    let b = btn.get_bounds().expect("bounds на окне после render()");
    assert!(b.width > 380.0, "Fill-кнопка уже client-области: {}", b.width);

    // Та же сцена на показанном окне: побайтово тот же raster.
    w.show();
    frames(&mut w, px::SETTLE_FRAMES, 16);
    let shown = px::grab();
    let d = px::diff_pixels(&shot, &shown, 0);
    println!("[visual] после show(): {}x{}, отличий от скрытого кадра: {d}", shown.w, shown.h);
    save("sdk_visual_shown", &shown);
    assert_eq!(d, 0, "показ окна изменил raster — инвариант скрытого рендера нарушен");
}

/// Отрицательный контроль того же гейта: явный `hide()` останавливает
/// traversal/отрисовку/swap, и пересборка дерева на экране не появляется.
#[test]
fn explicit_hide_withholds_traversal() {
    let mut w = built_window();
    let before = px::grab();
    assert!(before.hits(px::Rgb::hex("2878ff"), 3) > 5_000, "базовый кадр не готов");

    w.hide();
    assert!(w.is_hidden(), "forma_window_is_hidden не отразила hide()");
    // Синтетическая замена: кнопка становится зелёной. Пока гейт активен, этого
    // цвета на readback быть не должно.
    w.ui_build(tree_repainted()).expect("пересборка на скрытом окне");
    frames(&mut w, px::SETTLE_FRAMES, 1);
    let hidden = px::grab();
    let green = hidden.hits(px::Rgb::hex("00ff78"), 3);
    println!("[visual] скрыто явным hide(): зелёных пикселей {green} из {}", hidden.len());
    save("sdk_visual_hidden", &hidden);
    assert_eq!(green, 0, "скрытое hide() окно перерисовалось — гейт traversal не работает");

    w.show();
    assert!(!w.is_hidden());
    frames(&mut w, px::SETTLE_FRAMES, 16);
    let after = px::grab();
    let green = after.hits(px::Rgb::hex("00ff78"), 3);
    println!("[visual] после show(): зелёных пикселей {green}");
    save("sdk_visual_after_show", &after);
    assert!(green > 5_000, "после show() новая сборка не отрисована ({green} px)");
}
