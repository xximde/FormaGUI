//! События: оба существующих в C механизма, каждый с императивным двойником.
//!
//! В публичном C API их два (EVENTS.md):
//!  1. **именованные слоты** — `FormaUIEvents` в декларативном описании
//!     (10 мышино-драговых слотов + один общий `userdata`) и точечные
//!     сеттеры вида `forma_button_set_on_click`;
//!  2. **универсальная подписка** — `forma_widget_on`/`forma_window_on` с
//!     `FormaEventType` и `FormaSubscription` (все 21 тип).
//! Оба доступны в Rust; финальный синтаксис декларативной формы
//! остаётся за владельцем — здесь реализованы варианты A (слоты) и B
//! (универсальный `on`), оба с императивными эквивалентами.
//!
//! Жизни: `Event<'a>` параметрирован временем жизни диспетча, а не `'static`
//! (замена stage-I `Event<'static>`, пункт М11). Строки `text_input`/`drop`
//! копируются: в SDL3 они живут до следующего `SDL_PumpEvents`.

use crate::handle::Widget;
use crate::node::{self, Store};
use forma_sys as f;
use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::CStr;

/// Зеркало `FormaEventType` (21 значение).
#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
#[repr(i32)]
pub enum FormaEventType {
    MouseMove = f::FORMA_EVENT_MOUSE_MOVE,
    MouseDown = f::FORMA_EVENT_MOUSE_DOWN,
    MouseUp = f::FORMA_EVENT_MOUSE_UP,
    MouseDoubleClick = f::FORMA_EVENT_MOUSE_DOUBLE_CLICK,
    MouseWheel = f::FORMA_EVENT_MOUSE_WHEEL,
    MouseEnter = f::FORMA_EVENT_MOUSE_ENTER,
    MouseLeave = f::FORMA_EVENT_MOUSE_LEAVE,
    KeyDown = f::FORMA_EVENT_KEY_DOWN,
    KeyUp = f::FORMA_EVENT_KEY_UP,
    WindowFocus = f::FORMA_EVENT_WINDOW_FOCUS,
    DragStart = f::FORMA_EVENT_DRAG_START,
    DragMove = f::FORMA_EVENT_DRAG_MOVE,
    DragEnd = f::FORMA_EVENT_DRAG_END,
    TextInput = f::FORMA_EVENT_TEXT_INPUT,
    WindowResized = f::FORMA_EVENT_WINDOW_RESIZED,
    WindowCloseRequested = f::FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
    DropFile = f::FORMA_EVENT_DROP_FILE,
    DropText = f::FORMA_EVENT_DROP_TEXT,
    WindowMinimized = f::FORMA_EVENT_WINDOW_MINIMIZED,
    WindowMaximized = f::FORMA_EVENT_WINDOW_MAXIMIZED,
    WindowRestored = f::FORMA_EVENT_WINDOW_RESTORED,
}

impl FormaEventType {
    pub fn to_sys(self) -> f::FormaEventType {
        self as f::FormaEventType
    }
    pub fn from_sys(v: f::FormaEventType) -> Option<Self> {
        if (v as i32) < 0 || v as u32 > 20 {
            return None;
        }
        Some(unsafe { std::mem::transmute::<i32, FormaEventType>(v as i32) })
    }
}

/// Мышь/клавиатура/перетаскивание: координаты логические, px.
#[derive(Clone, Copy, Debug)]
pub struct Pointer {
    pub x: f32,
    pub y: f32,
}

#[derive(Clone, Copy, Debug)]
pub struct KeyInfo {
    pub keycode: u32,
    pub scancode: i32,
    pub mods: u32,
    pub repeat: bool,
}

/// Просмотр события. Время жизни = стек диспетча, наружу не выносится.
pub struct Event<'a> {
    ev: &'a mut f::FormaEvent,
}

impl<'a> Event<'a> {
    pub(crate) fn from_raw(p: *mut f::FormaEvent) -> Event<'a> {
        Event { ev: unsafe { &mut *p } }
    }

    pub fn kind(&self) -> Option<FormaEventType> {
        FormaEventType::from_sys(self.ev.type_)
    }

    /// Виджет-мишень (проверенный дескриптор; `None`, если мишень — окно).
    pub fn target(&self) -> Option<Widget> {
        if self.ev.target_kind != f::FORMA_EVENT_TARGET_WIDGET || self.ev.target.is_null() {
            return None;
        }
        Some(unsafe { node::adopt_widget(self.ev.target) })
    }

    pub fn target_enabled(&self) -> bool {
        self.ev.target_enabled
    }
    /// Уже обработано (отслеживается ядром).
    pub fn handled(&self) -> bool {
        self.ev.handled
    }
    /// Пометить обработанным: остальные подписчики не вызываются.
    pub fn set_handled(&mut self) {
        self.ev.handled = true;
    }
    pub fn default_prevented(&self) -> bool {
        self.ev.default_prevented
    }
    /// Отменить действие по умолчанию (ядро фиксирует `FormaUIResult`-семантику).
    pub fn prevent_default(&mut self) {
        self.ev.default_prevented = true;
    }

    pub fn pointer(&self) -> Option<Pointer> {
        match self.kind()? {
            FormaEventType::MouseMove => {
                let p = unsafe { self.ev.as_.mouse_move };
                Some(Pointer { x: p.x, y: p.y })
            }
            FormaEventType::MouseDown | FormaEventType::MouseUp | FormaEventType::MouseDoubleClick => {
                let p = unsafe { self.ev.as_.mouse_button };
                Some(Pointer { x: p.x, y: p.y })
            }
            FormaEventType::MouseWheel => {
                let p = unsafe { self.ev.as_.wheel };
                Some(Pointer { x: p.x, y: p.y })
            }
            FormaEventType::MouseEnter | FormaEventType::MouseLeave => Some(Pointer { x: 0.0, y: 0.0 }),
            FormaEventType::DragStart | FormaEventType::DragMove | FormaEventType::DragEnd => {
                let p = unsafe { self.ev.as_.drag };
                Some(Pointer { x: p.x, y: p.y })
            }
            FormaEventType::DropFile | FormaEventType::DropText => {
                let p = unsafe { self.ev.as_.drop };
                Some(Pointer { x: p.x, y: p.y })
            }
            _ => None,
        }
    }

    /// Кнопка мыши (`FORMA_EVENT_MOUSE_BUTTON_*`), если событие кнопочное.
    pub fn button(&self) -> Option<i32> {
        match self.kind()? {
            FormaEventType::MouseDown | FormaEventType::MouseUp | FormaEventType::MouseDoubleClick => {
                Some(unsafe { self.ev.as_.mouse_button.button })
            }
            FormaEventType::DragStart | FormaEventType::DragMove | FormaEventType::DragEnd => {
                Some(unsafe { self.ev.as_.drag.button })
            }
            _ => None,
        }
    }

    /// Смещение колеса: `x` — горизонталь, `flipped` — инверсия прокрутки.
    pub fn wheel(&self) -> Option<(f32, bool)> {
        (self.kind()? == FormaEventType::MouseWheel)
            .then(|| unsafe { (self.ev.as_.wheel.x, self.ev.as_.wheel.flipped) })
    }

    pub fn key(&self) -> Option<KeyInfo> {
        (matches!(self.kind()?, FormaEventType::KeyDown | FormaEventType::KeyUp))
            .then(|| unsafe {
                let k = self.ev.as_.key;
                KeyInfo { keycode: k.keycode, scancode: k.scancode, mods: k.mods, repeat: k.repeat }
            })
    }

    pub fn focus_gained(&self) -> Option<bool> {
        (self.kind()? == FormaEventType::WindowFocus).then(|| unsafe { self.ev.as_.window_focus.gained })
    }

    pub fn size(&self) -> Option<(f32, f32)> {
        (self.kind()? == FormaEventType::WindowResized)
            .then(|| unsafe { (self.ev.as_.window_resized.width, self.ev.as_.window_resized.height) })
    }

    /// Введённый текст. Копия: указатель C живёт до следующего pump-цикла SDL3.
    pub fn text(&self) -> Option<String> {
        if self.kind()? != FormaEventType::TextInput {
            return None;
        }
        let t = unsafe { self.ev.as_.text_input };
        if t.text.is_null() || t.length == 0 {
            return Some(String::new());
        }
        let bytes = unsafe { std::slice::from_raw_parts(t.text as *const u8, t.length as usize) };
        Some(String::from_utf8_lossy(bytes).into_owned())
    }

    /// Данные drop-события (путь файла или текст) — копия по той же причине.
    pub fn drop_data(&self) -> Option<String> {
        match self.kind()? {
            FormaEventType::DropFile | FormaEventType::DropText => {}
            _ => return None,
        }
        let p = unsafe { self.ev.as_.drop.data };
        (!p.is_null()).then(|| unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned())
    }

    pub fn drag_delta(&self) -> Option<(f32, f32, f32, f32)> {
        match self.kind()? {
            FormaEventType::DragStart | FormaEventType::DragMove | FormaEventType::DragEnd => {}
            _ => return None,
        }
        let d = unsafe { self.ev.as_.drag };
        Some((d.dx, d.dy, d.start_x, d.start_y))
    }
}

pub(crate) type BoxedHandler = Box<dyn for<'e> FnMut(Event<'e>)>;

/// Таблица обработчиков одного узла/окна. `Box` даёт стабильный адрес, который
/// уходит в C как общий `userdata`.
pub(crate) struct EvTable {
    pub map: HashMap<i32, BoxedHandler>,
}

impl Default for EvTable {
    fn default() -> Self {
        Self { map: HashMap::new() }
    }
}

/// Декларативный набор обработчиков узла (`FormaUIEvents` в C).
#[derive(Default)]
pub struct Events {
    tab: RefCell<Box<EvTable>>,
}

/// Именованные слоты C: (поле дескриптора, тип события).
const UI_SLOTS: &[(&str, i32)] = &[
    ("on_move", f::FORMA_EVENT_MOUSE_MOVE),
    ("on_down", f::FORMA_EVENT_MOUSE_DOWN),
    ("on_up", f::FORMA_EVENT_MOUSE_UP),
    ("on_double_click", f::FORMA_EVENT_MOUSE_DOUBLE_CLICK),
    ("on_wheel", f::FORMA_EVENT_MOUSE_WHEEL),
    ("on_enter", f::FORMA_EVENT_MOUSE_ENTER),
    ("on_leave", f::FORMA_EVENT_MOUSE_LEAVE),
    ("on_drag_start", f::FORMA_EVENT_DRAG_START),
    ("on_drag_move", f::FORMA_EVENT_DRAG_MOVE),
    ("on_drag_end", f::FORMA_EVENT_DRAG_END),
];

impl Events {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn is_empty(&self) -> bool {
        self.tab.borrow().map.is_empty()
    }

    /// Подписка на тип события (вариант B — универсальный, все 21 тип).
    pub fn on<F>(self, t: FormaEventType, f: F) -> Self
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        self.insert(t, f);
        self
    }

    pub(crate) fn insert<F>(&self, t: FormaEventType, f: F)
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        self.tab.borrow_mut().map.insert(t as i32, Box::new(f));
    }

    /// Дескриптор `FormaUIEvents`: заполняются только те слоты, на которые есть
    /// подписка; общий `userdata` = адрес таблицы.
    pub(crate) fn materialize(&self, st: &mut Store) -> *const f::FormaUIEvents {
        let mut d = f::FormaUIEvents::default();
        let mut tab = self.tab.borrow_mut();
        let ud: *mut std::ffi::c_void = std::ptr::from_mut::<EvTable>(&mut *tab).cast();
        let keys: Vec<i32> = tab.map.keys().cloned().collect();
        if keys.is_empty() {
            return std::ptr::null();
        }
        for (name, ty) in UI_SLOTS {
            if !keys.contains(ty) {
                continue;
            }
            match *name {
                "on_move" => d.on_move = Some(tr_decl),
                "on_down" => d.on_down = Some(tr_decl),
                "on_up" => d.on_up = Some(tr_decl),
                "on_double_click" => d.on_double_click = Some(tr_decl),
                "on_wheel" => d.on_wheel = Some(tr_decl),
                "on_enter" => d.on_enter = Some(tr_decl),
                "on_leave" => d.on_leave = Some(tr_decl),
                "on_drag_start" => d.on_drag_start = Some(tr_decl),
                "on_drag_move" => d.on_drag_move = Some(tr_decl),
                "on_drag_end" => d.on_drag_end = Some(tr_decl),
                _ => {}
            }
        }
        d.userdata = ud;
        st.put(d)
    }

    /// Универсальная подписка виджета (`forma_widget_on`) — для типов, у которых
    /// нет именованного слота (клавиатура, текст, drop, размеры окна).
    pub(crate) fn userdata(&self) -> *mut std::ffi::c_void {
        std::ptr::from_mut::<EvTable>(&mut *self.tab.borrow_mut()).cast()
    }

    /// Типы, не покрытые именованными слотами: для них после сборки вешается
    /// `forma_widget_on`. Слоты, уже заполненные в `FormaUIEvents`, повторно не
    /// подписываются — иначе обработчик вызывался бы дважды за кадр.
    pub(crate) fn universal(&self) -> Vec<f::FormaEventType> {
        let tab = self.tab.borrow();
        tab.map
            .keys()
            .filter(|k| !UI_SLOTS.iter().any(|(_, t)| t == *k))
            .copied()
            .collect()
    }
}

/// Трамплин декларативных слотов: dispatch по типу события из общей таблицы.
unsafe extern "C" fn tr_decl(ev: *mut f::FormaEvent, ud: *mut std::ffi::c_void) {
    if ev.is_null() || ud.is_null() {
        return;
    }
    let _d = crate::handle::dispatch_enter();
    let r = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let tab = &mut *(ud as *mut EvTable);
        let ty = (*ev).type_;
        if let Some(cb) = tab.map.get_mut(&ty) {
            cb(Event::from_raw(ev));
        }
    }));
    if r.is_err() {
        node::note_panic(Box::new("panic in event handler"));
    }
}
