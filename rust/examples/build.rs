//! Запуск примеров против собранного ядра: на Unix примеры находят библиотеку
//! через rpath каталога `FORMA_KERNEL_DIR`, чтобы прогон не требовал
//! LD_LIBRARY_PATH. На Windows rpath нет — DLL ищется по PATH, его задаёт
//! запускающий только для своего процесса.

use std::env;

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=FORMA_KERNEL_DIR");
    if env::consts::OS == "windows" {
        return;
    }
    if let Ok(dir) = env::var("FORMA_KERNEL_DIR") {
        println!("cargo:rustc-link-arg-examples=-Wl,-rpath,{dir}");
    }
}
