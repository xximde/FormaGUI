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
  * указанный номер (или диапазон) не выходит за границы файла;
  * ни одна строка диапазона не пуста.

Что НЕ проверяется: смысловое соответствие цитаты абзацу. Это остаётся предметом
обзора; скрипт печатает содержимое строки (`--show`), чтобы обзор сверял её, а не
угадывал.

Номера строк — единственные утверждения документации, которые стареют при каждой
чужой вставке: перед правкой ядра стоит прогнать этот гейт, он найдёт уехавшие ссылки.

Запуск (из любого каталога):
  python rust/tools/docsrefs.py            # вердикт
  python rust/tools/docsrefs.py --show     # + содержимое каждой ссылки
"""
import argparse
import io
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(os.path.dirname(__file__))))
ROOTS = ("rust",)
# CHANGELOG корня тоже ссылается на строки исходников — номер там стареет ровно так
# же, как в страницах слоя.
EXTRA = (os.path.join(REPO, "CHANGELOG.md"),)
EXTS = (".rs", ".md", ".py", ".toml", ".txt")
# ref = путь к отслеживаемому в репозитории исходнику + номер(ы) строк. Путь обязан
# содержать слэш и заканчиваться распознанным расширением — так `1.2.3:44` из
# прозы или `Cargo.lock:7` (несуществующий файл) не разбираются как ссылка.
REF = re.compile(r"(?<![\w/.-])((?:rust|src|tests|demos|docs|include|fonts)/"
                 r"[\w./+-]*?\.(?:rs|c|h|hpp|py|toml|cmake|txt|md)):(\d+)(?:-(\d+))?")
for _s in (sys.stdout, sys.stderr):
    if hasattr(_s, "reconfigure"):
        _s.reconfigure(encoding="utf-8", errors="replace")


def files():
    for extra in EXTRA:
        if os.path.isfile(extra):
            yield extra
    for base in ROOTS:
        root = os.path.join(REPO, base)
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames[:] = [d for d in dirnames
                           if d not in ("target", "target-prop", "probes", ".git", "__pycache__")]
            for fn in filenames:
                if fn.endswith(EXTS):
                    yield os.path.join(dirpath, fn)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--show", action="store_true", help="печатать содержимое ссылок")
    a = ap.parse_args()
    cache = {}
    bad = []
    total = 0
    for path in files():
        rel_out = os.path.relpath(path, REPO).replace("\\", "/")
        try:
            lines = io.open(path, encoding="utf-8", errors="replace").read().splitlines()
        except OSError as e:
            bad.append((rel_out, 0, "-", "не читается: %s" % e))
            continue
        for no, line in enumerate(lines, 1):
            for m in REF.finditer(line):
                rel, start, end = m.group(1), int(m.group(2)), int(m.group(3) or m.group(2))
                total += 1
                host = os.path.join(REPO, rel.replace("/", os.sep))
                if not os.path.isfile(host):
                    bad.append((rel_out, no, m.group(0), "файла нет"))
                    continue
                if host not in cache:
                    cache[host] = io.open(host, encoding="utf-8", errors="replace").read().splitlines()
                body = cache[host]
                if start > len(body):
                    bad.append((rel_out, no, m.group(0), "строки нет (файл %d строк)" % len(body)))
                    continue
                end = min(end, len(body))
                cited = body[start - 1:end]
                if not " ".join(cited).strip():
                    bad.append((rel_out, no, m.group(0), "пустая строка"))
                    continue
                if a.show:
                    print("%-46s %-58s %s" % (rel_out, m.group(0),
                                              " ".join(x.strip() for x in cited)[:70]))
    if a.show:
        print()
    print("проверено ссылок: %d   битых: %d" % (total, len(bad)))
    for rel, no, ref, why in bad[:40]:
        print("   %-46s:%-5d %-50s %s" % (rel, no, ref, why))
    print("VERDIKT: %s" % ("PASS" if not bad else "FAIL"))
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
