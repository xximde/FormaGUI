//! Sysinfo: версии, пути, open_url. Пути ядра живут в kernel-owned блоках,
//! освобождение — строго один forma_free внутри обёртки (sysinfo::FreeGuard).

use forma::FormaUserFolder;
use forma::sysinfo::{self, FormaVersion};
use forma::window::FormaWindowConfig;

#[test]
fn version_fields_match_string() {
    let v = sysinfo::forma_version();
    let s = sysinfo::forma_version_string();
    // forma_version_string — статическая строка ядра (не освобождать!).
    assert_eq!(s, format!("{}.{}.{}", v.major, v.minor, v.patch), "числа и строка согласованы");
    let parts: Vec<&str> = s.split('.').collect();
    assert_eq!(parts.len(), 3, "semver: {s}");
    assert_eq!(v.major, parts[0].parse().unwrap());
    assert_eq!(v.minor, parts[1].parse().unwrap());
    assert_eq!(v.patch, parts[2].parse().unwrap());
    assert!(v.packed() > 0, "версия осмысленная: {v}");
    assert_eq!(v, FormaVersion::from_packed(v.packed()), "pack/unpack идентичность");
}

#[test]
fn dirs_non_empty_and_paths_owned_round() {
    // Окно держим, чтобы runtime был активен для pref_dir.
    let _w = FormaWindowConfig { title: "sysinfo-dirs".into(), width: 320, height: 240, ..Default::default() }.create().expect("forma_window_create");
    let app = sysinfo::forma_app_dir().expect("forma_app_dir");
    assert!(!app.as_os_str().is_empty(), "app_dir непуст");
    let home = sysinfo::forma_user_dir(FormaUserFolder::Home).expect("forma_user_dir(HOME)");
    assert!(!home.as_os_str().is_empty(), "home непуст");

    let pref = sysinfo::forma_pref_dir("FormaLabs", "rust-sdk-proto").expect("forma_pref_dir");
    assert!(pref.to_string_lossy().contains("FormaLabs"), "pref содержит org: {}", pref.display());
    // Пути различаются по папке.
    assert_ne!(sysinfo::forma_user_dir(FormaUserFolder::Documents).unwrap(), sysinfo::forma_user_dir(FormaUserFolder::Videos).unwrap());

    // Стресс на путь освобождения kernel-owned pref_dir: утечка двойного free
    // здесь упала бы сразу (heap corruption).
    for i in 0..200 {
        let p = sysinfo::forma_pref_dir("FormaLabs", &format!("probe-{i}")).unwrap();
        assert!(!p.as_os_str().is_empty());
    }

    // Пустые/битые аргументы — None без обращения к ядру.
    assert!(sysinfo::forma_pref_dir("", "app").is_none());
    assert!(sysinfo::forma_pref_dir("org", "bad\0app").is_none());
}

#[test]
fn open_url_rejects_bad_input_without_launch() {
    // ВАЖНО: реальное открытие браузера НЕ тестируется (побочный эффект на
    // машину пользователя). Проверяем только фильтр обёртки.
    assert!(!sysinfo::forma_open_url(""));
    assert!(!sysinfo::forma_open_url("nul\0inside"));
}
