//! Визуальная приёмка эквивалентности C-API и безопасного слоя.
//!
//! Метод взят из `tests/vqlab` ядра, а не изобретён заново: кадр читается из
//! привязанного GL-контекста после `forma_window_render` и сверяется побитово
//! (`tests/vqlab/src/capture.h:10-19`, `scene_forma.c:1327-1333` — 4 settle-кадра).
//! Никаких платформенных скриншотных API (PrintWindow/BitBlt/DWM) — требование
//! кроссплатформенности. Окна скрытые и без фокуса
//! (`SDL_WINDOW_HIDDEN | SDL_WINDOW_NOT_FOCUSABLE` в стенде
//! `platform/sdl3.c:1117-1127`), мышь не перехватывается.
//!
//! Что именно сравнивается — путь **построения**:
//!  * **imperative** — пословный эквивалент C-последовательности
//!    `forma_<вид>_create` → `forma_widget_add` → `forma_window_set_root`;
//!  * **declarative** — `Tree`/`Fui*`-билдеры поверх `forma_ui_build` (тот же путь,
//!    которым работает `ui!`).
//!
//! Изменения состояния после построения (`set_dimensions`, `*_set`,
//! `recycler_set_count`, `set_position`, `set_rounding`) обе сборки выполняют
//! одними и теми же методами `Widget`: у ядра нет декларативного аналога для них,
//! и тест честно фиксирует это, а не изображает две разные реализации. Проверяемое
//! утверждение: одинаковая конфигурация, собранная двумя способами, даёт
//! **побитово одинаковый кадр** — то есть слой не принимает ни одного
//! графического решения сам и не меняет семантику графики или layout ради
//! прохождения проверок. При расхождении падает тест, сцена не меняется.
//!
//! Метод пристыкован `guard_*`-тестами ниже: они требуют, чтобы readback был
//! живым и различающим (одинаковая конфигурация даёт идентичный кадр, разная —
//! обязан различаться). Иначе равенство двух чёрных кадров выглядело бы
//! «успехом», и проверка замыкалась бы сама на себе.
//!
//! Кадр — bounding box непустой области (`common::grab`), потому что публичного
//! запроса пиксельного размера или масштаба окна у ядра нет (`forma_window.h` даёт
//! только логический размер из конфига). Это зафиксированный разрыв публичного
//! API: побайтовое сравнение идёт по bounding box, а не по фиксированному размеру.

mod common;

use common as px;
use forma::prelude::*;

const W: i32 = 520;
const H: i32 = 340;

// --- палитра: одни и те же значения в обеих сборках -------------------------

fn bg() -> FormaColor {
    FormaColor::from([24u8, 26, 34])
}
fn band(i: usize) -> FormaColor {
    FormaColor::from([[38u8, 42, 56], [52, 74, 110], [90, 60, 120], [40, 120, 255]][i % 4])
}
fn accent() -> FormaColor {
    FormaColor::from([40u8, 120, 255])
}
fn ink() -> FormaColor {
    FormaColor::from([190u8, 200, 220])
}

// --- кар bbwork --------------------------------------------------------------

fn open(tag: &str, width: i32, height: i32) -> FormaWindow {
    let mut w = FormaWindowConfig { title: tag.into(), width: width, height: height, root_color: bg(), ..Default::default() }
        .create()
        .expect("forma_window_create");
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 18.0).expect("forma_font_load");
    assert!(w.set_font(&font).is_ok(), "forma_window_set_font");
    w
}

fn shoot(w: &mut FormaWindow, frames: usize) -> px::Shot {
    for _ in 0..frames {
        w.invalidate();
        w.render();
        let _ = w.wait_event(1);
    }
    px::grab()
}

/// Pump с явным invalidate спутника в каждом кадре. Dirty-gate кадра
/// спутника (`forma_window.c:1009`) пропускает traversal/swap чистого
/// спутника — контекст последнего нарисованного окна остаётся у владельца,
/// и readback снимает 520x340 корня вместо содержимого спутника. Без
/// явного invalidate спутник перерисовывается лишь при ambient-вводе
/// (P12: `frame_had_input` заново открывает traversal, `forma_window.c:997`),
/// то есть приёмка зависела бы от положения мыши пользователя.
fn shoot_satellite(s: &mut FormaWindow, w: &mut FormaWindow, frames: usize) -> px::Shot {
    for _ in 0..frames {
        s.invalidate();
        w.invalidate();
        w.render();
        let _ = w.wait_event(1);
    }
    px::grab()
}

fn save(tag: &str, shot: &px::Shot) {
    let dir = std::env::var("FORMA_ARTIFACT_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../build/rust-gates/artifacts/vqlab-parity")
            .to_string()
    });
    let _ = std::fs::create_dir_all(&dir);
    let _ = shot.write_bmp(&format!("{dir}/{tag}.bmp"));
}

/// Побитовое сравнение двух кадров с протокольной строкой и артефактами.
fn compare(dim: &str, label: &str, a: &px::Shot, b: &px::Shot) {
    save(&format!("{dim}-{label}-imperative"), a);
    save(&format!("{dim}-{label}-declarative"), b);
    // Живость кадров: иначе побитовое равенство двух пустых буферов стало бы
    // ложным PASS (тот же критерий, что у анти-вакуумной защиты в C-стенде).
    assert!(
        a.len() > 1000 && b.len() > 1000,
        "{dim}/{label}: кадр обрезан до {}x{}/{}x{}",
        a.w, a.h, b.w, b.h
    );
    assert!(
        a.black_fraction() < 0.9 && b.black_fraction() < 0.9,
        "{dim}/{label}: кадр почти полностью чёрный — кадр не отрисован ({} / {})",
        a.black_fraction(),
        b.black_fraction()
    );
    assert_eq!((a.w, a.h), (b.w, b.h), "{dim}/{label}: размер кадра различается");
    let d = px::diff_pixels(a, b, 0);
    println!("[parity] {dim}::{label}: {}x{}, отличающихся пикселей {d}", a.w, a.h);
    assert_eq!(d, 0, "{dim}/{label}: кадры C-API и безопасного слоя различаются");
}

/// Одна размерность: `steps` состояний, каждое собирается заново в своей паре окон.
fn parity(
    dim: &str,
    steps: &[&str],
    imperative: impl Fn(&mut FormaWindow, usize) -> px::Shot,
    declarative: impl Fn(&mut FormaWindow, usize) -> px::Shot,
) {
    let mut seen: Vec<(&str, px::Shot)> = Vec::new();
    for (i, label) in steps.iter().enumerate() {
        let a = {
            let mut w = open(&format!("pv-{dim}-{i}-c"), W, H);
            imperative(&mut w, i)
        };
        let b = {
            let mut w = open(&format!("pv-{dim}-{i}-d"), W, H);
            declarative(&mut w, i)
        };
        compare(dim, label, &a, &b);
        // Анти-вакуумность размерности: равенство двух кадров, которые никогда
        // не могли различаться (шаг не меняет сцену), паритет не доказывает.
        for (prev, shot) in seen.iter() {
            assert!(
                (shot.w, shot.h) != (a.w, a.h) || px::diff_pixels(shot, &a, 0) != 0,
                "{dim}: шаги {prev} и {label} дали побитово одинаковый кадр — шаг не проверяет ничего"
            );
        }
        seen.push((label, a));
    }
    println!("[parity] {dim}: {} шагов — PASS", steps.len());
}

// --- 1. Геометрия -----------------------------------------------------------

#[test]
fn dim_01_geometry() {
    parity(
        "01_geometry",
        &["fixed", "fill_auto"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(12.0)),
                    spacing: Some(forma_spacing(6.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let sizes = if step == 0 {
                [(200.0f32, 40.0f32), (320.0, 24.0), (120.0, 60.0)]
            } else {
                [(200.0f32, 40.0f32), (320.0, 0.0), (0.0, 0.0)]
            };
            for (i, (cw, ch)) in sizes.iter().enumerate() {
                let b = w
                    .box_create(&FormaBoxConfig {
                        width: Some(if *cw == 0.0 { FormaSize::fill() } else { FormaSize::fixed(*cw) }),
                        height: Some(if *ch == 0.0 { FormaSize::auto() } else { FormaSize::fixed(*ch) }),
                        background: Some(band(i)),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                assert!(root.add(&b).is_ok(), "forma_widget_add отказал");
            }
            assert!(w.set_root(&root).is_ok(), "forma_window_set_root отказал");
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let sizes = if step == 0 {
                [(200.0f32, 40.0f32), (320.0, 24.0), (120.0, 60.0)]
            } else {
                [(200.0f32, 40.0f32), (320.0, 0.0), (0.0, 0.0)]
            };
            let mut root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(12.0)
                .spacing(6.0)
                .background(bg());
            for (i, (cw, ch)) in sizes.iter().enumerate() {
                root = root.add(
                    FuiBox::new()
                        .width(if *cw == 0.0 { FormaSize::fill() } else { FormaSize::fixed(*cw) })
                        .height(if *ch == 0.0 { FormaSize::auto() } else { FormaSize::fixed(*ch) })
                        .background(band(i)),
                );
            }
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 2. Layout --------------------------------------------------------------

#[test]
fn dim_02_layout() {
    parity(
        "02_layout",
        &["vertical_start", "horizontal_center", "horizontal_spacebetween"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(if step == 0 { FormaDirection::Vertical } else { FormaDirection::Horizontal }),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::trbl(10.0, 14.0, 8.0, 4.0)),
                    spacing: Some(forma_spacing(9.0)),
                    justify: Some(match step {
                        0 => FormaJustify::Start,
                        1 => FormaJustify::Center,
                        _ => FormaJustify::SpaceBetween,
                    }),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            for i in 0..4usize {
                let b = w
                    .box_create(&FormaBoxConfig {
                        // Ширина по оси расталкивания — фиксированная у всех детей:
                        // fill-ребёнок забирает весь свободный остаток, и justify
                        // (Center/SpaceBetween) не получает пространства для
                        // распределения — шаги совпали бы побитово.
                        width: Some(FormaSize::fixed(90.0)),
                        height: Some(if i == 2 { FormaSize::fixed(48.0) } else { FormaSize::fill() }),
                        min_width: Some(forma_metric(40.0)),
                        max_width: Some(forma_metric(220.0)),
                        min_height: Some(forma_metric(16.0)),
                        background: Some(band(i)),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                assert!(root.add(&b).is_ok());
            }
            assert!(w.set_root(&root).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let mut root = FuiBox::new()
                .direction(if step == 0 { FormaDirection::Vertical } else { FormaDirection::Horizontal })
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(FormaPadding::trbl(10.0, 14.0, 8.0, 4.0))
                .spacing(9.0)
                .justify(match step {
                    0 => FormaJustify::Start,
                    1 => FormaJustify::Center,
                    _ => FormaJustify::SpaceBetween,
                })
                .background(bg());
            for i in 0..4usize {
                root = root.add(
                    FuiBox::new()
                        .width(90.0)
                        .height(if i == 2 { FormaSize::fixed(48.0) } else { FormaSize::fill() })
                        .min_width(40.0)
                        .max_width(220.0)
                        .min_height(16.0)
                        .background(band(i)),
                );
            }
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 3. Цвета ---------------------------------------------------------------

#[test]
fn dim_03_colors() {
    parity(
        "03_colors",
        &["opaque", "alpha", "transparent_host"],
        |w, step| {
            let base = if step == 0 {
                FormaColor::from([200u8, 60, 60])
            } else if step == 1 {
                FormaColor::from([200u8, 60, 60, 150])
            } else {
                FormaColor::from([200u8, 60, 60, 40])
            };
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(16.0)),
                    spacing: Some(forma_spacing(12.0)),
                    background: Some(if step == 2 { FormaColor::transparent() } else { bg() }),
                    ..Default::default()
                })
                .expect("forma_box_create");
            for i in 0..3usize {
                let b = w
                    .box_create(&FormaBoxConfig {
                        width: Some(FormaSize::fixed(220.0)),
                        height: Some(FormaSize::fixed(54.0)),
                        background: Some(if i == 1 { FormaColor::transparent() } else { base }),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                let inner = w
                    .box_create(&FormaBoxConfig {
                        width: Some(FormaSize::fixed(120.0)),
                        height: Some(FormaSize::fixed(30.0)),
                        background: Some(if step == 0 { accent() } else { FormaColor::from([40u8, 120, 255, 90]) }),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                assert!(b.add(&inner).is_ok());
                assert!(root.add(&b).is_ok());
            }
            assert!(w.set_root(&root).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let base = if step == 0 {
                FormaColor::from([200u8, 60, 60])
            } else if step == 1 {
                FormaColor::from([200u8, 60, 60, 150])
            } else {
                FormaColor::from([200u8, 60, 60, 40])
            };
            let mut root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(16.0)
                .spacing(12.0)
                .background(if step == 2 { FormaColor::transparent() } else { bg() });
            for i in 0..3usize {
                root = root.add(
                    FuiBox::new()
                        .width(220.0)
                        .height(54.0)
                        .background(if i == 1 { FormaColor::transparent() } else { base })
                        .add(FuiBox::new().width(120.0).height(30.0).background(
                            if step == 0 { accent() } else { FormaColor::from([40u8, 120, 255, 90]) },
                        )),
                );
            }
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 4. Текст ---------------------------------------------------------------

#[test]
fn dim_04_text() {
    let texts = ["Label latin", "Лейбл кириллица", "Смешанный mixed 123", ""];
    parity(
        "04_text",
        &["clip", "ellipsis", "wrap"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(14.0)),
                    spacing: Some(forma_spacing(7.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            for t in texts {
                let l = w
                    .label_create(&FormaLabelConfig {
                        text: Some(t.into()),
                        width: Some(if step == 0 { FormaSize::fill() } else { FormaSize::fixed(96.0) }),
                        height: Some(if step == 2 { FormaSize::auto() } else { FormaSize::fixed(34.0) }),
                        text_color: Some(ink()),
                        horizontal_alignment: Some(FormaHorizontalAlign::Left),
                        vertical_alignment: Some(FormaVerticalAlign::Center),
                        overflow: Some(match step {
                            0 => FormaTextOverflow::Clip,
                            1 => FormaTextOverflow::Ellipsis,
                            _ => FormaTextOverflow::Wrap,
                        }),
                        ..Default::default()
                    })
                    .expect("forma_label_create");
                assert!(root.add(&l).is_ok());
            }
            assert!(w.set_root(&root).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let mut root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(14.0)
                .spacing(7.0)
                .background(bg());
            for t in texts {
                root = root.add(
                    FuiLabel::new()
                        .text(t)
                        .width(if step == 0 { FormaSize::fill() } else { FormaSize::fixed(96.0) })
                        .height(if step == 2 { FormaSize::auto() } else { FormaSize::fixed(34.0) })
                        .text_color(ink())
                        .horizontal_alignment(FormaHorizontalAlign::Left)
                        .vertical_alignment(FormaVerticalAlign::Center)
                        .overflow(match step {
                            0 => FormaTextOverflow::Clip,
                            1 => FormaTextOverflow::Ellipsis,
                            _ => FormaTextOverflow::Wrap,
                        }),
                );
            }
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 5. Скругления ----------------------------------------------------------

#[test]
fn dim_05_rounding() {
    parity(
        "05_rounding",
        &["radii", "radius_larger_than_box"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(16.0)),
                    spacing: Some(forma_spacing(10.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let radii = if step == 0 { [0.0f32, 4.0, 12.0, 26.0] } else { [200.0f32, 26.0, 4.0, 0.0] };
            for (i, r) in radii.iter().enumerate() {
                let b = w
                    .box_create(&FormaBoxConfig {
                        width: Some(FormaSize::fixed(240.0)),
                        height: Some(FormaSize::fixed(44.0)),
                        background: Some(band(i)),
                        rounding: Some(forma_rounding(*r)),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                assert!(root.add(&b).is_ok());
            }
            let btn = w
                .button_create(
                    &FormaButtonConfig {
                        text: Some("Rounded".into()),
                        width: Some(FormaSize::fixed(160.0)),
                        height: Some(FormaSize::fixed(38.0)),
                        rounding: Some(forma_rounding(19.0)),
                        ..Default::default()
                    },
                )
                .expect("forma_button_create");
            assert!(root.add(&btn).is_ok());
            assert!(w.set_root(&root).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let radii = if step == 0 { [0.0f32, 4.0, 12.0, 26.0] } else { [200.0f32, 26.0, 4.0, 0.0] };
            let mut root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(16.0)
                .spacing(10.0)
                .background(bg());
            for (i, r) in radii.iter().enumerate() {
                root = root.add(
                    FuiBox::new().width(240.0).height(44.0).background(band(i)).rounding(*r),
                );
            }
            root = root.add(
                FuiButton::new().text("Rounded").width(160.0).height(38.0).rounding(19.0),
            );
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 6. Границы -------------------------------------------------------------

#[test]
fn dim_06_borders() {
    parity(
        "06_borders",
        &["button_borders", "input_borders"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(16.0)),
                    spacing: Some(forma_spacing(10.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            if step == 0 {
                for (i, bw) in [0.0f32, 1.0, 3.0, 6.0].iter().enumerate() {
                    let b = w
                        .button_create(
                            &FormaButtonConfig {
                                text: Some(format!("border {bw}").into()),
                                width: Some(FormaSize::fixed(220.0)),
                                height: Some(FormaSize::fixed(40.0)),
                                border: Some(forma_border(Some(accent()), Some(forma_metric(*bw)))),
                                rounding: Some(forma_rounding(8.0)),
                                ..Default::default()
                            },
                        )
                        .expect("forma_button_create");
                    assert!(root.add(&b).is_ok());
                    let _ = i;
                }
            } else {
                for bw in [1.0f32, 2.0, 5.0] {
                    let inp = w
                        .input_create(
                            &FormaInputConfig {
                                text: Some(format!("w{bw}").into()),
                                width: Some(FormaSize::fixed(220.0)),
                                height: Some(FormaSize::fixed(34.0)),
                                border: Some(forma_border(
                                    Some(FormaColor::from([220u8, 150, 40])),
                                    Some(forma_metric(bw)),
                                )),
                                rounding: Some(forma_rounding(6.0)),
                                ..Default::default()
                            },
                        )
                        .expect("forma_input_create");
                    assert!(root.add(&inp).is_ok());
                }
            }
            assert!(w.set_root(&root).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let mut root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(16.0)
                .spacing(10.0)
                .background(bg());
            if step == 0 {
                for bw in [0.0f32, 1.0, 3.0, 6.0] {
                    root = root.add(
                        FuiButton::new()
                            .text(format!("border {bw}"))
                            .width(220.0)
                            .height(40.0)
                            .border(forma_border(Some(accent()), Some(forma_metric(bw))))
                            .rounding(8.0),
                    );
                }
            } else {
                for bw in [1.0f32, 2.0, 5.0] {
                    root = root.add(
                        FuiInput::new()
                            .text(format!("w{bw}"))
                            .width(220.0)
                            .height(34.0)
                            .border(forma_border(
                                Some(FormaColor::from([220u8, 150, 40])),
                                Some(forma_metric(bw)),
                            ))
                            .rounding(6.0),
                    );
                }
            }
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 7. Clipping ------------------------------------------------------------

/// Проверка измеряемости самого флага, а не только паритета путей. Замер стенда
/// (артефакты `07_clipping-*`, протокольные строки `[parity] 07_clipping::step*`):
/// ребёнок, выступающий за границу контейнера, за неё не рисуется ни при
/// `clip=false`, ни при `clip=true` — прямоугольная обрезка по группе контейнера
/// происходит независимо от флага. Флаг меняет кадр только тогда, когда у
/// контейнера есть скругление: `clip=true` режет детей по rounded-области
/// (`forma_box.h:58-65`), `clip=false` — оставляет их в прямоугольном слоте.
/// Поэтому шаги идут так: прямоугольник без скругления → скругление без clip →
/// скругление с clip, и все три кадра попарно различны (гейт побитовой
/// различимости шагов внутри `parity`).
///
/// Контейнер — FloatLayout: в flow-контейнере переполнение ребёнка в кадре тоже
/// не появляется, а абсолютные координаты дают выступ гарантированно.
#[test]
fn dim_07_clipping() {
    parity(
        "07_clipping",
        &["rect", "rounded_no_clip", "rounded_clip"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(18.0)),
                    spacing: Some(forma_spacing(8.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let outer = w
                .float_create(&FormaFloatConfig {
                    width: Some(FormaSize::fixed(220.0)),
                    height: Some(FormaSize::fixed(110.0)),
                    background: Some(band(1)),
                    // step 0 — прямоугольник; step 1 — скругление без clip;
                    // step 2 — скругление с clip.
                    clip: Some(forma_bool(step != 1)),
                    rounding: Some(if step == 0 { forma_rounding(0.0) } else { forma_rounding(18.0) }),
                    ..Default::default()
                })
                .expect("forma_float_create");
            // Ребёнок начинается в левом верхнем углу формы и заведомо больше неё:
            // выступает и за скруглённый угол, и за прямоугольный край.
            let kid = w
                .box_create(&FormaBoxConfig {
                    width: Some(FormaSize::fixed(320.0)),
                    height: Some(FormaSize::fixed(40.0)),
                    background: Some(band(3)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            assert!(outer.add(&kid).is_ok());
            assert!(kid.set_position(FormaPos::Px(0.0), FormaPos::Px(0.0)).is_ok(), "forma_widget_set_position");
            let second = w
                .box_create(&FormaBoxConfig {
                    width: Some(FormaSize::fixed(70.0)),
                    height: Some(FormaSize::fixed(160.0)),
                    background: Some(band(2)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            assert!(outer.add(&second).is_ok());
            assert!(second.set_position(FormaPos::Px(140.0), FormaPos::Px(30.0)).is_ok());
            assert!(root.add(&outer).is_ok());
            assert!(w.set_root(&root).is_ok());
            let shot = shoot(w, px::SETTLE_FRAMES);
            let (ob, kb) = (outer.get_bounds().expect("bounds outer"), kid.get_bounds().expect("bounds kid"));
            // (152,20) — угол формы внутри её прямоугольника, но вне дуги
            // скругления: band3 там = ребёнок не обрезан по округлой области;
            // фон окна = обрезан. (400,50) — точка за правым краем формы: band3 там
            // означало бы, что прямоугольная обрезка не действует.
            let (corner, beyond) = (shot.pixel(152, 20), shot.pixel(400, 50));
            println!(
                "[parity] 07_clipping::step{step}: outer {}x{}@({},{}) kid {}x{}@({},{}) угол=({},{},{}) за краем=({},{},{})",
                ob.width,
                ob.height,
                ob.x,
                ob.y,
                kb.width,
                kb.height,
                kb.x,
                kb.y,
                corner.r,
                corner.g,
                corner.b,
                beyond.r,
                beyond.g,
                beyond.b
            );
            shot
        },
        |w, step| {
            let root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(18.0)
                .spacing(8.0)
                .background(bg())
                .add(
                    FuiFloat::new()
                        .width(220.0)
                        .height(110.0)
                        .background(band(1))
                        .clip(step != 1)
                        .rounding(if step == 0 { 0.0 } else { 18.0 })
                        .add(FuiBox::new().width(320.0).height(40.0).background(band(3)).pos_x(0.0).pos_y(0.0))
                        .add(FuiBox::new().width(70.0).height(160.0).background(band(2)).pos_x(140.0).pos_y(30.0)),
                );
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 8. Вложенные контейнеры ------------------------------------------------

#[test]
fn dim_08_nested() {
    parity(
        "08_nested",
        &["depth_4", "depth_7"],
        |w, step| {
            let depth = if step == 0 { 4 } else { 7 };
            let mut current: Option<Widget> = None;
            let mut top: Option<Widget> = None;
            for d in 0..depth {
                let b = w
                    .box_create(&FormaBoxConfig {
                        direction: Some(if d % 2 == 0 { FormaDirection::Vertical } else { FormaDirection::Horizontal }),
                        width: Some(if d == 0 { FormaSize::fill() } else { FormaSize::auto() }),
                        height: Some(if d == 0 { FormaSize::fill() } else { FormaSize::fixed(200.0 - (d as f32 * 22.0)) }),
                        padding: Some(FormaPadding::xy(6.0 + d as f32, 4.0 + d as f32)),
                        spacing: Some(forma_spacing(5.0)),
                        background: Some(if d == 0 { bg() } else { band(d) }),
                        rounding: Some(if d % 3 == 0 { forma_rounding(6.0) } else { forma_rounding(0.0) }),
                        name: Some(format!("n{d}").into()),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                if let Some(prev) = current {
                    assert!(prev.add(&b).is_ok(), "forma_widget_add уровня {d} отказал");
                } else {
                    top = Some(b);
                }
                current = Some(b);
            }
            // Лист — тоже Box (не Label): у разных видов в одном дереве нет
            // общего рекурсивного типа, а складка декларативной сборки идёт по
            // FuiBox. Текст покрыт размерностью 04.
            let leaf = w
                .box_create(&FormaBoxConfig {
                    width: Some(FormaSize::fixed(120.0)),
                    height: Some(FormaSize::fixed(26.0)),
                    background: Some(band(depth)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            assert!(current.unwrap().add(&leaf).is_ok());
            assert!(w.set_root(&top.unwrap()).is_ok());
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let depth = if step == 0 { 4 } else { 7 };
            let mut node = FuiBox::new()
                .width(120.0)
                .height(26.0)
                .background(band(depth));
            for d in (0..depth).rev() {
                node = FuiBox::new()
                    .direction(if d % 2 == 0 { FormaDirection::Vertical } else { FormaDirection::Horizontal })
                    .width(if d == 0 { FormaSize::fill() } else { FormaSize::auto() })
                    .height(if d == 0 { FormaSize::fill() } else { FormaSize::fixed(200.0 - (d as f32 * 22.0)) })
                    .padding(FormaPadding::xy(6.0 + d as f32, 4.0 + d as f32))
                    .spacing(5.0)
                    .background(if d == 0 { bg() } else { band(d) })
                    .rounding(if d % 3 == 0 { 6.0 } else { 0.0 })
                    .name(format!("n{d}"))
                    .add(node);
            }
            w.ui_build(Tree::new(node)).expect("forma_ui_build");
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 9. Popup ---------------------------------------------------------------

#[test]
fn dim_09_popup() {
    let cfg = || FormaPopupConfig { background: FormaColor::from([44u8, 48, 62]), rounding: forma_rounding(6.0), ..Default::default() };
    parity(
        "09_popup",
        &["popup_bounds", "popup_anchored"],
        |w, step| {
            // Якорь — виджет дерева владельца: обе сборки привязываются к нему.
            let holder = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(20.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let anchor = w
                .box_create(&FormaBoxConfig {
                    name: Some("anchor".into()),
                    width: Some(FormaSize::fixed(120.0)),
                    height: Some(FormaSize::fixed(28.0)),
                    background: Some(band(2)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            assert!(holder.add(&anchor).is_ok());
            assert!(w.set_root(&holder).is_ok());
            shoot(w, 2);
            // C-путь: forma_popup_create + forma_widget_add в контент-хост.
            // Форма содержимого та же, что в декларативном дереве: один Box с
            // тремя детьми (у `forma_ui_popup` корень дерева вешается на хост).
            let mut p = w.popup_create(&cfg()).expect("forma_popup_create");
            {
                let host = p.get_content().expect("контент-хост");
                let card = w
                    .box_create(&FormaBoxConfig {
                        direction: Some(FormaDirection::Vertical),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                for t in ["One", "Two"] {
                    let l = w
                        .label_create(&FormaLabelConfig {
                            text: Some(t.into()),
                            height: Some(FormaSize::fixed(26.0)),
                            text_color: Some(ink()),
                            ..Default::default()
                        })
                        .expect("forma_label_create");
                    assert!(card.add(&l).is_ok(), "popup add отказал");
                }
                let b = w
                    .button_create(
                        &FormaButtonConfig {
                            text: Some("Ok".into()),
                            width: Some(FormaSize::fixed(90.0)),
                            ..Default::default()
                        },
                    )
                    .expect("forma_button_create");
                assert!(card.add(&b).is_ok());
                assert!(host.add(&card).is_ok(), "popup add корня отказал");
            }
            // Панель без границ не открывается (форма := ядро); задаём их явно.
            let anchor = if step == 1 { Some(w.find_widget("anchor").expect("anchor")) } else { None };
            {
                assert!(p.set_bounds(40.0, 60.0, 180.0, 130.0).is_ok(), "forma_popup_set_bounds");
                if let Some(a) = anchor {
                    assert!(p.set_anchor(&a).is_ok(), "forma_popup_set_anchor отказал");
                }
                assert!(p.open().is_ok(), "forma_popup_open отказал");
                assert!(p.is_open());
            }
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let holder = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(20.0)
                .background(bg())
                .add(FuiBox::new().name("anchor").width(120.0).height(28.0).background(band(2)));
            w.ui_build(Tree::new(holder)).expect("forma_ui_build");
            shoot(w, 2);
            let mut p = w
                .ui_popup(
                    cfg(),
                    Tree::new(
                        FuiBox::new()
                            .direction(FormaDirection::Vertical)
                            .add(FuiLabel::new().text("One").height(26.0).text_color(ink()))
                            .add(FuiLabel::new().text("Two").height(26.0).text_color(ink()))
                            .add(FuiButton::new().text("Ok").width(90.0)),
                    ),
                )
                .expect("forma_ui_popup");
            let anchor = if step == 1 { Some(w.find_widget("anchor").expect("anchor")) } else { None };
            {
                assert!(p.set_bounds(40.0, 60.0, 180.0, 130.0).is_ok(), "forma_popup_set_bounds");
                if let Some(a) = anchor {
                    assert!(p.set_anchor(&a).is_ok(), "forma_popup_set_anchor отказал");
                }
                assert!(p.open().is_ok(), "forma_popup_open отказал");
            }
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- 10. Floating windows ---------------------------------------------------

#[test]
fn dim_10_floatwin() {
    let fcfg = || {
        FormaFloatWinConfig { window: FormaWindowConfig { title: "pv-sat".into(), width: 240, height: 150, root_color: FormaColor::from([30u8, 34, 46]), ..Default::default() }, ..Default::default() }
    };
    parity(
        "10_floatwin",
        &["sized", "after_set_size"],
        |w, step| {
            // C-путь: forma_floatwin_create + forma_window_set_root спутника.
            let mut s = w.floatwin_create(&fcfg()).expect("forma_floatwin_create");
            {
                assert!(s.floatwin_set_size(240, 150).is_ok(), "forma_floatwin_set_size");
                assert!(s.floatwin_set_position(FormaPos::Px(20.0), FormaPos::Px(30.0)).is_ok(), "forma_floatwin_set_position");
                let root = s
                    .box_create(&FormaBoxConfig {
                        direction: Some(FormaDirection::Vertical),
                        width: Some(FormaSize::fill()),
                        height: Some(FormaSize::fill()),
                        padding: Some(FormaPadding::padding(10.0)),
                        spacing: Some(forma_spacing(6.0)),
                        background: Some(FormaColor::from([30u8, 34, 46])),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                let l = s
                    .label_create(&FormaLabelConfig {
                        text: Some("satellite".into()),
                        text_color: Some(ink()),
                        ..Default::default()
                    })
                    .expect("forma_label_create");
                assert!(root.add(&l).is_ok());
                let b = s
                    .button_create(&FormaButtonConfig { text: Some("Go".into()), ..Default::default() })
                    .expect("forma_button_create");
                assert!(root.add(&b).is_ok());
                assert!(s.set_root(&root).is_ok(), "forma_window_set_root спутника отказал");
                if step == 1 {
                    assert!(s.floatwin_set_size(200, 120).is_ok(), "forma_floatwin_set_size (resize)");
                }
                s.show();
            }
            // Кадры спутника рисует каскад владельца: у `forma_window_render` для
            // floatwin есть гейт по номеру цикла (`forma_window.c:908-913`), который
            // молча отбрасывает отдельный `render()` спутника в том же цикле, поэтому
            // время двигает основное окно (`:919-934` — sync_visible, геометрия,
            // `forma_window_frame(sat)`), а readback снимается сразу после него:
            // контекст последнего нарисованного окна остаётся текущим.
            shoot_satellite(&mut s, w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let mut s = w
                .ui_floatwin(
                    fcfg(),
                    Tree::new(
                        FuiBox::new()
                            .direction(FormaDirection::Vertical)
                            .width(FormaSize::fill())
                            .height(FormaSize::fill())
                            .padding(10.0)
                            .spacing(6.0)
                            .background(FormaColor::from([30u8, 34, 46]))
                            .add(FuiLabel::new().text("satellite").text_color(ink()))
                            .add(FuiButton::new().text("Go")),
                    ),
                )
                .expect("forma_ui_floatwin");
            {
                assert!(s.floatwin_set_size(240, 150).is_ok(), "forma_floatwin_set_size");
                assert!(s.floatwin_set_position(FormaPos::Px(20.0), FormaPos::Px(30.0)).is_ok(), "forma_floatwin_set_position");
                if step == 1 {
                    assert!(s.floatwin_set_size(200, 120).is_ok(), "forma_floatwin_set_size (resize)");
                }
                s.show();
            }
            shoot_satellite(&mut s, w, px::SETTLE_FRAMES)
        },
    );
}

// --- 11. Динамическое изменение размеров ------------------------------------

#[test]
fn dim_11_sizes() {
    // Размер ОС-окна менять нечем: публичного API ресайза у ядра нет
    // (`forma_window.h`: 31 прототип, ни одного SetSize), а `SDL_SetWindowSize`
    // из стенда недоступен — SDL3 статически внутри DLL, импорта SDL в
    // `proto/libs` нет; maximize/restore активируют окно (нарушение «не
    // перехватывать фокус»). Размерность покрыта тем, что ядро даёт: разные
    // размеры окна при построении, адаптивный layout (PERCENT) и явное изменение
    // размера виджета в рантайме.
    //
    // `FormaSize::PERCENT` — доля области родителя, а не процент: 0.30 = 30%
    // (`forma_types.h:156-158`, домен-кап 1000.0 = 100000% у сеттера, LAY-39 в
    // `forma_validate_internal.h:39-43`). Значение `30.0` ядро принимает как
    // законный ввод и раскладывает ребёнка на 30× доступной высоты, то есть за
    // пределы видимой области; кадр при этом не меняется, и шаг размерности
    // выродился бы в сравнение двух одинаковых кадров. Первый прогон это и
    // показал (bounds y=9500 при окне 340), поэтому здесь использована доля.
    let steps = [("win_520x340", 520i32, 340i32, false), ("win_392x254", 392, 254, false), ("widget_set_dimensions", 520, 340, true)];
    let mut seen: Vec<(&str, px::Shot)> = Vec::new();
    for (label, sw, sh, grow) in steps.iter() {
        let a = {
            let mut w = open(&format!("pv-11-{label}-c"), *sw, *sh);
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(12.0)),
                    spacing: Some(forma_spacing(8.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let band1 = w
                .box_create(&FormaBoxConfig {
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::percent(0.30)),
                    background: Some(band(1)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let g = w
                .box_create(&FormaBoxConfig {
                    name: Some("grow".into()),
                    width: Some(FormaSize::fixed(140.0)),
                    height: Some(FormaSize::fixed(50.0)),
                    background: Some(band(3)),
                    ..Default::default()
                })
                .expect("forma_box_create");
            assert!(root.add(&band1).is_ok());
            assert!(root.add(&g).is_ok());
            assert!(w.set_root(&root).is_ok());
            shoot(&mut w, px::SETTLE_FRAMES);
            let before = g.get_bounds().expect("forma_widget_get_bounds до сеттера");
            if *grow {
                assert!(g.set_dimensions(FormaDimensions::new(300.0, 90.0)).is_ok(), "forma_widget_set_dimensions");
            }
            let shot = shoot(&mut w, 2);
            if *grow {
                // Геометрия перечитывается после кадра: `forma_widget_get_bounds`
                // отдаёт прямоугольник последнего кадра, а не мгновенный результат
                // мутации (`handle.rs:476-482`).
                let after = g.get_bounds().expect("forma_widget_get_bounds после сеттера");
                println!(
                    "[parity] 11_sizes::set_dimensions: геометрия {}x{} -> {}x{}",
                    before.width, before.height, after.width, after.height
                );
                assert!(
                    (after.width - before.width).abs() > 0.5 || (after.height - before.height).abs() > 0.5,
                    "сеттер вернул true, но геометрия кадра не изменилась: было {}x{}, стало {}x{}",
                    before.width,
                    before.height,
                    after.width,
                    after.height
                );
            }
            shot
        };
        let b = {
            let mut w = open(&format!("pv-11-{label}-d"), *sw, *sh);
            let root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(12.0)
                .spacing(8.0)
                .background(bg())
                .add(FuiBox::new().width(FormaSize::fill()).height(FormaSize::percent(0.30)).background(band(1)))
                .add(FuiBox::new().name("grow").width(140.0).height(50.0).background(band(3)));
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            shoot(&mut w, px::SETTLE_FRAMES);
            let g = w.find_widget("grow").expect("grow");
            let before = g.get_bounds().expect("forma_widget_get_bounds до сеттера");
            if *grow {
                assert!(g.set_dimensions(FormaDimensions::new(300.0, 90.0)).is_ok(), "forma_widget_set_dimensions");
            }
            let shot = shoot(&mut w, 2);
            if *grow {
                let after = g.get_bounds().expect("forma_widget_get_bounds после сеттера");
                println!(
                    "[parity] 11_sizes::set_dimensions (декларативный дескриптор): геометрия {}x{} -> {}x{}",
                    before.width, before.height, after.width, after.height
                );
                assert!(
                    (after.width - before.width).abs() > 0.5 || (after.height - before.height).abs() > 0.5,
                    "сеттер вернул true, но геометрия кадра не изменилась: было {}x{}, стало {}x{}",
                    before.width,
                    before.height,
                    after.width,
                    after.height
                );
            }
            shot
        };
        compare("11_sizes", label, &a, &b);
        for (prev, shot) in seen.iter() {
            assert!(
                (shot.w, shot.h) != (a.w, a.h) || px::diff_pixels(shot, &a, 0) != 0,
                "11_sizes: шаги {prev} и {label} дали побитово одинаковый кадр — шаг не проверяет ничего"
            );
        }
        seen.push((label, a));
    }
    println!("[parity] 11_sizes: {} шагов — PASS", steps.len());
}

// --- 12. Повторное построение компонентов -----------------------------------

#[test]
fn dim_12_rebuild() {
    // Шаг i = (i+1)-я пересборка содержимого одного и того же окна: проверяется,
    // что повторное построение тем же путём не оставляет пиксельных следов
    // (фон, порядок обхода, остатки прежнего дерева).
    parity(
        "12_rebuild",
        &["rebuild_1", "rebuild_2", "rebuild_4"],
        |w, step| {
            let mut shot = px::Shot { w: 0, h: 0, rgb: Vec::new() };
            for r in 0..=(step + 1) {
                let root = w
                    .box_create(&FormaBoxConfig {
                        direction: Some(FormaDirection::Vertical),
                        width: Some(FormaSize::fill()),
                        height: Some(FormaSize::fill()),
                        padding: Some(FormaPadding::padding(12.0)),
                        spacing: Some(forma_spacing(6.0)),
                        background: Some(bg()),
                        ..Default::default()
                    })
                    .expect("forma_box_create");
                for i in 0..(3 + r) {
                    let b = w
                        .box_create(&FormaBoxConfig {
                            width: Some(FormaSize::fixed(200.0)),
                            height: Some(FormaSize::fixed(30.0)),
                            background: Some(band(i)),
                            rounding: Some(forma_rounding(4.0)),
                            ..Default::default()
                        })
                        .expect("forma_box_create");
                    assert!(root.add(&b).is_ok());
                }
                assert!(w.set_root(&root).is_ok(), "пересборка set_root отказала");
                shot = shoot(w, 2);
            }
            shot
        },
        |w, step| {
            let mut shot = px::Shot { w: 0, h: 0, rgb: Vec::new() };
            for r in 0..=(step + 1) {
                let mut root = FuiBox::new()
                    .direction(FormaDirection::Vertical)
                    .width(FormaSize::fill())
                    .height(FormaSize::fill())
                    .padding(12.0)
                    .spacing(6.0)
                    .background(bg());
                for i in 0..(3 + r) {
                    root = root.add(FuiBox::new().width(200.0).height(30.0).background(band(i)).rounding(4.0));
                }
                w.ui_build(Tree::new(root)).expect("пересборка forma_ui_build");
                shot = shoot(w, 2);
            }
            shot
        },
    );
}

// --- 13. Состояния виджетов и взаимодействие --------------------------------

#[test]
fn dim_13_states() {
    parity(
        "13_states",
        &["rest", "checked_and_value", "disabled_and_focus"],
        |w, step| {
            let root = w
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Vertical),
                    width: Some(FormaSize::fill()),
                    height: Some(FormaSize::fill()),
                    padding: Some(FormaPadding::padding(14.0)),
                    spacing: Some(forma_spacing(9.0)),
                    background: Some(bg()),
                    ..Default::default()
                })
                .expect("forma_box_create");
            let btn = w
                .button_create(
                    &FormaButtonConfig {
                        name: Some("btn".into()),
                        text: Some("Press".into()),
                        width: Some(FormaSize::fixed(180.0)),
                        height: Some(FormaSize::fixed(38.0)),
                        hover_background: Some(FormaColor::from([70u8, 110, 200])),
                        active_background: Some(FormaColor::from([30u8, 70, 160])),
                        disabled: Some(forma_bool(step == 2)),
                        ..Default::default()
                    },
                )
                .expect("forma_button_create");
            let sw = w
                .switch_create(
                    &FormaSwitchConfig {
                        checked: Some(forma_bool(step >= 1)),
                        width: Some(FormaSize::fixed(60.0)),
                        height: Some(FormaSize::fixed(28.0)),
                        ..Default::default()
                    },
                    None::<fn(Widget, bool)>,
                )
                .expect("forma_switch_create");
            let cb = w
                .checkbox_create(
                    &FormaCheckboxConfig { checked: Some(forma_bool(step >= 1)), ..Default::default() },
                    None::<fn(Widget, bool)>,
                )
                .expect("forma_checkbox_create");
            let sl = w
                .slider_create(
                    &FormaSliderConfig {
                        min: Some(forma_float(0.0)),
                        max: Some(forma_float(100.0)),
                        value: Some(forma_float(if step == 0 { 10.0 } else { 72.0 })),
                        step: Some(forma_float(1.0)),
                        width: Some(FormaSize::fixed(240.0)),
                        ..Default::default()
                    },
                    None::<fn(Widget, f32)>,
                )
                .expect("forma_slider_create");
            let pr = w
                .progress_create(&FormaProgressConfig {
                    value: Some(forma_float(if step == 0 { 0.2 } else { 0.8 })),
                    width: Some(FormaSize::fixed(240.0)),
                    height: Some(FormaSize::fixed(14.0)),
                    ..Default::default()
                })
                .expect("forma_progress_create");
            let inp = w
                .input_create(
                    &FormaInputConfig {
                        name: Some("inp".into()),
                        text: Some(if step == 0 { "".into() } else { "typed".into() }),
                        width: Some(FormaSize::fixed(200.0)),
                        ..Default::default()
                    },
                )
                .expect("forma_input_create");
            for x in [&btn, &sw, &cb, &sl, &pr, &inp] {
                assert!(root.add(x).is_ok());
            }
            assert!(w.set_root(&root).is_ok());
            if step == 2 {
                assert!(inp.set_focus().is_ok(), "forma_widget_set_focus отказал");
            }
            shoot(w, px::SETTLE_FRAMES)
        },
        |w, step| {
            let root = FuiBox::new()
                .direction(FormaDirection::Vertical)
                .width(FormaSize::fill())
                .height(FormaSize::fill())
                .padding(14.0)
                .spacing(9.0)
                .background(bg())
                .add(
                    FuiButton::new()
                        .name("btn")
                        .text("Press")
                        .width(180.0)
                        .height(38.0)
                        .hover_background(FormaColor::from([70u8, 110, 200]))
                        .active_background(FormaColor::from([30u8, 70, 160]))
                        .disabled(step == 2),
                )
                .add(FuiSwitch::new().checked(step >= 1).width(60.0).height(28.0))
                .add(FuiCheckbox::new().checked(step >= 1))
                .add(
                    FuiSlider::new()
                        .min(0.0)
                        .max(100.0)
                        .value(if step == 0 { 10.0 } else { 72.0 })
                        .step(1.0)
                        .width(240.0),
                )
                .add(
                    FuiProgress::new()
                        .value(if step == 0 { 0.2 } else { 0.8 })
                        .width(240.0)
                        .height(14.0),
                )
                .add(
                    FuiInput::new()
                        .name("inp")
                        .text(if step == 0 { "" } else { "typed" })
                        .width(200.0),
                );
            w.ui_build(Tree::new(root)).expect("forma_ui_build");
            if step == 2 {
                assert!(w.find_widget("inp").expect("inp").set_focus().is_ok(), "forma_widget_set_focus отказал");
            }
            shoot(w, px::SETTLE_FRAMES)
        },
    );
}

// --- пристыковка к методу лаборатории (анти-вакуум) -------------------------

/// Тот же критерий, что у vqlab: одинаковая конфигурация → идентичный кадр,
/// разная конфигурация → кадр обязан различаться. Если readback умер (чёрный
/// буфер, окно не рендерится), равенство двух кадров стало бы ложным PASS;
/// этот тест ловит именно такую деградацию стенда.
#[test]
fn guard_capture_is_live_and_discriminating() {
    let small = {
        let mut w = open("pv-guard-a", 320, 200);
        w.ui_build(Tree::new(
            FuiBox::new().width(FormaSize::fill()).height(FormaSize::fill()).background(band(0)),
        ))
        .expect("build");
        let shot = shoot(&mut w, px::SETTLE_FRAMES);
        // Идентичность контекста запрашивается после первого кадра: до создания
        // окна GL-контекста в потоке нет, и запрос вернул бы пустые строки.
        let (version, renderer) = px::gl_identity();
        println!("[parity] GL version: {version}");
        println!("[parity] GL renderer: {renderer}");
        assert!(!version.is_empty(), "GL-контекст не привязан — readback невозможен");
        shot
    };
    let big = {
        let mut w = open("pv-guard-b", 480, 300);
        w.ui_build(Tree::new(
            FuiBox::new().width(FormaSize::fill()).height(FormaSize::fill()).background(band(3)),
        ))
        .expect("build");
        shoot(&mut w, px::SETTLE_FRAMES)
    };
    assert!(small.len() > 0 && big.len() > 0, "readback вернул пустой кадр");
    assert!(
        (small.black_fraction() < 0.5) || (big.black_fraction() < 0.5),
        "оба кадра чёрные: кадр не отрисован, приёмка невозможна"
    );
    assert_ne!(small.w, big.w, "разные размеры окна дали кадр одного размера — readback не видит окно");

    // Содержимое различается на равных размерах: кадры разного размера
    // несопоставимы, и счётчик расхождения в таком случае ничего не значит.
    let alt = {
        let mut w = open("pv-guard-d", 320, 200);
        w.ui_build(Tree::new(
            FuiBox::new().width(FormaSize::fill()).height(FormaSize::fill()).background(band(3)),
        ))
        .expect("build");
        shoot(&mut w, px::SETTLE_FRAMES)
    };
    let d = px::diff_pixels(&small, &alt, 0);
    println!("[parity] guard: {}x{} против {}x{}, отличающихся пикселей {d}", small.w, small.h, alt.w, alt.h);
    assert_ne!(d, 0, "разные сцены одного размера дали идентичный кадр — стенд слеп");

    // Дублирование сцены побитово стабильно: тот же кадр при повторной сборке.
    let again = {
        let mut w = open("pv-guard-c", 320, 200);
        w.ui_build(Tree::new(
            FuiBox::new().width(FormaSize::fill()).height(FormaSize::fill()).background(band(0)),
        ))
        .expect("build");
        shoot(&mut w, px::SETTLE_FRAMES)
    };
    assert_eq!((again.w, again.h), (small.w, small.h));
    assert_eq!(px::diff_pixels(&again, &small, 0), 0, "повторная сборка той же сцены дала другой кадр");
    println!("[parity] guard: readback жив и различает сцены — PASS");
}

/// Побитовая идентичность императивного и декларативного путей для сцены со
/// списком: декларативный Recycler заполняется тем же `FormaTemplate`, что и
/// созданный `forma_recycler_create` (шаблон — единственный способ задать
/// содержимое строк, отдельного декларативного синтаксиса у ядра нет).
///
/// Список обёрнут в Box с обеих сторон: `forma_ui_build` требует корнем
/// Box/FloatLayout и отклоняет Recycler как корень (`FORMA_UI_ERR_ROOT_KIND`,
/// `forma_ui.h:111`, `forma_ui.c:1253-1254`), тогда как императивный
/// `forma_window_set_root` такого ограничения не имеет. Оборачивание делает
/// деревья эквивалентными, что и проверяется.
#[test]
fn dim_11_recycler_reflow() {
    ROW_TALL.store(false, std::sync::atomic::Ordering::Relaxed);
    let mut a = open("pv-rec-c", W, H);
    let host_a = a
        .box_create(&FormaBoxConfig {
            width: Some(FormaSize::fill()),
            height: Some(FormaSize::fill()),
            ..Default::default()
        })
        .expect("forma_box_create");
    let list_a = a
        .recycler_create(
            &FormaRecyclerConfig {
                direction: Some(FormaDirection::Vertical),
                width: Some(FormaSize::fill()),
                height: Some(FormaSize::fill()),
                default_item_height: Some(forma_metric(34.0)),
                spacing: Some(forma_spacing(4.0)),
                padding: Some(FormaPadding::padding(8.0)),
                background: Some(bg()),
                name: Some("list".into()),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("forma_recycler_create");
    assert!(host_a.add(&list_a).is_ok(), "forma_widget_add строки списка отказал");
    assert!(a.set_root(&host_a).is_ok());
    assert!(list_a.add_template(row_template()).is_ok(), "forma_recycler_add_template отказал");
    assert!(list_a.recycler_set_count(6).is_ok(), "forma_recycler_set_count отказал");
    shoot(&mut a, px::SETTLE_FRAMES);
    // Высота экземпляра меняется перебиндингом: сеттер живёт в `bind`, поэтому
    // рантайм-мутация идёт через notify_changed + reflow по новому числу строк.
    ROW_TALL.store(true, std::sync::atomic::Ordering::Relaxed);
    assert!(list_a.recycler_notify_changed(0, 6).is_ok(), "forma_recycler_notify_changed отказал");
    assert!(list_a.recycler_set_count(10).is_ok(), "forma_recycler_set_count (reflow) отказал");
    let sa = shoot(&mut a, 3);
    drop(a);
    ROW_TALL.store(false, std::sync::atomic::Ordering::Relaxed);
    let mut b = open("pv-rec-d", W, H);
    b.ui_build(Tree::new(
        FuiBox::new()
            .width(FormaSize::fill())
            .height(FormaSize::fill())
            .add(
                FuiRecycler::new()
                    .name("list")
                    .direction(FormaDirection::Vertical)
                    .width(FormaSize::fill())
                    .height(FormaSize::fill())
                    .default_item_height(34.0)
                    .spacing(4.0)
                    .padding(8.0)
                    .background(bg()),
            ),
    ))
    .expect("forma_ui_build");
    let list_b = b.find_widget("list").expect("декларативный recycler");
    assert!(list_b.add_template(row_template()).is_ok(), "forma_recycler_add_template отказал");
    assert!(list_b.recycler_set_count(6).is_ok(), "forma_recycler_set_count отказал");
    shoot(&mut b, px::SETTLE_FRAMES);
    ROW_TALL.store(true, std::sync::atomic::Ordering::Relaxed);
    assert!(list_b.recycler_notify_changed(0, 6).is_ok(), "forma_recycler_notify_changed отказал");
    assert!(list_b.recycler_set_count(10).is_ok(), "forma_recycler_set_count (reflow) отказал");
    let sb = shoot(&mut b, 3);
    drop(b);

    save("11_sizes-recycler-reflow-imperative", &sa);
    save("11_sizes-recycler-reflow-declarative", &sb);
    assert_eq!((sa.w, sa.h), (sb.w, sb.h), "recycler: размер кадра различается");
    let d = px::diff_pixels(&sa, &sb, 0);
    println!("[parity] 11_sizes::recycler: {}x{}, отличающихся пикселей {d}", sa.w, sa.h);
    assert_eq!(d, 0, "recycler: кадры C-API и безопасного слоя различаются");
    println!("[parity] 11_sizes::recycler — PASS");
}

/// Строка списка: корень создаётся фабрикой, композитная часть достраивается в
/// `fill`, индекс задаётся в `bind`. Публичного «ребёнок по индексу» у ядра нет
/// (`forma_recycler_item_*` оперируют самим корнем), а имена экземпляров делят
/// одну область имён окна, поэтому индекс выражается свойствами корня строки.
///
/// Высота экземпляра задаётся именно в `bind`: `forma_recycler.h:349-367`
/// определяет аргумент как «корень физического экземпляра, как он получен в
/// bind()», а вне `bind` — в `create`, `fill` и `unbind` — сеттер возвращает
/// false. Это штатный контракт, а не ограничение слоя: вызов на самом
/// ресайклере между кадрами ядро отказывает по тому же правилу.
static ROW_TALL: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

fn row_template() -> FormaTemplate {
    FormaTemplate::new(
        1,
        |ctx| {
            Some(ctx.box_create(&FormaBoxConfig {
                direction: Some(FormaDirection::Horizontal),
                spacing: Some(forma_spacing(6.0)),
                padding: Some(FormaPadding::xy(6.0, 3.0)),
                rounding: Some(forma_rounding(5.0)),
                ..Default::default()
            }).expect("row create"))
        },
        |row, index| {
            assert!(
                row.box_set(&FormaBoxConfig {
                    direction: Some(FormaDirection::Horizontal),
                    spacing: Some(forma_spacing(6.0)),
                    padding: Some(FormaPadding::xy(6.0, 3.0)),
                    rounding: Some(forma_rounding(5.0)),
                    background: Some(band(index as usize)),
                    ..Default::default()
                }).is_ok(),
                "forma_box_set в bind отказал"
            );
            let tall = ROW_TALL.load(std::sync::atomic::Ordering::Relaxed);
            assert!(
                row.recycler_item_set_height(if tall { 52.0 } else { 34.0 } + (index % 3) as f32 * 6.0).is_ok(),
                "forma_recycler_item_set_height в bind отказал"
            );
        },
    )
    .fill(|ctx, row, _| {
        if let Ok(dot) = ctx.box_create(&FormaBoxConfig {
            width: Some(FormaSize::fixed(12.0)),
            height: Some(FormaSize::fixed(12.0)),
            background: Some(FormaColor::from([220u8, 226, 240])),
            rounding: Some(forma_rounding(6.0)),
            ..Default::default()
        }) {
            assert!(row.add(&dot).is_ok(), "forma_widget_add внутри fill отказал");
        }
    })
}
