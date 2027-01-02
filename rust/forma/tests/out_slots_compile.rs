//! §7: compile-fail контур транзакционных out-слотов (Р-9). Публичная
//! поверхность не допускает: мутабельного обхода ячейки (`&cell` без `mut`,
//! E0596), посторонних типов ячеек (E0308) и фальсификации kernel-ячейки —
//! `Store::put` (единственный способ получить raw-указатель слота) —
//! `pub(crate)` (E0624). Прогон rustc на сниппетах с `--emit=metadata`:
//! DLL ядра не нужна, достаточно rlib-замыкания `forma` из
//! `target/release/deps`. Позитивный контроль обязателен: без него отказ
//! rustc по внешней причине делал бы негативные случаи ложно-зелёными.

use std::path::{Path, PathBuf};
use std::process::Command;

fn build_dir() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../target/release/build")
}

/// Все артефакты крейта из target/release/build/<crate>/<hash>/out
/// (workspace компилирует туда; корневые копии target/release непригодны:
/// forma-sys существует только как rmeta в build-каталоге).
fn build_artifacts(build: &Path, crate_: &str, prefix: &str, suffix: &str) -> Vec<PathBuf> {
    let mut found: Vec<(std::time::SystemTime, PathBuf)> = Vec::new();
    let Ok(hash_dirs) = std::fs::read_dir(build.join(crate_)) else { return Vec::new() };
    for hash_dir in hash_dirs.flatten() {
        let out = hash_dir.path().join("out");
        let Ok(files) = std::fs::read_dir(&out) else { continue };
        for f in files.flatten() {
            let name = f.file_name().to_string_lossy().into_owned();
            if !name.starts_with(prefix) || !name.ends_with(suffix) {
                continue;
            }
            if let Ok(m) = f.metadata().and_then(|m| m.modified()) {
                found.push((m, f.path()));
            }
        }
    }
    found.sort_by(|a, b| b.0.cmp(&a.0));
    found.into_iter().map(|(_, p)| p).collect()
}
fn rustc_compile(name: &str, snippet: &str) -> (bool, String) {
    let build = build_dir();
    let formas = build_artifacts(&build, "forma", "libforma-", ".rlib");
    let sys_dirs: Vec<PathBuf> = build_artifacts(&build, "forma-sys", "libforma_sys-", ".rmeta")
        .iter()
        .filter_map(|p| p.parent().map(|d| d.to_path_buf()))
        .collect();
    let macro_dirs: Vec<PathBuf> = build_artifacts(&build, "forma-macros", "forma_macros-", ".dll")
        .iter()
        .filter_map(|p| p.parent().map(|d| d.to_path_buf()))
        .collect();
    let forma = formas.first().expect("libforma-*.rlib: сначала cargo build -p forma --release").clone();
    assert!(
        !sys_dirs.is_empty() && !macro_dirs.is_empty(),
        "форма-sys/forma-macros не найдены: сначала cargo build -p forma --release"
    );
    let src = std::env::temp_dir().join(format!("forma_cf_{name}.rs"));
    let out = std::env::temp_dir().join(format!("forma_cf_{name}.rmeta"));
    let _ = std::fs::remove_file(&out);
    std::fs::write(&src, snippet).expect("сниппет записан");
    let mut cmd = Command::new("rustc");
    cmd.arg("--edition=2021")
        .arg("--crate-type=lib")
        .arg("--emit=metadata")
        .arg("-A")
        .arg("warnings")
        .arg("--extern")
        .arg(format!("forma={}", forma.display()))
        .arg("-o")
        .arg(&out)
        .arg(&src);
    // Все hash-каталоги разом: у rlib и rmeta свои хэши пары — у rustc
    // поиск по имени с хэшем найдёт совместимую сборку в любом из них.
    for d in sys_dirs.iter().chain(macro_dirs.iter()) {
        cmd.arg("-L").arg(format!("dependency={}", d.display()));
    }
    let status = cmd.output().expect("rustc доступен");
    let stderr = String::from_utf8_lossy(&status.stderr).into_owned();
    let _ = std::fs::remove_file(&src);
    (status.status.success(), stderr)
}

const POSITIVE: &str = r#"
use forma::prelude::*;
pub fn build() {
    let mut cell = None;
    let _ = Tree::new(FuiBox::new().out(&mut cell));
}
"#;

const CF_IMMUTABLE: &str = r#"
use forma::prelude::*;
pub fn build() {
    let cell = None;
    let r = &mut cell;
    let _ = Tree::new(FuiBox::new().out(r));
}
"#;

const CF_WRONG_TYPE: &str = r#"
use forma::prelude::*;
pub fn build() {
    let mut cell = 1i32;
    let _ = Tree::new(FuiBox::new().out(&mut cell));
}
"#;

const CF_PRIVATE_PUT: &str = r#"
use forma::Store;
pub fn forge() {
    let mut st = Store::default();
    st.put(1i32);
}
"#;

#[test]
fn positive_control_compiles() {
    let (ok, stderr) = rustc_compile("positive", POSITIVE);
    assert!(ok, "позитивный контроль обязан собираться:\n{stderr}");
}

#[test]
fn cf_immutable_out_cell_is_e0596() {
    let (ok, stderr) = rustc_compile("immutable", CF_IMMUTABLE);
    assert!(!ok, "не-mut ячейка обязана не собираться");
    assert!(stderr.contains("E0596"), "ожидался E0596:\n{stderr}");
}

#[test]
fn cf_wrong_cell_type_is_e0308() {
    let (ok, stderr) = rustc_compile("wrong_type", CF_WRONG_TYPE);
    assert!(!ok, "посторонний тип ячейки обязан не собираться");
    assert!(stderr.contains("E0308"), "ожидался E0308:\n{stderr}");
}

#[test]
fn cf_forged_kernel_cell_is_e0624() {
    let (ok, stderr) = rustc_compile("private_put", CF_PRIVATE_PUT);
    assert!(!ok, "фальсификация kernel-ячейки обязана не собираться");
    assert!(stderr.contains("put"), "stderr обязан называть `put`:\n{stderr}");
    assert!(
        stderr.contains("E0624") || stderr.contains("private"),
        "ожидался отказ видимости (E0624):\n{stderr}"
    );
}
