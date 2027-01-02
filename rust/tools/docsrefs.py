#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""docsrefs.py — проверка ссылочных строк документации слоя (`rust/docs`, `rust/**`).

Зачем: страницы слоя доказывают утверждения ссылками на исходники ядра, Rust-слой
и собственные тесты (`rust/docs/07-events.md`, `rust/forma/src/handle.rs` и др.).
Ссылка вида `путь/файл.c:123` или `файл.rs:120-135` обязана существовать, попадать
в границы файла и не указывать на пустую строку — иначе документация ссылается на
ничто, и это молча деградировало бы при каждой вставке в ядре.

Что проверяется (механика):
  * путь существует в репозитории;
  * указанный номер (или диапазон) не выходит за границы файла — в обе стороны:
    и `start`, и `end` обязаны лежать внутри файла (клип `end` до EOF раньше
    молча проходил и выглядел как PASS);
  * хвост ссылки разбор: `файл:`, `файл:12-`, `файл:0`, `файл:9-3` — отказ, а не
    тихо проигнорированный «не формат» (`file.rs::item` — символьный якорь, он
    строчной ссылкой не считается и не проверяется);
  * ни одна строка диапазона не пуста;
  * экстрактор нашёл ссылки вообще (`проверено ссылок: 0` = отказ: так выглядит
    сломанный разбор, а не «чистая документация»);
  * каждая страница `rust/docs/*.md` содержит хотя бы одну строчную ссылку.

Что НЕ проверяется: смысловое соответствие цитаты абзацу. Это остаётся предметом
обзора; скрипт печатает содержимое строки (`--show`), чтобы обзор сверял её, а не
угадывал.

Номера строк — единственные утверждения документации, которые стареют при каждой
чужой вставке: перед правкой ядра стоит прогнать этот гейт, он найдёт уехавшие ссылки.

Выход — stdout и код возврата 0 только при полном соответствии; формат вердикта
`VERDICT: PASS|FAIL` общий для гейтов rust/tools (см. coverage.py).

Запуск (из любого каталога):
  python rust/tools/docsrefs.py            # вердикт
  python rust/tools/docsrefs.py --show     # + содержимое каждой ссылки
  python rust/tools/docsrefs.py --repo DIR # проверка копии дерева (negative control)
"""
import argparse
import io
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(os.path.dirname(__file__))))
ROOTS = ("rust",)
# CHANGELOG корня тоже ссылается на строки исходников — номер там стареет ровно так
# же, как в страницах слоя (берётся из проверяемого корня, см. files()).
REFS_DIR = "rust/docs"
EXTS = (".rs", ".md", ".py", ".toml", ".txt")
# ref = путь к отслеживаемому в репозитории исходнику + «:» + номер(а) строк. Путь
# обязан содержать слэш и заканчиваться распознанным расширением — так `1.2.3:44`
# из прозы или `Cargo.lock:7` (несуществующий файл) не разбираются как ссылка.
# Разбираем сам ПУТЬ С ДВОЕТОЧИЕМ, а номер — отдельно: прежнее склейка-выражение
# `:(\d+)(?:-(\d+))?` молча пропускал битые хвосты (`file.rs:` , `file.rs:12-`,
# `file.rs:0`), и «сломанный экстрактор» выглядел как «ссылок нет».
_PATH = (r"(?:rust|src|tests|demos|docs|include|fonts)/"
         r"[\w./+-]*?\.(?:rs|c|h|hpp|py|toml|cmake|txt|md)")
SHAPE = re.compile(r"(?<![\w/.-])(" + _PATH + r"):")
# `file.rs::item` — символьный якорь (см. rust/forma/tests/ops_dispatch.rs:41), а не
# строчная ссылка: он не проверяется этим гейтом и не считается битым.
ANCHOR = re.compile(r":")
NUM = re.compile(r"(\d+)(?:-(\d+))?")


for _s in (sys.stdout, sys.stderr):
    if hasattr(_s, "reconfigure"):
        _s.reconfigure(encoding="utf-8", errors="replace")


def files(repo):
    for extra in (os.path.join(repo, "CHANGELOG.md"),):
        if os.path.isfile(extra):
            yield extra
    for base in ROOTS:
        root = os.path.join(repo, base)
        if not os.path.isdir(root):
            continue
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames[:] = [d for d in dirnames
                           if d not in ("target", "target-prop", "probes", ".git", "__pycache__")]
            for fn in filenames:
                if fn.endswith(EXTS):
                    yield os.path.join(dirpath, fn)


def doc_pages(repo):
    """Страницы слойной документации, обязанные содержать хотя бы одну строчную ссылку.

    Множество берётся с диска, а не из списка: `rust/docs/*.md` — это и есть
    документационный слой (указатель `rust/docs/README.md`), и каждая его страница
    доказывает утверждения отсылками к исходникам. Если экстрактор не нашёл в
    странице ни одной ссылки — либо страницу разбили, либо сломался разбор
    форматов (тогда гейт «молча PASS» и есть отказ).
    """
    d = os.path.join(repo, REFS_DIR)
    if not os.path.isdir(d):
        return []
    return sorted(os.path.join(d, f) for f in os.listdir(d) if f.endswith(".md"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--show", action="store_true", help="печатать содержимое ссылок")
    ap.add_argument("--repo", default=REPO,
                    help="корень дерева для проверки (по умолчанию — репозиторий инструмента)")
    a = ap.parse_args()
    repo = os.path.abspath(a.repo)
    cache = {}
    bad = []
    total = 0
    per_file = {}
    for path in files(repo):
        rel_out = os.path.relpath(path, repo).replace("\\", "/")
        per_file[rel_out] = 0
        try:
            lines = io.open(path, encoding="utf-8", errors="replace").read().splitlines()
        except OSError as e:
            bad.append((rel_out, 0, "-", "не читается: %s" % e))
            continue
        for no, line in enumerate(lines, 1):
            for m in SHAPE.finditer(line):
                tail = line[m.end():]
                if ANCHOR.match(tail):
                    # `file.rs::item` — якорь на символ, не строчная ссылка.
                    continue
                rel = m.group(1)
                g = NUM.match(tail)
                if not g:
                    total += 1
                    per_file[rel_out] += 1
                    bad.append((rel_out, no, rel + ":",
                                "нет номера строки после `:` (формат `путь:NN[-MM]`)"
                                if tail[:1] not in ("", "-") else
                                "пустой номер строки после `:`"))
                    continue
                raw = g.group(0)
                shown = "%s:%s" % (rel, raw)
                total += 1
                per_file[rel_out] += 1
                clipped = tail[g.end():g.end() + 1] == "-"
                start, end = int(g.group(1)), int(g.group(2)) if g.group(2) else int(g.group(1))
                if clipped:
                    bad.append((rel_out, no, shown,
                                "обрывок диапазона: `%s-` без правой границы" % shown))
                    continue
                if start == 0:
                    bad.append((rel_out, no, shown, "номер строки 0 не существует"))
                    continue
                if end < start:
                    bad.append((rel_out, no, shown,
                                "обратный диапазон: end=%d < start=%d" % (end, start)))
                    continue
                host = os.path.join(repo, rel.replace("/", os.sep))
                if not os.path.isfile(host):
                    bad.append((rel_out, no, shown, "файла нет"))
                    continue
                if host not in cache:
                    cache[host] = io.open(host, encoding="utf-8", errors="replace").read().splitlines()
                body = cache[host]
                if start > len(body):
                    bad.append((rel_out, no, shown, "строки нет (файл %d строк)" % len(body)))
                    continue
                # Прежний `end = min(end, len(body))` молча подстригал хвост: ссылка
                # `file.rs:10-99999` на 12-строчный файл считалась валидной. Теперь
                # выход за EOF — отказ, а не клип.
                if end > len(body):
                    bad.append((rel_out, no, shown,
                                "конец диапазона за EOF: end=%d > %d строк" % (end, len(body))))
                    continue
                cited = body[start - 1:end]
                if not " ".join(cited).strip():
                    bad.append((rel_out, no, shown, "пустая строка"))
                    continue
                if a.show:
                    print("%-46s %-58s %s" % (rel_out, shown,
                                              " ".join(x.strip() for x in cited)[:70]))
    # Отдельный класс отказа: страница документации без единой ссылки. Считается
    # только по rust/docs — исходники и CHANGELOG права на «ноль ссылок» имеют.
    empty_pages = [os.path.relpath(p, repo).replace("\\", "/") for p in doc_pages(repo)
                   if per_file.get(os.path.relpath(p, repo).replace("\\", "/"), 0) == 0]
    if a.show:
        print()
    print("проверено ссылок: %d   битых: %d   страниц в rust/docs: %d (без ссылок: %d)"
          % (total, len(bad), len(doc_pages(repo)), len(empty_pages)))
    for rel, no, ref, why in bad[:40]:
        print("   %-46s:%-5d %-50s %s" % (rel, no, ref, why))
    if len(bad) > 40:
        print("   ... и ещё %d" % (len(bad) - 40))
    for rel in empty_pages[:10]:
        print("   %-46s        %-50s %s" % (rel, "-", "ни одной строчной ссылки на страницу"))
    if total == 0:
        print("   %-46s        %-50s %s" % ("(весь корень)", "-",
                                            "экстрактор не нашёл НИ ОДНОЙ ссылки — гейт неинформативен"))
    # Код возврата: битой ссылки, нуля ссылок или документации без ссылок достаточно
    # для отказа. `VERDIKT` прежнего вывода ничего не читало; машина — этот формат.
    ok = not bad and total > 0 and not empty_pages
    print("VERDICT: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
