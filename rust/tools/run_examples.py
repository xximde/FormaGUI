#!/usr/bin/env python3
"""Последовательный прогон Rust-примеров и их C-двойников.

Прогон требует строго одного процесса за раз: параллельные прогоны живого ядра
дают ложные отказы `forma_window_create` (Runtime однопоточен). Поэтому скрипт не
параллелит ничего и пишет сырой вывод каждого запуска в
`build/rust-gates/examples-run/<имя>.log`.

Пример засчитан пройденным только если: код возврата 0 И в выводе есть строка
`PASS <имя>` И нет маркеров отказа прогона (`FAIL:`, «Отказ/несовпадение:»,
`assertion failed`) И нет `panicked at` в выводе. Последнее условие критично:
паника пользовательского колбэка перехватывается трамплином безопасного слоя,
поэтому процесс завершается с rc=0 и печатает `PASS`, потеряв часть вызовов
(обнаружено на примере 16). `[skip]` — отдельный исход (`PASS+SKIP`), а не
успех: он означает, что часть проверок не выполнялась, поэтому считается
отдельным числом и поимённо перечисляется в сводке. Шаг из-за него не красится:
платформенно-опциональные ветки (трей) легальны, а ложно-красный приёмочный шаг
в итоге всегда вынуждает кого-то ослаблять гейт. Строки со словом fail,
которые произносит не прогон (шум загрузчика GL/dbus), в вердикт не входят, но
числом показываются в сводке и целиком остаются в логе запуска. Зависшее
исполнение даёт вердикт `ТАЙМАУТ` и не обрывает остальной цикл (`spawn`).

Запуск:  python tools/run_examples.py [--only 01,03] [--twins]

Гоняются и примеры самого слоя (`rust/forma/examples/e*`): они не заявлены в
манифесте потребительского крейта, поэтому без этого шага их проверки
ограничивались бы сборкой build.rs, а поведение не проверялось бы никогда.
"""
import argparse
import io
import os
import re
import shutil
import subprocess
import sys

RUST = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
REPO = os.path.normpath(os.path.join(RUST, ".."))
EX_DIR = os.path.join(RUST, "examples")
# Примеры самого слоя (`forma/examples/e*`): их нет в манифесте потребительского
# крейта, но они проверяют контракты дескриптора и слойной памяти — значит
# должны запускаться, а не только собираться build.rs.
LAYER_EX_DIR = os.path.join(RUST, "forma", "examples")
LAYER_CRATE = os.path.join(RUST, "forma")
C_DIR = os.path.join(REPO, "tests", "rust_twins")
GATES = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, "build", "rust-gates")
LOG_DIR = os.path.join(GATES, "examples-run")
SUMMARY = os.path.join(GATES, "EXAMPLES-RUN.log")
# Ядро ищется по именам артефактов, а не по угаданной раскладке: релизный образ в
# build/<preset>, инструментированный (forma_test_shared, скрытые окна) — в
# build/<preset>/tests. Явный FORMA_KERNEL_DIR имеет приоритет (так его задаёт CI).
PRESET = "windows-release" if os.name == "nt" else "linux-release"
BUILD_TESTS = os.path.join(REPO, "build", PRESET, "tests")
# Вывод — кириллица: консоль Windows в cp1251 её не печатает (см. gates.py).
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

EXE = ".exe" if os.name == "nt" else ""
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kernel  # noqa: E402

# Инструментированный образ в приоритете: примеры создают окна, и только
# FORMA_TEST_WINDOWS_HIDDEN делает их скрытыми (rust/tools/kernel.py).
KERNEL_DIR, KERNEL_LIB = kernel.resolve()


def env():
    e = dict(os.environ)
    # Windows-ключ может называться `Path`; добавлять второй ключ `PATH` нельзя —
    # дочерний процесс получает неоднозначный блок окружения и теряет rustc/cargo.
    key = next((k for k in e if k.upper() == "PATH"), "PATH")
    if os.name == "nt":
        e[key] = KERNEL_DIR + os.pathsep + e.get(key, "")
    # Примеры — потребители безопасного слоя, поэтому линкуются с тем же образом
    # ядра, что и батареи (имя задаёт вызывающая сторона).
    e.setdefault("FORMA_KERNEL_DIR", KERNEL_DIR.replace("\\", "/"))
    e.setdefault("FORMA_KERNEL_LIB", KERNEL_LIB)
    e.setdefault("FORMA_FONTS_DIR", os.path.join(REPO, "fonts").replace("\\", "/"))
    return e


def spawn(exe, cwd):
    """Запуск артефакта с таймаутом, который не обрывает весь прогон.

    `subprocess.run(timeout=…)` без обработки выбрасывает TimeoutExpired из
    середины цикла: одно зависшее исполнение (сессия GTK/appindicator у трея,
    медленный программный контекст) лишало бы вердиктов все остальные примеры,
    сводного файла и логов — то есть превращало бы частичную проблему в нулевую
    информацию. Частичный вывод исключение несет в себе, поэтому вердикт
    ТАЙМАУТ остаётся с доказательством. Код возврата заменяется строкой, чтобы
    его нельзя было спутать с rc=0 или rc=None («артефакта нет»).
    """
    try:
        p = subprocess.run([exe], capture_output=True, text=True, encoding="utf-8",
                           errors="replace", env=env(), cwd=cwd, timeout=120)
        return p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired as e:
        txt = lambda v: "" if v is None else (v.decode("utf-8", "replace")
                                             if isinstance(v, bytes) else v)
        return "timeout", txt(e.stdout), txt(e.stderr) + "\n[таймаут 120 с]"


def examples():
    """Список берётся из [[example]] манифеста: файл, не заявленный в Cargo.toml,
    не должен выглядеть пройденным примером, а заявленный и отсутствующий — молча
    выпадать из сводки."""
    names, in_ex = [], False
    for line in io.open(os.path.join(EX_DIR, "Cargo.toml"), encoding="utf-8"):
        st = line.strip()
        if st.startswith("[[example]]"):
            in_ex = True
            continue
        if st.startswith("["):
            in_ex = False
            continue
        if in_ex:
            m = re.match(r'name\s*=\s*"([^"]+)"', st)
            if m:
                names.append(m.group(1))
    missing = [n for n in names if not os.path.exists(os.path.join(EX_DIR, n + ".rs"))]
    if missing:
        sys.exit("пример заявлен в Cargo.toml, но файла нет: %s" % missing)
    return names


def run_rust(name, target_dir):
    # cargo кладет примеры в <target>/debug/examples/, а не в <target>/debug/
    exe = os.path.join(target_dir, "debug", "examples", name + EXE)
    if not os.path.exists(exe):
        alt = os.path.join(target_dir, "debug", name + EXE)
        if os.path.exists(alt):
            exe = alt
    # Сборка ОБЯЗАТЕЛЬНА на каждом прогоне: проверка «артефакт существует»
    # пропускает устаревший бинарь после правки исходника (ложный verdict).
    # Инкремимальная сборка уже актуального исходника стоит ~2 с.
    rc = subprocess.call(["cargo", "build", "--offline", "--example", name],
                         cwd=EX_DIR, env=dict(env(), CARGO_TARGET_DIR=target_dir))
    if rc != 0:
        return rc, "", "сборка не удалась (rc=%d)" % rc
    if not os.path.exists(exe):
        return None, "", "артефакт не найден после сборки: %s" % exe
    kernel.stage_gl(KERNEL_DIR, [exe])
    return spawn(exe, EX_DIR)


def layer_examples():
    """Имена `forma/examples/*.rs` — автоматическая находка cargo."""
    if not os.path.isdir(LAYER_EX_DIR):
        return []
    return sorted(os.path.splitext(f)[0] for f in os.listdir(LAYER_EX_DIR)
                  if f.endswith(".rs"))


def run_layer_example(name, target_dir):
    """Сборка и запуск примера слойного крейта: тот же строгий verdict, что и у
    потребительских, и та же обязательная пересборка перед запуском."""
    rc = subprocess.call(["cargo", "build", "--offline", "--example", name],
                         cwd=LAYER_CRATE, env=dict(env(), CARGO_TARGET_DIR=target_dir))
    if rc != 0:
        return rc, "", "сборка не удалась (rc=%d)" % rc
    exe = os.path.join(target_dir, "debug", "examples", name + EXE)
    if not os.path.exists(exe):
        return None, "", "артефакт не найден после сборки: %s" % exe
    kernel.stage_gl(KERNEL_DIR, [exe])
    return spawn(exe, LAYER_CRATE)


def find_cc():
    """Компилятор берётся из окружения прогона; личных тулчейнов в скрипте нет."""
    return os.environ.get("CC") or shutil.which("gcc") or shutil.which("cc")


def run_twin(name):
    src = os.path.join(C_DIR, name + ".c")
    if not os.path.exists(src):
        return None, "", "двойник не написан"
    # Двойники собирает основной CMake (FORMA_RUST_TWINS=ON) теми же строгими
    # флагами, что и тесты ядра, и кладёт их рядом с forma_test_shared. Прямая
    # компиляция — запасной путь для окружения без конфигурации репозитория;
    # отдельная мягкая сборка приняла бы код, который CI отвергает.
    exe = os.path.join(BUILD_TESTS, name + EXE)
    if not os.path.exists(exe) or os.path.getmtime(src) > os.path.getmtime(exe):
        exe = os.path.join(LOG_DIR, name + EXE)
        # Пересборка обязательна при исходнике новее артефакта — иначе verdict
        # снимается со старого бинаря (та же грабля, что и с примерами).
        if not os.path.exists(exe) or os.path.getmtime(src) > os.path.getmtime(exe):
            cc = find_cc()
            if not cc:
                return None, "", "компилятор не найден (CC/gcc в PATH)"
            args = [cc, "-Wall", "-Wextra", "-Wpedantic", "-std=c17", src,
                    "-I", os.path.join(REPO, "src", "includes"),
                    "-L", KERNEL_DIR, "-l" + KERNEL_LIB, "-o", exe]
            if os.name != "nt":
                # На Unix без rpath двоянику нужен был бы LD_LIBRARY_PATH, то есть
                # правка окружения запускающего; rpath вшивается в сам артефакт.
                args += ["-Wl,-rpath," + KERNEL_DIR]
            rc = subprocess.call(args, cwd=C_DIR, env=env())
            if rc != 0:
                return rc, "", "сборка двойника не удалась (rc=%d)" % rc
    if not os.path.exists(exe):
        return None, "", "артефакт двойника не найден: %s" % exe
    return spawn(exe, EX_DIR)


# Собственные маркеры отказа: их формулировки заданы самим контуром — `CHECK`
# в C-двойниках (`FAIL:`), `fail()`-хелперы («Отказ/несовпадение:») и паники
# Rust-примеров (`assertion failed`).
OWN_FAIL = re.compile(r"FAIL[:\s]|Отказ/несовпадение|assertion failed")
NO_MARKERS = ("сборка не удалась", "сборка двойника не удалась", "артефакт не найден",
              "артефакт двойника не найден", "двойник не написан", "компилятор не найден")


def fail_lines(blob):
    """Строки провала собственного контура.

    Имена констант диагностики (FORMA_DIAG_REASON_WIDGET_ADD_FAILED и т.п.)
    таковыми не являются: их печатают `[ok]`-строки как доказательство
    наблюдаемого отказа ядра.

    Прежний предикат ловил ЛЮБУЮ строку со словом fail, и на Linux это
    считалось отказом примера там, где пример полностью здоров: шум загрузчика
    (`libGL error: failed to open drm`, `MESA-LOADER: failed to open swrast`,
    `Failed to connect to bus`) неотличим от отказа по одному подстроковому
    вхождению, а headless-раннер печатает его в stderr штатно. Такие строки
    считаются отдельно (`note`) и остаются в логе запуска, но вердикт снимается
    по маркерам прогона. Паники при этом не теряются: их ловит `panicked at`.
    """
    bad = []
    for ln in blob.splitlines():
        s = ln.strip()
        if not s or "[skip]" in s:
            continue
        if OWN_FAIL.search(re.sub(r"\b[A-Z][A-Z0-9_]*_FAILED\b", "", s)):
            bad.append(s)
    return bad


def foreign_fail(blob):
    """Строки со словом fail, которые произносит не прогон (шум GL/dbus/загрузчика)."""
    n = 0
    for ln in blob.splitlines():
        s = ln.strip()
        if not s or "[skip]" in s:
            continue
        t = re.sub(r"\b[A-Z][A-Z0-9_]*_FAILED\b", "", s)
        if "fail" in t.lower() and not OWN_FAIL.search(t):
            n += 1
    return n


def note(blob):
    """Колонка пояснения в сводке: число проверок и внешний fail-шум."""
    extra = foreign_fail(blob)
    return "строк [ok]: %d%s" % (blob.count("[ok]"),
                                 "" if not extra else "  (внешних fail-строк: %d)" % extra)


def verdict(rc, out, err, label):
    blob = (out or "") + (err or "")
    # «Артефакта нет» произносит только лаунчер (run_rust/run_twin/
    # run_layer_example возвращают это в err). Прежний список подстрок
    # («не найден», «не удалась») срабатывал и на штатных `[skip] шрифт … не
    # найден` внутри самого примера, то есть здоровый прогон получал диагноз
    # «нет артефакта».
    if any(k in (err or "") for k in NO_MARKERS):
        return "НЕТ АРТЕФАКТА", blob
    if rc is None:
        return "НЕТ АРТЕФАКТА", blob
    if rc == "timeout":
        return "ТАЙМАУТ 120 с", blob
    n_panic = blob.lower().count("panicked at")
    has_pass = ("PASS " + label) in blob
    fails = fail_lines(blob)
    # `panic` в коде ответа нет: trampoline safe-слова перехватывает панику
    # пользовательского колбэка (forma/src/handler.rs:91), процесс выходит с rc=0
    # и печатает PASS. Такой прогон не принимается: часть колбэков не выполнилась.
    if n_panic and not has_pass:
        return "ПАНИКА x%d" % n_panic, blob
    if n_panic:
        return "ЗАДАВЛЕННАЯ ПАНИКА x%d" % n_panic, blob
    if rc == 0 and has_pass and not fails:
        return ("PASS+SKIP" if "[skip]" in blob else "PASS"), blob
    if rc == 0 and has_pass:
        return "PASS+FAIL-СТРОКА: %s" % (fails[0][:60] if fails else ""), blob
    return "ПРОВАЛ (rc=%s)" % rc, blob


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="")
    ap.add_argument("--twins", action="store_true")
    ap.add_argument("--target", default=os.path.join(GATES, "examples-target"))
    a = ap.parse_args()
    os.makedirs(LOG_DIR, exist_ok=True)
    want = set(x.strip() for x in a.only.split(",") if x.strip())
    rows = []
    for name in examples():
        if want and not any(w in name for w in want):
            continue
        stub = False
        src = io.open(os.path.join(EX_DIR, name + ".rs"), encoding="utf-8", errors="replace").read()
        stub = "EXAMPLE-STUB" in src
        if stub:
            rows.append((name, "ЗАГЛУШКА", ""))
            print("%-30s ЗАГЛУШКА" % name, flush=True)
            continue
        rc, out, err = run_rust(name, a.target)
        st, blob = verdict(rc, out, err, name)
        io.open(os.path.join(LOG_DIR, name + ".log"), "w", encoding="utf-8", newline="\n").write(
            "rc=%s\n--- stdout ---\n%s\n--- stderr ---\n%s\n" % (rc, out, err))
        rows.append((name, st, note(blob)))
        print("%-30s %-18s %s" % (name, st, rows[-1][2]), flush=True)
        if a.twins:
            tn = "twin_" + name
            tpath = os.path.join(C_DIR, tn + ".c")
            if not os.path.exists(tpath):
                rows.append((tn, "НЕТ ДВОЙНИКА", ""))
                print("%-30s НЕТ ДВОЙНИКА" % tn, flush=True)
                continue
            rc, out, err = run_twin(tn)
            st, blob = verdict(rc, out, err, tn)
            io.open(os.path.join(LOG_DIR, tn + ".log"), "w", encoding="utf-8", newline="\n").write(
                "rc=%s\n--- stdout ---\n%s\n--- stderr ---\n%s\n" % (rc, out, err))
            rows.append((tn, st, note(blob)))
            print("%-30s %-18s %s" % (tn, st, rows[-1][2]), flush=True)

    for name in layer_examples():
        if want and not any(w in name for w in want):
            continue
        rc, out, err = run_layer_example(name, a.target)
        st, blob = verdict(rc, out, err, name)
        io.open(os.path.join(LOG_DIR, name + ".log"), "w", encoding="utf-8", newline="\n").write(
            "rc=%s\n--- stdout ---\n%s\n--- stderr ---\n%s\n" % (rc, out, err))
        rows.append((name, st, note(blob)))
        print("%-30s %-18s %s" % (name, st, rows[-1][2]), flush=True)

    # Вердикт-контракт: `PASS` и `PASS+SKIP` — РАЗНЫЕ исходы. Прежний счётчик
    # (`startswith("PASS")`) сливал их в «PASS: 52 из 52», то есть пропущенная
    # проверка выглядела выполненной — это маскирование. Но и красить шаг из-за
    # `PASS+SKIP` нельзя: платформенно-опциональные ветки (трей в
    # `ex21_tray_sysinfo.rs:122`, зафиксированный в MAP-SYS молчаливый пропуск)
    # делают легальный пропуск на конкретной ОС, и ложно-красный шаг всегда
    # кончается тем, что кто-то добавляет continue-on-error. Значит пропуск
    # обязан быть отдельной, названной и посчитанной строкой сводки.
    ok = sum(1 for r in rows if r[1] == "PASS")
    skipped = [r[0] for r in rows if r[1] == "PASS+SKIP"]
    lines = ["EXAMPLES RUN — %s" % __file__, ""]
    for r in rows:
        lines.append("%-30s %-18s %s" % r)
    lines.append("")
    lines.append("PASS: %d  PASS+SKIP: %d  всего записей: %d" % (ok, len(skipped), len(rows)))
    if skipped:
        lines.append("НЕ ПРОВЕРЕНО (в выводе есть [skip]): " + ", ".join(skipped))
    io.open(SUMMARY, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
    print("\nитог: PASS %d, PASS+SKIP %d из %d; сводка — %s"
          % (ok, len(skipped), len(rows), SUMMARY))
    if skipped:
        print("НЕ ПРОВЕРЕНО (в выводе есть [skip]): " + ", ".join(skipped))
    bad = [r for r in rows if r[1] not in ("PASS", "PASS+SKIP")]
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
