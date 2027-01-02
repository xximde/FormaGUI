//! Ручные дополнения императивного слоя: то, что нельзя вывести механически
//! (подписки, ресурсы, declarative-добавка в живой виджет, перечисление порядка).

use crate::error::{BuildFailure, FormaError, FormaResult};
use crate::events::{BoxedHandler, Event, FormaEventType};
use crate::font::FormaFont;
use crate::handle::{self, Widget};
use crate::node::{self, Tree};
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
    /// остаток. Отказ (мёртвый дескриптор, window-level тип на виджете, окно
    /// уничтожается, OOM — forma_event.h:250-252) → `Err`; полузарегистрированной
    /// подписки ядро не оставляет.
    pub fn on<F>(&self, ty: FormaEventType, cb: F) -> FormaResult<u64>
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        // Двойная коробка: в C уходит адрес внутренней, он стабилен, пока
        // жива внешняя (её владелец — запись реестра).
        let mut b: Box<BoxedHandler> = Box::new(Box::new(cb));
        let p: *mut std::ffi::c_void = std::ptr::from_mut::<BoxedHandler>(&mut *b).cast();
        let w = self.resolve().ok_or(FormaError::Stale)?;
        let id = unsafe { f::forma_widget_on(w, ty.to_sys(), Some(crate::handler::tr_event), p) };
        if id == 0 {
            return Err(FormaError::Event);
        }
        handle::pin_sub(self.id, id, b);
        Ok(id)
    }

    /// `forma_widget_off` (сгенерирован в `gen_widgets.rs`): вместе с отказом ядра
    /// слой снимает payload подписки, поэтому отписанное виджет-поведение не
    /// удерживается до смерти виджета.

    /// `forma_widget_set_font`: шрифт виджета. Клон `Arc`-владельца крепится к
    /// дескриптору, поэтому ресурс переживает виджет, но не наоборот. `None` —
    /// NULL ядра: возврат к default font окна (forma_widget.h:273), слойная
    /// копия шрифта снимается.
    pub fn set_font<'a>(&self, font: impl Into<Option<&'a FormaFont>>) -> FormaResult<()> {
        let font = font.into();
        let w = self.resolve().ok_or(FormaError::Stale)?;
        let p = font.map(FormaFont::as_raw).unwrap_or(std::ptr::null_mut());
        let ok = unsafe { f::forma_widget_set_font(w, p) };
        if ok {
            match font {
                Some(f) => handle::pin_res(self.id, f.clone()),
                None => handle::unpin_res_typed::<FormaFont>(self.id),
            }
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }

    /// Текущий шрифт виджета (`forma_widget_get_font`): дескриптор живого
    /// ресурса из реестра; `None` = свой шрифта нет (default окна), мёртвый
    /// виджет или ресурс без живого владельца.
    pub fn get_font(&self) -> Option<FormaFont> {
        let w = self.resolve()?;
        let p = unsafe { f::forma_widget_get_font(w as *const _) };
        FormaFont::from_raw(p)
    }

    /// `forma_recycler_item_get_height`: высота элемента-шаблона.
    pub fn get_item_height(&self) -> Option<f32> {
        let mut v: f32 = 0.0;
        let ok = match self.resolve() {
            Some(w) => unsafe { f::forma_recycler_item_get_height(w as *const _, &mut v) },
            None => false,
        };
        ok.then_some(v)
    }

    /// `forma_ui_add`: материализовать `ui!`-дерево под живой виджет; возвращает
    /// корень добавленного поддерева.
    ///
    /// Ядро после успешного вызова хранит указатели материала добавленного
    /// поддерева (таблицы событий `FormaUIEvents`, `userdata` обработчиков,
    /// строки имён) до смерти поддерева, поэтому `Tree` — владелец всего
    /// материала — закрепляется payload'ом за корнем: умирает вместе с
    /// поддеревом (`prune`/`forget_widget`), а не в конце выражения. Прежний
    /// вариант с локальным `Store` и деревом на стеке оставлял бы ядро с
    /// висячими указателями. Универсальные подписки узлов (`forma_widget_on`)
    /// привязываются здесь же, как в `ui_build`/`ui_popup`.
    pub fn ui_add(&self, tree: Tree) -> Result<Widget, BuildFailure> {
        let Some(w) = self.resolve() else {
            return Err(BuildFailure::layer(FormaError::Stale));
        };
        let win = self.window().unwrap_or(std::ptr::null_mut());
        let _g = node::enter(win);
        let (mut st, root) = tree.materialize();
        st.win = win;
        if let Some(e) = st.take_layer_error() {
            return Err(BuildFailure::layer(e));
        }
        // Вложенная сессия (ui_add из component-колбэка): ядро регистрирует
        // out-ячейки st в журнале внешней сессии (forma_ui.c:1089) и пишет
        // в них до её конца, поэтому накопитель паркуется до дренажа внешней
        // операции (node.rs PARKED_STORES).
        let nested = node::store_active();
        let _sg = node::enter_store(&mut st);
        let r = unsafe { f::forma_ui_add(w, &root) };
        if r.error != f::FORMA_UI_OK {
            st.clear_outs();
            // Ядро само уничтожает добавленное этим вызовом при отказе
            // (forma_ui.h:142-150); payload'ы частично созданных виджетов
            // собирает сборщик по ядерной живости.
            handle::prune();
            drop(_sg);
            if nested {
                node::park_store(st);
            } else {
                // Внешняя сессия: ядро зануило kernel-ячейки по журналу
                // (forma_ui.c:1409-1410) — сверка пользовательских ячеек
                // припаркованных сессий с ядерной истиной и снятие парковки.
                node::settle_parked_outs();
                node::drain_parked_stores();
            }
            return Err(BuildFailure::from_sys_capturing_panic(r));
        }
        // Универсальные подписки + заполнение out-целей; перечисление
        // дескрипторов дереву не нужно — корень закрепляет всё поддерево.
        crate::popup::bind_widgets(win, &st);
        if !nested {
            // Сверка после bind внешней сессии: порядок записи в одну ячейку
            // совпадает с порядком ядра; зануленные на границе отказной
            // компоненты (forma_ui.c:1141) ячейки припаркованных сессий
            // видны только здесь.
            node::settle_parked_outs();
            node::drain_parked_stores();
        }
        let Some(root_d) = self.child(r.root) else {
            drop(_sg);
            if nested {
                node::park_store(st);
            }
            return Err(BuildFailure::layer(FormaError::Null));
        };
        handle::pin_res(root_d.id, tree);
        if let Some(msg) = node::first_panic() {
            st.clear_outs();
            drop(_sg);
            if nested {
                node::park_store(st);
            }
            return Err(BuildFailure::panicked(msg));
        }
        drop(_sg);
        if nested {
            node::park_store(st);
        }
        Ok(root_d)
    }
}
