//! Дерево описаний, materialize в C-дескрипторы и pin-корзина.
//!
//! `ui!` и императивный API строят одно и то же: цепочку билдеров `Fui*`,
//! которая при сборке понижается до `FormaUINode`/`FormaUI*Node` из `forma-sys`
//! и уходит в `forma_ui_build` одним вызовом. Отдельной Rust-модели виджетов
//! нет: билдер и есть описание.

use crate::events::Events;
use crate::handle::Widget;
use crate::handler::Handler;
use crate::value::FormaText;
use forma_sys as f;
use std::any::Any;
use std::cell::{Cell, RefCell};
use std::ffi::CStr;

/// Общее для всех узлов: дети, подписки, именованные обработчики, out-слот.
pub struct Base {
    pub(crate) kids: Vec<Box<dyn Node>>,
    pub(crate) ev: Option<Events>,
    pub(crate) h: Vec<(u8, Handler)>,
    /// Пользовательская out-ячейка (`NodeExt::out`): после успешной сборки
    /// `bind_widgets` кладёт в неё дескриптор созданного виджета, при отказе
    /// слой пишет `None` (транзакционность). Сырой указатель хранится
    /// внутри: публичная сигнатура принимает `&mut Option<Widget>`, наружу
    /// адрес ячейки не отдаётся. У component-узлов слота нет (у
    /// `FormaUIComponentNode` нет поля `out`), цель остаётся `None`.
    pub(crate) out: Option<*mut Option<Widget>>,
}

impl Default for Base {
    fn default() -> Self {
        Self { kids: Vec::new(), ev: None, h: Vec::new(), out: None }
    }
}

impl Base {
    pub(crate) fn children(&self, st: &mut Store) -> *const f::FormaUIChildren {
        if self.kids.is_empty() {
            return std::ptr::null();
        }
        let mut v: Vec<f::FormaUINode> = Vec::with_capacity(self.kids.len());
        for k in self.kids.iter() {
            v.push(k.materialize(st));
        }
        let count = v.len();
        let nodesp: *const f::FormaUINode = st.put_vec(v);
        let items: Vec<*const f::FormaUINode> = (0..count).map(|i| unsafe { nodesp.add(i) }).collect();
        let itemsp: *const *const f::FormaUINode = st.put_vec(items);
        st.put(f::FormaUIChildren { items: itemsp, count })
    }

    pub(crate) fn events(&self, st: &mut Store) -> *const f::FormaUIEvents {
        match &self.ev {
            Some(e) => {
                let p = e.materialize(st);
                st.note_events(e);
                p
            }
            None => std::ptr::null(),
        }
    }
}

/// Узел-билдер: тот же контракт, что у `Fui*`-макросов C.
pub trait Node {
    fn base(&mut self) -> &mut Base;
    fn kind(&self) -> f::FormaUIKind;
    fn materialize(&self, st: &mut Store) -> f::FormaUINode;
}

/// Общие для всех узлов операции (дети, подписки) — без дублирования на вид.
pub trait NodeExt: Node + Sized {
    /// Добавить дочерний узел. В C — `FuiChildren{...}`.
    fn add<N: Node + 'static>(mut self, c: N) -> Self {
        self.base().kids.push(Box::new(c));
        self
    }
    /// Добавить серию узлов (итератор — низложение `for` в `ui!`).
    fn extend<N: Node + 'static, I: IntoIterator<Item = N>>(mut self, iter: I) -> Self {
        self.base().kids.extend(iter.into_iter().map(|n| Box::new(n) as Box<dyn Node>));
        self
    }
    /// Подписка на события узла. В C — поле `.events` дескриптора.
    fn events(mut self, e: Events) -> Self {
        self.base().ev = Some(e);
        self
    }
    /// Транзакционный out-слот (Р-9): после успешной операции материализации
    /// (`ui_build`/`ui_add`/`ui_popup`/`ui_floatwin`) ячейка получает
    /// дескриптор созданного виджета; при любом отказе слой пишет `None`.
    /// Слот узла-компонента невозможен (у `FormaUIComponentNode` нет поля
    /// `out`) — цель останется `None`. Повторный `out` с той же ячейкой
    /// разрешает последняя запись.
    fn out(mut self, slot: &mut Option<Widget>) -> Self {
        self.base().out = Some(std::ptr::from_mut(slot));
        self
    }
}
impl<T: Node + Sized> NodeExt for T {}

pub(crate) struct Slot {
    /// Ячейка `.out` materialize-сессии: ядро пишет в неё созданный виджет.
    pub cell: *mut *mut f::FormaWidget,
    /// Таблица событий узла (для universal subscription после materialize).
    pub ev: Option<*const Events>,
    /// Пользовательская out-цель узла (`NodeExt::out`), заполняется в
    /// `bind_widgets` после успеха; отказной путь пишет `None`.
    pub out: Option<*mut Option<Widget>>,
}

/// Бump-арена стабильных адресов: блоки по `CHUNK` значений, значения не
/// перемещаются при росте, освобождаются вместе с владельцем. Нужна потому, что
/// ядро читает указатели на имена и `.out`-ячейки во время `forma_ui_build`, а
/// рост обычного `Vec` переместил бы уже выданные указатели.
pub(crate) struct Chunks<T: Clone> {
    blocks: Vec<Vec<T>>,
    next: usize,
    cap: usize,
}

const CHUNK0: usize = 16;
const CHUNK_MAX: usize = 256;

impl<T: Clone> Default for Chunks<T> {
    fn default() -> Self {
        Self { blocks: Vec::new(), next: 0, cap: CHUNK0 }
    }
}

impl<T: Clone + Default> Chunks<T> {
    /// Положить значение и вернуть стабильный указатель на него.
    pub(crate) fn put(&mut self, v: T) -> *mut T {
        // Граница проверяется по фактической длине последнего блока, а не по
        // `cap`: `cap` удваивается при заводе блока, поэтому следующий блок
        // больше предыдущего.
        if self.blocks.last().is_none_or(|b| self.next >= b.len()) {
            self.blocks.push(vec![T::default(); self.cap]);
            self.next = 0;
            // Геометрический рост блока: маленькое дерево не платит за ёмкость
            // большого, а большое — за число блоков.
            self.cap = (self.cap * 2).min(CHUNK_MAX);
        }
        let b = self.blocks.last_mut().expect("блок только что создан");
        b[self.next] = v;
        let p = std::ptr::from_mut(&mut b[self.next]);
        self.next += 1;
        p
    }
}

/// Временное хранилище одной materialize-сессии: дескрипторы, массивы детей,
/// имена и ячейки `.out`. Всё во владении `Store`, освобождается вместе с ним —
/// утечек и висячих указателей в самой сессии нет.
#[derive(Default)]
pub struct Store {
    keep: Vec<Box<dyn Any>>,
    cellz: Chunks<*mut f::FormaWidget>,
    nodes: Vec<Slot>,
    /// Окно сессии: kernel-ячейки слотов журналируются в журнале ЭТОГО окна
    /// (forma_ui.c:1089); содержимое floatwin — в журнале нового окна,
    /// вложенные сессии — в журнале своей внешней. Нужно `settle_parked_outs`
    /// для сверки пользовательских out-целей с ядерной истиной.
    pub(crate) win: *mut f::FormaWindow,
    /// Отказ, отклонённый слоем до вызова ядра (резерв/дубликат/занятое имя,
    /// непадающие на виджет window-level события): сборка не начинается,
    /// прежнее дерево и дескрипторы не затронуты.
    layer_error: Option<crate::error::FormaError>,
    /// Имена, выданные в этой сборке: дубликаты ловятся до вызова ядра.
    seen: std::collections::HashSet<String>,
}

impl Store {
    /// Стабильный по адресу объект; указатель действителен, пока жив Store.
    pub(crate) fn put<T: Any>(&mut self, v: T) -> *const T {
        let b: Box<T> = Box::new(v);
        let p: *const T = std::ptr::from_ref(&*b);
        self.keep.push(b);
        p
    }

    /// То же для вектора (массивы `items` в C — временные).
    pub(crate) fn put_vec<T: 'static>(&mut self, v: Vec<T>) -> *const T {
        let p = v.as_ptr();
        self.keep.push(Box::new(v));
        p
    }

    pub(crate) fn text(&mut self, t: &FormaText) -> f::FormaString {
        t.to_sys()
    }

    /// Список эффектов как `FormaEffects`: пустой список = явная очистка
    /// (`set:true, count:0` = ядерный forma_effects_clear), ненулевой —
    /// временный массив, живущий в Store на время вызова.
    pub(crate) fn effects(&mut self, v: &[crate::value::FormaEffect]) -> f::FormaEffects {
        if v.is_empty() {
            return f::FormaEffects { items: std::ptr::null(), count: 0, set: true };
        }
        let sys: Vec<f::FormaEffect> = v.iter().map(|e| e.to_sys()).collect();
        let items = self.put_vec(sys);
        f::FormaEffects { items, count: v.len(), set: true }
    }

    /// Массив C-строк (значения спиннера): сами `CString` и массив указателей
    /// держит Store — указатели валидны в течение вызова ядра.
    pub(crate) fn cstr_array(&mut self, v: &[FormaText])
                             -> (*const *const std::os::raw::c_char, usize) {
        if v.is_empty() {
            return (std::ptr::null(), 0);
        }
        let owned: Vec<std::ffi::CString> = v.iter()
            .map(|t| std::ffi::CString::new(t.as_cstr().to_bytes()).unwrap_or_default())
            .collect();
        let ptrs: Vec<*const std::os::raw::c_char> =
            owned.iter().map(|c| c.as_ptr()).collect();
        let items = self.put_vec(ptrs);
        self.keep.push(Box::new(owned));
        (items, v.len())
    }

    /// Имя узла для дескриптора + ячейка `.out`. Пользовательское `name`
    /// передаётся ядру как есть; узел без имени остаётся безымянным
    /// (`set == false`): имя нужно только пользователю для
    /// `forma_window_find_widget`, живость дескриптора держится на ядреном id.
    /// Прежние авто-имена `__fui_*` давали по аллокации и по запросу в живое
    /// дерево на каждый безымянный узел. `out` — адрес пользовательской
    /// ячейки transactional out-слота (Р-9); `None` = слот не запрошен.
    pub(crate) fn slot(&mut self, name: Option<&FormaText>,
                       out: Option<*mut Option<Widget>>) -> (f::FormaString,
                                                             *mut *mut f::FormaWidget) {
        let mut named = f::FormaString::default();
        if let Some(t) = name {
            let raw = t.as_cstr();
            let s = std::str::from_utf8(raw.to_bytes()).unwrap_or("").to_string();
            if self.layer_error.is_none() {
                if !self.seen.insert(s.clone()) {
                    self.layer_error = Some(crate::error::FormaError::DuplicateName(s));
                } else if matches!(crate::node::name_window(), Some(w) if crate::handle::live_name_taken(w, raw)) {
                    // Проверка занятости идёт готовой C-строкой `FormaText`:
                    // отдельный `CString` на каждый именованный узел был бы
                    // лишней аллокацией (замер — `tests/alloc_profile.rs`).
                    self.layer_error = Some(crate::error::FormaError::NameOccupied(s));
                }
            }
            named = self.text(t);
        }
        let cell: *mut *mut f::FormaWidget = self.cellz.put(std::ptr::null_mut());
        self.nodes.push(Slot { cell, ev: None, out });
        (named, cell)
    }

    /// Привязать таблицу событий к узлу, слот которого создан последним.
    pub(crate) fn note_events(&mut self, e: &Events) {
        if let Some(s) = self.nodes.last_mut() {
            s.ev = Some(std::ptr::from_ref(e));
        }
    }

    pub(crate) fn slots(&self) -> &[Slot] {
        &self.nodes
    }

    /// Изменяемый доступ к слотам: `settle_parked_outs` сверяет пользовательские
    /// out-цели с kernel-ячейками после возврата ядра.
    pub(crate) fn nodes_mut(&mut self) -> &mut [Slot] {
        &mut self.nodes
    }

    /// Отказ, зафиксированный слоем при materialize (имя, события).
    pub(crate) fn take_layer_error(&mut self) -> Option<crate::error::FormaError> {
        self.layer_error.take()
    }

    /// Слойный отказ от внешнего материала сессии (события узла).
    pub(crate) fn note_layer_error(&mut self, e: crate::error::FormaError) {
        if self.layer_error.is_none() {
            self.layer_error = Some(e);
        }
    }

    /// Транзакционная очистка out-целей (Р-9): вызывается на любом отказном
    /// пути сборки — пользовательские ячейки получают `None` независимо от
    /// того, дошёл ли вызов до ядра.
    pub(crate) fn clear_outs(&mut self) {
        for s in &self.nodes {
            if let Some(t) = s.out {
                unsafe { *t = None; }
            }
        }
    }
}


/// Панель сбора: дескрипторы и payload'ы, обязанные пережить `forma_ui_build`.
pub struct Tree {
    pub(crate) root: Box<dyn Node>,
    handles: RefCell<Vec<Widget>>,
}

impl Tree {
    /// Дерево с одним корнем: в C это `forma_ui_build(window, &root)`.
    pub fn new<N: Node + 'static>(root: N) -> Self {
        Self { root: Box::new(root), handles: RefCell::new(Vec::new()) }
    }

    /// Пустое дерево-заглушка для освобождения предыдущего содержимого.
    pub(crate) fn empty() -> Self {
        Self::new(crate::component::Placeholder::new())
    }

    /// Проверенные дескрипторы, полученные после последней успешной сборки,
    /// в порядке обхода дерева. Эквивалент заполнения `FormaWidget **out`.
    pub fn handles(&self) -> Vec<Widget> {
        self.handles.borrow().clone()
    }

    pub(crate) fn store_handles(&self, v: Vec<Widget>) {
        *self.handles.borrow_mut() = v;
    }

    pub(crate) fn materialize(&self) -> (Store, f::FormaUINode) {
        let mut st = Store::default();
        let n = self.root.materialize(&mut st);
        (st, n)
    }
}

// --- контекст UI-потока: окно, внутри которого идёт сборка/диспетч ---

thread_local! {
    static CUR_WIN: Cell<*mut f::FormaWindow> = const { Cell::new(std::ptr::null_mut()) };
    static PANICS: RefCell<Vec<String>> = RefCell::new(Vec::new());
}

pub(crate) struct Guard {
    prev: *mut f::FormaWindow,
}

impl Drop for Guard {
    fn drop(&mut self) {
        CUR_WIN.with(|c| c.set(self.prev));
    }
}

/// Ограниченная по времени привязка «сейчас работаем с этим окном». Нужна,
/// чтобы трамплины отдавали замыканиям проверенные дескрипторы, а не сырые
/// указатели.
pub(crate) fn enter(win: *mut f::FormaWindow) -> Guard {
    let prev = CUR_WIN.with(|c| c.replace(win));
    Guard { prev }
}

pub(crate) fn current_window() -> *mut f::FormaWindow {
    CUR_WIN.with(|c| c.get())
}

// --- целевая область имён сборки -------------------------------------------

thread_local! {
    /// Окно, чей индекс имён сверяется при materialize. `null` — следовать
    /// `CUR_WIN`; `NAME_SCOPE_NONE` — целевое окно ещё не создано
    /// (`forma_ui_floatwin` создаёт его внутри вызова ядра), поэтому спрашивать
    /// занятость не у кого: уникальность судит ядро (`forma_widget.c:175`,
    /// `audit/NAME-CONTRACT.log`), а слой оставляет резерв и внутри-деревянный
    /// дубликат.
    static CUR_NAME_WIN: Cell<*mut f::FormaWindow> = const { Cell::new(std::ptr::null_mut()) };
}

pub(crate) const NAME_SCOPE_NONE: *mut f::FormaWindow = usize::MAX as *mut f::FormaWindow;

pub(crate) struct NameScopeGuard {
    prev: *mut f::FormaWindow,
}

impl Drop for NameScopeGuard {
    fn drop(&mut self) {
        CUR_NAME_WIN.with(|c| c.set(self.prev));
    }
}

pub(crate) fn enter_name_scope(win: *mut f::FormaWindow) -> NameScopeGuard {
    let prev = CUR_NAME_WIN.with(|c| c.replace(win));
    NameScopeGuard { prev }
}

/// В каком окне проверять занятость имени; `None` — проверку выполняет ядро.
pub(crate) fn name_window() -> Option<*mut f::FormaWindow> {
    let s = CUR_NAME_WIN.with(|c| c.get());
    if s.is_null() {
        let w = current_window();
        return if w.is_null() { None } else { Some(w) };
    }
    if s == NAME_SCOPE_NONE { None } else { Some(s) }
}

// --- контекст materialize-сессии: Store, в который пишут компоненты ---

thread_local! {
    static CUR_STORE: Cell<*mut Store> = const { Cell::new(std::ptr::null_mut()) };
}

pub(crate) struct StoreGuard {
    prev: *mut Store,
}

impl Drop for StoreGuard {
    fn drop(&mut self) {
        CUR_STORE.with(|c| c.set(self.prev));
    }
}

/// Разделение времени `Store` на «наполнение» и «освобождение» — метрика
/// «стоимость уничтожения». С публичного пути накопитель невидим (он живёт внутри
/// `FormaWindow::set_ui`), поэтому счётчики копятся на реальном пути сборки под
/// `internals`; в сборке по умолчанию этого кода нет. Часы — `std::time::Instant`,
/// не ядровый счётчик: фазы меряются внутри одного вызова и не суммируются с
/// блоковыми медианами стенда напрямую.
#[cfg(feature = "internals")]
pub(crate) mod cycle {
    use std::cell::Cell;
    use std::time::Instant;

    thread_local! {
        static FILL: Cell<u64> = const { Cell::new(0) };
        static FREE: Cell<u64> = const { Cell::new(0) };
    }

    pub(crate) fn fill(t0: Instant) {
        FILL.with(|c| c.set(c.get() + t0.elapsed().as_nanos() as u64));
    }

    pub(crate) fn free(t0: Instant) {
        FREE.with(|c| c.set(c.get() + t0.elapsed().as_nanos() as u64));
    }

    /// (наполнение, освобождение) в нс с момента последнего снятия; счётчики обнуляются.
    pub fn take() -> (u64, u64) {
        (FILL.with(|c| c.replace(0)), FREE.with(|c| c.replace(0)))
    }
}

/// Открыть сессию materialize для вложенных билдеров (компоненты).
/// Указатель жив, пока жив `Store` на стеке вызывающего.
pub(crate) fn enter_store(st: &mut Store) -> StoreGuard {
    let prev = CUR_STORE.with(|c| c.replace(std::ptr::from_mut(st)));
    StoreGuard { prev }
}

/// Активна ли materialize-сессия (текущий вызов вложен в component-колбэк).
pub(crate) fn store_active() -> bool {
    CUR_STORE.with(|c| !c.get().is_null())
}

thread_local! {
    /// Store-накопители вложенных materialize-сессий (`ui_add` из
    /// component-колбэка). Ядро регистрирует out-ячейки этих накопителей в
    /// журнале внешней сессии (forma_ui.c:1089) и пишет в них до её конца
    /// (journal_clear/journal_release — forma_ui.c:1141, 1315-1316, 1522),
    /// поэтому накопитель обязан пережить вызов `ui_add`, из которого ушёл.
    /// Самый внешний вызов операции сверяет пользовательские out-цели с
    /// ядерной истиной (`settle_parked_outs`) и дренирует парковку после
    /// возврата ядра.
    static PARKED_STORES: RefCell<Vec<Box<Store>>> = RefCell::new(Vec::new());
}

/// Удержать Store вложенной сессии до конца внешней операции.
pub(crate) fn park_store(st: Store) {
    PARKED_STORES.with(|p| p.borrow_mut().push(Box::new(st)));
}

/// Финальная сверка пользовательских out-целей припаркованных вложенных сессий
/// с ядерной истиной (kernel-ячейка): NULL — ядро зануило ячейку по журналу
/// (граница отказной компоненты forma_ui.c:1141 или отказ внешней сессии
/// :1315-1316/:1409-1410/:1517) — виджет уничтожен откатом, ячейка `None`;
/// живой виджет — `Some` (успех: журнал освобождён, :1335/:1430/:1522).
/// Легально в самом внешнем вызове после возврата ядра и после `bind_widgets`
/// внешней сессии (порядок записи в одну ячейку совпадает с порядком ядра), до
/// снятия парковки: kernel-ячейки ещё живы. Записи идут в порядке парковки —
/// повторный `.out` с той же ячейкой разрешает последняя запись.
pub(crate) fn settle_parked_outs() {
    PARKED_STORES.with(|p| {
        for st in p.borrow_mut().iter_mut() {
            let win = st.win;
            for s in st.nodes_mut() {
                let Some(t) = s.out else { continue };
                unsafe {
                    let cell = *s.cell;
                    *t = if cell.is_null() { None }
                         else { crate::handle::Widget::of(win, cell) };
                }
            }
        }
    });
}

/// Освободить накопленные вложенные Store; легально только в самом внешнем
/// вызове после возврата ядра.
pub(crate) fn drain_parked_stores() {
    PARKED_STORES.with(|p| p.borrow_mut().clear());
}

/// Принять виджет, о котором ядро заявило само (аргумент колбэка): дескриптор
/// строится из ядреного id, повторный вызов для того же виджета даёт равный
/// дескриптор и не накапливает состояние слоя.
pub(crate) unsafe fn adopt_widget(w: *mut f::FormaWidget) -> Widget {
    Widget::of(current_window(), w).unwrap_or_else(Widget::dead)
}

/// Строка C или пустая (null-safe).
pub(crate) fn cstr_or_empty(p: *const std::os::raw::c_char) -> &'static CStr {
    if p.is_null() {
        c""
    } else {
        unsafe { CStr::from_ptr(p) }
    }
}

/// Паника внутри пользовательского колбэка: наружу через C не выпускаем,
/// запоминаем; поднимется как ошибка из `run()`/`build()`.
pub(crate) fn note_panic(e: Box<dyn Any + Send>) {
    let msg = e
        .downcast_ref::<&str>()
        .map(|s| s.to_string())
        .or_else(|| e.downcast_ref::<String>().cloned())
        .unwrap_or_else(|| "panic in user callback".to_string());
    PANICS.with(|p| p.borrow_mut().push(msg));
}

/// Есть ли непро поднятая паника и её сообщение.
pub fn take_panic() -> Option<String> {
    PANICS.with(|p| p.borrow_mut().pop())
}

/// Все накопленные паники в порядке возникновения. Отказной путь обязан
/// снимать флаг целиком: оставшееся сообщение отравило бы следующий вызов,
/// который сам по себе прошёл бы успешно.
pub(crate) fn take_panics() -> Vec<String> {
    PANICS.with(|p| std::mem::take(&mut *p.borrow_mut()))
}

/// Первая из накопленных паник; остальные снимаются. Вернуть их вызывающему
/// некуда, а оставить нельзя: следующий вызов отчитался бы чужой паникой.
pub(crate) fn first_panic() -> Option<String> {
    take_panics().into_iter().next()
}
