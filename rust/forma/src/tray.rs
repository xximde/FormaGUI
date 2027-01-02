//! Системный трей (`forma_tray.h`).
//!
//! зеркала: `forma_window_tray_create`, `forma_tray_destroy`,
//! `forma_tray_entry_set_checked`, `forma_tray_entry_set_enabled`.
//!
//! # Владение
//! [`FormaTray`] — единственный владелец kernel-объекта (move-only, Drop =
//! `forma_tray_destroy`; двойного разрушения нет). Пункты меню: callback/userdata
//! ядро сохраняет без копирования и вызывает из очереди задач окна (доставка
//! клика — в UI-потоке в начале очереди следующего `forma_window_render`,
//! forma_tray.h:20-27), поэтому boxed-замыкания живут в самом `FormaTray`.
//!
//! # Что происходит, если окно умирает раньше трея
//! Ядро привязывает трей к окну: `forma_window_cleanup` вызывает
//! `forma_tray_window_cleanup` (forma_window.c:272), который ОБОРВАННО
//! освобождает все трэй-объекты без учёта refs (forma_tray.c:166-179).
//! Обёртка не может это заметить: отдельного API живости трея/окна ядро не даёт,
//! а любой kernel-вызов по освободившему указателю — UB уже в C. Поэтому
//! контракт слоя (документирован, а не обеспечен типом): **`FormaTray` обязан
//! быть уничтожен до своего `FormaWindow`** — то же RAII-правило порядка, что
//! у `FormaPopup` и `FormaScreenManager`. Enforcement требует хука в
//! `window.rs` (реестр живых окон) — вне разрешённых файлов; diff предложен
//! в отчёте.
//!
//! # Payload пунктов: намеренная задержка освобождения
//! На явном `Drop` трея при ЖИВОМ окне уже постативленные (но не начатые)
//! задачи доставки могут быть исполнены на следующем render — ядро вызывает
//! сохранённый (callback, userdata) после возврата `forma_tray_destroy`
//! (forma_tray.c:141-158:refs удерживают объект до конца доставки). Сигнала
//! «последняя доставка завершена» публичный API не даёт, поэтому UserData-боксы
//! при Drop НЕ освобождаются (bounded leak на трей, детерминированный вместо
//! UAF); сами замыкания при этом не вызываются повторно — ядро роняет
//! недоставленные задачи на cleanup окна. Это же правило делает повторный
//! delivery безопасным. Отмечено в «риски» MAP-SYS.
//!
//! `forma_tray_entry_set_checked/ enabled` адресуют пункт числом `entry_id` —
//! индексом конфигурации (forma_tray.h:109,115). В слое это новый тип
//! [`FormaTrayEntryId`], а не голый `u32` (правило домена).

use crate::error::{FormaError, FormaResult};
use crate::window::FormaWindow;
use crate::FormaTrayEntryType;
use forma_sys as f;
use std::ffi::CString;
use std::marker::PhantomData;
use std::os::raw::c_void;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::vec::Vec;

/// Идентификатор пункта меню трея — индекс в конфигурации создания.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FormaTrayEntryId(pub u32);

impl FormaTrayEntryId {
    pub const fn raw(self) -> u32 {
        self.0
    }
}

type BoxedEntry = Box<dyn FnMut(&FormaTray, FormaTrayEntryId, bool)>;

/// Конфигурация одного пункта — зеркало `FormaTrayEntryConfig`
/// (type/label/checked/disabled/callback/userdata: userdata = захват замыкания).
pub struct FormaTrayEntryConfig {
    entry_type: FormaTrayEntryType,
    label: Option<String>,
    checked: Option<bool>,
    disabled: Option<bool>,
    on_click: Option<BoxedEntry>,
}

impl FormaTrayEntryConfig {
    /// `FORMA_TRAY_BUTTON`: label обязателен (пустой — отказ ядра).
    pub fn button(label: impl Into<String>) -> Self {
        Self { entry_type: FormaTrayEntryType::Button, label: Some(label.into()), checked: None, disabled: None, on_click: None }
    }
    /// `FORMA_TRAY_CHECKBOX`.
    pub fn checkbox(label: impl Into<String>) -> Self {
        Self { entry_type: FormaTrayEntryType::Checkbox, label: Some(label.into()), checked: None, disabled: None, on_click: None }
    }
    /// `FORMA_TRAY_SEPARATOR`: остальные поля игнорируются ядром.
    pub fn separator() -> Self {
        Self { entry_type: FormaTrayEntryType::Separator, label: None, checked: None, disabled: None, on_click: None }
    }

    pub fn checked(mut self, v: bool) -> Self { self.checked = Some(v); self }
    pub fn disabled(mut self, v: bool) -> Self { self.disabled = Some(v); self }
    /// Колбэк клика: вызывается в UI-потоке на render (moment — не синхронно
    /// с кликом); внутри разрешено менять дерево и сам трей. Дескриптор
    /// `FormaTray` валиден только внутри вызова (стековый, без Drop); сброс
    /// колбэка после создания C не даёт — `on_click` задаётся один раз.
    pub fn on_click<F: FnMut(&FormaTray, FormaTrayEntryId, bool) + 'static>(mut self, f: F) -> Self {
        self.on_click = Some(Box::new(f));
        self
    }
}

/// Конфигурация трея — зеркало `FormaTrayConfig` (icon_path/tooltip/entries/entry_count;
/// служебный `forma_reserved` — всегда false, как фабрика C).
#[derive(Default)]
pub struct FormaTrayConfig {
    icon_path: Option<String>,
    tooltip: Option<String>,
    entries: Vec<FormaTrayEntryConfig>,
}

impl FormaTrayConfig {
    pub fn new() -> Self {
        Self::default()
    }
    /// Путь к растровой иконке; unset — платформенная по умолчанию.
    pub fn icon_path(mut self, v: impl Into<String>) -> Self {
        self.icon_path = Some(v.into());
        self
    }
    /// Текст при наведении (не поддерживается частью платформ).
    pub fn tooltip(mut self, v: impl Into<String>) -> Self {
        self.tooltip = Some(v.into());
        self
    }
    pub fn entry(mut self, e: FormaTrayEntryConfig) -> Self {
        self.entries.push(e);
        self
    }
}

/// Трамплин клика по пункту. Вызывается ядром из задачи доставки UI-потока;
/// `tray` — живой kernel-объект на время вызова.
unsafe extern "C" fn tr_entry(
    tray: *mut f::FormaTray,
    entry_id: u32,
    checked: bool,
    ud: *mut c_void,
) {
    if ud.is_null() {
        return;
    }
    let r = catch_unwind(AssertUnwindSafe(|| {
        // SAFETY: адрес внутренней коробки стабилен (внешняя Box в Vec трея),
        // коробка жива (см. docs-mod про задержку освобождения).
        let b = unsafe { &mut *(ud as *mut BoxedEntry) };
        // Стековый дескриптор без Drop: тот же layout, что у владельца,
        // но raw подменён на аргумент ядра и уничтожения нет (ManuallyDrop).
        let view = std::mem::ManuallyDrop::new(FormaTray {
            raw: tray,
            win: std::ptr::null_mut(),
            handlers: std::vec::Vec::new(),
            _ui: PhantomData,
        });
        b(&view, FormaTrayEntryId(entry_id), checked);
    }));
    if r.is_err() {
        crate::node::note_panic(std::boxed::Box::new("panic in tray entry callback"));
    }
}

/// Владелец kernel-трея, привязанного к окну.
pub struct FormaTray {
    raw: *mut f::FormaTray,
    win: *mut f::FormaWindow,
    /// Двойная коробка как в `handler.rs`: в ядро уходит адрес внутренней,
    /// он не переезжает при росте вектора.
    handlers: Vec<Box<BoxedEntry>>,
    _ui: PhantomData<*mut ()>,
}

impl FormaTray {
    /// `forma_window_tray_create`: только поток-владелец, только корневое окно.
    /// Отказ (NULL окно/config в недоступных фазах, пустой label у BUTTON/CHECKBOX,
    /// неизвестный type, отсутствие tray-поддержки платформы, OOM) ->
    /// `Err(FormaError::Create)`; детали — `forma::diag::error_last()`.
    pub fn create(window: &FormaWindow, config: FormaTrayConfig) -> FormaResult<Self> {
        // Строки читаются ядром только на этом вызове (SDL копирует label/tooltip),
        // но обязуются жить до возврата forma_window_tray_create — поэтому все
        // CString лежат в keep-векторах до конца функции.
        let icon = config.icon_path.as_deref().map(CString::new).transpose().map_err(|_| FormaError::Create)?;
        let tip = config.tooltip.as_deref().map(CString::new).transpose().map_err(|_| FormaError::Create)?;
        let mut labels: Vec<Option<CString>> = Vec::with_capacity(config.entries.len());
        let mut handlers: Vec<Box<BoxedEntry>> = Vec::new();
        let mut sys: Vec<f::FormaTrayEntryConfig> = Vec::with_capacity(config.entries.len());
        for mut e in config.entries {
            let label = match e.entry_type {
                FormaTrayEntryType::Separator => None,
                _ => {
                    let l = e.label.take().unwrap_or_default();
                    if l.is_empty() {
                        return Err(FormaError::Create);
                    }
                    Some(CString::new(l).map_err(|_| FormaError::Create)?)
                }
            };
            let mut ec = f::FormaTrayEntryConfig {
                type_: e.entry_type.to_sys(),
                label: f::FormaString::default(),
                checked: f::FormaBool::default(),
                disabled: f::FormaBool::default(),
                callback: None,
                userdata: std::ptr::null_mut(),
            };
            if let Some(v) = e.checked {
                ec.checked = f::FormaBool { value: v, set: true };
            }
            if let Some(v) = e.disabled {
                ec.disabled = f::FormaBool { value: v, set: true };
            }
            if let Some(cb) = e.on_click.take() {
                let mut outer: Box<BoxedEntry> = Box::new(cb);
                let p: *mut c_void = std::ptr::from_mut::<BoxedEntry>(&mut *outer).cast();
                ec.callback = Some(tr_entry);
                ec.userdata = p;
                handlers.push(outer);
            }
            labels.push(label);
            sys.push(ec);
        }
        // Теперь указатели ec.label валидны: строки лежат в `labels`.
        for (ec, l) in sys.iter_mut().zip(labels.iter()) {
            if let Some(l) = l {
                ec.label = f::FormaString { value: l.as_ptr(), set: true };
            }
        }
        let cfg = f::FormaTrayConfig {
            forma_reserved: false,
            icon_path: icon.as_ref().map_or(f::FormaString::default(), |c| f::FormaString { value: c.as_ptr(), set: true }),
            tooltip: tip.as_ref().map_or(f::FormaString::default(), |c| f::FormaString { value: c.as_ptr(), set: true }),
            entries: if sys.is_empty() { std::ptr::null() } else { sys.as_ptr() },
            entry_count: sys.len(),
        };
        let raw = unsafe { f::forma_window_tray_create(window.raw(), &cfg) };
        // `icon`/`tip`/`labels`/`sys` живы до этой точки; ядро скопировало всё,
        // что требовалось (forma_tray.h:60-64), и после возврата не читает.
        if raw.is_null() {
            return Err(FormaError::Create);
        }
        Ok(Self { raw, win: window.raw(), handlers, _ui: PhantomData })
    }

    /// `forma_tray_entry_set_checked`: false — неверный id или пункт не checkbox.
    pub fn entry_set_checked(&self, entry: FormaTrayEntryId, checked: bool) -> bool {
        unsafe { f::forma_tray_entry_set_checked(self.raw, entry.raw(), checked) }
    }

    /// `forma_tray_entry_set_enabled`: false — неверный id или separator.
    pub fn entry_set_enabled(&self, entry: FormaTrayEntryId, enabled: bool) -> bool {
        unsafe { f::forma_tray_entry_set_enabled(self.raw, entry.raw(), enabled) }
    }

    /// Привязан ли трей к этому окну (сверка без выдачи указателя).
    /// Сырое чтение — `forma::raw::tray_window` под `--features internals`.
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

impl Drop for FormaTray {
    fn drop(&mut self) {
        unsafe { f::forma_tray_destroy(self.raw) };
        // Payload'ы пунктов НЕ освобождаются: post-destroy доставка уже
        // запостированной задачи законна в контракте ядра, а сигнала
        // завершения последней доставки нет (docs-mod). Утечка ограничена
        // числом созданных треев и выбрана осознанно вместо UAF.
        for h in self.handlers.drain(..) {
            std::mem::forget(h);
        }
    }
}
