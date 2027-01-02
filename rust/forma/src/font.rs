//! Шрифты окна.
//!
//! C-API требует явного `forma_font_destroy`. В SDK владелец — `Arc`: каждый
//! узел, которому передан шрифт, держит клон, поэтому ресурс физически не может
//! быть уничтожен раньше виджетов, которые его используют. `Copy`-указатель из
//! `FormaFontRef` при этом остаётся тем же самым `FormaFont*`, что и в C.
//!
//! Реестр ptr→`Weak<Raw>` — обратная сторона: readback ядра (`forma_image_get`,
//! `forma_widget_get_font`) возвращает сырой указатель; дескриптор восстанавливается
//! только для живого шрифта, за которым ещё следит Rust. Указатель шрифта, чей
//! последний `FormaFont` уже упал, ядру быть отдан не мог — `Raw::drop`
//! уничтожает ресурс, поэтому `None` здесь означает «ресурса больше нет».

use crate::error::{FormaError, FormaResult};
use crate::value::FormaFontRef;
use forma_sys as f;
use std::collections::HashMap;
use std::ffi::CString;
use std::marker::PhantomData;
use std::sync::atomic::{AtomicPtr, Ordering};
use std::sync::{Arc, Mutex, OnceLock, Weak};

struct Raw {
    ptr: AtomicPtr<f::FormaFont>,
    /// Адрес окна-владельца ресурса (`forma_font_load`): ядро освобождает все шрифты
    /// окна в `forma_window_destroy` (`forma_font_destroy_all`,
    /// forma_window.c:288), поэтому слой помечает дескрипторы мёртвыми ДО
    /// этого вызова (`sweep_window` в `FormaWindow::drop`) — иначе `Raw::drop`
    /// клонов, включая закреплённые за окном (`pin_font`), уничтожал бы уже
    /// освобождённый ресурс (UAF). Только адрес-идентичность, разыменования нет.
    owner: usize,
}

fn registry() -> &'static Mutex<HashMap<usize, Weak<Raw>>> {
    static REG: OnceLock<Mutex<HashMap<usize, Weak<Raw>>>> = OnceLock::new();
    REG.get_or_init(|| Mutex::new(HashMap::new()))
}

impl Raw {
    fn current(&self) -> *mut f::FormaFont {
        self.ptr.load(Ordering::Acquire)
    }
}

impl Drop for Raw {
    fn drop(&mut self) {
        let p = self.ptr.swap(std::ptr::null_mut(), Ordering::AcqRel);
        if !p.is_null() {
            if let Ok(mut m) = registry().lock() {
                m.remove(&(p as usize));
            }
            // Best-effort: false при Drop (кадр группы в рендере) = ресурс
            // доживёт до `forma_window_destroy`, где ядро освобождает все
            // шрифты окна (`forma_font_destroy_all`, forma_window.c:288);
            // при отсутствии окна — ограниченная утечка. Задокументировано
            // в отчёте; повторного вызова нет — ptr погашен.
            unsafe { f::forma_font_destroy(p) };
        }
    }
}

/// Шрифт, загруженный в окно. Пересылается в узлы по клону (`&FormaFont`).
///
/// Привязан к UI-потоку: загрузка, пересборка глифов и уничтожение происходят
/// только там, поэтому тип намеренно не `Send`/`Sync`.
#[derive(Clone)]
pub struct FormaFont {
    inner: Arc<Raw>,
    _ui: PhantomData<*mut ()>,
}

impl std::fmt::Debug for FormaFont {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(out, "FormaFont({:p})", self.inner.current())
    }
}

impl FormaFont {
    fn wrap(p: *mut f::FormaFont, owner: *mut f::FormaWindow) -> Option<Self> {
        (!p.is_null()).then(|| {
            let inner = Arc::new(Raw {
                ptr: AtomicPtr::new(p),
                owner: owner as usize,
            });
            if let Ok(mut m) = registry().lock() {
                m.insert(p as usize, Arc::downgrade(&inner));
            }
            Self { inner, _ui: PhantomData }
        })
    }

    /// Дескриптор по сырому указателю ядра (readback): `None` = ресурс уже
    /// уничтожен (или указатель пришёл извне реестра — ядро такого не возвращает).
    pub(crate) fn from_raw(p: *mut f::FormaFont) -> Option<Self> {
        if p.is_null() {
            return None;
        }
        let m = registry().lock().ok()?;
        let w = m.get(&(p as usize))?;
        w.upgrade().map(|raw| Self { inner: raw, _ui: PhantomData })
    }

    /// `forma_font_load`: полный набор глифов текста по умолчанию.
    pub fn load(win: &crate::window::FormaWindow, path: &str, size: f32) -> FormaResult<Self> {
        Self::load_impl(win, path, |win, path| unsafe {
            f::forma_font_load(win.raw(), path, size)
        })
    }

    /// `forma_font_load_glyphs`: текст или иконки.
    pub fn load_glyphs(win: &crate::window::FormaWindow, path: &str, size: f32,
                       glyphs: crate::gen_enums::FormaFontGlyphs) -> FormaResult<Self> {
        Self::load_impl(win, path, |win, path| unsafe {
            f::forma_font_load_glyphs(win.raw(), path, size, glyphs.to_sys())
        })
    }

    /// `forma_font_load_ranges`: маска стандартных диапазонов Unicode
    /// (`FormaFontRange` — предметный тип `FormaFontRange` с константами
    /// `FORMA_FONT_RANGE_*`, forma_font.h).
    pub fn load_ranges(win: &crate::window::FormaWindow, path: &str, size: f32,
                       ranges: FormaFontRange) -> FormaResult<Self> {
        Self::load_impl(win, path, |win, path| unsafe {
            f::forma_font_load_ranges(win.raw(), path, size, ranges.mask())
        })
    }

    /// `forma_font_load_spans`: явный список диапазонов кодовых точек.
    pub fn load_spans(win: &crate::window::FormaWindow, path: &str, size: f32,
                      spans: &[FormaFontSpan]) -> FormaResult<Self> {
        let p = cpath(path)?;
        let sys = span_vec(spans);
        Self::wrap(
            unsafe {
                f::forma_font_load_spans(win.raw(), p.as_c_str().as_ptr(), size, sys.as_ptr(), sys.len())
            },
            win.raw(),
        )
        .ok_or(FormaError::Create)
    }

    /// Общий корпус однопутевой загрузки: путь без NUL, NULL от ядра = отказ.
    fn load_impl(win: &crate::window::FormaWindow, path: &str,
                 call: impl FnOnce(&crate::window::FormaWindow, *const std::os::raw::c_char)
                            -> *mut f::FormaFont) -> FormaResult<Self> {
        let p = cpath(path)?;
        Self::wrap(call(win, p.as_c_str().as_ptr()), win.raw()).ok_or(FormaError::Create)
    }

    /// `forma_font_load_many`: пакетная загрузка. `Err` — общий отказ пакета;
    /// `Ok` с `None` внутри — файл конкретной строки не открылся (ядро
    /// возвращает NULL по элементу, это домен «нет ресурса», не ошибка пакета).
    pub fn load_many(win: &crate::window::FormaWindow, descs: &[Desc])
        -> FormaResult<Vec<Option<FormaFont>>> {
        let paths: Vec<CString> = descs.iter().map(|d| CString::new(d.path.as_str()).unwrap_or_default()).collect();
        let spans: Vec<Vec<f::FormaFontRangeSpan>> = descs.iter().map(|d| span_vec(&d.spans)).collect();
        let mut sys: Vec<f::FormaFontDesc> = Vec::with_capacity(descs.len());
        for (i, d) in descs.iter().enumerate() {
            sys.push(f::FormaFontDesc {
                path: paths[i].as_ptr(),
                size: d.size,
                glyphs: d.glyphs.to_sys(),
                ranges: d.ranges.mask(),
                spans: spans[i].as_ptr(),
                span_count: spans[i].len(),
            });
        }
        let mut out: Vec<*mut f::FormaFont> = vec![std::ptr::null_mut(); descs.len()];
        let ok = unsafe {
            f::forma_font_load_many(win.raw(), sys.as_ptr(), out.len(), out.as_mut_ptr())
        };
        if !ok {
            return Err(FormaError::Create);
        }
        Ok(out.into_iter().map(|p| Self::wrap(p, win.raw())).collect())
    }

    /// Тот же ли это ресурс ядра, что и у другого `FormaFont`. Проверка
    /// идентичности без выдачи указателя наружу: `Arc`-клон всегда
    /// ссылается на тот же ресурс, а `forma_font_load_many` и повторная
    /// загрузка дают разные.
    pub fn same_as(&self, other: &Self) -> bool {
        std::ptr::eq(self.inner.current(), other.inner.current())
    }

    /// Сырой указатель для дескриптора. Жив, пока жив этот `FormaFont`
    /// (или любой его клон) и окно-владелец. Внутренний мост в ABI: наружу —
    /// только `forma::raw::font` под `--features internals`.
    pub(crate) fn as_raw(&self) -> *mut f::FormaFont {
        self.inner.current()
    }

    /// Ресурс жив: `false` после смерти окна-владельца (sweep погасил
    /// указатель) или после явного уничтожения.
    pub fn is_alive(&self) -> bool {
        !self.inner.current().is_null()
    }

    pub fn is_shared(&self) -> bool {
        Arc::strong_count(&self.inner) > 1
    }

    /// `forma_font_set_size`: пересборка глифов под новый кегль.
    /// `Err(Stale)` — окно-владелец уничтожено; `Err(Rejected)` — отказ ядра
    /// (уничтожение окна в процессе; forma_font.c:224).
    pub fn set_size(&self, size: f32) -> FormaResult<()> {
        let p = self.inner.current();
        if p.is_null() {
            return Err(FormaError::Stale);
        }
        unsafe { f::forma_font_set_size(p, size) }
            .then_some(())
            .ok_or(FormaError::Rejected)
    }

    /// `forma_font_set_ranges` — предметный тип `FormaFontRange`.
    /// Коды ошибок — как у `set_size`.
    pub fn set_ranges(&self, ranges: FormaFontRange) -> FormaResult<()> {
        let p = self.inner.current();
        if p.is_null() {
            return Err(FormaError::Stale);
        }
        unsafe { f::forma_font_set_ranges(p, ranges.mask()) }
            .then_some(())
            .ok_or(FormaError::Rejected)
    }

    /// `forma_font_set_spans`. Коды ошибок — как у `set_size`.
    pub fn set_spans(&self, spans: &[FormaFontSpan]) -> FormaResult<()> {
        let p = self.inner.current();
        if p.is_null() {
            return Err(FormaError::Stale);
        }
        let sys = span_vec(spans);
        unsafe { f::forma_font_set_spans(p, sys.as_ptr(), sys.len()) }
            .then_some(())
            .ok_or(FormaError::Rejected)
    }
}

/// Доменные span'ы -> C-массив. Ядро копирует диапазоны внутри вызова
/// (`forma_font.h:117`, `forma_font.h:145`), поэтому transient-копия живёт ровно
/// время вызова.
fn span_vec(spans: &[FormaFontSpan]) -> Vec<f::FormaFontRangeSpan> {
    spans.iter().map(|s| f::FormaFontRangeSpan { first: s.first, last: s.last }).collect()
}

/// Путь (или любая C-строка по значению) -> `CString`: внутренний NUL не
/// доходит до ядра (усёкся бы) и отклоняется слоем, как `BadColor` для hex.
pub(crate) fn cpath(path: &str) -> FormaResult<CString> {
    CString::new(path).map_err(|_| FormaError::BadPath(path.to_string()))
}

/// Readback `FormaFontRef` (например, `forma_widget_get_font`): `set:false`
/// -> `None`; set+NULL -> явный сброс к дефолту; set+ptr -> дескриптор живого
/// шрифта из реестра (ядро возвращает только указатели выданных им ресурсов).
pub(crate) fn font_ref_from_sys(v: f::FormaFontRef) -> Option<FormaFontRef> {
    if !v.set {
        return None;
    }
    if v.value.is_null() {
        return Some(FormaFontRef::Default);
    }
    FormaFont::from_raw(v.value).map(FormaFontRef::Font)
}

/// Диапазон кодовых точек `[first, last]` — доменное зеркало
/// `FormaFontRangeSpan`: наружу тип из `forma-sys` не выходит, конструктор обычный.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub struct FormaFontSpan {
    pub first: u32,
    pub last: u32,
}

impl FormaFontSpan {
    pub fn new(first: u32, last: u32) -> Self {
        Self { first, last }
    }
}

/// Маска стандартных диапазонов Unicode — предметное зеркало
/// `enum FormaFontRange` (forma_font.h:60-101). Вместо сырой маски `u32`:
/// константы — именованные варианты, комбинация — через `|`.
///
/// Пустая маска (`EMPTY`, 0) означает «набор по умолчанию ядра» — семантика
/// C для `ranges == 0`.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub struct FormaFontRange(u32);

impl FormaFontRange {
    pub const EMPTY: Self = Self(0);
    pub const LATIN: Self = Self(f::FORMA_FONT_RANGE_LATIN);
    pub const LATIN_EXTENDED: Self = Self(f::FORMA_FONT_RANGE_LATIN_EXTENDED);
    pub const GREEK: Self = Self(f::FORMA_FONT_RANGE_GREEK);
    pub const CYRILLIC: Self = Self(f::FORMA_FONT_RANGE_CYRILLIC);
    pub const HEBREW: Self = Self(f::FORMA_FONT_RANGE_HEBREW);
    pub const ARABIC: Self = Self(f::FORMA_FONT_RANGE_ARABIC);
    pub const PUNCTUATION: Self = Self(f::FORMA_FONT_RANGE_PUNCTUATION);
    pub const SYMBOLS: Self = Self(f::FORMA_FONT_RANGE_SYMBOLS);
    pub const CJK: Self = Self(f::FORMA_FONT_RANGE_CJK);
    pub const CYRILLIC_EXTENDED: Self = Self(f::FORMA_FONT_RANGE_CYRILLIC_EXTENDED);
    pub const ICONS: Self = Self(f::FORMA_FONT_RANGE_ICONS);
    /// Именованные наборы ядра (`forma_font.h:98-101`).
    pub const TEXT: Self = Self(f::FORMA_FONT_RANGE_TEXT);
    pub const ICONS_FULL: Self = Self(f::FORMA_FONT_RANGE_ICONS_FULL);
    pub const EUROPEAN: Self = Self(f::FORMA_FONT_RANGE_EUROPEAN);
    pub const MULTILINGUAL: Self = Self(f::FORMA_FONT_RANGE_MULTILINGUAL);

    pub(crate) fn mask(self) -> u32 {
        self.0
    }
}

impl std::ops::BitOr for FormaFontRange {
    type Output = Self;
    fn bitor(self, rhs: Self) -> Self {
        Self(self.0 | rhs.0)
    }
}

impl std::ops::BitOrAssign for FormaFontRange {
    fn bitor_assign(&mut self, rhs: Self) {
        self.0 |= rhs.0;
    }
}

/// Описание шрифта для `load_many` — зеркало `FormaFontDesc`, но с путями,
/// принадлежащими Rust (`path` в C — `const char*` на время вызова).
pub struct Desc {
    pub path: String,
    pub size: f32,
    pub glyphs: crate::gen_enums::FormaFontGlyphs,
    /// Маска `FormaFontRange`; `EMPTY` — набор по умолчанию.
    pub ranges: FormaFontRange,
    pub spans: Vec<FormaFontSpan>,
}

impl Default for Desc {
    fn default() -> Self {
        Self {
            path: String::new(),
            size: 0.0,
            glyphs: crate::gen_enums::FormaFontGlyphs::Text,
            ranges: FormaFontRange::EMPTY,
            spans: Vec::new(),
        }
    }
}

/// Пометить мёртвыми все шрифты окна (вызывается из `FormaWindow::drop` ПЕРЕД
/// `forma_window_destroy`). Ядро освобождает их безусловно в
/// `forma_font_destroy_all` (forma_window.c:288) — включая закреплённый за
/// окном дефолтный (`pin_font`), поэтому слой не вызывает
/// `forma_font_destroy`, а только снимает записи реестра и гасит указатели:
/// клоны после смерти окна читают `is_alive() == false`, и `Raw::drop` больше
/// не обращается к освобождённой памяти (UAF прежней версии).
///
/// Реестр чистится до освобождения ресурсов ядром — повторное использование
/// адреса ядром не совпадёт со старой записью.
pub(crate) fn sweep_window(win: *mut f::FormaWindow) {
    let Ok(mut m) = registry().lock() else { return };
    let dead: Vec<usize> = m
        .iter()
        .filter(|(_, w)| w.upgrade().is_some_and(|r| r.owner == win as usize))
        .map(|(k, _)| *k)
        .collect();
    for k in dead {
        if let Some(w) = m.remove(&k) {
            if let Some(r) = w.upgrade() {
                r.ptr.store(std::ptr::null_mut(), Ordering::Release);
            }
        }
    }
}
