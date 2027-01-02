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
    python rust/tools/gates.py                 # структурные гейты (быстрые)
    python rust/tools/gates.py --prop          # добавить матрицу свойств (долго)
    python rust/tools/gates.py --selftest      # добавить самоконтроль гейтов (§9)

Ядро ищется тем же `kernel.py`, что и в батареях, и добавляется в PATH дочерних
шагов: `cargo run --example abi_dump` линкуется с образом ядра, поэтому без
каталога ядра шаг падает на загрузчике, а не на гейте. Найти ядро обязательно —
иначе `abi-diff` сравнивает неизвестно что, и это фиксируется отдельной строкой
сводки, а не молчаливым пропуском.
"""
import argparse
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.dirname(HERE)
REPO = os.path.dirname(RUST)
GATES = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, "build", "rust-gates")
STEPS = os.path.join(GATES, "steps")
PY = sys.executable
EXE = ".exe" if os.name == "nt" else ""
sys.path.insert(0, HERE)
import kernel  # noqa: E402

# Консоль Windows в cp1251/cp866 не печатает кириллицу из логов генераторов:
# поток переключается на UTF-8 с заменой, чтобы шаг падал на своём rc, а не на
# выводе сводки. Дочерним python-процессам передаётся тот же режим.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")


def child_env(gen_out=None):
    """Окружение шага: PATH с каталогом образа ядра + те же FORMA_*, что ставит
    battery.py. Ключ PATH берётся существующий: на Windows может быть `Path`,
    а второй ключ с другим регистром ломает дочернему процессу поиск cargo."""
    e = dict(os.environ)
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
    if found:
        key = next((k for k in e if k.upper() == "PATH"), "PATH")
        if os.name == "nt":
            e[key] = found[0] + os.pathsep + e.get(key, "")
        e.setdefault("FORMA_KERNEL_DIR", found[0].replace("\\", "/"))
        e.setdefault("FORMA_KERNEL_LIB", found[1])
    e.setdefault("FORMA_FONTS_DIR", os.path.join(REPO, "fonts").replace("\\", "/"))
    if gen_out:
        e["FORMA_GEN_OUT"] = gen_out
    return e, found


KERNEL_ENV, KERNEL = child_env()
CHILD_ENV = KERNEL_ENV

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
    # Матрица round-trip свойств (блок C, §6) тоже порождение: её план
    # строится из API-MODEL.json и gen_cfg.rs, поэтому устаревший файл в
    # дереве — такой же дефект, как устаревшее зеркало ABI.
    "rust/forma/tests/gen_cfg_matrix.rs",
    "rust/tools/abi_probe.c",
    "rust/forma-sys/examples/abi_dump.rs",
]


def run(name, cmd, cwd=REPO, dump=None, env=None):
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


def diff_against_git(pre):
    """Гейт «поколения не сдвинулись от прогона к прогону».

    Критерий — снимок `pre`, снятый до регенерации: незакоммиченная работа в
    дереве (файлы, отличающиеся от индекса) в вину генератору не ставится, а
    перечисляется в заметке. Падает только то, что сдвинула сама регенерация, —
    на git-состояние гейт не опирается, потому что Block B/B-C правки живут
    незакоммиченными и `git diff` показывает их все сразу (§8).
    """
    moved = [f for f in GENERATED if pre.get(f) != sha256(os.path.join(REPO, f))]
    tracked = subprocess.run(["git", "ls-files", "--", *GENERATED], cwd=REPO,
                             capture_output=True, text=True)
    names = [f for f in tracked.stdout.split() if f] if tracked.returncode == 0 else []
    dirty_before = [f for f in names if pre.get(f) is not None and sha256(
        os.path.join(REPO, f)) != pre.get(f)]
    if not names:
        dirty_before = []
    if moved:
        return False, "регенерация сдвинула: %s" % ", ".join(moved)
    note = "совпадают (%d файлов)" % len(GENERATED)
    if tracked.returncode != 0:
        note += "; git недоступен — опора только на снимок до прогона"
    if dirty_before:
        note += "; незакоммичено до прогона: %s" % ", ".join(dirty_before)
    return True, note


def sha256(path):
    if not os.path.exists(path):
        return None
    h = hashlib.sha256()
    h.update(io.open(path, 'rb').read())
    return h.hexdigest()


# Что умеет перегенерировать в песочницу sysgen/abigen/safegen (пути
# относительные к rust/ — см. sysgen.gen_out).
GEN_RELS = [f.split('/', 1)[1] for f in GENERATED if f.startswith('rust/')]


def sandbox_regen():
    """Детерминизм без git: две генерации в песочницу + побайтовая сверка.

    Песочница (`FORMA_GEN_OUT`) пишется в `build/rust-gates/regen{1,2}`; сравни­
    ваются (1) песочница ↔ рабочее дерево и (2) песочница ↔ песочница. Первая
    пара ловит устаревшие поколения в дереве, вторая — неустойчивый обход
    (словари, `set`, хеши, время, пути сборки). Дополнительно выходы сканируются
    на абсолютные пути и отметки времени: они делают сравнение машин ложной
    детерминированностью на другой машине.
    """
    bad, notes = [], []
    for i in (1, 2):
        sb = os.path.join(GATES, 'regen%d' % i)
        shutil.rmtree(sb, ignore_errors=True)
        os.makedirs(sb, exist_ok=True)
        env, _k = child_env(gen_out=sb)
        for script in ('sysgen.py', 'abigen.py', 'safegen.py', 'cfgmatrix.py'):
            p = subprocess.run([PY, os.path.join(HERE, script)], cwd=REPO,
                               capture_output=True, text=True, encoding='utf-8',
                               errors='replace', env=env)
            if p.returncode != 0:
                bad.append('%s: %s упал (rc=%d)' % ('regen%d' % i, script, p.returncode))
        if bad:
            break
    if bad:
        return False, '; '.join(bad[:3])
    for rel in GEN_RELS:
        a = os.path.join(GATES, 'regen1', *rel.split('/'))
        b = os.path.join(GATES, 'regen2', *rel.split('/'))
        t = os.path.join(RUST, *rel.split('/'))
        for got, want, how in ((a, t, 'дерево'), (a, b, 'regen2')):
            if sha256(got) != sha256(want):
                bad.append('%s ≠ %s (%s)' % (os.path.relpath(got, GATES).replace('\\', '/'),
                                             rel, how))
        txt = io.open(a, encoding='utf-8', errors='replace').read() if os.path.exists(a) else ''
        for pat, label in ((r'[A-Za-z]:[\\/]{1,2}\w', 'абсолютный путь Windows'),
                           (r'/home/\w+|/Users/\w+', 'абсолютный путь unix'),
                           (r'\b\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}', 'отметка времени')):
            if re.search(pat, txt):
                bad.append('%s: %s в выходных данных генератора' % (rel, label))
    if bad:
        return False, '; '.join(bad[:4]) + (' …' if len(bad) > 4 else '')
    notes.append('%d файлов, два прогона побайтово совпали с деревом' % len(GEN_RELS))
    return True, '; '.join(notes)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--prop", action="store_true",
                    help="прогнать матрицу свойств (компилирует сотни кейсов)")
    ap.add_argument("--selftest", action="store_true",
                    help="прогнать самоконтроль гейтов на управляемых расхождениях (§9)")
    a = ap.parse_args()
    os.makedirs(GATES, exist_ok=True)
    os.makedirs(STEPS, exist_ok=True)
    # Снимок поколений ДО регенерации: без него незакоммиченная работа в дереве
    # выглядит как «генератор что-то сдвинул», а настоящая регрессия тонет в
    # шуме уже изменённых файлов.
    pre = {f: sha256(os.path.join(REPO, f)) for f in GENERATED}

    steps = [
        ("sysgen", [PY, os.path.join(HERE, "sysgen.py")]),
        ("abigen", [PY, os.path.join(HERE, "abigen.py")]),
        ("safegen", [PY, os.path.join(HERE, "safegen.py")]),
        # cfgmatrix — только генерация теста (быстрый структурный шаг); сам
        # прогон матрицы стоит в батарее как поведенческая проверка §6.
        ("cfgmatrix", [PY, os.path.join(HERE, "cfgmatrix.py")]),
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
    rows.append(("kernel", bool(KERNEL),
                 "образ ядра: %s" % (os.path.join(KERNEL[0], KERNEL[1]).replace("\\", "/")
                                      if KERNEL else
                                      "не найден — шаги с прогоном бинарников недействительны")))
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
    # `conform` после abi-diff: ему нужен дамп значений C (X|/D|) для сверки
    # ручных констант; до него константы проверялись бы наполовину.
    rows.append(("conform",) + run("conform", [PY, os.path.join(HERE, "conform.py")]))
    if a.prop:
        rows.append(("prop-matrix",) + run(
            "prop-matrix", [PY, os.path.join(HERE, "prop_matrix.py")]))
    if a.selftest:
        rows.append(("gate-selftest",) + run(
            "gate-selftest", [PY, os.path.join(HERE, "gate_selftest.py")]))
    rows.append(("regen-diff",) + sandbox_regen())
    rows.append(("regen-clean",) + diff_against_git(pre))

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
