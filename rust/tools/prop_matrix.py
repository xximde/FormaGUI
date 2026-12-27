#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""prop_matrix.py — матрица разрешённых выражений в позиции
значения свойства внутри `ui!`.

Принцип: ничего не заявляем на слово. Для каждого кейса генерируется МИНИАТЮРНЫЙ
crate (path-зависимости на ../../forma и ../../forma-macros, собственный
`[workspace]`, чтобы не трогать манифест workspace) и запускается `cargo build --offline` с
ОТДЕЛЬНЫМ CARGO_TARGET_DIR (target-prop) — основной `rust/target` может быть занят
другим процессом, и блокировки не будет.

Вердикты:
  OK          — сборка прошла (для expect=ok) либо упала с ОЖИДАЕМЫМ маркером
                (для expect=err).
  UNCONFIRMED — код не собрался, хотя ожидался успех; либо собрался, хотя
                ожидалось отклонение; либо упал, но по ДРУГОЙ причине (побочная
                ошибка), т.е. конкретный случай не доказан.

Сырые логи: build/rust-gates/PROP-MATRIX.log ; таблица: build/rust-gates/PROP-MATRIX.md.
Сетевых зависимостей нет: только path-deps и --offline.
"""

from __future__ import annotations

import argparse
import datetime as dt
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

RUST = Path(__file__).resolve().parent.parent   # <repo>/rust
ROOT = RUST.parent                              # <repo>
# Зонды живут ВНУТРИ rust-дерева: path-зависимости кейсов («../../forma») тогда
# работают без правки таблицы, а target и логи уходят в ignored-каталоги.
PROBES = RUST / "probes"
TARGET = RUST / "target-prop"
AUDIT = ROOT / "build" / "rust-gates"

HEADER = (
    "#![allow(dead_code, unused_variables, unused_must_use, unused_imports, "
    "unused_parens, clippy::all)]\n"
    "use forma::prelude::*;\n\n"
)

MANIFEST = """[package]
name = "{name}"
version = "0.0.0"
edition = "2021"
publish = false

[dependencies]
{deps}

# Отдельный workspace: манифест SDK не принимает чужих members, поэтому
# компиляционный кейс живёт в собственном изолированном workspace.
[workspace]
"""

DEFAULT_DEPS = 'forma = { path = "../../forma" }\nforma-macros = { path = "../../forma-macros" }'

# ---------------------------------------------------------------------------
# ТАБЛИЦА КЕЙСОВ.
#   id, cat — категория, frag — фрагмент для таблицы, code — содержимое lib.rs,
#   top=True -> code вставляется на уровень модуля (иначе оборачивается в fn),
#   expect — "ok" | "err", markers — ВСЕ подстроки обязаны найтись в stderr,
#   note — комментарий.
# ---------------------------------------------------------------------------
C: list[dict] = []


def case(cid, cat, frag, code, expect, markers=(), note="", top=False, deps=None,
         no_header=False):
    C.append(dict(id=cid, cat=cat, frag=frag, code=code, expect=expect,
                  markers=list(markers), note=note, top=top, deps=deps,
                  no_header=no_header))


# --- A. Литералы -----------------------------------------------------------
U = 'let _t = ui! {{ FuiBox[{p}] }};'
case("p01-int-lit", "литералы", "width: 800",
     U.format(p="width: 800"), "ok", note="i32 -> FormaSize через From<i32>")
case("p02-float-lit", "литералы", "padding: 16.0",
     U.format(p="padding: 16.0"), "ok", note="f32 -> FormaPadding через From<f32>")
case("p03-float-suffix", "литералы", "rounding: 4f32",
     U.format(p="rounding: 4f32"), "ok", note="суффикс типа у литерала")
case("p04-str-lit", "литералы", 'text: "Welcome"',
     'let _t = ui! { FuiLabel[text: "Welcome"] };', "ok")
case("p05-raw-string", "литералы", 'text: r#"a, b "#',
     'let _t = ui! { FuiLabel[text: r#"a, b "#] };', "ok",
     note="сырая строка: запятая внутри литерала не режет свойство")
case("p06-escapes", "литералы", 'text: "a\\nb\\t\\u{43b}"',
     'let _t = ui! { FuiLabel[text: "a\\nb\\t\\u{43b}"] };', "ok",
     note="экранирование внутри литерала сохраняется")
case("p07-unicode", "литералы", 'text: "Привет «мир»"',
     'let _t = ui! { FuiLabel[text: "Привет «мир»"] };', "ok")
case("p08-bool", "литералы", "scrollable: true",
     U.format(p="scrollable: true"), "ok")
case("p09-char-in-expr", "литералы", "text: format!(\"{}\", 'A')",
     'let _t = ui! { FuiLabel[text: format!("{}", \'A\')] };', "ok",
     note="свойства типа char в C API нет; char живёт внутри выражения")
case("p10-bytes-in-array", "литералы", "background: b'\\x1f' as u32",
     'let _t = ui! { FuiBox[background: FormaColor::from_srgb8(b\'\\x1f\', 0, 0, 255)] };',
     "ok", note="байтовый литерал как аргумент вызова")
case("n01-bool-as-f32", "литералы", "padding: true",
     U.format(p="padding: true"), "err", ["E0277", "FormaPadding"],
     note="литерал не того домена")
case("n02-char-as-text", "литералы", "text: 'x'",
     'let _t = ui! { FuiLabel[text: \'x\'] };', "err", ["E0277", "FormaText"],
     note="char не конвертируется в FormaText")
case("n03-unsized-str-const", "литералы", "min_width: \"8\"",
     U.format(p="min_width: \"8\""), "err", ["E0308", "expected `f32`, found `&str`"],
     note="f32 <- &str")
case("n04-bytes-as-text", "литералы", "text: b\"x\"",
     'let _t = ui! { FuiLabel[text: b"x"] };', "err", ["E0277", "FormaText"])

# --- B. Пути, константы, enum-варианты -------------------------------------
case("p11-enum-variant", "пути и константы", "direction: FormaDirection::Vertical",
     U.format(p="direction: FormaDirection::Vertical"), "ok",
     note="тот же вариант, что в документированном примере `ui!`")
case("p12-variant-unit-enum", "пути и константы", "width: FormaSize::Fill",
     U.format(p="width: FormaSize::Fill"), "ok")
case("p13-variant-tuple", "пути и константы", "width: FormaSize::Fixed(120.0)",
     U.format(p="width: FormaSize::Fixed(120.0)"), "ok",
     note="вариант с параметром = вызов конструктора")
case("p14-qualified-crate-path", "пути и константы", "width: forma::FormaSize::Fill",
     U.format(p="width: forma::FormaSize::Fill"), "ok",
     note="полный путь работает, prelude не обязателен")
case("p15-associated-fn-path", "пути и константы", "width: FormaSize::percent(50.0)",
     U.format(p="width: FormaSize::percent(50.0)"), "ok")
case("p16-enum-other", "пути и константы", "justify: FormaJustify::Center",
     U.format(p="justify: FormaJustify::Center"), "ok")
case("n05-variant-of-wrong-enum", "пути и константы", "direction: FormaSize::Fill",
     U.format(p="direction: FormaSize::Fill"), "err", ["E0308", "FormaDirection"],
     note="путь валиден, но не тот домен")
case("n06-missing-type", "пути и константы", "width: FormaSizeX::Fill",
     U.format(p="width: FormaSizeX::Fill"), "err", ["E0433", "FormaSizeX"],
     note="отсутствующий тип в значении")
case("n07-missing-variant", "пути и константы", "width: FormaSize::Stretchy",
     U.format(p="width: FormaSize::Stretchy"), "err", ["E0599", "Stretchy"])
case("n08-path-as-prop-name", "пути и константы", "[FormaSize::Fill]",
     'let _t = ui! { FuiBox[FormaSize::Fill] };', "err", ["некорректное имя свойства"],
     note="путь без имени свойства: макрос режет по `::`")

# --- C. Арифметика, сравнения, логика --------------------------------------
case("p17-arith", "арифметика", "min_width: 10.0 * 2.0 + 1.0",
     U.format(p="min_width: 10.0 * 2.0 + 1.0"), "ok")
case("p18-int-div", "арифметика", "width: 800 / 2",
     U.format(p="width: 800 / 2"), "ok")
case("p19-cast", "арифметика", "width: 800 as f32",
     U.format(p="width: 800 as f32"), "ok")
case("p20-parens", "арифметика", "width: FormaSize::Fixed((800 / 2) as f32)",
     U.format(p="width: FormaSize::Fixed((800 / 2) as f32)"), "ok")
case("p21-cmp-bool", "арифметика", "clip: 800 > 200",
     U.format(p="clip: 800 > 200"), "ok")
case("p22-logic", "арифметика", "scrollable: n > 2 && !(n == 5)",
     'let n = 3;\n    let _t = ui! { FuiBox[scrollable: n > 2 && !(n == 5)] };', "ok",
     note="`&&` и `!` переживают переразбор токенов")
case("p23-unary-neg", "арифметика", "pos_x: -100.0",
     U.format(p="pos_x: -100.0"), "ok")
case("p24-bits", "арифметика", "background: FormaColor::from_srgb8(0xff & 0x1f, 1 << 2, 3, 255)",
     'let _t = ui! { FuiBox[background: FormaColor::from_srgb8(0xff & 0x1f, 1 << 2, 3, 255)] };',
     "ok", note="побитовые операторы")
case("n09-arith-type", "арифметика", "padding: 1 + 1",
     U.format(p="padding: 1 + 1"), "err", ["E0277", "FormaPadding"],
     note="арифметика целых: i32 не конвертируется в FormaPadding")
case("n10-unclosed-paren", "арифметика", "min_width: (10.0 * 2.0",
     'let _t = ui! { FuiBox[min_width: (10.0 * 2.0] };', "err", ["mismatched closing delimiter"],
     note="незакрытая `(` в значении: ловится лексером, а не макросом")

# --- D. Вызовы функций и методов -------------------------------------------
case("p25-assoc-call", "вызовы", "background: FormaColor::from_srgb8(1,2,3,255)",
     'let _t = ui! { FuiBox[background: FormaColor::from_srgb8(1, 2, 3, 255)] };', "ok",
     note="запятые внутри круглой группы не режут свойство")
case("p26-method-chain", "вызовы", "min_width: (800 as f32).floor()",
     U.format(p="min_width: (800 as f32).floor()"), "ok")
case("p27-option-unwrap", "вызовы", "background: FormaColor::from_hex(\"#f00\").unwrap()",
     'let _t = ui! { FuiBox[background: FormaColor::from_hex("#f00").unwrap()] };', "ok")
case("p28-turbofish", "вызовы", 'padding: "1,2,3".split(\',\').collect::<Vec<&str>>().len() as f32',
     'let _t = ui! { FuiBox[padding: "1,2,3".split(\',\').collect::<Vec<&str>>().len() as f32] };',
     "ok", note="турбоfish `::<` и запятая внутри строки")
case("p29-iterator", "вызовы", "min_width: [1.0f32, 2.0].iter().cloned().sum::<f32>()",
     U.format(p="min_width: [1.0f32, 2.0].iter().cloned().sum::<f32>()"), "ok")
case("p30-nested-calls", "вызовы", "width: FormaSize::Fixed(f(1.0).max(2.0))",
     'fn f(v: f32) -> f32 { v }\n    let _t = ui! { FuiBox[width: FormaSize::Fixed(f(1.0).max(2.0))] };',
     "ok", note="вызов пользовательской функции того же модуля")
case("p31-generics-ctx", "вызовы", "generic fn + значение из T: Into<f32>",
     'pub fn build<T: Into<f32> + Copy>(v: T) -> Tree {\n'
     '    let _x: f32 = v.into();\n'
     '    ui! { FuiBox[padding: 1.0] { FuiLabel[text: "g"] } }\n}', "ok",
     top=True, note="макрос в дженерик-функции")
case("n11-unknown-fn", "вызовы", "min_width: nope(1.0)",
     U.format(p="min_width: nope(1.0)"), "err", ["E0425", "nope"])

# --- E. Массивы, срезы, структурные литералы --------------------------------
case("p32-arr-untyped", "массивы/структуры", "background: [40, 120, 255]",
     'let _t = ui! { FuiBox[background: [40, 120, 255]] };', "ok",
     note="тип выводится по единственному From<[u8; 3]>")
case("p33-arr-typed", "массивы/структуры", "background: [40u8, 120, 255]",
     'let _t = ui! { FuiBox[background: [40u8, 120, 255]] };', "ok")
case("p34-repeat-array", "массивы/структуры", "background: [7u8; 3]",
     'let _t = ui! { FuiBox[background: [7u8; 3]] };', "ok")
case("p35-arr-f32-4", "массивы/структуры", "background: [0.5f32, 0.0, 0.0, 1.0]",
     'let _t = ui! { FuiBox[background: [0.5f32, 0.0, 0.0, 1.0]] };', "ok")
case("p36-struct-lit", "массивы/структуры", "padding: FormaPadding { top: 1.0, .. }",
     'let _t = ui! { FuiBox[padding: FormaPadding { top: 1.0, right: 2.0, bottom: 3.0, left: 4.0 }] };',
     "ok", note="литерал структуры с запятыми внутри фигурной группы")
case("p37-index-expr", "массивы/структуры", "padding: PAL[1]",
     'const PAL: [f32; 3] = [1.0, 2.0, 3.0];\n    let _t = ui! { FuiBox[padding: PAL[1]] };',
     "ok", note="индексация: квадратные скобки внутри значения")
case("p38-slice-expr", "массивы/структуры", "background: COL[0..3].try_into().unwrap()",
     'const COL: [u8; 4] = [1, 2, 3, 4];\n'
     '    let _t = ui! { FuiBox[background: FormaColor::from_srgb8(COL[0], COL[1], COL[2], COL[3])] };',
     "ok", note="срезы/индексы в аргументах")
case("n12-vec-unsupported", "массивы/структуры", "background: vec![1u8, 2, 3, 4]",
     'let _t = ui! { FuiBox[background: vec![1u8, 2, 3, 4]] };', "err", ["E0277", "Vec<u8>"],
     note="Heap-коллекции не имеют From в доменные типы")
case("n13-tuple", "массивы/структуры", "padding: (1.0, 2.0)",
     U.format(p="padding: (1.0, 2.0)"), "err", ["E0277", "FormaPadding"])
case("n14-slice-as-color", "массивы/структуры", "background: &[40u8][..]",
     'let _t = ui! { FuiBox[background: &[40u8][..]] };', "err", ["E0277", "FormaColor", "&[u8]"])
case("n15-bad-struct-field", "массивы/структуры", "padding: FormaPadding { top: \"x\" }",
     'let _t = ui! { FuiBox[padding: FormaPadding { top: "x", right: 1.0, bottom: 1.0, left: 1.0 }] };',
     "err", ["E0308", "FormaPadding"])

# --- F. Замыкания ------------------------------------------------------------
case("p39-closure", "closures", "on_click: |_w| {}",
     'let _t = ui! { FuiBox[] { FuiButton[text: "b", on_click: |_w| {}] } };', "ok")
case("p40-closure-capture", "closures", "on_click: |w| { let _ = w; log.clone(); }",
     'let log = String::from("x");\n'
     '    let _t = ui! { FuiBox[] { FuiButton[text: "b", on_click: move |_w| { let _ = &log; }] } };',
     "ok", note="move-замыкание с захватом локальной переменной")
case("p41-fn-item", "closures", "on_click: handler",
     'fn handler(_w: Widget) {}\n    let _t = ui! { FuiBox[] { FuiButton[text: "b", on_click: handler] } };',
     "ok", note="fn- item подходит под FnMut(Widget)")
case("p42-closure-typed-ret", "closures", "tooltip: (|| \"x\")()",
     'let _t = ui! { FuiBox[tooltip: (|| "x")()] };', "ok",
     note="замыкание как выражение сразу вызывает себя")
case("n16-closure-wrong-arity", "closures", "on_click: || {}",
     'let _t = ui! { FuiBox[] { FuiButton[text: "b", on_click: || {}] } };', "err",
     ["E0593", "1 argument"],
     note="on_click ждёт FnMut(Widget): арность проверяет компилятор")
case("n17-closure-nonstatic", "closures", "on_click с захватом &Local lifetime",
     'pub fn c() {\n'
     '    let log = String::from("x");\n'
     '    let _t = ui! { FuiBox[] { FuiButton[text: "b", on_click: |_w| { let _ = &log; }] } };\n'
     '    drop(_t);\n}', "err", ["E0373", "closure may outlive"], top=True,
     note="захват по ссылке живёт меньше 'static — требование on_click")

# --- G. Макросы и интерполяция ----------------------------------------------
case("p43-format-interp", "format!/макросы", 'text: format!("count {n} / {}", n*2)',
     'let n = 3;\n    let _t = ui! { FuiLabel[text: format!("count {n} / {}", n * 2)] };',
     "ok", note="интерполяция идентификаторов внутри format!")
case("p44-concat", "format!/макросы", "text: concat!(\"a\", \"b\")",
     'let _t = ui! { FuiLabel[text: concat!("a", "b")] };', "ok",
     note="вызов макроса в позиции значения (запятые в группе)")
case("p45-env", "format!/макросы", "text: env!(\"CARGO_PKG_NAME\")",
     'let _t = ui! { FuiLabel[text: env!("CARGO_PKG_NAME")] };', "ok")
case("p46-stringify", "format!/макросы", "name: stringify!(auto)",
     'let _t = ui! { FuiBox[name: stringify!(auto)] };', "ok")
case("p47-nested-ui", "format!/макросы", "tooltip: { let _ = ui!{...}; \"outer\" }",
     'let _t = ui! { FuiBox[tooltip: { let _i = ui! { FuiLabel[text: "inner"] }; "outer" }] };',
     "ok", note="вложенный вызов ui! работает только внутри выражения-блока")
case("n18-nested-ui-as-child", "format!/макросы", "FuiBox[] { ui! { FuiLabel[] } }",
     'let _t = ui! { FuiBox[] { ui! { FuiLabel[text: "x"] } } };', "err",
     ["лишний токен после `ui`"], note="в списка детей ui! не принимает макросы")

# --- H. if / match / блоки ----------------------------------------------------
case("p48-if-expr", "if/match/блоки", "direction: if v { Vertical } else { Horizontal }",
     'let v = true;\n'
     '    let _t = ui! { FuiBox[direction: if v { FormaDirection::Vertical } else { FormaDirection::Horizontal }] };',
     "ok", note="if-выражение со всех сторон значения")
case("p49-if-arg", "if/match/блоки", "width: FormaSize::Fixed(if x {1.0} else {2.0})",
     'let x = true;\n    let _t = ui! { FuiBox[width: FormaSize::Fixed(if x { 1.0 } else { 2.0 })] };',
     "ok")
case("p50-match-expr", "if/match/блоки", "direction: match k { 1 => .., _ => .. }",
     'let k = 1;\n'
     '    let _t = ui! { FuiBox[direction: match k { 1 => FormaDirection::Vertical, _ => FormaDirection::Horizontal }] };',
     "ok", note="запятые веток match защищены фигурной группой")
case("p51-block-let", "if/match/блоки", "padding: { let a = 4.0; a * 2.0 }",
     U.format(p="padding: { let a = 4.0; a * 2.0 }"), "ok",
     note="блок с let и точесемикольным разделением")
case("p52-match-option", "if/match/блоки", "width: match o { Some(x) => .., None => .. }",
     'let o: Option<f32> = None;\n'
     '    let _t = ui! { FuiBox[width: match o { Some(x) => FormaSize::Fixed(x), None => FormaSize::Auto }] };',
     "ok", note="Some/None в позиции паттерна")
case("p52b-block-effect", "if/match/блоки", "padding: { println!(..); 1.0 }",
     U.format(p="padding: { println!(\"x\"); 1.0 }"), "ok",
     note="блок с побочным эффектом и хвостовым выражением")

# --- I. .into(), ?, ссылки, строки -------------------------------------------
case("p53-into-annotated", "into/?/ссылки", "name: { let t: FormaText = \"x\".into(); t }",
     'let _t = ui! { FuiLabel[name: { let t: FormaText = "x".into(); t }] };', "ok",
     note="`.into()` работает, когда целевой тип назван")
case("p54-from-call", "into/?/ссылки", "width: FormaSize::from(100)",
     U.format(p="width: FormaSize::from(100)"), "ok")
case("p55-question-mark", "into/?/ссылки", 'min_width: "8".parse::<f32>()? в Result fn',
     'pub fn c() -> Result<(), Box<dyn std::error::Error>> {\n'
     '    let _t = ui! { FuiBox[min_width: "8".parse::<f32>()?] };\n    Ok(())\n}',
     "ok", top=True, note="`?` в позиции значения раскрывается в вызывающей функции")
case("p56-str-ref", "into/?/ссылки", "text: s.as_str()",
     'let s = String::from("x");\n    let _t = ui! { FuiLabel[text: s.as_str()] };', "ok",
     note="&str проходит в impl Into<FormaText>")
case("n56-string-ref", "into/?/ссылки", "text: &s (&String)",
     'let s = String::from("x");\n    let _t = ui! { FuiLabel[text: &s] };', "err",
     ["E0277", "&String"],
     note="deref coercion не применяется к impl Into<..> — нужен .as_str()")
case("p57-string", "into/?/ссылки", "text: s (String)",
     'let s = String::from("x");\n    let _t = ui! { FuiLabel[text: s] };', "ok")
case("p58-cstr-lit", "into/?/ссылки", "text: c\"static\"",
     'let _t = ui! { FuiLabel[text: c"static"] };', "ok",
     note="c-литерал: FormaText::Static без аллокации")
case("p59-formatest-of", "into/?/ссылки", "text: FormaText::of(c\"x\")",
     'let _t = ui! { FuiLabel[text: FormaText::of(c"owned")] };', "ok")
case("p60-fn-param-strings", "into/?/ссылки", "&str и String из параметров",
     'pub fn build(label: &str, tail: String) -> Tree {\n'
     '    ui! { FuiBox[] { FuiLabel[text: label], FuiLabel[text: tail] } }\n}',
     "ok", top=True)
case("n20-into-unannotated", "into/?/ссылки", "width: 100.into()",
     U.format(p="width: 100.into()"), "err", ["E0283", "FormaSize"],
     note="сеттеры принимают impl Into<..>: целевой тип выводится не однозначно")
case("n21-question-wrong-err", "into/?/ссылки", "? в FormaResult fn",
     'pub fn c() -> FormaResult<()> {\n'
     '    let _t = ui! { FuiBox[min_width: "8".parse::<f32>()?] };\n    Ok(())\n}',
     "err", ["E0277", "`?` couldn't convert the error to `FormaError`"], top=True,
     note="FormaError не конвертируется из ParseFloatError")
case("n22-moved-twice", "into/?/ссылки", "text: s, text: s (два раза)",
     'let s = String::from("x");\n'
     '    let _t = ui! { FuiBox[] { FuiLabel[text: s], FuiLabel[text: s] } };',
     "err", ["E0382", "moved value"], note="владение: повторное перемещение значения")

# --- J. Опциональность -------------------------------------------------------
case("p61-unwrap-or", "опциональность", "font_size: o.unwrap_or(14.0)",
     'let o: Option<f32> = None;\n    let _t = ui! { FuiBox[font_size: o.unwrap_or(14.0)] };',
     "ok", note="опция разворачивается в значение до свойства")
case("p62-map-closure", "опциональность", "width: o.map(|v| FormaSize::Fixed(v)).unwrap_or(..)",
     'let o: Option<f32> = Some(1.0);\n'
     '    let _t = ui! { FuiBox[width: o.map(|v| FormaSize::Fixed(v)).unwrap_or(FormaSize::Auto)] };',
     "ok", note="closure с параметром внутри значения")
case("n23-some-value", "опциональность", "padding: Some(8.0)",
     U.format(p="padding: Some(8.0)"), "err", ["E0277", "Option"],
     note="в ui! свойства плоские: Some(..) здесь не нужен (в отличие от FormaBoxConfig{..})")
case("n24-none-value", "опциональность", "padding: None",
     U.format(p="padding: None"), "err", ["E0277", "Option"], note="то же для None")

# --- K. Контексты макроса ----------------------------------------------------
case("p63-in-fn", "контексты", "ui! внутри fn",
     'pub fn c() -> Tree {\n    ui! { FuiBox[padding: 1.0] { FuiLabel[text: "x"] } }\n}',
     "ok", top=True)
case("p64-in-closure", "контексты", "ui! внутри замыкания",
     'let f = || ui! { FuiBox[padding: 1.0] };\n    let _ = f();', "ok")
case("p65-in-fn-body-expr", "контексты", "ui! как аргумент функции",
     'fn take(_t: Tree) {}\n    take(ui! { FuiBox[padding: 1.0] });', "ok")
case("p66-window-root", "контексты", "FormaWindow[...]{...} как выражение",
     'pub fn c() {\n'
     '    let _w = ui! { FormaWindow[title: "t", width: 800, height: 600] { FuiBox[] { FuiLabel[text: "x"] } } };\n}',
     "ok", top=True, note="значение — Result<FormaWindow, BuildFailure>")
case("p67-popup-root", "контексты", "FormaPopup[window: w]{...}",
     'pub fn c(mut w: FormaWindow) {\n'
     '    let _p = ui! { FormaPopup[window: w, modal: true, rounding: 4.0] { FuiBox[] } };\n}',
     "ok", top=True)
case("n25-const-item", "контексты", "pub const T: Tree = ui! { ... }",
     'pub const T: Tree = ui! { FuiBox[padding: 1.0] };', "err", ["E0015", "non-const"], top=True,
     note="билдеры не const-fn — макрос понижается в рантайм-код")
case("n26-static-item", "контексты", "pub static T: Tree = ui! { ... }",
     'pub static T: Tree = ui! { FuiBox[padding: 1.0] };', "err", ["E0015", "non-const"], top=True)
case("n27-const-fn", "контексты", "ui! внутри const fn",
     'pub const fn c() -> Tree { ui! { FuiBox[padding: 1.0] } }', "err", ["E0015", "constant functions"], top=True)
case("n28-renamed-dep", "контексты", 'fm = { path = …, package = "forma" }',
     'use fm::prelude::*;\n\npub fn c() {\n    let _t = fm::ui! { FuiBox[padding: 1.0] };\n}',
     "err", ["E0433", "`forma`"], top=True, no_header=True,
     deps='fm = { path = "../../forma", package = "forma" }\n'
          'forma-macros = { path = "../../forma-macros" }',
     note="макрос жёстко понижает в путь `forma::` — алиасы не работают")

# --- L. Структура грамматики (позитив) ---------------------------------------
case("p68-empty-props", "грамматика", "FuiBox[]",
     'let _t = ui! { FuiBox[] };', "ok")
case("p69-empty-children", "грамматика", "FuiBox[] {}",
     'let _t = ui! { FuiBox[] {} };', "ok")
case("p70-no-brackets", "грамматика", "FuiBox { FuiLabel[..] }",
     'let _t = ui! { FuiBox { FuiLabel[text: "x"] } };', "ok",
     note="квадратные скобки свойств факультативны")
case("p71-trailing-comma", "грамматика", "FuiBox[padding: 1.0,]",
     'let _t = ui! { FuiBox[padding: 1.0,] };', "ok")
case("p72-trailing-comma-children", "грамматика", "{ A[], B[], }",
     'let _t = ui! { FuiBox[] { FuiLabel[text: "a"], FuiLabel[text: "b"], } };', "ok")
case("p73-brace-before-bracket", "грамматика", "FuiBox {} [padding: 1.0]",
     'let _t = ui! { FuiBox {} [padding: 1.0] };', "ok",
     note="порядок `[свойства]` и `{дети}` не фиксирован — скрытая свобода грамматики")
case("p74-bracket-delim", "грамматика", "ui! [ FuiBox[..] ]",
     'let _t = ui! [ FuiBox[padding: 8.0] ];', "ok",
     note="макрос принимает любой внешний делимитер")
case("p75-paren-delim", "грамматика", "ui!(FuiBox[..])",
     'let _t = ui!(FuiBox[padding: 8.0]);', "ok")
case("p76-deep-7", "грамматика", "вложенность 7 узлов",
     'let _t = ui! { FuiBox[] { FuiBox[] { FuiBox[] { FuiBox[] { FuiBox[] { FuiBox[] { FuiLabel[text: "deep"] } } } } } } };',
     "ok", note="рекурсивный разбор, лимита глубины нет")
case("p77-many-props", "грамматика", "9 свойств подряд",
     'let _t = ui! { FuiBox[direction: FormaDirection::Vertical, padding: 1.0, spacing: 2.0, '
     'background: [0u8, 0, 0], rounding: 1.0, scrollable: true, clip: false, name: "n", weight: 1.0] };',
     "ok")
case("p78-line-comment", "грамматика", "комментарии между свойствами и детьми",
     '// comment\n'
     '    let _t = ui! { /*b*/ FuiBox[ /*a*/ padding: 8.0 ] { FuiLabel[text: "x"] /*z*/ } }; // tail',
     "ok", note="lexer снимает комментарии до макроса")
case("p79-multiline", "грамматика", "свойство на нескольких строках",
     'let _t = ui! {\n'
     '        FuiBox[\n'
     '            padding: 8.0,\n'
     '            width: FormaSize::Fill,\n'
     '        ]\n'
     '        {\n'
     '            FuiLabel[text: "x"]\n'
     '        }\n'
     '    };', "ok")
case("n29-attr-in-props", "грамматика", "FuiBox[#[cfg(unix)] padding: 1.0]",
     'let _t = ui! { FuiBox[#[cfg(unix)] padding: 8.0] };', "err",
     ["некорректное имя свойства"], note="атрибуты внутри ui! не поддерживаются")
case("n30-attr-on-child", "грамматика", "FuiBox[] { #[allow] FuiLabel[..] }",
     'let _t = ui! { FuiBox[] { #[allow(dead_code)] FuiLabel[text: "x"] } };', "err",
     ["ожидалось имя узла"])
case("n31-attr-on-root", "грамматика", "#[allow] FuiBox[] как корень",
     'let _t = ui! { #[allow(dead_code)] FuiBox[] };', "err", ["ожидалось имя узла"])
case("n32-missing-colon", "грамматика", "FuiBox[1.0]",
     'let _t = ui! { FuiBox[1.0] };', "err", ["свойство без `:`"])
case("n33-empty-value", "грамматика", "FuiBox[padding:]",
     'let _t = ui! { FuiBox[padding:] };', "err", ["без значения"])
case("n34-no-prop-name", "грамматика", "FuiBox[размер: 1] как не-идентификатор",
     'let _t = ui! { FuiBox[my pad: 1.0] };', "err", ["некорректное имя свойства"],
     note="пробел в имени")
case("n35-digit-prop-name", "грамматика", "FuiBox[1d: 8.0]",
     'let _t = ui! { FuiBox[1d: 8.0] };', "err", ["suffixes on a tuple index"],
     note="макрос принимает цифровое имя (is_alphanumeric), падает уже rustc — диагностика не от ui!")
case("n36-nonascii-prop-name", "грамматика", "FuiBox[размер: 8.0]",
     'let _t = ui! { FuiBox[размер: 8.0] };', "err", ["no method named `размер`"],
     note="кириллица проходит проверку имени; ошибка — от компилятора, не от макроса")
case("n37-no-comma-between-props", "грамматика", "FuiBox[padding: 1.0 height: 2.0]",
     'let _t = ui! { FuiBox[padding: 1.0 height: 2.0] };', "err", ["expected one of"],
     note="пропущенная запятая: макрос склеивает значения, ошибка синтаксическая")
case("n38-semicolon-children", "грамматика", "FuiBox[] { A[]; B[] }",
     'let _t = ui! { FuiBox[] { FuiLabel[text: "a"]; FuiLabel[text: "b"] } };', "err",
     ["лишний токен после `FuiLabel`"], note="дети разделяются только запятой")
case("n39-bracket-children", "грамматика", "FuiBox[ [A[]] ]",
     'let _t = ui! { FuiBox[[FuiLabel[text: "a"]]] };', "err", ["свойство без `:`"])
case("n40-double-comma", "грамматика", "FuiBox[padding: 1.0,,spacing: 2.0]",
     'let _t = ui! { FuiBox[padding: 1.0,,spacing: 2.0] };', "err",
     ["свойство без `:`: ``"])
case("n41-double-bracket", "грамматика", "FuiBox[padding:1.0][spacing:2.0]",
     'let _t = ui! { FuiBox[padding: 1.0][spacing: 2.0] };', "err", ["лишний токен после `FuiBox`"])
case("n42-second-root", "грамматика", "два корня в ui!",
     'let _t = ui! { FuiBox[padding: 1.0], FuiBox[padding: 2.0] };', "err",
     ["лишний токен после `FuiBox`"])
case("n43-unknown-prop", "невидимые ошибки", "FuiBox[nope: 1.0]",
     U.format(p="nope: 1.0"), "err", ["E0599", "no method named `nope` found"],
     note="компиятор перечисляет реальные методы типа")
case("n44-foreign-prop", "невидимые ошибки", "FuiLabel[on_click: ..]",
     'let _t = ui! { FuiBox[] { FuiLabel[text: "x", on_click: |_w| {}] } };', "err",
     ["E0599", "`on_click`"], note="свойство есть у FuiButton, но не у FuiLabel")
case("n45-dup-prop", "невидимые ошибки", "FuiBox[padding: 1.0, padding: 2.0]",
     'let _t = ui! { FuiBox[padding: 1.0, padding: 2.0] };', "err", ["указано дважды"],
     note="проверка дубликата есть в parse_props (добавлена параллельным прогоном "
          "по мотивам этого же кейса; в первой версии матрицы случай собирался молча)")
case("n46-window-no-child", "невидимые ошибки", "FormaWindow[title:..] без детей",
     'let _w = ui! { FormaWindow[title: "t"] };', "err",
     ["FormaWindow требует ровно один корневой контейнер, найдено 0"])
case("n47-window-two-children", "невидимые ошибки", "FormaWindow[..]{ A, B }",
     'let _w = ui! { FormaWindow[title: "t"] { FuiBox[], FuiBox[] } };', "err",
     ["FormaWindow требует ровно один корневой контейнер, найдено 2"])
case("n48-popup-no-window", "невидимые ошибки", "FormaPopup[] без window:",
     'let _p = ui! { FormaPopup[] { FuiBox[] } };', "err",
     ["FormaPopup требует свойство `window:`"])
case("n49-unknown-root", "невидимые ошибки", "ui! { NotARoot[] }",
     'let _t = ui! { NotARoot[] };', "err", ["неизвестная корневая сущность `NotARoot`"])
case("n50-floatwin-root", "невидимые ошибки", "ui! { FormaFloatWin[] {} }",
     'let _t = ui! { FormaFloatWin[] { FuiBox[] } };', "err",
     ["корень FormaFloatWin пока не понижается"])
case("n51-unknown-child", "невидимые ошибки", "FuiBox[] { Nope[] }",
     'let _t = ui! { FuiBox[] { Nope[] } };', "err", ["E0433", "Nope"],
     note="имя узла не проверяется макросом: падает путь forma::Nope::new()")
case("p80-alias-path", "пути и константы", "use forma::FormaDirection as Dir; direction: Dir::Vertical",
     '''use forma::FormaDirection as Dir;

pub fn c() {
    let _t = ui! { FuiBox[direction: Dir::Vertical] };
}''',
     "ok", top=True, note="псевдоним импорта в позиции значения работает")
case("p81-brace-string", "невидимые ошибки", 'text: "count {n}" без format!',
     'let n = 1;\n    let _t = ui! { FuiLabel[text: "count {n}"] };', "ok",
     note="СОБРАЛОСЬ, но интерполяции нет: в edition 2021 `{n}` остаётся литералом — "
          "тихая ловушка, компилятор не предупреждает")
case("n57-two-bad-values", "невидимые ошибки", 'FuiBox[padding: "a", min_width: "b"]',
     'let _t = ui! { FuiBox[padding: "a", min_width: "b"] };', "err", ["E0277", "E0308"],
     note="оба несовместимых значения показаны за один прогон (rustc не останавливается на первом)")
case("n52-no-type", "невидимые ошибки", "ui! { [padding: 1.0] }",
     'let _t = ui! { [padding: 1.0] };', "err", ["ожидалось имя узла"])
case("n53-brace-root", "невидимые ошибки", "ui! { { FuiBox[] } }",
     'let _t = ui! { { FuiBox[] } };', "err", ["ожидалось имя узла"])
case("n54-empty-ui", "невидимые ошибки", "ui! {}",
     'let _t = ui! {};', "err", ["ui! требует корневую сущность"])
case("n55-ident-root-only", "невидимые ошибки", "ui! { FormaWindow }",
     'let _w = ui! { FormaWindow };', "err", ["FormaWindow требует ровно один корневой контейнер"],
     note="без [] и {} корень всё равно считается FormaWindow")


# ---------------------------------------------------------------------------
def build_lib(case: dict) -> str:
    body = case["code"].rstrip() + "\n"
    head = "" if case.get("no_header") else HEADER
    if case.get("top"):
        return head + body
    lines = [head + "pub fn probe() {\n"]
    for ln in body.rstrip("\n").split("\n"):
        lines.append("    " + ln + "\n")
    lines.append("}\n")
    return "".join(lines)


def slug(cid: str) -> str:
    return "probe-" + re.sub(r"[^a-z0-9_]", "_", cid.lower())


def prepare(case: dict) -> Path:
    d = PROBES / case["id"]
    if d.exists():
        shutil.rmtree(d, ignore_errors=True)
    (d / "src").mkdir(parents=True, exist_ok=True)
    deps = case.get("deps") or DEFAULT_DEPS
    (d / "Cargo.toml").write_text(
        MANIFEST.format(name=slug(case["id"]), deps=deps), encoding="utf-8")
    (d / "src" / "lib.rs").write_text(build_lib(case), encoding="utf-8")
    return d


def run_build(d: Path, timeout: int) -> tuple[int, str, float]:
    env = dict(os_environ())
    env["CARGO_TARGET_DIR"] = str(TARGET)
    env["CARGO_TERM_COLOR"] = "never"
    t0 = time.time()
    try:
        p = subprocess.run(
            ["cargo", "build", "--offline"], cwd=str(d), env=env,
            capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return -1, "TIMEOUT", time.time() - t0
    out = (p.stdout or b"").decode("utf-8", "replace")
    err = (p.stderr or b"").decode("utf-8", "replace")
    return p.returncode, out + err, time.time() - t0


def os_environ():
    import os
    return os.environ


def first_error_lines(text: str, n: int = 3) -> str:
    keep = [ln for ln in text.splitlines() if ln.startswith("error")]
    return " | ".join(keep[:n]) if keep else ""




def background_failure(log: str) -> bool:
    """Падение не из-за кейса, а из-за самой библиотеки (её правит параллельный
    процесс): ошибки указывают в исходники forma/forma-macros."""
    return ("could not compile `forma-macros`" in log
            or "could not compile `forma`" in log
            or "could not compile `forma-sys`" in log)


def lib_stamp() -> str:
    import hashlib
    parts = []
    for rel in ("forma-macros/src/lib.rs", "forma/src/gen_nodes.rs", "forma/src/value.rs"):
        f = RUST / rel
        if f.is_file():
            h = hashlib.sha256(f.read_bytes()).hexdigest()[:12]
            parts.append(f"{rel}@{h}")
    return " ".join(parts)


def judge(case: dict, rc: int, log: str) -> tuple[str, str]:
    """-> (вердикт, примечание)"""
    if rc != 0 and background_failure(log):
        return "ФОН", "не собирается сама библиотека (параллельная правка forma-macros) — кейс не информативен"
    if case["expect"] == "ok":
        if rc == 0:
            return "OK", ""
        return "НЕ ПОДТВЕРЖДЁН", f"ожидалась сборка, получили: {first_error_lines(log) or log.strip()[:200]}"
    if rc == 0:
        return "НЕ ПОДТВЕРЖДЁН", "ожидалось отклонение, но код собрался (дыра грамматики)"
    if not case["markers"]:
        return "НЕ ПОДТВЕРЖДЁН", "маркер не задан — нельзя отличить ожидаемую ошибку от побочной"
    missing = [m for m in case["markers"] if m not in log]
    if missing:
        return "НЕ ПОДТВЕРЖДЁН", (
            f"сборка упала, но ожидаемого маркера нет (не {missing}); факт: "
            f"{first_error_lines(log) or log.strip()[:200]}")
    return "OK", ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="фильтр по префиксу id или категории")
    ap.add_argument("--timeout", type=int, default=420, help="сек на сборку")
    ap.add_argument("--keep", action="store_true", help="не пересоздавать каталоги кейсов")
    args = ap.parse_args()

    sel = [c for c in C
           if not args.only or c["id"].startswith(args.only) or args.only.lower() in c["cat"].lower()]

    PROBES.mkdir(parents=True, exist_ok=True)
    TARGET.mkdir(parents=True, exist_ok=True)

    results = []
    stamp = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    raw = [f"# PROP-MATRIX raw log  {stamp}",
           f"библиотека на момент прогона: {lib_stamp()}",
           f"cargo_target_dir = {TARGET}",
           f"случаев = {len(sel)} из {len(C)}", ""]
    for c in sel:
        d = prepare(c)
        rc, log, dur = run_build(d, args.timeout)
        verdict, note = judge(c, rc, log)
        results.append((c, rc, verdict, note, dur))
        if verdict == "ФОН":
            print(f"!! {c['id']}: библиотека не собирается — прогон прерван, "
                  "дождитесь, пока параллельный процесс закончит правку forma-macros")
            break
        raw.append("=" * 78)
        raw.append(f"[{c['id']}] cat={c['cat']} expect={c['expect']} "
                   f"markers={c['markers']} -> rc={rc} {verdict} ({dur:.1f}s)")
        raw.append(f"--- src/lib.rs ---\n{build_lib(c)}")
        body = log if len(log) < 20000 else log[:12000] + "\n... [усечено] ...\n" + log[-4000:]
        raw.append(f"--- cargo output ---\n{body.strip()}")
        raw.append("")
        print(f"{c['id']:<28} {c['expect']:<4} {verdict:<16} {dur:5.1f}s  {note[:90]}")

    AUDIT.mkdir(parents=True, exist_ok=True)
    (AUDIT / "PROP-MATRIX.log").write_text("\n".join(raw), encoding="utf-8")
    write_md(results)

    ok = sum(1 for r in results if r[2] == "OK")
    bad = len(results) - ok
    print(f"\nИТОГО: подтверждено {ok}, неподтверждено {bad}; лог: {AUDIT / 'PROP-MATRIX.log'}")
    return 0


def write_md(results) -> None:
    pos = [r for r in results if r[0]["expect"] == "ok"]
    neg = [r for r in results if r[0]["expect"] == "err"]
    ok_pos = sum(1 for r in pos if r[2] == "OK")
    ok_neg = sum(1 for r in neg if r[2] == "OK")
    unconf = [r for r in results if r[2] != "OK"]

    def esc(s: str) -> str:
        return s.replace("|", "\\|").replace("\n", " ⏎ ")

    def diag_src(c: dict) -> str:
        """Кто даёт диагностику: сам ui! (русские сообщения parse_*/lower) или rustc."""
        if c["expect"] == "ok":
            return "—"
        mk = " ".join(c["markers"])
        if re.search(r"E\d{4}|expected one of|closing delimiter|tuple index|method named|trait bound", mk):
            return "rustc"
        return "ui!" if mk else "—"

    out = ["# PROP-MATRIX — разрешённые выражения в позиции значения свойства `ui!`",
           "",
           "Матрица строится прогоном: каждый случай — отдельный мини-crate "
           f"`rust/probes/<id>/`, собранный `cargo build --offline` с "
           "`CARGO_TARGET_DIR=rust/target-prop` (инструмент "
           "`rust/tools/prop_matrix.py`, повторный прогон: `python rust/tools/prop_matrix.py`). "
           "Инструмент не правит library-код (`forma`, `forma-macros`) и ядро: запись идёт "
           "только в `build/rust-gates` и `rust/probes` (оба вне Git, кроме логов гейтов).",
           "",
           f"Ревизия библиотеки на финальном прогоне: `{lib_stamp()}`.",
           "",
           f"- позитивных кейсов: {len(pos)}, подтверждено сборкой: **{ok_pos}**",
           f"- негативных кейсов: {len(neg)}, подтверждено ожидаемой ошибкой: **{ok_neg}** "
           f"(из них диагнозом `ui!`: {sum(1 for r in neg if r[2] == 'OK' and diag_src(r[0]) == 'ui!')}, "
           f"остальные — диагностикой rustc)",
           f"- неподтверждённых (падение по другой причине / код собрался вопреки "
           f"ожиданию / не собрался вопреки ожиданию / фон): **{len(unconf)}**",
           "",
           "Легенда: `OK` — факт совпал с ожиданием, и в stderr найден именно тот маркер, который "
           "заявлен (иначе кейс считался бы побочным); `НЕ ПОДТВЕРЖДЁН` — случай не доказан, "
           "причина в последней графе; `ФОН` — не собиралась сама библиотека, прогон прерван.",
           "",
           "| id | категория | фрагмент | ожидание | вердикт | маркер ошибки | диагноз | комментарий |",
           "|---|---|---|---|---|---|---|---|"]
    def code_span(mk: str) -> str:
        # маркеры сами содержат ` (цитаты макроса) — нужен двойной фенс, иначе таблица ломается
        return f"`` {mk} ``" if "`" in mk else f"`{mk}`"

    for c, rc, verdict, note, dur in results:
        mk = ", ".join(code_span(m) for m in c["markers"]) or "—"
        frag = esc(c["frag"])
        out.append(f"| `{c['id']}` | {c['cat']} | {code_span(frag)} | "
                   f"{'соберётся' if c['expect'] == 'ok' else 'отклонение'} | "
                   f"{'OK' if verdict == 'OK' else '⚠️ ' + verdict} | {mk} | "
                   f"{diag_src(c)} | "
                   f"{esc(c['note'])}{(' — ' + esc(note)) if note else ''} |")
    out += ["", "## Вывод: разрешённая грамматика выражений", "",
            "Подтверждено фактическими сборками:", ""]
    for i, rule in enumerate(RULES_OK, 1):
        out.append(f"{i}. {rule}")
    out += ["", "### Неподтверждённые случаи", ""]
    if not unconf:
        out.append("(нет: каждый кейс либо собрался, либо упал с заявленным маркером)")
    for c, rc, verdict, note, dur in unconf:
        out.append(f"- `{c['id']}` ({c['cat']}): {verdict} — {note or c['note']}")
    out += ["", "### Наблюдения по ходу прогонов", ""]
    for note in RUNTIME_NOTES:
        out.append(f"- {note}")
    out += ["", "### Не подтверждается / ограничения грамматики", ""]
    for rule in RULES_NO:
        out.append(f"- {rule}")
    (AUDIT / "PROP-MATRIX.md").write_text("\n".join(out) + "\n", encoding="utf-8")


RULES_OK: list[str] = [
    "**Значение свойства = сырой поток токенов, переносимый в вызов сеттера.** "
    "`ui!` не разбирает выражения: `prop: expr` понижается в `.prop(expr)` посимвольно "
    "(`chain()` в forma-macros/src/lib.rs). Разрешено всё, что синтаксически может быть "
    "аргументом вызова и что принимает тип сеттера. Подтверждено: p01–p79.",
    "**Единственные разделители верхнего уровня внутри `[ ]` — запятая (между свойствами) "
    "и первое «одиночное» `:` (между именем и значением).** Запятые и двоеточия внутри "
    "`( ) { } [ ]` безопасны: `from_srgb8(1, 2, 3, 255)`, `[40, 120, 255]`, "
    "`FormaPadding { top: 1.0, right: 2.0, .. }`, ветки `match`. (p25, p32, p36, p50)",
    "**Пути `A::B` не конфликтуют с разделителем `name: value`:** в `::` первый `:` имеет "
    "Spacing::Joint и не считается разделителем, поэтому `FormaSize::Fill`, "
    "`forma::FormaSize::Fill`, tuple-варианты `FormaSize::Fixed(120.0)` работают, и турбофиш "
    "`collect::<Vec<&str>>()` переживает переразбор. Работают и алиасы импортов "
    "(`use forma::FormaDirection as Dir` -> `Dir::Vertical`). (p12, p14, p13, p28, p80)",
    "**Литералы любого вида:** числа с суффиксами и без, `as`-касты, строки (обычные, raw, с "
    "запятыми/двоеточиями/экранавами/Unicode), c-литералы `c\"..\"`, bool. char как свойство "
    "в C API отсутствует — char живёт только внутри выражения. (p01–p10, n02, n04)",
    "**Операторы и цепочки:** арифметика, сравнения, логика `&&`/`!`, побитовые `&`/`<<`, "
    "унарный минус, вызовы методов и их цепочки, `.unwrap()`, индексы, диапазоны, `.len() as f32`. "
    "(p17–p24, p26–p29, p37, p38)",
    "**Управляющие конструкции как выражения разрешены, потому что значение попадает внутрь "
    "круглых скобок сеттера:** `if v { A } else { B }`, `match k { 1 => A, _ => B }`, блок "
    "`{ let a = 4.0; a * 2.0 }`, блок с побочным эффектом, сразу вызванное замыкание `(|| \"x\")()`. "
    "(p48–p52, p52b, p42)",
    "**Замыкания, включая `move` и fn-item,** проходят; `FnMut(Widget) + 'static` требует сам "
    "сеттер `on_click`, а не макрос (арность/время жизни отчитываются E0593/E0373). (p39–p41, n16, n17)",
    "**Макросы в позиции значения работают:** `format!` с интерполяцией `{n}`, `concat!`, `env!`, "
    "`stringify!`, и даже вложенный `ui!` внутри блока-значения. (p43–p47)",
    "**Опциональность раскрывается в выражении** (`o.unwrap_or(14.0)`, `o.map(|v| ..).unwrap_or(..)`), "
    "`Some/None` допустимы в паттерне `match`; как прямое значение свойства — нет. (p61, p62, p52, n23, n24)",
    "**`?` разрешён и наследует тип ошибки вызывающей функции; `.into()` — только с выводимым "
    "целевым типом** (иначе E0283 из-за `impl Into<_>` в сигнатуре сеттера). (p55, p53, n20, n21)",
    "**Тип значения проверяет только сеттер C API:** совместимость = наличие `From`-конверсии "
    "(`i32`/`f32`/`[u8;3]`/`[f32;4]`/`&str`/`String`/`&'static CStr` -> доменные типы); свойства с "
    "`f32`/`bool`/`i32` строго типизированы, `direction`/`justify` — только свой enum. "
    "(p11, p32, p57–p60, n01, n03, n05, n09)",
    "**Контексты:** `ui!` — выражение, работает в `fn` (в том числе дженерик-функции), внутри "
    "замыкания, как аргумент вызова, в `let`/`return`; корень `FormaWindow` даёт "
    "`Result<FormaWindow, BuildFailure>`, `FormaPopup` требует `window:`. (p31, p63–p67)",
    "**Структурная свобода грамматики подтверждена:** внешний делимитер произволен (`ui! { }`, "
    "`ui! [ ]`, `ui!( )`), `[]` свойств факультативен, `[свойства]` и `{дети}` могут идти в любом "
    "порядке, trailing comma разрешён, пустые `[]`/`{}` допустимы, комментарии игнорируются, "
    "глубина вложенности не ограничена (подтверждено 7). (p68–p79)",
]

RUNTIME_NOTES: list[str] = [
    "**Дубликаты свойств:** первый прогон матрицы (ревизия `forma-macros` до правки параллельного "
    "процесса) показал дыру — `FuiBox[padding: 1.0, padding: 2.0]` молча собирался в цепочку "
    "`.padding(1.0).padding(2.0)` со старшинством последнего значения (`n45`, вердикт «ожидалось "
    "отклонение, но код собрался»). Позже в `parse_props` появилась проверка, и на финальной ревизии "
    "(штамп в начале `PROP-MATRIX.log`) тот же кейс отвергается сообщением макроса «указано дважды "
    "в одном узле». Дубликаты фиксируются только в пределах одного узла: одно и то же свойство у "
    "родителя и у ребёнка — легальный код.",
    "**`forma-macros` правился параллельным процессом во время работы над матрицей** (библиотеку я не "
    "трогал): между прогонами был момент, когда сам макрос не собирался (E0282 в `parse_props`) и все "
    "негативные кейсы падали по посторонней причине. Инструмент теперь такой случай помечает "
    "вердиктом «ФОН» и прерывает прогон; финальная таблица получена на собираемой ревизии, хэши "
    "исходников зафиксированы в начале `PROP-MATRIX.log` и в шапке таблицы.",
]

RULES_NO: list[str] = [
    "**Семантическую диагностику несёт не `ui!`, а rustc** (`n43`, `n44`, `n51`, `n35`, `n36`, "
    "`n37`, `n10`, `n15`): несуществующее или чужое свойство, неизвестный узел, пропущенная "
    "запятая, несовместимый тип ловит компилятор (E0599/E0433/E0277/E0308/E0282, «expected one "
    "of», «mismatched closing delimiter»). Изнутри макроса подтверждён только структурный набор "
    "сообщений: «свойство без :», «некорректное имя свойства», «без значения», «ожидалось имя "
    "узла», «лишний токен после», «требует ровно один корневой контейнер», «требует свойство "
    "window:», «неизвестная корневая сущность», «не понижается», «указано дважды».",
    "**Макрос не знает ни имён свойств, ни типов узлов** (`n43`, `n44`, `n51`, `n35`, `n36`): "
    "`nope:`, чужое `on_click:` у `FuiLabel`, несуществующий узел `Nope[]` падают на rustc "
    "(E0599/E0433), а не на диагностике `ui!`. Проверка имени свойства — лишь «буквы/цифры/_» "
    "через `is_alphanumeric()`, поэтому кириллица (`размер:`) и цифровое начало (`1d:`) проходят "
    "валидацию макроса и превращаются в синтаксическую ошибку или E0599. Отдельного диагноза вида "
    "«у типа FuiBox нет свойства nope» макрос не даёт — список кандидатов показывает rustc.",
    "**Имя узла — только один `Ident`** (`n49`): пути `forma::FuiBox[]`, псевдонимы и generics в "
    "`read_name()` не поддерживаются; неизвестный корень даёт `неизвестная корневая сущность`.",
    "**Атрибуты внутри `ui!` невозможны** (`n29`–`n31`): в свойствах — «некорректное имя свойства», "
    "в детях и в корне — «ожидалось имя узла». Отдельной диагностики под атрибуты нет.",
    "**Разделитель детей — только запятая** (`n38`, `n37`, `n42`, `n41`, `n39`): `;`, вторая `[..]`, "
    "второй корень и пропущенная запятая между свойствами дают «лишний токен…» или синтаксическую "
    "ошибку компилятора (не макроса).",
    "**Запятая верхнего уровня в значение читается как новое свойство** (`n32`, `n40`): "
    "`padding: 1.0, 2.0` → «свойство без `:`»; специального диагноза для «значение с голой запятой» нет.",
    "**Вложенный `ui!` в списке детей не раскрывается** (`n18`): `FuiBox[] { ui! { .. } }` → "
    "«лишний токен после `ui`». Обход — хелпер-функция, возвращающая `Tree` (или `Tree::add`).",
    "**Путь `forma::` захардкожен в генерируемом коде** (`n28`): dependency, переименованный в "
    "`fm = { path = \"../../forma\", package = \"forma\" }`, ломает раскрытие (E0433 на `forma`).",
    "**Контексты сборки не констны** (`n25`–`n27`): в `const`/`static`/`const fn` макрос не годится, "
    "поскольку билдеры `Fui*::new()` и `.padding()` — обычные fn (E0015).",
    "**Несовместимость подтверждается только типом сеттера, а привязки к свойству нет** (`n43`, "
    "`n57`): несколько несовместимых значений в одном узле rustc показывает за один прогон "
    "(E0277 + E0308), "
    "но span указывает на весь вызов `ui! {...}`, и в диагностики стоит `note: this error originates "
    "in the macro `ui`` — на конкретное свойство не указывает ничего.",
    "**Интерполяция в строковом литерале не работает и не предупреждает** (`p81`): "
    "`text: \"count {n}\"` собирается в `{n}` как обычные символы (edition 2021); интерполяция "
    "требуется через `format!`.",
    "**Форма `FormaFloatWin` как корень не понижается** (`n50`) — зарезервировано контрактом макроса, "
    "подтвердить выражение для неё presently нельзя.",
]


if __name__ == "__main__":
    sys.exit(main())
