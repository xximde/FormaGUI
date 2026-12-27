//! Ручные дополнения императивного слоя: то, что нельзя вывести механически
//! (подписки, ресурсы, declarative-добавка в живой виджет, перечисление порядка).

use crate::error::{BuildFailure, FormaError};
use crate::events::{BoxedHandler, Event, FormaEventType};
use crate::font::FormaFont;
use crate::handle::Widget;
use crate::node::{self, Node, Store};
use forma_sys as f;

/// `FormaWidgetReorder` — C-перечисление порядка перестановки.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FormaWidgetReorder {
    ToFront,
    ToBack,
    Forward,
    Backward,
}

impl FormaWidgetReorder {
    pub(crate) fn to_sys(self) -> f::FormaWidgetReorder {
        match self {
            Self::ToFront => f::FORMA_WIDGET_REORDER_TO_FRONT,
            Self::ToBack => f::FORMA_WIDGET_REORDER_TO_BACK,
            Self::Forward => f::FORMA_WIDGET_REORDER_FORWARD,
            Self::Backward => f::FORMA_WIDGET_REORDER_BACKWARD,
        }
    }

    pub fn from_sys(v: f::FormaWidgetReorder) -> Option<Self> {
        match v {
            f::FORMA_WIDGET_REORDER_TO_FRONT => Some(Self::ToFront),
            f::FORMA_WIDGET_REORDER_TO_BACK => Some(Self::ToBack),
            f::FORMA_WIDGET_REORDER_FORWARD => Some(Self::Forward),
            f::FORMA_WIDGET_REORDER_BACKWARD => Some(Self::Backward),
            _ => None,
        }
    }
}

impl Widget {
    /// `forma_widget_on`: подписка виджета на тип события (второй механизм C,
    /// покрывает все 21 тип). Payload крепится к виджету: живёт ровно столько,
    /// сколько сама подписка, — `off` освобождает её сразу, смерть виджета снимает
    /// остаток. Возвращает id подписки (`0` — отказ: дескриптор мёртв или
    /// ядро отказало).
    pub fn on<F>(&self, ty: FormaEventType, cb: F) -> u64
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        // Двойная коробка: в C уходит адрес внутренней, он стабилен, пока
        // жива внешняя (её владелец — запись реестра).
        let mut b: Box<BoxedHandler> = Box::new(Box::new(cb));
        let p: *mut std::ffi::c_void = std::ptr::from_mut::<BoxedHandler>(&mut *b).cast();
        let Some(w) = self.resolve() else {
            return 0;
        };
        let id = unsafe { f::forma_widget_on(w, ty.to_sys(), Some(crate::handler::tr_event), p) };
        if id != 0 {
            crate::handle::pin_sub(self.id, id, b);
        }
        id
    }

    /// `forma_widget_off` (сгенерирован в `gen_widgets.rs`): вместе с отказом ядра
    /// слой снимает payload подписки, поэтому отписанное виджет-поведение не
    /// удерживается до смерти виджета.

    /// `forma_widget_set_font`: шрифт виджета. Клон `Arc`-владельца крепится к
    /// дескриптору, поэтому ресурс переживает виджет, но не наоборот.
    pub fn set_font(&self, font: &FormaFont) -> bool {
        let Some(w) = self.resolve() else {
            return false;
        };
        let ok = unsafe { f::forma_widget_set_font(w, font.as_raw()) };
        if ok {
            crate::handle::pin_res(self.id, font.clone());
        }
        ok
    }

    /// `forma_recycler_item_get_height`: высота элемента-шаблона.
    pub fn item_height(&self) -> Option<f32> {
        let mut v: f32 = 0.0;
        let ok = match self.resolve() {
            Some(w) => unsafe { f::forma_recycler_item_get_height(w as *const _, &mut v) },
            None => false,
        };
        ok.then_some(v)
    }

    /// `forma_ui_add`: добавить декларативный узел в живой виджет (эквивалент
    /// C-вызова с тем же описанием). Сессия materialize — локальная: transient,
    /// как и весь нижний слой; возвращённый корень подается проверенным
    /// дескриптором.
    pub fn add_ui<N: Node + 'static>(&self, n: N) -> Result<Option<Widget>, BuildFailure> {
        let Some(w) = self.resolve() else {
            return Err(BuildFailure {
                error: FormaError::Stale,
                kind: n.kind(),
                depth: 0,
                child_index: 0,
                root_lost: false,
                panic: None,
            });
        };
        let win = self.window().unwrap_or(std::ptr::null_mut());
        let _g = node::enter(win);
        let mut st = Store::default();
        let _sg = node::enter_store(&mut st);
        let d = n.materialize(&mut st);
        let r = unsafe { f::forma_ui_add(w, &d) };
        if r.error != f::FORMA_UI_OK {
            return Err(BuildFailure::from_sys_capturing_panic(r));
        }
        let root = self.child(r.root);
        if let Some(msg) = node::first_panic() {
            return Err(BuildFailure::panicked(msg));
        }
        Ok(root)
    }
}
