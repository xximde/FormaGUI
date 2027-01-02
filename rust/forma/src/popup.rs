//! Попапы и плавающие окна: `forma_ui_popup` / `forma_ui_floatwin`.
//!
//! Контракт ядра (forma_ui.h:865-878): декларативное содержимое создаёт панель,
//! материализует единственный корень под её контент и НЕ открывает панель;
//! при отказе панель уничтожается вместе с частичным содержимым, а диагностика
//! пишется в `out_error`. В Rust отказ превращается в `BuildFailure`, а
//! замыкания payload'ов освобождаются вместе с переданным `Tree`.
//!
//! Обёртки владеющие: `FormaPopup` уничтожает панель в `Drop`, спутник —
//! это `FormaWindow`. Смерть окна-носителя убивает панели и спутников ядром
//! каскадом (`forma_window.c:279`, forma_floatwin.h:23-25); слой снимает их
//! записи тем же разом (`handle::unreg_window`), поэтому обёртка, переживая
//! окно, узнаёт о смерти по отсутствию записи и не трогает указатель.

use crate::error::{BuildFailure, FormaError, FormaResult};
use crate::handle::{self, Widget};
use crate::node::{self, Tree};
use crate::value::{FormaBool, FormaColor, FormaPos, FormaRounding};
use crate::window::FormaWindow;
use forma_sys as f;

/// Конфигурация попапа — 1:1 поля `FormaPopupConfig` ядра (forma_popup.h).
/// Не заданное поле = zero-init ядра; опциональные доменные поля несут unset
/// внутри своих типов — `FormaBool::set`, `FormaColor::set`,
/// `FormaRounding::set` (Р-13) — поэтому `Default` конфигурации соответствует
/// zero-init C-структуры.
#[derive(Default)]
pub struct FormaPopupConfig {
    pub modal: FormaBool,
    pub close_on_outside_click: FormaBool,
    pub close_on_escape: FormaBool,
    pub background: FormaColor,
    pub rounding: FormaRounding,
}

impl FormaPopupConfig {
    pub(crate) fn to_sys(&self) -> f::FormaPopupConfig {
        let mut c = f::FormaPopupConfig::default();
        c.modal = self.modal.to_sys();
        c.close_on_outside_click = self.close_on_outside_click.to_sys();
        c.close_on_escape = self.close_on_escape.to_sys();
        c.background = self.background.to_sys();
        c.rounding = self.rounding.to_sys();
        c
    }
}

/// Владеющая обёртка декларативной панели (`forma_ui_popup`) либо пустой
/// панели `forma_popup_create`.
pub struct FormaPopup {
    /// Ядерный `FormaObjectId` панели (Р-4): единая идентичность с ядром,
    /// прочитана у объекта при создании. Живость обёртки решает ядро —
    /// `forma_popup_resolve` по этому id в реестре окна-носителя, поэтому
    /// уничтоженная панель не «воскресает» через переиспользование адреса
    /// новой панелью; указатель для ABI берётся из того же разрешения.
    id: u64,
    tree: Tree,
    handles: Vec<Widget>,
    /// Дескриптор контент-хоста (`forma_popup_get_content`). Ядро строит его
    /// безымянным, а живость дескриптора проверяется поиском окна по имени,
    /// поэтому хосту выдаётся имя из резерва — тем же механизмом, что виджету из
    /// `forma_<вид>_create` (`imperative::created`). Без него `add` к панели был
    /// бы невозможен, а `get_content()` возвращал бы нерезолвящийся дескриптор.
    content: Option<Widget>,
}

/// Дескриптор контент-хоста существующей панели: хост — виджет дерева
/// окна-носителя (`forma_popup.c:209`), его id читается у самого объекта.
fn content_of(win: *mut f::FormaWindow, p: *mut f::FormaPopup) -> Option<Widget> {
    let host = unsafe { f::forma_popup_get_content(p as *const _) };
    crate::imperative::created(win, host)
}

impl FormaPopup {
    /// Указатель панели, пока она жива. Живость решает ядро: id панели
    /// разрешается в реестре окна-носителя (`forma_popup_resolve`). Записи
    /// таблицы снимают `forget_popup` (собственное уничтожение) и
    /// `unreg_window` (смерть окна-носителя уничтожила панели вместе с ним).
    fn raw(&self) -> Option<*mut f::FormaPopup> {
        handle::popup_ptr(self.id)
    }

    /// Мост для `forma::raw::popup` под `--features internals`.
    pub(crate) fn raw_ptr(&self) -> Option<*mut f::FormaPopup> {
        self.raw()
    }

    /// Ядерный `FormaObjectId` панели (`forma_popup_get_id`): назначается при
    /// создании, не переиспользуется; открытие, закрытие и перемещение панели
    /// его не меняют. Значение читается у объекта при создании и хранится в
    /// обёртке, поэтому доступно и после уничтожения панели — но разрешается
    /// (`WindowRef::popup_alive`, ядерные резолверы) оно перестаёт.
    pub fn id(&self) -> u64 {
        self.id
    }

    // Отказы ядра (forma_popup.c): open/open_at — нет окна/границ или
    // невалидные координаты; close — панель не открыта (!overlay_id,
    // forma_popup.c:452); set_bounds — non-finite или неположительный размер.
    // По A9 это операции, а не ответы на вопросы: отказ -> Err(Rejected).
    // Мёртвая панель (окно-носитель умерло раньше обёртки) — Err(Stale).
    pub fn open(&mut self) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_open(p) }.then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
    pub fn open_at(&mut self, x: f32, y: f32) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_open_at(p, x, y) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
    pub fn close(&mut self) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_close(p) }.then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// Открыта ли панель. Мёртвая панель не открыта.
    pub fn is_open(&self) -> bool {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_is_open(p as *const _) },
            None => false,
        }
    }

    pub fn set_bounds(&mut self, x: f32, y: f32, width: f32, height: f32) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_set_bounds(p, x, y, width, height) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// Якорь по проверенному дескриптору. `None` = NULL = отвязка
    /// (forma_popup.c:282-288, контракт заголовка SONUS D15). Мёртвый
    /// дескриптор якоря — `Err(Stale)`.
    pub fn set_anchor<'a>(&mut self, anchor: impl Into<Option<&'a Widget>>) -> FormaResult<()> {
        let Some(p) = self.raw() else { return Err(FormaError::Stale) };
        let anchor = anchor.into();
        match anchor.map(Widget::resolve) {
            Some(Some(w)) => unsafe { f::forma_popup_set_anchor(p, w as *const _) }
                .then_some(()).ok_or(FormaError::Rejected),
            Some(None) => Err(FormaError::Stale),
            None => unsafe { f::forma_popup_set_anchor(p, std::ptr::null()) }
                .then_some(()).ok_or(FormaError::Rejected),
        }
    }

    pub fn clear_anchor(&mut self) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_clear_anchor(p) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// Область позиционирования. `None` = NULL = сброс области
    /// (forma_popup.c:328-331). Мёртвый дескриптор области — `Err(Stale)`.
    pub fn set_placement_area<'a>(&mut self, area: impl Into<Option<&'a Widget>>) -> FormaResult<()> {
        let Some(p) = self.raw() else { return Err(FormaError::Stale) };
        let area = area.into();
        match area.map(Widget::resolve) {
            Some(Some(w)) => unsafe { f::forma_popup_set_placement_area(p, w as *const _) }
                .then_some(()).ok_or(FormaError::Rejected),
            Some(None) => Err(FormaError::Stale),
            None => unsafe { f::forma_popup_set_placement_area(p, std::ptr::null()) }
                .then_some(()).ok_or(FormaError::Rejected),
        }
    }

    pub fn set_close_on_outside_click(&mut self, v: bool) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_set_close_on_outside_click(p, v) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn set_close_on_escape(&mut self, v: bool) -> FormaResult<()> {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_set_close_on_escape(p, v) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// Корень содержимого (`forma_popup_get_content`) как дескриптор.
    pub fn get_content(&self) -> Option<Widget> {
        self.raw()?;
        self.content
    }

    /// Проверенные дескрипторы содержимого, в порядке обхода.
    pub fn handles(&self) -> &[Widget] {
        &self.handles
    }

    /// Дерево, чьё содержимое сейчас в панели (владелец замыканий).
    pub fn tree(&self) -> &Tree {
        &self.tree
    }
}

impl Drop for FormaPopup {
    fn drop(&mut self) {
        // Панель может быть уже уничтожена ядром вместе с окном-носителем
        // (записи снял `unreg_window`): тогда указатель висячий и вызывать
        // `forma_popup_destroy` нельзя. Живость — по ядерному id (Р-4):
        // разрешается только живая панель этого окна.
        if let Some(p) = handle::popup_ptr(self.id) {
            unsafe { f::forma_popup_destroy(p) };
            // Порядок как в `FormaWindow::drop`: сначала ядро снимает виджеты и
            // их подписки, затем падают Rust-обёртки, payload'ы и слойные
            // записи. `forget_popup` снимает запись панели и собирает payload'ы
            // её содержимого: виджеты панели при этом — узлы дерева
            // окна-носителя, и после `forma_popup_destroy` ядро их больше не
            // разрешает (forma_popup.c:519-520).
            handle::forget_popup(self.id);
        }
        self.handles.clear();
        self.tree = Tree::empty();
    }
}

impl FormaPopup {
    /// `forma_widget_add` к контенту панели.
    ///
    /// Отметки «ветка попапа» дескриптору не нужна: виджет живёт в дереве
    /// окна-носителя, поэтому пересборка основного дерева его не касается, а
    /// закрытие панели снимает его payload'ы сборщиком по ядреной живости.
    pub fn add(&self, child: &Widget) -> FormaResult<()> {
        let (Some(host), Some(c)) = (self.get_content(), child.resolve()) else { return Err(FormaError::Stale) };
        let Some(cp) = host.resolve() else { return Err(FormaError::Stale) };
        unsafe { f::forma_widget_add(cp, c) }.then_some(()).ok_or(FormaError::Rejected)
    }
}

impl FormaWindow {
    /// `forma_ui_popup`: создать панель, материализовать `ui!`-дерево под её
    /// контент, вернуть владеющую обёртку. Панель создаётся закрытой; открытие —
    /// `FormaPopup::open`.
    pub fn ui_popup(&mut self, config: FormaPopupConfig,
                    tree: Tree) -> Result<FormaPopup, BuildFailure> {
        let Some(holder) = self.live() else { return Err(BuildFailure::layer(FormaError::Stale)) };
        let _g = node::enter(holder);
        let cfg = config.to_sys();
        let (mut st, root) = tree.materialize();
        st.win = holder;
        if let Some(e) = st.take_layer_error() {
            // Имя из зарезервированного пространства: сборка отклоняется слоем,
            // ядро не вызывается.
            return Err(BuildFailure::layer(e));
        }
        let nested = node::store_active();
        let _sg = node::enter_store(&mut st);
        let mut err = f::FormaUIResult::default();
        let p = unsafe { f::forma_ui_popup(holder, &cfg, &root, &mut err) };
        if p.is_null() {
            st.clear_outs();
            if nested {
                // Ядро держит kernel-ячейки в журнале holder-окна до конца
                // внешней сессии (forma_ui.c:1089) — накопитель паркуется,
                // сверку пользовательских ячеек выполнит самый внешний вызов.
                drop(_sg);
                node::park_store(st);
            } else {
                // Ядро зануило kernel-ячейки по журналу (forma_ui.c:1517):
                // сверка пользовательских ячеек припаркованных сессий.
                node::settle_parked_outs();
                node::drain_parked_stores();
            }
            return Err(BuildFailure::from_sys_capturing_panic(err));
        }
        let handles = bind_widgets(holder, &st);
        let id = handle::popup_register(p, holder);
        let popup = FormaPopup { id, tree, handles, content: content_of(holder, p) };
        if nested {
            drop(_sg);
            node::park_store(st);
        } else {
            // Сверка после bind: зануленные на границе отказной компоненты
            // (forma_ui.c:1141) ячейки припаркованных сессий видны только здесь.
            node::settle_parked_outs();
            node::drain_parked_stores();
        }
        Ok(popup)
    }

    /// `forma_popup_create`: панель без декларативного содержимого.
    ///
    /// Контент-хост создаётся ядром как отдельный корень, основной обход его
    /// пропускает; содержимое добавляется `FormaPopup::add`. Отказ ядра (NULL) —
    /// `Err`.
    pub fn popup_create(&mut self, config: &FormaPopupConfig) -> FormaResult<FormaPopup> {
        let cfg = config.to_sys();
        let Some(holder) = self.live() else { return Err(FormaError::Stale) };
        let p = unsafe { f::forma_popup_create(holder, &cfg) };
        if p.is_null() {
            return Err(FormaError::Create);
        }
        let id = handle::popup_register(p, holder);
        Ok(FormaPopup { id, tree: Tree::empty(), handles: Vec::new(),
                        content: content_of(holder, p) })
    }
}

impl FormaWindow {
    /// `forma_floatwin_set_position`: позиция спутника относительно владельца.
    /// Приёмник — сам спутник. Отказы ядра (forma_window.c:512-519):
    /// destroy_pending, невалидная позиция, не-спутник — `Err(Rejected)`;
    /// мёртвое окно — `Err(Stale)`.
    pub fn floatwin_set_position(&mut self, x: FormaPos, y: FormaPos) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_floatwin_set_position(w, x.to_sys(), y.to_sys()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// `forma_floatwin_set_size`: размер в логических px поверхности
    /// спутника; клампится min/max из config.window (forma_floatwin.h:150-152).
    pub fn floatwin_set_size(&mut self, width: i32, height: i32) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_floatwin_set_size(w, width, height) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// `forma_floatwin_set_anchor`: привязка спутника к виджету владельца.
    /// `None` = NULL = отвязка, спутник остаётся на последней эффективной
    /// позиции (forma_window.c:571-578). `FormaPos::Unset` оси не перезаписывают
    /// якорную позицию (forma_window.c:586-587). Мёртвый дескриптор
    /// якоря — `Err(Stale)`.
    pub fn floatwin_set_anchor<'b>(&mut self, anchor: impl Into<Option<&'b Widget>>,
                                   x: FormaPos, y: FormaPos) -> FormaResult<()> {
        let Some(w) = self.live() else { return Err(FormaError::Stale) };
        let anchor = anchor.into();
        let a = match anchor.map(Widget::resolve) {
            Some(Some(a)) => a as *const _,
            Some(None) => return Err(FormaError::Stale),
            None => std::ptr::null(),
        };
        unsafe {
            f::forma_floatwin_set_anchor(w, a, x.to_sys(), y.to_sys())
        }.then_some(()).ok_or(FormaError::Rejected)
    }

    /// `forma_floatwin_create`: спутник без содержимого; возвращает владеющую
    /// обёртку спутника. Владелец обязан быть живым root-окном (спутник
    /// спутника ядро отклоняет). Спутник уничтожается вместе с владельцем
    /// ядром; `Drop` обёртки, пережившей владельца, узнаёт о смерти по
    /// отсутствию записи в таблице окон и не трогает указатель.
    pub fn floatwin_create(&mut self, config: &FormaFloatWinConfig) -> FormaResult<FormaWindow> {
        let Some(holder) = self.live() else { return Err(FormaError::Stale) };
        if self.is_floatwin() {
            return Err(FormaError::Create);
        }
        let cfg = config.to_sys();
        let w = unsafe { f::forma_floatwin_create(holder, &cfg) };
        if w.is_null() {
            return Err(FormaError::Create);
        }
        Ok(FormaWindow::from_raw(w, Some(self.seq)))
    }

    /// `forma_ui_floatwin`: спутник с декларативным содержимым `ui!`-дерева.
    pub fn ui_floatwin(&mut self, config: FormaFloatWinConfig,
                       tree: Tree) -> Result<FormaWindow, BuildFailure> {
        let Some(holder) = self.live() else { return Err(BuildFailure::layer(FormaError::Stale)) };
        let _g = node::enter(holder);
        // Область имён — спутник, которого ещё нет: окно создаётся внутри
        // `forma_ui_floatwin`, поэтому занятость имени в индексе ВЛАДЕЛЬЦА
        // спрашивать нельзя (это порождало ложный `NameOccupied` для легально
        // совпадающих имён в разных окнах). Резерв и дубликат внутри дерева
        // по-прежнему отклоняет слой, уникальность в целевом окне — ядро.
        let _ns = node::enter_name_scope(node::NAME_SCOPE_NONE);
        let cfg = config.to_sys();
        let (mut st, root) = tree.materialize();
        if let Some(e) = st.take_layer_error() {
            // Имя из зарезервированного пространства: сборка отклоняется слоем,
            // ядро не вызывается.
            return Err(BuildFailure::layer(e));
        }
        let nested = node::store_active();
        let _sg = node::enter_store(&mut st);
        let mut err = f::FormaUIResult::default();
        let w = unsafe { f::forma_ui_floatwin(holder, &cfg, &root, &mut err) };
        if w.is_null() {
            st.clear_outs();
            // Сессия содержимого самодостаточна: сборка в новом окне, журнал
            // освобождён внутри forma_ui_floatwin (forma_ui.c:1335) — ядро не
            // держит ячейки, накопитель можно освободить. При вложенном вызове
            // сверку/дренаж припаркованных сессий выполняет внешний вызов.
            if !nested {
                node::settle_parked_outs();
                node::drain_parked_stores();
            }
            return Err(BuildFailure::from_sys_capturing_panic(err));
        }
        let mut win = FormaWindow::from_raw(w, Some(self.seq));
        let handles = bind_widgets(w, &st);
        win.attach_tree(tree, handles);
        // Сверка после bind: зануленные на границе отказной компоненты
        // (forma_ui.c:1141) ячейки припаркованных сессий видны только здесь;
        // как и на отказе — только в самом внешнем вызове.
        if !nested {
            node::settle_parked_outs();
            node::drain_parked_stores();
        }
        Ok(win)
    }
}

/// Конфигурация плавающего окна (`FormaFloatWinConfig`: config окна + focusable).
#[derive(Default)]
pub struct FormaFloatWinConfig {
    pub window: crate::window::FormaWindowConfig,
    pub focusable: FormaBool,
}

impl FormaFloatWinConfig {
    pub(crate) fn to_sys(&self) -> f::FormaFloatWinConfig {
        let mut c = f::FormaFloatWinConfig::default();
        c.window = self.window.to_sys();
        c.focusable = self.focusable.to_sys();
        c
    }
}

/// Дескрипторы из `.out`-ячеек сессии + универсальные подписки узлов + заполнение
/// пользовательских out-целей (Р-9).
///
/// Порядок выдачи = порядок обхода `Store::slots` (эквивалент заполнения `out` в
/// C); сам дескриптор — пара (окно, ядреный id), поэтому ни имён, ни записей
/// реестра на узел не приходится. Узел без заполненной ячейки (в т.ч. узел
/// компонента — у него слота `out` нет) оставляет пользовательскую цель `None`.
pub(crate) fn bind_widgets(win: *mut f::FormaWindow, st: &node::Store) -> Vec<Widget> {
    let mut out = Vec::new();
    for s in st.slots() {
        let w = unsafe { *s.cell };
        if w.is_null() {
            if let Some(t) = s.out {
                unsafe { *t = None; }
            }
            continue;
        }
        if let Some(ep) = s.ev {
            let ev = unsafe { &*ep };
            for ty in ev.universal() {
                unsafe { f::forma_widget_on(w, ty, Some(crate::handler::tr_event), ev.userdata()) };
            }
        }
        if let Some(d) = Widget::of(win, w) {
            if let Some(t) = s.out {
                unsafe { *t = Some(d); }
            }
            out.push(d);
        }
    }
    out
}
