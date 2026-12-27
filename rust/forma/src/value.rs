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
//! Unset-семантика C-обёрток (`{value, set}`) передаётся типом `Option<T>`:
//! `None` = «не менять/значение по умолчанию», `Some(v)` = явно установленное
//! значение, включая 0 и `false`. Это единственное место, где Rust-обёртка
//! меняет способ выражения unset; представление в памяти (и ABI) остаётся
//! C-структурой с флагом `set`.

use forma_sys as f;

/// Точная копия `FormaColor` (forma_color.h:50-56): RGBA в линейном свете,
/// straight (не premultiplied) альфа, примары sRGB/D65, каналы не клампятся.
///
/// Имена полей совпадают с C (`r/g/b/a`). Пятое C-поле `set` в безопасном типе
/// не дублируется: «значение не задано» выражено отсутствием значения —
/// `Option<FormaColor>` (`None` <=> `forma_color_unset()`), как и для
/// `FormaSize`/`FormaPos`/`FormaMetric`. Поэтому конструктор всегда даёт
/// установленный цвет, а `from_sys` возвращает `None` при `set == false`.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaColor {
    pub r: f32,
    pub g: f32,
    pub b: f32,
    pub a: f32,
}

impl FormaColor {
    /// Линейные каналы как есть — эквивалент `FORMA_COLOR(r,g,b,a)` /
    /// `forma_color_linear_rgba`.
    pub const fn rgba(r: f32, g: f32, b: f32, a: f32) -> Self {
        Self { r, g, b, a }
    }
    pub const fn rgb(r: f32, g: f32, b: f32) -> Self {
        Self { r, g, b, a: 1.0 }
    }
    /// Прозрачный чёрный — значение по умолчанию нулевой инициализации C.
    pub const fn transparent() -> Self {
        Self { r: 0.0, g: 0.0, b: 0.0, a: 0.0 }
    }
    /// 8-битные sRGB-каналы. Конвертацию sRGB→линейный свет выполняет ядро
    /// (`forma_color_rgba`), SDK не дублирует математику ядра.
    /// Каналы конечны по построению, поэтому ядро возвращает `set == true`
    /// всегда — читать `set` здесь не нужно.
    pub fn from_srgb8(r: u8, g: u8, b: u8, a: u8) -> Self {
        let v = unsafe { f::forma_color_rgba(r, g, b, a) };
        Self { r: v.r, g: v.g, b: v.b, a: v.a }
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
    /// В C-структуру: четыре канала + `set = true`, т.е. ровно та пара
    /// (значение, флаг), что уходит в designated-initializer `'FormaColor`' c
    /// явным цветом. «Не задано» выражается отсутствием значения (см. шапку).
    pub(crate) fn to_sys(self) -> f::FormaColor {
        f::FormaColor { r: self.r, g: self.g, b: self.b, a: self.a, set: true }
    }
    /// Обратное чтение: `set == false` (`forma_color_unset()`) => `None`.
    pub(crate) fn from_sys(v: f::FormaColor) -> Option<Self> {
        v.set.then_some(Self { r: v.r, g: v.g, b: v.b, a: v.a })
    }
}

/// `(r, g, b, a)` в линейном свете.
impl From<[f32; 4]> for FormaColor {
    fn from(v: [f32; 4]) -> Self {
        Self::rgba(v[0], v[1], v[2], v[3])
    }
}
/// Байты sRGB `[r, g, b, a]` — явный 8-битный источник.
impl From<[u8; 4]> for FormaColor {
    fn from(v: [u8; 4]) -> Self {
        Self::from_srgb8(v[0], v[1], v[2], v[3])
    }
}
/// Непрозрачный sRGB `[r, g, b]`.
impl From<[u8; 3]> for FormaColor {
    fn from(v: [u8; 3]) -> Self {
        Self::from_srgb8(v[0], v[1], v[2], 255)
    }
}
/// Шестнадцатеричная запись `#rrggbb` / `#rrggbbaa`. Буквенный регистр не значим; неверный ввод даёт `FormaError`.
impl TryFrom<&str> for FormaColor {
    type Error = crate::error::FormaError;
    fn try_from(s: &str) -> Result<Self, Self::Error> {
        FormaColor::from_hex(s).ok_or(crate::error::FormaError::BadColor(s.to_string()))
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
    /// Все четыре стороны — `forma_padding`.
    pub const fn new(v: f32) -> Self {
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
        Self::new(v)
    }
}

/// Расстояние между соседними детьми по главной оси, px (`FormaSpacing`).
/// Отдельный тип намеренно сохранён: см. шапку модуля.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub struct FormaSpacing {
    pub value: f32,
}

impl FormaSpacing {
    pub const fn new(v: f32) -> Self {
        Self { value: v }
    }
    pub(crate) fn to_sys(self) -> f::FormaSpacing {
        f::FormaSpacing { value: self.value, set: true }
    }
}

impl From<f32> for FormaSpacing {
    fn from(v: f32) -> Self {
        Self::new(v)
    }
}

// FormaConstraints и FormaBorder в безопасном слое развёрнуты в листья
// (min_width/max_width/min_height/max_height, border_color/border_width):
// имена берутся из путей полей C-дескриптора, отдельный тип не вводился,
// чтобы не плодить второй способ задать то же свойство.

/// Положение по оси (`FormaPos` в forma_types.h:283-296): режим + смещение.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum FormaPos {
    Px(f32),
    Percent(f32),
    Center,
    End(f32),
    Outset(f32),
}

impl FormaPos {
    pub(crate) fn to_sys(self) -> f::FormaPos {
        match self {
            Self::Px(v) => f::FormaPos { mode: f::FORMA_POS_PX, value: v, set: true },
            Self::Percent(v) => f::FormaPos { mode: f::FORMA_POS_PERCENT, value: v, set: true },
            Self::Center => f::FormaPos { mode: f::FORMA_POS_CENTER, value: 0.0, set: true },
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
/// статистику на `'static` (нулевая стоимость для литералов).
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum FormaText {
    Static(&'static std::ffi::CStr),
    Owned(Box<std::ffi::CStr>),
}

impl FormaText {
    pub fn as_cstr(&self) -> &std::ffi::CStr {
        match self {
            Self::Static(s) => s,
            Self::Owned(s) => s,
        }
    }
    pub(crate) fn to_sys(&self) -> f::FormaString {
        f::FormaString { value: self.as_cstr().as_ptr(), set: true }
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
pub(crate) fn metric(m: f::FormaMetric) -> Option<f32> {
    m.set.then_some(m.value)
}

impl FormaPos {
    /// Обратное преобразование `FormaPos`; unset и неизвестный режим дают `None`.
    pub(crate) fn from_sys(v: f::FormaPos) -> Option<Self> {
        if !v.set {
            return None;
        }
        match v.mode {
            f::FORMA_POS_PX => Some(Self::Px(v.value)),
            f::FORMA_POS_PERCENT => Some(Self::Percent(v.value)),
            f::FORMA_POS_CENTER => Some(Self::Center),
            f::FORMA_POS_END => Some(Self::End(v.value)),
            f::FORMA_POS_OUTSET => Some(Self::Outset(v.value)),
            _ => None,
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
    /// Каждое ограничение читается независимо: unset — это «ограничения нет»,
    /// поэтому поле остаётся `None`, а не нулём.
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
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
}

impl FormaConstraints {
    pub fn new() -> Self { Self::default() }
    pub fn min_width(mut self, v: f32) -> Self { self.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.max_height = Some(v); self }

    pub(crate) fn to_sys(self) -> f::FormaConstraints {
        let mut c = f::FormaConstraints::default();
        if let Some(v) = self.min_width { c.min_width = f::FormaMetric { value: v, set: true }; }
        if let Some(v) = self.max_width { c.max_width = f::FormaMetric { value: v, set: true }; }
        if let Some(v) = self.min_height { c.min_height = f::FormaMetric { value: v, set: true }; }
        if let Some(v) = self.max_height { c.max_height = f::FormaMetric { value: v, set: true }; }
        c
    }
}
