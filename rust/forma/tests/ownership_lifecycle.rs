//! §8 директивы: владение и жизненные циклы.
//!
//! Проверяется фактическое поведение связки «слой ↔ ядро», а не успешное
//! исполнение: порядок уничтожения (владелец раньше зависимых и наоборот),
//! явное уничтожение и инертность уцелевших дескрипторов, отложенное
//! уничтожение (`forma_window_destroy` во время кадра ставит
//! `destroy_pending`, forma_window.c:725-737; освобождение выполняет
//! повторный destroy — довершение в слое `sweep_pending_destroys`),
//! повторное использование адреса против ядерной идентичности (Р-4),
//! удержание callback-полезных нагрузок и Tree/payload после уничтожения
//! виджетов, откат частичной материализации.
//!
//! Регресс «висячего EvTable»: `Tree` с обработчиками событий закрепляется
//! `pin_res` за корнем добавленного поддерева и обязана переживать выход из
//! операции (иначе ядерный userdata висячий). Наблюдение — счётчик Arc в
//! замыкании обработчика: 2 (Tree жива в payload'е) → 1 (после уничтожения
//! виджета prune освобождает payload).
//!
//! Дисциплина без синтеза ввода (как в reentrancy.rs): уничтожения из
//! колбэков — через штатную очередь `post` (drain-фаза кадра), события не
//! инъектируются.

use forma::prelude::*;
use std::sync::Arc;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn sat_cfg(tag: &str) -> FormaFloatWinConfig {
    FormaFloatWinConfig {
        window: FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() },
        ..Default::default()
    }
}

fn base_tree(tag: &str) -> Tree {
    Tree::new(FuiBox::new().name(tag).add(FuiLabel::new().name(format!("{tag}l")).text("x")))
}

/// Обработчик, удерживающий клон `a`: счётчик Arc — наблюдаемая метрика
/// удержания payload'а (замыкание живо ⟺ Tree жива ⟺ виджет жив).
fn holding_events(a: Arc<()>) -> Events {
    Events::new().on(FormaEventType::MouseDown, move |_e| {
        let _held = &a;
    })
}

/// 1. Регресс висячего EvTable: Tree с обработчиками закреплена за корнем
/// добавленного поддерева; ui_add её НЕ роняет, delete поддерева — освобождает.
#[test]
fn evtable_payload_pinned_by_added_subtree() {
    let mut w = win("own-evtable");
    let base = w.ui_build(base_tree("base")).expect("ui_build");

    let a = Arc::new(());
    let root = base
        .ui_add(Tree::new(
            FuiBox::new().name("added").add(FuiLabel::new().name("evl").events(holding_events(Arc::clone(&a)))),
        ))
        .expect("ui_add");
    assert_eq!(Arc::strong_count(&a), 2, "Tree с EvTable обязана жить в payload'е корня после ui_add");

    root.delete().expect("delete поддерева");
    assert_eq!(Arc::strong_count(&a), 1, "prune обязан освободить Tree после уничтожения поддерева");
}

/// 2. Владелец раньше зависимых: окна больше нет, а обёртки панели, спутника и
/// дескрипторы уцелели. Их Drop не делает вызовов ядра (записи сняты
/// `unreg_window` каскадом), ядерные объекты уничтожены самим ядром.
#[test]
fn owner_destroyed_before_dependents() {
    let mut w = win("own-owner-first");
    let w_id = w.id();
    let wref = w.handle();
    w.ui_build(base_tree("base")).expect("ui_build");
    let root = w.get_root().expect("root");
    let popup = w
        .ui_popup(FormaPopupConfig::default(), Tree::new(FuiLabel::new().name("pl")))
        .expect("popup");
    let sat = w.ui_floatwin(sat_cfg("s"), Tree::new(FuiBox::new().name("sl"))).expect("floatwin");
    let popup_content = popup.handles().to_vec();
    assert!(popup_content.iter().all(|d| d.is_alive()));

    drop(w);
    // Зависимые уцелели и падают после владельца — без UAF и повторных destroy.
    drop(popup);
    drop(sat);

    assert!(forma::resolve_window(w_id).is_none(), "окно уничтожено, id не разрешается");
    assert!(forma::resolve_window(wref.id()).is_none(), "WindowRef мёртвого окна не «воскресает»");
}

/// 3. Зависимые раньше владельца: панели/спутник уничтожены явно, окно живо и
/// работоспособно (пересборка, поиск).
#[test]
fn dependents_destroyed_before_owner() {
    let mut w = win("own-deps-first");
    w.ui_build(base_tree("base")).expect("ui_build");
    let popup = w
        .ui_popup(FormaPopupConfig::default(), Tree::new(FuiLabel::new().name("pl")))
        .expect("popup");
    let sat = w.ui_floatwin(sat_cfg("s"), Tree::new(FuiBox::new().name("sl"))).expect("floatwin");

    drop(popup);
    drop(sat);

    let root = w
        .ui_build(Tree::new(FuiBox::new().name("r2").add(FuiLabel::new().name("l2"))))
        .expect("пересборка после смерти зависимых");
    assert!(root.is_alive());
    assert!(w.find_widget("l2").is_some(), "окно живо и оперирует");
}

/// 4. Явное уничтожение панели: дескрипторы её содержимого становятся
/// мёртвыми, окно продолжает работать.
#[test]
fn explicit_destroy_derived_handles_inert() {
    let mut w = win("own-explicit");
    w.ui_build(base_tree("base")).expect("ui_build");
    let popup = w
        .ui_popup(FormaPopupConfig::default(), Tree::new(FuiLabel::new().name("pl")))
        .expect("popup");
    let content = popup.handles().to_vec();
    assert!(content.iter().all(|d| d.is_alive()));

    drop(popup);

    assert!(
        content.iter().all(|d| !d.is_alive()),
        "дескрипторы содержимого панели обязаны стать мёртвыми"
    );
    assert!(w.is_open(), "окно живо");
    w.ui_build(Tree::new(FuiBox::new().name("r3"))).expect("окно продолжает работать");
}

/// 5. Отложенное закрытие: `request_close` потребляется кадром, окно закрывается,
/// повторный Drop завершает teardown без второго destroy ядра.
#[test]
fn deferred_close_then_drop() {
    let mut w = win("own-close");
    let id = w.id();
    w.ui_build(base_tree("base")).expect("ui_build");

    w.request_close();
    w.render();
    assert!(!w.is_open(), "close-запрос потреблён кадром — окно закрыто");

    drop(w);
    assert!(forma::resolve_window(id).is_none());
}

/// 6. Уничтожение из колбэка (немедленное): обёртка спутника падает из задачи
/// владельца. Контур спутника вне кадра — teardown немедленный
/// (forma_window.c:711-713); владелец продолжает работать.
#[test]
fn satellite_destroyed_from_owner_task_immediate() {
    let mut root = win("own-cb-sat");
    root.ui_build(base_tree("base")).expect("ui_build");
    let sat = root.ui_floatwin(sat_cfg("s"), Tree::new(FuiBox::new().name("sl"))).expect("floatwin");
    let sat_id = sat.id();

    root.post(move || drop(sat)).expect("post");
    root.render();

    assert!(forma::resolve_window(sat_id).is_none(), "спутник уничтожен немедленно из задачи");
    assert!(root.is_open(), "владелец жив");
    assert!(root.find_widget("basel").is_some(), "дерево владельца цело");
}

/// 7. РЕГРЕСС отложенного уничтожения: владелец уничтожен из drain задачи
/// спутника во время кадра спутника. Ядро ставит `destroy_pending` и оставляет
/// довершение повторному destroy (forma_window.c:1025-1028). Слой обязан
/// довершить teardown (`sweep_pending_destroys`) — иначе ядерный объект и
/// нативное окно остаются навсегда (зомби).
#[test]
fn owner_destroy_from_satellite_frame_is_deferred_and_completed() {
    let mut root = win("own-deferred");
    root.ui_build(base_tree("base")).expect("ui_build");
    // Продвинуть цикл рендера: свежий спутник (frame_cycle=0) получит кадр
    // от прямого render (иначе forma_window_render(sat) — no-op цикла).
    root.render();
    let root_id = root.id();
    let mut sat = root.ui_floatwin(sat_cfg("s"), Tree::new(FuiBox::new().name("sl"))).expect("floatwin");

    sat.post(move || drop(root)).expect("post");
    sat.render();

    assert!(
        forma::resolve_window(root_id).is_none(),
        "отложенный teardown обязан быть довершён sweep'ом слоя после кадра"
    );
    drop(sat);
}

/// 8. Повторное использование адреса против идентичности (Р-4): после destroy
/// id не разрешается, новое окно получает собственный id, дескрипторы и
/// виджетные id прежнего окна не «воскресают».
#[test]
fn address_reuse_keeps_kernel_identity() {
    let (a_id, a_widget_id, a_ref) = {
        let mut a = win("own-reuse-a");
        let id = a.id();
        let r = a.handle();
        let root =
            a.ui_build(Tree::new(FuiBox::new().name("ra").add(FuiLabel::new().name("la")))).expect("ui_build a");
        (id, root.get_id(), r)
    };
    assert!(forma::resolve_window(a_id).is_none(), "после destroy id не разрешается");
    assert!(forma::resolve_window(a_ref.id()).is_none());
    assert!(a_ref.find_widget("ra").is_none(), "WindowRef мёртвого окна не находит виджеты");

    let mut b = win("own-reuse-b");
    assert_ne!(b.id(), a_id, "новое окно (даже по тому же адресу) получает собственный id");
    let rb = b.ui_build(Tree::new(FuiBox::new().name("rb"))).expect("ui_build b");
    assert_ne!(rb.get_id(), a_widget_id, "виджетный id не переиспользуется");
}

/// 9. Удержание callback-полезной нагрузки: коробка задачи жива до дренажа,
/// освобождается после исполнения; незапущенная задача освобождается
/// деструктором узла при destroy (forma_window.c:88).
#[test]
fn post_payload_released_on_drain_and_cancel() {
    let mut w = win("own-post");
    let a = Arc::new(());
    let a2 = Arc::clone(&a);
    w.post(move || {
        let _held = &a2;
    })
    .expect("post");
    assert_eq!(Arc::strong_count(&a), 2, "полезная нагрузка задачи жива до дренажа");
    w.render();
    assert_eq!(Arc::strong_count(&a), 1, "коробка задачи освобождена после исполнения");

    let b = Arc::new(());
    let b2 = Arc::clone(&b);
    w.post(move || {
        let _held = &b2;
    })
    .expect("post 2");
    assert_eq!(Arc::strong_count(&b), 2);
    drop(w);
    assert_eq!(Arc::strong_count(&b), 1, "отменённая задача освобождает payload при destroy");
}

/// 10. Уничтожение пользовательских замыканий: `off` снимает подписку вместе с
/// payload'ом; остатки подписок умирают с окном.
#[test]
fn window_subscription_off_releases_payload() {
    let mut w = win("own-subs");
    let a = Arc::new(());
    let a2 = Arc::clone(&a);
    let sub = w
        .on(FormaEventType::WindowCloseRequested, move |_e| {
            let _held = &a2;
        })
        .expect("on");
    assert_eq!(w.subscription_count(), 1);
    assert_eq!(Arc::strong_count(&a), 2);

    assert!(w.off(sub), "off снимает подписку");
    assert_eq!(w.subscription_count(), 0);
    assert_eq!(Arc::strong_count(&a), 1, "payload снятой подписки освобождён");

    let b = Arc::new(());
    let b2 = Arc::clone(&b);
    w.on(FormaEventType::WindowFocus, move |_e| {
        let _held = &b2;
    })
    .expect("on 2");
    assert_eq!(Arc::strong_count(&b), 2);
    drop(w);
    assert_eq!(Arc::strong_count(&b), 1, "подписки умирают с окном");
}

/// 11. Удаление поддерева, созданного через ui_add: payload поддерева
/// освобождается, базовое дерево не тронуто.
#[test]
fn ui_add_subtree_delete_releases_payloads() {
    let mut w = win("own-add-del");
    let base = w.ui_build(base_tree("base")).expect("base");

    let a = Arc::new(());
    let sub_root = base
        .ui_add(Tree::new(
            FuiBox::new()
                .name("sub")
                .add(FuiLabel::new().name("subl").events(holding_events(Arc::clone(&a)))),
        ))
        .expect("ui_add");
    assert_eq!(Arc::strong_count(&a), 2);

    let base_label = w.find_widget("basel").expect("базовое дерево цело");
    sub_root.delete().expect("delete");
    assert_eq!(Arc::strong_count(&a), 1, "payload удалённого поддерева освобождён");
    assert!(base_label.is_alive(), "базовое дерево не тронуто");
    assert!(w.find_widget("basel").is_some());
}

/// 12. Замена корня через ui_build: payload'ы прежнего дерева освобождены,
/// дескрипторы прежних виджетов мертвы, накапливания нет.
#[test]
fn ui_build_replacement_releases_old_payloads() {
    let mut w = win("own-rebuild");
    let a1 = Arc::new(());
    let r1 = w
        .ui_build(Tree::new(
            FuiBox::new().name("r1").add(FuiLabel::new().name("l1").events(holding_events(Arc::clone(&a1)))),
        ))
        .expect("build 1");
    assert_eq!(Arc::strong_count(&a1), 2);
    let n_before = w.widgets().len();

    let a2 = Arc::new(());
    let r2 = w
        .ui_build(Tree::new(
            FuiBox::new().name("r2").add(FuiLabel::new().name("l2").events(holding_events(Arc::clone(&a2)))),
        ))
        .expect("build 2");

    assert_eq!(Arc::strong_count(&a1), 1, "payload прежнего дерева освобождён при замене корня");
    assert_eq!(Arc::strong_count(&a2), 2, "payload нового дерева закреплён");
    assert!(!r1.is_alive(), "виджет прежнего корня мёртв");
    assert!(r2.is_alive());
    assert_eq!(w.widgets().len(), n_before, "дескрипторы не накапливаются при пересборке");
}

/// 13. Частичная материализация и откат: виджет с payload создан, затем
/// компонента отказана (самодубликат имён в колбэке) — сборка откачена
/// целиком, payload освобождён, дескрипторы не остались. Прежний корень
/// снимается установкой нового ДО заполнения компонентами
/// (forma_ui.h:827-839, out_slots::kernel_failure_after_partial_materialization):
/// после отката дерево пусто, окно пригодно.
#[test]
fn partial_materialization_rollback_releases_payloads() {
    let mut w = win("own-rollback");
    let base = w.ui_build(base_tree("base")).expect("base");

    let a = Arc::new(());
    let r = w.ui_build(Tree::new(
        FuiBox::new()
            .name("newroot")
            .add(FuiLabel::new().name("pay").events(holding_events(Arc::clone(&a))))
            .add(FuiComponent::new().component(FormaUIComponent::new((), |p, _| {
                // Самодубликат имён внутри добавляемого поддерева — слойный
                // отказ колбэка (паттерн out_slots::failing_add).
                p.ui_add(Tree::new(FuiBox::new().name("cbdup").add(FuiLabel::new().name("cbdup"))))?;
                Ok(())
            }))),
    ));
    let Err(e) = r else { panic!("отказ компоненты обязан откатить сборку") };
    assert_eq!(e.error.name(), "component", "фактический отказ: {e:?}");
    assert_eq!(Arc::strong_count(&a), 1, "payload откаченного поддерева освобождён");
    assert!(!base.is_alive(), "прежний корень снят установкой нового");
    assert!(w.widgets().is_empty(), "дескрипторы откаченного поддерева не остались");

    let rebuilt = w.ui_build(Tree::new(FuiBox::new().name("after"))).expect("окно пригодно после отката");
    assert!(rebuilt.is_alive());
}

/// 14. Удержание payload панелью: закреплён, пока панель жива; Drop панели
/// освобождает.
#[test]
fn popup_payload_released_on_destroy() {
    let mut w = win("own-popup");
    w.ui_build(base_tree("base")).expect("base");

    let a = Arc::new(());
    let popup = w
        .ui_popup(
            FormaPopupConfig::default(),
            Tree::new(FuiLabel::new().name("pl").events(holding_events(Arc::clone(&a)))),
        )
        .expect("popup");
    assert_eq!(Arc::strong_count(&a), 2, "payload панели закреплён, пока панель жива");
    drop(popup);
    assert_eq!(Arc::strong_count(&a), 1, "payload освобождён вместе с панелью");
}

/// 15. «Накопления нет» (метрика handle_count = payloads + панели): цикл
/// пересборок с payload-обработчиками оставляет счётчик стабильным.
#[test]
fn rebuild_cycle_no_payload_accumulation() {
    let mut w = win("own-cycle");
    let mut counts = Vec::new();
    for i in 0..5 {
        let a = Arc::new(());
        w.ui_build(Tree::new(
            FuiBox::new().name(format!("c{i}")).add(
                FuiLabel::new()
                    .name(format!("cl{i}"))
                    .events(holding_events(Arc::clone(&a))),
            ),
        ))
        .expect("build");
        assert_eq!(Arc::strong_count(&a), 2, "payload итерации {i} закреплён");
        counts.push(forma::handle_count());
    }
    assert!(
        counts.windows(2).all(|p| p[0] == p[1]),
        "накопления payload'ов/панелей нет, handle_count по итерациям: {counts:?}"
    );
}
