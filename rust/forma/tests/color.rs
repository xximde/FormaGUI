//! Покрытие зеркала `forma_color_*` (proto/forma/src/color.rs) живым ядром.
//!
//! Прогон: `PATH=$PWD/libs:$PATH cargo test --release --test color -- --test-threads=1`.
//! Ядро — та же инструментированная сборка `forma_test_shared.dll`, что и у
//! чёрно-ящичной C-батареи репозитория; имитаторов нет.
//!
//! Последним идёт побитовое доказательство «Rust = C»: `tests/rust_twins/twin_color.c`
//! компилируется против публичных заголовков, печатает таблицу значений ядра в
//! IEEE-754 битах, а `c_twin_matches_rust_bit_for_bit` воспроизводит те же
//! вызовы через безопасные обёртки и требует совпадения всех строк.

use forma::color::{
    FormaColorMix, FormaColorOps, FormaDisplayP3, FormaHSL, FormaHSV, FormaHWB, FormaLab,
    FormaLCh, FormaLinearRGB, FormaOKLab, FormaOKLCh, FormaXYZ,
};
use forma::prelude::FormaColor;

const EPS: f32 = 1e-4;

fn cd(c: &FormaColor) -> [f32; 4] {
    [c.r, c.g, c.b, c.a]
}

fn max_abs<const N: usize>(a: [f32; N], b: [f32; N]) -> f32 {
    a.iter().zip(b.iter()).map(|(x, y)| (x - y).abs()).fold(0.0f32, f32::max)
}

// ---------------------------------------------------------------------------
// 1. Конструкторы: конечные входы всегда дают set-цвет (Option == Some).
// ---------------------------------------------------------------------------

#[test]
fn every_constructor_yields_set_color() {
    let cases: Vec<(&str, Option<FormaColor>)> = vec![
        ("linear_rgb", FormaColor::linear_rgb(0.2, 0.4, 0.6)),
        ("linear_rgba", FormaColor::linear_rgba(0.2, 0.4, 0.6, 0.5)),
        ("rgb8", FormaColor::rgb8(255, 128, 0)),
        ("rgbf", FormaColor::rgbf(1.0, 0.5, 0.0)),
        ("rgbaf", FormaColor::rgbaf(0.0, 1.0, 0.5, 0.25)),
        ("hsl", FormaColor::hsl(120.0, 1.0, 0.5)),
        ("hsla", FormaColor::hsla(210.0, 0.6, 0.4, 0.75)),
        ("hsv", FormaColor::hsv(300.0, 0.8, 0.9)),
        ("hsva", FormaColor::hsva(45.0, 0.5, 0.5, 0.3)),
        ("hwb", FormaColor::hwb(90.0, 0.2, 0.3)),
        ("hwba", FormaColor::hwba(270.0, 0.1, 0.1, 0.6)),
        ("xyz", FormaColor::xyz(0.4, 0.5, 0.6, 1.0)),
        ("lab", FormaColor::lab(53.0, 80.0, 67.0, 1.0)),
        ("lch", FormaColor::lch(53.0, 94.0, 40.0, 1.0)),
        ("oklab", FormaColor::oklab(0.7, -0.1, 0.15, 1.0)),
        ("oklch", FormaColor::oklch(0.7, 0.18, 145.0, 0.9)),
        ("display_p3", FormaColor::display_p3(1.0, 0.0, 0.0)),
        ("display_p3a", FormaColor::display_p3a(0.0, 1.0, 0.0, 0.5)),
    ];
    for (tag, c) in cases {
        let c = c.unwrap_or_else(|| panic!("{tag}: конечный вход обязан давать set-цвет"));
        assert!(c.to_sys_check(), "{tag}: каналы не конечны: {c:?}");
    }
}

// Хелпер живёт здесь, а не в слое: проверка «все каналы конечны» — это
// требование теста, а не контракта SDK.
trait SysCheck {
    fn to_sys_check(&self) -> bool;
}
impl SysCheck for FormaColor {
    fn to_sys_check(&self) -> bool {
        self.r.is_finite() && self.g.is_finite() && self.b.is_finite() && self.a.is_finite()
    }
}

// ---------------------------------------------------------------------------
// 2. RD-04: NaN/±Inf в любом входе -> unset -> None (отсутствие значения).
// ---------------------------------------------------------------------------

#[test]
fn non_finite_inputs_produce_unset() {
    let n = f32::NAN;
    let i = f32::INFINITY;
    assert_eq!(FormaColor::linear_rgb(n, 0.0, 0.0), None);
    assert_eq!(FormaColor::linear_rgba(0.0, i, 0.0, 1.0), None);
    assert_eq!(FormaColor::rgbaf(0.0, 1.0, 0.5, n), None);
    assert_eq!(FormaColor::hsla(0.0, 0.0, 0.0, n), None);
    assert_eq!(FormaColor::xyz(n, 0.5, 0.5, 1.0), None);
    assert_eq!(FormaColor::lab(50.0, n, 0.0, 1.0), None);
    assert_eq!(FormaColor::lch(50.0, 30.0, i, 1.0), None);
    assert_eq!(FormaColor::oklab(i, 0.0, 0.0, 1.0), None);
    assert_eq!(FormaColor::oklch(0.5, 0.1, 45.0, n), None);
    assert_eq!(FormaColor::hsva(n, 0.5, 0.5, 1.0), None);
    assert_eq!(FormaColor::hwba(10.0, 0.1, n, 1.0), None);
    assert_eq!(FormaColor::display_p3a(0.0, 0.0, 0.0, i), None);
    // Операции над unset возвращают unset (forma_color.h:40).
    let un: Option<FormaColor> = None;
    assert_eq!(un.lighten(0.2), None);
    assert_eq!(un.darken(0.2), None);
    assert_eq!(un.saturate(2.0), None);
    assert_eq!(un.hue_rotate(90.0), None);
    assert_eq!(un.invert(), None);
    assert_eq!(un.grayscale(), None);
    assert_eq!(un.complementary(), None);
    assert_eq!(un.clip_srgb(), None);
    let red = FormaColor::rgb8(255, 0, 0).unwrap();
    assert_eq!(red.mix(None, 0.5, FormaColorMix::Srgb), None);
    assert_eq!(None.mix(Some(red), 0.5, FormaColorMix::Srgb), None);
    assert_eq!(red.over(None), None);
    assert_eq!(None.over(Some(red)), None);
    assert_eq!(red.lighten(n), None);
}

// ---------------------------------------------------------------------------
// 3. Round-trip конструктор <-> декомпозиция (допуск 1e-4).
// ---------------------------------------------------------------------------

#[test]
fn model_round_trips_are_stable() {
    let mut worst = 0.0f32;
    let mut bump = |d: f32| {
        if d > worst {
            worst = d;
        }
    };

    // hsl -> to_hsl -> hsl
    for (h, s, l) in [(120.0, 1.0, 0.5), (19.0, 0.234, 0.678), (359.0, 0.9, 0.1)] {
        let c = FormaColor::hsl(h, s, l).unwrap();
        let back = FormaHSL { h_deg: c.to_hsl().h_deg, s: c.to_hsl().s, l: c.to_hsl().l };
        let c2 = FormaColor::hsl(back.h_deg, back.s, back.l).unwrap();
        let d = max_abs(cd(&c), cd(&c2));
        assert!(d <= EPS, "hsl({h},{s},{l}) round-trip delta {d:e}");
        bump(d);
    }

    // hsv, hwb — декомпозиция и повторная сборка
    let c = FormaColor::hsv(230.0, 0.72, 0.41).unwrap();
    let h: FormaHSV = c.to_hsv();
    let c2 = FormaColor::hsv(h.h_deg, h.s, h.v).unwrap();
    let d = max_abs(cd(&c), cd(&c2));
    assert!(d <= EPS, "hsv round-trip {d:e}");
    bump(d);

    let c = FormaColor::hwb(75.0, 0.2, 0.3).unwrap();
    let w: FormaHWB = c.to_hwb();
    let c2 = FormaColor::hwb(w.h_deg, w.w, w.b).unwrap();
    let d = max_abs(cd(&c), cd(&c2));
    assert!(d <= EPS, "hwb round-trip {d:e}");
    bump(d);

    // lab / lch / oklab / oklch: декомпозиция конструируется тем же значением
    let c = FormaColor::lab(53.0, 80.0, 67.0, 1.0).unwrap();
    let lb: FormaLab = c.to_lab();
    assert!(max_abs([lb.l, lb.a, lb.b], [53.0, 80.0, 67.0]) <= EPS, "lab round-trip {lb:?}");
    bump(max_abs([lb.l, lb.a, lb.b], [53.0, 80.0, 67.0]));
    let c = FormaColor::oklab(0.7, -0.1, 0.15, 0.9).unwrap();
    let ol: FormaOKLab = c.to_oklab();
    assert!(max_abs([ol.l, ol.a, ol.b], [0.7, -0.1, 0.15]) <= EPS, "oklab round-trip {ol:?}");
    bump(max_abs([ol.l, ol.a, ol.b], [0.7, -0.1, 0.15]));
    let c = FormaColor::lch(53.0, 94.0, 40.0, 1.0).unwrap();
    let lc: FormaLCh = c.to_lch();
    let dl = (lc.l - 53.0).abs().max((lc.c - 94.0).abs()).max((lc.h_deg - 40.0).abs().min((lc.h_deg - 40.0 + 360.0).abs()));
    assert!(dl <= EPS, "lch round-trip {lc:?}");
    bump(dl);
    let c = FormaColor::oklch(0.7, 0.18, 145.0, 0.9).unwrap();
    let oc: FormaOKLCh = c.to_oklch();
    let dl = (oc.l - 0.7).abs().max((oc.c - 0.18).abs()).max((oc.h_deg - 145.0).abs());
    assert!(dl <= EPS, "oklch round-trip {oc:?}");
    bump(dl);

    // display_p3
    let c = FormaColor::display_p3(0.9, 0.1, 0.55).unwrap();
    let dp: FormaDisplayP3 = c.to_display_p3();
    let c2 = FormaColor::display_p3(dp.r, dp.g, dp.b).unwrap();
    let d = max_abs(cd(&c), cd(&c2));
    assert!(d <= EPS, "display_p3 round-trip {d:e}");
    bump(d);

    // linear: канон == декомпозиция to_linear, повторная сборка байт-в-байт
    let c = FormaColor::linear_rgba(0.13, 0.77, 0.42, 0.66).unwrap();
    let lr: FormaLinearRGB = c.to_linear();
    assert_eq!([lr.r, lr.g, lr.b], [c.r, c.g, c.b], "to_linear обязан быть каноническим срезом");
    let c2 = FormaColor::linear_rgb(lr.r, lr.g, lr.b).unwrap();
    assert_eq!(cd(&c2), [c.r, c.g, c.b, 1.0]);
    let d = max_abs(cd(&c), cd(&c2));
    bump(d);

    // xyz: через декомпозицию и обратно (альфера-аргумент 1.0)
    let c = FormaColor::xyz(0.4, 0.5, 0.6, 1.0).unwrap();
    let xx: FormaXYZ = c.to_xyz();
    let c2 = FormaColor::xyz(xx.x, xx.y, xx.z, 1.0).unwrap();
    let d = max_abs(cd(&c), cd(&c2));
    assert!(d <= EPS, "xyz round-trip {d:e}");
    bump(d);
    eprintln!("round-trips: max delta = {d:e}", d = worst);
}

#[test]
fn carrier_from_into_goes_through_kernel() {
    let c = FormaColor::oklch(0.7, 0.18, 145.0, 0.9).unwrap();
    let lab: FormaOKLab = c.to_oklab();
    let via_from: FormaOKLab = c.into();
    assert_eq!(lab, via_from, "From<FormaColor> обязан совпасть с to_oklab()");
    let back: Option<FormaColor> = lab.into();
    let back = back.expect("конечный OKLab");
    assert!(c.close(back, 1e-3), "OKLab -> FormaColor -> ... расхождение {c:?} vs {back:?}");
    let un: Option<FormaColor> = None;
    let z = FormaLab::default();
    assert_eq!(un.to_lab(), z, "unset-декомпозиция — нулевая структура (forma_color.h:195-196)");
}

// ---------------------------------------------------------------------------
// 4. Детерминизм: три вызова — побитово одинаковый результат.
// ---------------------------------------------------------------------------

#[test]
fn kernel_calls_are_bitwise_deterministic() {
    let a = FormaColor::oklch(0.7, 0.18, 145.0, 0.9).unwrap();
    let b = FormaColor::lab(30.0, -40.0, 60.0, 0.4).unwrap();
    let bits = |c: Option<FormaColor>| c.map(|v| (v.r.to_bits(), v.g.to_bits(), v.b.to_bits(), v.a.to_bits()));
    for _ in 0..3 {
        assert_eq!(bits(FormaColor::oklch(0.7, 0.18, 145.0, 0.9)), bits(Some(a)));
        assert_eq!(a.to_oklch(), FormaColor::oklch(0.7, 0.18, 145.0, 0.9).unwrap().to_oklch());
        assert_eq!(bits(a.mix(b, 0.35, FormaColorMix::Oklch)), bits(a.mix(b, 0.35, FormaColorMix::Oklch)));
        assert_eq!(a.delta_e2000(b).to_bits(), a.delta_e2000(b).to_bits());
        assert_eq!(bits(a.clip_srgb()), bits(a.clip_srgb()));
        assert_eq!(a.to_hex(), a.to_hex());
        assert_eq!(bits(a.complementary()), bits(a.complementary()));
    }
    // ΔE2000 симметрия как отдельная числовая проверка.
    let d_ab = a.delta_e2000(b);
    let d_ba = b.delta_e2000(a);
    assert!((d_ab - d_ba).abs() <= 1e-4f32.max(d_ab.abs() * 1e-4), "CIEDE2000 не симметричен: {d_ab} vs {d_ba}");
}

// ---------------------------------------------------------------------------
// 5. close / in_srgb / clip_srgb.
// ---------------------------------------------------------------------------

#[test]
fn predicates_match_contract() {
    let red = FormaColor::rgb8(255, 0, 0).unwrap();
    let green = FormaColor::rgb8(0, 255, 0).unwrap();
    assert!(red.close(red, 0.0), "цвет близок сам себе при tol=0");
    assert!(!red.close(green, 0.05), "красный и зелёный не близки");
    assert!(red.close(green, 500.0), "достаточный tol сближает что угодно");
    let un: Option<FormaColor> = None;
    assert!(un.close(None, 0.0), "два unset равны при любом tol >= 0 (forma_color.h:259-263)");
    assert!(!red.close(None, 1000.0), "unset не близок установленному");

    assert!(red.in_srgb(), "u8-конструктор всегда в гамуте");
    assert!(un.in_srgb(), "unset формально в гамуте (forma_color.h:265-268)");
    // Вне-sRGB: pure green P3 -> в каноне g за пределами... точнее: oklch с большим C.
    let out = FormaColor::oklch(0.7, 0.4, 30.0, 1.0).unwrap();
    assert!(!out.in_srgb(), "намеренно внегамутный цвет обязан быть за sRGB");
    let clipped = out.clip_srgb().expect("clip внегамутного цвета установлен");
    assert!(clipped.in_srgb(), "clip_srgb обязан вернуть цвет в гамуте");
    // В гамуте клип — тождество (байт-в-байт, forma_color.h:271-276).
    assert_eq!(red.clip_srgb(), Some(red), "внутренний гамута возвращается без изменений");
    assert_eq!(un.clip_srgb(), None);
    // L и оттенок сохраняются (OKLCh-маппинг).
    let oc0 = out.to_oklch();
    let oc1 = clipped.to_oklch();
    assert!((oc0.l - oc1.l).abs() <= 1e-3 && (oc0.h_deg - oc1.h_deg).abs().min((oc0.h_deg - oc1.h_deg + 360.0).abs()) <= 1.0, "clip должен беречь L и оттенок: {oc0:?} -> {oc1:?}");
    assert!(oc1.c < oc0.c, "гамут-маппинг обязан уменьшить насыщенность");
}

#[test]
fn metrics_match_contract() {
    let white = FormaColor::rgb8(255, 255, 255).unwrap();
    let black = FormaColor::rgb8(0, 0, 0).unwrap();
    let red = FormaColor::rgb8(255, 0, 0).unwrap();
    assert!((white.luminance() - 1.0).abs() <= 1e-5, "L(white) == 1");
    assert_eq!(black.luminance(), 0.0, "L(black) == 0");
    let un: Option<FormaColor> = None;
    assert_eq!(un.luminance(), 0.0, "unset -> светимость 0");
    let c = black.contrast(white);
    assert!((c - 21.0).abs() <= 1e-4, "контраст чёрного и белого 21: {c}");
    assert!((red.contrast(red) - 1.0).abs() <= 1e-5, "контраст цвета к себе 1");
    assert_eq!(red.distance(red), 0.0);
    assert_eq!(red.delta_e2000(red), 0.0);
    assert_eq!(un.distance(Some(red)), 0.0, "unset-аргумент метрики -> 0");
    assert_eq!(un.delta_e2000(Some(red)), 0.0);
    // unset-аргумент контраста трактуется как светимость 0 (forma_color.h:250):
    // unset против белого = чёрный против белого = 21.
    assert!((un.contrast(white) - 21.0).abs() <= 1e-4, "unset в контрасте == чёрный");
    // source-over: полностью непрозрачный источник перекрывает приёмник.
    let opaque = FormaColor::rgbaf(0.2, 0.8, 0.4, 1.0).unwrap();
    let over = opaque.over(black).expect("over set+set");
    // rgbaf-каналы sRGB-кодированы, канон — линейный; сравнение с самим собой
    // в каноне: при alpha_src == 1 source-over возвращает источник.
    assert!(max_abs(cd(&over), cd(&opaque)) == 0.0 && over.a == 1.0, "alpha=1 source-over == источник: {opaque:?} -> {over:?}");
}

// ---------------------------------------------------------------------------
// 6. Hex: формат/разбор симметричны, TryFrom<&str> и to_hex замыкают цикл.
//    Разбор выполняет ядро (forma_color_hex в value.rs::from_hex), формат —
//    ядро (forma_color_format_hex через to_hex): второй реализации в Rust нет.
// ---------------------------------------------------------------------------

#[test]
fn hex_format_parse_symmetry() {
    let samples = ["#000000", "#ffffff", "#ff8800", "#010203", "#7f7f7f", "#ff880080", "#00000000", "#deadbe"];
    for s in samples {
        let c = FormaColor::from_hex(s).unwrap_or_else(|| panic!("ядро отвергло валидный hex {s}"));
        assert_eq!(c.to_hex(), s, "parse->format расхождение для {s}");
        let via_try = FormaColor::try_from(s).expect("TryFrom<&str> для валидного hex");
        assert_eq!(cd(&via_try), cd(&c), "TryFrom и from_hex расходятся на {s}");
    }
    // Отказы: граматика ядра — только нижний регистр, длина 6/8, '#' обязателен.
    for bad in ["", "ffffff", "#fff", "#gggggg", "#ff8800ff00", "#FF8800", "##ff8800", "#ff_880"] {
        assert_eq!(FormaColor::from_hex(bad), None, "принят некорректный hex: {bad:?}");
        assert!(FormaColor::try_from(bad).is_err(), "TryFrom принял некорректный hex: {bad:?}");
    }
    // Формат: a==1 -> 6 цифр, иначе 8 (контракт forma_color.h:153-159).
    let semi = FormaColor::rgbaf(1.0, 0.0, 0.0, 0.5).unwrap();
    let h = semi.to_hex();
    assert!(h.starts_with("#ff0000") && h.len() == 9, "a=0.5 обязан дать 8 цифр: {h}");
    assert_eq!(FormaColor::rgb8(255, 0, 0).unwrap().to_hex(), "#ff0000", "a=1 даёт 6 цифр");
    // Ёмкость: <10 ядро отвергает (контракт capacity >= 10).
    assert_eq!(semi.format_hex(9), None, "capacity 9 должен отвергаться ядром");
    assert_eq!(semi.format_hex(0), None, "нулевая ёмкость не передаётся ядру");
    assert_eq!(semi.format_hex(10), semi.format_hex(64), "format_hex не зависит от ёмкости сверх минимума");
    assert_eq!(semi.format_hex(10).as_deref(), Some(h.as_str()), "to_hex == format_hex(10)");
    // unset форматируется ядром как #00000000 (forma_color.h:157).
    let un: Option<FormaColor> = None;
    assert_eq!(un.to_hex(), "#00000000");
    assert_eq!(un.format_hex(10).as_deref(), Some("#00000000"));
}

// ---------------------------------------------------------------------------
// 7. C-twin: таблица ядра из twin_color.exe против безопасного слоя — побитово.
// ---------------------------------------------------------------------------

fn bits(v: f32) -> String {
    format!("{:08x}", v.to_bits())
}

fn pc(rows: &mut Vec<String>, k: &str, c: Option<FormaColor>) {
    let (r, g, b, a, set) = match c {
        Some(v) => (v.r, v.g, v.b, v.a, "1"),
        // Ядро даёт unset строго нулевыми каналами (контракт RD-04), поэтому
        // отсутствие значения печатается бит-в-бит как в C.
        None => (0.0, 0.0, 0.0, 0.0, "0"),
    };
    rows.extend([
        format!("{k}|r|{}", bits(r)),
        format!("{k}|g|{}", bits(g)),
        format!("{k}|b|{}", bits(b)),
        format!("{k}|a|{}", bits(a)),
        format!("{k}|set|{set}"),
    ]);
}

fn p3(rows: &mut Vec<String>, k: &str, x: f32, y: f32, z: f32) {
    rows.extend([
        format!("{k}|0|{}", bits(x)),
        format!("{k}|1|{}", bits(y)),
        format!("{k}|2|{}", bits(z)),
    ]);
}

fn pf(rows: &mut Vec<String>, k: &str, v: f32) {
    rows.push(format!("{k}|v|{}", bits(v)));
}
fn pb(rows: &mut Vec<String>, k: &str, f: &str, v: bool) {
    rows.push(format!("{k}|{f}|{}", if v { 1 } else { 0 }));
}
fn ps(rows: &mut Vec<String>, k: &str, f: &str, s: &str) {
    rows.push(format!("{k}|{f}|{s}"));
}

/// Ровно та же последовательность вызовов, что в `main` twin_color.c.
fn rust_twin_rows() -> Vec<String> {
    let n = f32::NAN;
    let inf = f32::INFINITY;
    let mut r = Vec::new();
    // конструкторы
    pc(&mut r, "linear_rgb", FormaColor::linear_rgb(0.2, 0.4, 0.6));
    pc(&mut r, "linear_rgba", FormaColor::linear_rgba(0.2, 0.4, 0.6, 0.5));
    pc(&mut r, "rgb", FormaColor::rgb8(255, 128, 0));
    pc(&mut r, "rgbf", FormaColor::rgbf(1.0, 0.5, 0.0));
    pc(&mut r, "rgbaf", FormaColor::rgbaf(0.0, 1.0, 0.5, 0.25));
    pc(&mut r, "hsl", FormaColor::hsl(120.0, 1.0, 0.5));
    pc(&mut r, "hsla", FormaColor::hsla(210.0, 0.6, 0.4, 0.75));
    pc(&mut r, "hsv", FormaColor::hsv(300.0, 0.8, 0.9));
    pc(&mut r, "hsva", FormaColor::hsva(45.0, 0.5, 0.5, 0.3));
    pc(&mut r, "hwb", FormaColor::hwb(90.0, 0.2, 0.3));
    pc(&mut r, "hwba", FormaColor::hwba(270.0, 0.1, 0.1, 0.6));
    pc(&mut r, "xyz", FormaColor::xyz(0.4, 0.5, 0.6, 1.0));
    pc(&mut r, "lab", FormaColor::lab(53.0, 80.0, 67.0, 1.0));
    pc(&mut r, "lch", FormaColor::lch(53.0, 94.0, 40.0, 1.0));
    pc(&mut r, "oklab", FormaColor::oklab(0.7, -0.1, 0.15, 1.0));
    pc(&mut r, "oklch", FormaColor::oklch(0.7, 0.18, 145.0, 0.9));
    pc(&mut r, "display_p3", FormaColor::display_p3(1.0, 0.0, 0.0));
    pc(&mut r, "display_p3a", FormaColor::display_p3a(0.0, 1.0, 0.0, 0.5));
    // контракт входов
    pc(&mut r, "hsla_nan_a", FormaColor::hsla(0.0, 0.0, 0.0, n));
    pc(&mut r, "linear_rgb_nan", FormaColor::linear_rgb(n, 0.0, 0.0));
    pc(&mut r, "linear_rgb_inf", FormaColor::linear_rgba(0.0, inf, 0.0, 1.0));
    pc(&mut r, "rgbaf_clamp", FormaColor::rgbaf(-1.0, 2.0, 0.5, 3.0));
    pc(&mut r, "xyz_clamp", FormaColor::xyz(2.0, -1.0, 0.5, 1.0));
    pc(&mut r, "hsl_angle", FormaColor::hsl(400.0, 0.5, 0.5));
    // декомпозиции
    let red8 = FormaColor::rgb8(255, 0, 0).unwrap();
    let mid = FormaColor::oklch(0.7, 0.18, 145.0, 0.9).unwrap();
    let un: Option<FormaColor> = None;
    let lr = mid.to_linear();
    p3(&mut r, "to_linear_mid", lr.r, lr.g, lr.b);
    let xx = mid.to_xyz();
    p3(&mut r, "to_xyz_mid", xx.x, xx.y, xx.z);
    let lb = red8.to_lab();
    p3(&mut r, "to_lab_red", lb.l, lb.a, lb.b);
    let lbu = un.to_lab();
    p3(&mut r, "to_lab_unset", lbu.l, lbu.a, lbu.b);
    let lc = red8.to_lch();
    p3(&mut r, "to_lch_red", lc.l, lc.c, lc.h_deg);
    let ol = red8.to_oklab();
    p3(&mut r, "to_oklab_red", ol.l, ol.a, ol.b);
    let oc = mid.to_oklch();
    p3(&mut r, "to_oklch_mid", oc.l, oc.c, oc.h_deg);
    let hs = red8.to_hsl();
    p3(&mut r, "to_hsl_red", hs.h_deg, hs.s, hs.l);
    let hsu = un.to_hsl();
    p3(&mut r, "to_hsl_unset", hsu.h_deg, hsu.s, hsu.l);
    let hv = mid.to_hsv();
    p3(&mut r, "to_hsv_mid", hv.h_deg, hv.s, hv.v);
    let hw = mid.to_hwb();
    p3(&mut r, "to_hwb_mid", hw.h_deg, hw.w, hw.b);
    let dp = mid.to_display_p3();
    p3(&mut r, "to_p3_mid", dp.r, dp.g, dp.b);
    // операции
    let green8 = FormaColor::rgb8(0, 255, 0).unwrap();
    let mixa = FormaColor::oklch(0.7, 0.16, 30.0, 1.0).unwrap();
    let mixb = FormaColor::oklch(0.5, 0.19, 260.0, 0.5).unwrap();
    pc(&mut r, "mix_srgb", red8.mix(green8, 0.35, FormaColorMix::Srgb));
    pc(&mut r, "mix_linear", red8.mix(green8, 0.35, FormaColorMix::Linear));
    pc(&mut r, "mix_oklab", mixa.mix(mixb, 0.5, FormaColorMix::Oklab));
    pc(&mut r, "mix_oklch", mixa.mix(mixb, 0.5, FormaColorMix::Oklch));
    pc(&mut r, "mix_unset_space", mixa.mix(mixb, 0.5, FormaColorMix::Unset));
    pc(&mut r, "mix_t0", mixa.mix(mixb, -5.0, FormaColorMix::Srgb));
    pc(&mut r, "mix_t1", mixa.mix(mixb, 9.0, FormaColorMix::Srgb));
    pc(&mut r, "mix_unset_arg", red8.mix(un, 0.5, FormaColorMix::Srgb));
    pc(&mut r, "lighten", red8.lighten(0.2));
    pc(&mut r, "lighten_nan", red8.lighten(n));
    pc(&mut r, "darken", mid.darken(0.3));
    pc(&mut r, "saturate", mid.saturate(1.5));
    pc(&mut r, "saturate0", mid.saturate(0.0));
    pc(&mut r, "hue_rotate", mid.hue_rotate(90.0));
    pc(&mut r, "hue_rotate_neg", mid.hue_rotate(-400.0));
    pc(&mut r, "invert", mid.invert());
    pc(&mut r, "grayscale", mid.grayscale());
    pc(&mut r, "complementary", mid.complementary());
    // C: forma_color_rgba(255,0,0,128); u8-альфа = ровно 128/255, каналы 255/0
    // совпадают с rgbaf(1,0,0) (оба проходят один и тот же decode ядра).
    let src = FormaColor::rgbaf(1.0, 0.0, 0.0, 128.0 / 255.0).unwrap();
    pc(&mut r, "over", src.over(green8));
    pc(&mut r, "over_unset", red8.over(un));
    pc(&mut r, "lighten_unset", un.lighten(0.2));
    // метрики
    pf(&mut r, "luminance_red", red8.luminance());
    pf(&mut r, "luminance_unset", un.luminance());
    pf(&mut r, "contrast_rg", red8.contrast(green8));
    pf(&mut r, "contrast_unset", un.contrast(red8));
    pf(&mut r, "distance_rg", red8.distance(green8));
    pf(&mut r, "distance_unset", un.distance(red8));
    pf(&mut r, "de2000_rg", red8.delta_e2000(green8));
    pf(&mut r, "de2000_self", mid.delta_e2000(mid));
    pf(&mut r, "de2000_unset", un.delta_e2000(red8));
    // предикаты
    pb(&mut r, "close_same", "v", red8.close(red8, 0.0));
    pb(&mut r, "close_far", "v", red8.close(green8, 0.05));
    pb(&mut r, "close_unset_pair", "v", un.close(None, 0.0));
    pb(&mut r, "in_srgb_red", "v", red8.in_srgb());
    pb(&mut r, "in_srgb_out", "v", mixa.in_srgb());
    pb(&mut r, "in_srgb_unset", "v", un.in_srgb());
    pc(&mut r, "clip_out", mixa.clip_srgb());
    pc(&mut r, "clip_in", red8.clip_srgb());
    pc(&mut r, "clip_unset", un.clip_srgb());
    // hex: C пишет в заранее заполненный '?' буфер ёмкостью 16; при отказе
    // ядра (capacity 9) буфер остаётся нетронутым — эмулируем то же.
    for (key, c) in [("fmt_red", Some(red8)), ("fmt_mid", Some(mid)), ("fmt_unset", un)] {
        match c.format_hex(16) {
            Some(s) => {
                pb(&mut r, key, "ok", true);
                ps(&mut r, key, "s", &s);
            }
            None => {
                pb(&mut r, key, "ok", false);
                ps(&mut r, key, "s", &"?".repeat(15));
            }
        }
    }
    match red8.format_hex(9) {
        Some(s) => {
            pb(&mut r, "fmt_small_cap", "ok", true);
            ps(&mut r, "fmt_small_cap", "s", &s);
        }
        None => {
            pb(&mut r, "fmt_small_cap", "ok", false);
            ps(&mut r, "fmt_small_cap", "s", &"?".repeat(15));
        }
    }
    r
}

/// Двойник собирается основным CMake (`-DFORMA_RUST_TWINS=ON`) рядом с
/// инструментированным образом ядра, а не отдельным скриптом: иначе проверка
/// parity расходилась бы с тем, что считает гейтом.
fn twin_exe() -> std::path::PathBuf {
    let stem = if cfg!(windows) { "twin_color.exe" } else { "twin_color" };
    if let Ok(explicit) = std::env::var("FORMA_TWIN_EXE") {
        return std::path::PathBuf::from(explicit);
    }
    let mut cands = Vec::new();
    for var in ["FORMA_TWIN_DIR", "FORMA_KERNEL_DIR"] {
        if let Ok(dir) = std::env::var(var) {
            cands.push(std::path::PathBuf::from(dir).join(stem));
        }
    }
    let preset = if cfg!(windows) { "windows-release" } else { "linux-release" };
    cands.push(
        std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
            .join("../../build")
            .join(preset)
            .join("tests")
            .join(stem),
    );
    for c in &cands {
        if c.exists() {
            return c.clone();
        }
    }
    cands.pop().expect("список кандидатов непустой")
}

#[test]
fn c_twin_matches_rust_bit_for_bit() {
    let exe = twin_exe();
    let out = std::process::Command::new(&exe).output().unwrap_or_else(|e| {
        panic!(
            "не удалось запустить {}: {e}\n\
             двойник — цель CMake `twin_color`; configure: -DFORMA_RUST_TWINS=ON, \
             сборка: ninja twin_color (см. tests/rust_twins/twin_color.c)",
            exe.display()
        )
    });
    assert!(out.status.success(), "twin_color вернул {:?}", out.status);
    let c_rows: Vec<&str> =
        std::str::from_utf8(&out.stdout).expect("stdout не UTF-8").lines().filter(|l| !l.is_empty()).collect();
    let mut rust_rows = rust_twin_rows();
    assert!(rust_rows.len() > 200, "слишком короткая таблица: {}", rust_rows.len());
    let mut c_sorted = c_rows.iter().map(|s| s.to_string()).collect::<Vec<_>>();
    c_sorted.sort();
    rust_rows.sort();
    assert_eq!(c_sorted.len(), rust_rows.len(), "число строк C и Rust различается");

    let mut max_delta = 0.0f64;
    let mut floats_compared = 0usize;
    for (a, b) in c_sorted.iter().zip(&rust_rows) {
        if a != b {
            // Для диагностики: если ключ совпадает и оба значения — биты f32,
            // показываем десятичную разницу.
            let da = a.rsplit('|').next().and_then(|s| u32::from_str_radix(s, 16).ok()).map(f32::from_bits);
            let db = b.rsplit('|').next().and_then(|s| u32::from_str_radix(s, 16).ok()).map(f32::from_bits);
            if let (Some(x), Some(y)) = (da, db) {
                max_delta = max_delta.max((x as f64 - y as f64).abs());
            }
            panic!("двойник C и Rust расходятся: C `{a}` != Rust `{b}` (max delta {:.6e})", max_delta);
        }
        if let Some(v) = a.rsplit('|').next().and_then(|s| u32::from_str_radix(s, 16).ok()) {
            let _ = f32::from_bits(v);
            floats_compared += 1;
        }
    }
    eprintln!("c_twin: строк {}, float-значений {}, max delta = {:.1e}", c_sorted.len(), floats_compared, max_delta);
    assert_eq!(max_delta, 0.0, "бит-в-бит совпадение сломано");
    assert!(floats_compared > 250, "мало числовых сравнений: {floats_compared}");
}
