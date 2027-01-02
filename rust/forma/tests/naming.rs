//! Гарантия имён после перехода на ядреную идентичность.
//!
//! Раньше слой выдавал безымянным узлам имена из резерва `__fui_*` и использовал
//! их как ключ живости. Теперь живость — `forma_widget_resolve(окно,
//! FormaObjectId)`, поэтому именами SDK не платит вовсе, а безымянный узел
//! остаётся разрешимым.
//!
//! Что проверяется заново:
//! 1. безымянные узлы не получают имён ни в дереве ядра, ни в слое;
//! 2. дескриптор такого узла жив (существование записи не зависит от имени);
//! 3. явные имена пользователя сохраняются байт-в-байт и освобождаются вместе
//!    с деревом;
//! 4. префикс `__fui_*` разрешён пользователю: ядерная грамматика
//!    `^[a-z0-9_]+$` не различает его (A10.4, решение владельца 2026-12-28);
//! 5. на слойные структуры виджет без поведения не тратит ни одной записи.
//!
//! Прогоны идут по живому ядру, без имитаторов. Окна остаются скрытыми: ни один
//! проверяемый контракт не требует layout или отрисовки (замечание 5). На
//! инструментированном контуре нативная поверхность создаётся `SDL_WINDOW_HIDDEN`
//! (`src/platform/sdl3.c:1117-1127`), а логический флаг `hidden` у root при этом
//! false, поэтому traversal и кадры считаются (`forma_window.c:1035`). Ядро
//! однопоточно по контракту, поэтому батарею запускают однопоточно: `cargo t`
//! (алиас `[alias] t` в `.cargo/config.toml`).

use forma::prelude::*;
use forma::{FormaUIComponent, FuiComponent};
use forma_sys as f;
use std::ffi::CString;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

/// Занято ли имя в живом дереве окна (индекс имён ядра).
fn taken(w: &FormaWindow, name: &str) -> bool {
    let n = CString::new(name).unwrap();
    !unsafe { f::forma_window_find_widget(forma::raw::window(w), n.as_ptr()) }.is_null()
}

/// Имя виджета так, как его видит ядро (`forma_widget_get_name`).
fn kernel_name(h: &Widget) -> Option<String> {
    h.get_name().map(|c| c.to_str().unwrap().to_string())
}

/// Безымянные узлы не получают имён, но остаются разрешимыми: живость дескриптора
/// больше не проходит через индекс имён. Исторический дефект (имена `$fui1` не
/// проходили грамматику ядра `^[a-z0-9_]+$`, `forma_widget.c:148-153`, и сборка
/// падала с `FORMA_UI_ERR_CREATE`) снят устранением самого источника — слой
/// перестал выдавать имена.
#[test]
fn unnamed_nodes_are_nameless_and_alive() {
    let mut w = win("auto");
    let tree = Tree::new(
        FuiBox::new()
            .add(FuiLabel::new().text("a"))
            .add(FuiButton::new().text("b"))
            .add(FuiBox::new().add(FuiLabel::new().text("c"))),
    );
    w.ui_build(tree).expect("сборка полностью безымянного дерева");

    let hs = w.widgets();
    assert_eq!(hs.len(), 5, "дескриптор обязан найтись на каждый узел");
    for h in &hs {
        assert_eq!(kernel_name(h), None, "слой выдал имя безымянному узлу");
        assert!(h.is_alive(), "дескриптор безымянного узла не резолвится");
    }
    assert_eq!(
        forma::handle_count(),
        0,
        "безымянное дерево без поведения не должно создать ни одной слойной записи"
    );
}

/// Смешанное дерево: явные имена остаются именами пользователя, безымянные
/// остаются безымянными; пересечения нет в обе стороны.
#[test]
fn explicit_names_survive_beside_nameless_nodes() {
    let mut w = win("mixed");
    let tree = Tree::new(
        FuiBox::new()
            .name("host")
            .add(FuiLabel::new().name("title").text("t"))
            .add(FuiButton::new().text("без имени"))
            .add(FuiBox::new().name("nested").add(FuiLabel::new().text("вн")))
            .add(FuiCheckbox::new().name("agree")),
    );
    w.ui_build(tree).expect("смешанная сборка");

    for n in ["host", "title", "nested", "agree"] {
        assert!(taken(&w, n), "явное имя `{n}` не зарегистрировано ядром");
        let h = w.find_widget(n).expect("поиск явного имени");
        assert!(h.is_alive(), "дескриптор `{n}` не резолвится");
        assert_eq!(kernel_name(&h).as_deref(), Some(n), "явное имя изменено слоем");
    }
    let unnamed: Vec<String> = w
        .widgets()
        .iter()
        .filter(|h| kernel_name(h).is_none())
        .map(|h| format!("oid:{}", h.get_id()))
        .collect();
    assert_eq!(unnamed.len(), 2, "безымянных узла два: {unnamed:?}");
    let mut uniq = unnamed.clone();
    uniq.sort();
    uniq.dedup();
    assert_eq!(uniq.len(), 2, "идентификаторы безымянных узлов совпали: {unnamed:?}");
}

/// Вложенные компоненты: содержимое собирается публичным `parent.ui_add` из
/// колбэка, поэтому безымянные узлы внутри компонента — именно та граница, где
/// авто-имена раньше всего сталкивались. Столкновения больше нет: имён слой не
/// создаёт, а дескрипторы содержимого колбэк получает из результатов
/// собственных `ui_add` и различаются ядерными идентификаторами.
#[test]
fn nested_components_do_not_need_names_for_identity() {
    let mut w = win("cmp");
    let outer: std::rc::Rc<std::cell::RefCell<Vec<u64>>> = Default::default();
    let inner: std::rc::Rc<std::cell::RefCell<Vec<u64>>> = Default::default();
    let inner2 = inner.clone();
    let tree = Tree::new(
        FuiBox::new()
            .name("root")
            .add(FuiComponent::new().component(FormaUIComponent::new(
                outer.clone(),
                move |p: &mut Widget, got| {
                    let lab = p.ui_add(Tree::new(FuiLabel::new().text("внешняя без имени")))?;
                    got.borrow_mut().push(lab.get_id());
                    let inner_box = p.ui_add(Tree::new(
                        FuiBox::new().name("inner_box").add(FuiComponent::new().component(
                            FormaUIComponent::new(inner2.clone(), |p2: &mut Widget, got2| {
                                let lab2 = p2.ui_add(Tree::new(FuiLabel::new().text("внутренняя без имени")))?;
                                got2.borrow_mut().push(lab2.get_id());
                                let btn = p2.ui_add(Tree::new(FuiButton::new().name("inner_btn").text("b")))?;
                                got2.borrow_mut().push(btn.get_id());
                                Ok(())
                            }),
                        )),
                    ))?;
                    got.borrow_mut().push(inner_box.get_id());
                    Ok(())
                },
            )))
            .add(FuiLabel::new().text("после компонента")),
    );
    w.ui_build(tree).expect("сборка с вложенными компонентами");

    assert!(taken(&w, "inner_box"), "имя внутри компонента не зарегистрировано");
    let btn = w.find_widget("inner_btn").expect("имя во вложенном компоненте");
    assert!(btn.is_alive(), "дескриптор из вложенного компонента не резолвится");

    let outer_ids = outer.borrow().clone();
    let inner_ids = inner.borrow().clone();
    assert_eq!(outer_ids.len(), 2, "содержимое внешней компоненты: метка и контейнер");
    assert_eq!(inner_ids.len(), 2, "содержимое внутренней компоненты: метка и кнопка");
    let mut all = outer_ids.clone();
    all.extend(inner_ids.clone());
    let mut uniq = all.clone();
    uniq.sort();
    uniq.dedup();
    assert_eq!(uniq.len(), all.len(), "идентификаторы узлов внутри компонентов не уникальны");
    for id in &all {
        assert!(w.widget_by_id(*id).is_some_and(|d| d.is_alive()), "виджет {id} содержимого мёртв");
    }
    assert!(kernel_name(&w.widget_by_id(outer_ids[0]).unwrap()).is_none(), "метка внешней компоненты без имени");
    assert_eq!(
        kernel_name(&w.widget_by_id(outer_ids[1]).unwrap()).as_deref(),
        Some("inner_box"),
        "контейнер внутри компоненты назван"
    );
    assert!(kernel_name(&w.widget_by_id(inner_ids[0]).unwrap()).is_none(), "метка внутренней компоненты без имени");
    assert_eq!(
        kernel_name(&w.widget_by_id(inner_ids[1]).unwrap()).as_deref(),
        Some("inner_btn"),
        "кнопка внутри компоненты названа"
    );
    // Перечисление внешнего дерева не включает содержимое компонент: материал
    // принадлежит собственным add-сессиям колбэка и закреплён за его корнями.
    assert_eq!(w.widgets().len(), 2, "перечисление внешнего дерева = его узлы");
}

/// Целевой сценарий Р-11 (директива §2): именованная функция-колбэк по
/// C-контракту `FormaUIComponentFn(parent, userdata)` и предобранный
/// компонент, переданный в `ui!` значением.
fn build_pane(
    parent: &mut Widget,
    counter: &mut std::rc::Rc<std::cell::Cell<u32>>,
) -> Result<(), forma::BuildFailure> {
    counter.set(counter.get() + 1);
    parent.ui_add(forma::ui! { FuiLabel[name: "pane_label", text: format!("pane-{}", counter.get())] })?;
    Ok(())
}

#[test]
fn component_target_usage_named_fn_and_property() {
    let mut w = win("cmp-target");
    let data = std::rc::Rc::new(std::cell::Cell::new(0u32));
    let component = FormaUIComponent::new(data.clone(), build_pane);
    w.ui_build(forma::ui! { FuiBox[name: "tgt"] { FuiComponent[component: component] } })
        .expect("целевой сценарий Р-11 собирается");
    assert_eq!(data.get(), 1, "колбэк получил userdata и был вызван");
    assert!(taken(&w, "pane_label"), "содержимое построено именованной функцией");
}

/// Повторная сборка того же окна: ядро освобождает имена вместе со старым
/// деревом, прежние дескрипторы становятся мёртвыми, а слой не копит записей —
/// у виджета без поведения в слое нет ничего.
#[test]
fn repeated_rebuilds_release_names_and_descriptors() {
    let mut w = win("rebuild");
    let mut prev: Option<(Widget, String)> = None;
    let mut peak = 0usize;

    for i in 0..12 {
        let tree = Tree::new(
            FuiBox::new()
                .name(format!("root_{i}"))
                .add(FuiLabel::new().text("l"))
                .add(FuiButton::new().text("b")),
        );
        w.ui_build(tree).unwrap_or_else(|e| panic!("пересборка {i} отклонена: {e:?}"));
        let hs = w.widgets();
        assert_eq!(hs.len(), 3);

        // Дерево прежнего поколения уничтожено заменой корня: его имя освобождено,
        // его дескриптор мёртв.
        if let Some((h, n)) = prev.as_ref() {
            assert!(!h.is_alive(), "дескриптор поколения `{n}` выжил после пересборки");
            assert!(!taken(&w, n), "имя `{n}` осталось в индексе окна после пересборки");
        }
        prev = Some((hs[0], format!("root_{i}")));
        peak = peak.max(forma::handle_count());
    }

    assert_eq!(peak, 0, "слой заводит запись на виджет без поведения: пик {peak}");
    assert_eq!(forma::handle_count(), 0, "после последней сборки остались слойные записи");
    // Имя освобождённого поколения снова свободно для новой сборки.
    w.ui_build(Tree::new(FuiBox::new().name("root_0"))).expect("повторное имя после освобождения");
}

/// Имя, занятое прежним деревом, для новой сборки недоступно: `forma_ui_build`
/// создаёт новый корень до замены прежнего (`forma_ui.h:820-825`), а имена
/// уникальны на окно. Слой сообщает причину до вызова ядра и НЕ трогает
/// дескрипторы живого дерева.
#[test]
fn rebuild_with_previous_name_reports_occupation() {
    let mut w = win("occupy");
    w.ui_build(Tree::new(FuiBox::new().name("keep").add(FuiLabel::new().text("a"))))
        .expect("первая сборка");
    let h = w.find_widget("keep").expect("дескриптор первой сборки");
    assert!(h.is_alive());

    let err = w
        .ui_build(Tree::new(FuiBox::new().name("keep")))
        .expect_err("пересборка с прежним именем обязана отклоняться");
    assert_eq!(err.error.name(), "name_occupied", "фактическая диагностика: {err:?}");

    // Отказ не дошёл до ядра: прежнее дерево и его дескрипторы живы.
    assert!(h.is_alive(), "отклонённая сборка сняла дескриптор живого виджета");
    assert!(w.find_widget("keep").is_some(), "имя пропало из окна после отклонённой сборки");

    // Прежний корень не тронут и вторая попытка с другим именем проходит.
    w.ui_build(Tree::new(FuiBox::new().name("keep2").add(FuiLabel::new().name("after"))))
        .expect("сборка со свободными именами");
    assert!(w.find_widget("after").is_some());
}

/// Префикс `__fui_*` больше не резервируется (A10.4): ядро не различает имена
/// SDK и пользователя, слой повторяет это — единственная граница осталась
/// ядерная грамматика `^[a-z0-9_]+$`.
#[test]
fn reserved_prefix_is_open() {
    let mut w = win("reserved");
    w.ui_build(Tree::new(
        FuiBox::new().name("__fui_1").add(FuiLabel::new().name("lbl").text("x")),
    ))
    .expect("префиксное имя проходит сборку");
    let h = w.find_widget("lbl").expect("дескриптор");
    assert!(h.set_name(Some("__fui_9")).is_ok(), "переименование в префиксное имя отклонено");
    assert!(h.is_alive(), "живость не пережила переименование");
    assert!(taken(&w, "__fui_9"), "новое имя не попало в индекс окна");
    assert!(h.set_name(Some("renamed")).is_ok(), "обычное переименование отклонено");
    assert!(h.is_alive(), "живость не пережила переименование");
    assert!(!taken(&w, "__fui_9"), "старое имя осталось в индексе окна");
    assert_eq!(kernel_name(&h).as_deref(), Some("renamed"));
}

/// Два узла одного дерева с одним именем: ядро отказало бы второму на создании
/// (безликий `FORMA_UI_ERR_CREATE`), слой отвечает точной причиной.
#[test]
fn duplicate_names_in_one_tree_are_named() {
    let mut w = win("dup");
    let err = w
        .ui_build(Tree::new(
            FuiBox::new()
                .name("same")
                .add(FuiLabel::new().name("same").text("a")),
        ))
        .expect_err("дубликат имени в одном дереве");
    assert_eq!(err.error.name(), "duplicate_name", "фактическая диагностика: {err:?}");
    assert_eq!(forma::handle_count(), 0);
}

/// Имя вне грамматики ядра (`^[a-z0-9_]+$`) остаётся отказом ядра, но
/// предсказуемым: ошибка сборки, живое окно, ноль записей слоя, без паники.
#[test]
fn kernel_invalid_name_fails_cleanly() {
    let mut w = win("invalid");
    let r = w.ui_build(Tree::new(FuiBox::new().name("Bad Name").add(FuiLabel::new().text("a"))));
    match r {
        Ok(_) => panic!("ядро приняло имя вне грамматики — проверка не сработала"),
        Err(e) => assert_eq!(e.error.name(), "create", "фактическая диагностика: {e:?}"),
    }
    assert!(w.is_open(), "окно повреждено отказом");
    assert!(w
        .ui_build(Tree::new(FuiBox::new().name("good")))
        .is_ok());
}

/// Попап делит дерево и индекс имён с окном-носителем: безымянные узлы попапа не
/// должны сталкиваться ни с именем носителя, ни между собой, ни между
/// пересборками, а закрытие панели обязано снять её слойную запись.
#[test]
fn popup_shares_window_tree_without_name_collisions() {
    let mut w = win("popup");
    w.ui_build(Tree::new(
        FuiBox::new().name("host").add(FuiLabel::new().name("lbl").text("x")),
    ))
    .expect("дерево носителя");
    let w2 = w.find_widget("host").expect("host");
    assert_eq!(kernel_name(&w2).as_deref(), Some("host"), "явное имя попапом не перезаписывается");

    let base = forma::handle_count();
    assert_eq!(base, 0, "дерево носителя без поведения уже создало слойные записи");
    for i in 0..4 {
        let mut popup = match w.ui_popup(
            FormaPopupConfig::default(),
            Tree::new(
                FuiBox::new()
                    .name(format!("pop_{i}_root"))
                    .add(FuiLabel::new().text("без имени"))
                    .add(FuiLabel::new().name("pop_named")),
            ),
        ) {
            Ok(p) => p,
            Err(e) => panic!("пересборка попапа {i} отклонена: {e:?}"),
        };
        {
            assert_eq!(popup.handles().len(), 3, "попап: 3 узла -> 3 дескриптора");
            assert_eq!(forma::handle_count(), base + 1, "открытая панель не учтена слоем");
            let _ = popup.close();
        }
        // Панели живут в окне, пока их не закрыли (forma_window.c:279 — при
        // смерти владельца), поэтому одно и то же имя доступно следующему попапу
        // только после снятия предыдущего: имена уникальны на окно.
        drop(popup);
        assert_eq!(forma::handle_count(), base, "попап {i} оставил записи слоя");
    }
    assert!(w.find_widget("host").is_some(), "дерево носителя пострадало от попапов");
    assert_eq!(kernel_name(&w2).as_deref(), Some("host"));
    assert!(
        w.widgets().iter().all(|h| !kernel_name(h).is_some_and(|n| n.starts_with("__fui_"))),
        "в дереве окна осталось авто-именем, которого слой больше не выдаёт"
    );
}
