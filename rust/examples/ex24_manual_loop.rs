//! Пример 24: ручной цикл событий без `window.run()`.
//!
//! Постановка задачи ссылается на `forma_window_poll_events` — в ядре такой функции
//! нет (это гэп плана/SDK, зафиксирован в отчёте). Единственный примитив
//! опроса — `forma_window_wait_event(timeout)`: true = «есть события или
//! окно просит перерисовку», false = таймаут. Ручной цикл =
//! invalidate → wait_event(короткий таймаут) → render; очереди задач
//! (`forma_window_post_with_dtor`) исполняются внутри render.
//!
//! Проверяемые числа: доля wait_event=true сразу после invalidate (контракт
//! invalidate — разбудить wait_event), число исполненных задач == числу
//! постов, is_open остаётся true без run(), конечность цикла.
//!
//! Кадров — ровно 4 и drains-цикл ≤8, окно не показывается.
//! C-двойник: `tests/rust_twins/twin_ex24_manual_loop.c`.

use std::cell::Cell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — manual loop".into(), width: 420, height: 300, root_color: FormaColor::from_hex("#070b18").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let base = forma::handle_count();
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Ok(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 16.0) {
        assert!(window.set_font(&f).is_ok(), "forma_window_set_font");
    } else {
        eprintln!("[skip] шрифт не найден");
    }
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0] {
                FuiLabel[name: "tick", text: "manual", width: FormaSize::Fill],
            }
        })
        .expect("forma_ui_build");

    let ticks = Rc::new(Cell::new(0u32));

    // Ровно четыре итерации ручного цикла: никаких run(), никаких бесконечных
    // while. Ждём «событие или грязный кадр» с таймаутом 5 мс.
    let mut woke = 0u32;
    let mut timed_out = 0u32;
    for frame in 0..4u32 {
        window.invalidate();
        // Контракт invalidate: wait_event обязан проснуться (true) немедленно.
        let need = window.wait_event(5);
        if need {
            woke += 1;
        } else {
            timed_out += 1;
        }
        let h = Rc::clone(&ticks);
        let posted = window.post(move || h.set(h.get() + 1));
        assert!(posted.is_ok(), "post задачи в кадре {frame} отказал");
        window.render();
    }
    println!("[ok] manual cycle: 4 frame(s), wait_event woke={woke} timeout={timed_out}");
    assert_eq!(woke, 4, "invalidate не будит wait_event — контракт нарушен");
    assert_eq!(ticks.get(), 4, "задачи post исполнились не в render-цикле: {}", ticks.get());

    // Таймаут без invalidate: спящий опрос возвращает false (окно не просит
    // перерисовки) — тот же примитив работает как poll(2)-аналог.
    let idle = window.wait_event(5);
    println!("[ok] idle wait_event(5) = {idle} (без invalidate)");
    assert!(!idle, "чистое окно не должно будить poll");

    // Окно живо без run(): флаг open не зависит от наличия главного цикла.
    assert!(window.is_open(), "окно закрылось без request_close");
    let rb = window.get_root().expect("root").get_bounds().expect("bounds(root)");
    println!("[ok] root still laid out without run(): {:.0}x{:.0}", rb.width, rb.height);
    assert!(rb.width > 100.0);

    // Дрейн-цикл после request_close: детерминированное угасание open.
    window.request_close();
    let mut drained = 0;
    while window.is_open() && drained < 8 {
        let _ = window.wait_event(10);
        window.render();
        drained += 1;
    }
    println!("[ok] drained to close in {drained} iteration(s)");
    assert!(!window.is_open(), "ручной дрейн не закрыл окно после request_close");

    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex24_manual_loop");
}
