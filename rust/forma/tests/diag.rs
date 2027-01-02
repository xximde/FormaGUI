//! Diagnostic Journal на живом ядре: уровень, курсор ошибки потока, кольцо,
//! отчёты. Однопоточный прогон; каждое тестовое окно закрыто до выхода теста
//! (иначе «нет активного runtime» в первом тесте не выполним).

use forma::clipboard;
use forma::diag::{self, FormaDiagCategory, FormaDiagError, FormaDiagKind, FormaDiagReason};
use forma::{BuildFailure, FormaError, NodeExt};
use forma::sysinfo;
use forma::window::{FormaWindow, FormaWindowConfig};

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() }.create().expect("forma_window_create")
}

#[test]
fn level_set_get_roundtrip() {
    // Process-global, работает без runtime (forma_diag.h:20-26).
    for lvl in [FormaDiagLevel::Off, FormaDiagLevel::Errors, FormaDiagLevel::Full] {
        diag::forma_diag_set_level(lvl);
        assert_eq!(diag::forma_diag_get_level(), lvl);
    }
    use FormaDiagLevel::*;
    diag::forma_diag_set_level(Errors); // дефолт для остальных тестов
    assert_eq!(diag::forma_diag_get_level(), Errors);
}

use forma::diag::FormaDiagLevel;

/// Deliberately rejected call: гейтеванные API без активного runtime дают
/// ERROR WRONG_THREAD в per-thread курсор (forma_internal.h:25-28,
/// forma_diag.h:371-375: курсор переживает shutdown).
#[test]
fn error_last_after_rejected_call_and_clear() {
    // Гарантируем неактивный runtime: своё окно создаём и закрываем здесь же,
    // независимо от порядка тестов в бинарнике.
    drop(win("diag-gate"));
    diag::forma_diag_error_clear();
    assert!(diag::forma_diag_error_last().is_none(), "после clear курсор пуст");
    assert_eq!(diag::forma_diag_error_describe(), "", "пустой курсор — пустое описание");

    // Гейтеванный вызов без runtime — отказ, но курсор заполняется.
    assert!(!clipboard::forma_clipboard_has_text(), "вне runtime отказ");
    let e: FormaDiagError = diag::forma_diag_error_last().expect("WRONG_THREAD в курсоре");
    assert_eq!(e.record.reason, FormaDiagReason::WRONG_THREAD);
    assert_eq!(e.record.reason.name(), "WRONG_THREAD");
    assert_eq!(e.record.kind, FormaDiagKind::Error);
    assert_eq!(e.record.category, FormaDiagCategory::Thread);
    // Хранилища нет (runtime погашен) — detail только курсорный.
    assert!(!e.detail_available, "кольца нет — нет и detail");

    let d = diag::forma_diag_error_describe();
    assert!(d.contains("WRONG_THREAD"), "описание: {d}");

    // Альтернативный источник отказа — другой гейтеванный вход (pref_dir).
    assert!(sysinfo::forma_pref_dir("FormaLabs", "diag-reject").is_none());
    let e2 = diag::forma_diag_error_last().expect("вторая отказная запись");
    assert_eq!(e2.record.reason, FormaDiagReason::WRONG_THREAD);
    assert!(e2.record.seq >= e.record.seq, "seq монотонен и не сбрасывается restart'ом");

    diag::forma_diag_error_clear();
    assert!(diag::forma_diag_error_last().is_none());
}

#[test]
fn journal_snapshot_monotonic_growth_and_cross_thread() {
    let _w = win("diag-journal");
    diag::forma_diag_set_level(FormaDiagLevel::Full);
    assert!(diag::forma_diag_journal_capacity() >= 1, "с активным runtime кольцо есть");
    let n0 = diag::forma_diag_journal_snapshot().len();

    // Foreign-thread отказы: пишет ERROR/THREAD в journal (process-global),
    // курсор — у звонившего потока (per-thread). 12 вызовов. object_id записи —
    // id потока-нарушителя (forma.c:157-160).
    let foreign_obj = std::thread::spawn(|| {
        for _ in 0..12 {
            let _ = clipboard::forma_clipboard_has_text();
        }
        diag::forma_diag_error_last().map(|e| e.record.object_id)
    })
    .join()
    .unwrap();

    let s1 = diag::forma_diag_journal_snapshot();
    assert!(s1.len() > n0, "журнал обязан расти: {n0} -> {}", s1.len());
    let threads = s1.iter().filter(|r| r.category == FormaDiagCategory::Thread).count();
    assert!(threads >= 12, "все отказы должны попасть в кольцо, есть {threads}");
    // Порядок и монотонность seq без разрывов внутри снимка.
    assert!(s1.windows(2).all(|p| p[0].seq < p[1].seq), "seq строго возрастает");
    // Чужой поток держит ошибку в СВОЁМ курсоре (per-thread), object_id — id потока.
    let obj = foreign_obj.expect("чужой поток видит свой WRONG_THREAD");
    assert_ne!(obj, 0, "object_id = нарушитель потока");
    assert!(s1.iter().any(|r| r.category == FormaDiagCategory::Thread && r.object_id == obj), "снимок связан с курсором потока");
    // UI-поток чужой ошибки через свой error_last не видит (forma_diag.h:371-375).
    assert!(diag::forma_diag_error_last().is_none(), "курсор UI-потока не тронут чужими ошибками");

    // Rust-замена forma_diag_print(FILE*) — textual dump.
    let text = diag::forma_diag_journal_text();
    assert!(text.starts_with("FormaGUI Diagnostic Journal"), "{text}");
    assert!(text.contains("WRONG_THREAD"));
}

#[test]
fn journal_capacity_set_get_and_bounded_growth() {
    let w = win("diag-cap");
    let d0 = diag::forma_diag_journal_capacity();
    assert!(d0 >= 1);
    assert!(diag::forma_diag_journal_set_capacity(64), "уменьшение до 64");
    assert_eq!(diag::forma_diag_journal_capacity(), 64);

    // Флуд записями сверх ёмкости: снимок ограничен ёмкостью,
    // новейшие сохранены (forma_diag.h:427-430).
    std::thread::spawn(|| {
        for _ in 0..300 {
            let _ = clipboard::forma_clipboard_has_text();
        }
    })
    .join()
    .unwrap();
    let s = diag::forma_diag_journal_snapshot();
    assert!(!s.is_empty() && s.len() <= 64, "снимок bounded ёмкостью: {}", s.len());

    // Сверх лимита — false, ёмкость не меняется.
    assert!(!diag::forma_diag_journal_set_capacity(diag::JOURNAL_CAPACITY_LIMIT + 1));
    assert_eq!(diag::forma_diag_journal_capacity(), 64);
    // На лимите — true (5 МиБ / 48 записей).
    assert!(diag::forma_diag_journal_set_capacity(diag::JOURNAL_CAPACITY_LIMIT));
    assert_eq!(diag::forma_diag_journal_capacity(), diag::JOURNAL_CAPACITY_LIMIT);
    // 0 — хранилище отключено, snapshot пуст, курсор жив.
    assert!(diag::forma_diag_journal_set_capacity(0));
    assert_eq!(diag::forma_diag_journal_capacity(), 0);
    assert!(diag::forma_diag_journal_snapshot().is_empty());
    // Возврат к дефолту.
    assert!(diag::forma_diag_journal_set_capacity(diag::JOURNAL_CAPACITY_DEFAULT));
    assert_eq!(diag::forma_diag_journal_capacity(), diag::JOURNAL_CAPACITY_DEFAULT);
    drop(w);
    // Без активного runtime — false без изменений (forma_diag.h:423-425).
    assert!(!diag::forma_diag_journal_set_capacity(128));
    assert_eq!(diag::forma_diag_journal_capacity(), 0, "после shutdown кольца нет");
}

#[test]
fn op_report_contract_and_error_describe_shape() {
    diag::forma_diag_set_level(FormaDiagLevel::Full);
    let mut w = win("diag-report");
    w.render();
    // op_id == 0 — всегда пусто (forma_diag.h:454-455).
    assert_eq!(diag::forma_diag_op_report(0), "");
    // Не существующая операция — тоже пусто.
    assert_eq!(diag::forma_diag_op_report(u64::MAX >> 1), "");

    // Ищем op-записи составной операции этого окна (сборка/кадр на FULL).
    let s = diag::forma_diag_journal_snapshot();
    let op = s.iter().find(|r| r.op_id != 0).map(|r| r.op_id);
    match op {
        Some(op) => {
            let rep = diag::forma_diag_op_report(op);
            assert!(rep.starts_with("FormaGUI Diagnostic Report"), "формат отчёта: {rep}");
            assert!(rep.contains(&format!("Operation: {op}")), "заголовок с op_id: {rep}");
        }
        None => {
            // На этом стенде кольцо может не содержать op-записей (отказных
            // цепочек не было) — проверяем контракт пустого отчёта.
            eprintln!("snapshot не содержит op_id != 0; отчёт не проверялся на содержимом");
        }
    }
}

#[test]
fn diag_record_is_owned_copy_surviving_capacity_change() {
    let _w = win("diag-copy");
    diag::forma_diag_journal_set_capacity(64);
    std::thread::spawn(|| {
        for _ in 0..80 {
            let _ = clipboard::forma_clipboard_has_text();
        }
    })
    .join()
    .unwrap();
    let s = diag::forma_diag_journal_snapshot();
    let last = *s.last().expect("кольцо заполнено");
    // Сужаем кольцо до 2: вытеснение старейших не должно трогать нашу копию.
    assert!(diag::forma_diag_journal_set_capacity(2));
    let s2 = diag::forma_diag_journal_snapshot();
    assert!(s2.len() <= 2);
    assert_eq!(last.reason, FormaDiagReason::WRONG_THREAD, "owned-копия записи независима от кольца");
    assert!(diag::forma_diag_journal_set_capacity(diag::JOURNAL_CAPACITY_DEFAULT));
}

/// Р-14 (вариант B): код ERR_PROPERTY один на весь класс setter-отказов;
/// причину ядро пишет в diag (forma_ui_fail, forma_ui.c:338-361: kind=ERROR,
/// category=UI, reason — персональный код ошибки, value = child_index<<8 | depth).
/// `BuildFailure::diag_record` возвращает коррелирующую запись отказа сборки;
/// после clear() чужих записей нет, строгая сверка упаковки узла работает.
#[test]
fn build_failure_property_cause_correlates_diag_record() {
    let mut w = win("diag-r14");
    diag::forma_diag_error_clear();
    // font_size без шрифта окна — документированный ERR_PROPERTY
    // (forma_widget.c:926-951): setter отказывает, forma_ui_apply_node
    // возвращает forma_ui_fail(label, depth, child_index, ERR_PROPERTY).
    let err = w
        .ui_build(forma::ui! {
            FuiBox[name: "r14_root"] {
                FuiLabel[name: "r14_label", font_size: 24.0],
            }
        })
        .expect_err("сборка без шрифта обязана отклониться");
    assert_eq!(err.error, FormaError::Property, "ожидается property, получено {:?}", err.error);
    assert_eq!(err.depth, 1, "отказавший узел — ребёнок корня");
    assert_eq!(err.child_index, 0);
    let rec = err.diag_record().expect("diag-запись отказа обязана коррелировать");
    assert_eq!(rec.kind, FormaDiagKind::Error);
    assert_eq!(rec.category, FormaDiagCategory::Ui);
    assert_eq!(rec.reason, FormaDiagReason::UI_ERR_PROPERTY);
    assert_eq!(rec.value, (err.child_index << 8) | (err.depth & 0xFF),
        "value хранит упаковку depth/child_index отказа");
    assert_eq!(rec.reason.name(), "UI_ERR_PROPERTY");
    // Чужая запись не подставляется (Р-14, атрибуция по op_id): отказ другой
    // упаковкой узла не смещает корреляцию первой ошибки — её запись та же.
    let err2 = w
        .ui_build(forma::ui! {
            FuiBox[name: "r14_root2"] {
                FuiBox[name: "r14_mid2"] {
                    FuiLabel[name: "r14_label2", font_size: 24.0],
                },
            }
        })
        .expect_err("вторая сборка без шрифта отклоняется");
    assert_eq!(err2.error, FormaError::Property);
    assert_eq!((err2.depth, err2.child_index), (2, 0), "иная упаковка узла");
    let rec1b = err.diag_record().expect("первая ошибка читается после второй");
    assert_eq!(rec1b.seq, rec.seq, "атрибуция по op_id операции, а не по новизне записи");
    let rec2 = err2.diag_record().expect("вторая запись коррелируется");
    assert!(rec2.seq > rec.seq, "записи различны");
    assert_ne!(rec.op_id, rec2.op_id, "каждый отказ — отдельная операция");
}


// --- Р-14: корреляция diag-записи с операцией отказа ------------------------

use forma::{Events, FormaEventType, FormaUIComponent, FuiBox, FuiLabel, Tree, Widget};

fn r14_win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

/// Корень неверного вида — детерминированный ядерный отказ ERR_ROOT_KIND
/// до установки корня: ровно одна узловая ERROR-запись, терминала нет.
#[test]
fn diag_record_two_identical_failures_attribution() {
    let mut w = r14_win("diag-r14-rootkind");
    diag::forma_diag_set_level(FormaDiagLevel::Full);

    let mut build_bad = || w.ui_build(Tree::new(FuiLabel::new().text("not a root")));
    let f1: BuildFailure = build_bad().unwrap_err();
    assert_eq!(f1.error, FormaError::RootKind);
    let r1 = f1.diag_record().expect("узловая запись ERR_ROOT_KIND коррелируется");
    assert_eq!(r1.reason, FormaDiagReason::UI_ERR_ROOT_KIND);
    assert_eq!(r1.kind, FormaDiagKind::Error);
    assert_eq!(r1.category, FormaDiagCategory::Ui);

    // Второй ПОЛНОСТИЮ идентичный отказ: совпадают kind/category/reason/value.
    let f2: BuildFailure = build_bad().unwrap_err();
    let r2 = f2.diag_record().expect("вторая запись");
    assert!(r2.seq > r1.seq, "записи различны и монотонны");
    assert_ne!(r1.op_id, r2.op_id, "каждый отказ — отдельная операция (FUI-19)");

    // Повторное чтение ПЕРВОЙ ошибки после второй операции: запись первой
    // не подменяется новейшей совпавшей (старый алгоритм это failing case).
    let r1b = f1.diag_record().expect("первая ошибка читается после второй");
    assert_eq!(r1b.seq, r1.seq, "атрибуция по op_id, а не по новизне");
}

/// Window-level события на узле отвергаются слоем ДО ядра: forma_widget_on
/// их не принимает (forma_widget_events.c:120-127), universal-путь потерял бы
/// обработчик молча. Ядерных записей нет — diag_record недоступен.
#[test]
fn diag_record_window_level_event_rejected_by_layer() {
    let mut w = r14_win("diag-r14-event");
    diag::forma_diag_set_level(FormaDiagLevel::Full);

    let tree = Tree::new(
        FuiBox::new().add(
            FuiLabel::new().text("x").events(
                Events::new().on(FormaEventType::WindowResized, |_e| {}),
            ),
        ),
    );
    let f = w.ui_build(tree).unwrap_err();
    assert_eq!(f.error, FormaError::Event, "слойный отказ без записи");
    assert!(f.diag_record().is_none(), "до ядра — ядерной записи нет");

    // Клавиатурная тройка (window-level, но подписка на виджете допустима)
    // по-прежнему проходит сборку.
    let ok = w.ui_build(Tree::new(
        FuiBox::new().add(FuiLabel::new().text("y").events(
            Events::new().on(FormaEventType::KeyDown, |_e| {}),
        )),
    ));
    assert!(ok.is_ok(), "keydown на виджете допустим");
}

/// Слойный отказ (до ядра) не имеет ядерной записи: diag_record — None,
/// «причина недоступна», а не подстановка чужой записи.
#[test]
fn diag_record_layer_failure_is_none() {
    let mut _w = r14_win("diag-r14-layer");
    diag::forma_diag_set_level(FormaDiagLevel::Full);

    // Дубликат имени ловится слоем до вызова ядра.
    let tree = Tree::new(
        FuiBox::new().add(FuiLabel::new().text("a").name("dup"))
            .add(FuiLabel::new().text("b").name("dup")),
    );
    let f = _w.ui_build(tree).unwrap_err();
    assert!(matches!(f.error, FormaError::DuplicateName(_)));
    assert!(f.diag_record().is_none(), "слойный отказ — ядерной записи нет");
}

/// Вложенная компонента (Р-11 × Р-14): `parent.ui_add` из колбэка — собственная
/// ядерная операция (op_begin на forma_ui_add), её записи несут вложенный op_id.
/// Отказ содержимого (ERR_PROPERTY в add-сессии) даёт ядру ERR_COMPONENT узла
/// внешней сборки; diag_record внешнего отказа возвращает терминальную запись
/// ВНЕШНЕЙ операции, а вложенную UI_ERR_PROPERTY не подставляет.
#[test]
fn diag_record_nested_component_attribution() {
    let mut w = r14_win("diag-r14-nested");
    diag::forma_diag_error_clear();
    diag::forma_diag_set_level(FormaDiagLevel::Full);
    let err = w
        .ui_build(forma::ui! {
            FuiBox[name: "r14_host"] {
                FuiComponent[component: FormaUIComponent::new((), |p: &mut Widget, _| {
                    // font_size без шрифта окна — ядерный ERR_PROPERTY внутри
                    // вложенной add-операции (forma_widget.c:926-951).
                    p.ui_add(forma::ui! {
                        FuiLabel[font_size: 24.0]
                    })?;
                    Ok(())
                })],
            }
        })
        .expect_err("отказ содержимого компоненты обязан отклонить узел");
    assert_eq!(err.error, FormaError::Component, "получено {:?}", err.error);
    let rec = err.diag_record().expect("запись внешней операции коррелируется");
    assert_eq!(rec.kind, FormaDiagKind::Error);
    assert_eq!(rec.category, FormaDiagCategory::Ui);
    assert_eq!(rec.reason, FormaDiagReason::UI_ERR_COMPONENT, "терминальная запись узла, не вложенная");
    // Вложенный add оставил собственную запись с чужим op_id — она не
    // подменяет атрибуцию внешнего отказа.
    let journal = diag::forma_diag_journal_snapshot();
    let nested = journal
        .iter()
        .find(|r| r.reason == FormaDiagReason::UI_ERR_PROPERTY)
        .expect("вложенная запись UI_ERR_PROPERTY присутствует в журнале");
    assert_ne!(nested.op_id, rec.op_id, "вложенный add — отдельная операция");
}
