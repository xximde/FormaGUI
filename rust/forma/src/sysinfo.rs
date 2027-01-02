//! Системное окружение (`forma_system.h`) и версия (`forma_version.h`).
//!
//! зеркала: `forma_app_dir`, `forma_pref_dir`, `forma_user_dir`, `forma_open_url`,
//! `forma_free`, `forma_version`, `forma_version_string`.
//!
//! Владение строками — строго по заголовку:
//!  * `forma_app_dir` / `forma_user_dir` возвращают указатель, принадлежащий
//!    платформе («освобождать не требуется и запрещено», forma_system.h:26-28,
//!    63-66): слой копирует bytes в `PathBuf` и `forma_free` НЕ вызывает;
//!  * `forma_pref_dir` возвращает caller-owned блок (`SDL_free`-домен):
//!    освобождается ровно один раз через [`FreeGuard`] — в том числе на пути
//!    отказа и на пути не-UTF-8 (конвертация lossy не panic'ует, но guard
//!    закрывает и этот случай);
//!  * `forma_free` — `pthreads`-безопасна, вызывается из любого потока;
//!    наружу не отдаётся: публичный API слоя не показывает сырых указателей,
//!    освобождение инкапсулировано в [`FreeGuard`] и в операциях `clipboard`.

use forma_sys as f;
// Доменное зеркало `FormaUserFolder` объявлено один раз — в `gen_enums` и реэкспортировано
// из корня; второй одноимённый тип в этом модуле создал бы две несовместимые ручки.
use crate::FormaUserFolder;
use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::path::PathBuf;

/// RAII-обёртка caller-owned блока ядра (`forma_free` ровно один раз).
/// Нулевой указатель — no-op (форма: `forma_free(NULL)` безопасна).
pub(crate) struct FreeGuard(*mut std::ffi::c_void);

impl FreeGuard {
    /// Принимает владение блоком; NULL не оборачивается.
    pub(crate) fn new(ptr: *mut std::ffi::c_void) -> Option<Self> {
        (!ptr.is_null()).then_some(Self(ptr))
    }
}

impl Drop for FreeGuard {
    fn drop(&mut self) {
        unsafe { f::forma_free(self.0) };
    }
}

/// Копирует kernel-allocated UTF-8 строку в owned `String` и освобождает блок
/// ровно один раз — на всех путях выхода, включая не-UTF-8 (lossy).
/// `None` — NULL (отказ/пусто по контракту конкретного API).
pub(crate) fn adopt_string(ptr: *mut c_char) -> Option<String> {
    if ptr.is_null() {
        return None;
    }
    let _g = FreeGuard::new(ptr.cast());
    // SAFETY: контракт kernel — ненулевой указатель валиден до forma_free.
    Some(unsafe { CStr::from_ptr(ptr) }.to_string_lossy().into_owned())
}

/// То же, но результат — `PathBuf`.
pub(crate) fn adopt_path(ptr: *mut c_char) -> Option<PathBuf> {
    adopt_string(ptr).map(PathBuf::from)
}

/// Копирует платформенный указатель (владеет платформа, освобождать запрещено).
fn borrow_path(ptr: *const c_char) -> Option<PathBuf> {
    if ptr.is_null() {
        return None;
    }
    // SAFETY: forma_app_dir/forma_user_dir действительны всё время процесса.
    Some(PathBuf::from(unsafe { CStr::from_ptr(ptr) }.to_string_lossy().into_owned()))
}

fn cstring(s: &str) -> Option<CString> {
    CString::new(s).ok()
}

/// Каталог запуска приложения (`forma_app_dir`). Абсолютный путь с завершающим
/// разделителем; платформа владеет строкой — копия `PathBuf`, без `forma_free`.
/// `None` — платформа не определила путь.
pub fn forma_app_dir() -> Option<PathBuf> {
    borrow_path(unsafe { f::forma_app_dir() })
}

/// Каталог настроек (`forma_pref_dir`): unique для пары (org, app).
/// Блок принадлежит вызывающему — освобождается здесь ровно один раз
/// (`FreeGuard`), включая отказ и не-UTF-8. `None` — org/app пусты,
/// встроенный NUL, отказ ядра или чужой поток.
pub fn forma_pref_dir(org: &str, app: &str) -> Option<PathBuf> {
    let o = cstring(org)?;
    let a = cstring(app)?;
    adopt_path(unsafe { f::forma_pref_dir(o.as_ptr(), a.as_ptr()) })
}

/// Каталог пользователя (`forma_user_dir`). Указатель платформенный — копия,
/// освобождение запрещено контрактом. `None` — каталог недоступен.
pub fn forma_user_dir(folder: FormaUserFolder) -> Option<PathBuf> {
    borrow_path(unsafe { f::forma_user_dir(folder.to_sys()) })
}

/// Открывает URL системным обработчиком (`forma_open_url`). Пустой/NULL/встроенный
/// NUL — `false` без обращения к платформе. Успех = запуск обработчика, не загрузка.
pub fn forma_open_url(url: &str) -> bool {
    match cstring(url) {
        Some(u) if !u.as_bytes().is_empty() => unsafe { f::forma_open_url(u.as_ptr()) },
        _ => false,
    }
}

/// Упакованная версия ядра (`forma_version`), разложенная на поля.
/// Отдельный тип, чтобы не смешиваться с `u32`-полями других API (правило домена).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FormaVersion {
    pub major: u32,
    pub minor: u32,
    pub patch: u32,
}

impl FormaVersion {
    /// Из packed `(major<<16)|(minor<<8)|patch` (FORMA_VERSION_MAKE).
    pub const fn from_packed(v: u32) -> Self {
        Self { major: v >> 16, minor: (v >> 8) & 0xFF, patch: v & 0xFF }
    }

    pub const fn packed(self) -> u32 {
        (self.major << 16) | (self.minor << 8) | self.patch
    }
}

impl std::fmt::Display for FormaVersion {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(out, "{}.{}.{}", self.major, self.minor, self.patch)
    }
}

/// Версия загруженной библиотеки (`forma_version`).
pub fn forma_version() -> FormaVersion {
    FormaVersion::from_packed(unsafe { f::forma_version() })
}

/// Строка версии (`forma_version_string`) — статическая, освобождения не
/// требует; копия в owned `String`.
pub fn forma_version_string() -> String {
    let p = unsafe { f::forma_version_string() };
    if p.is_null() {
        return String::new();
    }
    // SAFETY: статическая NUL-терминированная строка ядра.
    unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
}
