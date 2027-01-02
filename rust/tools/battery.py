#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""battery.py — прогон тестовых батарей Rust-слоя с фиксированным окружением.

Зачем скрипт: команды «cd && cargo» из bash-шелла дают на Windows испорченный
`PATH` (git-bash конвертирует разделители, и дочерний cargo теряет системные
DLL — `STATUS_DLL_NOT_FOUND`/`api-ms-win-...`), а лог обязан отвечать на вопрос
«какой командой снято число» сам. Здесь окружение собирается из `os.environ`
без изменений формата, поверх него добавляется только каталог сборки ядра
(загрузчик DLL на Windows, rpath там нет); остальные переменные задаются через
`setdefault` — уже заданное вызывающей стороной не перезаписывается.

Каталог ядра — параметр, а не путь в исходнике: `FORMA_KERNEL_DIR` иначе
`build/<preset>`, где preset по платформе `windows-release`/`linux-release`.
Библиотека — `FormaGUI` (production-контур) либо `forma_test_shared`, если
проверке нужны скрытые окна (`FORMA_TEST_WINDOWS_HIDDEN`); имя совпадает с
контуром C-тестов репозитория (tests/CMakeLists.txt).

Прогоны строго последовательные: живой Runtime FormaGUI однопоточен, параллельные
процессы дают ложные отказы `forma_window_create`.

Запуск (из любого каталога):
  python rust/tools/battery.py default
  python rust/tools/battery.py internals
  python rust/tools/battery.py both
  python rust/tools/battery.py test imperative --features internals
"""
import argparse
import io
import json
import os
import re
import subprocess
import sys

# Вывод — кириллица: консоль Windows в cp1251 её не печатает (см. gates.py).
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

RUST = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.dirname(RUST)
FORMA = os.path.join(RUST, "forma")
GATES = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, "build", "rust-gates")
PRESET = "windows-release" if os.name == "nt" else "linux-release"
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kernel  # noqa: E402


def resolve_kernel():
    """Каталог и имя образа ядра: инструментированный приоритетом (см. шапку
    `rust/tools/kernel.py`), явный `FORMA_KERNEL_DIR` сужает поиск."""
    return kernel.resolve()


KERNEL_DIR, KERNEL_LIB = resolve_kernel()


def image_name():
    return kernel.image_name(KERNEL_LIB)


def first(cmd):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8",
                           errors="replace")
    except OSError:
        return "?"
    out = (r.stdout or r.stderr or "").splitlines()
    return out[0] if out else "?"


def banner():
    img = os.path.join(KERNEL_DIR, image_name())
    size = os.path.getsize(img) if os.path.exists(img) else 0
    return ("BANNER rustc=%s · ядро HEAD=%s · образ %s=%d Б · kernel=%s"
            % (first(["rustc", "-V"]),
               first(["git", "-C", REPO, "rev-parse", "--short", "HEAD"]),
               os.path.basename(img), size, KERNEL_DIR.replace("\\", "/")))


def env():
    e = dict(os.environ)
    # Windows-ключ может называться `Path`; добавлять второй ключ `PATH` нельзя —
    # дочерний процесс получает неоднозначный блок окружения и теряет rustc/cargo.
    key = next((k for k in e if k.upper() == "PATH"), "PATH")
    if os.name == "nt":
        e[key] = KERNEL_DIR + os.pathsep + e.get(key, "")
    e.setdefault("FORMA_KERNEL_DIR", KERNEL_DIR.replace("\\", "/"))
    e.setdefault("FORMA_KERNEL_LIB", KERNEL_LIB)
    e.setdefault("FORMA_FONTS_DIR", os.path.join(REPO, "fonts").replace("\\", "/"))
    return e


def contour_check(txt, lib):
    """Контур живёт в таблице импортов собранного exe, а не в переменной
    окружения: cargo оставляет старый бинарник, если пересборка не понадобилась,
    и тогда лог заявляет production, а тест идёт по инструментированному образу
    со скрытыми окнами (`FORMA_TEST_WINDOWS_HIDDEN`) — живые проверки при этом
    молча теряют смысл. Расхождение = провал, отсутствие objdump = нет данных.

    Механизм платформенный только в способе чтения импортов: PE даёт
    `DLL Name:`, ELF — `NEEDED` в динамической секции. Раньше проверка была
    windows-only, и linux-ось оставалась без подтверждения контура вовсе
    (CI 27.12, run 52145001517: `КОНТУР НЕТ ДАННЫХ`).
    """
    want = kernel.image_name(lib).lower()
    other = {kernel.image_name(k).lower()
             for k in (kernel.TEST_LIB, kernel.RELEASE_LIB) if k != lib}
    exes = {m.strip().replace("\\", "/")
            for m in re.findall(r"Running [^(]*\(([^)]+)\)", txt)}
    exes = {p for p in exes if p}
    if not exes:
        return None, "в логе нет пути к бинарнику теста"
    bad, ok, silent = [], 0, 0
    for p in sorted(exes):
        if not os.path.exists(p):
            return None, "бинарник %s не найден" % os.path.basename(p)
        r = subprocess.run(["objdump", "-p", p], capture_output=True, text=True,
                           encoding="utf-8", errors="replace")
        dlls = {d.lower() for d in re.findall(r"(?:DLL Name:|NEEDED)\s+(\S+)",
                                              r.stdout or "")}
        if not dlls:
            return None, "objdump не вернул таблицу импортов"
        if want in dlls:
            ok += 1
        elif dlls & other:
            bad.append("%s→%s" % (os.path.basename(p).split("-")[0],
                                  ",".join(sorted(dlls & other))))
        else:
            # Юнит-тесты crate'а `forma` не зовут ни один FFI-символ, поэтому
            # такого бинарника контур не касается: это пропуск, а не успех.
            silent += 1
    if bad:
        return False, "FORMA_KERNEL_LIB=%s, а %s импортируют другой образ: %s" % (
            lib, want, "; ".join(bad[:3]))
    if not ok:
        return None, "ни один из %d бинарников не линкуется с ядром" % len(exes)
    return True, "%d бинарников импортируют %s, ещё %d ядро не зовут" % (
        ok, want, silent)


def cargo_exes(cmd, e):
    """Пути бинарников, которые создаёт эта команда cargo.

    Каталоги (`target/release/build/forma/<hash>/out`) задаёт metadata-хэш,
    угадать их нельзя, поэтому спрашиваем cargo: `--no-run` с JSON печатает
    готовый артефакт каждого тестового таргета. Основная команда после этого
    ничего не перелинковывает — флаги совпадают.
    """
    i = cmd.index("--") if "--" in cmd else len(cmd)
    r = subprocess.run(cmd[:i] + ["--no-run", "--message-format=json"],
                       cwd=FORMA, env=e, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if r.returncode != 0:
        # Ошибка сборки/линковки иначе ушла бы вместе с основной командой в файл
        # лога, а сводка показала бы только `rc` (CI 27.12, run 140938690917:
        # linux-ось умерла за 3.5 с на контур — до первой строки результата).
        tail = [l for l in ((r.stdout or "") + "\n" + (r.stderr or "")).splitlines()
                if l.strip()][-12:]
        print("    | --no-run не прошёл (rc=%d):" % r.returncode, flush=True)
        for l in tail:
            print("    | " + l[:200])
        return []
    out = []
    for line in (r.stdout or "").splitlines():
        if not line.startswith("{"):
            continue
        try:
            exe = json.loads(line).get("executable")
        except ValueError:
            continue
        if exe:
            out.append(exe)
    return out


def run(name, log, features, target=None):
    # `--no-fail-fast` не ослабляет вердикт: cargo всё равно возвращает ненулевой
    # код, если хоть один таргет упал, и сводка остаётся суммой провалов. Нужен он
    # потому, что без него cargo обрывает прогон на первом же павшем таргете — юнит
    # -тест крейта стоит перед интеграционными сьютами, и одна ошибка превращала
    # весь контур в нулевую информацию (CI 27.12, run 52145001517: на linux-оси
    # упал `pick_from_sys_maps_the_contract_states`, и 14 сьютов не исполнились).
    cmd = ["cargo", "test", "--release", "--offline", "--no-fail-fast"]
    if features:
        cmd += ["--features", features]
    if target:
        cmd += ["--test", target]
    cmd += ["--", "--test-threads=1"]
    if os.environ.get("RUST_NOCAP") == "1":
        cmd += ["--nocapture"]
    e = env()
    snote = kernel.stage_gl(KERNEL_DIR, cargo_exes(cmd, e))[1]
    with io.open(log, "w", encoding="utf-8", newline="\n") as f:
        f.write(banner() + "\n")
        f.write("FEATURES %s\n" % (features or "default"))
        f.write("MESA %s\n" % snote)
        f.write("CMD %s (cwd=%s, FORMA_KERNEL_DIR=%s, FORMA_KERNEL_LIB=%s)\n"
                % (" ".join(cmd), FORMA.replace("\\", "/"),
                   KERNEL_DIR.replace("\\", "/"), KERNEL_LIB))
        f.flush()
        rc = subprocess.call(cmd, cwd=FORMA, env=e, stdout=f, stderr=subprocess.STDOUT)
    txt = io.open(log, encoding="utf-8", errors="replace").read()
    passed = sum(int(x) for x in re.findall(r"(\d+) passed", txt))
    failed = sum(int(x) for x in re.findall(r"(\d+) failed", txt))
    suites = txt.count("test result:")
    cok, cnote = contour_check(txt, e.get("FORMA_KERNEL_LIB", KERNEL_LIB))
    with io.open(log, "a", encoding="utf-8", newline="\n") as f:
        f.write("КОНТУР %s: %s\n" % ("PASS" if cok else ("НЕТ ДАННЫХ" if cok is None
                                                         else "FAIL"), cnote))
    print("%-9s rc=%d  тестов ok=%d  failed=%d  сьютов=%d  -> %s"
          % (name, rc, passed, failed, suites, os.path.basename(log)))
    print("%-9s контур=%s  %s" % ("", "PASS" if cok else ("?" if cok is None else "FAIL"),
                                  cnote))
    print("%-9s gl=%s" % ("", snote))
    if rc != 0:
        # Cargo пишет вывод в файл лога, а не в консоль: без хвоста в журнале
        # джобы остаётся только `rc=101`/`rc=3221225477` без причины (CI 27.12,
        # run 140938690917), и артефакт приходится скачивать отдельно.
        print("--- хвост %s (rc=%d) ---" % (os.path.basename(log), rc), flush=True)
        for l in [x for x in txt.splitlines() if x.strip()][-40:]:
            print("    | " + l[:200])
    if cok is False:
        return rc or 1
    if cok is None and suites:
        # Тесты шли, но контур не подтверждён (нет objdump, нет таблицы импортов,
        # бинарник не найден): такой прогон не доказывает, что срезался именно
        # тот образ ядра, который заявлен в баннере. Отсутствие данных — не
        # успех, иначе «зелёная» батарея может описывать чужую сборку.
        print("%-9s КОНТУР: нет данных при %d сьютах — прогон не засчитан" % ("", suites))
        return rc or 1
    if not suites:
        # Пустой инвентарь (ни одного `test result:`) — команда cargo прошла
        # вхолостую: опечатка в имени таргета или сбитый фильтр. Провал, а не
        # «0 падений».
        print("%-9s ни одного test result: — инвентарь пуст, прогон не засчитан" % "")
        return rc or 1
    return rc


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", nargs="?", default="both",
                    choices=["default", "internals", "both", "test"])
    ap.add_argument("target", nargs="?", default=None,
                    help="для what=test — имя test-цели (лог берётся по нему)")
    ap.add_argument("--features", default=None,
                    help="для what=test — фичи через запятую, напр. internals")
    a = ap.parse_args()
    os.makedirs(GATES, exist_ok=True)
    if a.what == "test":
        if not a.target:
            sys.exit("test требует имя цели")
        log = os.path.join(GATES, "%s.log" % a.target.upper())
        return 0 if run(a.target, log, a.features, a.target) == 0 else 1
    rcs = []
    if a.what in ("default", "both"):
        rcs.append(run("default", os.path.join(GATES, "TESTS-DEFAULT.log"), None))
    if a.what in ("internals", "both"):
        rcs.append(run("internals", os.path.join(GATES, "TESTS-INTERNALS.log"), "internals"))
    return 0 if all(r == 0 for r in rcs) else 1


if __name__ == "__main__":
    sys.exit(main())
