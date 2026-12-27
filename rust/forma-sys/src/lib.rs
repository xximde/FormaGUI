//! forma-sys — зеркало публичного C API FormaGUI.
//!
//! Содержит только ABI-представление: `#[repr(C)]` структуры, enum'ы, объявления
//! функций и числовые константы. Безопасных обёрток, кнопок, «удобных»
//! псевдонимов и сокращённых имён здесь нет и быть не должно: имена и раскладка
//! повторяют публичные C-заголовки один-к-одному.
//!
//! Файл `src/bindings.rs` генерируется `tools/sysgen.py` из заголовков этого
//! репозитория (`src/includes/forma`) и НЕ правится руками. Гейт соответствия
//! ABI — `tools/abi_probe.c` (сторона C) против `examples/abi_dump.rs` (сторона
//! Rust), сравнение `tools/abi_diff.py`; соответствие экспортной поверхности —
//! `tools/coverage.py` по `tests/exports/`.

#![allow(non_camel_case_types, non_upper_case_globals, non_snake_case, dead_code)]
#![allow(clippy::all)]

mod bindings;

pub use bindings::*;
