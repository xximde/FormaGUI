//! Многооконность FormaGUI в терминах штатной архитектуры.
//!
//! Модель ядра: ОДНО основное окно на runtime плюс N спутников
//! (`forma_floatwin_create` / `forma_ui_floatwin`). Каждый спутник — полноценное
//! `FormaWindow` со своим деревом, индексом имён, фокусом, очередью задач и
//! подписками (`forma_window_internal.h:154-162`, `forma_window.c:460-464`);
//! владелец — только root, уничтожение root каскадное, спутник спутника запрещён
//! (`forma_floatwin.h:14-61`, `CHANGELOG.md:191-236`). Отказ второго основного
//! окна (`WINDOW_RUNTIME_ALREADY_ACTIVE`, `forma_window.c:365-372`) — штатное
//! поведение, и оно закреплено здесь как проверка контракта, а не как блокер.
//!
//! Слой отдаёт спутника владеющей обёрткой `FormaWindow`; уничтожение — `Drop`
//! обёртки либо смерть владельца ядром, после которой обёртка инертна.
//!
//! Окна не показываются на экран: кадры и layout выполняются на скрытом окне
//! (гейт — явный флаг `hidden`), поэтому прогон не перехватывает фокус и мышь
//! (замечание владельца 5 и `proj-test-no-mouse-interception`). Спутники
//! создаются скрытыми по контракту ядра, `focusable = false` дополнительно
//! снимает притязание на клавиатурный фокус.
//!
//! Батарея однопоточна (`--test-threads=1`): runtime — процессный синглтон,
//! поэтому каждая тест-функция закрывает свой цикл окна.

use forma::handle_count;
use forma::prelude::*;
use std::cell::Cell;
use std::rc::Rc;
use std::sync::atomic::{AtomicUsize, Ordering};

static SAT_DROPS: AtomicUsize = AtomicUsize::new(0);

struct Counted;
impl Drop for Counted {
    fn drop(&mut self) {
        SAT_DROPS.fetch_add(1, Ordering::SeqCst);
    }
}

fn root_window(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 520, height: 400, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn sat_cfg(tag: &str, w: i32, h: i32) -> FormaFloatWinConfig {
    FormaFloatWinConfig {
        window: FormaWindowConfig { title: tag.into(), width: w, height: h, ..Default::default() },
        focusable: forma_bool(false),
    }
}

/// Дерево с payload'ом, по которому видно фактическое освобождение userdata.
fn counted_tree(tag: &str) -> Tree {
    let seen = Some(Counted);
    Tree::new(
        FuiBox::new()
            .name(tag)
            .direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name(format!("{tag}_row")).text("row"))
            .add(FuiComponent::new().component(FormaUIComponent::new(seen, |_, _| Ok(())))),
    )
}

// --- 1. Штатный контракт: второе основное окно отвергается -------------------

/// Отказ второго независимого основного окна — не дефект: runtime активен,
/// многооконность обеспечивается спутниками. После уничтожения первого окна
/// создаётся новое (runtime-цикл возобновляется).
#[test]
fn second_primary_window_refused_as_contract() {
    let first = root_window("mw-primary");
    assert!(first.is_open());
    let again = FormaWindowConfig { title: "mw-second-primary".into(), width: 320, height: 240, ..Default::default() }.create();
    assert!(again.is_err(), "второе основное окно обязано отвергаться (forma_window.c:365-372)");
    drop(first);
    let next = root_window("mw-primary-restarted");
    assert!(next.is_open(), "runtime после закрытия цикла не возобновился");
}

// --- 2. Жизненный цикл спутника --------------------------------------------

/// Создание → скрыт по контракту → show → кадры через каскад владельца →
/// закрытие → повторное создание.
#[test]
fn satellite_lifecycle_create_show_render_close_recreate() {
    let mut w = root_window("mw-lifecycle");
    w.ui_build(counted_tree("mw_life_root")).expect("базовый root");
    w.render();

    let mut s = w.floatwin_create(&sat_cfg("mw-sat-1", 240, 180)).expect("forma_floatwin_create");
    assert!(s.is_floatwin(), "forma_floatwin_get_owner не опознал спутника");
    assert!(s.is_hidden(), "спутник обязан рождаться скрытым (forma_window.c:482)");
    assert!(s.is_open(), "спутник создан, но не открыт");
    s.ui_build(counted_tree("mw_life_sat")).expect("сборка дерева спутника");
    s.show();
    assert!(!s.is_hidden(), "show не снял запрошенную скрытость");
    assert!(s.floatwin_set_position(FormaPos::Px(16.0), FormaPos::Px(24.0)).is_ok(), "forma_floatwin_set_position");
    assert!(s.floatwin_set_size(260, 200).is_ok(), "forma_floatwin_set_size");
    // Каскад: кадр владельца рисует и спутников (forma_window.c:915-934).
    w.render();
    w.render();
    {
        let root = s.get_root().expect("корень спутника после кадров");
        let b = root.get_bounds().expect("bounds корня спутника");
        assert!(b.width > 0.0 && b.height > 0.0, "спутник не отlayoutан каскадом: {b:?}");
    }
    // Прямой рендер спутника контракт разрешён и не должен ломать состояние.
    s.render();
    w.render();

    // Закрытие спутника — уничтожение его обёртки.
    drop(s);
    // Повторное создание после уничтожения — штатная операция.
    let mut s2 = w.floatwin_create(&sat_cfg("mw-sat-2", 200, 160)).expect("re-create спутника");
    s2.show();
    w.render();
    assert!(w.is_open() && s2.is_open(), "второй спутник не открылся");
}

// --- 3. Принадлежность виджетов окнам и корректность V3-дескрипторов --------

/// Спутник — отдельная область имён и отдельное дерево: одинаковые имена в
/// владельце и спутнике дают разные живые объекты, дескриптор разрешается только
/// в своём окне, межоконные структурные операции отвергаются ядром.
#[test]
fn widget_ownership_and_descriptor_scoping_across_windows() {
    let mut w = root_window("mw-own");
    w.ui_build(Tree::new(
        FuiBox::new().name("shared").direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name("row").text("root row")),
    )).expect("root окна");
    w.render();

    let mut s = w.ui_floatwin(sat_cfg("mw-own-sat", 260, 200), Tree::new(
        FuiBox::new().name("shared").direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name("row").text("sat row")),
    )).expect("forma_ui_floatwin");
    w.render();

    let root_box = w.find_widget("shared").expect("имя в окне-владельце");
    let sat_box = s.find_widget("shared").expect("то же имя в спутнике");
    assert_ne!(root_box.get_id(), sat_box.get_id(), "ядро выдало один id двум окнам");
    assert!(root_box.is_alive() && sat_box.is_alive(), "дескрипторы не резолвятся в своих окнах");
    assert_eq!(root_box.get_name().map(|n| n.to_string_lossy().into_owned()), Some("shared".into()));

    // Виджет спутника нельзя пристроить к дереву владельца:forma_widget.c:350
    // требует window-владельца родителя.
    let foreign_child = s.find_widget("row").expect("виджет спутника");
    assert!(root_box.add(&foreign_child).is_err(), "межоконное forma_widget_add принято ядром");
    assert!(w.set_root(&sat_box).is_err(), "forma_window_set_root чужим виджетом принято");
    // Anchor спутника обязан принадлежать дереву ВЛАДЕЛЬЦА: ядро сверяет
    // `anchor->window == floatwin_owner` (forma_window.c:579-584), а не окно самого
    // спутника. Виджет спутника — отказ.
    assert!(s.floatwin_set_anchor(&root_box, FormaPos::Px(2.0), FormaPos::Px(2.0)).is_ok(),
        "forma_floatwin_set_anchor виджетом владельца отвергнут");
    assert!(s.floatwin_set_anchor(&sat_box, FormaPos::Px(2.0), FormaPos::Px(2.0)).is_err(),
        "forma_floatwin_set_anchor виджетом самого спутника принят");
    w.render();
    // Уничтожение anchor (пересборка дерева владельца) отвязывает спутника, не
    // убивая его: ссылка снимается до освобождения виджета (forma_window.c:595-605).
    w.ui_build(counted_tree("mw_own_rebuilt")).expect("пересборка владельца");
    w.render();
    assert!(s.is_open(), "спутник пережил смерть anchor");
    assert!(sat_box.is_alive(), "спутниковый виджет умер при пересборке владельца");
    assert!(s.find_widget("shared").is_some(), "дерево спутника пропало");
}

// --- 4. События и задачи: роутинг по окнам ---------------------------------

/// Очередь `post` и подписки принадлежат конкретному окну; `wait_event`
/// групповое (forma_window.c:1232-1253). Id подписок — счётчики в пределах окна,
/// поэтому снятие обязано уходить в то же окно.
#[test]
fn satellite_tasks_and_subscriptions_are_window_scoped() {
    let mut w = root_window("mw-events");
    w.ui_build(counted_tree("mw_ev_root")).expect("root");
    w.render();

    let mut s = w.floatwin_create(&sat_cfg("mw-ev-sat", 220, 160)).expect("спутник");
    let ran_root = Rc::new(Cell::new(false));
    let ran_sat = Rc::new(Cell::new(false));
    {
        let (a, b) = (Rc::clone(&ran_root), Rc::clone(&ran_sat));
        assert!(w.post(move || a.set(true)).is_ok(), "forma_window_post владельца");
        assert!(s.post(move || b.set(true)).is_ok(), "forma_window_post спутника");
    }
    w.render();
    assert!(ran_root.get() && ran_sat.get(), "очереди окон разгружены не полностью");

    let hits = Rc::new(Cell::new(0usize));
    let sid_root;
    {
        let h = Rc::clone(&hits);
        sid_root = w.on(FormaEventType::WindowFocus, move |_e| h.set(h.get() + 1)).expect("forma_window_on владельца");
    }
    let sid_sat;
    {
        let h = Rc::clone(&hits);
        sid_sat = s.on(FormaEventType::WindowFocus, move |_e| h.set(h.get() + 1))
            .expect("forma_window_on спутника");
    }
    println!("[multi_window] subscription ids: root={sid_root} sat={sid_sat}");
    // Снятие в чужом окне не имеет права снять подписку этого окна.
    if sid_root == sid_sat {
        assert!(w.off(sid_root), "forma_window_off владельца");
        assert!(s.off(sid_sat),
            "подписка спутника пропала после снятия в владельце (id-коллизия)");
    } else {
        assert!(w.off(sid_root) && s.off(sid_sat));
    }
    assert_eq!(w.subscription_count(), 0, "подписка владельца не снялась из слоя");
    assert_eq!(s.subscription_count(), 0, "подписка спутника не снялась из слоя");

    // Инвалидация спутника будит групповое ожидание владельца.
    s.invalidate();
    let woke = w.wait_event(250);
    assert!(woke, "forma_window_wait_event не отреагировал на инвалидацию спутника");
    w.render();
    drop(s);
}

// --- 5. Запрещённые и отвергаемые операции спутника ------------------------

/// Спутник спутника запрещён (`forma_window.c:429-434`); role-зависимые setters
/// спутника отвергаются ядром (`forma_window.c:1415-1496`), а не молча
/// применяются.
#[test]
fn satellite_refusals_are_enforced() {
    let mut w = root_window("mw-refuse");
    w.ui_build(counted_tree("mw_rf_root")).expect("root");
    let mut s = w.floatwin_create(&sat_cfg("mw-refuse-sat", 200, 150)).expect("спутник");
    assert!(s.floatwin_create(&sat_cfg("mw-refuse-sat2", 120, 100)).is_err(),
        "спутник спутника создан (forma_floatwin.h:23-25)");
    assert!(s.set_title("нет").is_err(), "forma_window_set_title спутника применён");
    assert!(s.set_icon("nope.ico").is_err(), "forma_window_set_icon спутника применён");
    assert!(s.set_progress_state(FormaProgressState::Normal).is_err(), "forma_window_set_progress_state спутника применён");
    assert!(s.set_progress_value(0.5).is_err(), "forma_window_set_progress_value спутника применён");
    assert!(s.flash(FormaFlashOperation::Briefly).is_err(), "forma_window_flash спутника применён");
    assert!(s.maximize().is_err(), "forma_window_maximize спутника применён");
    assert!(s.minimize().is_err(), "forma_window_minimize спутника применён");
    // Владелец эти операции принимает — отказ именно спутниковый.
    assert!(w.set_title("mw-refuse-renamed").is_ok(), "forma_window_set_title владельца отвергнут");
    w.render();
    drop(s);
}

// --- 6. Попап внутри спутника ---------------------------------------------

/// Панель живёт в окне-носителе: спутник — полноценное окно, поэтому попап
/// создаётся в нём и снимается независимо от владельца.
#[test]
fn popup_inside_satellite() {
    let mut w = root_window("mw-popup");
    w.ui_build(counted_tree("mw_pp_root")).expect("root");
    let mut s = w.ui_floatwin(sat_cfg("mw-pp-sat", 260, 200), counted_tree("mw_pp_sat")).expect("спутник с деревом");
    w.render();
    let base = handle_count();
    let popup = s.popup_create(&FormaPopupConfig {
        close_on_escape: forma_bool(true),
        ..Default::default()
    }).expect("forma_popup_create в спутнике");
    assert_eq!(handle_count(), base + 1, "панель спутника не учтена слоем");
    assert!(popup.get_content().is_some(), "панель без контент-хоста");
    w.render();
    // Снятие панели — уничтожение её обёртки.
    drop(popup);
    w.render();
    assert_eq!(handle_count(), base, "панель осталась после закрытия");
    drop(s);
}

// --- 7. Уничтожение спутника освобождает Rust-ресурсы ---------------------

/// Уничтожение спутника обязано снять его дерево, дескрипторы и payload'ы
/// (уничтожение дополнительных окон и связанных Rust-ресурсов).
#[test]
fn satellite_close_releases_layer_records() {
    let mut w = root_window("mw-sat-release");
    w.ui_build(counted_tree("mw_sr_root")).expect("root");
    let before = handle_count();
    let drops0 = SAT_DROPS.load(Ordering::SeqCst);
    for i in 0..8u64 {
        let s = w.ui_floatwin(sat_cfg(&format!("mw-sr-sat-{i}"), 200, 150), counted_tree("mw_sr_sat"))
            .expect("forma_ui_floatwin");
        w.render();
        assert!(s.get_root().is_some(), "у спутника нет корня");
        drop(s);
    }
    w.render();
    let after = handle_count();
    let drops = SAT_DROPS.load(Ordering::SeqCst) - drops0;
    println!("[multi_window] 8 спутников: записей слоя {before} → {after}, payload'ов освобождено {drops}");
    assert_eq!(after, before, "спутники оставили слойные записи: {} → {}", before, after);
    assert!(drops >= 8, "замыкания спутников не освобождены: {drops}/8");
}

// --- 8. Уничтожение владельца при живых спутниках -------------------------

/// Обёртки спутников умирают раньше владельца (обратный порядок объявления в
/// блоке): каждая снимает своё окно через `forma_window_destroy`, затем
/// уничтожается владелец. Записи слоя обязаны вернуться к базовой линии; цикл
/// runtime возобновляется, в том числе со спутниками.
#[test]
fn owner_destroy_with_live_satellites_then_new_cycle() {
    let before = handle_count();
    let drops0 = SAT_DROPS.load(Ordering::SeqCst);
    {
        let mut w = root_window("mw-cascade");
        w.ui_build(counted_tree("mw_casc_root")).expect("root");
        let mut a = w.ui_floatwin(sat_cfg("mw-casc-a", 200, 150), counted_tree("mw_casc_a")).expect("спутник a");
        let mut b = w.ui_floatwin(sat_cfg("mw-casc-b", 180, 140), counted_tree("mw_casc_b")).expect("спутник b");
        a.show();
        b.show();
        w.render();
        assert!(a.is_floatwin() && b.is_floatwin(), "спутники не опознаны ядром");
        // НЕ уничтожаем спутников явно: обёртки падают в конце блока.
    }
    let after = handle_count();
    let drops = SAT_DROPS.load(Ordering::SeqCst) - drops0;
    println!("[multi_window] каскад: записей слоя {before} → {after}, payload'ов освобождено {drops}");
    assert_eq!(after, before, "каскадное уничтожение оставило слойные записи: {} → {}", before, after);
    assert!(drops >= 3, "payload'ы деревьев не освобождены каскадом: {drops}");

    let mut w2 = root_window("mw-cascade-next");
    w2.ui_build(counted_tree("mw_casc_next")).expect("root после каскада");
    let c = w2.floatwin_create(&sat_cfg("mw-casc-c", 200, 150)).expect("спутник в новом цикле");
    w2.render();
    assert!(c.is_open(), "спутник нового цикла не открылся");
    assert_eq!(handle_count(), before, "новый цикл не вернулся к базовой линии слоя");
}

// --- 9. Вимость: запрошенная != эффективная (наблюдаемая часть) -----------

/// Публичный API сообщает запрошенную скрытость (`forma_window_is_hidden`),
/// эффективная видимость спутника вычисляется внутри ядра
/// (`forma_window_floatwin_sync_visible`, `forma_window.c:148-186`) и наружу не
/// отдаётся. Проверяем контрактную часть: hide/show владельца каскадом меняют
/// состояние спутника, а `is_hidden` спутника остаётся его собственным запросом.
#[test]
fn requested_visibility_is_per_window() {
    let mut w = root_window("mw-vis");
    w.ui_build(counted_tree("mw_vis_root")).expect("root");
    let mut s = w.ui_floatwin(sat_cfg("mw-vis-sat", 200, 150), counted_tree("mw_vis_sat")).expect("спутник");
    s.show();
    w.render();
    assert!(!s.is_hidden(), "спутник скрыт после show");
    w.hide();
    w.render();
    assert!(w.is_hidden(), "владелец не скрыт");
    assert!(!s.is_hidden(),
        "скрыемость владельца перезаписала запрошенную скрыемость спутника");
    w.show();
    w.render();
    assert!(!w.is_hidden() && !s.is_hidden());
    // Спутник можно скрыть независимо от владельца.
    s.hide();
    w.render();
    assert!(s.is_hidden() && !w.is_hidden());
}
