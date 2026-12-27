//! Компоненты: эквивалент `FormaUIComponent{build, userdata}`.
//!
//! В C компонент — это функция с userdata, которую walker вызывает в точке
//! узла; содержимое она строит сама через `forma_ui_add` (forma_ui.h:139-164).
//! Rust-слой сохраняет эту форму: компонент = замыкание, получающее `Host`
//! (точку добавления) и вызываемое синхронно внутри той же materialize-сессии.
//! Отдельного trait-объекта, обязательного `Default` или реестра состояний при
//! этом нет: состояние компонент держит в захватах, как C-компонент в `userdata`.
//!
//! Дети, объявленные вокруг компонента (`ui! { FuiComponent[..] { ... } }`),
//! добавляются тем же `forma_ui_add` перед вызовом замыкания — у
//! `FormaUIComponentNode` собственного слота children нет (forma_ui.h:781-787),
//! поэтому понижение идёт через последовательные вызовы ядра, а не через поле.

use crate::handle::Widget;
use crate::node::{self, Base, Node, Store};
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::c_void;
use std::ptr::NonNull;

type Inner = Box<dyn FnMut(&mut Host)>;
type Boxed = Box<Inner>;

/// Payload компоненты: адрес внутренней коробки + (опционально) адрес
/// объявленных детей. Оба указателя ведут в билдер, владеющий которым является
/// `Tree`; живость совпадает с materialize-сессией, в которой их читает ядро.
struct Ud {
    f: NonNull<Inner>,
    kids: Option<NonNull<Vec<Box<dyn Node>>>>,
}

/// Точка сборки внутри компонента: `parent` уже создан ядром, узлы добавляются
/// в него тем же `Store`, что и остальное дерево (значит `.out`, имена и
/// подписки работают для содержимого компонента как для обычного узла).
pub struct Host {
    parent: *mut f::FormaWidget,
    win: *mut f::FormaWindow,
    err: Option<f::FormaUIResult>,
}

impl Host {
    /// Родительский виджет как проверенный дескриптор.
    pub fn parent(&self) -> Widget {
        unsafe { node::adopt_widget(self.parent) }
    }

    /// Текущее окно сборки. Внутренний мост: компоненту он не нужен — дети
    /// добавляются через `add`, а императивные операции доступны от
    /// `parent()` (проверенный дескриптор). Наружу — `forma::raw::host_window`
    /// под `--features internals`.
    #[cfg_attr(not(feature = "internals"), allow(dead_code))]
    pub(crate) fn window(&self) -> *mut f::FormaWindow {
        self.win
    }

    /// Добавить узел (`forma_ui_add`). Ошибка ядра запоминается и превращается
    /// в отказ компонента: ядро тогда уничтожит добавленное этим вызовом
    /// (forma_ui.h:142-150).
    pub fn add<N: Node + 'static>(&mut self, n: N) -> &mut Self {
        if self.err.is_some() {
            return self;
        }
        let kind = n.kind();
        let Some(st) = node::cur_store() else {
            self.err = Some(f::FormaUIResult {
                error: f::FORMA_UI_ERR_NULL,
                kind,
                depth: 0,
                child_index: 0,
                root: std::ptr::null_mut(),
            });
            return self;
        };
        let d = n.materialize(st);
        let r = unsafe { f::forma_ui_add(self.parent, &d) };
        if r.error != f::FORMA_UI_OK {
            self.err = Some(r);
        }
        self
    }

    /// Добавить узел по ссылке (набор `Vec<Box<dyn Node>>` из объявленных детей).
    /// `materialize` берёт `&self`, поэтому дерево билдера не изменяется и
    /// повторная сборка даёт то же содержимое.
    fn add_ref(&mut self, k: &dyn Node) {
        if self.err.is_some() {
            return;
        }
        let Some(st) = node::cur_store() else {
            self.err = Some(f::FormaUIResult {
                error: f::FORMA_UI_ERR_NULL,
                kind: k.kind(),
                depth: 0,
                child_index: 0,
                root: std::ptr::null_mut(),
            });
            return;
        };
        let d = k.materialize(st);
        let r = unsafe { f::forma_ui_add(self.parent, &d) };
        if r.error != f::FORMA_UI_OK {
            self.err = Some(r);
        }
    }

    /// Был ли отказ.
    pub fn failed(&self) -> bool {
        self.err.is_some()
    }
}

/// Узел `FuiComponent`: замыкание вместо пары (функция, userdata).
///
/// Замыкание живёт в этом билдере (владелец — `Tree`), поэтому payload
/// переживает `forma_ui_build` и освобождается вместе с деревом.
pub struct FuiComponent {
    pub(crate) base: Base,
    f: RefCell<Boxed>,
}

impl FuiComponent {
    pub fn new<F>(f: F) -> Self
    where
        F: FnMut(&mut Host) + 'static,
    {
        Self { base: Base::default(), f: RefCell::new(Box::new(Box::new(f))) }
    }

    /// Компонент из уже упакованного замыкания (для `ui!`).
    pub fn from_boxed(f: Boxed) -> Self {
        Self { base: Base::default(), f: RefCell::new(f) }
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
        let fp: NonNull<Inner> = unsafe {
            NonNull::new_unchecked(std::ptr::from_mut::<Inner>(&mut *self.f.borrow_mut()))
        };
        let kids: Option<NonNull<Vec<Box<dyn Node>>>> = if self.base.kids.is_empty() {
            None
        } else {
            let p: *const Vec<Box<dyn Node>> = std::ptr::from_ref::<Vec<Box<dyn Node>>>(&self.base.kids);
            NonNull::new(p.cast_mut())
        };
        let ud: *const Ud = st.put(Ud { f: fp, kids });
        // `FormaUIComponentNode.component` — указатель на структуру, а не она
        // сама (forma_ui.h), поэтому компонент тоже кладётся в корзину.
        let cp: *const f::FormaUIComponent = st.put(f::FormaUIComponent {
            build: Some(tr_build),
            userdata: ud.cast_mut().cast(),
        });
        let cn: *const f::FormaUIComponentNode = st.put(f::FormaUIComponentNode { component: cp });
        f::FormaUINode {
            kind: f::FORMA_UI_COMPONENT,
            anon: f::FormaUINode_anon { component: cn },
        }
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

/// Трамплин компоненты: сначала declared-дети, затем замыкание; паника
/// удерживается, отказ переводится в `FormaUIResult`, который ядро пробросит
/// как `FORMA_UI_ERR_COMPONENT`.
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
        let u = &*(ud as *const Ud);
        let mut host = Host {
            parent,
            win: node::current_window(),
            err: None,
        };
        if let Some(k) = u.kids {
            for kid in &*k.as_ptr() {
                host.add_ref(&**kid);
            }
        }
        if !host.failed() {
            (*u.f.as_ptr())(&mut host);
        }
        host.err
    }));
    match r {
        Ok(None) => res,
        Ok(Some(e)) => e,
        Err(p) => {
            node::note_panic(p);
            res.error = f::FORMA_UI_ERR_COMPONENT;
            res
        }
    }
}
