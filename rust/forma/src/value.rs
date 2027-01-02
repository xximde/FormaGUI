//! Предметные типы значения — зеркала доменных типов публичного C API.
//!
//! Типы остаются **раздельными**, как в C.
//! `FormaSpacing` и `FormaPadding` не объединяются: в ядре padding задаёт
//! внутренние отступы по четырём сторонам (`forma_box.c:311-312, 454,
//! 550-554, 619-620`), а spacing — расстояние между соседними детьми по
//! главной оси, выбираемой направлением контейнера (`forma_box.c:306-308,
//! 374-375, 806-807`); перекрёстное применение интервала фиксируется
//! диагностикой `FORMA_DIAG_REASON_SPACING_CROSS_IGNORED = 80`.
//!
//! Unset-семантика зеркал: тип несет флаг `set` внутри себя — точное зеркало
//! C-структуры (`{value, set}`, zero-init = unset). Конструкторы с именами C
//! (`forma_bool`, `forma_color_linear_rgba`, …) дают `set: true`, поля
//! конфигураций пишутся литералом `close_on_escape: forma_bool(true)`
//! (Р-13: внешнее `Option<T>` дублировало unset-семантику типа — два
//! представления одного состояния запрещены; исключение сохранено там, где
//! unset-семантики у типа нет вовсе — `FormaPos::Unset`,
//! `FormaSpinnerSelection::Unset`, решение A3.2/A2.3). Readback (`forma_*_get`)
//! — единственное место с внешним `Option`: это конверсия в направлении
//! чтения, а не вторая запись состояния. Не все зеркала несут `set` в Rust:
//! его несут типы, употреблённые как поля рукописных конфигураций
//! (`FormaBool`, `FormaColor`, `FormaRounding`, `FormaText`); остальные
//! (`FormaFloat`, `FormaMetric`, `FormaCount`, `FormaDuration`,
//! `FormaPadding`, `FormaSpacing`) поднимаются в конфигурации узлов
//! генератором через `impl Into<T>` и остаются value-only.

use forma_sys as f;
use crate::font::FormaFont;

/// Точная копия `FormaColor` (forma_color.h:50-56): RGBA в линейном свете,
/// straight (не premultiplied) альфа, примары sRGB/D65, каналы не клампятся.
///
/// Имена полей совпадают с C (`r/g/b/a/set`). Zero-init = `forma_color_unset()`
/// (`Default`). Конструкторы с именами C (`forma_color_linear_rgba`,
/// `forma_color_rgba` и `From`-имплы) дают `set: true`; обратное чтение
/// (`from_sys`) — `Option` при `set == false`. Структурный литерал без `set`
/// даёт unset — та же семантика, что у C-инициализатора без `.set`.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaColor {
    pub r: f32,
    pub g: f32,
    pub b: f32,
    pub a: f32,
    pub set: bool,
}

impl FormaColor {
    /// Явно установленный прозрачный чёрный (`set: true`) — фон «без рисования»,
    /// в отличие от unset («стиль по умолчанию»).
    pub const fn transparent() -> Self {
        Self { r: 0.0, g: 0.0, b: 0.0, a: 0.0, set: true }
    }
    /// `#rrggbb` / `#rrggbbaa` (нижний регистр, `#` обязателен — контракт
    /// `forma_color_hex`); некорректный ввод даёт `None` (в C — unset).
    pub fn from_hex(s: &str) -> Option<Self> {
        let b = s.as_bytes();
        if b.len() != 7 && b.len() != 9 {
            return None;
        }
        if b[0] != b'#' || !b[1..].iter().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(c)) {
            return None;
        }
        let mut buf = [0u8; 10];
        buf[..b.len()].copy_from_slice(b);
        let c = unsafe { f::forma_color_hex(buf.as_ptr() as *const std::os::raw::c_char) };
        FormaColor::from_sys(c)
    }
    /// В C-структуру: четыре канала + флаг как есть. `set: false` уходит в ядро
    /// unset — «не задано», совпадает с `forma_color_unset()`.
    pub(crate) fn to_sys(self) -> f::FormaColor {
        f::FormaColor { r: self.r, g: self.g, b: self.b, a: self.a, set: self.set }
    }
    /// Обратное чтение: `set == false` (`forma_color_unset()`) => `None`.
    pub(crate) fn from_sys(v: f::FormaColor) -> Option<Self> {
        v.set.then_some(Self { r: v.r, g: v.g, b: v.b, a: v.a, set: true })
    }
}

/// `forma_color_linear_rgba` (forma_color.h): каналы в линейном свете, без
/// клампа; NaN/±Inf ядро переводит в unset (`None`).
pub fn forma_color_linear_rgba(r: f32, g: f32, b: f32, a: f32) -> Option<FormaColor> {
    FormaColor::from_sys(unsafe { f::forma_color_linear_rgba(r, g, b, a) })
}

/// `forma_color_linear_rgb` (forma_color.h): непрозрачный линейный цвет.
pub fn forma_color_linear_rgb(r: f32, g: f32, b: f32) -> Option<FormaColor> {
    FormaColor::from_sys(unsafe { f::forma_color_linear_rgb(r, g, b) })
}

/// `(r, g, b, a)` в линейном свете; каналы как есть, без клампа и валидации
/// (валидацию даёт `crate::color`).
impl From<[f32; 4]> for FormaColor {
    fn from(v: [f32; 4]) -> Self {
        Self { r: v[0], g: v[1], b: v[2], a: v[3], set: true }
    }
}
/// Байты sRGB `[r, g, b, a]` — явный 8-битный источник (`forma_color_rgba`).
impl From<[u8; 4]> for FormaColor {
    fn from(v: [u8; 4]) -> Self {
        let c = unsafe { f::forma_color_rgba(v[0], v[1], v[2], v[3]) };
        Self { r: c.r, g: c.g, b: c.b, a: c.a, set: true }
    }
}
/// Непрозрачный sRGB `[r, g, b]` (`forma_color_rgb`).
impl From<[u8; 3]> for FormaColor {
    fn from(v: [u8; 3]) -> Self {
        let c = unsafe { f::forma_color_rgb(v[0], v[1], v[2]) };
        Self { r: c.r, g: c.g, b: c.b, a: c.a, set: true }
    }
}
/// Шестнадцатеричная запись `#rrggbb` / `#rrggbbaa`. Буквенный регистр не значим; неверный ввод даёт `FormaError`.
impl TryFrom<&str> for FormaColor {
    type Error = crate::error::FormaError;
    fn try_from(s: &str) -> Result<Self, Self::Error> {
        FormaColor::from_hex(s).ok_or(crate::error::FormaError::BadColor(s.to_string()))
    }
}

// --- скалярные доменные типы (forma_types.h) ---------------------------------
//
// Именованные зеркала скалярных доменов C: имя типа = имя C, конструктор —
// свободная функция с именем C (единственный ктор). `set` в Rust-типе несут
// только зеркала, употреблённые как поля рукописных конфигураций
// (`FormaBool`, `FormaRounding` — Р-13); остальные остаются value-only:
// их unset выражает внешнее `Option`/`impl Into<T>` генератора узлов.

/// `FormaBool` (forma_types.h:31-35): булевское свойство, отличимое от
/// «не задано». Zero-init = unset (`Default`); `forma_bool(v)` и `From<bool>`
/// — явно установленное значение, включая `forma_bool(false)`.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub struct FormaBool {
    pub value: bool,
    pub set: bool,
}

/// `FormaFloat` (forma_types.h:41-45): вес и прочие float-свойства.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct FormaFloat {
    pub value: f32,
}

/// `FormaMetric` (forma_types.h:50-56): метрические свойства в px.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct FormaMetric {
    pub value: f32,
}

/// `FormaRounding` (forma_types.h:83-87): радиус скругления; `set` —
/// как у [`FormaBool`] (Р-13).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaRounding {
    pub value: f32,
    pub set: bool,
}

/// `FormaCount` (forma_types.h:95-101): счётчик, где `forma_count(0)` отличим
/// от отсутствия значения.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FormaCount {
    pub value: usize,
}

/// `FormaDuration` (forma_types.h:107-120): длительность в секундах; кторы
/// C `forma_duration_ms`/`forma_duration_sec`.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct FormaDuration {
    pub seconds: f64,
}

pub fn forma_bool(value: bool) -> FormaBool {
    FormaBool { value, set: true }
}
pub fn forma_float(value: f32) -> FormaFloat {
    FormaFloat { value }
}
pub fn forma_metric(value: f32) -> FormaMetric {
    FormaMetric { value }
}
pub fn forma_rounding(value: f32) -> FormaRounding {
    FormaRounding { value, set: true }
}
pub fn forma_count(value: usize) -> FormaCount {
    FormaCount { value }
}
/// `forma_string` (forma_types.h:63-73): строка-значение (`set: true`);
/// в конфигурациях — прямое значение поля: `title: forma_string("заголовок")`.
pub fn forma_string(value: impl Into<FormaText>) -> FormaText {
    value.into()
}

impl FormaDuration {
    pub const fn ms(milliseconds: f64) -> Self {
        Self { seconds: milliseconds / 1000.0 }
    }
    pub const fn sec(seconds: f64) -> Self {
        Self { seconds }
    }
}

impl FormaBool {
    pub(crate) fn to_sys(self) -> f::FormaBool {
        f::FormaBool { value: self.value, set: self.set }
    }
}
impl FormaFloat {
    pub(crate) fn to_sys(self) -> f::FormaFloat {
        f::FormaFloat { value: self.value, set: true }
    }
}
impl FormaMetric {
    pub(crate) fn to_sys(self) -> f::FormaMetric {
        f::FormaMetric { value: self.value, set: true }
    }
}
impl FormaRounding {
    pub(crate) fn to_sys(self) -> f::FormaRounding {
        f::FormaRounding { value: self.value, set: self.set }
    }
}
impl FormaCount {
    pub(crate) fn to_sys(self) -> f::FormaCount {
        f::FormaCount { value: self.value, set: true }
    }
}
impl FormaDuration {
    pub(crate) fn to_sys(self) -> f::FormaDuration {
        f::FormaDuration { seconds: self.seconds, set: true }
    }
}

impl From<bool> for FormaBool {
    fn from(value: bool) -> Self {
        Self { value, set: true }
    }
}
impl From<f32> for FormaFloat {
    fn from(value: f32) -> Self {
        Self { value }
    }
}
impl From<f32> for FormaMetric {
    fn from(value: f32) -> Self {
        Self { value }
    }
}
impl From<f32> for FormaRounding {
    fn from(value: f32) -> Self {
        Self { value, set: true }
    }
}
impl From<usize> for FormaCount {
    fn from(value: usize) -> Self {
        Self { value }
    }
}

/// `FormaBorder` (forma_types.h:252-258): рамка; у самой структуры C флага
/// `set` нет — оба поля независимы и каждое может быть unset
/// (ядро: forma_button.c:287-288,377 — цвет/ширина читаются независимо).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaBorder {
    pub color: Option<FormaColor>,
    pub width: Option<FormaMetric>,
}

/// `forma_border` (forma_types.h:258). Независимость сторон — `None` у поля
/// = unset в C (`forma_color_unset`/нулевая ширина).
pub fn forma_border(color: Option<FormaColor>, width: Option<FormaMetric>) -> FormaBorder {
    FormaBorder { color, width }
}

impl FormaBorder {
    pub(crate) fn to_sys(self) -> f::FormaBorder {
        f::FormaBorder {
            color: self.color.map_or_else(f::FormaColor::default, FormaColor::to_sys),
            width: self.width.map_or_else(f::FormaMetric::default, FormaMetric::to_sys),
        }
    }
    pub(crate) fn from_sys(v: f::FormaBorder) -> Option<Self> {
        Some(Self { color: FormaColor::from_sys(v.color), width: metric(v.width) })
    }
}

// FormaDirection, FormaJustify, FormaHorizontalAlign, FormaVerticalAlign,
// FormaTextOverflow, FormaInputFilter, FormaInputCaret, FormaImageFit,
// FormaSeparatorStyle, FormaSeparatorOrientation, FormaSizeMode — см.
// gen_enums.rs: они генерируются из заголовков (safegen.py), чтобы имена
// участников и числовые значения не расходились с C.

/// Политика размера по одной оси. В C это плоская структура
/// `{FormaSizeMode mode; float value; bool set}`; в Rust — enum, потому что
/// `value` осмысленна не для каждого режима.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub enum FormaSize {
    #[default]
    Auto,
    Fill,
    Fixed(f32),
    /// Доля доступной области родителя по этой оси; ядро ограничивает
    /// диапазон 0..=1000.0 (forma_types.h:156-170).
    Percent(f32),
}

impl FormaSize {
    pub const fn auto() -> Self {
        Self::Auto
    }
    pub const fn fill() -> Self {
        Self::Fill
    }
    pub const fn fixed(v: f32) -> Self {
        Self::Fixed(v)
    }
    pub const fn percent(v: f32) -> Self {
        Self::Percent(v)
    }
    pub(crate) fn to_sys(self) -> f::FormaSize {
        match self {
            Self::Auto => f::FormaSize { mode: f::FORMA_SIZE_AUTO, value: 0.0, set: true },
            Self::Fill => f::FormaSize { mode: f::FORMA_SIZE_FILL, value: 0.0, set: true },
            Self::Fixed(v) => f::FormaSize { mode: f::FORMA_SIZE_FIXED, value: v, set: true },
            Self::Percent(v) => f::FormaSize { mode: f::FORMA_SIZE_PERCENT, value: v, set: true },
        }
    }
}

impl From<f32> for FormaSize {
    fn from(v: f32) -> Self {
        Self::Fixed(v)
    }
}
impl From<i32> for FormaSize {
    fn from(v: i32) -> Self {
        Self::Fixed(v as f32)
    }
}

/// Внутренние отступы по четырём сторонам, px (`FormaPadding`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaPadding {
    pub top: f32,
    pub right: f32,
    pub bottom: f32,
    pub left: f32,
}

impl FormaPadding {
    /// Все четыре стороны — `forma_padding` (forma_types.h:142).
    pub const fn padding(v: f32) -> Self {
        Self { top: v, right: v, bottom: v, left: v }
    }
    /// left/right = x, top/bottom = y — `forma_padding_xy`.
    pub const fn xy(x: f32, y: f32) -> Self {
        Self { top: y, right: x, bottom: y, left: x }
    }
    /// Порядок top, right, bottom, left — `forma_padding_trbl`.
    pub const fn trbl(top: f32, right: f32, bottom: f32, left: f32) -> Self {
        Self { top, right, bottom, left }
    }
    pub(crate) fn to_sys(self) -> f::FormaPadding {
        f::FormaPadding { top: self.top, right: self.right, bottom: self.bottom, left: self.left, set: true }
    }
}

impl From<f32> for FormaPadding {
    fn from(v: f32) -> Self {
        Self::padding(v)
    }
}

/// `forma_padding` (forma_types.h:142) — все четыре стороны.
pub fn forma_padding(value: f32) -> FormaPadding {
    FormaPadding::padding(value)
}

/// Расстояние между соседними детьми по главной оси, px (`FormaSpacing`).
/// Отдельный тип намеренно сохранён: см. шапку модуля.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaSpacing {
    pub value: f32,
}

/// `forma_spacing` (forma_types.h:160) — единственный ктор.
pub fn forma_spacing(value: f32) -> FormaSpacing {
    FormaSpacing { value }
}

impl FormaSpacing {
    pub(crate) fn to_sys(self) -> f::FormaSpacing {
        f::FormaSpacing { value: self.value, set: true }
    }
}

impl From<f32> for FormaSpacing {
    fn from(v: f32) -> Self {
        forma_spacing(v)
    }
}

/// `FormaConstraints` (forma_types.h:262-282): четыре независимых
/// `FormaMetric`; в C агрегат с designated-инициализацией, здесь —
/// билдер с теми же полями.

/// Положение по оси (`FormaPos` в forma_types.h:283-317): режим + смещение.
/// `Unset` — ось «не задана» (C: нулевая `FormaPos`, `set == false`): для
/// бай-знач аргументов вроде `forma_floatwin_set_position` это «сохранить
/// текущее значение оси» (forma_floatwin.h:149,163). `Center` несёт значение
/// C — долю области привязки (forma_types.h:315).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub enum FormaPos {
    /// Ось не задана (C: `set == false`) — «сохранить текущее значение».
    #[default]
    Unset,
    Px(f32),
    Percent(f32),
    Center(f32),
    End(f32),
    Outset(f32),
}

impl FormaPos {
    pub const fn unset() -> Self {
        Self::Unset
    }
    pub(crate) fn to_sys(self) -> f::FormaPos {
        match self {
            Self::Unset => f::FormaPos { mode: f::FORMA_POS_PX, value: 0.0, set: false },
            Self::Px(v) => f::FormaPos { mode: f::FORMA_POS_PX, value: v, set: true },
            Self::Percent(v) => f::FormaPos { mode: f::FORMA_POS_PERCENT, value: v, set: true },
            Self::Center(v) => f::FormaPos { mode: f::FORMA_POS_CENTER, value: v, set: true },
            Self::End(v) => f::FormaPos { mode: f::FORMA_POS_END, value: v, set: true },
            Self::Outset(v) => f::FormaPos { mode: f::FORMA_POS_OUTSET, value: v, set: true },
        }
    }
}

impl From<f32> for FormaPos {
    fn from(v: f32) -> Self {
        Self::Px(v)
    }
}

/// Заимствованная UTF-8 строка C (`FormaString`) с владением на стороне Rust.
///
/// Указатель в C-дескрипторе обязан пережить `forma_ui_build`; `FormaText`
/// хранит данные сам (`Box<CStr>` для динамических строк) или одолживает
/// статистику на `'static` (нулевая стоимость для литералов). `Unset` —
/// `FormaString.set == false`: значение по умолчанию в create-конфигурациях
/// и «не менять» в set-функциях; явная пустая строка — `forma_string("")`
/// (в C заголовке та же пара состояний: unset и `forma_string(NULL)` дают
/// один эффект — пустую строку).
#[derive(Clone, Debug, PartialEq, Eq, Default)]
pub enum FormaText {
    /// Не задано (`set == false`).
    #[default]
    Unset,
    Static(&'static std::ffi::CStr),
    Owned(Box<std::ffi::CStr>),
}

impl FormaText {
    pub fn as_cstr(&self) -> &std::ffi::CStr {
        match self {
            Self::Static(s) => s,
            Self::Owned(s) => s,
            Self::Unset => c"",
        }
    }
    pub(crate) fn to_sys(&self) -> f::FormaString {
        match self {
            Self::Unset => f::FormaString { value: std::ptr::null(), set: false },
            _ => f::FormaString { value: self.as_cstr().as_ptr(), set: true },
        }
    }
}

impl From<&'static std::ffi::CStr> for FormaText {
    fn from(s: &'static std::ffi::CStr) -> Self {
        Self::Static(s)
    }
}
impl From<String> for FormaText {
    fn from(s: String) -> Self {
        Self::Owned(std::ffi::CString::new(s).unwrap_or_default().into_boxed_c_str())
    }
}
impl From<&str> for FormaText {
    fn from(s: &str) -> Self {
        Self::Owned(std::ffi::CString::new(s).unwrap_or_default().into_boxed_c_str())
    }
}
impl From<Box<std::ffi::CStr>> for FormaText {
    fn from(s: Box<std::ffi::CStr>) -> Self {
        Self::Owned(s)
    }
}
/// `'static`-строка без аллокации: `FormaText::of(c"текст")`.
impl FormaText {
    pub fn of(s: &'static std::ffi::CStr) -> Self {
        Self::Static(s)
    }
}

// --- зеркала агрегатов, используемых императивным слоем ---------------------

impl FormaSize {
    /// Обратное преобразование из C-структуры. `set == false` (значение не
    /// задано) и неизвестный режим дают `None`: SDK не выдумывает смысл.
    /// Ветка `set == false` защитная: ядро хранит dimensions только
    /// полностью-set — init обе оси `forma_size_auto()` (forma_widget.c:110),
    /// каждый писатель требует `forma_required_size_valid` либо гардится
    /// `forma_size_is_set`/`forma_widget_resolve_size` (forma_box.c:85-92,
    /// forma_float.c:91-103, forma_button.c:295, 329-331).
    pub(crate) fn from_sys(v: f::FormaSize) -> Option<Self> {
        if !v.set {
            return None;
        }
        match v.mode {
            f::FORMA_SIZE_AUTO => Some(Self::Auto),
            f::FORMA_SIZE_FILL => Some(Self::Fill),
            f::FORMA_SIZE_FIXED => Some(Self::Fixed(v.value)),
            f::FORMA_SIZE_PERCENT => Some(Self::Percent(v.value)),
            _ => None,
        }
    }
}

// --- обратные зеркала для readback'а императивного слоя ----------------------
//
// Нужны `forma_*_get`: ядро заполняет C-структуру, слой обязан перевести её в
// безопасные типы, не выдавая наружу ни одного указателя. `set == false`
// означает «свойство не задано», а не ноль, поэтому оно даёт `None`.

/// `FormaMetric`/`FormaFloat`/`FormaRounding`: значение только если оно задано.
pub(crate) fn metric(m: f::FormaMetric) -> Option<FormaMetric> {
    m.set.then_some(FormaMetric { value: m.value })
}

pub(crate) fn float(v: f::FormaFloat) -> Option<FormaFloat> {
    v.set.then_some(FormaFloat { value: v.value })
}

pub(crate) fn rounding(v: f::FormaRounding) -> Option<FormaRounding> {
    v.set.then_some(FormaRounding { value: v.value, set: true })
}

pub(crate) fn bool(v: f::FormaBool) -> Option<FormaBool> {
    v.set.then_some(FormaBool { value: v.value, set: true })
}

pub(crate) fn count(v: f::FormaCount) -> Option<FormaCount> {
    v.set.then_some(FormaCount { value: v.value })
}

pub(crate) fn duration(v: f::FormaDuration) -> Option<FormaDuration> {
    v.set.then_some(FormaDuration { seconds: v.seconds })
}

impl FormaPos {
    /// Обратное преобразование `FormaPos`: unset и неизвестный режим
    /// со стороны C дают `Unset` (единственное выражение «не задано» —
    /// внешнего `Option` у типа нет, решение A3.2/A2.3).
    pub(crate) fn from_sys(v: f::FormaPos) -> Self {
        if !v.set {
            return Self::Unset;
        }
        match v.mode {
            f::FORMA_POS_PX => Self::Px(v.value),
            f::FORMA_POS_PERCENT => Self::Percent(v.value),
            f::FORMA_POS_CENTER => Self::Center(v.value),
            f::FORMA_POS_END => Self::End(v.value),
            f::FORMA_POS_OUTSET => Self::Outset(v.value),
            _ => Self::Unset,
        }
    }
}

impl FormaPadding {
    pub(crate) fn from_sys(v: f::FormaPadding) -> Option<Self> {
        v.set.then(|| Self { top: v.top, right: v.right, bottom: v.bottom, left: v.left })
    }
}

impl FormaSpacing {
    pub(crate) fn from_sys(v: f::FormaSpacing) -> Option<Self> {
        v.set.then(|| Self { value: v.value })
    }
}

impl FormaConstraints {
    pub(crate) fn from_sys(v: f::FormaConstraints) -> Self {
        Self {
            min_width: metric(v.min_width),
            max_width: metric(v.max_width),
            min_height: metric(v.min_height),
            max_height: metric(v.max_height),
        }
    }
}

impl FormaText {
    /// Копирует строку из C-памяти. Указатель `FormaString` валиден только
    /// внутри вызова ядра, поэтому readback обязан владеть данными;
    /// `forma_string(NULL)` — заданная пустая строка, а не «не задано».
    ///
    /// # Safety
    /// Вызывается только для `value`, полученного из ядра на время вызова.
    pub(crate) unsafe fn from_sys(v: f::FormaString) -> Option<Self> {
        if !v.set {
            return None;
        }
        if v.value.is_null() {
            return Some(Self::Owned(std::ffi::CString::new("").unwrap().into_boxed_c_str()));
        }
        Some(Self::Owned(unsafe { std::ffi::CStr::from_ptr(v.value) }.to_owned().into_boxed_c_str()))
    }
}

/// Парные ограничения размера: `FormaDimensions` (ширина + высота).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaDimensions {
    pub width: FormaSize,
    pub height: FormaSize,
}

impl FormaDimensions {
    pub fn new(w: impl Into<FormaSize>, h: impl Into<FormaSize>) -> Self {
        Self { width: w.into(), height: h.into() }
    }
    pub(crate) fn to_sys(self) -> f::FormaDimensions {
        f::FormaDimensions { width: self.width.to_sys(), height: self.height.to_sys() }
    }
    pub(crate) fn from_sys(v: f::FormaDimensions) -> Option<Self> {
        Some(Self { width: FormaSize::from_sys(v.width)?, height: FormaSize::from_sys(v.height)? })
    }
}

/// Прямоугольник в логических пикселях (`FormaRect`): ровно те же четыре поля,
/// что в C; обратное преобразование безопасно, т.к. указатель out-параметра
/// не переходит в Rust (безопасный слой не отдаёт сырых указателей).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaRect {
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
}

impl FormaRect {
    pub(crate) fn from_sys(v: f::FormaRect) -> Self {
        Self { x: v.x, y: v.y, width: v.width, height: v.height }
    }
    pub fn contains(&self, px: f32, py: f32) -> bool {
        px >= self.x && py >= self.y && px < self.x + self.width && py < self.y + self.height
    }
}

/// Границы размера: `FormaConstraints` (четыре независимых `FormaMetric`).
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaConstraints {
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
}

impl FormaConstraints {
    pub fn new() -> Self { Self::default() }
    pub fn min_width(mut self, v: impl Into<FormaMetric>) -> Self { self.min_width = Some(v.into()); self }
    pub fn max_width(mut self, v: impl Into<FormaMetric>) -> Self { self.max_width = Some(v.into()); self }
    pub fn min_height(mut self, v: impl Into<FormaMetric>) -> Self { self.min_height = Some(v.into()); self }
    pub fn max_height(mut self, v: impl Into<FormaMetric>) -> Self { self.max_height = Some(v.into()); self }

    pub(crate) fn to_sys(self) -> f::FormaConstraints {
        let mut c = f::FormaConstraints::default();
        if let Some(v) = self.min_width { c.min_width = v.to_sys(); }
        if let Some(v) = self.max_width { c.max_width = v.to_sys(); }
        if let Some(v) = self.min_height { c.min_height = v.to_sys(); }
        if let Some(v) = self.max_height { c.max_height = v.to_sys(); }
        c
    }
}

// --- домены составных свойств: шрифт, спиннер, регион изображения, эффекты ---

/// Ссылка на шрифт в конфигурации — зеркало `FormaFontRef` (sys bindings.rs:585).
/// Три состояния C `FormaFontRef{value, set}`: unset (`None` у пропа),
/// явный сброс к шрифту по умолчанию (set + NULL) и конкретный шрифт.
#[derive(Clone, Debug)]
pub enum FormaFontRef {
    /// set + NULL: явный сброс к родительскому/дефолтному шрифту.
    Default,
    /// set + указатель: конкретный шрифт.
    Font(FormaFont),
}

impl From<&FormaFont> for FormaFontRef {
    fn from(f: &FormaFont) -> Self {
        Self::Font(f.clone())
    }
}
impl From<FormaFont> for FormaFontRef {
    fn from(f: FormaFont) -> Self {
        Self::Font(f)
    }
}
impl FormaFontRef {
    pub(crate) fn to_sys(self) -> f::FormaFontRef {
        match self {
            Self::Default => f::FormaFontRef { value: std::ptr::null_mut(), set: true },
            Self::Font(font) => f::FormaFontRef { value: font.as_raw(), set: true },
        }
    }
}

/// Выделение элемента спиннера — зеркало `FormaSpinnerSelection`
/// (sys bindings.rs:954; `FORMA_SPINNER_NO_SELECTION = SIZE_MAX`,
/// forma_spinner.h:15). Решение A3.2: три состояния внутри доменного
/// типа, внешнего `Option` нет. `Unset` — «не менять выделение»
/// (C `set == false`, конфиг-поле не трогает текущее значение ядра);
/// `None` — явное снятие выделения (set + NO_SELECTION).
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub enum FormaSpinnerSelection {
    /// Не менять выделение (C `set == false`).
    #[default]
    Unset,
    /// Явное снятие выделения (set + NO_SELECTION).
    None,
    /// Выделенный индекс (set + индекс; валидность проверяет ядро,
    /// forma_spinner.c:334).
    Index(usize),
}

impl From<usize> for FormaSpinnerSelection {
    fn from(index: usize) -> Self {
        Self::Index(index)
    }
}

impl FormaSpinnerSelection {
    pub(crate) fn to_sys(self) -> f::FormaSpinnerSelection {
        match self {
            // NO_SELECTION в bindings не экспортируется (макрос на SIZE_MAX).
            Self::Unset => f::FormaSpinnerSelection { index: usize::MAX, set: false },
            Self::None => f::FormaSpinnerSelection { index: usize::MAX, set: true },
            Self::Index(i) => f::FormaSpinnerSelection { index: i, set: true },
        }
    }
    pub(crate) fn from_sys(v: f::FormaSpinnerSelection) -> Self {
        if !v.set {
            return Self::Unset;
        }
        if v.index == usize::MAX {
            Self::None
        } else {
            Self::Index(v.index)
        }
    }
}

/// Регион источника изображения — зеркало `FormaImageRegion` (sys
/// bindings.rs:648). Значения НОРМАЛИЗОВАННЫЕ, 0..1 от размера источника
/// (forma_image.c:96-100; комментарий forma_image.h:19 «в пикселях» устарел —
/// дефект документации ядра, зафиксирован в отчёте блока A).
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct FormaImageRegion {
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
}

/// `forma_image_region` (forma_image.h) — единственный ктор.
pub fn forma_image_region(x: f32, y: f32, width: f32, height: f32) -> FormaImageRegion {
    FormaImageRegion { x, y, width, height }
}

impl FormaImageRegion {
    pub(crate) fn to_sys(self) -> f::FormaImageRegion {
        f::FormaImageRegion { x: self.x, y: self.y, width: self.width, height: self.height, set: true }
    }
    pub(crate) fn from_sys(v: f::FormaImageRegion) -> Option<Self> {
        v.set.then_some(Self { x: v.x, y: v.y, width: v.width, height: v.height })
    }
}

/// Эффект — зеркало `FormaEffect` (forma_effect.h; sys bindings.rs:471).
/// C — структура с type + union; Rust — enum, union не поднимается наружу.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum FormaEffect {
    /// `FORMA_EFFECT_GAUSS_BACKDROP`: размытие фона; радиус валидирует ядро
    /// (0..=64, FORMA_GAUSS_BACKDROP_MAX_RADIUS).
    GaussBackdrop(FormaMetric),
}

/// `forma_effect_gauss_backdrop` (forma_effect.h).
pub fn forma_effect_gauss_backdrop(radius: impl Into<FormaMetric>) -> FormaEffect {
    FormaEffect::GaussBackdrop(radius.into())
}

impl FormaEffect {
    pub(crate) fn to_sys(self) -> f::FormaEffect {
        match self {
            Self::GaussBackdrop(radius) => f::FormaEffect {
                type_: f::FORMA_EFFECT_GAUSS_BACKDROP,
                value: f::FormaEffect_value {
                    gauss_backdrop: f::FormaEffect_value_gauss_backdrop { radius: radius.to_sys() },
                },
            },
        }
    }
}

/// Readback массива эффектов (`forma_*_get`): `set:false` -> None, пустой
/// массив остаётся пустым вектором (явная очистка читается как «эффектов нет»).
/// Эффект неизвестного ядерного типа (будущее ядро, старый SDK) пропускается —
/// SDK не выдумывает смысл для незнакомого дискриминанта.
pub(crate) unsafe fn effects_from_sys(v: f::FormaEffects) -> Option<Vec<FormaEffect>> {
    if !v.set {
        return None;
    }
    if v.count == 0 || v.items.is_null() {
        return Some(Vec::new());
    }
    let mut out = Vec::new();
    for i in 0..v.count {
        let e = *v.items.add(i);
        if e.type_ == f::FORMA_EFFECT_GAUSS_BACKDROP {
            out.push(FormaEffect::GaussBackdrop(FormaMetric {
                value: e.value.gauss_backdrop.radius.value,
            }));
        }
    }
    Some(out)
}

/// Readback массива значений спиннера: строки копируются во владение Rust.
pub(crate) unsafe fn values_from_sys(v: f::FormaSpinnerValues) -> Option<Vec<FormaText>> {
    if !v.set {
        return None;
    }
    if v.count == 0 || v.items.is_null() {
        return Some(Vec::new());
    }
    let mut out = Vec::with_capacity(v.count);
    for i in 0..v.count {
        let p = *v.items.add(i);
        if p.is_null() {
            continue;
        }
        out.push(FormaText::Owned(std::ffi::CStr::from_ptr(p).into()));
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A1.1: `forma_count(0)` — валидное явное значение, не «не задано»:
    /// в C-структуру уходит `set=true`. Ядро читает 0 и unset одинаково
    /// (forma_input.c:344 — readback их не различает), поэтому контракт
    /// проверяется только в направлении записи.
    #[test]
    fn count_zero_is_explicit_not_unset() {
        let c = forma_count(0).to_sys();
        assert!(c.set, "forma_count(0) обязан помечать значение установленным");
        assert_eq!(c.value, 0);
        assert_eq!(forma_count(7).to_sys().value, 7);
    }
}
