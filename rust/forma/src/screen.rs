//! Менеджер экранов (`forma_screen.h`).
//!
//! зеркала: `forma_screen_manager_create`, `destroy`, `register`,
//! `unregister`, `switch`, `get_active`.
//!
//! # Владение
//! [`FormaScreenManager`] — единственный владелец kernel-объекта: тип move-only
//! (нет `Clone`/`Copy`), `Drop` вызывает `forma_screen_manager_destroy` — путь
//! к двойному разрушению отсутствует физически.
//!
//! Порядок жизненного цикла (forma_screen.c:286-297, forma_window.c:285): окно
//! при cleanup уничтожает ВСЕ свои менеджеры (`forma_screen_manager_destroy_all`).
//! Поэтому менеджер обязан быть уничтожен ДО своего `FormaWindow` — стандартное
//! RAII-правило «дочнее объявлен — раньше снято». Обернуть это в типы без
//! правки `window.rs` нельзя: `register/switch` живут через пересборки и кадры,
//! а `FormaWindow` требует `&mut` для `render`, т.е. borrow-привязка убила бы
//! главный сценарий (switch из событий кадра). Если пользователь всё же роняет
//! окно раньше — `Drop` менеджера попадёт в освобождённую память (use-after-free);
//! это задокументированный риск, он же — пункт «риски» в MAP-SYS.
//!
//! `forma_screen_manager_destroy` возвращает false, если вызван внутри render
//! или на уничтожаемом окне (forma_screen.c:152): объект тогда остаётся жив в
//! ядре и доуничтожается окном — утечки нет, двойного разрушения нет. Слой не
//! может отличить этот отказ от wrong-thread, поэтому результат Drop-пути не
//! поднимается как ошибка (kernel-контракт это позволяет).
//!
//! Идентичность экрана в C API — имя (`const char*`), отдельного числового
//! ScreenID в ядре нет; слой не изобретает его (правило 1), имена переходят
//! как `&str`/`String`. `forma_screen_manager_get_active` возвращает указатель
//! на строку ВНУТРИ менеджера (forma_screen.c:249-254) — копируется в owned
//! `String`, освобождения не требует и не допускает.

use crate::error::{FormaError, FormaResult};
use crate::handle::Widget;
use crate::window::FormaWindow;
use forma_sys as f;
use std::ffi::CString;
use std::marker::PhantomData;
use std::string::String;

/// Владелец kernel-менеджера экранов окна.
pub struct FormaScreenManager {
    raw: *mut f::FormaScreenManager,
    /// Только для диагностики контракта порядка; операции его не трогают.
    win: *mut f::FormaWindow,
    /// Поток-владелец: ядро отвергает чужие потоки (FORMA_THREAD_REJECT).
    _ui: PhantomData<*mut ()>,
}

impl FormaScreenManager {
    /// `forma_screen_manager_create`: менеджер для окна. Отказ (NULL: чужой
    /// поток, фаза render, destroy_pending, OOM) -> `Err(FormaError::Create)`;
    /// детали — `forma::diag::error_last()`/`op_report`.
    pub fn create(window: &FormaWindow) -> FormaResult<Self> {
        let raw = unsafe { f::forma_screen_manager_create(window.raw()) };
        if raw.is_null() {
            return Err(FormaError::Create);
        }
        Ok(Self { raw, win: window.raw(), _ui: PhantomData })
    }

    /// `forma_screen_manager_register`: имя -> корень-макет. Корень берётся
    /// проверенным дескриптором, мёртвый дескриптор
    /// — false без входа в ядро. Пустое/с NUL имя отклоняется слоем (ядро — то же).
    pub fn register(&mut self, name: &str, layout_root: &Widget) -> bool {
        let n = match CString::new(name) {
            Ok(c) if !c.as_bytes().is_empty() => c,
            _ => return false,
        };
        match layout_root.resolve() {
            Some(w) => unsafe { f::forma_screen_manager_register(self.raw, n.as_ptr(), w) },
            None => false,
        }
    }

    /// `forma_screen_manager_unregister`: снимает экран, возвращает ему видимость;
    /// если он был активен — менеджер переключается на соседа (forma_screen.c:117-138).
    pub fn unregister(&mut self, name: &str) -> bool {
        match CString::new(name) {
            Ok(c) if !c.as_bytes().is_empty() => {
                unsafe { f::forma_screen_manager_unregister(self.raw, c.as_ptr()) }
            }
            _ => false,
        }
    }

    /// `forma_screen_manager_switch`. true = переключено ИЛИ запланировано
    /// (вызов из render/event-dispatch откладывается на конец кадра —
    /// форма возврата ядра, forma_screen.c:237-244).
    pub fn switch(&mut self, name: &str) -> bool {
        match CString::new(name) {
            Ok(c) if !c.as_bytes().is_empty() => {
                unsafe { f::forma_screen_manager_switch(self.raw, c.as_ptr()) }
            }
            _ => false,
        }
    }

    /// `forma_screen_manager_get_active`: активный экран. `None` — нет активного
    /// или отказ. Указатель ядра копируется (принадлежит менеджеру).
    pub fn get_active(&self) -> Option<String> {
        let p = unsafe { f::forma_screen_manager_get_active(self.raw as *const _) };
        if p.is_null() {
            return None;
        }
        // SAFETY: строка жива в записи менеджера до switch/unregister/destroy;
        // копируем сразу. Форма ядра — UTF-8; lossy на случай мусора.
        Some(unsafe { std::ffi::CStr::from_ptr(p) }.to_string_lossy().into_owned())
    }

    /// Принадлежит ли менеджер этому окну (forma_screen_manager_create хранит
    /// владельца). Сверка без выдачи указателя наружу; сырое чтение —
    /// `forma::raw::screen_window` под `--features internals`.
    pub fn owner_is(&self, w: &crate::window::FormaWindow) -> bool {
        std::ptr::eq(self.win, w.raw())
    }

    /// Сырой указатель окна-владельца: нужен только `forma::raw` под
    /// `--features internals`
    ///.
    #[cfg(feature = "internals")]
    pub(crate) fn window_raw(&self) -> *mut f::FormaWindow {
        self.win
    }
}

impl Drop for FormaScreenManager {
    fn drop(&mut self) {
        unsafe { f::forma_screen_manager_destroy(self.raw) };
    }
}
