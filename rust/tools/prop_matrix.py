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

СТРУКТУРНЫЕ ГРАНИЦЫ (блок C директивы, §5: «каждая проверка обязана уметь падать;
пустое множество случаев не является успехом»). Правило не в магическом числе,
скопированном из прошлого прогона, а в самой таблице C: эталон сравнивается с
фактом этого же запуска.

  1. ИНВЕНТАРЬ. Декларированный id не выполнен = отказ (`PROP-NOT-RUN`); выполненный
     id, которого нет в таблице = отказ (`PROP-GHOST-CASE`). Число деклараций
     нулевое = отказ (`PROP-TABLE-EMPTY`).
  2. КВАРУМ КАТЕГОРИИ. Для каждой пары (категория, expect) таблицы число
     ВЫПОЛНЕННЫХ кейсов обязано равняться числу ЗАДЕКЛАРИРОВАННЫХ и быть больше
     нуля: пустая категория (`PROP-CATEGORY-EMPTY`), урезанная категория
     (`PROP-CATEGORY-SHRUNK`), пустой или неподтверждённый класс позитивов/негативов
     (`PROP-CLASS-EMPTY`, `PROP-CLASS-UNCONFIRMED`) — отказ. Именно так ловится
     схлопнувшийся инвентарь: в артефакте 28.12 было написано «позитивных кейсов:
     0» и одновременно `VERDICT: PASS`.
  3. ВЫБРАНКА НЕ СЕРТИФИЦИРУЕТ. `--only` пишет артефакты в `*.subset.*`, печатает
     `VERDICT: PARTIAL` и всегда возвращает 1: канонический `PROP-MATRIX.verdict`
     не может быть перезатёр подозрением на полный прогон.
  4. ЗАСЧИТЫВАНИЕ. Кейс `expect=err` подтверждён, только если каждый заявленный
     маркер найден в блоке ошибки, указывающем на `src/lib.rs` самого зонда;
     маркер, найденный в чужой диагностике (`forma/…`, `forma-macros/…`), силы не
     имеет. Кейс `expect=ok` подтверждён только если cargo пишет `Compiling probe-…`
     (зонд реально компилировался). Предупреждения (`dead_code` в слое) отказом не
     считаются, но и успехом не являются; посторонние сигнатуры (нет ядра, сеть,
     неразрешимые зависимости, ICE) переводят случай в `ФОН` — вердикт «успех» на
     них не ставится никогда.
  5. ОКРУЖЕНИЕ. Прогон без разрешённого образа ядра (`kernel.candidates()`) и
     прогон, в логе которого forma-sys рапортует «FORMA_KERNEL_DIR не задан», —
     отказ (`PROP-KERNEL-UNRESOLVED`, `PROP-NO-KERNEL-LINK`): матрица обязана
     собираться в том же контуре, что и остальной Rust-контур.
  6. ПРОЗА ОБЯЗАНА СООТВЕТСТВОВАТЬ ФАКТУ. Каждый id, названный в RULES_OK /
     RULES_NO / RUNTIME_NOTES, обязан быть задекларированным (или снятым с
     доказательством в RETIRED), выполненным и подтверждённым, иначе отказ
     (`PROP-CITE-*`). Снятый кейс не исчезает молча: `RETIRED` требует причину и
     file:line доказательства, а возврат снятого id в таблицу = `PROP-RETIRED-RUNS`.
  7. ВЕРДИКТ = КОД ВОЗВРАТА. `PROP-QUARANTINE-SKIP` учитывается в вердикте, артефакт
     вердикта пишется с LF и без времени прогона, и перед выходом перечитывается:
     расхождение строки `VERDICT:` с кодом возврата = `PROP-VERDICT-RC` (отказ).

Окружение прогона совпадает с `battery.py`/`gates.py`: каталог образа ядра
добавляется в PATH, задаются FORMA_KERNEL_DIR / FORMA_KERNEL_LIB / FORMA_FONTS_DIR.
"""

from __future__ import annotations

import argparse
import datetime as dt
import os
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
# Канон для всех гейтов rust/tools: $RUST_GATES_DIR, иначе build/rust-gates
# (ср. gates.py:31, coverage-соседей). Прежний захардкоженный путь писал в
# build/rust-gates даже когда CI задавал RUST_GATES_DIR, и артефакт матрицы
# оказывался в другом дереве — «гейт прошёл» проверялось не по тому файлу.
AUDIT = Path(os.environ.get("RUST_GATES_DIR") or (ROOT / "build" / "rust-gates"))
# Вердиктный артефакт: детерминированный (без времени прогона и без длительностей),
# чтобы его можно было сверять побайтно между прогонами.
VERDICT_FILE = "PROP-MATRIX.verdict"
# Куда пишется этот прогон. Выбранка (`--only`) пишет в *.subset.*: канонический
# артефакт обязан описывать только полный прогон — иначе частичная выборка
# перезатирает сертификат, и «POSITIVES=0 + PASS» становится невидимым (28.12).
OUT = {"log": "PROP-MATRIX.log", "md": "PROP-MATRIX.md", "verdict": VERDICT_FILE}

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
case("p10-bytes-in-array", "литералы", "background: FormaColor::rgb(b'\\x1f', 0, 0).unwrap()",
     'let _t = ui! { FuiBox[background: FormaColor::rgb(b\'\\x1f\', 0, 0).unwrap()] };',
     "ok", note="байтовый литерал как аргумент вызова; конструктор sRGB-u8 — "
                "FormaColor::rgb (rust/forma/src/color.rs:193, C forma_color_rgb: "
                "src/includes/forma/forma_color.h:138). Прежний `from_srgb8` в слое "
                "не объявлен нигде (grep по rust/ без probes) — битый fixture, а не SDK")
case("n01-bool-as-f32", "литералы", "padding: true",
     U.format(p="padding: true"), "err", ["E0277", "FormaPadding"],
     note="литерал не того домена")
case("n02-char-as-text", "литералы", "text: 'x'",
     'let _t = ui! { FuiLabel[text: \'x\'] };', "err", ["E0277", "FormaText"],
     note="char не конвертируется в FormaText")
case("n03-unsized-str-const", "литералы", "min_width: \"8\"",
     U.format(p="min_width: \"8\""), "err", ["E0277", "FormaMetric: From<&str>"],
     note="&str <- метрика: отказ — неудовлетворённый `Into<FormaMetric>` (E0277), а не "
          "E0308: сеттер объявлен как `impl Into<FormaMetric>` "
          "(rust/forma/src/gen_nodes.rs:81)")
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
case("p24-bits", "арифметика", "background: FormaColor::rgb(0xff & 0x1f, 1 << 2, 3).unwrap()",
     'let _t = ui! { FuiBox[background: FormaColor::rgb(0xff & 0x1f, 1 << 2, 3).unwrap()] };',
     "ok", note="побитовые операторы (конструктор — FormaColor::rgb, см. p10)")
case("n09-arith-type", "арифметика", "padding: 1 + 1",
     U.format(p="padding: 1 + 1"), "err", ["E0277", "FormaPadding"],
     note="арифметика целых: i32 не конвертируется в FormaPadding")
case("n10-unclosed-paren", "арифметика", "min_width: (10.0 * 2.0",
     'let _t = ui! { FuiBox[min_width: (10.0 * 2.0] };', "err", ["mismatched closing delimiter"],
     note="незакрытая `(` в значении: ловится лексером, а не макросом")

# --- D. Вызовы функций и методов -------------------------------------------
case("p25-assoc-call", "вызовы", "background: FormaColor::rgb(1,2,3).unwrap()",
     'let _t = ui! { FuiBox[background: FormaColor::rgb(1, 2, 3).unwrap()] };', "ok",
     note="запятые внутри круглой группы не режут свойство (FormaColor::rgb, см. p10)")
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
case("p38-slice-expr", "массивы/структуры", "background: FormaColor::rgb(COL[0..3][0], COL[0..3][1], COL[0..3][2]).unwrap()",
     'const COL: [u8; 4] = [1, 2, 3, 4];\n'
     '    let _t = ui! { FuiBox[background: FormaColor::rgb(COL[0..3][0], COL[0..3][1], COL[0..3][2]).unwrap()] };',
     "ok", note="срезы и индексы в аргументах (конструктор — FormaColor::rgb, см. p10)")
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
     ["E0277", "forma::Tree: Node"],
     note="в списка детей ui! не принимает макросы, НО диагноз сместился: раньше был "
          "структурный «лишний токен после `ui`», теперь макрос разбирает вложенный вызов "
          "и отказ рождает rustc на типе (`Tree` не является `Node`). Дыры нет "
          "(код не собирается), качество диагностики упало")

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
     "err", top=True, markers=["корень FormaWindow удалён"],
     note="ОЖИДАНИЕ ПЕРЕВЕРНУТО (триаж 28.12): раньше кейс позитивный — `ui!` понижал "
          "корень FormaWindow в `Result<FormaWindow, BuildFailure>`. Макрос корень окна "
          "удалил (рабочая копия rust/forma-macros/src/lib.rs, dispatch имён корня; "
          "замена — императивный `FormaWindowConfig::create()` -> C forma_window_create, "
          "src/includes/forma/forma_window.h:108), так чтоProbe обязан отвергаться")
case("p67-popup-root", "контексты", "FormaPopup[window: w]{...}",
     'pub fn c(mut w: FormaWindow) {\n'
     '    let _p = ui! { FormaPopup[window: w, modal: true, rounding: 4.0] { FuiBox[] } };\n}',
     "err", top=True, markers=["корень FormaPopup удалён"],
     note="то же, что p66: корень панели удалён из макроса, панель создаётся "
          "`window.ui_popup(FormaPopupConfig { .. }, ui! { … })`")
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
     'let _t = ui! { FuiBox { FuiLabel[text: "x"] } };', "err",
     ["после имени ожидается `[props]`"],
     note="ОЖИДАНИЕ ПЕРЕВЕРНУТО (триаж 28.12): скобки свойств больше не факультативны — "
          "`read_name()`/разбор узла требуют `[..]` сразу после имени, пустые свойства — `[]`")
case("p71-trailing-comma", "грамматика", "FuiBox[padding: 1.0,]",
     'let _t = ui! { FuiBox[padding: 1.0,] };', "ok")
case("p72-trailing-comma-children", "грамматика", "{ A[], B[], }",
     'let _t = ui! { FuiBox[] { FuiLabel[text: "a"], FuiLabel[text: "b"], } };', "ok")
case("p73-brace-before-bracket", "грамматика", "FuiBox {} [padding: 1.0]",
     'let _t = ui! { FuiBox {} [padding: 1.0] };', "err",
     ["после имени ожидается `[props]`"],
     note="ОЖИДАНИЕ ПЕРЕВЕРНУТО (триаж 28.12): порядок `[свойства]`-then-`{дети}` зафиксирован, "
          "`{}` перед `[..]` разбирается как мусор после имени узла")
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
     ["ожидалось имя узла"],
     note="КАРАНТИН (см. QUARANTINE ниже): атрибут в списке детей отвергается, но не "
          "диагнозом макроса, а синтаксической ошибкой rustc + «macro expansion ignores "
          "`)` and any tokens following» — то есть макрос выдаёт наружу поток токенов с "
          "хвостом, который ему не принадлежит. Дефект диагностики forma-macros, SDK не "
          "правится этим гейтом")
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
# УДАЛЕНЫ (28.12, триаж блока C) — не из-за ядра, а из- правки `forma-macros`:
# ветка разбора корня `FormaWindow` вынесена из макроса целиком (рабочая копия
# rust/forma-macros/src/lib.rs, dispatch по именам корня: раньше `FormaWindow =>`
# проверял «ровно один корневой контейнер, найдено N», теперь — единый отказ
# «корень FormaWindow удалён»). Проверяемый диагноз больше недостижим ни на каком
# входе, а сам отказ корня покрывают p66/p67 (переключены на err). Создание окна
# перешло на императивный путь: `FormaWindowConfig::create()` -> C
# `forma_window_create` (src/includes/forma/forma_window.h:108).
case("n49-unknown-root", "невидимые ошибки", "ui! { NotARoot[] }",
     'let _t = ui! { NotARoot[] };', "err", ["неизвестная корневая сущность `NotARoot`"])
case("n50-floatwin-root", "невидимые ошибки", "ui! { FormaFloatWin[] {} }",
     'let _t = ui! { FormaFloatWin[] { FuiBox[] } };', "err",
     ["корень FormaFloatWin удалён"],
     note="свойство кейса («FloatWin-корень отвергается») живо, диагноз переписан: "
          "форма корня удалена из макроса, спутник создаётся "
          "`window.ui_floatwin(FormaFloatWinConfig { .. }, ui! { … })`")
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
     'let _t = ui! { FuiBox[padding: "a", min_width: "b"] };', "err",
     ["E0277", "FormaPadding", "FormaMetric"],
     note="оба несовместимых значения показаны за один прогон (rustc не останавливается на первом); "
          "E0308 больше нет: сеттеры метрик принимают `impl Into<FormaMetric>`/`Into<FormaPadding>`, "
          "поэтому отказ — неудовлетворённый трейт-бинд, а не mismatch типов "
          "(rust/forma/src/gen_nodes.rs:81,85)")
case("n52-no-type", "невидимые ошибки", "ui! { [padding: 1.0] }",
     'let _t = ui! { [padding: 1.0] };', "err", ["ожидалось имя узла"])
case("n53-brace-root", "невидимые ошибки", "ui! { { FuiBox[] } }",
     'let _t = ui! { { FuiBox[] } };', "err", ["ожидалось имя узла"])
case("n54-empty-ui", "невидимые ошибки", "ui! {}",
     'let _t = ui! {};', "err", ["ui! требует узел содержимого"],
     note="диагноз переименован вместе с удалением корневых сущностей окна: `ui!` "
          "теперь понижает только содержимое (материализация window.ui_build и т.п.)")
case("n55-ident-root-only", "невидимые ошибки", "ui! { FormaWindow }",
     'let _w = ui! { FormaWindow };', "err", ["без `[props]` — скобки обязательны"],
     note="отказ живой, диагноз другой: проверка «ровно один корневой контейнер» снята вместе "
          "с корнем окна, теперь узел ловится на обязательности `[props]` ещё до разбора имени "
          "корня")


# ---------------------------------------------------------------------------
# КАРАНТИН ОЖИДАЕМЫХ ОТКАЗОВ (expected-failure quarantine).
#
# Сюда попадают кейсы, вскрывшие РЕАЛЬНЫЙ дефект SDK. Гейт их не чинит (правкой
# forma/forma-macros занят другой инженер) и не делает из них «успех»: запись
# обязана сходиться с фактом прогона, иначе прогон падает. ПроверяетсяMachine:
#   QUARANTINE-UNKNOWN   id карантина нет в таблице кейсов;
#   QUARANTINE-DUP       один id дважды;
#   QUARANTINE-META      пустое поле defect/reason/symptom/evidence;
#   QUARANTINE-NOT-RUN   на полном прогоне (без --only) кейс не выполнен;
#   QUARANTINE-EXPIRED   кейс прошёл (OK) — дефект исправлен, запись надо снять;
#   QUARANTINE-SYMPTOM   заявленный симптом не найден в cargo-логе — отказ сменил
#                        форму, карантин больше не описывает этот дефект.
# Поля: id — кейс; defect — идентификатор дефекта; symptom — подстрока, обязанная
# быть в stderr сборки; reason — почему кейс не может пройти сейчас; evidence —
# где живёт дефект.
QUARANTINE: list[dict] = [
    dict(
        id="n30-attr-on-child",
        defect="DM-MACROS-ATTR-TOKEN-TAIL",
        symptom="macro expansion ignores",
        reason="Атрибут в списке детей отвергается, но не диагностикой `ui!` "
               "(«ожидалось имя узла»), а синтаксической ошибкой rustc «expected one "
               "of … found `:`» плюс «macro expansion ignores `)` and any tokens "
               "following»: макрос возвращает наружу поток токенов с чужим хвостом, "
               "то есть его раскрытие синтаксически некорректно. Дыры нет — код не "
               "собирается; дефект качества диагностики.",
        evidence="rust/forma-macros/src/lib.rs (разбор детей: атрибутные токены "
                 "прокидываются в выходной stream вместо domain-диагноза)",
    ),
]

# ---------------------------------------------------------------------------
# СНЯТЫЕ КЕЙСЫ (RETIRED). Кейс не имеет права исчезнуть из таблицы молча: запись
# обязана объяснять, почему проверяемое свойство больше не существует, и ссылаться
# на доказательство удаления. Машина сверяет:
#   RETIRED-META      пустое поле reason/evidence — «снято» без доказательства;
#   PROP-RETIRED-RUNS снятый id снова появился в таблице C (свойство вернулось —
#                     запись надо снять или кейс должен снова подтверждаться);
#   PROP-CITE-UNKNOWN ссылка прозы на id, которого нет ни в C, ни здесь.
# id — прежний id кейса (стебель), symptom — прежний диагноз, который больше
# недостижим ни на каком входе.
RETIRED: list[dict] = [
    dict(
        id="n46-window-no-child",
        symptom="FormaWindow требует ровно один корневой контейнер",
        reason="Ветка «FormaWindow => проверка ровно одного корневого контейнера» "
               "удалена из макроса целиком: корень окна больше не понизается ни при "
               "каком входе, поэтому прежний диагноз недостижим. Отказ корня окна "
               "покрывают p66-window-root (ожидаемый err) и n55-ident-root-only.",
        evidence="rust/forma-macros/src/lib.rs:504-509 (lower(): FormaWindow -> Err "
                 "«корень FormaWindow удалён»); grep «требует ровно один корневой "
                 "контейнер» по rust/forma-macros — 0 совпадений",
    ),
    dict(
        id="n47-window-two-children",
        symptom="FormaWindow требует ровно один корневой контейнер",
        reason="Тот же удалённый корень: подсчёт детей окна больше не существует, "
               "вход `FormaWindow[..] { A[], B[] }` отвергается раньше — на dispatch "
               "имени корня.",
        evidence="rust/forma-macros/src/lib.rs:506-508 (dispatch по имени корня до "
                 "разбора детей); замена — window.ui_build (src/includes/forma/"
                 "forma_window.h:108 — forma_window_create)",
    ),
    dict(
        id="n48-popup-no-window",
        symptom="FormaPopup требует свойство `window:`",
        reason="Корень FormaPopup удалён из `ui!`: панель создаётся "
               "`window.ui_popup(FormaPopupConfig { .. }, ui! { … })`, свойство "
               "`window:` в позиции корня макроса больше не разбирается, диагноз "
               "недостижим. Отказ корня панели покрывает p67-popup-root.",
        evidence="rust/forma-macros/src/lib.rs:510-513 (FormaPopup -> Err «корень "
                 "FormaPopup удалён»); grep «требует свойство window:» по "
                 "rust/forma-macros — 0 совпадений",
    ),
]

# Посторонние сигнатуры отказа сборки: проблема не в грамматике зонда, а в
# окружении/тулчейне/зависимостях. Такой прогон ничего не подтверждает (§12).
UNRELATED_SIG: tuple[str, ...] = (
    "FORMA_KERNEL_DIR не задан",       # forma-sys/build.rs — паник без каталога ядра
    "не содержит образ",               # forma-sys/build.rs — каталог есть, образа нет
    "— каталог не найден",             # forma-sys/build.rs — FORMA_KERNEL_DIR битый
    "error: failed to get `forma",     # path-зависимость не читается
    "failed to load source for dependency",
    "failed to download",
    "no matching package",
    "attempting to make a network request",
    "failed to select a version",
    "can't find crate for `forma",     # E0463: слой не виден зонду
    "error: could not execute process",
    "the compiler panicked",
    "internal compiler error",
)


def stem(cid: str) -> str:
    """Стебель id: `n46-window-no-child` -> `n46` (проза ссылается коротко)."""
    return cid.split("-")[0]


def fwd(p) -> str:
    """Путь через `/` — на Windows os.sep это обратная косая черта, на Unix она же.

    Нужен, чтобы сверка маркеров не зависела от разделителя: cargo печатает span
    зонда как `src\\lib.rs` или `src/lib.rs`, а проверка обязана ловить оба вида,
    не зная платформы (cross-platform гейт).
    """
    return str(p).replace(os.sep, "/")


def norm_text(t: str) -> str:
    return t.replace(os.sep, "/") if os.sep != "/" else t


def aud_rel() -> str:
    """Каталог артефактов в отчётах — только относительный путь, если он вообще
    лежит в репозитории: абсолютный путь содержит имя машины и делает артефакт
    несовпадающим между Windows- и Linux-раннерами (и useless в diff)."""
    try:
        return fwd(AUDIT.relative_to(ROOT))
    except ValueError:
        return fwd(AUDIT.name)


# Вердикт judge() -> ASCII для машинного артефакта (в человекочитаемых файлах
# остаётся русская формулировка).
VERDICT_ASCII = {"OK": "OK", "НЕ ПОДТВЕРЖДЁН": "UNCONFIRMED", "ФОН": "BACKGROUND"}


def quarantine_index():
    by = {}
    errs = []
    for q in QUARANTINE:
        cid = q.get("id", "")
        if cid in by:
            errs.append("QUARANTINE-DUP     id `%s` записан в карантин дважды" % cid)
            continue
        by[cid] = q
        for field in ("defect", "reason", "symptom", "evidence"):
            if not str(q.get(field, "")).strip():
                errs.append("QUARANTINE-META    %s: поле `%s` пустое — карантин без "
                            "причины/симптома неотличим от оправдания" % (cid or "(без id)", field))
    return by, errs


def quarantine_check(by, cases_by_id, ran, selected_all):
    """Машина сверяет карантин с фактом прогона. Возвращает список отказов.

    На выбранке (`--only`) кейс может не попасть в прогон осознанно — это не отказ,
    а непроверенный карантин; он помечается отдельной строкой в вердикте. На полном
    прогоне невыполненный карантинный кейс = отказ.
    """
    errs = []
    for cid, q in sorted(by.items()):
        if cid not in cases_by_id:
            errs.append("QUARANTINE-UNKNOWN %s: кейс из карантина отсутствует в таблице C "
                        "(%s)" % (cid, q["defect"]))
            continue
        if cid not in ran:
            if not selected_all:
                continue
            errs.append("QUARANTINE-NOT-RUN %s: на полном прогоне кейс не выполнен — "
                        "карантин нечем подтвердить" % cid)
            continue
        verdict, log = ran[cid]
        if verdict == "OK":
            errs.append("QUARANTINE-EXPIRED %s: кейс проходит (OK) — дефект %s исправлен, "
                        "запись из карантина надо снять" % (cid, q["defect"]))
            continue
        if q["symptom"] not in log:
            errs.append("QUARANTINE-SYMPTOM %s: заявленный симптом %r не найден в логе сборки "
                        "— отказ сменил форму, карантин (дефект %s) неактуален"
                        % (cid, q["symptom"], q["defect"]))
    return errs


def table_check(cases: list, retired_by_stem: dict, qby: dict) -> list:
    """Целостность таблицы ДО прогонов: кейс, который не может упасть, кейсом не считается.

    Правила структурные, без чисел из прошлого прогона: сравниваются только
    декларации самой таблицы (`C`) между собой — сколько их заявлено, столько и
    обязано быть выполнено. Порождения (`slug`) не должны сталкиваться: два id с
    одним slug пишут один и тот же crate, и второй кейс молча не выполняется.
    """
    errs = []
    if not cases:
        return ["PROP-TABLE-EMPTY таблица C пуста — матрица не проверяет ничего; "
                "пустое множество кейсов не является успехом (§5 директивы)"]
    seen_id, seen_slug, seen_stem = {}, {}, {}
    for c in cases:
        cid = c["id"]
        if not re.match(r"^[pn][0-9]{2}[a-z]?-[a-z0-9-]+$", cid):
            errs.append("PROP-ID-FORMAT     %s: id вне формы `[pn]NN[-a-z]+` — проза и "
                        "фильтры ссылаются на стебель, а он здесь не читается" % cid)
        if cid in seen_id:
            errs.append("PROP-ID-DUP        %s: одинаковые id в таблице — второй кейс "
                        "перезатирает первый" % cid)
        seen_id[cid] = True
        s = slug(cid)
        if s in seen_slug:
            errs.append("PROP-SLUG-DUP      %s и %s дают один crate `%s`" % (seen_slug[s], cid, s))
        seen_slug[s] = cid
        st = stem(cid)
        if st in seen_stem:
            errs.append("PROP-STEM-DUP      %s и %s: стебель `%s` однозначен быть обязан"
                        % (seen_stem[st], cid, st))
        seen_stem[st] = cid
        if c["expect"] not in ("ok", "err"):
            errs.append("PROP-EXPECT        %s: expect=%r (только ok|err)" % (cid, c["expect"]))
        if c["expect"] == "err" and not c["markers"]:
            errs.append("PROP-NO-MARKER     %s: expect=err без маркера — нельзя отличить "
                        "ожидаемый отказ от побочного, кейс не умеет падать (§5)" % cid)
        if c["expect"] == "ok" and c["markers"]:
            errs.append("PROP-MARKERS-ON-OK %s: маркеры заданы у позитивного кейса — для "
                        "rc==0 они не проверяются никогда, проверка мёртвая" % cid)
        if stem(cid) in retired_by_stem:
            errs.append("PROP-RETIRED-RUNS  %s: id снят (RETIRED), но снова стоит в таблице — "
                        "запись надо снять либо удалить кейс" % cid)
    for q in qby.values():
        if stem(q["id"]) not in seen_stem and q["id"] not in seen_id:
            errs.append("QUARANTINE-UNKNOWN %s: кейса из карантина нет в таблице C" % q["id"])
    for r in RETIRED:
        for field in ("id", "symptom", "reason", "evidence"):
            if not str(r.get(field, "")).strip():
                errs.append("RETIRED-META       %s: поле `%s` пустое — снятие кейса без "
                            "причины и доказательства неотличимо от пропажи"
                            % (r.get("id") or "(без id)", field))
    return errs


def inventory_guard(cases: list, results: list, selected_all: bool) -> list:
    """Сравнение декларированного инвентаря с фактом прогона (§5, §12).

    Это и есть та грань, из-за которой артефакт 28.12 показывал «позитивных
    кейсов: 0» при `VERDICT: PASS`: вердикт считался только по выполненным
    кейсам, а пустой набор выполнений пустым и не выглядел.
    """
    if not selected_all:
        return []                      # выбранка не сертифицируется вообще
    errs = []
    ran = [r[0] for r in results]
    ran_ids = {c["id"] for c in ran}
    decl_ids = {c["id"] for c in cases}
    for c in cases:
        if c["id"] not in ran_ids:
            errs.append("PROP-NOT-RUN       %s (%s, expect=%s): задекларирован, но не выполнен "
                        "— инвентарь схлопнулся или прогон прерван"
                        % (c["id"], c["cat"], c["expect"]))
    for c in ran:
        if c["id"] not in decl_ids:
            errs.append("PROP-GHOST-CASE    %s: выполнен, но не задекларирован" % c["id"])
    if len(ran) < len(cases):
        errs.append("PROP-INVENTORY     выполнено %d из %d задекларированных"
                    % (len(ran), len(cases)))
    decl_pairs, ran_pairs, ok_pairs = {}, {}, {}
    for c in cases:
        decl_pairs[(c["cat"], c["expect"])] = decl_pairs.get((c["cat"], c["expect"]), 0) + 1
    for c, rc, verdict, note, dur, log in results:
        k = (c["cat"], c["expect"])
        ran_pairs[k] = ran_pairs.get(k, 0) + 1
        if verdict == "OK":
            ok_pairs[k] = ok_pairs.get(k, 0) + 1
    for k, n in sorted(decl_pairs.items()):
        got = ran_pairs.get(k, 0)
        if got == 0:
            errs.append("PROP-CATEGORY-EMPTY %s/expect=%s: ни один кейс категории не выполнен — "
                        "пустое множество не является успехом" % k)
        elif got < n:
            errs.append("PROP-CATEGORY-SHRUNK %s/expect=%s: выполнено %d из %d" % (k[0], k[1], got, n))
    for cls in ("ok", "err"):
        declared = sum(v for k, v in decl_pairs.items() if k[1] == cls)
        executed = sum(v for k, v in ran_pairs.items() if k[1] == cls)
        confirmed = sum(v for k, v in ok_pairs.items() if k[1] == cls)
        if declared and executed == 0:
            errs.append("PROP-CLASS-EMPTY   класс expect=%s: задекларировано %d, выполнено 0 — "
                        "прогон не проверяет это направление грамматики" % (cls, declared))
        elif declared and confirmed == 0:
            errs.append("PROP-CLASS-UNCONFIRMED класс expect=%s: выполнено %d, подтверждено 0 — "
                        "успеха в этом направлении нет" % (cls, executed))
    return errs


RANGE_RE = re.compile(r"\b([pn])([0-9]{2})[a-z]?\s*[–—-]\s*[pn]([0-9]{2})\b")
CITE_RE = re.compile(r"\b([pn][0-9]{2}[a-z]?)(?![0-9a-z-])")


def cited_stems(*texts) -> set:
    """Стебли кейсов, названные в прозе: отдельно `p37` и диапазонами `p01–p79`."""
    out = set()
    for t in texts:
        for pre, a, b in RANGE_RE.findall(t):
            for i in range(int(a), int(b) + 1):
                out.add("%s%02d" % (pre, i))
        out.update(CITE_RE.findall(t))
    return out


def prose_check(cases: list, results: list, retired_by_stem: dict, selected_all: bool) -> list:
    """Проза отчёта обязана сходиться с фактом прогона (§12).

    Каждый id, названный в RULES_OK/RULES_NO/RUNTIME_NOTES, обязан существовать
    (в таблице или в RETIRED с доказательством), быть выполненным и подтверждённым.
    Так «Подтверждено: p01–p79» перестаёт быть утверждением на слово: 28.12 этот
    абзац жил в отчёте, где не побежал ни один позитивный кейс.
    """
    errs = []
    if not selected_all:
        return errs
    by_stem = {stem(c["id"]): c for c in cases}
    verdict = {r[0]["id"]: r[2] for r in results}
    all_text = "\n".join(RULES_OK + RULES_NO + RUNTIME_NOTES)
    for st in sorted(cited_stems(all_text)):
        if st in retired_by_stem:
            continue
        c = by_stem.get(st)
        if c is None:
            errs.append("PROP-CITE-UNKNOWN  %s: проза ссылается на кейс, которого нет ни в C, "
                        "ни в RETIRED — свойство удалено без записи или id опечатка" % st)
            continue
        if c["id"] not in verdict:
            errs.append("PROP-CITE-NOT-RUN  %s: процитирован в выводах, но не выполнен" % c["id"])
        elif verdict[c["id"]] != "OK":
            errs.append("PROP-CITE-UNCONFIRMED %s: процитирован в выводах как подтверждение, "
                        "но вердикт %s" % (c["id"], verdict[c["id"]]))
    pos_ok = [c for c in cases if c["expect"] == "ok" and verdict.get(c["id"]) == "OK"]
    if RULES_OK and not pos_ok:
        errs.append("PROP-RULES-NO-POSITIVE RULES_OK описывает разрешения, но ни один "
                    "позитивный кейс не подтверждён сборкой")
    return errs


def quarantine_meta_check(by: dict, retired: dict) -> list:
    """Пересечение карантина и снятия: снятый кейс не может «ждать» подтверждения."""
    errs = []
    for cid in sorted(by):
        if stem(cid) in retired:
            errs.append("QUARANTINE-RETIRED %s: кейс одновременно в карантине и в RETIRED — "
                        "опредитесь, он живой или снятый" % cid)
    return errs


def verdict_lines(results, qby, qerrs, selected_all, guards=()):
    """Машинный вердикт матрицы: (ok, строки отказа, счётчики).

    Прежний `main()` заканчивался безусловным `return 0` (строка 648 до правки),
    поэтому 138 прогонных кейсов не могли уронить сборку никогда: «гейт PASS» не
    значил ничего. Теперь не-OK вердикт = отказ гейта.

    Дополнительно учитывается структурная часть (`guards`: инвентарь, кворум
    категорий, проза, окружение) и то, что выбранка не сертифицирует прогон:
    строка `PROP-QUARANTINE-SKIP` раньше печаталась, но в `ok` не входила —
    partial-прогон оставался «зелёным».
    """
    unexpected = []
    for c, rc, verdict, note, dur, log in results:
        if verdict == "OK":
            continue
        if c["id"] in qby:
            continue
        if verdict == "ФОН":
            unexpected.append((c, verdict, "прогон прерван: не собирается сама библиотека — "
                                           "матрица неинформативна, успех не доказан"))
        else:
            unexpected.append((c, verdict, note))
    counts = dict(cases=len(results),
                  declared=len(C),
                  ok=sum(1 for r in results if r[2] == "OK"),
                  unconfirmed=sum(1 for r in results if r[2] == "НЕ ПОДТВЕРЖДЁН"),
                  background=sum(1 for r in results if r[2] == "ФОН"),
                  quarantined=len(qby),
                  unexpected=len(unexpected))
    lines = []
    for c, verdict, note in unexpected:
        lines.append("PROP-UNEXPECTED    %s (%s, expect=%s): %s — %s"
                     % (c["id"], c["cat"], c["expect"], verdict, note[:220]))
    lines += list(guards)
    lines += qerrs
    if qby and not selected_all:
        lines.append("PROP-QUARANTINE-SKIP выбранка --only: карантин (%s) не проверен "
                     "полностью — на полном прогоне это отказ"
                     % ", ".join(sorted(qby)))
    # Выбранка не сертифицирует гейт: она не знает про всё, что не запускалось.
    ok = bool(selected_all) and not unexpected and not qerrs and not guards
    return ok, lines, counts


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
    env = dict(BUILD_ENV if BUILD_ENV else os_environ())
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


# Окружение сборки зондов: задаётся в main() один раз (тот же контракт, что у
# battery.py:84-92 и gates.py:47-70). Пустой dict = os.environ как есть.
BUILD_ENV: dict = {}


def kernel_build_env() -> tuple[dict, tuple | None, list]:
    """Каталог образа ядра в PATH + FORMA_KERNEL_* — как у остальных гейтов.

    Зонды матрицы только компилируются (lib-crate не линкуется), но сборка без
    разрешённого ядра — это другой контур: forma-sys/build.rs при пустом
    `FORMA_KERNEL_DIR` печатает warning и НЕ выдаёт link-флагов
    (rust/forma-sys/build.rs:86-92), т.е. артефакт матрицы описывал бы не тот
    конфигурационный набор, что проверяется в CI. Поэтому отсутствие ядра —
    отказ прогона, а не тихий пропуск. `candidates()` (в отличие от `resolve()`)
    не завершает процесс: отказ обязан быть в вердиктном артефакте, а не в
    stderr до его записи.
    """
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import kernel  # noqa: E402  (соседний модуль инструментов гейтов)
    e = dict(os_environ())
    e["PYTHONIOENCODING"] = "utf-8"
    dirs, libs = kernel.candidates()
    found = None
    for d in dirs:
        for l in libs:
            if os.path.exists(os.path.join(d, kernel.image_name(l))):
                found = (d, l)
                break
        if found:
            break
    errs = []
    if found:
        key = next((k for k in e if k.upper() == "PATH"), "PATH")
        if os.name == "nt":
            e[key] = found[0] + os.pathsep + e.get(key, "")
        e.setdefault("FORMA_KERNEL_DIR", fwd(found[0]))
        e.setdefault("FORMA_KERNEL_LIB", found[1])
        e.setdefault("FORMA_FONTS_DIR", fwd(ROOT / "fonts"))
    else:
        errs.append("PROP-KERNEL-UNRESOLVED образ ядра не найден (искали %s в %s) — "
                    "соберите ядро или задайте FORMA_KERNEL_DIR; без него forma-sys "
                    "линкуется в другом контуре, и матрица описывает не ту сборку"
                    % (", ".join(kernel.image_name(l) for l in libs),
                       ", ".join(fwd(d) for d in dirs)))
    return e, found, errs


def unrelated_failure(log: str) -> str:
    """Признак постороннего отказа сборки (не грамматики зонда) — или пустая строка."""
    t = norm_text(log)
    for sig in UNRELATED_SIG:
        if sig in t:
            return sig
    return ""


def probe_compiled(case: dict, log: str) -> bool:
    """Cargo обязан написать `Compiling probe-<slug>`: без этого строчки зонд не
    собирался вообще (кэш, пропуск, битая обёртка) — подтверждать нечего."""
    return ("Compiling " + slug(case["id"])) in norm_text(log)


# Span зонда: cargo печатает его относительным путём (`--> src\lib.rs:5:14`), а
# чужую диагностику — абсолютным (`--> …/rust/forma/src/value.rs:477:1`). После
# нормализации разделителя достаточно префикса `src/`, но требуются пробелы
# после стрелки: они отличают span от упоминания файла в тексте сообщения.
PROBE_SPAN = re.compile(r"-->\s+src/lib\.rs")


def probe_error_blocks(log: str) -> list:
    """Блоки `error…` cargo-лога, указывающие на исходник самого зонда.

    Маркер, найденный только в чужом блоке (слой не собрался, зависимости
    не разрешились), кейсу не засчитывается: иначе побочный отказ выглядит
    как подтверждённое свойство грамматики.
    """
    blocks = re.split(r"\n(?=error(?:\[E[0-9]+\])?: )", norm_text(log))
    return [b for b in blocks if PROBE_SPAN.search(b)]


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
    """-> (вердикт, примечание)

    Усилено против ложного «успеха»: сначала отсекаются посторонние причины
    (не собирается слой, нет ядра, сеть/тулчейн) и случай, когда зонд вообще не
    компилировался, а уже потом сравнивается ожидание с фактом. Для `expect=err`
    маркер ищется не по всему логу, а в блоках ошибок, указывающих на `src/lib.rs`
    зонда, — иначе отказ соседнего crate выглядел бы подтверждённым свойством.
    """
    if rc != 0 and background_failure(log):
        return "ФОН", "не собирается сама библиотека (параллельная правка forma-macros) — кейс не информативен"
    # Проверка не привязана к rc: FormaWindow-зависимый зонд собирается и с rc=0,
    # но лог с «FORMA_KERNEL_DIR не задан» описывает не тот контур сборки, что CI.
    sig = unrelated_failure(log)
    if sig:
        return "ФОН", f"посторонняя причина сборки ({sig!r}) — окружение/тулчейн, а не грамматика зонда"
    if not probe_compiled(case, log):
        return "ФОН", "cargo не пишет `Compiling probe-…` — зонд не компилировался, подтверждать нечего"
    if case["expect"] == "ok":
        if rc == 0:
            return "OK", ""
        return "НЕ ПОДТВЕРЖДЁН", f"ожидалась сборка, получили: {first_error_lines(log) or log.strip()[:200]}"
    if rc == 0:
        return "НЕ ПОДТВЕРЖДЁН", "ожидалось отклонение, но код собрался (дыра грамматики)"
    if not case["markers"]:
        return "НЕ ПОДТВЕРЖДЁН", "маркер не задан — нельзя отличить ожидаемую ошибку от побочной"
    blocks = probe_error_blocks(log)
    if not blocks:
        return "НЕ ПОДТВЕРЖДЁН", ("сборка упала, но ни один блок `error` не указывает на "
                                  "src/lib.rs зонда — диагноз относится не к кейсу; факт: "
                                  f"{first_error_lines(log) or log.strip()[:200]}")
    missing = [m for m in case["markers"] if not any(m in b for b in blocks)]
    if missing:
        return "НЕ ПОДТВЕРЖДЁН", (
            f"сборка упала, но ожидаемого маркера нет в диагностике зонда (не {missing}); факт: "
            f"{first_error_lines(log) or log.strip()[:200]}")
    return "OK", ""


def write_artifact(path: Path, lines: list) -> None:
    """Артефакт всегда с LF: на Windows `write_text` переводит `\\n` в CRLF, и файл
    перестаёт совпадать побайтно между платформами CI (§8 детерминизм)."""
    with open(str(path), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def prune_probes(declared: set, keep: bool) -> list:
    """Снятые кейсы не должны оставлять живой зонд в rust/probes.

    Каталог вне Git, но пропущенный зонд — это тот самый молча исчезнувший кейс:
    он продолжает собираться руками, числиться в дереве и не попадает ни в одну
    таблицу. Полный прогон сносит всё, чего нет в таблице (список — в лог).
    """
    if keep or not PROBES.is_dir():
        return []
    removed = []
    for d in sorted(PROBES.iterdir()):
        if d.is_dir() and d.name not in declared:
            shutil.rmtree(str(d), ignore_errors=True)
            if not d.exists():
                removed.append(d.name)
    return removed


def verdict_selfcheck(path: Path, vword: str, rc: int, n_results: int) -> list:
    """Артефакт перечитывается против кода возврата (§12: не объявлять успех без факта)."""
    errs = []
    try:
        txt = open(str(path), encoding="utf-8").read()
    except OSError as e:
        return ["PROP-VERDICT-RC    вердиктный файл %s не читается: %s" % (path.name, e)]
    tail = [l for l in txt.splitlines() if l.startswith("VERDICT:")]
    if (rc == 0) != (vword == "PASS"):
        errs.append("PROP-VERDICT-RC    вердикт %r не согласуется с кодом возврата %d: "
                    "PASS объявляется только при rc=0, иначе gates.py читает зелёный "
                    "артефакт там, где прогон упал" % (vword, rc))
    if len(tail) != 1:
        errs.append("PROP-VERDICT-FORMAT вердиктный файл содержит %d строк `VERDICT:` "
                    "(ожидается ровно одна) — артефакт не машиночитаем" % len(tail))
    elif tail[0] != "VERDICT: " + vword:
        errs.append("PROP-VERDICT-RC    файл говорит %r, прогон возвращает rc=%d (%s)"
                    % (tail[0], rc, vword))
    rows = len([l for l in txt.splitlines() if l.startswith("CASE\t")])
    if rows != n_results:
        errs.append("PROP-VERDICT-ROWS  строк CASE: %d, выполненных кейсов: %d — инвентарь "
                    "артефакта расходится с прогоном" % (rows, n_results))
    return errs


def main() -> int:
    global RUST, PROBES, TARGET, BUILD_ENV
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="фильтр по префиксу id или категории "
                                              "(выбранка: артефакты в *.subset.*, вердикт "
                                              "PARTIAL, rc=1 — гейт она не сертифицирует)")
    ap.add_argument("--timeout", type=int, default=420, help="сек на сборку")
    ap.add_argument("--keep", action="store_true",
                    help="не пересоздавать каталоги кейсов и не сносить зонды снятых кейсов")
    ap.add_argument("--rust", default=str(RUST),
                    help="rust-дерево с crate'ами forma/forma-macros (для проверок на копии)")
    ap.add_argument("--no-stamp", action="store_true",
                    help="не писать время прогона в сырой лог (побайтная сверка артефактов)")
    args = ap.parse_args()

    RUST = Path(os.path.abspath(args.rust))
    PROBES = RUST / "probes"
    TARGET = RUST / "target-prop"

    sel = [c for c in C
           if not args.only or c["id"].startswith(args.only) or args.only.lower() in c["cat"].lower()]
    selected_all = not args.only
    if not selected_all:
        OUT.update(log="PROP-MATRIX.subset.log", md="PROP-MATRIX.subset.md",
                   verdict="PROP-MATRIX.subset.verdict")

    BUILD_ENV, kernel_found, kerrs = kernel_build_env()
    guards = list(kerrs)

    PROBES.mkdir(parents=True, exist_ok=True)
    TARGET.mkdir(parents=True, exist_ok=True)
    pruned = prune_probes({c["id"] for c in C}, args.keep)

    qby, qerrs = quarantine_index()
    cases_by_id = {c["id"]: c for c in C}
    retired_by_stem = {stem(r["id"]): r for r in RETIRED}
    # Структура таблицы проверяется до единственной сборки: битый инвентарь
    # должен быть виден как отказ, а не как «мало кейсов прошло».
    guards += table_check(C, retired_by_stem, qby)
    guards += quarantine_meta_check(qby, retired_by_stem)
    if not sel:
        guards.append("PROP-EMPTY-SELECTION фильтр --only=%r не зацепил ни одного кейса — "
                      "прогон с пустым множеством случаев не является успехом" % args.only)

    results = []
    stamp = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    raw = ["# PROP-MATRIX raw log  %s" % ("(нет штампа: --no-stamp)" if args.no_stamp else stamp),
           "# ЕДИНСТВЕННАЯ недетерминированная строка сырого лога — первая (штамп времени);"
           " для побайтной сверки запускайте --no-stamp."
           " Детерминированные артефакты: %s, %s." % (OUT["md"], OUT["verdict"]),
           f"библиотека на момент прогона: {lib_stamp()}",
           f"cargo_target_dir = {TARGET}",
           "ядро: %s" % (f"{fwd(kernel_found[0])} ({kernel_found[1]})" if kernel_found
                         else "НЕ РАЗРЕШЕНО — см. PROP-KERNEL-UNRESOLVED в вердикте"),
           "режим: %s" % ("полный прогон" if selected_all else "ВЫБРАНКА --only=%s" % args.only),
           f"случаев = {len(sel)} из {len(C)}",
           "зондов снесено (снятые кейсы): %d%s" % (
               len(pruned), (": " + ", ".join(pruned)) if pruned else ""), ""]
    # Неразрешённое ядро: гнать 135 сборок в заведомо другом контуре бессмысленно,
    # отказ объявляется сразу (иначе артефакт описал бы не ту сборку, что CI).
    if kerrs:
        sel = []
    for c in sel:
        d = prepare(c)
        rc, log, dur = run_build(d, args.timeout)
        verdict, note = judge(c, rc, log)
        results.append((c, rc, verdict, note, dur, log))
        raw.append("=" * 78)
        raw.append(f"[{c['id']}] cat={c['cat']} expect={c['expect']} "
                   f"markers={c['markers']} -> rc={rc} {verdict} ({dur:.1f}s)")
        raw.append(f"--- src/lib.rs ---\n{build_lib(c)}")
        body = log if len(log) < 20000 else log[:12000] + "\n... [усечено] ...\n" + log[-4000:]
        raw.append(f"--- cargo output ---\n{body.strip()}")
        raw.append("")
        if verdict == "ФОН":
            # Срыв прогона обязан быть виден в артефакте, а не только на stdout:
            # без этого «ФОН» невозможно разобрать после того, как терминал закрыли.
            print(f"!! {c['id']}: прогон прерван — {note or 'библиотека не собирается'}; "
                  "если причина в параллельной правке forma-macros, дождитесь её конца")
            break
        print(f"{c['id']:<28} {c['expect']:<4} {verdict:<16} {dur:5.1f}s  {note[:90]}")

    ran = {r[0]["id"]: (r[2], r[5]) for r in results}
    qerrs += quarantine_check(qby, cases_by_id, ran, selected_all)
    # Якобы успешная сборка без линковки с ядром — отдельная, явная строка отказа:
    # судя по артефакту 28.12 этот warning в логе был и никого не остановил.
    nolink = [r[0]["id"] for r in results
              if "FORMA_KERNEL_DIR не задан" in norm_text(r[5])]
    if nolink:
        guards.append("PROP-NO-KERNEL-LINK    %s: forma-sys рапортует «FORMA_KERNEL_DIR не задан"
                      " — линковка с FormaGUI пропущена» (rust/forma-sys/build.rs:86-92): зонды "
                      "шли в контур без ядра, вердикт по ним не доказывает ничего"
                      % ", ".join(nolink[:6]))
    # Сравнение деклараций с фактом — после прогона, до вердикта. При отказе
    # окружения не считается: ничего не выполнялось намеренно, и 135 строк
    # PROP-NOT-RUN только заглушили бы настоящую причину.
    if not kerrs:
        guards += inventory_guard(sel, results, selected_all)
        guards += prose_check(C, results, retired_by_stem, selected_all)
    ok, vlines, counts = verdict_lines(results, qby, qerrs, selected_all, guards)
    vword = "PASS" if ok else ("PARTIAL" if not selected_all else "FAIL")

    AUDIT.mkdir(parents=True, exist_ok=True)
    write_artifact(AUDIT / OUT["log"], raw)
    write_md(results, counts, ok, vword)
    write_verdict(results, qby, ok, counts, vlines, vword)
    # Вердикт обязан совпадать с кодом возврата: файл перечитывается фактически.
    rc = 0 if ok else 1
    sc = verdict_selfcheck(AUDIT / OUT["verdict"], vword, rc, len(results))
    if sc:
        # Артефакт и код возврата расходятся — приоритет у отказа, файл переписывается.
        rc = 1
        vlines += sc
        write_verdict(results, qby, False, counts, vlines, "FAIL")

    print(f"\nИТОГО: кейсов {counts['cases']} из {counts['declared']} задекларированных, "
          f"подтверждено {counts['ok']}, неподтверждено {counts['unconfirmed']}, "
          f"фон {counts['background']}, в карантине {counts['quarantined']}, "
          f"вне ожидания {counts['unexpected']}; снесено зондов: {len(pruned)}; "
          f"лог: {AUDIT / OUT['log']}")
    for l in vlines:
        print("  " + l)
    print("VERDICT: %s" % vword)
    # Отказ обязателен: до правки main() возвращал 0 безусловно, и 138 кейсов не
    # могли уронить сборку ни при каком расхождении факта с ожиданием.
    return rc


def write_verdict(results, qby, ok, counts, vlines, vword=None) -> None:
    """Детерминированный артефакт вердикта: без времени, без длительностей, без rc.

    Позволяет сверять прогоны побайтно и отделяет «матрица пройдена» от «матрица
    пройдена на другой ревизии библиотеки» (штамп ревизии — в .md и сыром логе).

    Строка `declared=` пишется рядом с `cases=` по той же причине, по которой этот
    гейт вообще переписывался: из `cases=8 ok=8` нельзя понять, что задекларировано
    кейсов в двадцать раз больше. `vword` задаётся вызывающим кодом и обязан
    совпадать с кодом возврата (проверяется `verdict_selfcheck`).
    """
    if vword is None:
        vword = "PASS" if ok else "FAIL"
    out = ["PROP-MATRIX verdict",
           "declared=%d cases=%d ok=%d unconfirmed=%d background=%d quarantined=%d "
           "unexpected=%d"
           % (counts.get("declared", counts["cases"]), counts["cases"], counts["ok"],
              counts["unconfirmed"], counts["background"], counts["quarantined"],
              counts["unexpected"])]
    out += ["FAILURE " + l for l in vlines]
    for c, rc, verdict, note, dur, log in results:
        out.append("CASE\t%s\t%s\t%s\t%s" % (c["id"], c["expect"],
                                             VERDICT_ASCII.get(verdict, "UNKNOWN"),
                                             "quarantined" if c["id"] in qby else "-"))
    out.append("VERDICT: %s" % vword)
    write_artifact(AUDIT / OUT["verdict"], out)


def write_md(results, counts, ok, vword=None) -> None:
    if vword is None:
        vword = "PASS" if ok else "FAIL"
    declared = counts.get("declared", len(C))
    pos_all = [c for c in C if c["expect"] == "ok"]
    pos = [r for r in results if r[0]["expect"] == "ok"]
    neg = [r for r in results if r[0]["expect"] == "err"]
    ok_pos = sum(1 for r in pos if r[2] == "OK")
    ok_neg = sum(1 for r in neg if r[2] == "OK")
    unconf = [r for r in results if r[2] != "OK"]
    qby = {q["id"]: q for q in QUARANTINE}
    free = [r for r in unconf if r[0]["id"] not in qby]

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
           f"- задекларировано кейсов: **{declared}**, выполнено в этом прогоне: "
           f"**{len(results)}** ({'полный прогон' if len(results) == declared else 'ВЫБРАНКА — гейт не сертифицирован'})",
           f"- позитивных кейсов: {len(pos)} из {len(pos_all)} задекларированных, "
           f"подтверждено сборкой: **{ok_pos}**",
           f"- негативных кейсов: {len(neg)} из {len(C) - len(pos_all)} задекларированных, "
           f"подтверждено ожидаемой ошибкой: **{ok_neg}** "
           f"(из них диагнозом `ui!`: {sum(1 for r in neg if r[2] == 'OK' and diag_src(r[0]) == 'ui!')}, "
           f"остальные — диагностикой rustc)",
           f"- неподтверждённых (падение по другой причине / код собрался вопреки "
           f"ожиданию / не собрался вопреки ожиданию / фон): **{len(unconf)}**, "
           f"из них снято в карантин: **{len(unconf) - len(free)}**",
           f"- отказов вне карантина: **{len(free)}**",
           f"- снято из таблицы как утратившее свойство: **{len(RETIRED)}** "
           f"({', '.join('`%s`' % r['id'] for r in RETIRED) if RETIRED else 'нет'})",
           f"- **VERDICT: {vword}** (машинная копия — "
           f"`{aud_rel()}/{OUT['verdict']}`; код возврата прогона = этому вердикту)",
           "",
           "Легенда: `OK` — факт совпал с ожиданием, и в stderr найден именно тот маркер, который "
           "заявлен **в диагностике, указывающей на `src/lib.rs` самого зонда** (иначе кейс "
           "считался бы побочным); `НЕ ПОДТВЕРЖДЁН` — случай не доказан, причина в последней "
           "графе; `ФОН` — не собиралась сама библиотека или прогон прерван по посторонней причине.",
           "",
           "| id | категория | фрагмент | ожидание | вердикт | маркер ошибки | диагноз | комментарий |",
           "|---|---|---|---|---|---|---|---|"]
    def code_span(mk: str) -> str:
        # маркеры сами содержат ` (цитаты макроса) — нужен двойной фенс, иначе таблица ломается
        return f"`` {mk} ``" if "`" in mk else f"`{mk}`"

    for c, rc, verdict, note, dur, log in results:
        mk = ", ".join(code_span(m) for m in c["markers"]) or "—"
        frag = esc(c["frag"])
        q = qby.get(c["id"])
        vd = "OK" if verdict == "OK" else ("⚠️ " + verdict + ("" if not q else " (карантин)"))
        out.append(f"| `{c['id']}` | {c['cat']} | {code_span(frag)} | "
                   f"{'соберётся' if c['expect'] == 'ok' else 'отклонение'} | "
                   f"{vd} | {mk} | "
                   f"{diag_src(c)} | "
                   f"{esc(c['note'])}{(' — ' + esc(note)) if note else ''} |")
    out += ["", "## Вывод: разрешённая грамматика выражений", "",
            "Подтверждено фактическими сборками:", ""]
    for i, rule in enumerate(RULES_OK, 1):
        out.append(f"{i}. {rule}")
    out += ["", "### Неподтверждённые случаи", ""]
    if not unconf:
        out.append("(нет: каждый кейс либо собрался, либо упал с заявленным маркером)")
    for c, rc, verdict, note, dur, log in unconf:
        tag = " — КАРАНТИН" if c["id"] in qby else ""
        out.append(f"- `{c['id']}` ({c['cat']}): {verdict}{tag} — {note or c['note']}")
    out += ["", "### Карантин ожидаемых отказов (машинно проверяется)", ""]
    if not QUARANTINE:
        out.append("(пусто: ни одного задокументированного дефекта SDK в карантине нет)")
    out.append("| дефект | кейс | симптом в логе | причина | где лежит |")
    out.append("|---|---|---|---|---|")
    for q in QUARANTINE:
        out.append("| `%s` | `%s` | %s | %s | %s |"
                   % (q["defect"], q["id"], code_span(q["symptom"]),
                      esc(q["reason"]), esc(q["evidence"])))
    out += ["", "Карантин не является оправданием: если кейс пройдёт (`OK`) или заявленный "
                "симптом перестанет появляться в логе, прогон падает с "
                "`QUARANTINE-EXPIRED`/`QUARANTINE-SYMPTOM`.", ""]
    out += ["", "### Снятые кейсы (свойство больше не существует)", ""]
    if not RETIRED:
        out.append("(пусто: из таблицы не снято ничего)")
    out.append("| кейс | прежний диагноз | почему свойства больше нет | доказательство удаления |")
    out.append("|---|---|---|---|")
    for r in RETIRED:
        out.append("| `%s` | %s | %s | %s |"
                   % (r["id"], code_span(r["symptom"]), esc(r["reason"]), esc(r["evidence"])))
    out += ["", "Снятие кейса — не исчезновение: `RETIRED-META` валит прогон на пустой "
                "причине, `PROP-RETIRED-RUNS` — на возврате снятого id в таблицу, а ссылка "
                "прозы на снятый id разрешена только здесь (§5, §12).", ""]
    out += ["", "### Наблюдения по ходу прогонов", ""]
    for note in RUNTIME_NOTES:
        out.append(f"- {note}")
    out += ["", "### Не подтверждается / ограничения грамматики", ""]
    for rule in RULES_NO:
        out.append(f"- {rule}")
    write_artifact(AUDIT / OUT["md"], out)


RULES_OK: list[str] = [
    "**Значение свойства = сырой поток токенов, переносимый в вызов сеттера.** "
    "`ui!` не разбирает выражения: `prop: expr` понижается в `.prop(expr)` посимвольно "
    "(`chain()` в forma-macros/src/lib.rs). Разрешено всё, что синтаксически может быть "
    "аргументом вызова и что принимает тип сеттера. Подтверждено позитивными кейсами "
    "p01–p65, p68–p69, p71–p72, p74–p81 (кейс p52b — блок с побочным эффектом); из того "
    "же диапазона p66, p67, p70, p73 собраны как ОТКАЗЫ и подтверждают правила про "
    "удалённые корни и обязательные `[props]` ниже.",
    "**Единственные разделители верхнего уровня внутри `[ ]` — запятая (между свойствами) "
    "и первое «одиночное» `:` (между именем и значением).** Запятые и двоеточия внутри "
    "`( ) { } [ ]` безопасны: `FormaColor::rgb(1, 2, 3).unwrap()`, `[40, 120, 255]`, "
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
    "замыкания, как аргумент вызова, в `let`/`return`. Корневые сущности окна/панели/спутника "
    "из `ui!` **удалены**: макрос понижает только содержимое, а создаются они императивно — "
    "`FormaWindowConfig { .. }.create()` (C `forma_window_create`, "
    "src/includes/forma/forma_window.h:108), `window.ui_popup(..)`, `window.ui_floatwin(..)`. "
    "Отказ корней подтверждают p66, p67, n50, n55; живые контексты — p31, p63–p65.",
    "**Структурная свобода грамматики подтверждена:** внешний делимитер произволен (`ui! { }`, "
    "`ui! [ ]`, `ui!( )`), trailing comma разрешён, пустые `[]`/`{}` допустимы, комментарии "
    "игнорируются, глубина вложенности не ограничена (подтверждено 7). (p68, p69, p71, p72, "
    "p74–p79, p80) Свободы, которых больше НЕТ: скобки `[props]` обязательны сразу после имени "
    "узла (p70 — отказ), порядок `[свойства]` → `{дети}` зафиксирован (p73 — отказ).",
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
    "узла», «лишний токен после», «после имени ожидается `[props]`», «без `[props]` — скобки "
    "обязательны», «корень FormaWindow/FormaPopup/FormaFloatWin удалён», «ui! требует узел "
    "содержимого», «неизвестная корневая сущность», «не понижается», «указано дважды». "
    "Диагнозов «требует ровно один корневой контейнер» и «требует свойство window:» в "
    "текущей ревизии макроса достичь нечем — вместе с корнями удалены и эти ветки "
    "(кейсы n46/n47/n48 из таблицы сняты).",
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
    "**Вложенный `ui!` в списке детей не работает** (`n18`): `FuiBox[] { ui! { .. } }` в текущей "
    "ревизии разбирается макросом, а отказ рождает rustc на типе — E0277 «the trait bound "
    "`forma::Tree: Node` is not satisfied» (раньше был структурный «лишний токен после `ui`»). "
    "Дыры нет, диагностики стала хуже. Обход — хелпер-функция, возвращающая `Tree` (или `Tree::add`).",
    "**Путь `forma::` захардкожен в генерируемом коде** (`n28`): dependency, переименованный в "
    "`fm = { path = \"../../forma\", package = \"forma\" }`, ломает раскрытие (E0433 на `forma`).",
    "**Контексты сборки не констны** (`n25`–`n27`): в `const`/`static`/`const fn` макрос не годится, "
    "поскольку билдеры `Fui*::new()` и `.padding()` — обычные fn (E0015).",
    "**Несовместимость подтверждается только типом сеттера, а привязки к свойству нет** (`n43`, "
    "`n57`): несколько несовместимых значений в одном узле rustc показывает за один прогон "
    "(E0277; отдельного E0308 в текущей ревизии нет — сеттеры метрик и цвета объявлены как "
    "`impl Into<..>`, поэтому оба несовместимых значения дают неудовлетворённый трейт-бинд), "
    "но span указывает на весь вызов `ui! {...}`, и в диагностики стоит `note: this error originates "
    "in the macro `ui`` — на конкретное свойство не указывает ничего.",
    "**Интерполяция в строковом литерале не работает и не предупреждает** (`p81`): "
    "`text: \"count {n}\"` собирается в `{n}` как обычные символы (edition 2021); интерполяция "
    "требуется через `format!`.",
    "**Форма `FormaFloatWin` как корень из `ui!` удалена** (`n50`) — вместе с окном и панелью: "
    "спутник создаётся `window.ui_floatwin(FormaFloatWinConfig { .. }, ui! { … })`, понизить её "
    "как выражение больше нельзя ни на каком входе.",
]


if __name__ == "__main__":
    sys.exit(main())
