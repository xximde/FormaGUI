//! Окно: конфигурация, сборка дерева, цикл, посты задач, подписки.
//!
//! Порядок вызовов повторяет C: `forma_window_create(&cfg)` →
//! `forma_ui_build(win, &root)` → дежурный цикл
//! `while (forma_window_is_open) { if (forma_window_wait_event(t)) forma_window_render(); }`.
//! `run()` — только обёртка над этим циклом: `wait_event`, `render`,
//! `invalidate` и `post` остаются публичными, чтобы цикл можно было собрать
//! самому.
//!
//! Владеющая обёртка: `Drop` вызывает `forma_window_destroy` — но только пока
//! объект ядра жив (запись в таблице окон есть). Единственный случай мёртвой
//! записи у живой обёртки — спутник, чей владелец умер раньше: ядро снимает
//! спутник каскадом, слой снимает его запись тем же `unreg_window`, и обёртка
//! не трогает висячий указатель.

use crate::error::{BuildFailure, FormaError, FormaResult};
use crate::events::{BoxedHandler, Event, FormaEventType};
use crate::font::FormaFont;
use crate::handle::{self, Widget};
use crate::node::{self, Tree};
use crate::value::{FormaBool, FormaColor, FormaRounding, FormaText};
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::{c_void, CString};
use std::vec::Vec;

/// Конфигурация окна — поля `FormaWindowConfig` ядра без сокращений.
///
/// Не заданное поле = zero-init ядра; опциональные доменные поля несут unset
/// внутри своих типов — `FormaText::Unset`, `FormaBool::set`,
/// `FormaColor::set`, `FormaRounding::set` (Р-13) — поэтому `Default`
/// конфигурации соответствует zero-init C-структуры. `width/height` и
/// границы — обычные int ядра, `0` = значение по умолчанию. Значения
/// хранятся как Rust-типы и понижаются до C-дескриптора только в `create()`,
/// поэтому строки (`title`) не могут повиснуть: `FormaText` живёт внутри
/// конфигурации до момента вызова ядра.
#[derive(Default)]
pub struct FormaWindowConfig {
    pub title: FormaText,
    pub width: i32,
    pub height: i32,
    pub min_width: i32,
    pub min_height: i32,
    pub max_width: i32,
    pub max_height: i32,
    pub resizable: FormaBool,
    pub root_color: FormaColor,
    pub transparent: FormaBool,
    pub rounding: FormaRounding,
}

impl FormaWindowConfig {
    pub(crate) fn to_sys(&self) -> f::FormaWindowConfig {
        let mut c = f::FormaWindowConfig::default();
        c.title = self.title.to_sys();
        c.width = self.width;
        c.height = self.height;
        c.min_width = self.min_width;
        c.min_height = self.min_height;
        c.max_width = self.max_width;
        c.max_height = self.max_height;
        c.resizable = self.resizable.to_sys();
        c.root_color = self.root_color.to_sys();
        c.transparent = self.transparent.to_sys();
        c.rounding = self.rounding.to_sys();
        c
    }

    /// Окно без UI-дерева: эквивалент `forma_window_create`. Дальше —
    /// `ui_build` или императивная сборка через `forma_ui_add`.
    pub fn create(self) -> FormaResult<FormaWindow> {
        let c = self.to_sys();
        let win = unsafe { f::forma_window_create(&c) };
        if win.is_null() {
            return Err(FormaError::Create);
        }
        handle::sweep_pending_destroys();
        Ok(FormaWindow {
            win,
            seq: handle::reg_window(win, None),
            tree: None,
            subs: RefCell::new(Vec::new()),
            fonts: RefCell::new(Vec::new()),
            pins: RefCell::new(Vec::new()),
        })
    }
}

/// Живое окно. `Drop` вызывает `forma_window_destroy` и снимает дескрипторы,
/// привязанные к этому окну.
pub struct FormaWindow {
    win: *mut f::FormaWindow,
    /// Номер окна в таблице живых окон слоя: вместе с ядреным id виджета образует
    /// дескриптор и переживает освобождение/повторное использование адреса
    /// `FormaWindow`. Номер владельца нужен спутникам (`from_raw(w, Some(seq))`),
    /// чтобы каскадное снятие записей дошло и до них.
    pub(crate) seq: u64,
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
}

impl FormaWindow {
    /// Сырой указатель окна — единственный внутренний мост в ABI. Публичные
    /// операции его не требуют, а наружу он отдаётся только под
    /// `--features internals` (`forma::raw::window`), чтобы по умолчанию в
    /// сигнатурах слоя не было unchecked-ручек.
    pub(crate) fn raw(&self) -> *mut f::FormaWindow {
        self.win
    }

    /// Указатель живого окна: запись в таблице есть только у окна, ещё не
    /// уничтоженного ядром. Все публичные методы через неё отдают
    /// `Stale`/`false`/`None` для мёртвой обёртки вместо обращения к
    /// освобождённой памяти.
    pub(crate) fn live(&self) -> Option<*mut f::FormaWindow> {
        handle::window_of_seq(self.seq)
    }

    /// Собрать (пересобрать) дерево: `forma_ui_build`. Возвращает корень
    /// (`FormaUIResult.root` ядра) как проверенный дескриптор.
    ///
    /// Порядок освобождения выдержан так: ядро уничтожает старые виджеты
    /// внутри вызова, старые замыкания и payload'ы падают уже после возврата из
    /// него, а transient-хранилище дескрипторов (`Store`) живёт только здесь.
    pub fn ui_build(&mut self, tree: Tree) -> Result<Widget, BuildFailure> {
        let Some(w) = self.live() else {
            return Err(BuildFailure::layer(FormaError::Stale));
        };
        let _g = node::enter(w);
        #[cfg(feature = "internals")]
        let mat_t0 = std::time::Instant::now();
        let (mut st, root) = tree.materialize();
        // Вложенный вызов (из component-колбэка) ядро отклоняет гейтом S07
        // (forma_ui.c:1258, ERR_ROOT_INSTALL) до регистрации ячеек в журнале —
        // накопитель можно освободить сразу; припаркованные сессии внешнего
        // вызова не трогаем — сверку выполнит сам внешний вызов.
        let nested = node::store_active();
        #[cfg(feature = "internals")]
        node::cycle::fill(mat_t0);
        if let Some(e) = st.take_layer_error() {
            // Имя отклонено слоем (резерв/дубликат/занято): ядро не вызывалось,
            // прежнее дерево и его дескрипторы остаются живыми.
            return Err(BuildFailure::layer(e));
        }
        let _sg = node::enter_store(&mut st);
        // Ядро уничтожает прежнее дерево в момент установки нового корня, а отказ
        // создания корня или отказ set_root его не трогает (forma_ui.h:827-839).
        let r = unsafe { f::forma_ui_build(w, &root) };
        if r.error != f::FORMA_UI_OK {
            st.clear_outs();
        }
        // Payload'ы прежнего дерева снимаются здесь: ядро уже отработало сборку и
        // больше на них не ссылается. Сборщик работает по ядреной живости, поэтому
        // вызывается безусловно — при отказе сборки частично созданные виджеты тоже
        // сняты, а живые сохраняются.
        handle::prune();
        // Владение и `root_lost` классифицируются фактическим состоянием
        // ядерного корня, а не кодом отказа: отказ ДО установки (ROOT_KIND/
        // CONFIG_MISSING, гейты кадра и сессии, ERR_CREATE, отказ set_root —
        // forma_ui.c:1252-1289) прежнее дерево не трогает — владелец
        // замыканий обязан остаться; отказ ПОСЛЕ установки снимает оба
        // дерева (замена в set_root до построения детей, forma_ui.h:820-825,
        // откат по captured id, forma_ui.c:1302-1317) и приходит
        // терминальным ROOT_INSTALL даже при потере корня (forma_ui.c:1327).
        let kernel_root_gone = r.error == f::FORMA_UI_OK
            || unsafe { f::forma_window_get_root(w) }.is_null();
        if kernel_root_gone {
            // Само прежнее дерево (владелец замыканий) освобождается при присваивании.
            self.tree = Some(tree);
        } else {
            // Прежнее дерево живо — владелец остаётся; новое ядро не приняло:
            // виджеты не созданы либо корень разрушен при отказе set_root.
            drop(tree);
        }
        if r.error != f::FORMA_UI_OK {
            if kernel_root_gone {
                // Отказ post-install: оба дерева сняты — удержание откаченного
                // Tree оставляло бы жить замыканиям уничтоженных виджетов
                // (утечка payload'ов, тест ownership_lifecycle).
                self.tree = None;
            }
            // Ядро зануило kernel-ячейки по журналу (forma_ui.c:1315-1316):
            // пользовательские ячейки припаркованных сессий сверяются с ядерной
            // истиной; ячейки внешней сессии уже None (clear_outs выше).
            if !nested {
                node::settle_parked_outs();
                node::drain_parked_stores();
            }
            let mut bf = BuildFailure::from_sys_capturing_panic(r);
            bf.root_lost = kernel_root_gone;
            return Err(bf);
        }
        let handles = crate::popup::bind_widgets(w, &st);
        self.tree.as_ref().unwrap().store_handles(handles);
        // Успех: kernel-ячейки живы (журнал освобождён, forma_ui.c:1335), но
        // зануленные на границе отказной компоненты (:1141) припаркованные
        // ячейки видны только здесь — сверка после bind внешней сессии, чтобы
        // порядок записи в ячейку совпадал с порядком ядра.
        if !nested {
            node::settle_parked_outs();
            node::drain_parked_stores();
        }
        if let Some(msg) = node::first_panic() {
            st.clear_outs();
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
        match Widget::of(w, r.root) {
            Some(root) => Ok(root),
            None => Err(BuildFailure::layer(FormaError::Null)),
        }
    }

    /// Обёртка над уже созданным ядром окном (`forma_ui_floatwin`,
    /// `forma_floatwin_create`). `parent` — номер окна-владельца спутника;
    /// для корневых окон `None`.
    pub(crate) fn from_raw(win: *mut f::FormaWindow, parent: Option<u64>) -> Self {
        handle::sweep_pending_destroys();
        Self {
            win,
            seq: handle::reg_window(win, parent),
            tree: None,
            subs: RefCell::new(Vec::new()),
            fonts: RefCell::new(Vec::new()),
            pins: RefCell::new(Vec::new()),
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
    pub fn get_root(&self) -> Option<Widget> {
        let w = self.live()?;
        let r = unsafe { f::forma_window_get_root(w as *const _) };
        Widget::of(w, r)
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
    pub fn find_widget(&self, name: &str) -> Option<Widget> {
        let w = self.live()?;
        let n = CString::new(name).ok()?;
        Widget::of(w, unsafe { f::forma_window_find_widget(w, n.as_ptr()) })
    }

    /// Виджет в фокусе (`forma_window_get_focused`).
    pub fn get_focused(&mut self) -> Option<Widget> {
        let w = self.live()?;
        Widget::of(w, unsafe { f::forma_window_get_focused(w) })
    }

    /// Поиск виджета по ядерному идентификатору (`forma_widget_resolve`,
    /// forma_widget.h:44): id берётся из `Widget::get_id`; NULL от ядра ->
    /// `None` (виджет не существует в этом окне).
    pub fn widget_by_id(&self, id: u64) -> Option<Widget> {
        let w = self.live()?;
        Widget::of(w, unsafe { f::forma_widget_resolve(w, id) })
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
        let Some(w) = self.live() else { return false };
        let _g = node::enter(w);
        let r = unsafe { f::forma_window_wait_event(w, timeout_ms) };
        handle::flush_parked();
        handle::sweep_pending_destroys();
        r
    }

    /// `forma_window_render`. Кадр — точка dispatch: pump → raw-батч →
    /// traversal, поэтому окно привязано к потоку на всё время вызова (см.
    /// `wait_event`), а снятые в колбэках payload'ы освобождаются после выхода
    /// из ядра.
    pub fn render(&mut self) {
        let Some(w) = self.live() else { return };
        let _g = node::enter(w);
        unsafe { f::forma_window_render(w) };
        handle::flush_parked();
        handle::sweep_pending_destroys();
    }

    /// `forma_window_invalidate`: разбудить `wait_event` и пометить кадр.
    pub fn invalidate(&mut self) {
        let Some(w) = self.live() else { return };
        unsafe { f::forma_window_invalidate(w) };
    }

    pub fn is_open(&self) -> bool {
        match self.live() {
            Some(w) => unsafe { f::forma_window_is_open(w as *const _) },
            None => false,
        }
    }

    pub fn request_close(&mut self) {
        let Some(w) = self.live() else { return };
        unsafe { f::forma_window_request_close(w) };
    }

    /// `forma_window_post_with_dtor` с контрактом ядра «выполнить один раз либо
    /// отменить»: тело задачи забирает замыкание из `Option`, деструктор
    /// освобождает коробку — на обоих путях ровно один раз.
    /// `Err(Rejected)` — ядро не приняло задачу (окно уничтожается), замыкание
    /// освобождено, колбэк не придёт. `Err(Stale)` — окно уже уничтожено.
    pub fn post<F>(&self, task: F) -> FormaResult<()>
    where
        F: FnOnce() + 'static,
    {
        let w = self.live().ok_or(FormaError::Stale)?;
        post_task(w, task).then_some(()).ok_or(FormaError::Rejected)
    }

    /// Ручка окна для замыканий обработчиков и отложенных задач. Ручка несёт
    /// ядерный идентификатор окна (Р-4); мёртвая обёртка даёт инертную ручку
    /// (нулевая идентичность не разрешается никогда).
    pub fn handle(&self) -> WindowRef {
        let id = self
            .live()
            .map(|w| unsafe { f::forma_window_get_id(w as *const _) })
            .unwrap_or(0);
        WindowRef { id, _ui_thread: std::marker::PhantomData }
    }

    /// Ядерный `FormaObjectId` окна (`forma_window_get_id`): назначается при
    /// создании, не переиспользуется, не меняется при show/hide и работе UI.
    /// Мёртвая обёртка возвращает `0`: идентичность читается у живого окна,
    /// идентификатор уничтоженного окна не разрешается (`forma::resolve_window`).
    pub fn id(&self) -> u64 {
        match self.live() {
            Some(w) => unsafe { f::forma_window_get_id(w as *const _) },
            None => 0,
        }
    }

    // --- свойства окна ------------------------------------------------------
    //
    // Классификация A9: операции ядра, чей C-`bool` сообщает об отказе,
    // возвращают `FormaResult<()>` (`Err(Rejected)` — отказ ядра при живом
    // окне и проверенных слоем аргументах: платформа снята, окно
    // уничтожается, роль спутника, невалидное значение —
    // forma_window.c). Предикаты (`is_hidden`, `is_open`) и логические
    // результаты остаются `bool`. Мёртвая обёртка — `Err(Stale)`/`false`/`None`.

    pub fn show(&mut self) {
        if let Some(w) = self.live() {
            unsafe { f::forma_window_show(w) };
        }
    }
    pub fn hide(&mut self) {
        if let Some(w) = self.live() {
            unsafe { f::forma_window_hide(w) };
        }
    }
    pub fn is_hidden(&self) -> bool {
        match self.live() {
            Some(w) => unsafe { f::forma_window_is_hidden(w as *const _) },
            None => false,
        }
    }
    pub fn minimize(&mut self) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_minimize(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
    pub fn maximize(&mut self) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_maximize(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
    pub fn restore(&mut self) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_restore(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
    /// `forma_window_get_state`: `None` — ядро вернуло значение вне перечисления
    /// (C допускает произвольный int) либо окно уже уничтожено.
    pub fn get_state(&self) -> Option<crate::gen_enums::FormaWindowState> {
        let w = self.live()?;
        crate::gen_enums::FormaWindowState::from_sys(unsafe { f::forma_window_get_state(w as *const _) })
    }

    /// `Err(BadPath)` — заголовок с внутренним NUL (в C-строку не переводится);
    /// `Err(Rejected)` — отказ ядра (forma_window.c:1700).
    pub fn set_title(&mut self, t: &str) -> FormaResult<()> {
        let c = CString::new(t).map_err(|_| FormaError::BadPath(t.to_string()))?;
        match self.live() {
            Some(w) => unsafe { f::forma_window_set_title(w, c.as_ptr()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// `Err(BadPath)` — путь с внутренним NUL; `Err(Rejected)` — отказ ядра
    /// (роль спутника, forma_window.c:1717).
    pub fn set_icon(&mut self, path: &str) -> FormaResult<()> {
        let c = CString::new(path).map_err(|_| FormaError::BadPath(path.to_string()))?;
        match self.live() {
            Some(w) => unsafe { f::forma_window_set_icon(w, c.as_ptr()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn set_progress_state(&mut self, s: crate::gen_enums::FormaProgressState) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_set_progress_state(w, s.to_sys()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn set_progress_value(&mut self, v: f32) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_set_progress_value(w, v) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn flash(&mut self, op: crate::gen_enums::FormaFlashOperation) -> FormaResult<()> {
        match self.live() {
            Some(w) => unsafe { f::forma_window_flash(w, op.to_sys()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// Шрифт по умолчанию (`forma_window_set_font`). Окно держит клон, поэтому
    /// ресурс не умрёт, пока окно на него ссылается. `None` = NULL = сброс к
    /// системному шрифту (ядро присваивает `window->font = NULL`,
    /// forma_window.c:1407); `&font` проходит напрямую.
    ///
    /// `Err(Rejected)` — отказ ядра: окно уничтожается либо шрифт из другой
    /// share-группы (forma_window.c:1410-1413).
    pub fn set_font<'a>(&mut self, font: impl Into<Option<&'a FormaFont>>) -> FormaResult<()> {
        let font = font.into();
        let Some(w) = self.live() else { return Err(FormaError::Stale) };
        let ok = unsafe { f::forma_window_set_font(w, font.map_or(std::ptr::null_mut(), FormaFont::as_raw)) };
        if ok {
            if let Some(f_) = font {
                self.pin_font(f_);
            }
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }

    /// Текущий шрифт окна (`forma_window_get_font`): дескриптор живого
    /// ресурса из реестра; `None` = окно использует системный шрифт, ресурс,
    /// чей последний Rust-владелец уже упал, либо окно уже уничтожено.
    pub fn get_font(&self) -> Option<FormaFont> {
        let w = self.live()?;
        let p = unsafe { f::forma_window_get_font(w as *const _) };
        FormaFont::from_raw(p)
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
    /// Отказ ядра (widget-level тип на окне, окно уничтожается, OOM) → `Err`.
    pub fn on<F>(&mut self, ty: FormaEventType, cb: F) -> FormaResult<u64>
    where
        F: for<'e> FnMut(Event<'e>) + 'static,
    {
        let w = self.live().ok_or(FormaError::Stale)?;
        // Двойная коробка: адрес внутренней уходит в C и не меняется.
        let mut b: Box<BoxedHandler> = Box::new(Box::new(cb));
        let p: *mut c_void = std::ptr::from_mut::<BoxedHandler>(&mut *b).cast();
        let id = unsafe { f::forma_window_on(w, ty.to_sys(), Some(crate::handler::tr_event), p) };
        if id == 0 {
            return Err(FormaError::Event);
        }
        self.subs.borrow_mut().push((id, b));
        Ok(id)
    }

    /// `forma_window_off`: снятие подписки и освобождение payload'а.
    pub fn off(&mut self, id: u64) -> bool {
        let Some(w) = self.live() else { return false };
        let ok = unsafe { f::forma_window_off(w, id) };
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
        // Объект ядра жив, пока запись в таблице есть. Смерть владельца
        // спутника сняла запись спутника каскадом (`unreg_window`) и уже
        // уничтожила его ядром: второй destroy и повторное освобождение
        // ресурсов были бы UB, поэтому мёртвая обёртка только падает.
        if handle::window_of_seq(self.seq).is_some() {
            // Ресурсы окна (шрифты/изображения) помечаются мёртвыми ДО
            // `forma_window_destroy`: ядро освобождает их безусловно в
            // `forma_image_destroy_all`/`forma_font_destroy_all`
            // (forma_window.c:287-288), и прежняя версия слоя после этого
            // уничтожала уже освобождённые ресурсы из `Raw::drop` клонов —
            // включая клоны, закреплённые за самим окном (`fonts`).
            crate::image::sweep_window(self.win);
            crate::font::sweep_window(self.win);
            // Номер окна снимается ДО `forma_window_destroy`: вместе с ним
            // освобождаются payload'ы его виджетов (и каскадно — спутников),
            // а разбор таблицы живых окон больше не обращается к
            // уничтоженному дереву.
            // Ядерный id снимается ДО destroy (после немедленного teardown
            // указатель мёртв). Если id после вызова продолжает разрешаться,
            // ядро отложило teardown (кадр группы в полёте,
            // forma_window.c:725-737): довершение — `sweep_pending_destroys`
            // при следующем входе слоя.
            let id = unsafe { f::forma_window_get_id(self.win) };
            handle::unreg_window(self.seq);
            unsafe { f::forma_window_destroy(self.win) };
            if !unsafe { f::forma_window_resolve(id) }.is_null() {
                handle::note_pending_destroy(id, self.win);
            }
        }
        self.subs.borrow_mut().clear();
        self.pins.borrow_mut().clear();
        self.tree = None;
        // Припаркованные в последнем кадре коробки освобождаются здесь, иначе
        // остались бы висеть до следующего окна на этом потоке.
        handle::flush_parked();
        handle::sweep_pending_destroys();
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
/// `forma_ui.c:1255`). Ручка — ядерный идентификатор окна (Р-4: единая
/// идентичность с ядром, `FormaObjectId`), а не указатель: после уничтожения
/// окна идентификатор перестаёт разрешаться (`forma_window_resolve`), любая
/// операция даёт `false`/`None`/`Err(Stale)`, а не обращение к освобождённой
/// памяти; переиспользование адреса новым окном идентичность не подменяет —
/// новое окно получает собственный идентификатор.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct WindowRef {
    id: u64,
    _ui_thread: std::marker::PhantomData<*mut ()>,
}

impl WindowRef {
    fn win(&self) -> Option<*mut f::FormaWindow> {
        if self.id == 0 {
            return None;
        }
        let w = unsafe { f::forma_window_resolve(self.id) };
        (!w.is_null()).then_some(w)
    }

    fn with_win(&self) -> FormaResult<*mut f::FormaWindow> {
        self.win().ok_or(FormaError::Stale)
    }

    /// Ядерный `FormaObjectId` окна: единая идентичность с ядром,
    /// не переиспользуется. Мёртвое окно даёт `0` — идентичность читается
    /// только у живого окна.
    pub fn id(&self) -> u64 {
        self.id
    }

    /// Жива ли панель с этим ядерным id в этом окне (`forma_popup_resolve`):
    /// закрытая панель разрешается, уничтоженная и чужая (созданная в другом
    /// окне) — нет.
    pub fn popup_alive(&self, id: u64) -> bool {
        match self.win() {
            Some(w) if id != 0 => !unsafe { f::forma_popup_resolve(w, id) }.is_null(),
            _ => false,
        }
    }

    /// Окно живёт в слое и открыто в ядре.
    pub fn is_open(&self) -> bool {
        match self.win() {
            Some(w) => unsafe { f::forma_window_is_open(w as *const _) },
            None => false,
        }
    }

    /// `forma_window_invalidate`. `Err(Stale)` — окно уничтожено.
    pub fn invalidate(&self) -> FormaResult<()> {
        let w = self.with_win()?;
        unsafe { f::forma_window_invalidate(w) };
        Ok(())
    }

    /// `forma_window_request_close`: закрытие из собственного обработчика
    /// законно, фактическое освобождение — на выходе из кадра.
    /// `Err(Stale)` — окно уничтожено.
    pub fn request_close(&self) -> FormaResult<()> {
        let w = self.with_win()?;
        unsafe { f::forma_window_request_close(w) };
        Ok(())
    }

    /// `forma_window_post` с тем же контрактом «исполнить один раз либо
    /// отменить». `Err(Stale)` — окно уничтожено; `Err(Rejected)` — ядро не
    /// приняло задачу.
    pub fn post<F>(&self, task: F) -> FormaResult<()>
    where
        F: FnOnce() + 'static,
    {
        let w = self.with_win()?;
        post_task(w, task).then_some(()).ok_or(FormaError::Rejected)
    }

    /// `forma_window_find_widget` в этом окне.
    pub fn find_widget(&self, name: &str) -> Option<Widget> {
        let win = self.win()?;
        let n = CString::new(name).ok()?;
        Widget::of(win, unsafe { f::forma_window_find_widget(win, n.as_ptr()) })
    }
}

/// `forma_window_resolve` (Р-4): разрешает ядерный идентификатор окна в
/// не владеющую ручку. `None` — идентификатор `0`, окно не живо либо создано
/// вне слоя (ручка обязана оставаться в управляемых мирах слоя); после
/// уничтожения окна идентификатор не разрешается, а переиспользование адреса
/// новым окном идентичность не подменяет.
pub fn resolve_window(id: u64) -> Option<WindowRef> {
    if id == 0 {
        return None;
    }
    let w = unsafe { f::forma_window_resolve(id) };
    if w.is_null() {
        return None;
    }
    handle::win_seq_of(w)?;
    Some(WindowRef { id, _ui_thread: std::marker::PhantomData })
}

unsafe extern "C" fn tr_task(w: *mut f::FormaWindow, ud: *mut c_void) {
    if ud.is_null() {
        return;
    }
    // Задачи разгружает то окно, чей кадр их исполняет (каскад спутников тоже):
    // привязка обязательна, иначе `ui_add`/поиск внутри задачи работают с чужим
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
