//! Разовая приёмка изменения размера основного окна (решение D13=B).
//!
//! Пробел: у ядра нет публичного сеттера размера основного окна, а SDL3
//! статически внутри образа и не экспортируется, поэтому ни одна батарея не
//! может изменить размер боевого окна. Приёмка закрывается живым прогоном под
//! `FORMA_ACCEPT_RESIZE` — по умолчанию тест мгновенно скипается и не появляется
//! ни в CI, ни в `battery.py`.
//!
//! Запуск (из любого каталога — переменные подхватывает `rust/tools/battery.py`).
//! Контур обязан быть боевым и по каталогу, и по имени образа: `kernel.resolve()`
//! приоритетно отдаёт `build/<preset>/tests` + `forma_test_shared`, а на нём окно
//! создаётся скрытым и ресайз не состоится:
//!   FORMA_KERNEL_DIR=build/windows-release FORMA_KERNEL_LIB=FormaGUI \
//!       FORMA_ACCEPT_RESIZE=maximize python rust/tools/battery.py test resize_acceptance
//!   FORMA_KERNEL_DIR=build/windows-release FORMA_KERNEL_LIB=FormaGUI \
//!       FORMA_ACCEPT_RESIZE=drag RUST_NOCAP=1 python rust/tools/battery.py test resize_acceptance
//!
//! Имя образа фиксируется на линковке, а не в окружении прогона: если cargo не
//! пересобрал тест, `FORMA_KERNEL_LIB` расходится с фактическим импортом exe.
//! Поэтому `battery.py` сверяет таблицу импортов собранного бинарника и печатает
//! строку `КОНТУР` в лог и в сводку; при расхождении прогон считается упавшим.
//!
//! Лог прогона — `build/rust-gates/RESIZE_ACCEPTANCE.log`, и следующий
//! `battery.py both` его перезаписывает скипнутым прогоном, поэтому приёмку после
//! снятия архивируют (`cp …/RESIZE_ACCEPTANCE.log …/RESIZE_MAXIMIZE.log`).
//!
//! `maximize` — автоматическая ветка: `forma_window_maximize` даёт настоящий
//! OS-ресайз без участия человека. `drag` — ветка для ручной приёмки: окно
//! показывается, прогон мигает кнопкой на панели задач и ждёт до 90 с, пока
//! пользователь перетащит рамку, и проверяет то же по фактически увиденному
//! новому размеру. Если за это время рамку не тронули, печатается
//! `VERDICT resize_acceptance: NOT RUN` и тест завершается без провала —
//! отсутствие действия оператора не является нарушением контракта слоя. Строки
//! `[accept]` печатаются только под `RUST_NOCAP=1` (иначе cargo проглатывает вывод
//! пройденного теста, и в логе нечем доказывать замер).
//!
//! Что именно закреплено: дескриптор V3 переживает изменение размера (id тот
//! же, виджет резолвится), компоновка перетекает под новый клиент (заливной
//! ребёнок растёт вместе с root и держит padding), слойные записи (payload'ы и
//! попапы) не растут от ресайза, restore возвращает геометрию.

use forma::handle_count;
use forma::prelude::*;

const W0: i32 = 520;
const H0: i32 = 360;
const PADDING: f32 = 20.0;
/// Потолок ожидания ответа оконного менеджера: 600 кадров по ~16 мс.
const POLL_FRAMES: usize = 600;

/// Счётчик и последняя пара WINDOW_RESIZED: подписка window-level, потому что
/// именно доставка события — первое звено цепочки «рамка → клиент → расчёт».
static RESIZES: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);
static LAST_W: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);
static LAST_H: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);

fn tree() -> Tree {
    Tree::new(
        FuiBox::new()
            .name("root")
            .direction(FormaDirection::Vertical)
            .padding(PADDING)
            .spacing(8.0)
            .background(FormaColor::try_from("#181a22").unwrap())
            .add(FuiBox::new().name("band").width(FormaSize::fill()).height(40.0)
                .background(FormaColor::try_from("#2878ff").unwrap()))
            .add(FuiBox::new().name("fill").width(FormaSize::fill()).height(FormaSize::fill())
                .background(FormaColor::try_from("#787a8c").unwrap())),
    )
}

/// Один кадр: пересчёт и доставка событий с коротким таймаутом.
fn frame(w: &mut FormaWindow, ms: u32) {
    w.invalidate();
    w.render();
    let _ = w.wait_event(ms);
}

fn root_of(w: &mut FormaWindow) -> Widget {
    w.get_root().expect("forma_window_get_root")
}

fn sized(w: &mut FormaWindow) -> bool {
    let r = root_of(w);
    let b = r.get_bounds().expect("bounds(root)");
    b.width > W0 as f32 - 1.0 && b.height > H0 as f32 - 1.0
}

#[test]
fn main_window_resize_keeps_descriptors_and_reflows_layout() {
    let mode = std::env::var("FORMA_ACCEPT_RESIZE").unwrap_or_default();
    if mode.is_empty() {
        println!("SKIP resize_acceptance: FORMA_ACCEPT_RESIZE не задан (разовая приёмка, D13=B)");
        return;
    }
    assert!(mode == "maximize" || mode == "drag",
        "FORMA_ACCEPT_RESIZE принимает maximize или drag, получено {mode:?}");

    // Приёмка возможна только на production-образе. `FORMA_TEST_WINDOWS_HIDDEN`
    // — это compile-определение инструментированной сборки
    // (`tests/CMakeLists.txt:46`): окно создаётся с SDL_WINDOW_HIDDEN, а
    // логический флаг `hidden` у root при этом false, поэтому `show()` — no-op
    // (`forma_window.c:1531`), поверхность не видна и maximize меняет флаг, не
    // размер клиента. На боевом образе окно показывается по-настоящему.
    let lib = std::env::var("FORMA_KERNEL_LIB").unwrap_or_default();
    assert!(lib == "FormaGUI" || lib.is_empty(),
        "FORMA_ACCEPT_RESIZE требует production-контур: задайте FORMA_KERNEL_LIB=FormaGUI \
         (на {lib} окно остаётся невидимым, ресайз не состоится)");

    let base = handle_count();
    let mut w = FormaWindowConfig { title: "FormaGUI — D13 resize acceptance".into(), width: W0, height: H0, resizable: forma_bool(true), ..Default::default() }
        .create()
        .expect("forma_window_create");

    w.ui_build(tree()).expect("forma_ui_build");
    w.on(FormaEventType::WindowResized, |e| {
        if let Some((x, y)) = e.size() {
            LAST_W.store(x as usize, std::sync::atomic::Ordering::Relaxed);
            LAST_H.store(y as usize, std::sync::atomic::Ordering::Relaxed);
            RESIZES.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
        }
    })
    .expect("forma_window_on");
    for _ in 0..30 {
        frame(&mut w, 1);
    }
    assert!(sized(&mut w), "окно не разложено в исходный размер");

    // Дескрипторы снимаются ДО ресайза: весь смысл приёмки в том, что они
    // переживают перестройку компоновки под новый клиент.
    let root = root_of(&mut w);
    let band = w.find_widget("band").expect("find(band)");
    let fill = w.find_widget("fill").expect("find(fill)");
    let (id_root, id_band, id_fill) = (root.get_id(), band.get_id(), fill.get_id());
    let b0 = root.get_bounds().unwrap();
    let f0 = fill.get_bounds().unwrap();
    let hc0 = handle_count();
    println!("[accept] до: root {}x{} @ {},{} · fill {}x{} · handles {hc0}",
        b0.width, b0.height, b0.x, b0.y, f0.width, f0.height);

    w.show();
    for _ in 0..30 {
        frame(&mut w, 16);
    }

    if mode == "maximize" {
        assert!(w.maximize().is_ok(), "forma_window_maximize отказал");
    } else {
        // Руками: рамку тянут один раз, поэтому бюджет ожидания — 90 с, а не
        // «секунды на реакции»; heartbeat показывает, что прогон жив и ждёт.
        // Поднять окно над другими слой не умеет (публичного API позиционирования
        // нет), поэтому мигает кнопкой на панели задач: `forma_window_flash`.
        let _ = w.flash(FormaFlashOperation::UntilFocused);
        println!("[accept] окно «{}» на экране — потяните его нижний правый угол \
                  вправо-вниз (жду до 90 с)…", "FormaGUI — D13 resize acceptance");
        let deadline = std::time::Instant::now() + std::time::Duration::from_secs(90);
        let mut last_report = std::time::Instant::now();
        let mut dragged = false;
        while std::time::Instant::now() < deadline {
            frame(&mut w, 16);
            let b = root_of(&mut w).get_bounds().unwrap();
            if (b.width - b0.width).abs() > 8.0 || (b.height - b0.height).abs() > 8.0 {
                dragged = true;
                break;
            }
            if last_report.elapsed().as_secs() >= 10 {
                println!("[accept] всё ещё {}x{} — тяните рамку, осталось {} с",
                    b.width, b.height,
                    (deadline - std::time::Instant::now()).as_secs());
                last_report = std::time::Instant::now();
            }
        }
        if !dragged {
            // Молчание оператора — не нарушение контракта слоя, а несостоявшаяся
            // приёмка. Паниковать здесь значит смешивать «проверка не проведена»
            // с «проверка провалена», поэтому явный NOT RUN и выход без assert'ов.
            println!("VERDICT resize_acceptance: NOT RUN (drag: за 90 с рамку не \
                      тянули; WINDOW_RESIZED={}, ресайз не наблюдался)",
                RESIZES.load(std::sync::atomic::Ordering::Relaxed));
            w.request_close();
            drop(w);
            return;
        }
    }

    // Ждём, пока компоновка догонит новый клиент.
    let mut grown = None;
    let mut widest = 0.0f32;
    for _ in 0..POLL_FRAMES {
        frame(&mut w, 16);
        let b = root_of(&mut w).get_bounds().unwrap();
        widest = widest.max(b.width);
        if b.width > b0.width + 8.0 && b.height > b0.height + 8.0 {
            grown = Some(b);
            break;
        }
    }
    let grown = grown.unwrap_or_else(|| panic!(
        "компоновка не догнала новый клиент: root вырос меньше чем на 8 px по какой-то \
         из осей (state={:?}, WINDOW_RESIZED={}, последняя пара {}x{}, \
         root макс. ширина {widest} при исходной {})",
        w.get_state(),
        RESIZES.load(std::sync::atomic::Ordering::Relaxed),
        LAST_W.load(std::sync::atomic::Ordering::Relaxed),
        LAST_H.load(std::sync::atomic::Ordering::Relaxed),
        b0.width));

    // 1) Дескрипторы живы и остаются собой.
    assert!(root.is_alive() && band.is_alive() && fill.is_alive(),
        "дескриптор не пережил изменение размера");
    assert_eq!(root_of(&mut w).get_id(), id_root, "id root изменился");
    assert_eq!(w.find_widget("band").expect("band после ресайза").get_id(), id_band);
    assert_eq!(w.find_widget("fill").expect("fill после ресайза").get_id(), id_fill);

    // 2) Перетекание: заливной ребёнок держит padding по ширине и растёт.
    let band = w.find_widget("band").unwrap();
    let fill = w.find_widget("fill").unwrap();
    let fb = fill.get_bounds().unwrap();
    let bb = band.get_bounds().unwrap();
    assert!((fb.width - (grown.width - 2.0 * PADDING)).abs() <= 1.0,
        "залив не держит padding: fill {} при root {}", fb.width, grown.width);
    assert!(fb.width > f0.width + 8.0, "залив не вырос по ширине: {} -> {}", f0.width, fb.width);
    assert!(fb.height > f0.height, "залив не вырос по высоте: {} -> {}", f0.height, fb.height);
    assert!((bb.width - fb.width).abs() <= 1.0, "сосед по ширине разошёлся с заливом");
    println!("[accept] перетекание {}: root {}x{} · fill {}x{} · band {}",
        if mode == "maximize" { "maximize" } else { "drag" },
        grown.width, grown.height, fb.width, fb.height, bb.width);

    // 3) Ресайз не заводит слойных записей: счётчик — payload'ы обработчиков и
    // попапы (`handle::handle_count`), дескрипторы значениями `(окно, id)` и не
    // учитываются.
    assert_eq!(handle_count(), hc0, "слойные записи выросли от изменения размера");

    if mode == "maximize" {
        assert!(w.restore().is_ok(), "forma_window_restore отказал");
        let mut back = None;
        for _ in 0..POLL_FRAMES {
            frame(&mut w, 16);
            let b = root_of(&mut w).get_bounds().unwrap();
            if (b.width - b0.width).abs() <= 1.0 && (b.height - b0.height).abs() <= 1.0 {
                back = Some(b);
                break;
            }
        }
        let b = back.expect("restore не вернул исходный клиент");
        assert!(root.is_alive() && fill.is_alive(), "дескрипторы после restore");
        println!("[accept] restore: root {}x{}", b.width, b.height);
    }

    w.request_close();
    drop(w);
    assert_eq!(handle_count(), base, "слойные записи не вернулись к базе {base}");
    println!("VERDICT resize_acceptance: PASS ({}: слойных записей после закрытия {base}, \
             идентичность пережила ресайз)",
        if mode == "maximize" { "maximize+restore" } else { "drag" });
}
