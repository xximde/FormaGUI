//! Линковка тестового контура SDK.
//!
//! Пиксельные проверки читают backbuffer через OpenGL, поэтому тестам нужна
//! библиотека GL. Production-код `forma` GL не вызывает и не линкует: аргументы
//! уходят только в тестовые бинарники (`cargo:rustc-link-arg-tests`), как в
//! `tests/CMakeLists.txt` ядра (opengl32 на Windows, GL на остальном).
//!
//! На Unix к тестам и примерам добавляется rpath каталога ядра, чтобы прогон не
//! требовал LD_LIBRARY_PATH (Windows rpath не имеет, там путь к DLL задаёт
//! запускающий).

use std::env;

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_DIR");
    let os = env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    // Тот же выбор, что у CMake FormaGUI: Windows — opengl32, остальное — GL (+libm).
    let arg = if os == "windows" {
        "-lopengl32"
    } else if os == "macos" {
        "-framework OpenGL"
    } else {
        "-lGL -lm"
    };
    println!("cargo:rustc-link-arg-tests={arg}");
    println!("cargo:rustc-link-arg-examples={arg}");

    if os != "windows" {
        if let Ok(dir) = env::var("FORMA_KERNEL_DIR") {
            let rpath = format!("-Wl,-rpath,{dir}");
            println!("cargo:rustc-link-arg-tests={rpath}");
            println!("cargo:rustc-link-arg-examples={rpath}");
        }
    }
}
