//! Пример 22: жизненный цикл окна целиком.
//!
//! create → заголовок → состояния (minimize/maximize/restore + `state()` эхо)
//! → `forma_window_post_with_dtor` (через `window.post`: задача исполняется
//! ровно один раз в цикле рендера) → `request_close` → детерминированное
//! падение флага open внутри wait_event/render (forma_window.c:1009-1095 —
//! `->open` выставляется в false при should_close) → drop → реестр чист.
//!
//! На headless-сеаме (FORMA_TEST_WINDOWS_HIDDEN) сами переходы min/max могут
//! отклоняться платформой — их результат ПЕЧАТАЕТСЯ, но не ассертится;
//! ассертятся контракты, не зависящие от оконного менеджера: post-исполнение,
//! подписки, угасание is_open после request_close, освобождение реестра.
//!
//! Кадров — не более 6+8, окно не показывается.
//! C-двойник: `tests/rust_twins/twin_ex22_window_lifecycle.c`.

use std::cell::Cell;
use std::rc::Rc;

use forma::prelude::*;

fn main() {
    let mut window = FormaWindowConfig { title: "Andromeda — lifecycle".into(), width: 500, height: 380, resizable: forma_bool(true), root_color: FormaColor::from_hex("#0b1020").unwrap(), ..Default::default() }
        .create()
        .expect("forma_window_create");

    let base = forma::handle_count();
    assert!(window.is_open(), "новое окно закрыто");
    println!("[ok] state after create = {:?}", window.get_state());
    window
        .ui_build(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 12.0] {
                FuiLabel[name: "status", text: "nominal", width: FormaSize::Fill],
            }
        })
        .expect("forma_ui_build");
    let root = window.get_root().expect("forma_window_get_root");
    // До первого завершённого render геометрии нет: forma_widget_get_bounds
    // обязан вернуть false (LAY-38, forma_widget.h:189-196).
    assert_eq!(root.get_bounds(), None, "bounds до первого кадра обязан отсутствовать");
    window.invalidate();
    window.render();
    let rb = root.get_bounds().expect("bounds(root) после render");
    println!("[ok] root client rect = {:.0}x{:.0}", rb.width, rb.height);

    // Заголовок/прогресс/флеш — канал обязан принять вызов на живом окне.
    assert!(window.set_title("Andromeda — lifecycle (renamed)").is_ok(), "forma_window_set_title");
    let pr = window.set_progress_value(0.5).is_ok();
    let ps = window.set_progress_state(FormaProgressState::Normal).is_ok();
    let fl = window.flash(FormaFlashOperation::Cancel).is_ok();
    println!("[ok] progress_value(0.5)={pr} progress_state(Normal)={ps} flash(Cancel)={fl}");

    // Подписки на lifecycle-события (4 из 21 типов).
    let mut ids = Vec::new();
    for ty in [FormaEventType::WindowMinimized, FormaEventType::WindowMaximized,
               FormaEventType::WindowRestored, FormaEventType::WindowCloseRequested] {
        let id = window.on(ty, move |_ev| {}).expect("on");
        println!("[ok] on({ty:?}) → sub id {id}");
        assert_ne!(id, 0, "forma_window_on({ty:?}) отказал");
        ids.push(id);
    }

    // Переходы состояний: результат и эхо печатаются (на hidden-сеаме WM
    // вправе отказать), цикл обязан пережить любой исход.
    let m = window.minimize().is_ok();
    let s_min = window.get_state();
    let x = window.maximize().is_ok();
    let s_max = window.get_state();
    let r = window.restore().is_ok();
    let s_res = window.get_state();
    println!("[ok] minimize={m} state={s_min:?}; maximize={x} state={s_max:?}; restore={r} state={s_res:?}");
    assert_eq!(window.is_open(), true, "переходы состояний закрыли окно");

    // post с dtor: инкремент счётчика; контракт SDK — исполнение ровно один
    // раз либо отмена (dtor), никогда оба.
    let runs = Rc::new(Cell::new(0u32));
    let h = Rc::clone(&runs);
    assert!(window.post(move || h.set(h.get() + 1)).is_ok(), "forma_window_post_with_dtor отказал");
    let h = Rc::clone(&runs);
    assert!(window.post(move || h.set(h.get() + 1)).is_ok(), "второй post отказал");
    for _ in 0..6 {
        window.invalidate();
        window.render();
        let _ = window.wait_event(1);
        if runs.get() >= 2 {
            break;
        }
    }
    println!("[ok] posted tasks executed = {} (постили 2)", runs.get());
    assert_eq!(runs.get(), 2, "задачи post не исполнились в цикле рендера ровно по разу");

    // request_close: флаг open гаснет детерминированно внутри wait_event/render.
    window.request_close();
    let mut frames_to_close = 0usize;
    while window.is_open() && frames_to_close < 8 {
        let _ = window.wait_event(10);
        window.render();
        frames_to_close += 1;
    }
    println!("[ok] is_open=false через {frames_to_close} кадров после request_close");
    assert!(!window.is_open(), "окно не умерло за 8 кадров после request_close");

    drop(window);
    assert_eq!(forma::handle_count(), base, "реестр не вернулся к базе {base}");
    println!("[ok] handles after teardown = {} (base {base})", forma::handle_count());
    println!("PASS ex22_window_lifecycle");
}
