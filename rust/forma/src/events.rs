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

/// Зеркало `FormaEventTargetKind` (forma_event.h:85-89): кто был мишенью
/// доставки. `None` — мишени не было (window-level), `Blocked` — событие
/// попало на заблокированное состояние окна и не было доставлено виджету.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(i32)]
pub enum FormaEventTargetKind {
    None = f::FORMA_EVENT_TARGET_NONE,
    Blocked = f::FORMA_EVENT_TARGET_BLOCKED,
    Widget = f::FORMA_EVENT_TARGET_WIDGET,
}

/// Типы, которые `forma_widget_on` отвергает на виджете: window-level события
/// вне клавиатурной тройки (forma_event.c:129-141, forma_widget_events.c:120-127).
/// Для них подписка возможна только через `forma_window_on`.
fn widget_rejected_event(k: i32) -> bool {
    matches!(
        k,
        f::FORMA_EVENT_WINDOW_FOCUS
            | f::FORMA_EVENT_WINDOW_RESIZED
            | f::FORMA_EVENT_WINDOW_CLOSE_REQUESTED
            | f::FORMA_EVENT_WINDOW_MINIMIZED
            | f::FORMA_EVENT_WINDOW_MAXIMIZED
            | f::FORMA_EVENT_WINDOW_RESTORED
            | f::FORMA_EVENT_DROP_FILE
            | f::FORMA_EVENT_DROP_TEXT
    )
}

impl FormaEventTargetKind {
    pub fn from_sys(v: f::FormaEventTargetKind) -> Option<Self> {
        match v {
            f::FORMA_EVENT_TARGET_NONE => Some(Self::None),
            f::FORMA_EVENT_TARGET_BLOCKED => Some(Self::Blocked),
            f::FORMA_EVENT_TARGET_WIDGET => Some(Self::Widget),
            _ => None,
        }
    }
}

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

#[derive(Clone, Copy, PartialEq, Debug)]
pub struct KeyInfo {
    pub keycode: u32,
    pub scancode: i32,
    pub mods: u32,
    /// C-поле `down`: направление (KEY_DOWN/KEY_UP приходят как отдельные
    /// типы события, поле дублирует направление — читается, а не выводится).
    pub down: bool,
    pub repeat: bool,
}

/// Зеркало union-члена `wheel` (forma_event.h:188): `y` — вертикаль,
/// `x` — горизонталь (тачпад), `flipped` — инверсия прокрутки.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Wheel {
    pub x: f32,
    pub y: f32,
    pub flipped: bool,
}

/// Зеркало union-члена `drag` (forma_event.h:200-211): полный payload
/// drag-события, включая смещение от предыдущего события кадра.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct DragInfo {
    pub button: i32,
    pub x: f32,
    pub y: f32,
    pub start_x: f32,
    pub start_y: f32,
    pub dx: f32,
    pub dy: f32,
    pub last_dx: f32,
    pub last_dy: f32,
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

    /// Виджет-мишень (проверенный дескриптор; `None`, если мишень — окно,
    /// событие заблокировано или мишени не было).
    pub fn target(&self) -> Option<Widget> {
        if self.ev.target_kind != f::FORMA_EVENT_TARGET_WIDGET || self.ev.target.is_null() {
            return None;
        }
        Some(unsafe { node::adopt_widget(self.ev.target) })
    }

    /// `FormaEvent.target_kind`: различает «мишени не было» (`None`) и
    /// «событие блокировано» (`Blocked`). Неизвестное ядерное значение (не
    /// предусмотрен контракт) читается как `None` без паники.
    pub fn target_kind(&self) -> FormaEventTargetKind {
        FormaEventTargetKind::from_sys(self.ev.target_kind).unwrap_or(FormaEventTargetKind::None)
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

    /// C-поле `clicks` (forma_event.h:186): счётчик платформы, `2` —
    /// double-click. Для некнопочных событий `None`.
    pub fn clicks(&self) -> Option<u32> {
        match self.kind()? {
            FormaEventType::MouseDown | FormaEventType::MouseUp | FormaEventType::MouseDoubleClick => {
                Some(unsafe { self.ev.as_.mouse_button.clicks })
            }
            _ => None,
        }
    }

    /// Полный payload колеса: `x`/`y` и инверсия прокрутки.
    pub fn wheel(&self) -> Option<Wheel> {
        (self.kind()? == FormaEventType::MouseWheel).then(|| unsafe {
            let w = self.ev.as_.wheel;
            Wheel { x: w.x, y: w.y, flipped: w.flipped }
        })
    }

    pub fn key(&self) -> Option<KeyInfo> {
        (matches!(self.kind()?, FormaEventType::KeyDown | FormaEventType::KeyUp))
            .then(|| unsafe {
                let k = self.ev.as_.key;
                KeyInfo { keycode: k.keycode, scancode: k.scancode, mods: k.mods, down: k.down, repeat: k.repeat }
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

    /// Полный drag-payload, включая `last_dx`/`last_dy` — смещение от
    /// предыдущего drag-события (ядро ставит 0 в DRAG_START, forma_event.c:649,
    /// и не посылает DRAG_MOVE с нулевым смещением).
    pub fn drag(&self) -> Option<DragInfo> {
        match self.kind()? {
            FormaEventType::DragStart | FormaEventType::DragMove | FormaEventType::DragEnd => {}
            _ => return None,
        }
        let d = unsafe { self.ev.as_.drag };
        Some(DragInfo {
            button: d.button,
            x: d.x,
            y: d.y,
            start_x: d.start_x,
            start_y: d.start_y,
            dx: d.dx,
            dy: d.dy,
            last_dx: d.last_dx,
            last_dy: d.last_dy,
        })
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
        // Window-level типы вне клавиатурной тройки forma_widget_on отвергает
        // (forma_widget_events.c:120-127: подписываются только forma_window_on).
        // Universal-путь после сборки получил бы 0 и молча потерял обработчик,
        // поэтому узел с таким событием отклоняется слоем до вызова ядра.
        if keys.iter().any(|&k| widget_rejected_event(k)) {
            st.note_layer_error(crate::error::FormaError::Event);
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

// --- unit-приёмка доступов payload (A7.1/A7.2) -------------------------------
//
// Реальный ввод ядро не принимает от SDK (публичной точки инъекции нет, см.
// tests/reentrancy.rs), поэтому доступы проверяются на собранном здесь же
// `FormaEvent`: тот же путь `Event::from_raw`, что использует трамплин.

#[cfg(test)]
mod tests {
    use super::*;
    use forma_sys::{FORMA_EVENT_TARGET_BLOCKED, FORMA_EVENT_TARGET_WIDGET};

    fn event(kind: FormaEventType) -> f::FormaEvent {
        let mut e = f::FormaEvent::default();
        e.type_ = kind.to_sys();
        e
    }

    fn probe(e: &mut f::FormaEvent) -> Event<'_> {
        Event::from_raw(std::ptr::from_mut(e))
    }

    #[test]
    fn mouse_button_payload_reads_clicks_and_button() {
        let mut e = event(FormaEventType::MouseDoubleClick);
        e.as_.mouse_button = f::FormaEvent_as_mouse_button { button: 1, x: 4.0, y: 5.0, clicks: 2 };
        let ev = probe(&mut e);
        assert_eq!(ev.clicks(), Some(2), "счётчик кликов платформы");
        assert_eq!(ev.button(), Some(1));
        assert_eq!(ev.pointer().map(|p| (p.x, p.y)), Some((4.0, 5.0)));

        let mut e = event(FormaEventType::MouseWheel);
        e.as_.wheel = f::FormaEvent_as_wheel { x: -3.0, y: 12.0, flipped: true };
        let ev = probe(&mut e);
        assert_eq!(ev.clicks(), None, "некнопочное событие не имеет clicks");
        assert_eq!(ev.wheel(), Some(Wheel { x: -3.0, y: 12.0, flipped: true }));
    }

    #[test]
    fn key_payload_carries_down_flag() {
        let mut e = event(FormaEventType::KeyDown);
        e.as_.key = f::FormaEvent_as_key { keycode: 65, scancode: 30, mods: 1, down: true, repeat: false };
        let ev = probe(&mut e);
        let k = ev.key().expect("KeyDown несёт payload клавиши");
        assert!(k.down && !k.repeat && k.keycode == 65 && k.scancode == 30 && k.mods == 1);

        let mut e = event(FormaEventType::KeyUp);
        e.as_.key = f::FormaEvent_as_key { keycode: 65, scancode: 30, mods: 0, down: false, repeat: false };
        assert!(!probe(&mut e).key().expect("KeyUp").down);
    }

    #[test]
    fn drag_payload_carries_last_delta() {
        let mut e = event(FormaEventType::DragMove);
        e.as_.drag = f::FormaEvent_as_drag {
            button: 0, x: 10.0, y: 20.0, start_x: 5.0, start_y: 7.0,
            dx: 5.0, dy: 13.0, last_dx: 2.5, last_dy: 4.5,
        };
        let d = probe(&mut e).drag().expect("DragMove несёт полный payload");
        assert!((d.last_dx - 2.5).abs() < 1e-6 && (d.last_dy - 4.5).abs() < 1e-6);
        assert!((d.dx - 5.0).abs() < 1e-6 && (d.start_x - 5.0).abs() < 1e-6);

        let mut e = event(FormaEventType::DragStart);
        // DRAG_START приходит с last_dx/last_dy = 0 (forma_event.c:649) — слой
        // зеркалит поле без перекодировки.
        let d = probe(&mut e).drag().expect("DragStart");
        assert_eq!((d.last_dx, d.last_dy), (0.0, 0.0));
    }

    #[test]
    fn target_kind_distinguishes_none_blocked_widget() {
        let mut e = event(FormaEventType::MouseDown);
        assert_eq!(probe(&mut e).target_kind(), FormaEventTargetKind::None);
        e.target_kind = FORMA_EVENT_TARGET_BLOCKED;
        assert_eq!(probe(&mut e).target_kind(), FormaEventTargetKind::Blocked);
        assert!(probe(&mut e).target().is_none(), "заблокированное событие без виджета");
        e.target_kind = FORMA_EVENT_TARGET_WIDGET;
        assert_eq!(probe(&mut e).target_kind(), FormaEventTargetKind::Widget);
        assert!(probe(&mut e).target().is_none(), "NULL-мишень не даёт дескриптора");
        // Неизвестное значение (ядро новее SDK) — документированный None, не паника.
        e.target_kind = 77;
        assert_eq!(probe(&mut e).target_kind(), FormaEventTargetKind::None);
    }
}
