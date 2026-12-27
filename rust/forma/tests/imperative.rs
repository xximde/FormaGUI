//! Императивный слой: создание виджетов, прикрепление, обратное чтение,
//! спутники, попапы, шаблоны Recycler и снятие payload'ов.
//!
//! Прогон по живому ядру, без имитаторов. Окна не показываются: кадры и
//! layout выполняются и на скрытом окне (гейт — явный `forma_window_hide`,
//! `forma_window.c:1035`), поэтому замечание 5 здесь не требует видимости, а
//! пиксельная приёмка живёт в `tests/visual.rs`. Батарея однопоточна: `cargo t`.
//!
//! Диалог выбора файла здесь не вызывается: `forma_window_show_file_dialog`
//! поднимает модальный проводник и ждёт ввода человека, а закрытие окна под
//! открытым диалогом — гонка, а не контракт. Проверяемая часть (соответствие
//! среза фильтров массиву со счётчиком) покрыта unit-тестом
//! `imperative::tests::file_dialog_filters_marshal_with_matching_count`; путь
//! payload'а остаётся на ручной приёмке.

use forma::handle_count;
use forma::imperative::{name_valid, FormaTemplate};
use forma::prelude::*;
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::CString;
use std::rc::Rc;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig::new()
        .title(tag)
        .width(480)
        .height(360)
        .create()
        .expect("forma_window_create")
}

fn taken(w: &FormaWindow, name: &str) -> bool {
    let n = CString::new(name).unwrap();
    !unsafe { f::forma_window_find_widget(forma::raw::window(w), n.as_ptr()) }.is_null()
}

/// Созданный виджет существует отдельно от дерева: `create` не прикрепляет его
/// (`forma_box.c:860-886`), прикрепление — отдельная операция.
#[test]
fn created_widget_is_detached_until_attached() {
    let w = win("imp-detached");
    let root = w
        .box_create(&FormaBoxConfig {
            direction: Some(FormaDirection::Vertical),
            ..Default::default()
        })
        .expect("forma_box_create");
    assert!(root.is_alive(), "detached-виджет обязан резолвиться по идентификатору");
    assert!(w.root().is_none(), "create не имеет права менять корень окна");

    let label = w
        .label_create(&FormaLabelConfig {
            text: Some("Welcome".into()),
            ..Default::default()
        })
        .expect("forma_label_create");
    assert!(root.add(&label), "forma_widget_add отказал");
    assert!(w.set_root(&root), "forma_window_set_root отказал");
    assert_eq!(w.root().map(|r| r.id()), Some(root.id()), "корень — тот же виджет");

    let back = root.box_get().expect("forma_box_get");
    assert_eq!(back.direction, Some(FormaDirection::Vertical));
    let lab = label.label_get().expect("forma_label_get");
    assert_eq!(
        lab.text.as_ref().map(|t| t.as_cstr().to_string_lossy().into_owned()),
        Some("Welcome".to_string()),
        "обратное чтение обязано вернуть то, что отдало ядро"
    );
}

/// Дескриптор безымянного созданного виджета не получает имени и всё равно резолвится, пока виджет жив — в том числе в
/// detached-состоянии.
///
/// Контракт ядра (`forma_widget.c:267-271`): вместе с виджетом умирает ЕГО узел,
/// а дети становятся самостоятельными staged-верхами. Удаление родителя поэтому
/// НЕ снимает детей — они живы, пока их не удалят (или не закроют окно), и это не
/// накопление: у каждого остаётся соответствующий живой виджет.
#[test]
fn unnamed_created_widget_is_nameless_and_forgets_on_destroy() {
    let w = win("imp-name");
    let base = handle_count();
    let b = w.box_create(&FormaBoxConfig::default()).expect("box_create");
    assert_eq!(b.name(), None, "слой выдал имя безымянному созданному виджету");
    assert!(b.is_alive(), "detached-виджет не резолвится по идентификатору");
    assert_eq!(handle_count(), base, "создание виджета без поведения завело слойную запись");
    let kid = w.label_create(&FormaLabelConfig::default()).expect("label_create");
    assert!(b.add(&kid));
    assert!(b.destroy(), "forma_widget_destroy отказал на detached");
    assert!(!b.is_alive(), "мёртвый дескриптор обязан перестать резолвиться");
    assert_eq!(handle_count(), base, "снятие виджета оставило слойную запись");
    assert!(kid.is_alive(), "ребёнок живёт независимо от удалённого staged-родителя");
    assert!(kid.destroy(), "forma_widget_destroy отказал на осиротевшем ребёнке");
    assert!(!kid.is_alive(), "мёртвый ребёнок остался разрешимым");
    assert_eq!(handle_count(), base, "записи поддерева не сняты (утечка слоя)");
}

/// `name_valid` гарантирует отсутствие коллизий, а не уменьшает вероятность:
/// грамматику ядра слой дополняет отказом зарезервированного префикса.
#[test]
fn name_valid_rejects_reserved_prefix_and_bad_grammar() {
    assert!(name_valid("host_panel1"));
    assert!(!name_valid("__fui_user"), "префикс SDK пропущен как пользовательское имя");
    assert!(!name_valid("Host"), "верхний регистр не проходит грамматику ядра");
    assert!(!name_valid("host-name"), "дефис не проходит грамматику ядра");
    assert!(!name_valid("с кириллицей"), "не-ASCII не проходит грамматику ядра");
    assert!(!name_valid("with\0nul"), "внутренний NUL не может быть C-именем");
    // Отклонение резерва — не только в валидаторе: сеттер имени тоже отказывает.
    let w = win("imp-name2");
    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(!b.set_name("__fui_under_user_control"), "именование в обход резерва прошло");
    assert!(b.set_name("panel_a"), "валидное имя отвергнуто");
    assert!(taken(&w, "panel_a"), "переименование не попало в индекс окна");
    assert_eq!(b.name().map(|n| n.to_str().unwrap().to_string()), Some("panel_a".into()));
}

/// Императивная замена корня НЕ снимает дескрипторы нового дерева (в отличие от
/// `set_ui`): пересборка убирает только мёртвые записи.
#[test]
fn imperative_set_root_keeps_new_descriptors_alive() {
    let mut w = win("imp-root");
    let old = Tree::new(
        FuiBox::new()
            .name("decl_root")
            .add(FuiLabel::new().name("decl_label").text("x")),
    );
    w.set_ui(old).expect("декларативная сборка");
    let decl = w.widgets();
    assert_eq!(decl.len(), 2, "декларативные дескрипторы не выдались");
    assert!(decl.iter().all(|h| h.is_alive()));

    let r1 = w.box_create(&FormaBoxConfig::default()).expect("box");
    let l1 = w.label_create(&FormaLabelConfig::default()).expect("label");
    r1.add(&l1);
    let before = handle_count();
    assert!(w.set_root(&r1));
    assert!(r1.is_alive() && l1.is_alive(), "новое дерево снято вместе со старым");
    assert!(!decl.iter().any(|h| h.is_alive()), "старое дерево осталось живым");
    assert!(handle_count() <= before, "пересъёмка живости добавила записей: {before} -> {}", handle_count());
}

/// Обратное чтение позиции/pivot сохраняет unset-флаги ядра: незаданная ось
/// даёт `None`, а не ноль.
#[test]
fn position_and_constraints_readback_preserve_unset() {
    let w = win("imp-pos");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root));
    let (x, y) = root.get_position().expect("forma_widget_get_position");
    assert!(x.is_none() && y.is_none(), "незаданная ось читается как ноль: {x:?} {y:?}");

    assert!(root.set_position(FormaPos::Px(12.0), FormaPos::Px(7.0)));
    let (x, y) = root.get_position().unwrap();
    assert!(matches!(x, Some(FormaPos::Px(v)) if (v - 12.0).abs() < 1e-6), "x: {x:?}");
    assert!(matches!(y, Some(FormaPos::Px(v)) if (v - 7.0).abs() < 1e-6), "y: {y:?}");

    assert!(root.set_constraints(&FormaConstraints {
        min_width: Some(100.0),
        max_width: None,
        min_height: Some(40.0),
        max_height: None,
    }));
    let c = root.get_constraints().expect("forma_widget_get_constraints");
    assert_eq!(c.min_width, Some(100.0));
    assert_eq!(c.min_height, Some(40.0));
    assert_eq!(c.max_width, None, "unset-ограничение читается как значение");
}

/// Стиль tooltip: значения копируются ядром, `get` возвращает их вместе с
/// unset-флагами; `None` в сеттере = стиль по умолчанию (forma_tooltip.h:59-78).
#[test]
fn tooltip_style_roundtrip_and_reset() {
    let w = win("imp-tooltip");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root));
    let st = FormaTooltipStyle {
        background: Some(FormaColor::from_srgb8(10, 20, 30, 255)),
        text_color: Some(FormaColor::from_srgb8(200, 210, 220, 255)),
        padding: Some(FormaPadding::new(9.0)),
        rounding: Some(4.0),
        max_width: Some(222.0),
        delay: Some(0.7),
        ..Default::default()
    };
    assert!(w.set_tooltip_style(Some(&st)), "forma_window_set_tooltip_style отказал");
    let back = w.get_tooltip_style().expect("forma_window_get_tooltip_style");
    // Каналы хранятся в линейном свете (forma_color.h), поэтому сравнение —
    // с тем же значением, которое дал конструктор sRGB, а не с байтами.
    let want = FormaColor::from_srgb8(10, 20, 30, 255);
    let got = back.background.expect("цвет фона прочитан unset");
    assert!(
        [(got.r, want.r), (got.g, want.g), (got.b, want.b), (got.a, want.a)]
            .iter()
            .all(|(a, b)| (a - b).abs() < 1e-6),
        "цвет прошёл через ядро искажённым: {got:?} != {want:?}"
    );
    assert_eq!(back.rounding, Some(4.0));
    assert_eq!(back.max_width, Some(222.0));
    assert_eq!(back.delay, Some(0.7), "задержка читается в тех же единицах, что задана");
    assert!(back.font.is_none(), "шрифт не задавался");

    assert!(w.set_tooltip_style(None), "сброс стиля отказал");
    let d = w.get_tooltip_style().expect("style");
    // `get` возвращает ХРАНИМЫЕ значения вместе с unset-флагами (forma_tooltip.h
    // читает структуру окна, а не эффективный стиль кадра). После сброса флаги
    // сняты, поэтому поля читаются как `None`, а не как документированные
    // константы: значения по умолчанию ядро применяет при рендере и не пишет их
    // обратно в состояние окна.
    assert_eq!(d.max_width, None, "сброс стиля оставил хранимое значение");
    assert_eq!(d.rounding, None);
    assert_eq!(d.background, None);
}

/// `forma_window_get_font`/`forma_widget_get_font` — предикаты, а не указатель
/// наружу: ресурс ядра не переживёт окно.
#[test]
fn font_predicates_instead_of_raw_pointer() {
    let mut w = win("imp-font");
    assert!(!w.has_own_font(), "новое окно уже имеет свой шрифт");
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let Some(font) = FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0) else {
        eprintln!("[skip] нет шрифтов в {fonts} (FORMA_FONTS_DIR)");
        return;
    };
    assert!(w.set_font(&font));
    assert!(w.has_own_font() && w.font_is(&font));
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root));
    assert!(!root.has_own_font(), "у созданного виджета своего шрифта нет");
    assert!(!root.font_is(&font));
}

/// Спутник: id + короткое заимствование владельца, предикат владельца и
/// спутник-only операции (`forma_floatwin_*`, forma_floatwin.h:23-25).
#[test]
fn floatwin_ops_and_owner_predicate() {
    let mut w = win("imp-float");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root));
    assert!(!w.is_floatwin(), "корневое окно помечено как спутник");

    // Контракт ядра: конфигурация спутника проходит ту же проверку, что и окно
    // (`forma_window.c:27-40` требует width > 0 и height > 0), поэтому размер
    // обязан быть задан — SDK его не выдумывает.
    let fid = w
        .floatwin_create(
            &FormaFloatWinConfig::new()
                .focusable(true)
                .window(FormaWindowConfig::new().width(240).height(180)),
        )
        .expect("forma_floatwin_create");
    assert!(w.floatwins().contains(&fid), "спутник не перечислен у владельца");
    {
        let mut fw = w.satellite(fid).expect("forma_floatwin id");
        assert!(fw.is_floatwin(), "forma_floatwin_get_owner не опознал спутника");
        assert!(fw.set_position(FormaPos::Px(20.0), FormaPos::Px(30.0)), "forma_floatwin_set_position");
        assert!(fw.set_size(240, 180), "forma_floatwin_set_size");
        assert!(fw.set_anchor(&root, FormaPos::Px(4.0), FormaPos::Px(4.0)), "forma_floatwin_set_anchor");
        // Спутник остаётся окном: содержимое создаётся в его собственном дереве.
        let b = fw.box_create(&FormaBoxConfig::default()).expect("box в спутнике");
        assert!(fw.set_root(&b));
    }
    // Заимствование спутника закончилось — владельцем снова можно управлять,
    // то есть цикл окна не блокируется открытым спутником.
    w.render();
    assert!(w.satellite(fid).expect("спутник жив").is_open());
    assert!(w.close_floatwin(fid), "forma_window_destroy спутника");
    assert!(w.satellite(fid).is_none(), "снятый спутник остался у владельца");
    w.render();
}

/// Спутник, не закрытый вручную, умирает вместе с владельцем: порядок держит
/// `FormaWindow::Drop`, а не пользователь. Записью слоя в V3 считается только
/// поведение виджета, поэтому спутнику заводится подписка — иначе сравнивать нечего.
#[test]
fn floatwin_release_leaves_no_records() {
    let mut w = win("imp-order");
    let base = handle_count();
    let fid = w
        .floatwin_create(
            &FormaFloatWinConfig::new().window(FormaWindowConfig::new().width(200).height(140)),
        )
        .expect("floatwin");
    let sat;
    {
        let fw = w.satellite(fid).expect("спутник");
        let b = fw.box_create(&FormaBoxConfig::default()).expect("box");
        assert!(fw.set_root(&b));
        assert!(fw.is_open());
        // У созданного виджета слойной записи нет: только поведение её создаёт.
        assert_eq!(handle_count(), base, "выдача дескриптора спутника завела запись слоя");
        let id = b.on(FormaEventType::MouseDown, |_| {});
        assert_ne!(id, 0, "подписка на виджете спутника не принята");
        assert!(b.is_alive(), "дескриптор из дерева спутника не резолвится");
        sat = b;
    }
    assert_eq!(
        handle_count(),
        base + 1,
        "поведение на виджете спутника не учтено слоем: {} против {}",
        handle_count(),
        base + 1
    );
    drop(w);
    assert_eq!(handle_count(), base, "спутник оставил записи слоя после смерти владельца");
    assert!(!sat.is_alive(), "дескриптор спутника резолвится после уничтожения владельца");
}

/// Попап без декларативного содержимого: панель, контент-хост, добавление
/// виджета и снятие дескрипторов закрытием панели.
///
/// Границы обязательны: `forma_popup_open`/`forma_popup_open_at` отказывают,
/// пока `bounds` не задан (`forma_popup.c:353`, `:406`), а задаётся он только
/// `forma_popup_set_bounds` (`forma_popup.c:240-255`). Ядро не выбирает размер
/// само, и слой тоже.
#[test]
fn popup_create_add_and_destroy_releases_descriptors() {
    let mut w = win("imp-popup");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root));
    let base = handle_count();

    let pid = w.popup_create(&FormaPopupConfig::new().modal(false)).expect("forma_popup_create");
    assert!(w.popups().contains(&pid), "панель не перечислена у окна");
    let row = w.box_create(&FormaBoxConfig::default()).expect("box in popup");
    assert!(w.popup(pid).expect("панель").add(&row), "forma_widget_add к контенту попапа отказал");
    assert!(row.is_alive());
    assert!(w.popup(pid).expect("панель").content().expect("хост").is_alive(),
        "контент-хост обязан резолвиться по идентификатору");
    {
        let p = w.popup(pid).expect("панель");
        assert!(!p.open(), "открытие панели без границ должно отказывать");
        assert!(p.set_bounds(12.0, 16.0, 200.0, 120.0), "forma_popup_set_bounds");
        assert!(p.open(), "forma_popup_open отказал");
        assert!(p.is_open());
    }
    w.render();
    assert!(w.popup(pid).expect("панель").close());
    assert!(w.close_popup(pid), "forma_popup_destroy");
    assert!(w.popup(pid).is_none(), "снятая панель осталась у окна");
    assert!(!row.is_alive(), "дескриптор попапа пережил закрытие панели");
    assert_eq!(handle_count(), base, "попап оставил слойные записи");
}

/// Шаблон Recycler: фабрика и достройка работают через `FormaUiContext`
/// (замыкание `'static` не может получить `&FormaWindow`), а payload снимается
/// вместе с виджетом.
#[test]
fn recycler_template_binds_rows_and_releases_payload() {
    let mut w = win("imp-recycler");
    let base = handle_count();
    let list = w
        .recycler_create(&FormaRecyclerConfig {
            direction: Some(FormaDirection::Vertical),
            default_item_height: Some(24.0),
            ..Default::default()
        })
        .expect("forma_recycler_create");
    assert!(w.set_root(&list));

    let created = Rc::new(RefCell::new(0usize));
    let bound = Rc::new(RefCell::new(Vec::<u64>::new()));
    let filled = Rc::new(RefCell::new(0usize));
    let (c1, b1, f1) = (Rc::clone(&created), Rc::clone(&bound), Rc::clone(&filled));

    let tpl = FormaTemplate::new(
        1,
        move |ctx| {
            *c1.borrow_mut() += 1;
            // Корень строки — контейнер: `accepts_children` у Label снят
            // (`forma_recycler.c:1187` для самого recycler, классы виджетов
            // аналогичны), поэтому композитная строка собирается в Box.
            ctx.box_create(&FormaBoxConfig {
                direction: Some(FormaDirection::Horizontal),
                ..Default::default()
            })
        },
        move |item, index| {
            b1.borrow_mut().push(index);
            assert!(item.is_alive(), "bind получил мёртвый дескриптор");
        },
    )
    .fill(move |ctx, root, _tid| {
        *f1.borrow_mut() += 1;
        // `fill` — единственное место рендер-фазы, где разрешён add
        // (forma_recycler.h:59-86): композитная строка из двух виджетов.
        if let Some(icon) = ctx.label_create(&FormaLabelConfig::default()) {
            assert!(root.add(&icon), "forma_widget_add внутри fill отказал");
        }
    });

    assert!(list.add_template(tpl), "forma_recycler_add_template отказал");
    assert!(list.recycler_set_count(4), "forma_recycler_set_count отказал");
    assert!(list.recycler_refresh(), "forma_recycler_refresh отказал");
    w.render();
    let rows = bound.borrow().len();
    assert!(rows > 0, "экземпляры не привязаны: create={}, fill={}", created.borrow(), filled.borrow());
    assert_eq!(*created.borrow(), rows, "создано экземпляров не по числу bind");
    assert_eq!(*filled.borrow(), rows, "fill вызван не на каждый экземпляр");

    // Уничтожение списка снимает payload шаблона, записи экземпляров и запись
    // самого списка — базовый счётчик берётся до его создания.
    // Линкованный recycler умирает через `forma_widget_delete` — отложенно, до
    // фиксации очереди мутаций дерева (`forma_recycler.c:1979-1983`), поэтому
    // освобождение видно после ближайшего кадра, а не внутри вызова.
    assert!(list.recycler_destroy(), "forma_recycler_destroy отказал");
    w.render();
    assert_eq!(handle_count(), base, "payload шаблона/экземпляров остался в слое");
}
