//! Системный буфер обмена (`forma_clipboard.h`).
//!
//! зеркала: `forma_clipboard_set_text`, `get_text`, `has_text`, `set_data`,
//! `clear_data`, `get_data`, `has_data`, `get_mime_types`.
//!
//! # Владение памятью
//!  * `forma_clipboard_get_text`, `forma_clipboard_get_data`,
//!    `forma_clipboard_get_mime_types` возвращают kernel-allocated блоки
//!    (освобождаются `forma_free`, forma_clipboard.h:18-19): каждый снимается
//!    ровно один раз через [`crate::sysinfo::FreeGuard`] — на всех путях
//!    выхода, включая не-UTF-8 (конвертация lossy) и panic между копированием
//!    и выходом из области guard.
//!  * `forma_clipboard_set_data` — SDL lazy-pull модель: ядро сохраняет
//!    (callback, cleanup, userdata, mime_types) БЕЗ копирования и вызывает
//!    cleanup ровно один раз — при `clear_data`, при замене данных или при
//!    завершении runtime (forma_clipboard.h:36-63, forma_system.c:41-53).
//!    Поэтому слой передаёт ядру кучу-стабильный [`Payload`] и считает
//!    публикацию принятой только при `true`; при отказе ядро cleanup не
//!    вызывает — payload освобождает сам слой (тоже ровно один раз).
//!
//! # Контракт реентерабельности
//! Callback ядро вызывает в потоке-владельце в произвольный момент pump'а
//! (на Windows — синхронно внутри `forma_clipboard_set_data`/`clear_data` для
//! текстовых MIME, forma_clipboard.h:41-44). Ядро на время колбэка поднимает
//! глубину и ОТКЛОНЯЕТ любые вызовы clipboard API из него (API-52,
//! forma_system.c:65-70): повторный вход в setter — UAF на освобождаемом
//! SDL mime-массиве, повторный `get_data` — рекурсия провайдера. Наш трамплин
//! kernel-вызовов не делает вообще; пользовательское замыкание тоже не должно
//! их делать — это зафиксированное правило. Паника замыкания перехвачена
//! `catch_unwind` и поднимется наружу через [`crate::node::take_panic`],
//! никогда не раскручиваясь сквозь C-стек (тот же приём, что `handler::guard`).
//!
//! Буфер, отданный callback'ом, обязан жить до cleanup (forma_clipboard.h:45-47):
//! каждый выданный блок складывается в `Payload::issued` и освобождается только
//! в cleanup.

use crate::sysinfo::{adopt_string, FreeGuard};
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::{CStr, CString};
use std::marker::PhantomData;
use std::os::raw::c_char;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::vec::Vec;

const MIME_MAX_SCAN: usize = 4096;

/// Записывает UTF-8 текст (`forma_clipboard_set_text`). Пустая строка —
/// очистка текста (эквивалент по контракту forma_clipboard.h:22-24);
/// встроенный NUL отклоняется слоем (ядро отвергает NULL-аргумент).
pub fn forma_clipboard_set_text(text: &str) -> bool {
    match CString::new(text) {
        Ok(c) => unsafe { f::forma_clipboard_set_text(c.as_ptr()) },
        Err(_) => false,
    }
}

/// Читает текст (`forma_clipboard_get_text`) -> owned `String`.
/// Блок снимается `forma_free` ровно один раз (`adopt_string`).
/// `None` — отказ/чужой поток; `Some("")` — буфер пуст (различает
/// [`has_text`], как и предписано заголовком).
pub fn forma_clipboard_get_text() -> Option<String> {
    adopt_string(unsafe { f::forma_clipboard_get_text() })
}

/// Есть ли непустой текст (`forma_clipboard_has_text`). false — нет или отказ.
pub fn forma_clipboard_has_text() -> bool {
    unsafe { f::forma_clipboard_has_text() }
}

/// Бинарные данные MIME-типа (`forma_clipboard_get_data`). Копирует `size`
/// байт в owned `Vec<u8>` и освобождает kernel-блок ровно один раз.
/// `None` — типа нет, отказ, чужой поток. Терминальный NUL (для текстовых
/// типов) в размер не входит и не копируется.
pub fn forma_clipboard_get_data(mime_type: &str) -> Option<Vec<u8>> {
    let m = CString::new(mime_type).ok()?;
    let mut size = 0usize;
    let p = unsafe { f::forma_clipboard_get_data(m.as_ptr(), std::ptr::from_mut(&mut size)) };
    if p.is_null() {
        return None;
    }
    let _g = FreeGuard::new(p);
    // SAFETY: контракт — ненулевой блок живёт не меньше *size байт.
    Some(unsafe { std::slice::from_raw_parts(p.cast::<u8>(), size) }.to_vec())
}

/// Есть ли данные MIME-типа (`forma_clipboard_has_data`).
pub fn forma_clipboard_has_data(mime_type: &str) -> bool {
    match CString::new(mime_type) {
        Ok(c) if !c.as_bytes().is_empty() => unsafe { f::forma_clipboard_has_data(c.as_ptr()) },
        _ => false,
    }
}

/// Список MIME-типов (`forma_clipboard_get_mime_types`): одна аллокация
/// ядра, один `forma_free` (блоком, не строками). `Vec` пуст — буфер пуст
/// либо отказ; `count`-аргумент C отражён длиной вектора.
pub fn forma_clipboard_get_mime_types() -> Vec<String> {
    let mut count = 0usize;
    let arr = unsafe { f::forma_clipboard_get_mime_types(std::ptr::from_mut(&mut count)) };
    if arr.is_null() {
        return Vec::new();
    }
    let _g = FreeGuard::new(arr.cast());
    let mut out = Vec::new();
    // Контракт: массив завершается NULL-элементом. count — advisory
    // (кольцо чужих форматов может меняться), поэтому сканируем до NULL с
    // жёстким потолком на случай испорченной терминации.
    let limit = count.saturating_add(1).clamp(1, MIME_MAX_SCAN);
    for i in 0..limit {
        let e = unsafe { *arr.add(i) };
        if e.is_null() {
            break;
        }
        out.push(unsafe { CStr::from_ptr(e) }.to_string_lossy().into_owned());
    }
    out
}

// --- set_data: публикация с lazy-pull callback ------------------------------

/// Куча-стабильный payload публикации: живёт в одном `Box`, уходит в ядро как
/// `userdata`, освобождается трамплином cleanup ровно один раз.
struct Payload<Fb, Cl>
where
    Fb: FnMut(&str) -> Option<Vec<u8>>,
    Cl: FnOnce(),
{
    provider: Fb,
    cleanup: Cl,
    /// Владельческие MIME-строки: ядро их НЕ копирует (forma_clipboard.h:59-60),
    /// массив обязан жить до cleanup.
    mimes: Vec<CString>,
    /// `const char *const *` на данные `mimes` — адрес стабилен внутри бокса.
    ptrs: Vec<*const c_char>,
    /// Каждый выданный платформе буфер — отдельный `Box`, адрес неизменен
    /// до cleanup (данные читаются SDL после возврата callback).
    issued: Vec<Box<[u8]>>,
}

thread_local! {
    /// Payload'и, переданные ядру и ещё не пропустившие cleanup. Нужен для
    /// того, чтобы `Drop` публикации не звал `clear_data` после того, как
    /// ядро уже само сняло публикацию (замена данных, shutdown runtime).
    static LIVE: RefCell<Vec<*mut std::ffi::c_void>> = const { RefCell::new(Vec::new()) };
}

fn live_take(ptr: *mut std::ffi::c_void) -> bool {
    LIVE.with(|l| {
        let mut v = l.borrow_mut();
        if let Some(i) = v.iter().position(|p| *p == ptr) {
            v.remove(i);
            return true;
        }
        false
    })
}

/// RAII-публикация `forma_clipboard_set_data`. Владеет boxed-closure до
/// момента, когда ядро выполнит cleanup; `Drop` снимает публикацию
/// (`forma_clipboard_clear_data`). Клонированию не подлежит, ядро обязано
/// вызвать cleanup ровно один раз — двойного освобождения нет ни на одном
/// из путей (Drop / замена / shutdown).
pub struct FormaClipboardPublication {
    payload: *mut std::ffi::c_void,
    /// Поток-владелец: колбэки и cleanup идут только в нём; тип не Send.
    _ui: PhantomData<*mut ()>,
}

impl Drop for FormaClipboardPublication {
    fn drop(&mut self) {
        // Если cleanup уже отработал (замена публикаций, shutdown), ядро
        // ничего не держит — повторный clear_data не вызываем: он мог бы
        // снять ЧУЖУЮ действующую публикацию.
        if !live_take(self.payload) {
            return;
        }
        // Реентерабельный вход (drop из clipboard-колбэка) ядро отклонит;
        // payload тогда переживёт cleanup до замены/shutdown — без UB и без
        // double-free: удаление уже сделано выше, повторного clear не будет.
        unsafe { f::forma_clipboard_clear_data() };
    }
}

/// Трамплин провайдера: `(userdata, mime_type, *size) -> const void *`.
unsafe extern "C" fn tr_data<Fb, Cl>(
    ud: *mut std::ffi::c_void,
    mime: *const c_char,
    size: *mut usize,
) -> *mut std::ffi::c_void
where
    Fb: FnMut(&str) -> Option<Vec<u8>>,
    Cl: FnOnce(),
{
    if size.is_null() {
        return std::ptr::null_mut();
    }
    // SAFETY: контракт kernel — для текстовых типов размер обязано обнулить,
    // если данных нет; пишем ноль до любого выхода.
    unsafe { *size = 0 };
    if ud.is_null() {
        return std::ptr::null_mut();
    }
    let r = catch_unwind(AssertUnwindSafe(|| {
        // SAFETY: адрес стабилен в Box-payload, жив до cleanup, тип — тот же
        // monomorph, чей указатель уходил в set_data (двойной Box не нужен:
        // адрес бокса не переезжает).
        let p = unsafe { &mut *(ud as *mut Payload<Fb, Cl>) };
        // mime_type == NULL: сигнал очистки (forma_clipboard.h:53-55). Данные
        // освободим в cleanup — раньше нельзя (SDL может читать буфер).
        if mime.is_null() {
            return std::ptr::null_mut();
        }
        let m = unsafe { CStr::from_ptr(mime) }.to_string_lossy().into_owned();
        match (p.provider)(&m) {
            Some(bytes) => {
                let len = bytes.len();
                // Нулевая длина: отдельная одно-байтовая аллокация, чтобы
                // ядро получило валидный (а не dangling) указатель при size 0.
                let b: Box<[u8]> =
                    if len == 0 { vec![0u8].into_boxed_slice() } else { bytes.into_boxed_slice() };
                let ptr: *mut std::ffi::c_void = b.as_ptr().cast_mut().cast();
                // SAFETY: указатель на данные бокса; бокс остаётся в issued
                // до cleanup — валидность буфера покрыта контрактом.
                unsafe { *size = len };
                p.issued.push(b);
                ptr
            }
            None => std::ptr::null_mut(),
        }
    }));
    match r {
        Ok(v) => v,
        Err(e) => {
            crate::node::note_panic(e);
            std::ptr::null_mut()
        }
    }
}

/// Трамплин cleanup: вызывается ядром ровно один раз на принятую публикацию.
unsafe extern "C" fn tr_cleanup<Fb, Cl>(ud: *mut std::ffi::c_void)
where
    Fb: FnMut(&str) -> Option<Vec<u8>>,
    Cl: FnOnce(),
{
    if ud.is_null() {
        return;
    }
    live_take(ud);
    let r = catch_unwind(AssertUnwindSafe(|| {
        // SAFETY: блок аллоцирован set_data этого же monomorph и ещё не
        // освобождался: ядро гарантирует однократность cleanup.
        let p = unsafe { Box::from_raw(ud as *mut Payload<Fb, Cl>) };
        let Payload { provider, cleanup, mimes, ptrs, issued } = *p;
        // Сначала роняем всё, что может panic'овать само по себе (Drop
        // пользовательского замыкания), потом исполняем cleanup.
        drop((provider, mimes, ptrs, issued));
        cleanup();
    }));
    if r.is_err() {
        crate::node::note_panic(Box::new("panic in clipboard cleanup"));
    }
}

/// Публикует данные произвольного MIME-типа (`forma_clipboard_set_data`).
///
///  * `provider` вызывается ядром лениво (момент не фиксирован контрактом,
///    см. module docs) с запрошенным MIME; `Some(bytes)` — отдать данные,
///    `None` — у нас этого типа нет;
///  * `cleanup` — зеркало C-аргумента `cleanup`: исполняется ровно один раз,
///    когда публикация снята (Drop returned значения, `clear_data`, замена
///    другой публикацией или shutdown runtime);
///  * `userdata` как отдельный аргумент не нужен: состояние живёт в захвате
///    замыканий (единственное отличие от C-сигнатуры, внесённое
///    безопасностью);
///  * пустой список MIME или встроенный NUL — `None` без обращения к ядру
///    (ядро отвергает это же, forma_system.c:120-124).
///
/// Возвращает RAII-публикацию; `Drop` = `forma_clipboard_clear_data`.
pub fn forma_clipboard_set_data<Fb, Cl>(provider: Fb, cleanup: Cl, mime_types: &[&str]) -> Option<FormaClipboardPublication>
where
    Fb: FnMut(&str) -> Option<Vec<u8>> + 'static,
    Cl: FnOnce() + 'static,
{
    if mime_types.is_empty() {
        return None;
    }
    let mimes: Vec<CString> = mime_types.iter().map(|m| CString::new(*m).ok()).collect::<Option<_>>()?;
    if mimes.iter().any(|c| c.as_bytes().is_empty()) {
        return None;
    }
    let mut boxed = Box::new(Payload {
        provider,
        cleanup,
        mimes,
        ptrs: Vec::new(),
        issued: Vec::new(),
    });
    // Указатели на CString-данные: перемещение Vec<CString> не перемещает
    // сами буферы, а бокс после into_raw не двигается вовсе.
    boxed.ptrs = boxed.mimes.iter().map(|c| c.as_ptr()).collect();
    let payload: *mut Payload<Fb, Cl> = Box::into_raw(boxed);
    let (ptrs, count) = unsafe { ((*payload).ptrs.as_ptr(), (*payload).ptrs.len()) };
    let ok = unsafe {
        f::forma_clipboard_set_data(
            Some(tr_data::<Fb, Cl>),
            Some(tr_cleanup::<Fb, Cl>),
            payload.cast(),
            ptrs,
            count,
        )
    };
    if ok {
        LIVE.with(|l| l.borrow_mut().push(payload.cast()));
        return Some(FormaClipboardPublication { payload: payload.cast(), _ui: PhantomData });
    }
    // Ядро cleanup не вызывало (отказ на валидации/платформе) — снимает
    // payload слой; ровно один раз, второй путь (tr_cleanup) недостижим.
    drop(unsafe { Box::from_raw(payload) });
    None
}

/// Снимает публикацию данных приложения (`forma_clipboard_clear_data`).
/// Текст, записанный [`set_text`], снимается той же операцией (форма — как C).
pub fn forma_clipboard_clear_data() -> bool {
    unsafe { f::forma_clipboard_clear_data() }
}
