//! Пример 09: изменение детей из обработчика события (реентабельность).
//!
//! Контракт ядра (forma_widget.c:380-397): внутри dispatch событий
//! (render_depth > 0) STRUCTURAL-мутации живого дерева расслоены по риску:
//!  • `forma_widget_delete` — разрешён и исполняется отложенно (commit в конце
//!    кадра, причина в журнале — TREE_MUTATION_QUEUED/APPLIED на Full-уровне);
//!  • `forma_widget_add` к активному родителю — ОТКЛОНЁН (кроме фазы заполнения
//!    recycler-фабрики), в журнал пишется WIDGET_ADD_FAILED + cause LIFECYCLE;
//!  • `forma_window_post` из callback разрешён (off-thread очереди нет): задача
//!    исполнится в drain-фазе СЛЕДУЮЩЕГО кадра, до открытия render — там add уже
//!    законен. Это и есть канонический паттерн «добавить из обработчика».
//!
//! Лакун слоя (фиксируем, не чиним): `FormaWindow::post` требует `&FormaWindow`,
//! которого нет у колбэка, зарегистрированного `window.on` — post ИЗнутри
//! Rust-callback недоступен, флаг + post между кадрами исполняет ту же роль.
//! В C-двойнике (`tests/rust_twins/twin_ex09_dynamic_children.c`) колбэк получает
//! `FormaWindow*` параметром и зовёт `forma_window_post` прямо из обработчика —
//! контракт ядра это разрешает.
//!
//! Синтетического ввода SDK не имеет (ex04, EXAMPLES-E), поэтому callback
//! доводится детерминированной доставкой `FORMA_EVENT_WINDOW_CLOSE_REQUESTED`
//! (request_close + render) — тот же dispatch-контекст render_depth > 0.
//! Перечисления детей в API нет (IDENTITY.md:312), счёт — зондом уникальных
//! имён через `forma_window_find_widget`. Зонд по одному лишь имени считает
//! РЕЗОЛВЯЩИЕСЯ имена, а `name_index` отдаёт и detached-узлы: созданный, но не
//! пристёгнутый виджет остаётся findable — это замеряет сам пример ниже.
//! Поэтому детей считают как «имя резолвится + есть геометрия».
//!
//! Кадров — конечное число, окно не показывается.

use forma::prelude::*;
use std::cell::RefCell;
use std::rc::Rc;

fn frame(w: &mut FormaWindow) {
    w.invalidate();
    w.render();
    let _ = w.wait_event(1);
}

/// Счёт ПРИСТЫКОВАННЫХ детей. Перечисления детей в API нет (IDENTITY.md:312),
/// поэтому зонд — имя + геометрия: `forma_window_find_widget` резолвит имя и
/// detached-узла (forma_window.c:1308-1319 пробирает name_index до проверки
/// дерева; созданный, но не пристёгнутый виджет остаётся findable —
/// подтверждено счетчиками этого примера), а геометрия есть только у
/// узла в активном дереве. Число резолвящихся имён отдельно — `count_names`.
fn count_children(w: &mut FormaWindow, n: usize) -> usize {
    (0..n)
        .filter(|i| w.find_widget(&format!("dyn_child_{i}")).and_then(|x| x.get_bounds()).is_some())
        .count()
}

fn count_names(w: &mut FormaWindow, n: usize) -> usize {
    (0..n).filter(|i| w.find_widget(&format!("dyn_child_{i}")).is_some()).count()
}

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();

    let mut window = FormaWindowConfig { title: "Dynamic children".into(), width: 480, height: 340, root_color: FormaColor::from_hex("#12181f").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Ok(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 15.0) {
        assert!(window.set_font(&f).is_ok(), "forma_window_set_font");
    }

    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 14.0, spacing: 6.0] {
                FuiBox[name: "list", direction: FormaDirection::Vertical, spacing: 4.0] {
                    FuiLabel[name: "dyn_child_0", text: "строка 0"],
                    FuiLabel[name: "dyn_child_1", text: "строка 1"],
                    FuiLabel[name: "dyn_child_2", text: "строка 2"],
                },
                FuiButton[name: "add_btn", text: "+ строка", rounding: 6.0],
            }
        })
        .expect("forma_ui_build");
    frame(&mut window);

    let host = window.find_widget("list").expect("find(list)");
    let victim = window.find_widget("dyn_child_2").expect("find(dyn_child_2)");
    assert_eq!(count_children(&mut window, 8), 3, "исходное число детей");

    // Кнопка получает реальный обработчик клика — trampoline-механизм тот же,
    // что у подписки ниже. Без синтетического ввода он не сработает (лакуна).
    let clicks = Rc::new(RefCell::new(0usize));
    {
        let c = Rc::clone(&clicks);
        assert!(
            window.find_widget("add_btn").expect("find(add_btn)")
                .button_set_on_click(Some(move |_w| { *c.borrow_mut() += 1; })).is_ok(),
            "forma_button_set_on_click"
        );
    }

    // Новый ребёнок создаётся ЗАРАНЕЕ (detached): create в dispatch-контексте
    // к структуре дерева не обращается, но создаём его вне кадра — так честнее
    // по отношению к сценарию «добавить уже заготовленный узел».
    let spare = window
        .label_create(&FormaLabelConfig {
            name: Some(FormaText::from("dyn_child_3")),
            text: Some(FormaText::from("строка 3 (из обработчика)")),
            ..Default::default()
        })
        .expect("forma_label_create");
    // `forma_widget_is_detached` читает СОБСТВЕННЫЙ флаг скрытия пристыкованного
    // виджета и для widget вне дерева возвращает false (forma_widget.h:88-97,
    // forma_widget.c:568-575). «Ещё не добавлен» различается отсутствием
    // геометрии, а не detached-флагом.
    assert_eq!(spare.is_detached(), Some(false), "вне дерева is_detached=false по контракту");
    assert_eq!(spare.get_bounds(), None, "непристыкованный виджет не имеет геометрии");

    // Подписка: исполнится ВНУТРИ render (render_depth > 0) — реентерабельный
    // контекст обработчика. Наблюдаемые результаты кладём в Cell'ы наружу.
    let deliveries = Rc::new(RefCell::new(0usize));
    let add_from_handler = Rc::new(RefCell::new(None::<bool>));
    let delete_from_handler = Rc::new(RefCell::new(None::<bool>));
    let wants_add = Rc::new(RefCell::new(false));
    {
        let (d, a, del, wa, host, spare, victim) = (
            Rc::clone(&deliveries), Rc::clone(&add_from_handler),
            Rc::clone(&delete_from_handler), Rc::clone(&wants_add), host, spare, victim,
        );
        let sub = window.on(FormaEventType::WindowCloseRequested, move |mut ev| {
            *d.borrow_mut() += 1;
            ev.prevent_default(); // окно живёт дальше: кадры считаются вручную
            // ПЫТАЕМ добавить прямо из callback — контракт: отказ.
            *a.borrow_mut() = Some(host.add(&spare).is_err());
            // Удаляем из callback — контракт: отложенное принятие в конце кадра.
            *del.borrow_mut() = Some(victim.delete().is_ok());
            *wa.borrow_mut() = true;
        }).expect("on");
        assert_ne!(sub, 0, "forma_window_on вернул нулевой id");
    }

    // Кадр с доставкой: add из callback отклонён, delete принят отложенно.
    forma::diag::forma_diag_error_clear();
    window.request_close();
    window.invalidate();
    window.render();
    let _ = window.wait_event(1);

    assert_eq!(*deliveries.borrow(), 1, "формы доставки ожидалась одна доставка");
    assert_eq!(*add_from_handler.borrow(), Some(true),
               "forma_widget_add из dispatch обязан отклоняться");
    assert_eq!(*delete_from_handler.borrow(), Some(true),
               "forma_widget_delete из dispatch обязан приниматься отложенно");
    // Отказ наблюдаем в журнале: WIDGET_ADD_FAILED + cause LIFECYCLE.
    let e = forma::diag::forma_diag_error_last().expect("отказ add обязан быть в диагностике");
    assert_eq!(e.record.reason, forma::diag::FormaDiagReason::WIDGET_ADD_FAILED);
    assert_eq!(forma::diag::FormaDiagCause::from_value(e.record.value),
               forma::diag::FormaDiagCause::Lifecycle);
    forma::diag::forma_diag_error_clear();
    // Commit отложенного удаления — в конце того же кадра (замер
    // счётчики ниже: TREE_MUTATION_QUEUED+1, APPLIED+1, имя
    // мёртвого узла резолвится NULL уже после первого render). Счёт по одним
    // только именам эту проверку не видит: заранее созданный `spare` остаётся
    // findable, поэтому резолвящихся имён по-прежнему 3.
    assert_eq!(count_children(&mut window, 8), 2,
               "после кадра delete не применился (пристыкованные дети)");
    assert_eq!(count_names(&mut window, 8), 3,
               "резолвящихся имён должно быть 3: два приставленных + detached spare");
    assert!(!victim.is_alive(), "дескриптор удалённого виджета обязан стать мёртвым");
    assert!(window.find_widget("dyn_child_2").is_none(), "имя удалённого ребёнка занято");
    assert_eq!(*clicks.borrow(), 0, "клик без ввода быть не может (лакуна стенда)");
    assert!(window.is_open(), "prevent_default обязан удержать окно");
    println!("[ok] из callback: add = false (diag WIDGET_ADD_FAILED/LIFECYCLE), \
             delete = true (deferred), детей: 3 -> 2");

    // Легальный путь «добавить из обработчика»: флаг из callback + post.
    // Задача исполнится в drain-фазе следующего кадра (render_depth == 0) —
    // там forma_widget_add законен, и добавка попадает в этот же кадр.
    assert!(*wants_add.borrow(), "callback не оставил флаг");
    let added_in_task = Rc::new(RefCell::new(None));
    {
        let (flag, host, spare) = (Rc::clone(&added_in_task), host, spare);
        assert!(window.post(move || { *flag.borrow_mut() = Some(host.add(&spare)); }).is_ok(),
                "forma_window_post из основного потока");
    }
    frame(&mut window);
    assert_eq!(*added_in_task.borrow(), Some(Ok(())),
               "forma_widget_add в drain-фазе posted-задачи отказал");
    assert_eq!(count_children(&mut window, 8), 3, "после add из задачи детей не стало 3");
    let live = window.find_widget("dyn_child_3").expect("find(dyn_child_3)");
    let b = live.get_bounds().expect("bounds добавленного из задачи");
    assert!(b.width > 1.0 && b.height > 1.0, "новая строка не попала в раскладку: {b:?}");
    println!("[ok] post: add в drain-фазе -> детей 2 -> 3, bounds {}x{}", b.width, b.height);

    // Декларативный путь той же мутации: `ui_add` материализует ui!-поддерево
    // под живым виджетом (forma_ui_add) и возвращает корень добавленного.
    let added_root = Rc::new(RefCell::new(None::<Widget>));
    {
        let (flag, host) = (Rc::clone(&added_root), host);
        assert!(window.post(move || {
            let root = host
                .ui_add(ui! { FuiLabel[name: "dyn_child_4", text: "строка 4 (ui_add)"] })
                .expect("forma_ui_add");
            *flag.borrow_mut() = Some(root);
        }).is_ok(), "forma_window_post (ui_add)");
    }
    frame(&mut window);
    let added = added_root.borrow().as_ref().copied().expect("ui_add не вернул корень");
    assert_eq!(count_children(&mut window, 8), 4, "после ui_add детей не стало 4");
    let ab = added.get_bounds().expect("bounds корня ui_add");
    assert!(ab.width > 1.0 && ab.height > 1.0, "ui_add-поддерево не в раскладке: {ab:?}");
    println!("[ok] ui_add: поддерево под list -> детей 3 -> 4, корень {}x{}", ab.width, ab.height);

    window.request_close();
    drop(window);
    assert_eq!(*clicks.borrow(), 0, "уничтожение окна не должно порождать клики");
    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "реестр дескрипторов не вернулся к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex09_dynamic_children");
}
