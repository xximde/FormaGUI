//! Изображения окна.
//!
//! `FormaImage` — ресурс, а не виджет: грузится один раз, передаётся в
//! `FuiImage[source: ...]` и освобождается, когда умер последний клон
//! Rust-обёртки. Виджет источника не владеет, поэтому владение на стороне
//! `Arc`-обёртки.

use forma_sys as f;
use std::ffi::CString;
use std::marker::PhantomData;
use std::sync::Arc;

struct Raw {
    ptr: *mut f::FormaImage,
}

impl Drop for Raw {
    fn drop(&mut self) {
        if !self.ptr.is_null() {
            unsafe { f::forma_image_destroy(self.ptr) };
        }
    }
}

/// Загруженное изображение (`forma_image_load`). Не `Send`/`Sync`: ресурс
/// принадлежит GL-контексту окна и живёт в UI-потоке.
#[derive(Clone)]
pub struct FormaImage {
    inner: Arc<Raw>,
    _ui: PhantomData<*mut ()>,
}

impl FormaImage {
    /// `forma_image_load`: `None`, если файл не открылся или декодирование
    /// не удалось (ядро возвращает NULL, ошибка — в `forma_diag`).
    pub fn load(win: &crate::window::FormaWindow, path: &str) -> Option<Self> {
        let p = CString::new(path).ok()?;
        let raw = unsafe { f::forma_image_load(win.raw(), p.as_c_str().as_ptr()) };
        (!raw.is_null()).then(|| Self { inner: Arc::new(Raw { ptr: raw }), _ui: PhantomData })
    }

    /// Тот же ли это ресурс ядра, что и у другого `FormaImage`.
    pub fn same_as(&self, other: &Self) -> bool {
        std::ptr::eq(self.inner.ptr, other.inner.ptr)
    }

    /// Указатель для `FormaImageConfig.source` (C-поле принимает `FormaImage*`).
    /// Внутренний мост в ABI: наружу — только `forma::raw::image` под
    /// `--features internals`.
    pub(crate) fn as_raw_mut(&self) -> *mut f::FormaImage {
        self.inner.ptr
    }

    pub(crate) fn as_raw(&self) -> *const f::FormaImage {
        self.inner.ptr as *const _
    }

    pub fn is_shared(&self) -> bool {
        Arc::strong_count(&self.inner) > 1
    }

    /// `forma_image_get_width`: пиксельная ширина источника.
    pub fn width(&self) -> i32 {
        unsafe { f::forma_image_get_width(self.as_raw()) }
    }

    /// `forma_image_get_height`.
    pub fn height(&self) -> i32 {
        unsafe { f::forma_image_get_height(self.as_raw()) }
    }
}
