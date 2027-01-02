//! Компоненты: ядерный `FormaUIComponent{build, userdata}` (forma_ui.h:159-164).
//!
//! C-контракт колбэка `FormaUIComponentFn(FormaWidget *parent, void *userdata)`
//! отображён в Rust напрямую: колбэк получает проверенный дескриптор родителя и
//! типизированный userdata, содержимое строит публичным `parent.ui_add(ui!{…})`
//! — тем же API, что и снаружи сборки (отдельного обязательного `Host` нет —
//! Р-11). Отказ колбэка — `Err(BuildFailure)`: ядро на границе узла переводит
//! его в `ERR_COMPONENT` узла и откатывает построенное колбэком по watermark
//! ObjectId (forma_ui.c:1114-1190); паника удерживается трамплином.

use crate::error::BuildFailure;
use crate::handle::Widget;
use crate::node::{self, Base, Node, Store};
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::c_void;
use std::rc::Rc;

/// Стираемое состояние компоненты: типизированный userdata + колбэк над ним.
struct Slot<T> {
    ud: T,
    build: Box<dyn FnMut(&mut Widget, &mut T) -> Result<(), BuildFailure>>,
}

trait Call: 'static {
    fn call(&mut self, parent: &mut Widget) -> Result<(), BuildFailure>;
}

impl<T: 'static> Call for Slot<T> {
    fn call(&mut self, parent: &mut Widget) -> Result<(), BuildFailure> {
        let Slot { ud, build } = self;
        build(parent, ud)
    }
}

/// Компонент: пара (колбэк, типизированный userdata) — зеркало
/// `FormaUIComponent{build, userdata}`. Поддержаны именованные функции
/// (`fn build(parent: &mut Widget, ud: &mut T) -> Result<(), BuildFailure>`) и
/// замыкания; userdata живёт в компоненте, а не в захвате — как `void *userdata`
/// в C. `Clone` разделяет состояние (в C один static const объект может стоять
/// в нескольких узлах). Повторный вход в живой колбэк того же экземпляра
/// (компонента внутри собственного содержимого) паникует `RefCell` и
/// классифицируется ядром как отказ компоненты — реентерабельность C-парой
/// (build, userdata) не выражается.
#[derive(Clone)]
pub struct FormaUIComponent {
    inner: Rc<RefCell<dyn Call>>,
}

impl FormaUIComponent {
    /// Содержимое строится внутри колбэка публичным `parent.ui_add(ui! { … })`;
    /// `Ok(())` — успех, `Err(BuildFailure)` — отказ: ядро уничтожит построенное
    /// колбэком и откажет узлу компоненты.
    pub fn new<T, F>(userdata: T, build: F) -> Self
    where
        T: 'static,
        F: FnMut(&mut Widget, &mut T) -> Result<(), BuildFailure> + 'static,
    {
        Self { inner: Rc::new(RefCell::new(Slot { ud: userdata, build: Box::new(build) })) }
    }
}

/// Узел `FuiComponent`. Единственное свойство — `component: <FormaUIComponent>`
/// (forma_ui.h:781-787: узловые свойства и `.out` для узла-компоненты не
/// применяются, children-слота нет — содержимое строит колбэк). Без свойства
/// ядро отвечает `ERR_CONFIG_MISSING` ровно на этом узле (forma_ui.c:478:
/// проверяется и внешний descriptor, и сам component).
pub struct FuiComponent {
    pub(crate) base: Base,
    comp: Option<FormaUIComponent>,
}

impl FuiComponent {
    pub fn new() -> Self {
        Self { base: Base::default(), comp: None }
    }

    /// Свойство `component: …` в `ui!` / императивно.
    pub fn component(mut self, c: FormaUIComponent) -> Self {
        self.comp = Some(c);
        self
    }
}

impl Node for FuiComponent {
    fn base(&mut self) -> &mut Base {
        &mut self.base
    }

    fn kind(&self) -> f::FormaUIKind {
        f::FORMA_UI_COMPONENT
    }

    fn materialize(&self, st: &mut Store) -> f::FormaUINode {
        assert!(self.base.kids.is_empty(), "FuiComponent не принимает детей");
        let Some(comp) = &self.comp else {
            // Без компонента — descriptor есть, `component = NULL`: ядро даёт
            // канонический `ERR_CONFIG_MISSING` на этом узле.
            let cn: *const f::FormaUIComponentNode =
                st.put(f::FormaUIComponentNode { component: std::ptr::null() });
            return f::FormaUINode { kind: f::FORMA_UI_COMPONENT, anon: f::FormaUINode_anon { component: cn } };
        };
        // `Rc` кладётся копией в корзину: цель (`RefCell` в heap-блоке `Rc`)
        // живёт, пока жив хоть один клон — узел дерева или эта копия; трамплин
        // читает её в пределах ядерного вызова, корзина освобождается вместе с
        // materialize-сессией.
        let ud: *const Rc<RefCell<dyn Call>> = st.put(Rc::clone(&comp.inner));
        let cp: *const f::FormaUIComponent = st.put(f::FormaUIComponent {
            build: Some(tr_build),
            userdata: ud.cast_mut().cast(),
        });
        let cn: *const f::FormaUIComponentNode = st.put(f::FormaUIComponentNode { component: cp });
        f::FormaUINode { kind: f::FORMA_UI_COMPONENT, anon: f::FormaUINode_anon { component: cn } }
    }
}

/// Пустой узел: используется `Tree::empty()` при освобождении содержимого
/// (пересоздании владельца дерева). Материализуется в пустой `FuiBox`.
pub(crate) struct Placeholder(pub(crate) Base);

impl Placeholder {
    pub(crate) fn new() -> Self {
        Self(Base::default())
    }
}

impl Node for Placeholder {
    fn base(&mut self) -> &mut Base {
        &mut self.0
    }

    fn kind(&self) -> f::FormaUIKind {
        f::FORMA_UI_BOX
    }

    fn materialize(&self, st: &mut Store) -> f::FormaUINode {
        let d: *const f::FormaUIBoxNode = st.put(f::FormaUIBoxNode::default());
        f::FormaUINode { kind: f::FORMA_UI_BOX, anon: f::FormaUINode_anon { box_: d } }
    }
}

/// Трамплин компоненты: reconstruct состояния из `userdata`, вызов колбэка с
/// `(&mut parent, &mut userdata)`. Отказ колбэка возвращается классификацией
/// `Err(BuildFailure)` (ядро на границе узла переводит его в `ERR_COMPONENT`),
/// паника удерживается и запоминается — наружу через C не выпускается.
unsafe extern "C" fn tr_build(parent: *mut f::FormaWidget, ud: *mut c_void) -> f::FormaUIResult {
    let mut res = f::FormaUIResult {
        error: f::FORMA_UI_OK,
        kind: f::FORMA_UI_COMPONENT,
        depth: 0,
        child_index: 0,
        root: std::ptr::null_mut(),
    };
    if parent.is_null() || ud.is_null() {
        res.error = f::FORMA_UI_ERR_NULL;
        return res;
    }
    let r = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        let comp = &*(ud as *const Rc<RefCell<dyn Call>>);
        let mut slot = comp.borrow_mut();
        let mut w = node::adopt_widget(parent);
        slot.call(&mut w)
    }));
    match r {
        Ok(Ok(())) => res,
        Ok(Err(bf)) => bf.to_sys(),
        Err(p) => {
            node::note_panic(p);
            res.error = f::FORMA_UI_ERR_COMPONENT;
            res
        }
    }
}
