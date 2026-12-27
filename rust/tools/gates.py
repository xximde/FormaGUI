#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gates.py — единый конвейер воспроизводимых гейтов Rust SDK.

Порядок фиксирован: сначала генерация (она же — источник истины для зеркал),
затем карта «C-имя → safe-слой» (её читает покрытие), потом сравнение C- и
Rust-представления и анализ публичной поверхности. Каждый шаг обязан вернуть 0;
сводка и полный лог пишутся в `build/rust-gates/GATES.log`.

Гейты детерминированные: никакой зависимости от наносекунд, загрузки хоста или
порядка обхода файловой системы. Пороговые (временные) проверки живут в
`rust/forma/tests` и запускаются `battery.py`, а не здесь.

Запуск из корня репозитория:
    python rust/tools/gates.py            # статические гейты
    python rust/tools/gates.py --prop     # добавить матрицу свойств (долго)

Перед запуском ядро должно быть собрано, а каталог с образом передан через
FORMA_KERNEL_DIR (или лежать в build/<preset>[/tests]) — иначе `cargo run` на
шаге дампа ABI не слинкуется.
"""
import argparse
import io
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.dirname(HERE)
REPO = os.path.dirname(RUST)
GATES = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, "build", "rust-gates")
STEPS = os.path.join(GATES, "steps")
PY = sys.executable
EXE = ".exe" if os.name == "nt" else ""

# Консоль Windows в cp1251/cp866 не печатает кириллицу из логов генераторов:
# поток переключается на UTF-8 с заменой, чтобы шаг падал на своём rc, а не на
# выводе сводки. Дочерним python-процессам передаётся тот же режим.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")
CHILD_ENV = {**os.environ, "PYTHONIOENCODING": "utf-8"}

# Отслеживаемые порождения генераторов: если после прогона они отличаются от
# состояния в git, значит зеркала в репозитории разошлись с заголовками ядра.
GENERATED = [
    "rust/forma-sys/src/bindings.rs",
    "rust/forma/src/gen_cfg.rs",
    "rust/forma/src/gen_create.rs",
    "rust/forma/src/gen_enums.rs",
    "rust/forma/src/gen_get.rs",
    "rust/forma/src/gen_nodes.rs",
    "rust/forma/src/gen_widgets.rs",
    "rust/tools/abi_probe.c",
    "rust/forma-sys/examples/abi_dump.rs",
]


def run(name, cmd, cwd=REPO, dump=None):
    """Шаг = subprocess с отдельным логом; rc!=0 помечается в сводке.

    `dump` — путь, куда перекладывается stdout шага (артефакт для следующего
    шага). Захват обязан быть здесь: `abi_dump.rs` печатает дамп в stdout, а
    этот лог пишет stdout только в лог шага, поэтому на чистой копии репо
    `abi_rust.txt` не появлялся и `abi-diff` падал на обеих платформах
    (CI 27.12, run 140780640295) при зелёном `abi-dump`.
    """
    print("=== %s: %s" % (name, " ".join(cmd)), flush=True)
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True,
                       encoding="utf-8", errors="replace", env=CHILD_ENV)
    # Каталог шагов отдельно: в Windows регистр имени файла не значим, и
    # `safe-map.txt` затёр бы артефакт `SAFE-MAP.txt`, который читает coverage.py.
    log = os.path.join(STEPS, name + ".txt")
    io.open(log, "w", encoding="utf-8", newline="\n").write(
        "$ %s\nrc=%s\n--- stdout ---\n%s\n--- stderr ---\n%s\n"
        % (" ".join(cmd), p.returncode, p.stdout or "", p.stderr or ""))
    tail = [l for l in ((p.stdout or "") + (p.stderr or "")).splitlines() if l.strip()]
    for l in tail[-6:]:
        print("    | " + l)
    if p.returncode != 0:
        return False, "\n".join(tail[-3:])
    if dump is not None:
        # Пустой stdout = отсутствующий, а не «пустой» дамп: следующему шагу
        # нужен провал здесь, а не сравнение с пустотой.
        if not (p.stdout or "").strip():
            return False, "дамп пуст: stdout не содержит строк (%s)" % os.path.basename(dump)
        io.open(dump, "w", encoding="utf-8", newline="\n").write(p.stdout)
    return True, "\n".join(tail[-3:])


def dump_c_side():
    """abi_probe.c — чистые sizeof/offsetof по заголовкам, линковка не нужна."""
    src = os.path.join(HERE, "abi_probe.c")
    exe = os.path.join(GATES, "abi_probe" + EXE)
    cc = os.environ.get("CC") or ("gcc" if os.name == "nt" else "cc")
    ok, note = run("abi-probe-build", [cc, "-std=c11", "-Wall", src, "-o", exe,
                                        "-I", os.path.join(REPO, "src", "includes")])
    if not ok:
        return False, note
    io.open(os.path.join(GATES, "abi_c.txt"), "w", encoding="utf-8",
            newline="\n").write(subprocess.run([exe], capture_output=True,
                                               text=True, encoding="utf-8", env=CHILD_ENV).stdout)
    return True, "дамп C записан"


def diff_against_git():
    """Гейт «поколения совпадают с деревом». Вне git и для неотслеживаемых
    файлов сравнение невозможно — это помечается пропуском, а не успехом."""
    tracked = subprocess.run(["git", "ls-files", "--", *GENERATED], cwd=REPO,
                             capture_output=True, text=True)
    if tracked.returncode != 0:
        return None, "git недоступен — сравнение пропущено"
    names = [f for f in tracked.stdout.split() if f]
    if not names:
        return None, "покождения ещё не отслеживаются git — сравнение пропущено"
    d = subprocess.run(["git", "diff", "--name-only", "--", *names], cwd=REPO,
                       capture_output=True, text=True)
    changed = [f for f in d.stdout.split() if f]
    if changed:
        # В заметке — только отличающиеся поколения. Прежний вывод перечислял
        # весь список GENERATED (9 файлов), из-за чего в отчёт попадали файлы,
        # которые регенерация не трогала, и причина искалась не в том месте.
        return False, "изменения после регенерации: %s" % ", ".join(changed)
    return True, "совпадают (%d файлов)" % len(names)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--prop", action="store_true",
                    help="прогнать матрицу свойств (компилирует сотни кейсов)")
    a = ap.parse_args()
    os.makedirs(GATES, exist_ok=True)
    os.makedirs(STEPS, exist_ok=True)

    steps = [
        ("sysgen", [PY, os.path.join(HERE, "sysgen.py")]),
        ("abigen", [PY, os.path.join(HERE, "abigen.py")]),
        ("safegen", [PY, os.path.join(HERE, "safegen.py")]),
        # `safe-map` ДО `coverage`: колонка safe_layer читается из её файла, и в
        # обратном порядке отчётcoverage меряет былое состояние, а не это.
        ("safe-map", [PY, os.path.join(HERE, "safemap.py")]),
        ("coverage", [PY, os.path.join(HERE, "coverage.py")]),
        ("pub-surface", [PY, os.path.join(HERE, "pub_surface_scan.py")]),
        ("check-deps", [PY, os.path.join(HERE, "check_deps.py")]),
        # Документация обязана ссылаться на существующие строки: номер строки —
        # утверждение, которое стареет при каждой вставке в ядре.
        ("doc-refs", [PY, os.path.join(HERE, "docsrefs.py")]),
    ]
    rows = []
    for name, cmd in steps:
        rows.append((name,) + run(name, cmd))

    ok, note = dump_c_side()
    rows.append(("abi-probe", ok, note))
    rows.append(("abi-dump",) + run(
        "abi-dump", [os.environ.get("CARGO", "cargo"), "run", "--release",
                     "--offline", "--manifest-path",
                     os.path.join(RUST, "Cargo.toml"), "-p", "forma-sys",
                     "--example", "abi_dump"],
        dump=os.path.join(GATES, "abi_rust.txt")))
    rows.append(("abi-diff",) + run("abi-diff", [PY, os.path.join(HERE, "abi_diff.py")]))
    if a.prop:
        rows.append(("prop-matrix",) + run(
            "prop-matrix", [PY, os.path.join(HERE, "prop_matrix.py")]))
    rows.append(("regen-clean",) + diff_against_git())

    bad = [r for r in rows if r[1] is False]
    skipped = [r for r in rows if r[1] is None]
    lines = ["GATES — %s" % os.path.relpath(__file__, REPO).replace("\\", "/"), ""]
    for name, st, note in rows:
        mark = "PASS" if st else ("НЕТ ДАННЫХ" if st is None else "FAIL")
        lines.append("%-14s %-10s %s" % (name, mark, note[:90]))
    lines += ["", "вердикт: %s" % ("PASS" if not bad else "FAIL (%s)"
                                   % ", ".join(r[0] for r in bad)),
              "пропусков: %d" % len(skipped)]
    io.open(os.path.join(GATES, "GATES.log"), "w", encoding="utf-8",
            newline="\n").write("\n".join(lines) + "\n")
    print("\n" + "\n".join(lines))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
