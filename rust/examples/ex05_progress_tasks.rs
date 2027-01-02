//! Пример 05: индикатор задачи + posted-задачи окна.
//!
//! Проверяются три контракта ядра:
//!  • `forma_progress_set` нормализует значение в диапазон (`forma_clampf`) и
//!    частичный set не трогает соседние поля;
//!  • `forma_window_post_with_dtor` исполняется в UI-потоке в начале ближайшего
//!    `forma_window_render` — ДО открытия кадра, поэтому структурные мутации
//!    (forma_widget_add, forma_*_set) законны и видны уже в этом кадре
//!    (forma_window.h:163-167);
//!  • «исполнить один раз или отменить»: тело снятой очереди вызывается ровно
//!    один раз, а при уничтожении окна невыполненные задачи освобождаются через
//!    dtor (`forma_window_tasks_drop`, POST_TASK_DROPPED) — счётчик Drop'ов это
//!    показывает. Отмена работы флагом — пользовательский паттерн: ядро задачу
//!    исполнит всегда, отменить можно только её действие.
//!
//! Гэп: отказ `forma_window_post_with_dtor` (`window == NULL`, `task == NULL`,
//! `destroy_pending`) из безопасного слоя ненаблюдаем — `FormaWindow::post` всегда
//! получает валидное окно. Отказ показан в C-двойнике.
//!
//! Кадров — конечное число, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex05_progress_tasks.c`.

use forma::prelude::*;
use std::cell::RefCell;
use std::rc::Rc;

/// Payload задачи: его Drop — это dtor из `forma_window_post_with_dtor`.
/// Счётчик показывает, что освобождение произошло ровно один раз: либо после
/// исполнения тела, либо при снятии очереди на уничтожении окна.
struct Payload {
    drops: Rc<RefCell<usize>>,
    runs: Rc<RefCell<usize>>,
}

impl Drop for Payload {
    fn drop(&mut self) {
        *self.drops.borrow_mut() += 1;
    }
}

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();

    let mut window = FormaWindowConfig {
        title: "Build task".into(),
        width: 460,
        height: 280,
        root_color: FormaColor::from_hex("#0d1117").unwrap(),
        ..Default::default()
    }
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
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 8.0] {
                FuiProgress[name: "pg", min: 0.0, max: 100.0, value: 0.0, width: FormaSize::Fill,
                            height: 10.0, fill_color: [40u8, 160, 90], rounding: 5.0],
                FuiLabel[name: "stage", text: "idle"],
            }
        })
        .expect("forma_ui_build");

    window.invalidate();
    window.render();
    let _ = window.wait_event(1);

    let pg = window.find_widget("pg").expect("find(pg)");
    let stage = window.find_widget("stage").expect("find(stage)");

    // 1. Эхо декларации и нормализация значения ядром.
    let decl = pg.progress_get().expect("forma_progress_get");
    assert_eq!((decl.min, decl.max, decl.value), (Some(forma_float(0.0)), Some(forma_float(100.0)), Some(forma_float(0.0))));
    assert!(pg.progress_set(&FormaProgressConfig { value: Some(forma_float(40.0)), ..Default::default() }).is_ok());
    let mid = pg.progress_get().unwrap();
    assert_eq!((mid.min, mid.max, mid.value), (Some(forma_float(0.0)), Some(forma_float(100.0)), Some(forma_float(40.0))),
               "частичный set не должен менять границу");
    // Выше максимала и ниже минимума: ядро формально clamp'ит значение (forma_progress.c:107).
    assert!(pg.progress_set(&FormaProgressConfig { value: Some(forma_float(150.0)), ..Default::default() }).is_ok());
    assert_eq!(pg.progress_get().unwrap().value, Some(forma_float(100.0)), "верхний clamp не сработал");
    assert!(pg.progress_set(&FormaProgressConfig { value: Some(forma_float(-5.0)), ..Default::default() }).is_ok());
    assert_eq!(pg.progress_get().unwrap().value, Some(forma_float(0.0)), "нижний clamp не сработал");
    println!("[ok] progress: декларация 0 в [0..100], set -> {}, clamp(150) -> 100, clamp(-5) -> 0",
             mid.value.unwrap().value);

    // 2. Структурная мутация из posted-задачи: добавление.detach'а в живой корень.
    let root = window.get_root().expect("forma_window_get_root");
    let task_row = window
        .label_create(&FormaLabelConfig {
            name: Some(FormaText::from("from_task")),
            text: Some(FormaText::from("строка из задачи")),
            ..Default::default()
        })
        .expect("forma_label_create");
    // `forma_widget_is_detached` читает СОБСТВЕННЫЙ флаг скрытия пристыкованного
    // виджета и для widget вне дерева возвращает false (forma_widget.h:88-97,
    // forma_widget.c:568-575). «Ещё не добавлен» различается отсутствием
    // геометрии, а не detached-флагом.
    assert_eq!(task_row.is_detached(), Some(false), "вне дерева is_detached=false по контракту");
    assert_eq!(task_row.get_bounds(), None, "непристыкованный виджет не имеет геометрии");

    let added = Rc::new(RefCell::new(None));
    let model = Rc::new(RefCell::new(0u32));
    let (r1, r2) = (Rc::clone(&added), Rc::clone(&model));
    assert!(window.post(move || {
        // Задача исполняется до открытия кадра: отсюда легальны и add, и *_set.
        *r1.borrow_mut() = Some(root.add(&task_row).is_ok());
        *r2.borrow_mut() += 1;
    }).is_ok(), "forma_window_post_with_dtor");

    window.invalidate();
    window.render();
    let _ = window.wait_event(1);
    assert_eq!(*added.borrow(), Some(true), "forma_widget_add из задачи отказал");
    assert_eq!(*model.borrow(), 1, "задача исполнена не один раз");
    // Видимость в том же кадре: у добавленного узла уже есть геометрия.
    let live = window.find_widget("from_task").expect("find(from_task) после задачи");
    let b = live.get_bounds().expect("forma_widget_get_bounds из задачи");
    assert!(b.width > 1.0 && b.height > 1.0, "мутация не попала в кадр: {b:?}");
    println!("[ok] post: add исполнен до открытия кадра, bounds = {}x{}", b.width, b.height);

    // 3. Отмена флагом: ядро исполнит задачу всегда, отменяется её действие.
    let cancel = Rc::new(RefCell::new(false));
    let work = Rc::new(RefCell::new(0usize));
    let (c, w) = (Rc::clone(&cancel), Rc::clone(&work));
    assert!(window.post(move || {
        if *c.borrow() {
            return; // задача отменена владельцем до начала кадра
        }
        *w.borrow_mut() += 1;
        let _ = stage.label_set(&FormaLabelConfig {
            text: Some(FormaText::from("работа отменена не была")), ..Default::default() });
    }).is_ok());
    *cancel.borrow_mut() = true;
    window.invalidate();
    window.render();
    assert_eq!(*work.borrow(), 0, "отменённая флагом задача выполнила работу");
    println!("[ok] отмена флагом: задача исполнена, действие пропущено (работа = 0)");

    // 4. Снятие очереди: dtor обязан вызываться ровно один раз на теле,
    // которое никогда не выполнится (окно уничтожается с незакрытой очередью).
    let drops = Rc::new(RefCell::new(0usize));
    let runs = Rc::new(RefCell::new(0usize));
    for _ in 0..2 {
        let payload = Payload { drops: Rc::clone(&drops), runs: Rc::clone(&runs) };
        assert!(window.post(move || {
            *payload.runs.borrow_mut() += 1;
        }).is_ok(), "post отменённой пары");
    }
    // Кадр не поднимается: обе задачи уходят в teardown очереди.

    window.request_close();
    drop(window);
    assert_eq!(*runs.borrow(), 0, "снятая задача всё равно исполнилась");
    assert_eq!(*drops.borrow(), 2, "dtor вызван не ровно один раз на задачу");
    println!("[ok] teardown очереди: исполнено = 0, dtor = {} (по одному на задачу)",
             *drops.borrow());

    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "реестр дескрипторов не вернулся к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex05_progress_tasks");
}
