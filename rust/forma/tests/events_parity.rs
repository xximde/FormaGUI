//! Поведенческий паритет событий (A7.1): повторная регистрация, замена,
//! удаление, порядок вызова и освобождение payload'ов строго наследуют
//! семантику C API.
//!
//! Ядро: подписки добляются в динамический массив (forma_event.c:180-186,
//! forma_widget_events.c), доставка — в порядке регистрации по живому массиву,
//! `handled` останавливает оставшихся подписчиков (forma_event.c:394-401),
//! `off` вне доставки — memmove-удаление, во время доставки — tombstone
//! (forma_event.c:196-204). Идентификаторы монотонны в пределах окна и не
//! используются повторно (`core->next_subscription_id++`).
//!
//! Доставка проверяется на событии `WINDOW_CLOSE_REQUESTED`: единственный
//! window-level тип, который ядро порождает детерминированно по публичному
//! API (`forma_window_request_close`), без инъекции SDL-ввода. Widget-level
//! dispatch (MOUSE_*) из Rust-тестов недостижим — инъекции ввода в ядре нет;
//! механика регистрации/удаления виджет-подписок проверяется без доставки.
//!
//! Прогон по живому ядру на скрытом окне (`forma_window.c:1035`).

use forma::handle_count;
use forma::prelude::*;
use std::cell::RefCell;
use std::rc::Rc;
use std::sync::Arc;
use std::sync::atomic::{AtomicUsize, Ordering};

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

/// Счётчик освобождения payload'а: `Guard` живёт ВНУТРИ замыкания, поэтому
/// счётчик растёт в момент drop обработчика независимо от внешних клонов `Arc`.
struct Guard(Arc<AtomicUsize>);
impl Drop for Guard {
    fn drop(&mut self) {
        self.0.fetch_add(1, Ordering::SeqCst);
    }
}

/// Один кадр с доставкой `WINDOW_CLOSE_REQUESTED`: `forma_event_send_close_requested`
/// (forma_event.c:575-586) вызывается при открытии кадра.
fn dispatch_close(w: &mut FormaWindow) {
    w.request_close();
    w.invalidate();
    w.render();
    let _ = w.wait_event(1);
}

/// Несколько регистраций одного (окно, тип) не теряются: ядро добляет каждую
/// в массив (forma_event.c:180), доставка — в порядке регистрации.
#[test]
fn window_handlers_append_and_deliver_in_registration_order() {
    let mut w = win("evp-order");
    let order = Rc::new(RefCell::new(Vec::<char>::new()));

    let sub = |w: &mut FormaWindow, tag: char, log: Rc<RefCell<Vec<char>>>| {
        w.on(FormaEventType::WindowCloseRequested, move |mut ev| {
            ev.prevent_default();
            log.borrow_mut().push(tag);
        })
        .expect("forma_window_on")
    };
    let sa = sub(&mut w, 'a', Rc::clone(&order));
    let sb = sub(&mut w, 'b', Rc::clone(&order));
    let sc = sub(&mut w, 'c', Rc::clone(&order));
    assert!(sa < sb && sb < sc, "ids не монотонны: {sa} {sb} {sc}");

    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['a', 'b', 'c'], "порядок доставки нарушен");
    // Повторная доставка тем же набором: подписки не «разовые».
    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['a', 'b', 'c', 'a', 'b', 'c'], "повторная доставка потеряла подписки");
}

/// `off` вне доставки: удаляет только целевую подписку, порядок остальных
/// сохраняется; повторный `off` той же подписки возвращает false.
#[test]
fn window_off_outside_dispatch_removes_target_and_double_off_fails() {
    let mut w = win("evp-off");
    let order = Rc::new(RefCell::new(Vec::<char>::new()));
    let sub = |w: &mut FormaWindow, tag: char, log: Rc<RefCell<Vec<char>>>| {
        w.on(FormaEventType::WindowCloseRequested, move |mut ev| {
            ev.prevent_default();
            log.borrow_mut().push(tag);
        })
        .expect("forma_window_on")
    };
    let sa = sub(&mut w, 'a', Rc::clone(&order));
    let sb = sub(&mut w, 'b', Rc::clone(&order));
    let _sc = sub(&mut w, 'c', Rc::clone(&order));

    assert!(w.off(sb), "forma_window_off отказал");
    assert!(!w.off(sb), "повторный off вернул успех");
    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['a', 'c'], "удаление задело чужие подписки");
    order.borrow_mut().clear();

    assert!(w.off(sa), "off после предыдущей доставки отказал");
    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['c'], "после двух удалений доставлен лишний");
}

/// `handled` останавливает оставшихся подписчиков window-уровня
/// (forma_event.c:394-401: break внутри цикла, затем return без fan-out).
#[test]
fn window_handled_stops_remaining_subscribers() {
    let mut w = win("evp-handled");
    let order = Rc::new(RefCell::new(Vec::<char>::new()));
    let log = Rc::clone(&order);
    w.on(FormaEventType::WindowCloseRequested, move |mut ev| {
        ev.set_handled();
        ev.prevent_default();
        log.borrow_mut().push('a');
    })
    .expect("forma_window_on a");
    let log = Rc::clone(&order);
    w.on(FormaEventType::WindowCloseRequested, move |mut ev| {
        ev.prevent_default();
        log.borrow_mut().push('b');
    })
    .expect("forma_window_on b");

    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['a'], "handled не остановил оставшихся");
    // Окно живо: prevent_default не привёл к закрытию, доставка повторяется.
    dispatch_close(&mut w);
    assert_eq!(*order.borrow(), vec!['a', 'a'], "prevent_default отменил закрытие");
}

/// Payload обработчика освобождается в момент `off`; остальные — при смерти
/// окна (`forma_window.c` освобождает event core).
#[test]
fn window_payload_released_on_off_and_window_death() {
    let dropped = Arc::new(AtomicUsize::new(0));
    let mut w = win("evp-payload");
    let sub = |w: &mut FormaWindow, d: Arc<AtomicUsize>| {
        let g = Guard(Arc::clone(&d));
        w.on(FormaEventType::WindowCloseRequested, move |mut ev| {
            let _ = &g;
            ev.prevent_default();
        })
        .expect("forma_window_on")
    };
    let sa = sub(&mut w, Arc::clone(&dropped));
    sub(&mut w, Arc::clone(&dropped));
    assert_eq!(w.subscription_count(), 2, "подписки не закреплены слоем");

    assert!(w.off(sa), "off отказал");
    assert_eq!(w.subscription_count(), 1, "off не снял payload");
    assert_eq!(dropped.load(Ordering::SeqCst), 1, "payload не освобождён при off");
    drop(w);
    assert_eq!(dropped.load(Ordering::SeqCst), 2, "payload не освобождён при смерти окна");
}

/// Идентификаторы подписок монотонны в пределах окна и не используются
/// повторно: window- и widget-уровни берут id из одного счётчика
/// (`core->next_subscription_id`, forma_event.c:186).
#[test]
fn subscription_ids_monotonic_and_never_reused() {
    let mut w = win("evp-ids");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());

    let id1 = w.on(FormaEventType::WindowCloseRequested, |_| {}).expect("on window");
    let id2 = root.on(FormaEventType::MouseDown, |_| {}).expect("on widget");
    let id3 = root.on(FormaEventType::MouseDown, |_| {}).expect("on widget 2");
    assert!(id1 < id2 && id2 < id3, "ids не монотонны: {id1} {id2} {id3}");

    assert!(w.off(id1) && root.off(id2) && root.off(id3), "off отказал");
    let id4 = root.on(FormaEventType::MouseDown, |_| {}).expect("on after off");
    assert!(id4 > id3, "id использован повторно: {id3} -> {id4}");
    assert!(root.off(id4), "off после монотонности отказал");
}

/// Виджет-подписки: множественная регистрация не теряется (append), EVT-30
/// отклоняет window-level типы на виджете, KEY_* принимаются (доставка
/// фокусному виджету), payload снимается смертью виджета.
#[test]
fn widget_events_multiple_registration_no_loss_and_release() {
    let mut w = win("evp-widget");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    let base = handle_count();

    let dropped = Arc::new(AtomicUsize::new(0));
    let d = Arc::clone(&dropped);
    let g = Guard(Arc::clone(&d));
    let s1 = root
        .on(FormaEventType::MouseUp, move |mut ev| {
            let _ = &g;
            ev.prevent_default();
        })
        .expect("первая регистрация MouseUp");
    let d = Arc::clone(&dropped);
    let g = Guard(Arc::clone(&d));
    let s2 = root
        .on(FormaEventType::MouseUp, move |_| {
            let _ = &g;
        })
        .expect("вторая регистрация MouseUp");
    assert_ne!(s1, s2, "повторная регистрация подменила подписку");
    // Запись поведения в sparse-таблице одна на виджет; обе подписки в её res.
    assert_eq!(handle_count(), base + 1, "повторная регистрация не отражена слоем");

    assert!(root.on(FormaEventType::WindowCloseRequested, |_| {}).is_err(),
        "EVT-30: window-level тип принят на виджете");
    let sk = root.on(FormaEventType::KeyDown, |_| {}).expect("KEY_* не принят на виджете");
    assert!(root.off(sk), "off KEY_* подписки отказал");

    assert!(root.off(s1), "off первой подписки отказал");
    assert_eq!(dropped.load(Ordering::SeqCst), 1, "payload не освобождён при off");
    assert!(!root.off(s1), "повторный off вернул успех");
    assert!(root.off(s2), "off второй подписки отказал");
    assert_eq!(dropped.load(Ordering::SeqCst), 2, "второй payload не освобождён при off");
    drop(root);
    w.render();
    assert_eq!(handle_count(), base, "снятие виджета оставило записи слоя");
}

/// Декларативные события: `set_ui` заменяет дерево — прежние payload'ы
/// освобождаются после того, как ядро уничтожило прежние подписки; новые
/// закреплены. Это «замена» уровня окна; повторная регистрация внутри одного
/// дерева не дедуплицируется (append ядра), что покрывает предыдущий тест.
#[test]
fn set_ui_replace_releases_declarative_payloads() {
    let mut w = win("evp-decl");
    // Декларативные payload'ы живут в дереве, хранимом окном (`self.tree`),
    // а не в sparse-таблице: `handle_count` на них не растёт. Освобождение
    // проверяется счётчиком drop замыкания.
    let dropped = Arc::new(AtomicUsize::new(0));

    let d = Arc::clone(&dropped);
    let g = Guard(Arc::clone(&d));
    w.ui_build(Tree::new(FuiBox::new().events(Events::new().on(FormaEventType::MouseUp, move |_ev| {
        let _ = &g;
    }))))
    .expect("set_ui 1");
    w.render();
    assert_eq!(dropped.load(Ordering::SeqCst), 0, "payload освобождён при живом дереве");

    let d = Arc::clone(&dropped);
    let g = Guard(Arc::clone(&d));
    w.ui_build(Tree::new(FuiBox::new().events(Events::new().on(FormaEventType::MouseUp, move |_ev| {
        let _ = &g;
    }))))
    .expect("set_ui 2");
    w.render();
    assert_eq!(dropped.load(Ordering::SeqCst), 1, "payload прежнего дерева не освобождён при замене");

    w.ui_build(Tree::new(FuiBox::new())).expect("set_ui без событий");
    w.render();
    assert_eq!(dropped.load(Ordering::SeqCst), 2, "payload не освобождён после замены деревом без событий");
}
