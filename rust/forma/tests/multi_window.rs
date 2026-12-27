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
//! Окна не показываются на экран: кадры и layout выполняются на скрытом окне
//! (гейт — явный флаг `hidden`), поэтому прогон не перехватывает фокус и мышь
//! (замечание владельца 5 и `proj-test-no-mouse-interception`). Спутники
//! создаются скрытыми по контракту ядра, `focusable = false` дополнительно
//! снимает притязание на клавиатурный фокус.
//!
//! Батарея однопоточна (`--test-threads=1`): runtime — процессный синглтон,
//! поэтому каждое тест-функция закрывает свой цикл окна.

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
    FormaWindowConfig::new()
        .title(tag)
        .width(520)
        .height(400)
        .create()
        .expect("forma_window_create")
}

fn sat_cfg(tag: &str, w: i32, h: i32) -> FormaFloatWinConfig {
    FormaFloatWinConfig::new()
        .focusable(false)
        .window(FormaWindowConfig::new().title(tag).width(w).height(h))
}

/// Дерево с payload'ом, по которому видно фактическое освобождение замыкания.
fn counted_tree(tag: &str) -> Tree {
    let seen = Some(Counted);
    Tree::new(
        FuiBox::new()
            .name(tag)
            .direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name(format!("{tag}_row")).text("row"))
            .add(FuiComponent::new(move |_h| {
                let _ = seen.as_ref();
            })),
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
    let again = FormaWindowConfig::new().title("mw-second-primary").width(320).height(240).create();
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
    w.set_ui(counted_tree("mw_life_root")).expect("базовый root");
    w.render();

    let id = w.floatwin_create(&sat_cfg("mw-sat-1", 240, 180)).expect("forma_floatwin_create");
    assert!(w.floatwins().contains(&id), "спутник не перечислен у владельца");
    {
        let mut s = w.satellite(id).expect("спутник по id");
        assert!(s.is_floatwin(), "forma_floatwin_get_owner не опознал спутника");
        assert!(s.is_hidden(), "спутник обязан рождаться скрытым (forma_window.c:482)");
        assert!(s.is_open(), "спутник создан, но не открыт");
        s.set_ui(counted_tree("mw_life_sat")).expect("forma_window_set_ui спутника");
        s.show();
        assert!(!s.is_hidden(), "show не снял запрошенную скрытость");
        assert!(s.set_position(FormaPos::Px(16.0), FormaPos::Px(24.0)), "forma_floatwin_set_position");
        assert!(s.set_size(260, 200), "forma_floatwin_set_size");
    }
    // Каскад: кадр владельца рисует и спутников (forma_window.c:915-934).
    w.render();
    w.render();
    {
        let s = w.satellite(id).expect("спутник жив после каскада");
        let root = s.root().expect("корень спутника после кадров");
        let b = root.bounds().expect("bounds корня спутника");
        assert!(b.width > 0.0 && b.height > 0.0, "спутник не отlayoutан каскадом: {b:?}");
    }
    // Прямой рендер спутника контракт разрешён и не должен ломать состояние.
    w.satellite(id).expect("спутник").render();
    w.render();

    assert!(w.close_floatwin(id), "forma_window_destroy спутника отвергнут");
    assert!(w.satellite(id).is_none(), "снятый спутник остался доступен");
    assert!(!w.close_floatwin(id), "повторное закрытие спутника вернуло успех");

    // Повторное создание после уничтожения — штатная операция.
    let id2 = w.floatwin_create(&sat_cfg("mw-sat-2", 200, 160)).expect("re-create спутника");
    assert_ne!(id2, id, "слой переиспользовал id спутника");
    w.satellite(id2).expect("второй спутник доступен").show();
    w.render();
    assert!(w.is_open() && w.satellite(id2).expect("жив").is_open());
}

// --- 3. Принадлежность виджетов окнам и корректность V3-дескрипторов --------

/// Спутник — отдельная область имён и отдельное дерево: одинаковые имена в
/// владельце и спутнике дают разные живые объекты, дескриптор разрешается только
/// в своём окне, межоконные структурные операции отвергаются ядром.
#[test]
fn widget_ownership_and_descriptor_scoping_across_windows() {
    let mut w = root_window("mw-own");
    w.set_ui(Tree::new(
        FuiBox::new().name("shared").direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name("row").text("root row")),
    )).expect("root окна");
    w.render();

    let id = w.floatwin(sat_cfg("mw-own-sat", 260, 200), Tree::new(
        FuiBox::new().name("shared").direction(FormaDirection::Vertical)
            .add(FuiLabel::new().name("row").text("sat row")),
    )).expect("forma_ui_floatwin");
    w.render();

    let root_box = w.widget("shared").expect("имя в окне-владельце");
    let sat_box = w.satellite(id).expect("спутник").widget("shared").expect("то же имя в спутнике");
    assert_ne!(root_box.id(), sat_box.id(), "ядро выдало один id двум окнам");
    assert!(root_box.is_alive() && sat_box.is_alive(), "дескрипторы не резолвятся в своих окнах");
    assert_eq!(root_box.name().map(|n| n.to_string_lossy().into_owned()), Some("shared".into()));

    // Виджет спутника нельзя пристроить к дереву владельца:forma_widget.c:350
    // требует window-владельца родителя.
    let foreign_child = w.satellite(id).expect("спутник").widget("row").expect("виджет спутника");
    assert!(!root_box.add(&foreign_child), "межоконное forma_widget_add принято ядром");
    assert!(!w.set_root(&sat_box), "forma_window_set_root чужим виджетом принято");
    // Anchor спутника обязан принадлежать дереву ВЛАДЕЛЬЦА: ядро сверяет
    // `anchor->window == floatwin_owner` (forma_window.c:579-584), а не окно самого
    // спутника. Виджет спутника — отказ.
    assert!(w.satellite(id).expect("спутник").set_anchor(&root_box, FormaPos::Px(2.0), FormaPos::Px(2.0)),
        "forma_floatwin_set_anchor виджетом владельца отвергнут");
    assert!(!w.satellite(id).expect("спутник").set_anchor(&sat_box, FormaPos::Px(2.0), FormaPos::Px(2.0)),
        "forma_floatwin_set_anchor виджетом самого спутника принят");
    w.render();
    // Уничтожение anchor (пересборка дерева владельца) отвязывает спутника, не
    // убивая его: ссылка снимается до освобождения виджета (forma_window.c:595-605).
    w.set_ui(counted_tree("mw_own_rebuilt")).expect("пересборка владельца");
    w.render();
    assert!(w.satellite(id).expect("спутник пережил смерть anchor").is_open());
    assert!(sat_box.is_alive(), "спутниковый виджет умер при пересборке владельца");
    assert!(w.satellite(id).expect("спутник").widget("shared").is_some(), "дерево спутника пропало");
}

// --- 4. События и задачи: роутинг по окнам ---------------------------------

/// Очередь `post` и подписки принадлежат конкретному окну; `wait_event`
/// групповое (forma_window.c:1232-1253). Id подписок — счётчики в пределах окна,
/// поэтому снятие обязано уходить в то же окно.
#[test]
fn satellite_tasks_and_subscriptions_are_window_scoped() {
    let mut w = root_window("mw-events");
    w.set_ui(counted_tree("mw_ev_root")).expect("root");
    w.render();

    let id = w.floatwin_create(&sat_cfg("mw-ev-sat", 220, 160)).expect("спутник");
    let ran_root = Rc::new(Cell::new(false));
    let ran_sat = Rc::new(Cell::new(false));
    {
        let (a, b) = (Rc::clone(&ran_root), Rc::clone(&ran_sat));
        assert!(w.post(move || a.set(true)), "forma_window_post владельца");
        let s = w.satellite(id).expect("спутник");
        assert!(s.post(move || b.set(true)), "forma_window_post спутника");
    }
    w.render();
    assert!(ran_root.get() && ran_sat.get(), "очереди окон разгружены не полностью");

    let hits = Rc::new(Cell::new(0usize));
    let sid_root;
    {
        let h = Rc::clone(&hits);
        sid_root = w.on(FormaEventType::WindowFocus, move |_e| h.set(h.get() + 1));
        assert_ne!(sid_root, 0, "forma_window_on владельца вернул id 0");
    }
    let sid_sat;
    {
        let h = Rc::clone(&hits);
        sid_sat = w.satellite(id).expect("спутник").on(FormaEventType::WindowFocus, move |_e| h.set(h.get() + 1));
        assert_ne!(sid_sat, 0, "forma_window_on спутника вернул id 0");
    }
    println!("[multi_window] subscription ids: root={sid_root} sat={sid_sat}");
    // Снятие в чужом окне не имеет права снять подписку этого окна.
    if sid_root == sid_sat {
        assert!(w.off(sid_root), "forma_window_off владельца");
        assert!(w.satellite(id).expect("спутник").off(sid_sat),
            "подписка спутника пропала после снятия в владельце (id-коллизия)");
    } else {
        assert!(w.off(sid_root) && w.satellite(id).expect("спутник").off(sid_sat));
    }
    assert_eq!(w.subscription_count(), 0, "подписка владельца не снялась из слоя");
    assert_eq!(w.satellite(id).expect("спутник").subscription_count(), 0, "подписка спутника не снялась из слоя");

    // Инвалидация спутника будит групповое ожидание владельца.
    w.satellite(id).expect("спутник").invalidate();
    let woke = w.wait_event(250);
    assert!(woke, "forma_window_wait_event не отреагировал на инвалидацию спутника");
    w.render();
    assert!(w.close_floatwin(id));
}

// --- 5. Запрещённые и отвергаемые операции спутника ------------------------

/// Спутник спутника запрещён (`forma_window.c:429-434`); role-зависимые setters
/// спутника отвергаются ядром (`forma_window.c:1415-1496`), а не молча
/// применяются.
#[test]
fn satellite_refusals_are_enforced() {
    let mut w = root_window("mw-refuse");
    w.set_ui(counted_tree("mw_rf_root")).expect("root");
    let id = w.floatwin_create(&sat_cfg("mw-refuse-sat", 200, 150)).expect("спутник");
    {
        let mut s = w.satellite(id).expect("спутник");
        assert!(s.floatwin_create(&sat_cfg("mw-refuse-sat2", 120, 100)).is_none(),
            "спутник спутника создан (forma_floatwin.h:23-25)");
        assert!(!s.set_title("нет"), "forma_window_set_title спутника применён");
        assert!(!s.set_icon("nope.ico"), "forma_window_set_icon спутника применён");
        assert!(!s.set_progress_state(FormaProgressState::Normal), "forma_window_set_progress_state спутника применён");
        assert!(!s.set_progress_value(0.5), "forma_window_set_progress_value спутника применён");
        assert!(!s.flash(FormaFlashOperation::Briefly), "forma_window_flash спутника применён");
        assert!(!s.maximize(), "forma_window_maximize спутника применён");
        assert!(!s.minimize(), "forma_window_minimize спутника применён");
    }
    // Владелец these операции принимает — отказ именно спутниковый.
    assert!(w.set_title("mw-refuse-renamed"), "forma_window_set_title владельца отвергнут");
    w.render();
    assert!(w.close_floatwin(id));
}

// --- 6. Попап внутри спутника ---------------------------------------------

/// Панель живёт в окне-носителе: спутник — полноценное окно, поэтому попап
/// создаётся в нём и снимается независимо от владельца.
#[test]
fn popup_inside_satellite() {
    let mut w = root_window("mw-popup");
    w.set_ui(counted_tree("mw_pp_root")).expect("root");
    let id = w.floatwin(sat_cfg("mw-pp-sat", 260, 200), counted_tree("mw_pp_sat")).expect("спутник с деревом");
    w.render();
    let pid = {
        let mut s = w.satellite(id).expect("спутник");
        s.popup_create(&FormaPopupConfig::new().close_on_escape(true)).expect("forma_popup_create в спутнике")
    };
    w.render();
    {
        let s = w.satellite(id).expect("спутник");
        assert!(s.popups().contains(&pid), "панель не видна в списке спутника");
        assert!(w.popups().is_empty(), "панель спутника просочилась в список владельца");
    }
    {
        let mut s = w.satellite(id).expect("спутник");
        assert!(s.close_popup(pid), "forma_popup_destroy отвергнут");
    }
    w.render();
    assert!(w.satellite(id).expect("спутник").popups().is_empty(), "панель осталась после закрытия");
    assert!(w.close_floatwin(id));
}

// --- 7. Уничтожение спутника освобождает Rust-ресурсы ---------------------

/// `close_floatwin` обязан снять дерево спутника, его дескрипторы и payload'ы
/// (уничтожение дополнительных окон и связанных Rust-ресурсов).
#[test]
fn satellite_close_releases_layer_records() {
    let mut w = root_window("mw-sat-release");
    w.set_ui(counted_tree("mw_sr_root")).expect("root");
    let before = handle_count();
    let drops0 = SAT_DROPS.load(Ordering::SeqCst);
    for i in 0..8u64 {
        let id = w.floatwin(sat_cfg(&format!("mw-sr-sat-{i}"), 200, 150), counted_tree("mw_sr_sat"))
            .expect("forma_ui_floatwin");
        w.render();
        assert!(w.satellite(id).expect("спутник").root().is_some(), "у спутника нет корня");
        assert!(w.close_floatwin(id), "закрытие спутника");
    }
    w.render();
    let after = handle_count();
    let drops = SAT_DROPS.load(Ordering::SeqCst) - drops0;
    println!("[multi_window] 8 спутников: записей слоя {before} → {after}, payload'ов освобождено {drops}");
    assert_eq!(after, before, "спутники оставили слойные записи: {} → {}", before, after);
    assert!(drops >= 8, "замыкания спутников не освобождены: {drops}/8");
}

// --- 8. Уничтожение владельца при живых спутниках -------------------------

/// Drop владельца снимает спутники ДО `forma_window_destroy` (порядок слоя,
/// `window.rs:430-449`), а ядро делает это каскадом (`forma_window.c:241-252`).
/// После этого цикл runtime возобновляется, в том числе со спутниками.
#[test]
fn owner_destroy_with_live_satellites_then_new_cycle() {
    let before = handle_count();
    let drops0 = SAT_DROPS.load(Ordering::SeqCst);
    {
        let mut w = root_window("mw-cascade");
        w.set_ui(counted_tree("mw_casc_root")).expect("root");
        let a = w.floatwin(sat_cfg("mw-casc-a", 200, 150), counted_tree("mw_casc_a")).expect("спутник a");
        let b = w.floatwin(sat_cfg("mw-casc-b", 180, 140), counted_tree("mw_casc_b")).expect("спутник b");
        w.satellite(a).expect("a").show();
        w.satellite(b).expect("b").show();
        w.render();
        assert_eq!(w.floatwins().len(), 2, "спутников у владельца не два");
        // Умышленно НЕ закрываем спутников: умирают вместе с владельцем.
    }
    let after = handle_count();
    let drops = SAT_DROPS.load(Ordering::SeqCst) - drops0;
    println!("[multi_window] каскад: записей слоя {before} → {after}, payload'ов освобождено {drops}");
    assert_eq!(after, before, "каскадное уничтожение оставило слойные записи: {} → {}", before, after);
    assert!(drops >= 3, "payload'ы деревьев не освобождены каскадом: {drops}");

    let mut w2 = root_window("mw-cascade-next");
    w2.set_ui(counted_tree("mw_casc_next")).expect("root после каскада");
    let c = w2.floatwin_create(&sat_cfg("mw-casc-c", 200, 150)).expect("спутник в новом цикле");
    w2.render();
    assert!(w2.satellite(c).expect("спутник нового цикла").is_open());
    assert_eq!(handle_count(), before, "новый цикл не вернулся к базовой линии слоя");
}

// --- 9. Вимость: запрошенная != эффективная (наблюдаемая часть) -----------

/// Публичный API сообщает запрошенную скрытость (`forma_window_is_hidden`),
/// эффективная видимость спутника вычисляется внутри ядра
/// (`forma_window_floatwin_sync_visible`, `forma_window.c:148-186`) и наружу не
/// отдаётся. ПроверяемContract-ную часть: hide/show владельца каскадом меняют
/// состояние спутника, а `is_hidden` спутника остаётся его собственным запросом.
#[test]
fn requested_visibility_is_per_window() {
    let mut w = root_window("mw-vis");
    w.set_ui(counted_tree("mw_vis_root")).expect("root");
    let id = w.floatwin(sat_cfg("mw-vis-sat", 200, 150), counted_tree("mw_vis_sat")).expect("спутник");
    w.satellite(id).expect("спутник").show();
    w.render();
    assert!(!w.satellite(id).expect("спутник").is_hidden(), "спутник скрыт после show");
    w.hide();
    w.render();
    assert!(w.is_hidden(), "владелец не скрыт");
    assert!(!w.satellite(id).expect("спутник").is_hidden(),
        "скрыемость владельца перезаписала запрошенную скрыемость спутника");
    w.show();
    w.render();
    assert!(!w.is_hidden() && !w.satellite(id).expect("спутник").is_hidden());
    // Спутник можно скрыть независимо от владельца.
    w.satellite(id).expect("спутник").hide();
    w.render();
    assert!(w.satellite(id).expect("спутник").is_hidden() && !w.is_hidden());
}
