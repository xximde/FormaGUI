//! Мост «замыкание Rust -> C-колбэк» для именованных обработчиков дескрипторов.
//!
//! C ждёт пару `(fn ptr, void *userdata)`; `userdata` указывает на `Box<dyn
//! FnMut(..)>`, который живёт внутри владельца узла (Tree/pin-корзина), поэтому
//! адрес стабилен. Каждый трамплин:
//!  * проверяет, что указатель ненулевой (нулевой userdata = ошибка связки);
//!  * оборачивает вызов в `catch_unwind(AssertUnwindSafe)` — паника не
//!    раскручивается сквозь C-стек ядра, а откладывается в
//!    флаг, который поднимает `window.run()`/`build()` после выхода из ядра;
//!  * вызывает `Widget::resolve()` для аргумента-виджета, т.е. замыкание
//!    получает проверенный дескриптор, а не сырой указатель.

use crate::handle::Widget;
use forma_sys as f;
use std::panic::{catch_unwind, AssertUnwindSafe};

/// Один связанный обработчик.
///
/// Двойная коробка обязательна: в C уходит адрес *внутренней* `Box`, а он
/// стабилен только внутри внешней аллокации — вектор билдеров (`Base::h`)
/// переезжает при росте, и указатель на его элемент повис бы.
pub type FnW = Box<dyn FnMut(Widget)>;
pub type FnWB = Box<dyn FnMut(Widget, bool)>;
pub type FnWF = Box<dyn FnMut(Widget, f32)>;
pub type FnWUC = Box<dyn FnMut(Widget, usize, &std::ffi::CStr)>;
pub type FnH = Box<dyn FnMut(u64) -> f32>;
pub type FnT = Box<dyn FnMut(u64) -> u32>;

pub enum Handler {
    W(Box<FnW>),
    WB(Box<FnWB>),
    WF(Box<FnWF>),
    WUC(Box<FnWUC>),
    H(Box<FnH>),
    T(Box<FnT>),
}

impl Handler {
    /// Указатель на внутреннюю коробку — то, что уходит в C как userdata.
    ///
    /// Осознанная передача владения: пока указатель жив в C, Rust не держит
    /// `&mut` к той же коробке — вызов происходит только из трамплина, а
    /// коробка обязана пережить виджет (владелец — билдер в `Tree`).
    pub fn ptr(&self) -> *mut std::ffi::c_void {
        match self {
            Self::W(b) => std::ptr::from_ref::<FnW>(&**b).cast_mut().cast(),
            Self::WB(b) => std::ptr::from_ref::<FnWB>(&**b).cast_mut().cast(),
            Self::WF(b) => std::ptr::from_ref::<FnWF>(&**b).cast_mut().cast(),
            Self::WUC(b) => std::ptr::from_ref::<FnWUC>(&**b).cast_mut().cast(),
            Self::H(b) => std::ptr::from_ref::<FnH>(&**b).cast_mut().cast(),
            Self::T(b) => std::ptr::from_ref::<FnT>(&**b).cast_mut().cast(),
        }
    }
}

pub(crate) fn pack_tr_w<F: FnMut(Widget) + 'static>(f_: F) -> Handler {
    Handler::W(Box::new(Box::new(f_)))
}
pub(crate) fn pack_tr_wb<F: FnMut(Widget, bool) + 'static>(f_: F) -> Handler {
    Handler::WB(Box::new(Box::new(f_)))
}
pub(crate) fn pack_tr_wf<F: FnMut(Widget, f32) + 'static>(f_: F) -> Handler {
    Handler::WF(Box::new(Box::new(f_)))
}
pub(crate) fn pack_tr_wuc<F: FnMut(Widget, usize, &std::ffi::CStr) + 'static>(f_: F) -> Handler {
    Handler::WUC(Box::new(Box::new(f_)))
}
pub(crate) fn pack_tr_h<F: FnMut(u64) -> f32 + 'static>(f_: F) -> Handler {
    Handler::H(Box::new(Box::new(f_)))
}
pub(crate) fn pack_tr_t<F: FnMut(u64) -> u32 + 'static>(f_: F) -> Handler {
    Handler::T(Box::new(Box::new(f_)))
}

fn widget_of(w: *mut f::FormaWidget) -> Widget {
    // Виджет жив: ядро вызывает нас в его контексте.
    unsafe { crate::node::adopt_widget(w) }
}

/// Общий каркас: нулевой указатель и паника наружу не выпускаются.
fn guard<R: Default>(ud: *mut std::ffi::c_void, body: impl FnOnce() -> R) -> R {
    if ud.is_null() {
        return R::default();
    }
    // Снятие payload изнутри колбэка паркуется до конца кадра: под этим
    // вызовом ещё лежит исполняемое тело замыкания (`handle::release`).
    let _d = crate::handle::dispatch_enter();
    match catch_unwind(AssertUnwindSafe(body)) {
        Ok(v) => v,
        Err(e) => {
            crate::node::note_panic(e);
            R::default()
        }
    }
}

/// Трамплин одного C-типа: `(FormaWidget *, …аргументы события…, void *userdata)`.
/// `$conv` — как именно аргумент уходит в замыкание (сырой указатель строки
/// превращается в `&CStr` здесь, а не в теле вызывающего кода).
macro_rules! trampoline {
    ($name:ident, $boxty:ty, $($arg:ident : $aty:ty => $conv:expr),*) => {
        pub(crate) unsafe extern "C" fn $name(
            w: *mut f::FormaWidget $(, $arg: $aty)*, ud: *mut std::ffi::c_void
        ) {
            guard(ud, || {
                let b = &mut *(ud as *mut $boxty);
                (b)(widget_of(w), $($conv),*);
            });
        }
    };
}

trampoline!(tr_w, Box<dyn FnMut(Widget)>,);
trampoline!(tr_wb, Box<dyn FnMut(Widget, bool)>, v: bool => v);
trampoline!(tr_wf, Box<dyn FnMut(Widget, f32)>, v: f32 => v);
trampoline!(tr_wuc, Box<dyn FnMut(Widget, usize, &std::ffi::CStr)>,
    i: usize => i,
    s: *const std::os::raw::c_char => crate::node::cstr_or_empty(s));

/// Recycler-фабрики с ответом ядру (`FormaRecyclerHeightFn`/`TemplateFn`,
/// forma_recycler.h:93,102). Паника или нулевой payload -> нейтральный `0`:
/// ядро откатывается к дефолтной высоте/шаблону.
pub(crate) unsafe extern "C" fn tr_h(index: u64, ud: *mut std::ffi::c_void) -> f32 {
    guard(ud, || {
        let b = &mut *(ud as *mut FnH);
        (b)(index)
    })
}

pub(crate) unsafe extern "C" fn tr_t(index: u64, ud: *mut std::ffi::c_void) -> u32 {
    guard(ud, || {
        let b = &mut *(ud as *mut FnT);
        (b)(index)
    })
}

/// Вызов обработчика события (`FormaEventCallbackFn`) — аргумент не виджет, а
/// событие; см. events.rs.
pub(crate) unsafe extern "C" fn tr_event(
    ev: *mut f::FormaEvent,
    ud: *mut std::ffi::c_void,
) {
    guard(ud, || {
        let b = &mut *(ud as *mut crate::events::BoxedHandler);
        let e = crate::events::Event::from_raw(ev);
        (b)(e);
    });
}

// --- Recycler: шаблон-фабрика (forma_recycler.h:49-86) ----------------------

/// Payload одного шаблона: все четыре колбэка делят одну коробку, её адрес
/// уходит в ядро как `userdata` и остаётся валидным до снятия записи реестра
/// виджета-списка (`handle::pin_res`). Ядро копирует саму структуру
/// `FormaRecyclerTemplate` (`forma_recycler.c:1520`), поэтому transient-копия
/// на время вызова `add_template` sound.
pub(crate) struct RecTpl {
    pub win: *mut f::FormaWindow,
    pub create: Box<dyn for<'x> FnMut(&'x crate::imperative::FormaUiContext<'x>) -> Option<Widget> + 'static>,
    pub bind: Box<dyn FnMut(Widget, u64) + 'static>,
    pub unbind: Option<Box<dyn FnMut(Widget, u64) + 'static>>,
    pub fill: Option<Box<dyn for<'x> FnMut(&'x crate::imperative::FormaUiContext<'x>, Widget, u32) + 'static>>,
}

/// Экземпляр из колбэка ядра -> дескриптор: переиспользует запись реестра,
/// выданную `create` (именованный виджет виден поиску окна, см.
/// `tests/probe_detached.rs`).
fn item(t: &RecTpl, w: *mut f::FormaWidget) -> Widget {
    crate::imperative::created(t.win, w).unwrap_or_else(Widget::dead)
}

pub(crate) unsafe extern "C" fn tr_rec_create(
    _tid: u32,
    ud: *mut std::ffi::c_void,
) -> *mut f::FormaWidget {
    guard(ud, || {
        let t = &mut *(ud as *mut RecTpl);
        let ctx = crate::imperative::FormaUiContext::new(t.win);
        (t.create)(&ctx).and_then(|w| w.resolve()).unwrap_or(std::ptr::null_mut())
    })
}

pub(crate) unsafe extern "C" fn tr_rec_bind(
    it: *mut f::FormaWidget,
    index: u64,
    ud: *mut std::ffi::c_void,
) {
    guard(ud, || {
        let t = &mut *(ud as *mut RecTpl);
        let h = item(t, it);
        (t.bind)(h, index);
    });
}

pub(crate) unsafe extern "C" fn tr_rec_unbind(
    it: *mut f::FormaWidget,
    index: u64,
    ud: *mut std::ffi::c_void,
) {
    guard(ud, || {
        let t = &mut *(ud as *mut RecTpl);
        let h = item(t, it);
        if let Some(f) = t.unbind.as_mut() {
            (f)(h, index);
        }
    });
}

pub(crate) unsafe extern "C" fn tr_rec_fill(
    root: *mut f::FormaWidget,
    tid: u32,
    ud: *mut std::ffi::c_void,
) {
    guard(ud, || {
        let t = &mut *(ud as *mut RecTpl);
        let h = item(t, root);
        if let Some(f) = t.fill.as_mut() {
            let ctx = crate::imperative::FormaUiContext::new(t.win);
            (f)(&ctx, h, tid);
        }
    });
}

// --- нативный диалог выбора файла (forma_dialog.h:41-47) --------------------

/// Коробка одноразового колбэка диалога: `take` гарантирует, что повторный
/// вызов ядра не воспроизведёт замыкание (контракт — «ровно один раз»).
pub(crate) type PickFn = Option<Box<dyn FnOnce(crate::imperative::FormaFilePick)>>;

pub(crate) unsafe extern "C" fn tr_pick(
    files: *const *const std::os::raw::c_char,
    ud: *mut std::ffi::c_void,
) {
    guard(ud, || {
        let b = &mut *(ud as *mut PickFn);
        if let Some(f) = b.take() {
            f(crate::imperative::pick_from_sys(files));
        }
    });
}
