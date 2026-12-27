//! Цвет: полное зеркало `forma_color_*` (forma_color.h) безопасного слоя.
//!
//! Контракт ядра (forma_color.h:13-47): канон — линейный свет RGBA
//! (primaries sRGB, D65, straight alpha), компоненты не клампятся;
//! «отсутствие значения» (`set == false`) в Rust выражено типом
//! `Option<FormaColor>` (`None` <=> `forma_color_unset()`); все функции
//! ядра чистые и детерминированные — зеркало не добавляет состояние,
//! не клампит и не пересчитывает ничего в Rust: каждый элемент —
//! ровно один вызов `f::forma_color_*`: арифметика имеет одну реализацию.
//!
//! Раздельность доменов: `FormaLinearRGB/FormaXYZ/FormaLab/FormaLCh/`
//! `FormaOKLab/FormaOKLCh/FormaHSL/FormaHSV/FormaHWB/FormaDisplayP3` —
//! отдельные структуры-носители с теми же полями, что в C; конверсии
//! между ними и каноническим `FormaColor` идут через ядро и предлагаются
//! и императивно (`to_lab()` и т.п.), и через `From`/`Into`.
//!
//! Приём цвета с «возможным unset» (операции, метрики, предикаты, у
//! которых C определяет поведение на unset явно) выражен трейтом
//! [`FormaColorOps`], реализованным для `FormaColor` и
//! `Option<FormaColor>` одинаково: `None` уходит в ядро как
//! `forma_color_unset()` и контракт «операция над unset -> unset»
//! (forma_color.h:40) выполняется ядром, а не имитацией в Rust.
//!
//! Имена взяты из C без украшений: `forma_color_hsl` ->
//! `FormaColor::hsl`, `forma_color_to_lab` -> `to_lab`,
//! `forma_color_delta_e2000` -> `delta_e2000`. Единственное отступление:
//! `forma_color_rgb` (u8-каналы) назван `rgb8`, т.к. имя `rgb` в этом
//! crate уже занято сырым линейным конструктором `FormaColor::rgb`
//! (value.rs); причина и предлагаемый ремонт — в audit/MAP-COLOR.md.

use forma_sys as f;
use crate::value::FormaColor;

// ---------------------------------------------------------------------------
// Структуры-носители (forma_color.h:100-121). Поля — один в один.
// ---------------------------------------------------------------------------

/// Линейный RGB (primaries sRGB, D65), без альфы и без клампа (`FormaLinearRGB`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaLinearRGB {
    pub r: f32,
    pub g: f32,
    pub b: f32,
}

/// CIE XYZ (D65), Y — относительная светлота (`FormaXYZ`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaXYZ {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

/// CIELAB (D65): L 0..100, a/b без клампа (`FormaLab`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaLab {
    pub l: f32,
    pub a: f32,
    pub b: f32,
}

/// CIELCh (D65): h_deg в [0, 360) (`FormaLCh`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaLCh {
    pub l: f32,
    pub c: f32,
    pub h_deg: f32,
}

/// OKLab (Ottosson): L 0..1 номинально (`FormaOKLab`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaOKLab {
    pub l: f32,
    pub a: f32,
    pub b: f32,
}

/// OKLCh: h_deg в [0, 360) (`FormaOKLCh`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaOKLCh {
    pub l: f32,
    pub c: f32,
    pub h_deg: f32,
}

/// HSL на sRGB-кодированных значениях (CSS Color 4): s/l 0..1 (`FormaHSL`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaHSL {
    pub h_deg: f32,
    pub s: f32,
    pub l: f32,
}

/// HSV на sRGB-кодированных значениях (CSS Color 4): s/v 0..1 (`FormaHSV`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaHSV {
    pub h_deg: f32,
    pub s: f32,
    pub v: f32,
}

/// HWB на sRGB-кодированных значениях (CSS Color 4): w/b 0..1 (`FormaHWB`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaHWB {
    pub h_deg: f32,
    pub w: f32,
    pub b: f32,
}

/// Display P3-кодированное значение (D65, TRC sRGB), 0..1 (`FormaDisplayP3`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaDisplayP3 {
    pub r: f32,
    pub g: f32,
    pub b: f32,
}

// ---------------------------------------------------------------------------
// Пространство интерполяции для mix (forma_color.h:127-133).
// ---------------------------------------------------------------------------

/// Пространство интерполяции `mix`; `Unset` эквивалентен `Srgb`
/// (forma_color.h:124-133). Зеркало `FormaColorMix` (в C — `c_int`).
#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaColorMix {
    Unset,
    Srgb,
    Linear,
    Oklab,
    Oklch,
}

impl FormaColorMix {
    pub(crate) fn to_sys(self) -> f::FormaColorMix {
        match self {
            Self::Unset => f::FORMA_COLOR_MIX_UNSET,
            Self::Srgb => f::FORMA_COLOR_MIX_SRGB,
            Self::Linear => f::FORMA_COLOR_MIX_LINEAR,
            Self::Oklab => f::FORMA_COLOR_MIX_OKLAB,
            Self::Oklch => f::FORMA_COLOR_MIX_OKLCH,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaColorMix) -> Option<Self> {
        match v {
            f::FORMA_COLOR_MIX_UNSET => Some(Self::Unset),
            f::FORMA_COLOR_MIX_SRGB => Some(Self::Srgb),
            f::FORMA_COLOR_MIX_LINEAR => Some(Self::Linear),
            f::FORMA_COLOR_MIX_OKLAB => Some(Self::Oklab),
            f::FORMA_COLOR_MIX_OKLCH => Some(Self::Oklch),
            _ => None,
        }
    }
}

impl Default for FormaColorMix {
    fn default() -> Self {
        Self::Unset
    }
}

// ---------------------------------------------------------------------------
// Внутренние мосты в C-представление.
// ---------------------------------------------------------------------------

/// `None` -> ровно нулевая `FormaColor` (это и есть `forma_color_unset()`).
fn to_sys(c: Option<FormaColor>) -> f::FormaColor {
    match c {
        Some(v) => v.to_sys(),
        None => f::FormaColor::default(),
    }
}

fn lin(v: f::FormaLinearRGB) -> FormaLinearRGB {
    FormaLinearRGB { r: v.r, g: v.g, b: v.b }
}
fn lab(v: f::FormaLab) -> FormaLab {
    FormaLab { l: v.l, a: v.a, b: v.b }
}

// ---------------------------------------------------------------------------
// Конструкторы (результат — канонический FormaColor). Группированы на типу,
// который строят; NaN/±Inf в любом входе -> unset -> None (RD-04).
// ---------------------------------------------------------------------------

impl FormaColor {
    /// Компоненты уже в линейном свете (`forma_color_linear_rgb`); без клампа.
    pub fn linear_rgb(r: f32, g: f32, b: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_linear_rgb(r, g, b) })
    }
    /// Линейный RGB + альфа (`forma_color_linear_rgba`); без клампа.
    pub fn linear_rgba(r: f32, g: f32, b: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_linear_rgba(r, g, b, a) })
    }
    /// sRGB-кодированные u8-каналы (`forma_color_rgb`). Имя `rgb` занято
    /// сырым конструктором value.rs — см. шапку модуля и MAP-COLOR.md.
    pub fn rgb8(r: u8, g: u8, b: u8) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_rgb(r, g, b) })
    }
    /// sRGB-кодированные float-каналы (`forma_color_rgbf`); кламп [0,1] — домен
    /// кодирования, decode sRGB выполняет ядро.
    pub fn rgbf(r: f32, g: f32, b: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_rgbf(r, g, b) })
    }
    /// sRGB-кодированные float-каналы + альфа (`forma_color_rgbaf`).
    pub fn rgbaf(r: f32, g: f32, b: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_rgbaf(r, g, b, a) })
    }
    /// HSL (CSS Color 4, sRGB-кодированные значения) без альфы — непрозрачный
    /// (`forma_color_hsl`); h — градусы, нормализация по модулю 360 в ядре.
    pub fn hsl(h_deg: f32, s: f32, l: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hsl(h_deg, s, l) })
    }
    /// HSL с альфой (`forma_color_hsla`).
    pub fn hsla(h_deg: f32, s: f32, l: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hsla(h_deg, s, l, a) })
    }
    /// HSV (CSS Color 4) без альфы (`forma_color_hsv`).
    pub fn hsv(h_deg: f32, s: f32, v: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hsv(h_deg, s, v) })
    }
    /// HSV с альфой (`forma_color_hsva`).
    pub fn hsva(h_deg: f32, s: f32, v: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hsva(h_deg, s, v, a) })
    }
    /// HWB (CSS Color 4) без альфы (`forma_color_hwb`).
    pub fn hwb(h_deg: f32, w: f32, b: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hwb(h_deg, w, b) })
    }
    /// HWB с альфой (`forma_color_hwba`).
    pub fn hwba(h_deg: f32, w: f32, b: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_hwba(h_deg, w, b, a) })
    }
    /// CIE XYZ (D65) (`forma_color_xyz`); Y клампится [0,1], X/Z — [0,1.1].
    pub fn xyz(x: f32, y: f32, z: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_xyz(x, y, z, a) })
    }
    /// CIELAB (D65) (`forma_color_lab`); L клампится [0,100].
    pub fn lab(l: f32, a: f32, b: f32, alpha: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_lab(l, a, b, alpha) })
    }
    /// CIELCh (D65) (`forma_color_lch`); L [0,100], C [0,inf) — кламп домена.
    pub fn lch(l: f32, c: f32, h_deg: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_lch(l, c, h_deg, a) })
    }
    /// OKLab (Ottosson) (`forma_color_oklab`); L [0,1]; без гамут-клипа (RD-04).
    pub fn oklab(l: f32, a: f32, b: f32, alpha: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_oklab(l, a, b, alpha) })
    }
    /// OKLCh (`forma_color_oklch`); L [0,1], C [0,inf); без гамут-клипа.
    pub fn oklch(l: f32, c: f32, h_deg: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_oklch(l, c, h_deg, a) })
    }
    /// Display P3 (D65, TRC sRGB) без альфы (`forma_color_display_p3`);
    /// вне-sRGB результат сохраняется в каноне без гамут-клипа.
    pub fn display_p3(r: f32, g: f32, b: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_display_p3(r, g, b) })
    }
    /// Display P3 с альфой (`forma_color_display_p3a`).
    pub fn display_p3a(r: f32, g: f32, b: f32, a: f32) -> Option<Self> {
        Self::from_sys(unsafe { f::forma_color_display_p3a(r, g, b, a) })
    }
}

// ---------------------------------------------------------------------------
// Декомпозиции, операции, метрики, предикаты — через трейт, чтобыunset
// (None) входил в домен так же, как в C.
// ---------------------------------------------------------------------------

/// Методы, определённые ядром и на unset-входе (forma_color.h:40-41):
/// реализованы и для `FormaColor`, и для `Option<FormaColor>`; вызов на
/// `None` — это ровно вызов ядра с `forma_color_unset()`.
pub trait FormaColorOps: Copy + Into<Option<FormaColor>> {
    // --- декомпозиции (forma_color.h:197-208) ---

    /// Линейный RGB-носитель (`forma_color_to_linear`); unset -> нули.
    fn to_linear(self) -> FormaLinearRGB {
        lin(unsafe { f::forma_color_to_linear(to_sys(self.into())) })
    }
    /// CIE XYZ (D65) (`forma_color_to_xyz`).
    fn to_xyz(self) -> FormaXYZ {
        let v = unsafe { f::forma_color_to_xyz(to_sys(self.into())) };
        FormaXYZ { x: v.x, y: v.y, z: v.z }
    }
    /// CIELAB (D65) (`forma_color_to_lab`); выход не клампится.
    fn to_lab(self) -> FormaLab {
        lab(unsafe { f::forma_color_to_lab(to_sys(self.into())) })
    }
    /// CIELCh (D65) (`forma_color_to_lch`).
    fn to_lch(self) -> FormaLCh {
        let v = unsafe { f::forma_color_to_lch(to_sys(self.into())) };
        FormaLCh { l: v.l, c: v.c, h_deg: v.h_deg }
    }
    /// OKLab (`forma_color_to_oklab`).
    fn to_oklab(self) -> FormaOKLab {
        let v = unsafe { f::forma_color_to_oklab(to_sys(self.into())) };
        FormaOKLab { l: v.l, a: v.a, b: v.b }
    }
    /// OKLCh (`forma_color_to_oklch`).
    fn to_oklch(self) -> FormaOKLCh {
        let v = unsafe { f::forma_color_to_oklch(to_sys(self.into())) };
        FormaOKLCh { l: v.l, c: v.c, h_deg: v.h_deg }
    }
    /// HSL от sRGB-КОДИРОВАННОГО представления (`forma_color_to_hsl`).
    fn to_hsl(self) -> FormaHSL {
        let v = unsafe { f::forma_color_to_hsl(to_sys(self.into())) };
        FormaHSL { h_deg: v.h_deg, s: v.s, l: v.l }
    }
    /// HSV от sRGB-кодированного представления (`forma_color_to_hsv`).
    fn to_hsv(self) -> FormaHSV {
        let v = unsafe { f::forma_color_to_hsv(to_sys(self.into())) };
        FormaHSV { h_deg: v.h_deg, s: v.s, v: v.v }
    }
    /// HWB от sRGB-кодированного представления (`forma_color_to_hwb`).
    fn to_hwb(self) -> FormaHWB {
        let v = unsafe { f::forma_color_to_hwb(to_sys(self.into())) };
        FormaHWB { h_deg: v.h_deg, w: v.w, b: v.b }
    }
    /// Display P3-кодированное представление (`forma_color_to_display_p3`).
    fn to_display_p3(self) -> FormaDisplayP3 {
        let v = unsafe { f::forma_color_to_display_p3(to_sys(self.into())) };
        FormaDisplayP3 { r: v.r, g: v.g, b: v.b }
    }

    // --- операции (forma_color.h:219-244) ---

    /// Интерполяция (`forma_color_mix`): t клампится [0,1]; концевые точки
    /// возвращают вход байт-в-байт; `Unset`-пространство = Srgb; результат
    /// без гамут-клипа. Любой unset-аргумент -> None.
    fn mix<B: Into<Option<FormaColor>>>(self, b: B, t: f32, space: FormaColorMix) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe {
            f::forma_color_mix(to_sys(self.into()), to_sys(b.into()), t, space.to_sys())
        })
    }
    /// OKLab L += amount с клампом L в [0,1] после сдвига (`forma_color_lighten`).
    fn lighten(self, amount: f32) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_lighten(to_sys(self.into()), amount) })
    }
    /// OKLab L -= amount (`forma_color_darken`).
    fn darken(self, amount: f32) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_darken(to_sys(self.into()), amount) })
    }
    /// OKLCh C *= amount (CSS-семантика множителя, 1.0 = без изменений)
    /// (`forma_color_saturate`).
    fn saturate(self, amount: f32) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_saturate(to_sys(self.into()), amount) })
    }
    /// OKLCh h += amount_deg по модулю 360 (`forma_color_hue_rotate`).
    fn hue_rotate(self, amount_deg: f32) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_hue_rotate(to_sys(self.into()), amount_deg) })
    }
    /// Инверсия в sRGB-кодированном пространстве (CSS filter), альфа
    /// сохраняется (`forma_color_invert`).
    fn invert(self) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_invert(to_sys(self.into())) })
    }
    /// Обесцвечивание: OKLab C := 0, L и альфа сохраняются
    /// (`forma_color_grayscale`).
    fn grayscale(self) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_grayscale(to_sys(self.into())) })
    }
    /// Комплементарный: OKLCh h + 180, L и C сохраняются
    /// (`forma_color_complementary`).
    fn complementary(self) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_complementary(to_sys(self.into())) })
    }
    /// Source-over в линейном свете (`forma_color_over`); unset-аргумент -> None.
    fn over<D: Into<Option<FormaColor>>>(self, dst: D) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_over(to_sys(self.into()), to_sys(dst.into())) })
    }

    // --- метрики (forma_color.h:248-257) ---

    /// WCAG 2.x относительная светимость (`forma_color_luminance`); unset -> 0.
    fn luminance(self) -> f32 {
        unsafe { f::forma_color_luminance(to_sys(self.into())) }
    }
    /// WCAG-контраст [1,21] (`forma_color_contrast`); unset-аргумент -> светимость 0.
    fn contrast<B: Into<Option<FormaColor>>>(self, b: B) -> f32 {
        unsafe { f::forma_color_contrast(to_sys(self.into()), to_sys(b.into())) }
    }
    /// Перцептивное расстояние ΔEok (евклид в OKLab, `forma_color_distance`);
    /// unset-аргумент -> 0.
    fn distance<B: Into<Option<FormaColor>>>(self, b: B) -> f32 {
        unsafe { f::forma_color_distance(to_sys(self.into()), to_sys(b.into())) }
    }
    /// Точная метрика CIEDE2000 (Sharma 2005, `forma_color_delta_e2000`);
    /// unset-аргумент -> 0.
    fn delta_e2000<B: Into<Option<FormaColor>>>(self, b: B) -> f32 {
        unsafe { f::forma_color_delta_e2000(to_sys(self.into()), to_sys(b.into())) }
    }

    // --- предикаты (forma_color.h:259-276) ---

    /// Приблизительное сравнение distance(a,b) <= tol (`forma_color_close`);
    /// два unset-цвета равны при любом tol >= 0.
    fn close<B: Into<Option<FormaColor>>>(self, b: B, tol_deok: f32) -> bool {
        unsafe { f::forma_color_close(to_sys(self.into()), to_sys(b.into()), tol_deok) }
    }
    /// Членство в гамуте sRGB без допуска (`forma_color_in_srgb`);
    /// unset -> true (forma_color.h:265-268).
    fn in_srgb(self) -> bool {
        unsafe { f::forma_color_in_srgb(to_sys(self.into())) }
    }
    /// Явное приведение к гамуту sRGB через OKLCh-маппинг
    /// (`forma_color_clip_srgb`); в гамуте — без изменений, unset -> None.
    fn clip_srgb(self) -> Option<FormaColor> {
        FormaColor::from_sys(unsafe { f::forma_color_clip_srgb(to_sys(self.into())) })
    }

    // --- форматирование (forma_color.h:153-159) ---

    /// Форматирование в `#rrggbb`/`#rrggbbaa` (`forma_color_format_hex`) в
    /// буфер заданной ёмкости; сырой указатель наружу не отдаётся — буфер
    /// живёт в функции, результат — owned `String`. `capacity < 10` ядро
    /// отвергает (контракт: нужен `capacity >= 10`) -> `None`. unset
    /// форматируется ядром как `#00000000`.
    fn format_hex(self, capacity: usize) -> Option<String> {
        if capacity == 0 {
            return None;
        }
        let mut buf = vec![0u8; capacity];
        let ok = unsafe {
            f::forma_color_format_hex(
                to_sys(self.into()),
                buf.as_mut_ptr() as *mut std::os::raw::c_char,
                capacity,
            )
        };
        if !ok {
            return None;
        }
        let end = buf.iter().position(|&b| b == 0)?;
        String::from_utf8(buf[..end].to_vec()).ok()
    }

    /// Удобство поверх `format_hex`: ядро пишет не длиннее
    /// `"#rrggbbaa"` + NUL, поэтому ёмкость 10 заведомо достаточна
    /// (контракт forma_color.h:156); буфер стековый, аллокация одна —
    /// под `String`. Практически всегда `Some`; `String::new()` — только
    /// если ядро вернёт false, чего при ёмкости 10 по контракту быть не
    /// может.
    fn to_hex(self) -> String {
        let mut buf = [0u8; 10];
        let ok = unsafe {
            f::forma_color_format_hex(
                to_sys(self.into()),
                buf.as_mut_ptr() as *mut std::os::raw::c_char,
                buf.len(),
            )
        };
        if !ok {
            return String::new();
        }
        let end = buf.iter().position(|&b| b == 0).unwrap_or(0);
        String::from_utf8_lossy(&buf[..end]).into_owned()
    }
}

impl<T: Into<Option<FormaColor>> + Copy> FormaColorOps for T {}

// ---------------------------------------------------------------------------
// From/Into для носителей: оба направления идут через ядро.
// ---------------------------------------------------------------------------

/// Направление «носитель -> канон» = соответствующий конструктор ядра;
/// отказ ядра (NaN/±Inf) выражается `None`, поэтому цель — `Option<FormaColor>`.
impl From<FormaLinearRGB> for Option<FormaColor> {
    fn from(v: FormaLinearRGB) -> Self {
        FormaColor::linear_rgb(v.r, v.g, v.b)
    }
}
impl From<FormaXYZ> for Option<FormaColor> {
    fn from(v: FormaXYZ) -> Self {
        FormaColor::xyz(v.x, v.y, v.z, 1.0)
    }
}
impl From<FormaLab> for Option<FormaColor> {
    fn from(v: FormaLab) -> Self {
        FormaColor::lab(v.l, v.a, v.b, 1.0)
    }
}
impl From<FormaLCh> for Option<FormaColor> {
    fn from(v: FormaLCh) -> Self {
        FormaColor::lch(v.l, v.c, v.h_deg, 1.0)
    }
}
impl From<FormaOKLab> for Option<FormaColor> {
    fn from(v: FormaOKLab) -> Self {
        FormaColor::oklab(v.l, v.a, v.b, 1.0)
    }
}
impl From<FormaOKLCh> for Option<FormaColor> {
    fn from(v: FormaOKLCh) -> Self {
        FormaColor::oklch(v.l, v.c, v.h_deg, 1.0)
    }
}
impl From<FormaHSL> for Option<FormaColor> {
    fn from(v: FormaHSL) -> Self {
        FormaColor::hsl(v.h_deg, v.s, v.l)
    }
}
impl From<FormaHSV> for Option<FormaColor> {
    fn from(v: FormaHSV) -> Self {
        FormaColor::hsv(v.h_deg, v.s, v.v)
    }
}
impl From<FormaHWB> for Option<FormaColor> {
    fn from(v: FormaHWB) -> Self {
        FormaColor::hwb(v.h_deg, v.w, v.b)
    }
}
impl From<FormaDisplayP3> for Option<FormaColor> {
    fn from(v: FormaDisplayP3) -> Self {
        FormaColor::display_p3(v.r, v.g, v.b)
    }
}

/// Направление «канон -> носитель» = соответствующая декомпозиция ядра
/// (forma_color_to_*). Здесь несёт только установленный цвет; unset-вход
/// имитируется нулевой структурой тем же вызовом ядра через `None`
/// (`FormaColorOps::to_*`), а `From` на `FormaColor` даёт set-ветку.
impl From<FormaColor> for FormaLinearRGB {
    fn from(c: FormaColor) -> Self {
        c.to_linear()
    }
}
impl From<FormaColor> for FormaXYZ {
    fn from(c: FormaColor) -> Self {
        c.to_xyz()
    }
}
impl From<FormaColor> for FormaLab {
    fn from(c: FormaColor) -> Self {
        c.to_lab()
    }
}
impl From<FormaColor> for FormaLCh {
    fn from(c: FormaColor) -> Self {
        c.to_lch()
    }
}
impl From<FormaColor> for FormaOKLab {
    fn from(c: FormaColor) -> Self {
        c.to_oklab()
    }
}
impl From<FormaColor> for FormaOKLCh {
    fn from(c: FormaColor) -> Self {
        c.to_oklch()
    }
}
impl From<FormaColor> for FormaHSL {
    fn from(c: FormaColor) -> Self {
        c.to_hsl()
    }
}
impl From<FormaColor> for FormaHSV {
    fn from(c: FormaColor) -> Self {
        c.to_hsv()
    }
}
impl From<FormaColor> for FormaHWB {
    fn from(c: FormaColor) -> Self {
        c.to_hwb()
    }
}
impl From<FormaColor> for FormaDisplayP3 {
    fn from(c: FormaColor) -> Self {
        c.to_display_p3()
    }
}
