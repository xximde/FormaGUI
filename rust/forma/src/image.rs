//! Изображения окна.
//!
//! `FormaImage` — ресурс, а не виджет: грузится один раз, передаётся в
//! `FuiImage[source: ...]` и освобождается, когда умер последний клон
//! Rust-обёртки. Виджет источника не владеет, поэтому владение на стороне
//! `Arc`-обёртки.
//!
//! Контракт уничтожения (A8.3): явный `destroy()` возвращает `Result` — отказ
//! ядра (кадр группы в рендере, окно закрывается) НЕ инвалидирует дескриптор,
//! попытку можно повторить. Успех переводит дескриптор в «погашен» состояние
//! (`AtomicPtr` -> null), поэтому `Drop` не повторяет `forma_image_destroy`
//! (ядро после успеха освобождает ресурс: повторный вызов = UAF). Остаточные
//! клоны, переданные в конфигурацию после `destroy()`, отклоняются паникой —
//! молча передать NULL источник ядро могло бы посчитать «сбросом источника».
//!
//! Реестр ptr→`Weak<Raw>` — обратная сторона readback (`forma_image_get`
//! возвращает `FormaImage*` источника): дескриптор восстанавливается, только
//! пока ресурс жив и за ним следит Rust.

use crate::error::{FormaError, FormaResult};
use forma_sys as f;
use std::collections::HashMap;
use std::marker::PhantomData;
use std::sync::atomic::{AtomicPtr, Ordering};
use std::sync::{Arc, Mutex, OnceLock, Weak};

struct Raw {
    ptr: AtomicPtr<f::FormaImage>,
    /// Адрес окна-владельца ресурса (`forma_image_load`): ядро освобождает все
    /// изображения окна в `forma_window_destroy` (`forma_image_destroy_all`,
    /// forma_window.c:287), поэтому слой обязан пометить дескрипторы мёртвыми
    /// ДО этого вызова — иначе `Raw::drop` клонов после смерти окна
    /// уничтожал бы уже освобождённый ресурс (UAF). Sweep делает это в
    /// `FormaWindow::drop` (`sweep_window`). Только адрес-идентичность
    /// (сравнение со `win as usize`), разыменования нет — потому `usize`,
    /// а не сырой указатель.
    owner: usize,
}

fn registry() -> &'static Mutex<HashMap<usize, Weak<Raw>>> {
    static REG: OnceLock<Mutex<HashMap<usize, Weak<Raw>>>> = OnceLock::new();
    REG.get_or_init(|| Mutex::new(HashMap::new()))
}

impl Raw {
    fn current(&self) -> *mut f::FormaImage {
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
            // Best-effort (A8.4): false при Drop (кадр группы в рендере) = ресурс
            // доживёт до `forma_window_destroy`, где ядро освобождает все
            // изображения окна (`forma_image_destroy_all`, forma_window.c:287);
            // при отсутствии окна — ограниченная утечка. Оба случая
            // задокументированы в отчёте; повторного вызова нет — ptr погашен.
            unsafe { f::forma_image_destroy(p) };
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
    fn wrap(raw: *mut f::FormaImage, owner: *mut f::FormaWindow) -> Option<Self> {
        if raw.is_null() {
            return None;
        }
        let inner = Arc::new(Raw {
            ptr: AtomicPtr::new(raw),
            owner: owner as usize,
        });
        if let Ok(mut m) = registry().lock() {
            m.insert(raw as usize, Arc::downgrade(&inner));
        }
        Some(Self { inner, _ui: PhantomData })
    }

    /// Дескриптор по сырому указателю ядра (readback источника,
    /// `forma_image_get`): `None` = ресурс уже уничтожен.
    pub(crate) fn from_raw(p: *mut f::FormaImage) -> Option<Self> {
        if p.is_null() {
            return None;
        }
        let m = registry().lock().ok()?;
        let w = m.get(&(p as usize))?;
        w.upgrade().map(|raw| Self { inner: raw, _ui: PhantomData })
    }

    /// `forma_image_load`: файл не открылся или декодирование не удалось
    /// (ядро возвращает NULL, причина — в `forma_diag`).
    pub fn load(win: &crate::window::FormaWindow, path: &str) -> FormaResult<Self> {
        let p = crate::font::cpath(path)?;
        Self::wrap(
            unsafe { f::forma_image_load(win.raw(), p.as_c_str().as_ptr()) },
            win.raw(),
        )
        .ok_or(FormaError::Create)
    }

    /// Тот же ли это ресурс ядра, что и у другого `FormaImage`.
    pub fn same_as(&self, other: &Self) -> bool {
        std::ptr::eq(self.inner.current(), other.inner.current())
    }

    /// Указатель для `FormaImageConfig.source` (C-поле принимает `FormaImage*`).
    /// Погашенный дескриптор — паника: молча передать NULL ядро могло бы
    /// прочитать как «сброс источника», это скрытый дефект, а не отказ.
    /// Внутренний мост в ABI: наружу — только `forma::raw::image` под
    /// `--features internals`.
    pub(crate) fn as_raw_mut(&self) -> *mut f::FormaImage {
        let p = self.inner.current();
        assert!(!p.is_null(), "FormaImage уже уничтожен: клоны дескриптора пережили destroy()");
        p
    }

    /// `true`, пока ресурс жив: после успешного `destroy()` остаточные клоны
    /// дескриптора читают `false`.
    pub fn is_alive(&self) -> bool {
        !self.inner.current().is_null()
    }

    pub fn is_shared(&self) -> bool {
        Arc::strong_count(&self.inner) > 1
    }

    /// Явное уничтожение ресурса до падения последнего клона
    /// (`forma_image_destroy`).
    ///
    /// Порядок фиксирует дефект прежней версии: запись реестра снималась ДО
    /// вызова ядра, и при отказе (`Err(Busy)`) не восстанавливалась — живой
    /// ресурс терял readback (`forma_image_get` переставал возвращать
    /// дескриптор). Теперь ядро вызывается первым: запись реестра снимается
    /// только на успехе, отказ не трогает ни реестр, ни дескриптор.
    ///
    /// Успех погашает дескриптор навсегда (ядро освободило ресурс). Отказ ядра
    /// (`Err(Busy)`: кадр группы в рендере, окно закрывается) дескриптор НЕ
    /// инвалидирует — вызов можно повторить, ресурс остаётся живым.
    pub fn destroy(&self) -> FormaResult<()> {
        let p = self.inner.ptr.swap(std::ptr::null_mut(), Ordering::AcqRel);
        if p.is_null() {
            // Уже погашено этим или другим клоном: работа сделана.
            return Ok(());
        }
        if unsafe { f::forma_image_destroy(p) } {
            if let Ok(mut m) = registry().lock() {
                m.remove(&(p as usize));
            }
            Ok(())
        } else {
            // Ресурс жив, реестр не тронут — откат указателя, повтор возможен.
            self.inner.ptr.store(p, Ordering::Release);
            Err(FormaError::Busy)
        }
    }

    /// `forma_image_get_width`: пиксельная ширина источника; `0` после
    /// уничтожения (ядро NULL-безопасно, forma_image.c:159).
    pub fn get_width(&self) -> i32 {
        let p = self.inner.current();
        if p.is_null() {
            return 0;
        }
        unsafe { f::forma_image_get_width(p as *const _) }
    }

    /// `forma_image_get_height`.
    pub fn get_height(&self) -> i32 {
        let p = self.inner.current();
        if p.is_null() {
            return 0;
        }
        unsafe { f::forma_image_get_height(p as *const _) }
    }
}

/// Readback источника из `forma_image_get` (A5.2): сырой указатель -> дескриптор.
pub(crate) fn image_from_raw(p: *mut f::FormaImage) -> Option<FormaImage> {
    FormaImage::from_raw(p)
}

/// Пометить мёртвыми все изображения окна (вызывается из `FormaWindow::drop`
/// ПЕРЕД `forma_window_destroy`). Ядро освобождает их безусловно в
/// `forma_image_destroy_all` (forma_window.c:287), поэтому слой не вызывает
/// `forma_image_destroy` сам — только снимает записи реестра и гасит
/// указатели: клоны дескриптора после смерти окна читают `is_alive() == false`
/// и никогда не обращаются к освобождённой памяти.
///
/// Реестр чистится до освобождения ресурсов ядром, поэтому повторное
/// использование адреса ядра новым изображением не может совпасть со
/// старой записью.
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
