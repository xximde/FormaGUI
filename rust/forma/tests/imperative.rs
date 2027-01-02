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

use forma::forma_widget_name_valid;
use forma::handle_count;
use forma::imperative::FormaTemplate;
use forma::prelude::*;
use forma_sys as f;
use std::cell::RefCell;
use std::ffi::CString;
use std::rc::Rc;
use std::sync::Arc;
use std::sync::atomic::{AtomicUsize, Ordering};

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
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
    assert!(w.get_root().is_none(), "create не имеет права менять корень окна");

    let label = w
        .label_create(&FormaLabelConfig {
            text: Some("Welcome".into()),
            ..Default::default()
        })
        .expect("forma_label_create");
    assert!(root.add(&label).is_ok(), "forma_widget_add отказал");
    assert!(w.set_root(&root).is_ok(), "forma_window_set_root отказал");
    assert_eq!(w.get_root().map(|r| r.get_id()), Some(root.get_id()), "корень — тот же виджет");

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
    assert_eq!(b.get_name(), None, "слой выдал имя безымянному созданному виджету");
    assert!(b.is_alive(), "detached-виджет не резолвится по идентификатору");
    assert_eq!(handle_count(), base, "создание виджета без поведения завело слойную запись");
    let kid = w.label_create(&FormaLabelConfig::default()).expect("label_create");
    assert!(b.add(&kid).is_ok());
    assert!(b.destroy().is_ok(), "forma_widget_destroy отказал на detached");
    assert!(!b.is_alive(), "мёртвый дескриптор обязан перестать резолвиться");
    assert_eq!(handle_count(), base, "снятие виджета оставило слойную запись");
    assert!(kid.is_alive(), "ребёнок живёт независимо от удалённого staged-родителя");
    assert!(kid.destroy().is_ok(), "forma_widget_destroy отказал на осиротевшем ребёнке");
    assert!(!kid.is_alive(), "мёртвый ребёнок остался разрешимым");
    assert_eq!(handle_count(), base, "записи поддерева не сняты (утечка слоя)");
}

/// `forma_widget_name_valid` — прямая передача ядерной грамматики (A10.4): резерва имён у
/// слоя больше нет, `__fui_*` проверяется ядром как обычное имя.
#[test]
fn name_valid_kernel_grammar_only() {
    assert!(forma_widget_name_valid("host_panel1"));
    assert!(forma_widget_name_valid("__fui_user"), "грамматически валидное имя отвергнуто");
    assert!(!forma_widget_name_valid("Host"), "верхний регистр не проходит грамматику ядра");
    assert!(!forma_widget_name_valid("host-name"), "дефис не проходит грамматику ядра");
    assert!(!forma_widget_name_valid("с кириллицей"), "не-ASCII не проходит грамматику ядра");
    assert!(!forma_widget_name_valid("with\0nul"), "внутренний NUL не может быть C-именем");
    let w = win("imp-name2");
    let b = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(b.set_name(Some("__fui_under_user_control")).is_ok(), "сеттер отверг имя, валидное для ядра");
    assert!(b.set_name(Some("panel_a")).is_ok(), "валидное имя отвергнуто");
    assert!(taken(&w, "panel_a"), "переименование не попало в индекс окна");
    assert_eq!(b.get_name().map(|n| n.to_str().unwrap().to_string()), Some("panel_a".into()));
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
    w.ui_build(old).expect("декларативная сборка");
    let decl = w.widgets();
    assert_eq!(decl.len(), 2, "декларативные дескрипторы не выдались");
    assert!(decl.iter().all(|h| h.is_alive()));

    let r1 = w.box_create(&FormaBoxConfig::default()).expect("box");
    let l1 = w.label_create(&FormaLabelConfig::default()).expect("label");
    assert!(r1.add(&l1).is_ok());
    let before = handle_count();
    assert!(w.set_root(&r1).is_ok());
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
    assert!(w.set_root(&root).is_ok());
    let (x, y) = root.get_position().expect("forma_widget_get_position");
    assert_eq!((x, y), (FormaPos::Unset, FormaPos::Unset), "незаданная ось читается как ноль: {x:?} {y:?}");

    assert!(root.set_position(FormaPos::Px(12.0), FormaPos::Px(7.0)).is_ok());
    let (x, y) = root.get_position().unwrap();
    assert!(matches!(x, FormaPos::Px(v) if (v - 12.0).abs() < 1e-6), "x: {x:?}");
    assert!(matches!(y, FormaPos::Px(v) if (v - 7.0).abs() < 1e-6), "y: {y:?}");

    assert!(root.set_constraints(&FormaConstraints {
        min_width: Some(forma_metric(100.0)),
        max_width: None,
        min_height: Some(forma_metric(40.0)),
        max_height: None,
    }).is_ok());
    let c = root.get_constraints().expect("forma_widget_get_constraints");
    assert_eq!(c.min_width, Some(forma_metric(100.0)));
    assert_eq!(c.min_height, Some(forma_metric(40.0)));
    assert_eq!(c.max_width, None, "unset-ограничение читается как значение");
}

/// Стиль tooltip: значения копируются ядром, `get` возвращает их вместе с
/// unset-флагами; `None` в сеттере = стиль по умолчанию (forma_tooltip.h:59-78).
#[test]
fn tooltip_style_roundtrip_and_reset() {
    let w = win("imp-tooltip");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    let st = FormaTooltipStyle {
        background: Some(FormaColor::from([10u8, 20, 30, 255])),
        text_color: Some(FormaColor::from([200u8, 210, 220, 255])),
        padding: Some(FormaPadding::padding(9.0)),
        rounding: Some(forma_rounding(4.0)),
        max_width: Some(forma_metric(222.0)),
        delay: Some(FormaDuration::sec(0.7)),
        ..Default::default()
    };
    assert!(w.set_tooltip_style(Some(&st)).is_ok(), "forma_window_set_tooltip_style отказал");
    let back = w.get_tooltip_style().expect("forma_window_get_tooltip_style");
    // Каналы хранятся в линейном свете (forma_color.h), поэтому сравнение —
    // с тем же значением, которое дал конструктор sRGB, а не с байтами.
    let want = FormaColor::from([10u8, 20, 30, 255]);
    let got = back.background.expect("цвет фона прочитан unset");
    assert!(
        [(got.r, want.r), (got.g, want.g), (got.b, want.b), (got.a, want.a)]
            .iter()
            .all(|(a, b)| (a - b).abs() < 1e-6),
        "цвет прошёл через ядро искажённым: {got:?} != {want:?}"
    );
    assert_eq!(back.rounding, Some(forma_rounding(4.0)));
    assert_eq!(back.max_width, Some(forma_metric(222.0)));
    assert_eq!(back.delay, Some(FormaDuration::sec(0.7)), "задержка читается в тех же единицах, что задана");
    assert!(back.font.is_none(), "шрифт не задавался");

    assert!(w.set_tooltip_style(None).is_ok(), "сброс стиля отказал");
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
    let font = match FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0) {
        Ok(f) => f,
        Err(FormaError::Create) => {
            eprintln!("[skip] нет шрифтов в {fonts} (FORMA_FONTS_DIR)");
            return;
        }
        Err(e) => panic!("форма-шрифт: {e:?}"),
    };
    assert!(w.set_font(&font).is_ok());
    assert!(w.has_own_font() && w.font_is(&font));
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    assert!(!root.has_own_font(), "у созданного виджета своего шрифта нет");
    assert!(!root.font_is(&font));
}

/// Спутник: id + короткое заимствование владельца, предикат владельца и
/// спутник-only операции (`forma_floatwin_*`, forma_floatwin.h:23-25).
#[test]
fn floatwin_ops_and_owner_predicate() {
    let mut w = win("imp-float");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    assert!(!w.is_floatwin(), "корневое окно помечено как спутник");

    // Контракт ядра: конфигурация спутника проходит ту же проверку, что и окно
    // (`forma_window.c:27-40` требует width > 0 и height > 0), поэтому размер
    // обязан быть задан — SDK его не выдумывает.
    let mut fw = w
        .floatwin_create(
            &FormaFloatWinConfig { focusable: forma_bool(true), window: FormaWindowConfig { width: 240, height: 180, ..Default::default() }, ..Default::default() },
        )
        .expect("forma_floatwin_create");
    assert!(fw.is_floatwin(), "forma_floatwin_get_owner не опознал спутника");
    assert!(fw.floatwin_set_position(FormaPos::Px(20.0), FormaPos::Px(30.0)).is_ok(), "forma_floatwin_set_position");
    assert!(fw.floatwin_set_size(240, 180).is_ok(), "forma_floatwin_set_size");
    assert!(fw.floatwin_set_anchor(&root, FormaPos::Px(4.0), FormaPos::Px(4.0)).is_ok(), "forma_floatwin_set_anchor");
    // Спутник остаётся окном: содержимое создаётся в его собственном дереве.
    let b = fw.box_create(&FormaBoxConfig::default()).expect("box в спутнике");
    assert!(fw.set_root(&b).is_ok());
    // Спутник — собственность слоя, но цикл владельца не блокируется открытым
    // спутником: кадры идут при живой обёртке.
    w.render();
    assert!(fw.is_open());
    drop(fw);
    w.render();
}

/// Спутник, не закрытый вручную, умирает вместе с владельцем: порядок держит
/// `FormaWindow::Drop`, а не пользователь. Записью слоя в V3 считается только
/// поведение виджета, поэтому спутнику заводится подписка — иначе сравнивать нечего.
#[test]
fn floatwin_release_leaves_no_records() {
    let mut w = win("imp-order");
    let base = handle_count();
    let fw = w
        .floatwin_create(
            &FormaFloatWinConfig { window: FormaWindowConfig { width: 200, height: 140, ..Default::default() }, ..Default::default() },
        )
        .expect("floatwin");
    let sat = {
        let b = fw.box_create(&FormaBoxConfig::default()).expect("box");
        assert!(fw.set_root(&b).is_ok());
        assert!(fw.is_open());
        // У созданного виджета слойной записи нет: только поведение её создаёт.
        assert_eq!(handle_count(), base, "выдача дескриптора спутника завела запись слоя");
        let id = b.on(FormaEventType::MouseDown, |_| {}).expect("forma_widget_on подписка");
        assert_ne!(id, 0, "подписка на виджете спутника не принята");
        assert!(b.is_alive(), "дескриптор из дерева спутника не резолвится");
        b
    };
    assert_eq!(
        handle_count(),
        base + 1,
        "поведение на виджете спутника не учтено слоем: {} против {}",
        handle_count(),
        base + 1
    );
    // Обёртка спутника ещё жива, но владельца нет: ядро каскадом сняло
    // спутник, drop обёртки гаснет без destroy.
    drop(w);
    drop(fw);
    assert_eq!(handle_count(), base, "спутник оставил записи слоя после смерти владельца");
    assert!(!sat.is_alive(), "дескриптор спутника резолвится после уничтожения владельца");
}

/// Попап без декларативного содержимого: панель, контент-хост, добавление
/// виджета и снятие дескрипторов вместе с обёрткой панели.
///
/// Границы обязательны: `forma_popup_open`/`forma_popup_open_at` отказывают,
/// пока `bounds` не задан (`forma_popup.c:353`, `:406`), а задаётся он только
/// `forma_popup_set_bounds` (`forma_popup.c:240-255`). Ядро не выбирает размер
/// само, и слой тоже.
#[test]
fn popup_create_add_and_destroy_releases_descriptors() {
    let mut w = win("imp-popup");
    let root = w.box_create(&FormaBoxConfig::default()).expect("box");
    assert!(w.set_root(&root).is_ok());
    let base = handle_count();

    let mut p = w.popup_create(&FormaPopupConfig { modal: forma_bool(false), ..Default::default() }).expect("forma_popup_create");
    assert_eq!(handle_count(), base + 1, "панель не учтена слоем");
    let row = w.box_create(&FormaBoxConfig::default()).expect("box in popup");
    assert!(p.add(&row).is_ok(), "forma_widget_add к контенту попапа отказал");
    assert!(row.is_alive());
    assert!(p.get_content().expect("хост").is_alive(),
        "контент-хост обязан резолвиться");
    assert!(p.open().is_err(), "открытие панели без границ должно отказывать");
    assert!(p.set_bounds(12.0, 16.0, 200.0, 120.0).is_ok(), "forma_popup_set_bounds");
    assert!(p.open().is_ok(), "forma_popup_open отказал");
    assert!(p.is_open());
    w.render();
    assert!(p.close().is_ok());
    drop(p);
    assert!(!row.is_alive(), "дескриптор попапа пережил снятие панели");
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
        .recycler_create(
            &FormaRecyclerConfig {
                direction: Some(FormaDirection::Vertical),
                default_item_height: Some(forma_metric(24.0)),
                ..Default::default()
            },
            None::<fn(u64) -> f32>,
            None::<fn(u64) -> u32>,
        )
        .expect("forma_recycler_create");
    assert!(w.set_root(&list).is_ok());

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
            .ok()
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
        if let Ok(icon) = ctx.label_create(&FormaLabelConfig::default()) {
            assert!(root.add(&icon).is_ok(), "forma_widget_add внутри fill отказал");
        }
    });

    assert!(list.add_template(tpl).is_ok(), "forma_recycler_add_template отказал");
    assert!(list.recycler_set_count(4).is_ok(), "forma_recycler_set_count отказал");
    assert!(list.recycler_refresh().is_ok(), "forma_recycler_refresh отказал");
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
    assert!(list.recycler_destroy().is_ok(), "forma_recycler_destroy отказал");
    w.render();
    assert_eq!(handle_count(), base, "payload шаблона/экземпляров остался в слое");
}

/// Именованные функции для A6: высота записи и выбор шаблона без захвата.
fn named_height(tr: u64) -> f32 {
    10.0 + 2.0 * (tr % 4) as f32
}
fn named_template(_tr: u64) -> u32 {
    1
}

/// Счётчик освобождения payload'а обработчика (Guard живёт в замыкании).
struct CallbackGuard(Arc<AtomicUsize>);
impl Drop for CallbackGuard {
    fn drop(&mut self) {
        self.0.fetch_add(1, Ordering::SeqCst);
    }
}

/// A6.1: оба утверждённых способа передачи обработчиков Recycler — именованные
/// функции и замыкания с захватом окружения — доступны в безопасном API для
/// height_fn и template_fn (единый `impl FnMut`).
///
/// Доказывается: оба обработчика вызываются ядром; `userdata` независимы
/// (у каждого замыкания своё окружение и свой счётчик); замена через
/// `recycler_set` освобождает прежний payload; `None`+`None` — «не трогать»
/// по контракту ядра (сброса колбэков через set нет); readback высоты по
/// именованной функции; та же пара замыканий работает в декларативном узле
/// `FuiRecycler`.
#[test]
fn recycler_callbacks_dual_mechanism_replace_and_release() {
    let mut w = win("imp-recycler-dual");
    let base = handle_count();

    let cfg = FormaRecyclerConfig {
        name: Some("dlist".into()),
        direction: Some(FormaDirection::Vertical),
        height: Some(FormaSize::fixed(120.0)),
        default_item_height: Some(forma_metric(24.0)),
        ..Default::default()
    };

    // --- Императив, именованные функции ---
    let items = Rc::new(RefCell::new(Vec::<Widget>::new()));
    let log = Rc::clone(&items);
    let list = w
        .recycler_create(&cfg, Some(named_height), Some(named_template))
        .expect("recycler_create с именованными функциями");
    assert!(w.set_root(&list).is_ok());
    let tpl = FormaTemplate::new(
        1,
        move |ctx| {
            let b = ctx
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Horizontal),
                    ..Default::default()
                })
                .ok();
            if let Some(x) = &b {
                log.borrow_mut().push(x.clone());
            }
            b
        },
        move |_item, _index| {},
    );
    assert!(list.add_template(tpl).is_ok(), "add_template отказал");
    assert!(list.recycler_set_count(4).is_ok(), "set_count отказал");
    w.render();

    // Readback: высоты экземпляров из именованной height_fn.
    let taken = items.borrow().clone();
    assert!(!taken.is_empty(), "экземпляры не созданы");
    let heights: Vec<f32> = taken.iter().filter_map(|i| i.get_item_height()).collect();
    assert!(
        heights.iter().any(|h| (h - 10.0).abs() < 1e-4) && heights.iter().any(|h| (h - 12.0).abs() < 1e-4),
        "высоты не соответствуют named_height: {heights:?}"
    );

    // --- Замена: замыкания с захватом, независимые userdata ---
    let h_calls = Arc::new(AtomicUsize::new(0));
    let t_calls = Arc::new(AtomicUsize::new(0));
    let h_dropped = Arc::new(AtomicUsize::new(0));
    let t_dropped = Arc::new(AtomicUsize::new(0));

    let gh = CallbackGuard(Arc::clone(&h_dropped));
    let gt = CallbackGuard(Arc::clone(&t_dropped));
    let hc = Arc::clone(&h_calls);
    let tc = Arc::clone(&t_calls);
    let height_closure = move |tr: u64| -> f32 {
        let _ = &gh;
        hc.fetch_add(1, Ordering::SeqCst);
        named_height(tr)
    };
    let template_closure = move |_tr: u64| -> u32 {
        let _ = &gt;
        tc.fetch_add(1, Ordering::SeqCst);
        1
    };
    assert!(list.recycler_set(&cfg, Some(height_closure), Some(template_closure)).is_ok(),
        "recycler_set с замыканиями отказал");
    // Пересчёт виртуализации обязателен: смена конфига сама по себе не
    // ре-виртуализует, и height_fn вызывается только на следующем layout-проходе.
    assert!(list.recycler_refresh().is_ok(), "refresh после замены отказал");
    w.render();
    assert!(h_calls.load(Ordering::SeqCst) > 0, "height_fn не вызван после замены");
    assert!(t_calls.load(Ordering::SeqCst) > 0, "template_fn не вызван после замены");
    assert_eq!(h_dropped.load(Ordering::SeqCst), 0, "замыкание высоты освобождено при живом списке");

    // --- «Сброс»: None+None — по контракту ядра «не трогать» ---
    // Ядро применяет колбэки только под `if (config->height_fn ||
    // config->height_userdata)` (forma_recycler.c:1439, :1472): оба NULL
    // пропускают блок, прежние fn/userdata сохраняются. Слой маппит `None` в
    // NULL fn + NULL userdata, поэтому сброс колбэков через recycler_set из
    // safe-слоя недостижим — payload снимается заменой (выше) или смертью
    // виджета (замена декларативного дерева ниже).
    assert!(list.recycler_set(&cfg, None::<fn(u64) -> f32>, None::<fn(u64) -> u32>).is_ok(),
        "recycler_set с None-колбэками отказал");
    // height_fn перечитывается при prefix_rebuild (forma_recycler.c:332 —
    // height_of зовёт fn без кэша), а refresh его запускает; render читает
    // готовый prefix и fn не вызывает — снимок счётчика до refresh.
    let before_h = h_calls.load(Ordering::SeqCst);
    assert!(list.recycler_refresh().is_ok(), "refresh после None-колбэков отказал");
    w.render();
    assert_eq!(h_dropped.load(Ordering::SeqCst), 0, "payload высоты освобождён — контракт «не трогать» нарушен");
    assert_eq!(t_dropped.load(Ordering::SeqCst), 0, "payload шаблона освобождён — контракт «не трогать» нарушен");
    assert!(h_calls.load(Ordering::SeqCst) > before_h, "прежний height_fn перестал вызываться — колбэки потеряны");

    // --- Декларативный узел: та же пара замыканий через `FuiRecycler` ---
    let gh = CallbackGuard(Arc::clone(&h_dropped));
    let hc = Arc::clone(&h_calls);
    let d_height = move |_tr: u64| -> f32 {
        let _ = &gh;
        hc.fetch_add(1, Ordering::SeqCst);
        14.0
    };
    let dt = Arc::clone(&t_calls);
    let gt = CallbackGuard(Arc::clone(&t_dropped));
    let d_template = move |_tr: u64| -> u32 {
        let _ = &gt;
        dt.fetch_add(1, Ordering::SeqCst);
        1
    };
    // FuiRecycler не может быть корнем дерева (ядро: RootKind) — под FuiBox.
    w.ui_build(Tree::new(
        FuiBox::new().add(
            FuiRecycler::new()
                .name("dlist2")
                .direction(FormaDirection::Vertical)
                .height(FormaSize::fixed(120.0))
                .default_item_height(24.0)
                .height_fn(d_height)
                .template_fn(d_template),
        ),
    ))
    .expect("декларативный FuiRecycler с обработчиками");
    let list2 = w.find_widget("dlist2").expect("декларативный список не найден");
    let ditems = Rc::new(RefCell::new(Vec::<Widget>::new()));
    let dlog = Rc::clone(&ditems);
    let tpl2 = FormaTemplate::new(
        1,
        move |ctx| {
            let b = ctx
                .box_create(&FormaBoxConfig {
                    direction: Some(FormaDirection::Horizontal),
                    ..Default::default()
                })
                .ok();
            if let Some(x) = &b {
                dlog.borrow_mut().push(x.clone());
            }
            b
        },
        move |_item, _index| {},
    );
    assert!(list2.add_template(tpl2).is_ok(), "add_template на декларативном списке отказал");
    assert!(list2.recycler_set_count(2).is_ok(), "set_count на декларативном списке отказал");
    w.render();
    let dheights: Vec<f32> = ditems.borrow().iter().filter_map(|i| i.get_item_height()).collect();
    assert!(dheights.iter().any(|h| (h - 14.0).abs() < 1e-4),
        "декларативная height_fn не применилась: {dheights:?}");

    // Замена декларативного дерева освобождает payload'ы обработчиков.
    w.ui_build(Tree::new(FuiBox::new().name("plain"))).expect("замена дерева");
    w.render();
    assert_eq!(h_dropped.load(Ordering::SeqCst), 2, "декларативный height_fn не освобождён");
    assert_eq!(t_dropped.load(Ordering::SeqCst), 2, "декларативный template_fn не освобождён");
    assert_eq!(handle_count(), base, "замена списка оставила записи слоя");
}
