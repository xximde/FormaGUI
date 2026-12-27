//! Линковка тестового контура SDK.
//!
//! Библиотеку OpenGL выбирают атрибуты `#[cfg_attr(..., link(name = ...))]`
//! в `tests/common/mod.rs` — единственном месте, где GL-символы объявлены.
//! Сырые `-l...` отсюда убраны (CI 27.12, run 140938690917): каждое значение
//! `rustc-link-arg*` передаётся линкеру ОДНИМ элементом argv, поэтому
//! `-lGL -lm` читалось как имя библиотеки `GL -lm` и линковка падала на
//! Linux, а `-lopengl32` на msvc-хосте превращалось в `/lopengl32` и
//! игнорировалось (`LNK4044`). `link(name = ...)` rustc разворачивает с учётом
//! тулчейна, так что один и тот же список работает и для `link.exe`, и для
//! gcc/lld; production-код `forma` GL не вызывает и не линкует — атрибуты
//! действуют только на тесты, читающие backbuffer.
//!
//! На Unix к тестам и примерам добавляется rpath каталога ядра, чтобы прогон не
//! требовал LD_LIBRARY_PATH (Windows rpath не имеет, там путь к DLL задаёт
//! запускающий).

use std::env;

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_DIR");
    if env::var("CARGO_CFG_TARGET_OS").unwrap_or_default() != "windows" {
        if let Ok(dir) = env::var("FORMA_KERNEL_DIR") {
            let rpath = format!("-Wl,-rpath,{dir}");
            println!("cargo:rustc-link-arg-tests={rpath}");
            println!("cargo:rustc-link-arg-examples={rpath}");
        }
    }
}
