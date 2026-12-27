//! Попапы и плавающие окна: `forma_ui_popup` / `forma_ui_floatwin`.
//!
//! Контракт ядра (forma_ui.h:865-878): декларативное содержимое создаёт панель,
//! материализует единственный корень под её контент и НЕ открывает панель;
//! при отказе панель уничтожается вместе с частичным содержимым, а диагностика
//! пишется в `out_error`. В Rust отказ превращается в `BuildFailure`, а
//! замыкания payload'ов освобождаются вместе с переданным `Tree`.

use crate::error::BuildFailure;
use crate::handle::{self, Popup, Widget};
use crate::node::{self, Tree};
use crate::value::{FormaColor, FormaPos};
use crate::window::FormaWindow;
use forma_sys as f;

/// Конфигурация попапа — поля `FormaPopupConfig`.
#[derive(Default)]
pub struct FormaPopupConfig {
    modal: Option<bool>,
    close_on_outside_click: Option<bool>,
    close_on_escape: Option<bool>,
    background: Option<FormaColor>,
    rounding: Option<f32>,
}

impl FormaPopupConfig {
    pub fn new() -> Self { Self::default() }
    pub fn modal(mut self, v: bool) -> Self { self.modal = Some(v); self }
    pub fn close_on_outside_click(mut self, v: bool) -> Self { self.close_on_outside_click = Some(v); self }
    pub fn close_on_escape(mut self, v: bool) -> Self { self.close_on_escape = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.background = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.rounding = Some(v); self }

    fn to_sys(&self) -> f::FormaPopupConfig {
        let mut c = f::FormaPopupConfig::default();
        if let Some(v) = self.modal { c.modal = f::FormaBool { value: v, set: true }; }
        if let Some(v) = self.close_on_outside_click {
            c.close_on_outside_click = f::FormaBool { value: v, set: true };
        }
        if let Some(v) = self.close_on_escape {
            c.close_on_escape = f::FormaBool { value: v, set: true };
        }
        if let Some(v) = self.background { c.background = v.to_sys(); }
        if let Some(v) = self.rounding { c.rounding = f::FormaRounding { value: v, set: true }; }
        c
    }
}

/// Декларативная панель. Живёт в окне-носителе (`FormaWindow::popups`);
/// `Drop` панели = `forma_popup_destroy`.
pub struct FormaPopup {
    raw: *mut f::FormaPopup,
    tree: Tree,
    handles: Vec<Widget>,
    /// Дескриптор контент-хоста (`forma_popup_get_content`). Ядро строит его
    /// безымянным, а живость дескриптора проверяется поиском окна по имени,
    /// поэтому хосту выдаётся имя из резерва — тем же механизмом, что виджету из
    /// `forma_<вид>_create` (`imperative::created`). Без него `add` к панели был
    /// бы невозможен, а `content()` возвращал бы нерезолвящийся дескриптор.
    content: Option<Widget>,
    /// Дескриптор панели выдаётся один раз при сборке: повторные вызовы
    /// переиспользуют запись реестра, а не плодят новые.
    me: Popup,
}

/// Дескриптор контент-хоста существующей панели: хост — виджет дерева
/// окна-носителя (`forma_popup.c:209`), его id читается у самого объекта.
fn content_of(win: *mut f::FormaWindow, p: *mut f::FormaPopup) -> Option<Widget> {
    let host = unsafe { f::forma_popup_get_content(p as *const _) };
    crate::imperative::created(win, host)
}

impl FormaPopup {
    /// `forma_ui_popup`: создать панель, собрать содержимое и закрепить панель за
    /// окном-носителем. Возвращает id панели: наружу не отдаётся обёртка,
    /// переживающая окно, — ядро уничтожает панели вместе с окном
    /// (`forma_window.c:279`), поэтому владение остаётся у окна.
    pub fn build(win: &mut FormaWindow, config: FormaPopupConfig,
                 tree: Tree) -> Result<u64, BuildFailure> {
        let _g = node::enter(win.raw());
        let cfg = config.to_sys();
        let (mut st, root) = tree.materialize();
        if let Some(e) = st.take_name_error() {
            // Имя из зарезервированного пространства: сборка отклоняется слоем,
            // ядро не вызывается.
            return Err(BuildFailure::layer(e));
        }
        let _sg = node::enter_store(&mut st);
        let mut err = f::FormaUIResult::default();
        let p = unsafe { f::forma_ui_popup(win.raw(), &cfg, &root, &mut err) };
        if p.is_null() {
            return Err(BuildFailure::from_sys_capturing_panic(err));
        }
        let handles = bind_widgets(win.raw(), &st);
        let me = handle::popup_bind(win.raw(), p);
        let holder = win.raw();
        let id = win.next_vassal;
        win.next_vassal += 1;
        win.popups.push((id, Self { raw: p, tree, handles,
                                   content: content_of(holder, p), me }));
        Ok(id)
    }

    pub fn open(&mut self) -> bool { unsafe { f::forma_popup_open(self.raw) } }
    pub fn open_at(&mut self, x: f32, y: f32) -> bool { unsafe { f::forma_popup_open_at(self.raw, x, y) } }
    pub fn close(&mut self) -> bool { unsafe { f::forma_popup_close(self.raw) } }
    pub fn is_open(&self) -> bool { unsafe { f::forma_popup_is_open(self.raw as *const _) } }
    pub fn set_bounds(&mut self, x: f32, y: f32, width: f32, height: f32) -> bool {
        unsafe { f::forma_popup_set_bounds(self.raw, x, y, width, height) }
    }

    /// Якорь по проверенному дескриптору.
    pub fn set_anchor(&mut self, anchor: &Widget) -> bool {
        match anchor.resolve() {
            Some(w) => unsafe { f::forma_popup_set_anchor(self.raw, w as *const _) },
            None => false,
        }
    }

    pub fn clear_anchor(&mut self) -> bool { unsafe { f::forma_popup_clear_anchor(self.raw) } }

    pub fn set_placement_area(&mut self, area: &Widget) -> bool {
        match area.resolve() {
            Some(w) => unsafe { f::forma_popup_set_placement_area(self.raw, w as *const _) },
            None => false,
        }
    }

    pub fn set_close_on_outside_click(&mut self, v: bool) -> bool {
        unsafe { f::forma_popup_set_close_on_outside_click(self.raw, v) }
    }

    pub fn set_close_on_escape(&mut self, v: bool) -> bool {
        unsafe { f::forma_popup_set_close_on_escape(self.raw, v) }
    }

    /// Корень содержимого (`forma_popup_get_content`) как дескриптор.
    pub fn content(&self) -> Option<Widget> {
        self.content
    }

    /// Дескриптор панели для императивных операций.
    pub fn handle(&self) -> Popup {
        self.me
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
        unsafe { f::forma_popup_destroy(self.raw) };
        // Порядок как в `FormaWindow::drop`: сначала ядро снимает виджеты и их
        // подписки, затем падают Rust-обёртки, payload'ы и слойные записи.
        // Снятие обязательно здесь: `Widget` — `Copy`, поэтому `clear()` сам по
        // себе ничего не освобождает, а пересборка основного дерева к панели
        // относится (замер — `tests/leak.rs::popup_destroy_...`).
        // `forget_popup` снимает запись панели и собирает payload'ы её содержимого:
        // виджеты панели при этом — узлы дерева окна-носителя, и после
        // `forma_popup_destroy` ядро их больше не разрешает (forma_popup.c:519-520).
        handle::forget_popup(self.raw);
        self.handles.clear();
        self.tree = Tree::empty();
    }
}

impl FormaWindow {
    /// `forma_popup_create`: панель без декларативного содержимого; id панели.
    ///
    /// Контент-хост создаётся ядром как отдельный корень, основной обход его
    /// пропускает; содержимое добавляется `FormaPopup::add`. Панель закреплена за
    /// окном и снимается вместе с ним (forma_popup.h:80-85, forma_window.c:279),
    /// поэтому обёртка-владелец наружу не отдаётся.
    pub fn popup_create(&mut self, config: &FormaPopupConfig) -> Option<u64> {
        let cfg = config.to_sys();
        let holder = self.raw();
        let p = unsafe { f::forma_popup_create(holder, &cfg) };
        if p.is_null() {
            return None;
        }
        let me = handle::popup_bind(holder, p);
        let id = self.next_vassal;
        self.next_vassal += 1;
        self.popups.push((id, FormaPopup { raw: p, tree: Tree::empty(),
                                          handles: Vec::new(), content: content_of(holder, p), me }));
        Some(id)
    }

    /// Id живых панелей окна.
    pub fn popups(&self) -> Vec<u64> {
        self.popups.iter().map(|(i, _)| *i).collect()
    }

    /// Панель по id — заимствование окна на время операции; снятая панель
    /// недоступна, указатель внутрь не отдаётся.
    pub fn popup(&mut self, id: u64) -> Option<&mut FormaPopup> {
        let k = self.popups.iter().position(|(i, _)| *i == id)?;
        Some(&mut self.popups[k].1)
    }

    /// Снять панель раньше окна: `forma_popup_destroy` + снятие её дескрипторов.
    pub fn close_popup(&mut self, id: u64) -> bool {
        match self.popups.iter().position(|(i, _)| *i == id) {
            Some(k) => {
                self.popups.remove(k);
                true
            }
            None => false,
        }
    }
}

impl FormaPopup {
    /// `forma_widget_add` к контенту панели.
    ///
    /// Отметки «ветка попапа» дескриптору не нужна: виджет живёт в дереве
    /// окна-носителя, поэтому пересборка основного дерева его не касается, а
    /// закрытие панели снимает его payload'ы сборщиком по ядреной живости.
    pub fn add(&self, child: &Widget) -> bool {
        let (Some(host), Some(c)) = (self.content(), child.resolve()) else { return false };
        let Some(cp) = host.resolve() else { return false };
        unsafe { f::forma_widget_add(cp, c) }
    }
}

/// Спутник основного окна: `forma_floatwin_create` / `forma_ui_floatwin`.
///
/// Отдельный тип, а не `FormaWindow`, по контракту ядра: единственный владелец
/// спутников — root, уничтожение root каскадно уничтожает спутников
/// (forma_floatwin.h:23-25), а собственный цикл/рендер у спутника отсутствует
/// (forma_floatwin.h:49-60).
///
/// Это ПРЕДСТАВЛЕНИЕ, а не владеющая обёртка: спутник хранится в самом
/// владельце (`FormaWindow::sats`) и умирает в его `Drop` до
/// `forma_window_destroy`. Обёртка с меткой `'a`, заимствующая владельца
/// навсегда, превратила бы «спутник живёт три кадра» в запрет на
/// `window.render()` и `window.run()` на всё это время; id + короткое заимствование дают тот же порядок освобождений без
/// блокировки.
pub struct FormaFloatWin<'a> {
    win: &'a mut FormaWindow,
    id: u64,
}

impl<'a> std::ops::Deref for FormaFloatWin<'a> {
    type Target = FormaWindow;
    fn deref(&self) -> &FormaWindow {
        self.win
    }
}

impl<'a> std::ops::DerefMut for FormaFloatWin<'a> {
    fn deref_mut(&mut self) -> &mut FormaWindow {
        self.win
    }
}

impl<'a> FormaFloatWin<'a> {
    /// Id спутника в владельце — аргумент `FormaWindow::satellite`.
    pub fn id(&self) -> u64 {
        self.id
    }

    /// `forma_floatwin_set_position`: позиция относительно владельца.
    pub fn set_position(&mut self, x: FormaPos, y: FormaPos) -> bool {
        unsafe { f::forma_floatwin_set_position(self.win.raw(), x.to_sys(), y.to_sys()) }
    }

    /// `forma_floatwin_set_size`: размер в физических пикселях окна.
    pub fn set_size(&mut self, width: i32, height: i32) -> bool {
        unsafe { f::forma_floatwin_set_size(self.win.raw(), width, height) }
    }

    /// `forma_floatwin_set_anchor`: привязка к виджету; чужой виджет или виджет другого окна — отказ ядра.
    pub fn set_anchor(&mut self, anchor: &Widget, x: FormaPos, y: FormaPos) -> bool {
        match anchor.resolve() {
            Some(a) => unsafe {
                f::forma_floatwin_set_anchor(self.win.raw(), a as *const _, x.to_sys(), y.to_sys())
            },
            None => false,
        }
    }
}

/// Конфигурация плавающего окна (`FormaFloatWinConfig`: config окна + focusable).
#[derive(Default)]
pub struct FormaFloatWinConfig {
    pub window: crate::window::FormaWindowConfig,
    focusable: Option<bool>,
}

impl FormaFloatWinConfig {
    pub fn new() -> Self { Self::default() }
    pub fn focusable(mut self, v: bool) -> Self { self.focusable = Some(v); self }
    pub fn window(mut self, v: crate::window::FormaWindowConfig) -> Self { self.window = v; self }

    fn to_sys(&self) -> f::FormaFloatWinConfig {
        let mut c = f::FormaFloatWinConfig::default();
        c.window = self.window.to_sys();
        if let Some(v) = self.focusable { c.focusable = f::FormaBool { value: v, set: true }; }
        c
    }
}

impl FormaWindow {
    /// `forma_floatwin_create`: спутник без содержимого; возвращает id спутника.
    ///
    /// Владелец обязано быть живым root-окном; отказ (спутник спутника, мёртвый
    /// owner) — `None`. Спутник остаётся в окне-владельце и уничтожается вместе
    /// с ним (или `close_floatwin`) — см. docs `FormaFloatWin`.
    pub fn floatwin_create(&mut self, config: &FormaFloatWinConfig) -> Option<u64> {
        if self.is_floatwin() {
            return None;
        }
        let cfg = config.to_sys();
        let w = unsafe { f::forma_floatwin_create(self.raw(), &cfg) };
        if w.is_null() {
            return None;
        }
        let id = self.next_vassal;
        self.next_vassal += 1;
        self.sats.push((id, FormaWindow::from_raw(w)));
        Some(id)
    }

    /// `forma_ui_floatwin`: спутник с декларативным содержимым; id спутника.
    pub fn floatwin(&mut self, config: FormaFloatWinConfig,
                    tree: Tree) -> Result<u64, BuildFailure> {
        let _g = node::enter(self.raw());
        // Область имён — спутник, которого ещё нет: окно создаётся внутри
        // `forma_ui_floatwin`, поэтому занятость имени в индексе ВЛАДЕЛЬЦА
        // спрашивать нельзя (это порождало ложный `NameOccupied` для легально
        // совпадающих имён в разных окнах). Резерв и дубликат внутри дерева
        // по-прежнему отклоняет слой, уникальность в целевом окне — ядро.
        let _ns = node::enter_name_scope(node::NAME_SCOPE_NONE);
        let cfg = config.to_sys();
        let (mut st, root) = tree.materialize();
        if let Some(e) = st.take_name_error() {
            // Имя из зарезервированного пространства: сборка отклоняется слоем,
            // ядро не вызывается.
            return Err(BuildFailure::layer(e));
        }
        let _sg = node::enter_store(&mut st);
        let mut err = f::FormaUIResult::default();
        let w = unsafe { f::forma_ui_floatwin(self.raw(), &cfg, &root, &mut err) };
        if w.is_null() {
            return Err(BuildFailure::from_sys_capturing_panic(err));
        }
        let id = self.next_vassal;
        self.next_vassal += 1;
        let mut win = FormaWindow::from_raw(w);
        let handles = bind_widgets(w, &st);
        win.attach_tree(tree, handles);
        self.sats.push((id, win));
        if let Some(msg) = node::first_panic() {
            return Err(BuildFailure::panicked(msg));
        }
        Ok(id)
    }

    /// Id живых спутников этого окна.
    pub fn floatwins(&self) -> Vec<u64> {
        self.sats.iter().map(|(i, _)| *i).collect()
    }

    /// Спутник по id: короткое заимствование владельца на время операции.
    /// Снятый или неизвестный id — `None`.
    pub fn satellite(&mut self, id: u64) -> Option<FormaFloatWin<'_>> {
        let k = self.sats.iter().position(|(i, _)| *i == id)?;
        Some(FormaFloatWin { win: &mut self.sats[k].1, id })
    }

    /// Закрыть спутник раньше окна: `forma_window_destroy(спутник)` прямо
    /// разрешён контрактом (forma_floatwin.h:23-25) и снимает его дескрипторы.
    pub fn close_floatwin(&mut self, id: u64) -> bool {
        match self.sats.iter().position(|(i, _)| *i == id) {
            Some(k) => {
                self.sats.remove(k);
                true
            }
            None => false,
        }
    }
}

/// Дескрипторы из `.out`-ячеек сессии + универсальные подписки узлов.
///
/// Порядок выдачи = порядок обхода `Store::slots` (эквивалент заполнения `out` в
/// C); сам дескриптор — пара (окно, ядреный id), поэтому ни имён, ни записей
/// реестра на узел не приходится.
pub(crate) fn bind_widgets(win: *mut f::FormaWindow, st: &node::Store) -> Vec<Widget> {
    let mut out = Vec::new();
    for s in st.slots() {
        let w = unsafe { *s.cell };
        if w.is_null() {
            continue;
        }
        if let Some(ep) = s.ev {
            let ev = unsafe { &*ep };
            for ty in ev.universal() {
                unsafe { f::forma_widget_on(w, ty, Some(crate::handler::tr_event), ev.userdata()) };
            }
        }
        out.extend(Widget::of(win, w));
    }
    out
}
