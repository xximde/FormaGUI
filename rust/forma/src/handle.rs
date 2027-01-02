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
//!   (`src/core/components/popup/forma_popup_internal.h:17-20`), поэтому живость
//!   панели слой отслеживает сам — таблицей указателей (`PopupRec`), которую
//!   снимают уничтожение панели и смерть окна-носителя.
//!
//! Состояние — thread-local. Runtime FormaGUI однопоточен по контракту: ядро
//! проверяет поток-владелец (`forma.c:112-116`) и чужому потоку отвечает
//! `FORMA_UI_ERR_THREAD`, поэтому состояние дескрипторов привязано к UI-потоку
//! и не требует атомики/мьютексов. Всего в слое семь thread-local состояний
//! (`handle.rs` — таблица, глубина dispatch и парк payload'ов, `node.rs:269,270,298`,
//! `clipboard.rs:145`).

use forma_sys as f;
use crate::error::{FormaError, FormaResult};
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
    /// Payload'ы императивных обработчиков: `(слот, Handler)`. Слот 0 —
    /// анонимный payload без ядерного слота; слот >0 — ядерный слот
    /// обработчика, при замене (`set_on_*`) прежний payload слота
    /// освобождается (`pin_slot`), при сбросе (`set_on_*(None)`) — тоже
    /// (`unpin_slot`). Ядро хранит один `fn`+`userdata` на слот, поэтому
    /// старая коробка после замены ядром больше не вызывается и обязана
    /// упасть — иначе накопление на каждую замену.
    pub pins: Vec<(u32, crate::handler::Handler)>,
    /// Прочие payload'ы, обязанные жить вместе с виджетом: коробки обработчиков
    /// событий (`forma_widget_on`) и клонированные ресурсы (`set_font`).
    pub res: Vec<Box<dyn std::any::Any>>,
}

/// Запись окна: номер, указатель и родитель-владелец. Спутник `ui_floatwin`
/// знает своего хозяина: ядро уничтожает спутник каскадом при смерти
/// владельца, и слой снимает записи тем же разом (`unreg_window`).
pub(crate) struct WinRec {
    pub seq: u64,
    pub ptr: *mut f::FormaWindow,
    pub parent: Option<u64>,
}

/// Запись панели: ядерный id (Р-4 — единая идентичность с ядром), указатель
/// для вызовов ABI и `win_seq` для каскадного снятия при смерти окна-носителя.
/// Живость решает ядро: id разрешается через `forma_popup_resolve` в реестре
/// окна, поэтому уничтоженная панель не «воскресает» через повторное
/// использование адреса новой панелью.
pub(crate) struct PopupRec {
    pub win_seq: u64,
    pub ptr: *mut f::FormaPopup,
    pub id: u64,
}

pub(crate) struct Layer {
    /// Живые окна.
    windows: Vec<WinRec>,
    next_win_seq: u64,
    /// Живые панели (ключ — ядерный `FormaObjectId` панели, Р-4).
    popups: Vec<PopupRec>,
    /// Ключ — ядреный `FormaObjectId`.
    payloads: HashMap<u64, Payload>,
    /// Окна с отложенным ядром teardown'ом (см. `note_pending_destroy`).
    pending_destroys: Vec<PendingDestroy>,
}

thread_local! {
    static REG: RefCell<Layer> = RefCell::new(Layer {
        windows: Vec::new(),
        next_win_seq: 1,
        popups: Vec::new(),
        payloads: HashMap::new(),
        pending_destroys: Vec::new(),
    });
}

pub(crate) fn reg<R>(body: impl FnOnce(&mut Layer) -> R) -> R {
    REG.with(|r| body(&mut r.borrow_mut()))
}

/// Занято ли имя живым виджетом окна.
///
/// `forma_ui_build` создаёт новый корень ДО замены прежнего
/// (`forma_ui.h:820-825`), а имена уникальны на окно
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
/// известного спутника, например при оборачивании из колбэка). `parent` — номер
/// окна-владельца спутника; корневые окна регистрируются с `None`.
pub(crate) fn reg_window(ptr: *mut f::FormaWindow, parent: Option<u64>) -> u64 {
    reg(|l| {
        if let Some(w) = l.windows.iter().find(|w| w.ptr == ptr) {
            return w.seq;
        }
        let s = l.next_win_seq;
        l.next_win_seq += 1;
        l.windows.push(WinRec { seq: s, ptr, parent });
        s
    })
}

/// Снять окно с таблицы вместе со спутниками (ядро уничтожает их каскадом
/// вместе с владельцем), панельными записями и payload'ами виджетов всех
/// снятых окон. Вызывается ДО `forma_window_destroy`: освобождение коробок
/// замыканий происходит, пока дерево ещё живо.
pub(crate) fn unreg_window(seq: u64) {
    let dropped = reg(|l| {
        let mut dead: Vec<u64> = vec![seq];
        loop {
            let n = dead.len();
            for w in &l.windows {
                if let Some(p) = w.parent {
                    if dead.contains(&p) && !dead.contains(&w.seq) {
                        dead.push(w.seq);
                    }
                }
            }
            if dead.len() == n {
                break;
            }
        }
        l.windows.retain(|w| !dead.contains(&w.seq));
        l.popups.retain(|r| !dead.contains(&r.win_seq));
        let dead: Vec<u64> = l
            .payloads
            .iter()
            .filter(|(_id, p)| dead.contains(&p.win_seq))
            .map(|(id, _)| *id)
            .collect();
        dead.iter().filter_map(|id| l.payloads.remove(id)).collect::<Vec<Payload>>()
    });
    // Коробки payload'ов падают уже после выхода из заимствования таблицы:
    // деструктор пользовательского замыкания не должен попадать в borrow.
    release(dropped);
}

/// Окно, teardown которого ядро отложило: `forma_window_destroy` во время
/// кадра (например, обёртка владельца уничтожена из drain задачи спутника)
/// ставит `destroy_pending` и освобождает объект только по повторному вызову
/// (forma_window.c:725-737; кадр pending-окна не открывается,
/// forma_window.c:1025-1028). Обёртка к этому моменту уже уничтожена, поэтому
/// довершить teardown обязан слой: `id` (Р-4) — страж живости, указатель
/// разрешим из ядерного реестра, пока teardown не завершён.
pub(crate) struct PendingDestroy {
    id: u64,
    ptr: *mut f::FormaWindow,
}

/// Запомнить окно с отложенным teardown'ом (после `forma_window_destroy`,
/// если ядерный id продолжает разрешаться).
pub(crate) fn note_pending_destroy(id: u64, ptr: *mut f::FormaWindow) {
    reg(|l| l.pending_destroys.push(PendingDestroy { id, ptr }));
}

/// Довершить отложенные teardown'ы. Ядро оставляет повторный
/// `forma_window_destroy` вызывающему (forma_window.c:1027); слой ретраит при
/// каждом входе в ядро (render/wait_event/создание/Drop окна).
/// Пока кадр группы снова в полёте, ядро откладывает опять — запись остаётся
/// и ретраится следующим входом.
pub(crate) fn sweep_pending_destroys() {
    let targets = reg(|l| {
        l.pending_destroys.iter().map(|p| (p.id, p.ptr)).collect::<Vec<_>>()
    });
    if targets.is_empty() {
        return;
    }
    let mut done: Vec<u64> = Vec::new();
    for (id, ptr) in targets {
        // Р-4-страж: id не разрешается — teardown уже довершён (в т.ч.
        // деструктором payload'а внутри чужого cleanup'а).
        if unsafe { f::forma_window_resolve(id) }.is_null() {
            done.push(id);
            continue;
        }
        unsafe { f::forma_window_destroy(ptr) };
        if unsafe { f::forma_window_resolve(id) }.is_null() {
            done.push(id);
        }
    }
    if !done.is_empty() {
        reg(|l| l.pending_destroys.retain(|p| !done.contains(&p.id)));
    }
}

/// Номер окна по указателю; `None` — окно не живёт в таблице (уничтожено либо
/// получено в обход обёртки).
pub(crate) fn win_seq_of(ptr: *mut f::FormaWindow) -> Option<u64> {
    if ptr.is_null() {
        return None;
    }
    reg(|l| l.windows.iter().find(|w| w.ptr == ptr).map(|w| w.seq))
}

fn window_ptr(l: &Layer, seq: u64) -> Option<*mut f::FormaWindow> {
    l.windows.iter().find(|w| w.seq == seq).map(|w| w.ptr)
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
        .find(|w| !w.ptr.is_null() && !(unsafe { f::forma_widget_resolve(w.ptr, id) }).is_null())
        .map(|w| w.seq)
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
            l.windows.iter().find(|w| w.ptr == cur).map(|w| w.seq)
        })?;
        l.payloads.insert(id, Payload { win_seq: seq, pins: Vec::new(), res: Vec::new() });
    }
    l.payloads.get_mut(&id)
}

/// Payload императивного обработчика привязывается к виджету: освобождается
/// вместе с ним. Анонимный payload (слот 0) — для обработчиков без ядерного
/// слота замены; для `set_on_*` используйте `pin_slot`.
pub(crate) fn pin(id: u64, h: crate::handler::Handler) {
    reg(|l| {
        if let Some(p) = payload_mut(l, id) {
            p.pins.push((0, h));
        }
    });
}

/// Payload ядерного слота обработчика (`forma_button_set_on_click` и т.п.):
/// ядро хранит один `fn`+`userdata` на слот, поэтому прежний payload слота
/// снимается и освобождается (через `release` — замена может произойти из
/// самого обработчика этого же слота, и его тело ещё исполняется).
pub(crate) fn pin_slot(id: u64, slot: u32, h: crate::handler::Handler) {
    let taken = reg(|l| {
        let Some(p) = payload_mut(l, id) else { return None };
        let (kept, old): (Vec<(u32, crate::handler::Handler)>, Vec<(u32, crate::handler::Handler)>) =
            p.pins.drain(..).partition(|(s, _)| *s != slot);
        p.pins = kept;
        p.pins.push((slot, h));
        (!old.is_empty()).then_some(old)
    });
    if let Some(old) = taken {
        release(old);
    }
}

/// Снять payload ядерного слота (`set_on_*(None)`): ядро очистило слот —
/// коробка больше никем не вызывается и обязана упасть.
pub(crate) fn unpin_slot(id: u64, slot: u32) {
    let taken = reg(|l| {
        let Some(p) = l.payloads.get_mut(&id) else { return None };
        let i = p.pins.iter().position(|(s, _)| *s == slot)?;
        let (_, h) = p.pins.remove(i);
        if p.pins.is_empty() && p.res.is_empty() {
            l.payloads.remove(&id);
        }
        Some(h)
    });
    if let Some(h) = taken {
        release(h);
    }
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

/// Снятие ресурсных клонов одного типа: сброс свойства на NULL (set_font(None),
/// C-контракт «вернуть default») освобождает и слойную копию — ресурс ядра
/// больше не держит виджет.
pub(crate) fn unpin_res_typed<T: 'static>(id: u64) {
    reg(|l| {
        if let Some(p) = payload_mut(l, id) {
            p.res.retain(|b| b.downcast_ref::<T>().is_none());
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

// --- панели (ядерная идентичность, Р-4) -------------------------------------

/// Зарегистрировать созданную ядром панель, вернуть её ядерный id. Повтор той
/// же панели — no-op (тот же id); панель, созданная ядром по адресу прежней
/// (переиспользование памяти), регистрируется как новая — запись по адресу
/// снимается, id разных панелей не совпадают.
pub(crate) fn popup_register(p: *mut f::FormaPopup, win: *mut f::FormaWindow) -> u64 {
    reg(|l| {
        let id = unsafe { f::forma_popup_get_id(p as *const _) };
        if id == 0 {
            return 0;
        }
        if l.popups.iter().any(|r| r.id == id) {
            return id;
        }
        l.popups.retain(|r| r.ptr != p);
        let ws = win_seq_of_ptr(l, win);
        l.popups.push(PopupRec { win_seq: ws, ptr: p, id });
        id
    })
}

/// Указатель живой панели по её ядерному id: запись таблицы даёт окно-носитель,
/// ядро разрешает id в реестре панелей этого окна (`forma_popup_resolve`).
/// `None` — панель не жива (уничтожена, окно-носитель умер либо id неизвестен
/// слою); записи снимают `forget_popup` и `unreg_window`.
pub(crate) fn popup_ptr(id: u64) -> Option<*mut f::FormaPopup> {
    reg(|l| {
        let rec = l.popups.iter().find(|r| r.id == id)?;
        let win = window_ptr(l, rec.win_seq)?;
        if win.is_null() {
            return None;
        }
        let p = unsafe { f::forma_popup_resolve(win, id) };
        (!p.is_null()).then_some(p)
    })
}

fn win_seq_of_ptr(l: &Layer, ptr: *mut f::FormaWindow) -> u64 {
    l.windows.iter().find(|w| w.ptr == ptr).map(|w| w.seq).unwrap_or(0)
}

/// Панель уничтожена (`forma_popup_destroy`): снять её запись и payload'ы её
/// содержимого — виджеты панели живут в дереве окна-носителя
/// (`forma_popup.c:209`) и вместе с панелью снимаются из него.
pub(crate) fn forget_popup(id: u64) {
    reg(|l| l.popups.retain(|r| r.id != id));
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
    pub fn get_id(&self) -> u64 {
        self.id
    }

    // --- проверенные accessors: нет виджета => None, паники и UB нет ---

    /// Имя виджета (`forma_widget_get_name`).
    pub fn get_name(&self) -> Option<CString> {
        let w = self.resolve()?;
        let p = unsafe { f::forma_widget_get_name(w as *const _) };
        (!p.is_null()).then(|| unsafe { CStr::from_ptr(p) }.to_owned())
    }

    /// Границы виджета в логических пикселях (`forma_widget_get_bounds`).
    /// `None` — дескриптор мёртв, геометрия ещё не снималась (до первого прохода
    /// layout: `bounds_valid`, `forma_widget.c:770-772`) или виджет вынесен из
    /// обхода (`forma_widget.c:784-789`); нулевой прямоугольник не отдаётся.
    pub fn get_bounds(&self) -> Option<crate::value::FormaRect> {
        let w = self.resolve()?;
        let mut r = f::FormaRect::default();
        unsafe { f::forma_widget_get_bounds(w as *const _, &mut r) }.then(|| crate::value::FormaRect::from_sys(r))
    }

    /// Текущие `width`/`height` из дескриптора виджета (`forma_widget_get_dimensions`).
    pub fn get_dimensions(&self) -> Option<crate::value::FormaDimensions> {
        let w = self.resolve()?;
        crate::value::FormaDimensions::from_sys(unsafe { f::forma_widget_get_dimensions(w as *const _) })
    }

    pub fn is_detached(&self) -> Option<bool> {
        let w = self.resolve()?;
        Some(unsafe { f::forma_widget_is_detached(w as *const _) })
    }

    pub fn detach(&self) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_detach(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn attach(&self) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_attach(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn is_focused(&self) -> Option<bool> {
        let w = self.resolve()?;
        Some(unsafe { f::forma_widget_is_focused(w as *const _) })
    }

    pub fn set_focus(&self) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_focus(w) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    pub fn set_background(&self, color: crate::value::FormaColor) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_background(w, color.to_sys()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }

    /// `forma_widget_set_tooltip`: `None` = NULL = снять tooltip
    /// (forma_widget.h:361), `Some("")` = пустой текст хранится, но не
    /// показывается. `Err(BadPath)` — текст с внутренним NUL; `Err(Stale)` —
    /// виджет мёртв; `Err(Rejected)` — отказ ядра.
    pub fn set_tooltip(&self, text: Option<&str>) -> FormaResult<()> {
        let cs = text.map(CString::new);
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        match cs {
            Some(Ok(c)) => unsafe { f::forma_widget_set_tooltip(w, c.as_ptr()) }
                .then_some(()).ok_or(FormaError::Rejected),
            Some(Err(_)) => Err(FormaError::BadPath(text.unwrap_or_default().to_string())),
            None => unsafe { f::forma_widget_set_tooltip(w, std::ptr::null()) }
                .then_some(()).ok_or(FormaError::Rejected),
        }
    }

    /// Имя виджета: `None` = NULL = снять имя (forma_widget.h:404).
    /// Формат имени проверяет ядро (`forma_widget_name_valid`).
    /// Смена имени не влияет на дескриптор: живость держится на ядреном id.
    /// `Err(BadPath)` — имя с внутренним NUL; `Err(Stale)` — виджет мёртв;
    /// `Err(Rejected)` — имя не прошло ядерную грамматику.
    pub fn set_name(&self, name: Option<&str>) -> FormaResult<()> {
        let cs = name.map(CString::new);
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        match cs {
            Some(Ok(c)) => unsafe { f::forma_widget_set_name(w, c.as_ptr()) }
                .then_some(()).ok_or(FormaError::Rejected),
            Some(Err(_)) => Err(FormaError::BadPath(name.unwrap_or_default().to_string())),
            None => unsafe { f::forma_widget_set_name(w, std::ptr::null()) }
                .then_some(()).ok_or(FormaError::Rejected),
        }
    }

    /// Удалить виджет из дерева и снять его payload'ы. `Err(Stale)` — мёртв;
    /// `Err(Rejected)` — отказ ядра (форма_widget.c: каскад/кадр/корень).
    pub fn delete(&self) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => {
                let ok = unsafe { f::forma_widget_delete(w) };
                if ok {
                    forget_widget(self.id);
                    Ok(())
                } else {
                    Err(FormaError::Rejected)
                }
            }
            None => Err(FormaError::Stale),
        }
    }
}
