//! Как SDK находит ядро FormaGUI.
//!
//! Единственный вход — переменная окружения `FORMA_KERNEL_DIR`: каталог сборки
//! ядра, где лежат `FormaGUI.dll`/`libFormaGUI.so` и (для MinGW)
//! `libFormaGUI.dll.a`. Абсолютных путей в исходниках нет, поэтому один и тот же
//! манифест собирается на Windows и Linux: достаточно указать свой каталог.
//!
//! `FORMA_KERNEL_INC` (опционально) — каталог публичных заголовков; по умолчанию
//! ближайший предок каталога ядра со схемой репозитория
//! (`…/src/includes/forma`). Заголовки — источник истины ABI;
//! расхождение ловится гейтами `tools/abi_diff.py` и `tools/coverage.py`, а не
//! молча.
//!
//! Переменная обязана быть задана и указывать на каталог с образом. Раньше
//! отсутствующий `FORMA_KERNEL_DIR` печатал warning и молча пропускал линковку:
//! сборка оставалась зелёной, а тесты падали позже — на загрузчике DLL
//! (0xC0000135) или не падали вовсе там, где линковка не нужна. Для сборки без
//! линковки (`cargo check`, `cargo doc`) предусмотрен явный отказ
//! `FORMA_SYS_NO_KERNEL=1`.

use std::env;
use std::path::{Path, PathBuf};

/// Имя библиотеки ядра без префиксов/расширений: `FormaGUI` по умолчанию.
/// `FORMA_KERNEL_LIB` переключает сборку — тот же механизм, что у C-тестов
/// репозитория, где чёрно-ящичные тесты линкуют `forma_test_shared`
/// (инструментированная копия тех же источников с
/// `FORMA_TEST_WINDOWS_HIDDEN`, tests/CMakeLists.txt), а релизный потребитель
/// линкует `FormaGUI`. Имя — параметр линковки, а не ветка cfg: на Windows это
/// `<name>.dll` + `lib<name>.dll.a`, на Unix — `lib<name>.so`.
fn kernel_lib() -> String {
    env::var("FORMA_KERNEL_LIB").unwrap_or_else(|_| "FormaGUI".to_string())
}

/// Каталог публичных заголовков: явный `FORMA_KERNEL_INC`, иначе раскладка
/// поставки `<kernel>/include/forma`, иначе ближайший предок каталога ядра со
/// схемой репозитория (`…/src/includes/forma`). Поиск по предкам нужен потому,
/// что ядро лежит не в корне сборки: `build/<preset>` для релизного образа и
/// `build/<preset>/tests` для инструментированного.
fn include_dir(dir: &Path) -> Option<PathBuf> {
    if let Some(inc) = env::var_os("FORMA_KERNEL_INC") {
        let p = PathBuf::from(inc);
        if p.is_dir() {
            return Some(p);
        }
    }
    let staged = dir.join("include").join("forma");
    if staged.join("forma_version.h").is_file() {
        return Some(staged);
    }
    dir.ancestors()
        .map(|anc| anc.join("src").join("includes").join("forma"))
        .find(|cand| cand.join("forma_version.h").is_file())
}

/// Версия ядра из `forma_version.h` — сообщается сборке, чтобы лог прогона был
/// самодокументируемым. Соответствие поверхности обеспечивает не номер: absence
/// любого зеркалируемого экспорта ловится линковкой `forma-sys`.
fn header_version(inc: &Path) -> Option<String> {
    let text = std::fs::read_to_string(inc.join("forma_version.h")).ok()?;
    let mut parts = Vec::new();
    for line in text.lines() {
        let line = line.trim();
        for key in ["FORMA_VERSION_MAJOR", "FORMA_VERSION_MINOR", "FORMA_VERSION_PATCH"] {
            if let Some(rest) = line.strip_prefix(&format!("#define {key}")) {
                parts.push(rest.trim().to_string());
            }
        }
    }
    if parts.len() == 3 {
        Some(parts.join("."))
    } else {
        None
    }
}

/// Образ ядра обязан лежать в указанном каталоге: проверка по именам артефактов
/// CMake (`CMakeLists.txt:553-557` снимает `lib`-префикс только на Windows), а
/// не по угаданной раскладке. Импортная библиотека MinGW (`lib<name>.dll.a`) и
/// MSVC (`<name>.lib`) добавлены, потому что без них линковка слепая: каталог
/// есть, образа в нём нет.
fn image_present(dir: &Path, lib: &str) -> bool {
    let stem = if lib.starts_with("lib") {
        lib.to_string()
    } else {
        format!("lib{lib}")
    };
    let mut cands: Vec<String> = if env::consts::OS == "windows" {
        vec![
            format!("{lib}.dll"),
            format!("lib{lib}.dll.a"),
            format!("{lib}.lib"),
        ]
    } else if env::consts::OS == "macos" {
        vec![format!("{stem}.dylib")]
    } else {
        vec![format!("{stem}.so")]
    };
    cands.retain(|c| dir.join(c).is_file());
    !cands.is_empty()
}

fn main() {
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_DIR");
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_LIB");
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_INC");
    println!("cargo:rerun-if-env-changed=FORMA_SYS_NO_KERNEL");
    println!("cargo:rerun-if-changed=build.rs");

    let lib = kernel_lib();
    let dir = match env::var_os("FORMA_KERNEL_DIR") {
        None => {
            // Объявления `forma-sys` самодостаточны, и `cargo check`/`cargo doc`
            // не линкуют: для них предусмотрен явный отказ. Молча пропускать
            // линковку больше нельзя — сборка «зелёная без ядра» маскирует и
            // опечатку в пути, и незакоммиченный образ (прогоны падали позже на
            // загрузчике DLL, 0xC0000135, а не на шаге сборки).
            if env::var_os("FORMA_SYS_NO_KERNEL").is_some() {
                println!("cargo:warning=FORMA_SYS_NO_KERNEL задан — линковка с {lib} пропущена намеренно");
                return;
            }
            panic!(
                "FORMA_KERNEL_DIR не задан: укажите каталог сборки ядра \
                 (build/<preset> или build/<preset>/tests) либо соберите ядро; \
                 для сборки без линковки (cargo check, cargo doc) задайте \
                 FORMA_SYS_NO_KERNEL=1"
            );
        }
        Some(v) => {
            let p = PathBuf::from(v);
            if !p.is_dir() {
                panic!("FORMA_KERNEL_DIR={} — каталог не найден", p.display());
            }
            p
        }
    };
    if !image_present(&dir, &lib) {
        panic!(
            "FORMA_KERNEL_DIR={} не содержит образ {lib} (.dll/.so/.dylib или \
             импортной библиотеки) — пересоберите ядро или поправьте \
             FORMA_KERNEL_DIR/FORMA_KERNEL_LIB",
            dir.display()
        );
    }
    println!("cargo:rustc-link-search=native={}", dir.display());

    if let Some(inc) = include_dir(&dir) {
        match header_version(&inc) {
            Some(v) => println!("cargo:warning=forma-sys: заголовки ядра версии {v}"),
            None => println!("cargo:warning=forma-sys: forma_version.h не разобран"),
        }
    } else {
        println!("cargo:warning=forma-sys: каталог заголовков не найден");
    }

    // Имя библиотеки задаётся параметром линковки, а не веткой cfg: на Windows
    // это `<lib>.dll` (+ `lib<lib>.dll.a` для MinGW из link-search), на Unix —
    // `lib<lib>.so` / `lib<lib>.dylib` с soname сборки CMake.
    println!("cargo:rustc-link-lib=dylib={lib}");
    if env::consts::OS != "windows" {
        // RPATH вместо PATH/LD_LIBRARY_PATH: тесты и примеры запускаются без
        // настройки окружения на любой Unix-платформе (минимум вторжения).
        println!("cargo:rustc-link-arg=-Wl,-rpath,{}", dir.display());
    }
}
