//! Проверенные дескрипторы: публичный API не отдаёт непроверенных
//! handles — каждый `Widget`/`Popup` перед использованием резолвится ядром.
//!
//! Схема V3: идентичность виджету даёт само ядро, слой не
//! дублирует её.
//!  * `Widget` — пара (`win_seq`, `id`), где `id` — ядреный `FormaObjectId`
//!    (`forma_widget_get_id`), а `win_seq` — номер живого окна в таблице окон;
//!  * живость проверяет ядро: `forma_widget_resolve(window, id)` возвращает
//!    указатель ровно тогда, когда объект зарегистрирован в дереве этого окна и
//!    не снят. Контракт совпадает с `forma_window_find_widget`
//!    (`forma_window.c:1308-1319`): `tree_find && !pending_delete`, но НЕ
//!    `forma_window_widget_valid` (`forma_window.c:841-846`), которая требует
//!    видимости и отвергала бы detached-виджет;
//!  * реестра дескрипторов, имён-ключей живости, поколений дерева, пересъёмки
//!    живости и поиска по указателю нет: ядро выдаёт id монотонно и не
//!    переиспользует их после уничтожения (`forma.c:159-171`), поэтому ложной
//!    живости «адрес освободили — новый виджет получил тот же id» не существует,
//!    а `name` остаётся тем, чем её задумало ядро — пользовательским именем для
//!    поиска, а не внутренним ключом SDK;
//!  * таблица живых окон нужна затем, чтобы переиспользование адреса
//!    `FormaWindow` не оживило дескрипторы прежнего окна: при уничтожении номер
//!    снимается, новое окно на том же адресе получает новый, и его дерево не
//!    содержит старых id.
//!
//! В слое остаётся только то, чего ядро не даёт:
//!  * sparse-таблица payload'ов (замыкания обработчиков, коробки подписок,
//!    клонированные ресурсы) — ключ `id`, а не `u64`, выданный слоем; запись
//!    создаётся лениво при первом `pin`, поэтому виджеты без поведения вообще
//!    ничего в слое не занимают;
//! * слойная идентичность панелей: у `FormaPopup` нет `FormaObject`
//!   (`src/core/components/popup/forma_popup_internal.h:17-20`), поэтому номер
//!   панели выдаёт слой, а живость = наличие записи в таблице панелей.
//!
//! Состояние — thread-local. Runtime FormaGUI однопоточен по контракту: ядро
//! проверяет поток-владелец (`forma.c:112-116`) и чужому потоку отвечает
//! `FORMA_UI_ERR_THREAD`, поэтому состояние дескрипторов привязано к UI-потоку
//! и не требует атомики/мьютексов. Всего в слое семь thread-local состояний
//! (`handle.rs` — таблица, глубина dispatch и парк payload'ов, `node.rs:269,270,298`,
//! `clipboard.rs:145`).

use forma_sys as f;
use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::ffi::{CStr, CString};
use std::marker::PhantomData;

// --- освобождение payload'ов вне стека ядра --------------------------------
//
// Ядро копирует запись подписки перед вызовом (`forma_event.c:410-421`) и
// перепроверяет живость цели после него, поэтому колбэк может уничтожить
// собственный виджет. Но тело колбэка в момент вызова живёт в коробке, а
// `prune`/`unpin` сняли бы её прямо из-под исполняемого кода (и из-под
// ещё не вызванных подписчиков этого же батча). Значит payload, снятый во
// время dispatch, паркуется и освобождается на выходе из кадра, когда стека
// ядра под ним уже нет.

thread_local! {
    /// Глубина входов в пользовательский код из ядра (`handler::guard`,
    /// `events::tr_decl`). Ноль — мы не внутри колбэка, освобождать можно сразу.
    static DISPATCH: Cell<u32> = const { Cell::new(0) };
    /// Снятые во время dispatch коробки: держим до конца кадра.
    static PARKED: RefCell<Vec<Box<dyn std::any::Any>>> = const { RefCell::new(Vec::new()) };
}

/// Держать dispatch-глубину повышенной на время вызова пользовательского кода.
pub(crate) struct DispatchGuard;

impl Drop for DispatchGuard {
    fn drop(&mut self) {
        DISPATCH.with(|d| d.set(d.get() - 1));
    }
}

/// Отметить вход из ядра в замыкание слоя.
pub(crate) fn dispatch_enter() -> DispatchGuard {
    DISPATCH.with(|d| d.set(d.get() + 1));
    DispatchGuard
}

/// Освободить снятое состояние: сразу, если ядро над нами не стоит, иначе — в
/// парк до конца кадра.
pub(crate) fn release<T: std::any::Any>(v: T) {
    if DISPATCH.with(|d| d.get()) == 0 {
        drop(v);
        return;
    }
    PARKED.with(|p| p.borrow_mut().push(Box::new(v)));
}

/// Сброс парка. Точки вызова — выходы из ядра (`FormaWindow::render`,
/// `wait_event`, `Drop` окна): там стека диспетчера уже нет.
pub(crate) fn flush_parked() {
    while let Some(b) = PARKED.with(|p| p.borrow_mut().pop()) {
        drop(b);
    }
}

/// Поведенческое состояние виджета, которого нет у ядра: payload'ы, обязанные
/// жить ровно столько, сколько жив сам виджет.
pub(crate) struct Payload {
    /// Окно, в дереве которого живёт виджет: резолв идёт только через него
    /// (`forma_widget_resolve` window-scoped, а id глобален и не переиспользуется).
    pub win_seq: u64,
    /// Payload'ы императивных обработчиков (`forma_button_set_on_click` и т.п.).
    pub pins: Vec<crate::handler::Handler>,
    /// Прочие payload'ы, обязанные жить вместе с виджетом: коробки обработчиков
    /// событий (`forma_widget_on`) и клонированные ресурсы (`set_font`).
    pub res: Vec<Box<dyn std::any::Any>>,
}

/// Запись панели: ядреной идентичности у `FormaPopup` нет, поэтому номер
/// слойный, а живость — факт присутствия в таблице.
pub(crate) struct PopupRec {
    pub win_seq: u64,
    pub ptr: *mut f::FormaPopup,
}

pub(crate) struct Layer {
    /// Живые окна: (номер, указатель).
    windows: Vec<(u64, *mut f::FormaWindow)>,
    next_win_seq: u64,
    popups: Vec<(u64, PopupRec)>,
    next_popup_seq: u64,
    /// Ключ — ядреный `FormaObjectId`.
    payloads: HashMap<u64, Payload>,
}

thread_local! {
    static REG: RefCell<Layer> = RefCell::new(Layer {
        windows: Vec::new(),
        next_win_seq: 1,
        popups: Vec::new(),
        next_popup_seq: 1,
        payloads: HashMap::new(),
    });
}

pub(crate) fn reg<R>(body: impl FnOnce(&mut Layer) -> R) -> R {
    REG.with(|r| body(&mut r.borrow_mut()))
}

/// Зарезервированное SDK пространство имён виджетов.
///
/// Автоматические имена слой не выдаёт (живость больше не зависит от
/// имени), но префикс остаётся отклонённым для пользовательских имён: на то,
/// что `__fui_*` не участвует в поиске, могли полагаться готовые приложения, а
/// освобождение зарезервированного пространства — изменение публичного
/// контракта, а не внутренняя чистка.
pub(crate) const NAME_PREFIX: &str = "__fui_";

/// Пользовательское имя попало в зарезерованное пространство.
pub(crate) fn name_reserved(name: &str) -> bool {
    name.starts_with(NAME_PREFIX)
}

/// Занято ли имя живым виджетом окна.
///
/// Нужно не только для автоматических имён: `forma_ui_build` создаёт новый корень
/// ДО замены прежнего (`forma_ui.h:820-825`), а имена уникальны на окно
/// (`forma_widget.c:167-187`), поэтому пересборка с тем же явным именем
/// отклоняется ядром как `FORMA_UI_ERR_CREATE`. Слой проверяет заранее и
/// возвращает точную диагностику вместо безликого отказа создания.
pub(crate) fn live_name_taken(win: *mut f::FormaWindow, name: &CStr) -> bool {
    if win.is_null() {
        return false;
    }
    (unsafe { f::forma_window_find_widget(win, name.as_ptr()) } as *mut std::ffi::c_void)
        != std::ptr::null_mut()
}

// --- таблица живых окон -----------------------------------------------------

/// Зарегистрировать живое окно, вернуть его номер. Повторная регистрация того же
/// указателя — тот же номер (идемпотентность: `from_raw` вызывается для уже
/// известного спутника, например при оборачивании из колбэка).
pub(crate) fn reg_window(ptr: *mut f::FormaWindow) -> u64 {
    reg(|l| {
        if let Some((s, _)) = l.windows.iter().find(|(_, w)| *w == ptr) {
            return *s;
        }
        let s = l.next_win_seq;
        l.next_win_seq += 1;
        l.windows.push((s, ptr));
        s
    })
}

/// Снять окно с таблицы вместе с его панельными записями и payload'ами виджетов
/// этого окна. Вызывается ДО `forma_window_destroy`: освобождение коробок
/// замыканий происходит, пока дерево ещё живо.
pub(crate) fn unreg_window(seq: u64) {
    let dropped = reg(|l| {
        l.windows.retain(|(s, _)| *s != seq);
        l.popups.retain(|(_, r)| r.win_seq != seq);
        let dead: Vec<u64> = l
            .payloads
            .iter()
            .filter(|(_id, p)| p.win_seq == seq)
            .map(|(id, _)| *id)
            .collect();
        dead.iter().filter_map(|id| l.payloads.remove(id)).collect::<Vec<Payload>>()
    });
    // Коробки payload'ов падают уже после выхода из заимствования таблицы:
    // деструктор пользовательского замыкания не должен попадать в borrow.
    release(dropped);
}

/// Номер окна по указателю; `None` — окно не живёт в таблице (уничтожено либо
/// получено в обход обёртки).
pub(crate) fn win_seq_of(ptr: *mut f::FormaWindow) -> Option<u64> {
    if ptr.is_null() {
        return None;
    }
    reg(|l| l.windows.iter().find(|(_, w)| *w == ptr).map(|(s, _)| *s))
}

fn window_ptr(l: &Layer, seq: u64) -> Option<*mut f::FormaWindow> {
    l.windows.iter().find(|(s, _)| *s == seq).map(|(_, w)| *w)
}

/// Указатель живого окна по его номеру в таблице слоя; `None` — окно уже
/// уничтожено и его запись снята (`unreg_window`).
pub(crate) fn window_of_seq(seq: u64) -> Option<*mut f::FormaWindow> {
    reg(|l| window_ptr(l, seq))
}

/// Ядро разрешает этот id в этом окне?
fn resolves(l: &Layer, seq: u64, id: u64) -> bool {
    if id == 0 {
        return false;
    }
    match window_ptr(l, seq) {
        Some(w) if !w.is_null() => {
            !(unsafe { f::forma_widget_resolve(w, id) }).is_null()
        }
        _ => false,
    }
}

// --- sparse-таблица payload'ов ---------------------------------------------

/// Номер окна живого виджета по его ядреному id: перебор окон (их единицы),
/// потому что `id` уникален на процесс и принадлежит ровно одному дереву. Нужен
/// только на пути `pin` — генерируемый код передаёт id, а не дескриптор.
fn win_seq_of_id(l: &Layer, id: u64) -> Option<u64> {
    l.windows
        .iter()
        .find(|(_, w)| !w.is_null() && !(unsafe { f::forma_widget_resolve(*w, id) }).is_null())
        .map(|(s, _)| *s)
}

fn payload_mut(l: &mut Layer, id: u64) -> Option<&mut Payload> {
    if id == 0 {
        return None;
    }
    if !l.payloads.contains_key(&id) {
        let seq = win_seq_of_id(l, id).or_else(|| {
            // Виджет ещё не в дереве (корень экземпляра Recycler между `create`
            // и присоединением): окно берётся из текущей сессии сборки/колбэка.
            let cur = crate::node::current_window();
            l.windows.iter().find(|(_, w)| *w == cur).map(|(s, _)| *s)
        })?;
        l.payloads.insert(id, Payload { win_seq: seq, pins: Vec::new(), res: Vec::new() });
    }
    l.payloads.get_mut(&id)
}

/// Payload императивного обработчика привязывается к виджету: освобождается
/// вместе с ним.
pub(crate) fn pin(id: u64, h: crate::handler::Handler) {
    reg(|l| {
        if let Some(p) = payload_mut(l, id) {
            p.pins.push(h);
        }
    });
}

/// Тот же контракт, что у `pin`, но для коробок, не являющихся `Handler`:
/// payload обработчика события и клон ресурса (шрифт/изображение).
pub(crate) fn pin_res(id: u64, v: impl std::any::Any + 'static) {
    reg(|l| {
        if let Some(p) = payload_mut(l, id) {
            p.res.push(Box::new(v));
        }
    });
}

/// Коробка обработчика подписки вместе с её ядерным `FormaSubscription`: id нужен
/// для снятия, иначе payload висел бы до смерти виджета, хотя ядро уже выкинуло
/// подписку. Внешняя коробка — та, чей внутренний адрес уходит в C как `userdata`.
type SubBox = (u64, Box<crate::events::BoxedHandler>);

/// Payload подписки виджета (`forma_widget_on`) — см. `unpin`.
pub(crate) fn pin_sub(id: u64, sub: u64, h: Box<crate::events::BoxedHandler>) {
    reg(|l| {
        if let Some(p) = payload_mut(l, id) {
            p.res.push(Box::new((sub, h)));
        }
    });
}

/// `forma_widget_off`: освободить payload снятой подписки сразу и снять
/// опустевшую запись слоя — виджет без поведения не должен оставаться в
/// sparse-таблице.
pub(crate) fn unpin(id: u64, sub: u64) {
    let taken = reg(|l| {
        let p = l.payloads.get_mut(&id)?;
        let i = p.res.iter().position(|r| {
            r.downcast_ref::<SubBox>().is_some_and(|(k, _)| *k == sub)
        })?;
        let payload = p.res.remove(i);
        if p.pins.is_empty() && p.res.is_empty() {
            l.payloads.remove(&id);
        }
        Some(payload)
    });
    // Коробка `FnMut` снимается через `release`: вызов может прийти из
    // диспетчера, где её тело ещё исполняется.
    release(taken);
}

/// Сборщик sparse-таблицы: снимает payload'ы виджетов, которых больше нет ни в
/// одном живом окне. Замещает прежние `bump_epoch`/`revalidate`: стоимость —
/// O(число поведенческих виджетов) одиночных ядерных резолвов вместо
/// O(число дескрипторов) поисков по имени, и она не зависит от размера дерева.
///
/// Точки вызова — все, где ядро могло уничтожить виджеты, не спросив слой:
/// пересборка дерева (`set_ui`), императивная замена корня и titlebar, закрытие
/// панели, удаление виджета.
pub(crate) fn prune() {
    let dead: Vec<u64> = reg(|l| {
        l.payloads
            .iter()
            .filter(|(id, p)| !resolves(l, p.win_seq, **id))
            .map(|(id, _)| *id)
            .collect()
    });
    if dead.is_empty() {
        return;
    }
    let taken: Vec<Payload> = reg(|l| dead.iter().filter_map(|id| l.payloads.remove(id)).collect());
    release(taken);
}

/// Снятие дескриптора удалённого виджета: payload'ы его поддеревa собираются тем
/// же `prune`, что и в остальных точках (`forma_widget_destroy` убирает детей
/// каскадом, а слой не имеет от ядра уведомления о смерти).
pub(crate) fn forget_widget(id: u64) {
    let taken = reg(|l| l.payloads.remove(&id));
    release(taken);
    prune();
}

/// Число записей sparse-таблицы и панели — метрика для доказательства
/// («накопления нет» считается до/после цикла пересборок). Виджеты без
/// поведения в эту сумму не входят: их записей в слое нет вовсе.
pub fn handle_count() -> usize {
    reg(|l| l.payloads.len() + l.popups.len())
}

// --- панели (слойная идентичность) -----------------------------------------

/// Выдать дескриптор созданной панели.
pub(crate) fn popup_bind(win: *mut f::FormaWindow, p: *mut f::FormaPopup) -> Popup {
    let (seq, win_seq) = reg(|l| {
        let id = l.next_popup_seq;
        l.next_popup_seq += 1;
        let ws = win_seq_of_ptr(l, win);
        l.popups.push((id, PopupRec { win_seq: ws, ptr: p }));
        (id, ws)
    });
    Popup { win_seq, id: seq, _ui_thread: PhantomData }
}

fn win_seq_of_ptr(l: &Layer, ptr: *mut f::FormaWindow) -> u64 {
    l.windows.iter().find(|(_, w)| *w == ptr).map(|(s, _)| *s).unwrap_or(0)
}

/// Панель уничтожена (`forma_popup_destroy`): снять её запись и payload'ы её
/// содержимого — виджеты панели живут в дереве окна-носителя
/// (`forma_popup.c:209`) и вместе с панелью снимаются из него.
pub(crate) fn forget_popup(popup: *mut f::FormaPopup) {
    reg(|l| l.popups.retain(|(_, r)| r.ptr != popup));
    prune();
}

// --- дескриптор виджета -----------------------------------------------------

/// Проверенный дескриптор виджета: (окно, ядреный id), а не указатель.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Widget {
    pub(crate) win_seq: u64,
    /// Ядреный `FormaObjectId`; `0` — дескриптор-заглушка, нерезолвимый никогда.
    pub(crate) id: u64,
    _ui_thread: PhantomData<*mut ()>,
}

/// Проверенный дескриптор попапа: номер слойной таблицы панелей.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Popup {
    pub(crate) win_seq: u64,
    pub(crate) id: u64,
    _ui_thread: PhantomData<*mut ()>,
}

impl Widget {
    /// Значение-заглушка для нулевого указателя из колбэка ядро->SDK: id 0 ядро
    /// не выдаёт (`forma.c:159-171`), поэтому `resolve()` на таком дескрипторе
    /// всегда `None` — обращение к «мёртвому» виджету безопасно бесполезно.
    pub(crate) fn dead() -> Widget {
        Widget { win_seq: 0, id: 0, _ui_thread: PhantomData }
    }

    /// Дескриптор виджета, о котором ядро сообщило указателем: результат
    /// `create`/`add`, аргумент колбэка, `get_root`, `get_focused`,
    /// `popup_get_content`. Никакого поиска по имени или по указателю — id
    /// читается из самого объекта, поэтому повторный вызов того же виджета
    /// даёт равный дескриптор и ничего не накапливает.
    ///
    /// `None` — нулевой указатель, незарегистрированное (уничтоженное) окно или
    /// виджет без id (отказ ядра после исчерпания диапазона).
    pub(crate) fn of(win: *mut f::FormaWindow, w: *mut f::FormaWidget) -> Option<Widget> {
        if w.is_null() {
            return None;
        }
        let win_seq = win_seq_of(win)?;
        let id = unsafe { f::forma_widget_get_id(w as *const _) };
        if id == 0 {
            return None;
        }
        Some(Widget { win_seq, id, _ui_thread: PhantomData })
    }

    /// Жив ли виджет: ядро разрешает его id в дереве его окна.
    /// Наружу указатель не отдаётся: сырое чтение возможно только через
    /// `forma::raw::widget` под `--features internals`.
    pub(crate) fn resolve(&self) -> Option<*mut f::FormaWidget> {
        let win = reg(|l| window_ptr(l, self.win_seq))?;
        if win.is_null() {
            return None;
        }
        let w = unsafe { f::forma_widget_resolve(win, self.id) };
        (!w.is_null()).then_some(w)
    }

    /// Окно дескриптора; `None` — окно уничтожено.
    pub(crate) fn window(&self) -> Option<*mut f::FormaWindow> {
        reg(|l| window_ptr(l, self.win_seq))
    }

    /// Дескриптор виджета, добавленного к этому: окно наследуется, id читается
    /// у нового объекта.
    pub(crate) fn child(&self, w: *mut f::FormaWidget) -> Option<Widget> {
        let win = self.window()?;
        Widget::of(win, w)
    }

    pub fn is_alive(&self) -> bool {
        self.resolve().is_some()
    }

    /// Ядреный `FormaObjectId` виджета: уникален в процессе, не переиспользуется,
    /// сохраняется при reparent, смене имени и скрытии.
    pub fn id(&self) -> u64 {
        self.id
    }

    // --- проверенные accessors: нет виджета => None, паники и UB нет ---

    pub fn name(&self) -> Option<CString> {
        let w = self.resolve()?;
        let p = unsafe { f::forma_widget_get_name(w as *const _) };
        (!p.is_null()).then(|| unsafe { CStr::from_ptr(p) }.to_owned())
    }

    /// Границы виджета в логических пикселях (`forma_widget_get_bounds`).
    /// `None` — дескриптор мёртв, геометрия ещё не снималась (до первого прохода
    /// layout: `bounds_valid`, `forma_widget.c:770-772`) или виджет вынесен из
    /// обхода (`forma_widget.c:784-789`); нулевой прямоугольник не отдаётся.
    pub fn bounds(&self) -> Option<crate::value::FormaRect> {
        let w = self.resolve()?;
        let mut r = f::FormaRect::default();
        unsafe { f::forma_widget_get_bounds(w as *const _, &mut r) }.then(|| crate::value::FormaRect::from_sys(r))
    }

    /// Текущие `width`/`height` из дескриптора виджета (`forma_widget_get_dimensions`).
    pub fn dimensions(&self) -> Option<crate::value::FormaDimensions> {
        let w = self.resolve()?;
        crate::value::FormaDimensions::from_sys(unsafe { f::forma_widget_get_dimensions(w as *const _) })
    }

    pub fn is_detached(&self) -> Option<bool> {
        let w = self.resolve()?;
        Some(unsafe { f::forma_widget_is_detached(w as *const _) })
    }

    pub fn detach(&self) -> bool {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_detach(w) },
            None => false,
        }
    }

    pub fn attach(&self) -> bool {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_attach(w) },
            None => false,
        }
    }

    pub fn is_focused(&self) -> Option<bool> {
        let w = self.resolve()?;
        Some(unsafe { f::forma_widget_is_focused(w as *const _) })
    }

    pub fn set_focus(&self) -> bool {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_focus(w) },
            None => false,
        }
    }

    pub fn set_background(&self, color: crate::value::FormaColor) -> bool {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_background(w, color.to_sys()) },
            None => false,
        }
    }

    pub fn set_weight(&self, w_who: f32) -> bool {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_weight(w, w_who) },
            None => false,
        }
    }

    pub fn set_tooltip(&self, text: &str) -> bool {
        let cs = match CString::new(text) {
            Ok(c) => c,
            Err(_) => return false,
        };
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_tooltip(w, cs.as_ptr()) },
            None => false,
        }
    }

    /// Имя виджета: `None` — имя не задавалось либо без null-символа. Смена
    /// имени не влияет на дескриптор: живость держится на ядреном id.
    pub fn set_name(&self, name: &str) -> bool {
        let Some(w) = self.resolve() else { return false };
        if name_reserved(name) {
            return false;
        }
        let Ok(cs) = CString::new(name) else { return false };
        unsafe { f::forma_widget_set_name(w, cs.as_ptr()) }
    }

    /// Удалить виджет из дерева и снять его payload'ы.
    pub fn delete(&self) -> bool {
        match self.resolve() {
            Some(w) => {
                let ok = unsafe { f::forma_widget_delete(w) };
                if ok {
                    forget_widget(self.id);
                }
                ok
            }
            None => false,
        }
    }
}

impl Popup {
    pub fn id(&self) -> u64 {
        self.id
    }

    pub(crate) fn raw(&self) -> Option<*mut f::FormaPopup> {
        reg(|l| {
            l.popups
                .iter()
                .find(|(i, r)| *i == self.id && r.win_seq == self.win_seq)
                .map(|(_, r)| r.ptr)
        })
    }

    /// Попап жив, если он ещё не закрыт и не уничтожен ядром.
    pub fn is_open(&self) -> Option<bool> {
        let p = self.raw()?;
        Some(unsafe { f::forma_popup_is_open(p as *const _) })
    }

    /// Закрытие попапа (`forma_popup_close`).
    ///
    /// Ядро снимает только overlay-open флаг и возвращает фокус (forma_popup.c:448-457):
    /// объект живёт до `forma_popup_destroy` и пригоден к повторному открытию,
    /// поэтому запись панели НЕ снимается — `is_open()` после закрытия читает
    /// `Some(false)`, а `open()` снова работает (R8).
    pub fn close(&self) -> bool {
        match self.raw() {
            Some(p) => unsafe { f::forma_popup_close(p) },
            None => false,
        }
    }
}
