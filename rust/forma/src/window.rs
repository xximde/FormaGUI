//! Окно: конфигурация, сборка дерева, цикл, посты задач, подписки.
//!
//! Порядок вызовов повторяет C: `forma_window_create(&cfg)` →
//! `forma_ui_build(win, &root)` → дежурный цикл
//! `while (forma_window_is_open) { if (forma_window_wait_event(t)) forma_window_render(); }`.
//! `run()` — только обёртка над этим циклом: `wait_event`, `render`,
//! `invalidate` и `post` остаются публичными, чтобы цикл можно было собрать
//! самому.

use crate::error::{BuildFailure, FormaError, FormaResult};
use crate::events::{BoxedHandler, Event, FormaEventType};
use crate::font::FormaFont;
use crate::handle::{self, Widget};
use crate::node::{self, Tree};
use crate::value::{FormaColor, FormaText};
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::{c_void, CString};
use std::vec::Vec;

/// Конфигурация окна — поля `FormaWindowConfig` без сокращений.
///
/// Значения хранятся как Rust-типы и понижаются до C-дескриптора только в
/// `create()`/`build()`, поэтому строки (`title`) не могут повиснуть:
/// `FormaText` живёт внутри конфигурации до момента вызова ядра.
#[derive(Default)]
pub struct FormaWindowConfig {
    title: Option<FormaText>,
    width: i32,
    height: i32,
    min_width: i32,
    min_height: i32,
    max_width: i32,
    max_height: i32,
    resizable: Option<bool>,
    root_color: Option<FormaColor>,
    transparent: Option<bool>,
    rounding: Option<f32>,
}

impl FormaWindowConfig {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn title(mut self, v: impl Into<FormaText>) -> Self { self.title = Some(v.into()); self }
    pub fn width(mut self, v: i32) -> Self { self.width = v; self }
    pub fn height(mut self, v: i32) -> Self { self.height = v; self }
    pub fn min_width(mut self, v: i32) -> Self { self.min_width = v; self }
    pub fn min_height(mut self, v: i32) -> Self { self.min_height = v; self }
    pub fn max_width(mut self, v: i32) -> Self { self.max_width = v; self }
    pub fn max_height(mut self, v: i32) -> Self { self.max_height = v; self }
    pub fn resizable(mut self, v: bool) -> Self { self.resizable = Some(v); self }
    pub fn root_color(mut self, v: impl Into<FormaColor>) -> Self { self.root_color = Some(v.into()); self }
    pub fn transparent(mut self, v: bool) -> Self { self.transparent = Some(v); self }
    pub fn rounding(mut self, v: f32) -> Self { self.rounding = Some(v); self }

    pub(crate) fn to_sys(&self) -> f::FormaWindowConfig {
        let mut c = f::FormaWindowConfig::default();
        c.width = self.width;
        c.height = self.height;
        c.min_width = self.min_width;
        c.min_height = self.min_height;
        c.max_width = self.max_width;
        c.max_height = self.max_height;
        if let Some(t) = &self.title {
            c.title = t.to_sys();
        }
        if let Some(v) = self.resizable {
            c.resizable = f::FormaBool { value: v, set: true };
        }
        if let Some(v) = self.root_color {
            c.root_color = v.to_sys();
        }
        if let Some(v) = self.transparent {
            c.transparent = f::FormaBool { value: v, set: true };
        }
        if let Some(v) = self.rounding {
            c.rounding = f::FormaRounding { value: v, set: true };
        }
        c
    }

    /// Окно без UI-дерева: эквивалент `forma_window_create`. Дальше —
    /// `set_ui`/`build` или императивная сборка через `forma_ui_add`.
    pub fn create(self) -> FormaResult<FormaWindow> {
        let c = self.to_sys();
        let win = unsafe { f::forma_window_create(&c) };
        if win.is_null() {
            return Err(FormaError::Create);
        }
        Ok(FormaWindow {
            win,
            seq: handle::reg_window(win),
            tree: None,
            subs: RefCell::new(Vec::new()),
            fonts: RefCell::new(Vec::new()),
            pins: RefCell::new(Vec::new()),
            sats: Vec::new(),
            popups: Vec::new(),
            next_vassal: 1,
        })
    }

    /// Создать окно и сразу собрать в нём дерево. То, во что понижается
    /// `ui! { FormaWindow[...] { ... } }`.
    pub fn build(self, tree: Tree) -> Result<FormaWindow, BuildFailure> {
        let mut win = self.create()?;
        win.set_ui(tree)?;
        Ok(win)
    }
}

/// Живое окно. `Drop` вызывает `forma_window_destroy` и снимает дескрипторы,
/// привязанные к этому окну.
pub struct FormaWindow {
    win: *mut f::FormaWindow,
    /// Номер окна в таблице живых окон слоя: вместе с ядреным id виджета образует
    /// дескриптор и переживает освобождение/повторное использование адреса
    /// `FormaWindow`.
    seq: u64,
    tree: Option<Tree>,
    /// Подписки окна (`forma_window_on`): переживают пересборку дерева,
    /// поэтому закреплены за окном, а не за `Tree`.
    subs: RefCell<Vec<(u64, Box<BoxedHandler>)>>,
    /// Шрифты, переданные окну как дефолтный: ядро ссылается на ресурс, поэтому
    /// клон `Arc` обязан жить дольше окна.
    fonts: RefCell<Vec<FormaFont>>,
    /// Одноразовые payload'ы асинхронных операций окна (нативный диалог):
    /// освобождаются уничтожением окна, даже если колбэк не пришёл.
    pins: RefCell<Vec<Box<dyn std::any::Any>>>,
    /// Спутники (`forma_floatwin_create`/`forma_ui_floatwin`). Владельцем
    /// спутников является окно и в ядре (forma_floatwin.h:23-25), и здесь:
    /// `Drop` уничтожает их до своего `forma_window_destroy`, поэтому порядок
    /// «спутник раньше владельца» держится конструкцией, а не дисциплиной
    /// пользователя, и двойного освобождения не бывает.
    pub(crate) sats: Vec<(u64, FormaWindow)>,
    /// Панели попапов. Ядро снимает их вместе с окном
    /// (`forma_window.c:279` — `while (window->popups_head) forma_popup_destroy`),
    /// поэтому владение тоже у окна: наружу выходят id и короткие
    /// заимствования, а не владеющая обёртка на всё время открытия панели.
    pub(crate) popups: Vec<(u64, crate::popup::FormaPopup)>,
    /// Счётчик id спутников/панелей этого окна. Локален окну и монотонен,
    /// поэтому адрес переиспользованного окна не может выдать прежний id.
    pub(crate) next_vassal: u64,
}

impl FormaWindow {
    /// Сырой указатель окна — единственный внутренний мост в ABI. Публичные
    /// операции его не требуют, а наружу он отдаётся только под
    /// `--features internals` (`forma::raw::window`), чтобы по умолчанию в
    /// сигнатурах слоя не было unchecked-ручек.
    pub(crate) fn raw(&self) -> *mut f::FormaWindow {
        self.win
    }

    /// Собрать (пересобрать) дерево: `forma_ui_build`.
    ///
    /// Порядок освобождения выдержан так: ядро уничтожает старые виджеты
    /// внутри вызова, старые замыкания и payload'ы падают уже после возврата из
    /// него, а transient-хранилище дескрипторов (`Store`) живёт только здесь.
    pub fn set_ui(&mut self, tree: Tree) -> Result<(), BuildFailure> {
        let _g = node::enter(self.win);
        #[cfg(feature = "internals")]
        let mat_t0 = std::time::Instant::now();
        let (mut st, root) = tree.materialize();
        #[cfg(feature = "internals")]
        node::cycle::fill(mat_t0);
        if let Some(e) = st.take_name_error() {
            // Имя отклонено слоем (резерв/дубликат/занято): ядро не вызывалось,
            // прежнее дерево и его дескрипторы остаются живыми.
            return Err(BuildFailure::layer(e));
        }
        let _sg = node::enter_store(&mut st);
        // Ядро уничтожает прежнее дерево в момент установки нового корня, а отказ
        // создания корня или отказ set_root его не трогает (forma_ui.h:827-839).
        let r = unsafe { f::forma_ui_build(self.win, &root) };
        // Payload'ы прежнего дерева снимаются здесь: ядро уже отработало сборку и
        // больше на них не ссылается. Сборщик работает по ядреной живости, поэтому
        // вызывается безусловно — при отказе сборки частично созданные виджеты тоже
        // сняты, а живые сохраняются. Прежде тут стоял `bump_epoch` по признаку
        // «корень заменён»: два обращения к ядру и снимок всего поколения
        // дескрипторов, включая ветки попапов.
        handle::prune();
        // Само прежнее дерево (владелец замыканий) освобождается при присваивании.
        self.tree = Some(tree);
        if r.error != f::FORMA_UI_OK {
            return Err(BuildFailure::from_sys_capturing_panic(r));
        }
        let handles = crate::popup::bind_widgets(self.win, &st);
        self.tree.as_ref().unwrap().store_handles(handles);
        if let Some(msg) = node::first_panic() {
            return Err(BuildFailure::panicked(msg));
        }
        // Разрушение накопителя — завершающая фаза того же вызова; вынесена в
        // явный `drop` только под `internals`, чтобы её время измерить отдельно.
        #[cfg(feature = "internals")]
        {
            drop(_sg);
            let free_t0 = std::time::Instant::now();
            drop(st);
            node::cycle::free(free_t0);
        }
        Ok(())
    }

    /// Обёртка над уже созданным ядром окном (`forma_ui_floatwin`).
    pub(crate) fn from_raw(win: *mut f::FormaWindow) -> Self {
        Self {
            win,
            seq: handle::reg_window(win),
            tree: None,
            subs: RefCell::new(Vec::new()),
            fonts: RefCell::new(Vec::new()),
            pins: RefCell::new(Vec::new()),
            sats: Vec::new(),
            popups: Vec::new(),
            next_vassal: 1,
        }
    }

    pub(crate) fn attach_tree(&mut self, tree: Tree, handles: Vec<Widget>) {
        tree.store_handles(handles);
        self.tree = Some(tree);
    }

    /// Текущее дерево (для повторной пересборки тем же объектом).
    pub fn tree(&self) -> Option<&Tree> {
        self.tree.as_ref()
    }

    /// Корень UI-дерева (`forma_window_get_root`) как проверенный дескриптор.
    pub fn root(&self) -> Option<Widget> {
        let r = unsafe { f::forma_window_get_root(self.win as *const _) };
        Widget::of(self.win, r)
    }

    /// Дескрипторы последней успешной сборки в порядке обхода — эквивалент
    /// заполнения `.out` в C. Нужен деревьям без имён и проверкам живости.
    pub fn widgets(&self) -> Vec<Widget> {
        self.tree.as_ref().map(|t| t.handles()).unwrap_or_default()
    }

    /// Поиск по имени (`forma_window_find_widget`) — тот же путь, которым SDK
    /// проверяет живость дескрипторов. Каждый вызов выдаёт новый дескриптор
    /// того же ядреного id: дескрипторы — значения `(окно, id)`, слой для них
    /// ничего не аллоцирует.
    pub fn widget(&mut self, name: &str) -> Option<Widget> {
        let n = CString::new(name).ok()?;
        let w = unsafe { f::forma_window_find_widget(self.win, n.as_ptr()) };
        Widget::of(self.win, w)
    }

    /// Виджет в фокусе (`forma_window_get_focused`).
    pub fn focused(&mut self) -> Option<Widget> {
        let w = unsafe { f::forma_window_get_focused(self.win) };
        Widget::of(self.win, w)
    }

    // --- цикл ---------------------------------------------------------------

    /// Дежурный цикл: `wait_event(FOREVER)` + `render`, пока окно открыто.
    /// Паника пользовательского обработчика превращается в `FormaError::Panicked`
    ///.
    pub fn run(&mut self) -> FormaResult<()> {
        while self.is_open() {
            let need = unsafe { f::forma_window_wait_event(self.win, f::FORMA_WINDOW_WAIT_FOREVER) };
            if let Some(msg) = node::first_panic() {
                return Err(FormaError::Panicked(msg));
            }
            if !self.is_open() {
                break;
            }
            if need {
                self.render();
                if let Some(msg) = node::first_panic() {
                    return Err(FormaError::Panicked(msg));
                }
            }
        }
        Ok(())
    }

    /// `forma_window_wait_event`: true — нужен кадр. Ручной контроль сохранён.
    ///
    /// Привязка окна к потоку нужна, чтобы трамплины, вызванные изнутри (очередь
    /// `post` разгружается и в ожидании тоже), отдавали замыканиям живые
    /// дескрипторы, а не заглушки.
    pub fn wait_event(&mut self, timeout_ms: u32) -> bool {
        let _g = node::enter(self.win);
        let r = unsafe { f::forma_window_wait_event(self.win, timeout_ms) };
        handle::flush_parked();
        r
    }

    /// `forma_window_render`. Кадр — точка dispatch: pump → raw-батч →
    /// traversal, поэтому окно привязано к потоку на всё время вызова (см.
    /// `wait_event`), а снятые в колбэках payload'ы освобождаются после выхода
    /// из ядра.
    pub fn render(&mut self) {
        let _g = node::enter(self.win);
        unsafe { f::forma_window_render(self.win) };
        handle::flush_parked();
    }

    /// `forma_window_invalidate`: разбудить `wait_event` и пометить кадр.
    pub fn invalidate(&mut self) {
        unsafe { f::forma_window_invalidate(self.win) };
    }

    pub fn is_open(&self) -> bool {
        unsafe { f::forma_window_is_open(self.win as *const _) }
    }

    pub fn request_close(&mut self) {
        unsafe { f::forma_window_request_close(self.win) };
    }

    /// `forma_window_post_with_dtor` с контрактом ядра «выполнить один раз либо
    /// отменить»: тело задачи забирает замыкание из `Option`, деструктор
    /// освобождает коробку — на обоих путях ровно один раз.
    pub fn post<F>(&self, task: F) -> bool
    where
        F: FnOnce() + 'static,
    {
        post_task(self.win, task)
    }

    /// Ручка окна для замыканий обработчиков и отложенных задач.
    pub fn handle(&self) -> WindowRef {
        WindowRef { seq: self.seq, _ui_thread: std::marker::PhantomData }
    }

    // --- свойства окна ------------------------------------------------------

    pub fn show(&mut self) { unsafe { f::forma_window_show(self.win) }; }
    pub fn hide(&mut self) { unsafe { f::forma_window_hide(self.win) }; }
    pub fn is_hidden(&self) -> bool { unsafe { f::forma_window_is_hidden(self.win as *const _) } }
    pub fn minimize(&mut self) -> bool { unsafe { f::forma_window_minimize(self.win) } }
    pub fn maximize(&mut self) -> bool { unsafe { f::forma_window_maximize(self.win) } }
    pub fn restore(&mut self) -> bool { unsafe { f::forma_window_restore(self.win) } }
    /// `forma_window_get_state`: `None` — ядро вернуло значение вне перечисления
    /// (C допускает произвольный int), а не «ошибка запроса».
    pub fn state(&self) -> Option<crate::gen_enums::FormaWindowState> {
        crate::gen_enums::FormaWindowState::from_sys(unsafe { f::forma_window_get_state(self.win as *const _) })
    }

    pub fn set_title(&mut self, t: &str) -> bool {
        match CString::new(t) {
            Ok(c) => unsafe { f::forma_window_set_title(self.win, c.as_ptr()) },
            Err(_) => false,
        }
    }

    pub fn set_icon(&mut self, path: &str) -> bool {
        match CString::new(path) {
            Ok(c) => unsafe { f::forma_window_set_icon(self.win, c.as_ptr()) },
            Err(_) => false,
        }
    }

    pub fn set_progress_state(&mut self, s: crate::gen_enums::FormaProgressState) -> bool {
        unsafe { f::forma_window_set_progress_state(self.win, s.to_sys()) }
    }

    pub fn set_progress_value(&mut self, v: f32) -> bool {
        unsafe { f::forma_window_set_progress_value(self.win, v) }
    }

    pub fn flash(&mut self, op: crate::gen_enums::FormaFlashOperation) -> bool {
        unsafe { f::forma_window_flash(self.win, op.to_sys()) }
    }

    /// Шрифт по умолчанию (`forma_window_set_font`). Окно держит клон, поэтому
    /// ресурс не умрёт, пока окно на него ссылается.
    pub fn set_font(&mut self, font: &FormaFont) -> bool {
        let ok = unsafe { f::forma_window_set_font(self.win, font.as_raw()) };
        if ok {
            self.pin_font(font);
        }
        ok
    }

    /// Закрепить payload за окном: адрес кучи стабилен, поэтому он же уходит в
    /// C как `userdata`; снятие — уничтожение окна.
    pub(crate) fn pin(&self, v: impl std::any::Any + 'static) {
        self.pins.borrow_mut().push(Box::new(v));
    }

    /// Удержать клон ресурса-шрифта до конца жизни окна: ядро хранит указатель,
    /// поэтому Rust обязан гарантировать, что объект живее ссылки на него.
    pub(crate) fn pin_font(&self, font: &FormaFont) {
        self.fonts.borrow_mut().push(font.clone());
    }

    /// Указатель на шрифт окна наружу не отдаётся: пережить окно он не
    /// может, а живость ресурса проверяется `has_own_font`/`font_is`.

    // --- подписки окна ------------------------------------------------------

    /// `forma_window_on`: событие уровня окна (ввод, состояние, drop).
    /// id == 0 — ядро отказало в подписке.
    pub fn on<F>(&mut self, ty: FormaEventType, cb: F) -> u64
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        // Двойная коробка: адрес внутренней уходит в C и не меняется.
        let mut b: Box<BoxedHandler> = Box::new(Box::new(cb));
        let p: *mut c_void = std::ptr::from_mut::<BoxedHandler>(&mut *b).cast();
        let id = unsafe { f::forma_window_on(self.win, ty.to_sys(), Some(crate::handler::tr_event), p) };
        if id == 0 {
            return 0;
        }
        self.subs.borrow_mut().push((id, b));
        id
    }

    /// `forma_window_off`: снятие подписки и освобождение payload'а.
    pub fn off(&mut self, id: u64) -> bool {
        let ok = unsafe { f::forma_window_off(self.win, id) };
        if ok {
            let mut s = self.subs.borrow_mut();
            if let Some(i) = s.iter().position(|(x, _)| *x == id) {
                // Явный drop: payload — boxed `FnMut`, а он `#[must_use]`.
                drop(s.remove(i));
            }
        }
        ok
    }

    /// Сколько подписок окна живёт — метрика для доказательства освобождения.
    pub fn subscription_count(&self) -> usize {
        self.subs.borrow().len()
    }
}

impl Drop for FormaWindow {
    fn drop(&mut self) {
        // Спутники и панели умирают до владельца: ядро сделало бы это само
        // (`forma_window.c:261, 279`), но освобождать их после
        // `forma_window_destroy` было бы двойным удалением, а держать их
        // указатели живыми после смерти окна — висячими.
        self.popups.clear();
        drop(std::mem::take(&mut self.sats));
        // Номер окна снимается ДО `forma_window_destroy`: вместе с ним освобождаются
        // payload'ы его виджетов, а разбор таблицы живых окон больше не обращается к
        // уничтоженному дереву.
        handle::unreg_window(self.seq);
        unsafe { f::forma_window_destroy(self.win) };
        self.subs.borrow_mut().clear();
        self.pins.borrow_mut().clear();
        self.tree = None;
        // Припаркованные в последнем кадре коробки освобождаются здесь, иначе
        // остались бы висеть до следующего окна на этом потоке.
        handle::flush_parked();
    }
}

type Task = Option<Box<dyn FnOnce()>>;

fn post_task<F: FnOnce() + 'static>(win: *mut f::FormaWindow, task: F) -> bool {
    let b: Box<Task> = Box::new(Some(Box::new(task)));
    let p: *mut c_void = Box::into_raw(b).cast();
    let ok = unsafe { f::forma_window_post_with_dtor(win, Some(tr_task), Some(tr_task_dtor), p) };
    if !ok {
        unsafe { drop(Box::from_raw(p as *mut Task)) };
    }
    ok
}

/// Ручка окна, доступная там, где сам `FormaWindow` уже заимствован кадром.
///
/// Обработчик события не может позвать method окна через `&mut self` (кадр
/// держит заимствование), а ядро из dispatch-фазы разрешает ровно эти действия:
/// пометить кадр, поставить задачу на drain-фазу и запросить закрытие
/// (`forma_window.h:120-140`; перестроение дерева в самом кадре отклоняется —
/// `forma_ui.c:1255`). Ручка — номер окна в живой таблице слоя, а не указатель:
/// после уничтожения окна любая операция даёт `false`/`None`, а не обращение к
/// освобождённой памяти; переиспользование адреса новым окном исключено
/// монотонностью номера.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct WindowRef {
    seq: u64,
    _ui_thread: std::marker::PhantomData<*mut ()>,
}

impl WindowRef {
    fn win(&self) -> Option<*mut f::FormaWindow> {
        handle::window_of_seq(self.seq)
    }

    /// Окно живёт в слое и открыто в ядре.
    pub fn is_open(&self) -> bool {
        match self.win() {
            Some(w) => unsafe { f::forma_window_is_open(w as *const _) },
            None => false,
        }
    }

    /// `forma_window_invalidate`.
    pub fn invalidate(&self) -> bool {
        match self.win() {
            Some(w) => {
                unsafe { f::forma_window_invalidate(w) };
                true
            }
            None => false,
        }
    }

    /// `forma_window_request_close`: закрытие из собственного обработчика
    /// законно, фактическое освобождение — на выходе из кадра.
    pub fn request_close(&self) -> bool {
        match self.win() {
            Some(w) => {
                unsafe { f::forma_window_request_close(w) };
                true
            }
            None => false,
        }
    }

    /// `forma_window_post` с тем же контрактом «исполнить один раз либо отменить».
    pub fn post<F>(&self, task: F) -> bool
    where
        F: FnOnce() + 'static,
    {
        match self.win() {
            Some(w) => post_task(w, task),
            None => false,
        }
    }

    /// `forma_window_find_widget` в этом окне.
    pub fn find(&self, name: &str) -> Option<Widget> {
        let win = self.win()?;
        let n = CString::new(name).ok()?;
        Widget::of(win, unsafe { f::forma_window_find_widget(win, n.as_ptr()) })
    }
}

unsafe extern "C" fn tr_task(w: *mut f::FormaWindow, ud: *mut c_void) {
    if ud.is_null() {
        return;
    }
    // Задачи разгружает то окно, чей кадр их исполняет (каскад спутников тоже):
    // привязка обязательна, иначе `add_ui`/поиск внутри задачи работают с чужим
    // или нулевым контекстом окна.
    let _g = node::enter(w);
    // Тело забирает замыкание из `Option`: деструктор потом освобождает только
    // коробку. Повторный вызов тела невозможен (FnOnce).
    let t = unsafe { &mut *(ud as *mut Task) };
    if let Some(f) = t.take() {
        let _d = crate::handle::dispatch_enter();
        let r = std::panic::catch_unwind(std::panic::AssertUnwindSafe(f));
        if r.is_err() {
            node::note_panic(Box::new("panic in posted task"));
        }
    }
}

unsafe extern "C" fn tr_task_dtor(ud: *mut c_void) {
    if ud.is_null() {
        return;
    }
    drop(unsafe { Box::from_raw(ud as *mut Task) });
}
