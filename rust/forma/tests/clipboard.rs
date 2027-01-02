//! Буфер обмена на живом ядре: текст/данные/MIME + доказательство однократного
//! освобождения payload публикации.
//!
//! Прогон однопоточный (`--test-threads=1`): буфер обмена — общесистемный
//! ресурс, порядок тестов важен; каждый тест держит своё окно (runtime
//! обязателен по forma_clipboard.h:15-16).

use forma::clipboard;
use forma::window::{FormaWindow, FormaWindowConfig};
use std::sync::atomic::{AtomicUsize, Ordering};

const MIME_A: &str = "application/x-forma-proto-a";
const MIME_B: &str = "application/x-forma-proto-b";
const MIME_SHUTDOWN: &str = "application/x-forma-proto-shutdown";

/// Вызовы provider-колбэка (сколько раз ядро тянуло данные).
static CALLS: AtomicUsize = AtomicUsize::new(0);
/// Исполнения cleanup — главный счётчик «освобождено ровно один раз».
static CLEANS: AtomicUsize = AtomicUsize::new(0);

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 320, height: 240, ..Default::default() }.create().expect("forma_window_create")
}

fn publish(mime: &'static str) -> clipboard::FormaClipboardPublication {
    let data: Vec<u8> = b"\x00\x01\x02 forma payload \xff\xfe".to_vec();
    clipboard::forma_clipboard_set_data(
        move |m| {
            CALLS.fetch_add(1, Ordering::Relaxed);
            (m == mime).then(|| data.clone())
        },
        || {
            CLEANS.fetch_add(1, Ordering::Relaxed);
        },
        &[mime],
    )
    .expect("forma_clipboard_set_data")
}

#[test]
fn text_roundtrip_has_text_before_after() {
    let _w = win("clip-text");
    // «До»: очищаем состояние (пустая строка = очистка текста по контракту).
    assert!(clipboard::forma_clipboard_set_text(""));
    assert!(!clipboard::forma_clipboard_has_text(), "после очистки текста быть не должно");
    let t = clipboard::forma_clipboard_get_text();
    assert!(matches!(t.as_deref(), Some("") | None), "пустой буфер: пустая строка или NULL, получено {t:?}");

    // «После»: непустой UTF-8 текст проходит круг и читается побайтово.
    assert!(clipboard::forma_clipboard_set_text("FormaGUI ✓ прото — клипборд"));
    assert!(clipboard::forma_clipboard_has_text());
    assert_eq!(clipboard::forma_clipboard_get_text().as_deref(), Some("FormaGUI ✓ прото — клипборд"));
}

#[test]
fn data_publish_roundtrip_mime_and_single_free() {
    let _w = win("clip-data");
    CLEANS.store(0, Ordering::Relaxed);
    CALLS.store(0, Ordering::Relaxed);

    let p = publish(MIME_A);

    assert!(clipboard::forma_clipboard_has_data(MIME_A), "тип обязан быть доступен");
    let mimes = clipboard::forma_clipboard_get_mime_types();
    assert!(mimes.iter().any(|m| m == MIME_A), "список MIME должен содержать {MIME_A}: {mimes:?}");

    let got = clipboard::forma_clipboard_get_data(MIME_A).expect("get_data");
    assert_eq!(got, b"\x00\x01\x02 forma payload \xff\xfe", "байты равны опубликованным");
    assert!(CALLS.load(Ordering::Relaxed) >= 1, "provider обязан вызываться лениво при запросе");

    // Отсутствие типа — None без паники.
    assert!(clipboard::forma_clipboard_get_data("application/x-forma-proto-missing").is_none());
    assert!(!clipboard::forma_clipboard_has_data("application/x-forma-proto-missing"));

    // Drop публикации = forma_clipboard_clear_data: cleanup ровно один раз.
    drop(p);
    assert_eq!(CLEANS.load(Ordering::Relaxed), 1, "cleanup обязан отработать ровно один раз");
    assert!(!clipboard::forma_clipboard_has_data(MIME_A), "после снятия публикация исчезает");
    assert!(clipboard::forma_clipboard_get_data(MIME_A).is_none());
    assert!(!clipboard::forma_clipboard_get_mime_types().iter().any(|m| m == MIME_A));
}

#[test]
fn explicit_clear_data_removes_publication_and_text() {
    let _w = win("clip-clear");
    CLEANS.store(0, Ordering::Relaxed);
    let p = publish(MIME_A);
    assert!(clipboard::forma_clipboard_clear_data(), "forma_clipboard_clear_data");
    assert_eq!(CLEANS.load(Ordering::Relaxed), 1, "cleanup на явном clear — ровно один раз");
    assert!(!clipboard::forma_clipboard_has_data(MIME_A));
    // Текст, записанный set_text, снимается той же операцией (forma_clipboard.h:71-73).
    assert!(clipboard::forma_clipboard_set_text("doomed"));
    assert!(clipboard::forma_clipboard_has_text());
    assert!(clipboard::forma_clipboard_clear_data());
    assert!(!clipboard::forma_clipboard_has_text(), "clear_data снимает и текст");
    drop(p); // уже снят ядром повторно — double-free/panic недопустимы
    assert_eq!(CLEANS.load(Ordering::Relaxed), 1, "второго cleanup быть не может");
}

#[test]
fn replacement_cleans_previous_publication_exactly_once() {
    let _w = win("clip-replace");
    CLEANS.store(0, Ordering::Relaxed);
    let a = publish(MIME_A);
    let b = publish(MIME_B);
    // Контракт: повторный set_data вызывает cleanup предыдущего
    // (forma_clipboard.h:57-60). Момент на Windows может быть отложен —
    // даём кадры, как реальный pump.
    let mut frames = 0;
    while CLEANS.load(Ordering::Relaxed) < 1 && frames < 16 {
        // окно в этом тесте не mut; очистка идёт через сам pump SDL —
        // подёргаем get_mime_types (он вызывает платформенный опрос).
        let _ = clipboard::forma_clipboard_get_mime_types();
        frames += 1;
    }
    assert!(clipboard::forma_clipboard_has_data(MIME_B), "активна последняя публикация");
    drop(b);
    // Обе публикации освобождены: и вытесненная A, и снятая B.
    assert_eq!(CLEANS.load(Ordering::Relaxed), 2, "обе публикации освобождены ровно по разу");
    drop(a); // A уже снята ядром — Drop не должен трогать ничего
    assert_eq!(CLEANS.load(Ordering::Relaxed), 2, "double-free исключения: счётчик не вырос");
}

#[test]
fn publication_cleaned_on_runtime_shutdown() {
    CLEANS.store(0, Ordering::Relaxed);
    let w = win("clip-shutdown");
    let p = publish(MIME_SHUTDOWN);
    drop(w); // shutdown runtime: cleanup вызывается ядром (forma_clipboard.h:54-55)
    assert_eq!(CLEANS.load(Ordering::Relaxed), 1, "cleanup при завершении runtime");
    drop(p); // публикация мертва — Drop не зовёт clear_data и не освобождает вторично
    assert_eq!(CLEANS.load(Ordering::Relaxed), 1, "нет двойного освобождения после shutdown");
}

#[test]
fn set_data_rejects_empty_mime_list_without_touching_kernel() {
    let _w = win("clip-reject");
    CLEANS.store(0, Ordering::Relaxed);
    let r = clipboard::forma_clipboard_set_data(|_| None, || { CLEANS.fetch_add(1, Ordering::Relaxed); }, &[]);
    assert!(r.is_none(), "пустой список MIME отклоняется (как и ядром)");
    assert_eq!(CLEANS.load(Ordering::Relaxed), 0, "отклонённый слой-вызов ничего не освобождает");
    // Ядро тоже должно отвергнуть прямой вызов с count=0 (форма — без утечек).
    assert!(!clipboard::forma_clipboard_has_data(""));
}
