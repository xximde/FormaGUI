//! Шрифты окна.
//!
//! C-API требует явного `forma_font_destroy`. В SDK владелец — `Arc`: каждый
//! узел, которому передан шрифт, держит клон, поэтому ресурс физически не может
//! быть уничтожен раньше виджетов, которые его используют. `Copy`-указатель из
//! `FormaFontRef` при этом остаётся тем же самым `FormaFont*`, что и в C.

use forma_sys as f;
use std::ffi::CString;
use std::marker::PhantomData;
use std::sync::Arc;

struct Raw {
    ptr: *mut f::FormaFont,
}

impl Drop for Raw {
    fn drop(&mut self) {
        if !self.ptr.is_null() {
            unsafe { f::forma_font_destroy(self.ptr) };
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

impl FormaFont {
    fn wrap(p: *mut f::FormaFont) -> Option<Self> {
        (!p.is_null()).then(|| Self { inner: Arc::new(Raw { ptr: p }), _ui: PhantomData })
    }

    /// `forma_font_load`: полный набор глифов текста по умолчанию.
    pub fn load(win: &crate::window::FormaWindow, path: &str, size: f32) -> Option<Self> {
        let p = CString::new(path).ok()?;
        Self::wrap(unsafe { f::forma_font_load(win.raw(), p.as_c_str().as_ptr(), size) })
    }

    /// `forma_font_load_glyphs`: текст или иконки.
    pub fn load_glyphs(win: &crate::window::FormaWindow, path: &str, size: f32,
                       glyphs: crate::gen_enums::FormaFontGlyphs) -> Option<Self> {
        let p = CString::new(path).ok()?;
        Self::wrap(unsafe {
            f::forma_font_load_glyphs(win.raw(), p.as_c_str().as_ptr(), size, glyphs.to_sys())
        })
    }

    /// `forma_font_load_ranges`: маска стандартных диапазонов Unicode
    /// (`enum FormaFontRange` из `forma_font.h`, значения — биты `u32`).
    pub fn load_ranges(win: &crate::window::FormaWindow, path: &str, size: f32,
                       ranges: u32) -> Option<Self> {
        let p = CString::new(path).ok()?;
        Self::wrap(unsafe { f::forma_font_load_ranges(win.raw(), p.as_c_str().as_ptr(), size, ranges) })
    }

    /// `forma_font_load_spans`: явный список диапазонов кодовых точек.
    pub fn load_spans(win: &crate::window::FormaWindow, path: &str, size: f32,
                      spans: &[FormaFontSpan]) -> Option<Self> {
        let p = CString::new(path).ok()?;
        let sys = span_vec(spans);
        Self::wrap(unsafe {
            f::forma_font_load_spans(win.raw(), p.as_c_str().as_ptr(), size, sys.as_ptr(), sys.len())
        })
    }

    /// `forma_font_load_many`: пакетная загрузка. `false` от ядра — общий отказ;
    /// при `true` отдельная строка может остаться `None`, если файл не открылся.
    pub fn load_many(win: &crate::window::FormaWindow, descs: &[Desc])
        -> Option<Vec<Option<FormaFont>>> {
        let paths: Vec<CString> = descs.iter().map(|d| CString::new(d.path.as_str()).unwrap_or_default()).collect();
        let spans: Vec<Vec<f::FormaFontRangeSpan>> = descs.iter().map(|d| span_vec(&d.spans)).collect();
        let mut sys: Vec<f::FormaFontDesc> = Vec::with_capacity(descs.len());
        for (i, d) in descs.iter().enumerate() {
            sys.push(f::FormaFontDesc {
                path: paths[i].as_ptr(),
                size: d.size,
                glyphs: d.glyphs.to_sys(),
                ranges: d.ranges,
                spans: spans[i].as_ptr(),
                span_count: spans[i].len(),
            });
        }
        let mut out: Vec<*mut f::FormaFont> = vec![std::ptr::null_mut(); descs.len()];
        let ok = unsafe {
            f::forma_font_load_many(win.raw(), sys.as_ptr(), out.len(), out.as_mut_ptr())
        };
        if !ok {
            return None;
        }
        Some(out.into_iter().map(Self::wrap).collect())
    }

    /// Тот же ли это ресурс ядра, что и у другого `FormaFont`. Проверка
    /// идентичности без выдачи указателя наружу: `Arc`-клон всегда
    /// ссылается на тот же ресурс, а `forma_font_load_many` и повторная
    /// загрузка дают разные.
    pub fn same_as(&self, other: &Self) -> bool {
        std::ptr::eq(self.inner.ptr, other.inner.ptr)
    }

    /// Сырой указатель для дескриптора. Жив, пока жив этот `FormaFont`
    /// (или любой его клон). Внутренний мост в ABI: наружу — только
    /// `forma::raw::font` под `--features internals`.
    pub(crate) fn as_raw(&self) -> *mut f::FormaFont {
        self.inner.ptr
    }

    pub fn is_shared(&self) -> bool {
        Arc::strong_count(&self.inner) > 1
    }

    /// `forma_font_set_size`: пересборка глифов под новый кегль.
    pub fn set_size(&self, size: f32) -> bool {
        unsafe { f::forma_font_set_size(self.inner.ptr, size) }
    }

    /// `forma_font_set_ranges` — маска из `enum FormaFontRange`.
    pub fn set_ranges(&self, ranges: u32) -> bool {
        unsafe { f::forma_font_set_ranges(self.inner.ptr, ranges) }
    }

    /// `forma_font_set_spans`.
    pub fn set_spans(&self, spans: &[FormaFontSpan]) -> bool {
        let sys = span_vec(spans);
        unsafe { f::forma_font_set_spans(self.inner.ptr, sys.as_ptr(), sys.len()) }
    }
}

/// Доменные span'ы -> C-массив. Ядро копирует диапазоны внутри вызова
/// (`forma_font.h:117`, `forma_font.h:145`), поэтому transient-копия живёт ровно
/// время вызова.
fn span_vec(spans: &[FormaFontSpan]) -> Vec<f::FormaFontRangeSpan> {
    spans.iter().map(|s| f::FormaFontRangeSpan { first: s.first, last: s.last }).collect()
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

/// Описание шрифта для `load_many` — зеркало `FormaFontDesc`, но с путями,
/// принадлежащими Rust (`path` в C — `const char*` на время вызова).
pub struct Desc {
    pub path: String,
    pub size: f32,
    pub glyphs: crate::gen_enums::FormaFontGlyphs,
    /// Маска `enum FormaFontRange`; 0 — набор по умолчанию.
    pub ranges: u32,
    pub spans: Vec<FormaFontSpan>,
}

impl Default for Desc {
    fn default() -> Self {
        Self {
            path: String::new(),
            size: 0.0,
            glyphs: crate::gen_enums::FormaFontGlyphs::Text,
            ranges: 0,
            spans: Vec::new(),
        }
    }
}
