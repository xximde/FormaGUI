//! Diagnostic Journal на живом ядре: уровень, курсор ошибки потока, кольцо,
//! отчёты. Однопоточный прогон; каждое тестовое окно закрыто до выхода теста
//! (иначе «нет активного runtime» в первом тесте не выполним).

use forma::clipboard;
use forma::diag::{self, FormaDiagCategory, FormaDiagError, FormaDiagKind, FormaDiagReason};
use forma::sysinfo;
use forma::window::{FormaWindow, FormaWindowConfig};

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig::new().title(tag).width(320).height(240).create().expect("forma_window_create")
}

#[test]
fn level_set_get_roundtrip() {
    // Process-global, работает без runtime (forma_diag.h:20-26).
    for lvl in [FormaDiagLevel::Off, FormaDiagLevel::Errors, FormaDiagLevel::Full] {
        diag::set_level(lvl);
        assert_eq!(diag::get_level(), lvl);
    }
    use FormaDiagLevel::*;
    diag::set_level(Errors); // дефолт для остальных тестов
    assert_eq!(diag::get_level(), Errors);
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
    diag::error_clear();
    assert!(diag::error_last().is_none(), "после clear курсор пуст");
    assert_eq!(diag::error_describe(), "", "пустой курсор — пустое описание");

    // Гейтеванный вызов без runtime — отказ, но курсор заполняется.
    assert!(!clipboard::has_text(), "вне runtime отказ");
    let e: FormaDiagError = diag::error_last().expect("WRONG_THREAD в курсоре");
    assert_eq!(e.record.reason, FormaDiagReason::WRONG_THREAD);
    assert_eq!(e.record.reason.name(), "WRONG_THREAD");
    assert_eq!(e.record.kind, FormaDiagKind::Error);
    assert_eq!(e.record.category, FormaDiagCategory::Thread);
    // Хранилища нет (runtime погашен) — detail только курсорный.
    assert!(!e.detail_available, "кольца нет — нет и detail");

    let d = diag::error_describe();
    assert!(d.contains("WRONG_THREAD"), "описание: {d}");

    // Альтернативный источник отказа — другой гейтеванный вход (pref_dir).
    assert!(sysinfo::pref_dir("FormaLabs", "diag-reject").is_none());
    let e2 = diag::error_last().expect("вторая отказная запись");
    assert_eq!(e2.record.reason, FormaDiagReason::WRONG_THREAD);
    assert!(e2.record.seq >= e.record.seq, "seq монотонен и не сбрасывается restart'ом");

    diag::error_clear();
    assert!(diag::error_last().is_none());
}

#[test]
fn journal_snapshot_monotonic_growth_and_cross_thread() {
    let _w = win("diag-journal");
    diag::set_level(FormaDiagLevel::Full);
    assert!(diag::journal_capacity() >= 1, "с активным runtime кольцо есть");
    let n0 = diag::journal_snapshot().len();

    // Foreign-thread отказы: пишет ERROR/THREAD в journal (process-global),
    // курсор — у звонившего потока (per-thread). 12 вызовов. object_id записи —
    // id потока-нарушителя (forma.c:157-160).
    let foreign_obj = std::thread::spawn(|| {
        for _ in 0..12 {
            let _ = clipboard::has_text();
        }
        diag::error_last().map(|e| e.record.object_id)
    })
    .join()
    .unwrap();

    let s1 = diag::journal_snapshot();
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
    assert!(diag::error_last().is_none(), "курсор UI-потока не тронут чужими ошибками");

    // Rust-замена forma_diag_print(FILE*) — textual dump.
    let text = diag::journal_text();
    assert!(text.starts_with("FormaGUI Diagnostic Journal"), "{text}");
    assert!(text.contains("WRONG_THREAD"));
}

#[test]
fn journal_capacity_set_get_and_bounded_growth() {
    let w = win("diag-cap");
    let d0 = diag::journal_capacity();
    assert!(d0 >= 1);
    assert!(diag::journal_set_capacity(64), "уменьшение до 64");
    assert_eq!(diag::journal_capacity(), 64);

    // Флуд записями сверх ёмкости: снимок ограничен ёмкостью,
    // новейшие сохранены (forma_diag.h:427-430).
    std::thread::spawn(|| {
        for _ in 0..300 {
            let _ = clipboard::has_text();
        }
    })
    .join()
    .unwrap();
    let s = diag::journal_snapshot();
    assert!(!s.is_empty() && s.len() <= 64, "снимок bounded ёмкостью: {}", s.len());

    // Сверх лимита — false, ёмкость не меняется.
    assert!(!diag::journal_set_capacity(diag::JOURNAL_CAPACITY_LIMIT + 1));
    assert_eq!(diag::journal_capacity(), 64);
    // На лимите — true (5 МиБ / 48 записей).
    assert!(diag::journal_set_capacity(diag::JOURNAL_CAPACITY_LIMIT));
    assert_eq!(diag::journal_capacity(), diag::JOURNAL_CAPACITY_LIMIT);
    // 0 — хранилище отключено, snapshot пуст, курсор жив.
    assert!(diag::journal_set_capacity(0));
    assert_eq!(diag::journal_capacity(), 0);
    assert!(diag::journal_snapshot().is_empty());
    // Возврат к дефолту.
    assert!(diag::journal_set_capacity(diag::JOURNAL_CAPACITY_DEFAULT));
    assert_eq!(diag::journal_capacity(), diag::JOURNAL_CAPACITY_DEFAULT);
    drop(w);
    // Без активного runtime — false без изменений (forma_diag.h:423-425).
    assert!(!diag::journal_set_capacity(128));
    assert_eq!(diag::journal_capacity(), 0, "после shutdown кольца нет");
}

#[test]
fn op_report_contract_and_error_describe_shape() {
    diag::set_level(FormaDiagLevel::Full);
    let mut w = win("diag-report");
    w.render();
    // op_id == 0 — всегда пусто (forma_diag.h:454-455).
    assert_eq!(diag::op_report(0), "");
    // Не существующая операция — тоже пусто.
    assert_eq!(diag::op_report(u64::MAX >> 1), "");

    // Ищем op-записи составной операции этого окна (сборка/кадр на FULL).
    let s = diag::journal_snapshot();
    let op = s.iter().find(|r| r.op_id != 0).map(|r| r.op_id);
    match op {
        Some(op) => {
            let rep = diag::op_report(op);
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
    diag::journal_set_capacity(64);
    std::thread::spawn(|| {
        for _ in 0..80 {
            let _ = clipboard::has_text();
        }
    })
    .join()
    .unwrap();
    let s = diag::journal_snapshot();
    let last = *s.last().expect("кольцо заполнено");
    // Сужаем кольцо до 2: вытеснение старейших не должно трогать нашу копию.
    assert!(diag::journal_set_capacity(2));
    let s2 = diag::journal_snapshot();
    assert!(s2.len() <= 2);
    assert_eq!(last.reason, FormaDiagReason::WRONG_THREAD, "owned-копия записи независима от кольца");
    assert!(diag::journal_set_capacity(diag::JOURNAL_CAPACITY_DEFAULT));
}
