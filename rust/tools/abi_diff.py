#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""abi_diff.py — гейт соответствия ABI: forma-sys против продакшн-заголовков C.

Вход: build/rust-gates/abi_c.txt (вывод собранного tools/abi_probe.c) и
build/rust-gates/abi_rust.txt (вывод `cargo run -p forma-sys --example abi_dump`).
Выход: build/rust-gates/ABI-MATRIX.log — построчное сравнение size/align/offset и
код возврата гейта.

Скрипт не собирает и не запускает дампы: их снятие — шаг прогона (CI или
локально), иначе лог мог бы описывать артефакты неизвестного происхождения.
Версии тулчейна в шапке берутся из фактических вызовов `rustc -V` и `$CC
--version`; то, что определить не удалось, печатается как `?`, а не как значение
из прошлого прогона.
"""
import io
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
AUD = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, 'build', 'rust-gates')


# Консоль Windows в cp1251 не печатает кириллицу: поток переводится на UTF-8
# (лог шага пишется в файл той же кодировкой), ср. rust/tools/gates.py.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

def toolver(cmd):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True,
                           encoding='utf-8', errors='replace')
    except OSError:
        return '?'
    line = ((r.stdout or '') + (r.stderr or '')).strip().splitlines()
    return line[0] if line else '?'


def load(path):
    """Дамп одной стороны -> {(тег, имя, участник): значение}.

    Теги: `S` размер/выравнивание, `F` смещение поля, `D` значение
    генерируемой константы, `Z` строковая константа, `X` значение C-only
    (сверку ведёт conform.py по реестру, поэтому в сравнение сторон не входит).
    """
    if not os.path.exists(path):
        sys.exit('нет %s — сначала снимите дамп ABI этой стороны' % path)
    d = {}
    for raw in io.open(path, encoding='utf-8', errors='replace'):
        p = raw.strip().split('|')
        if len(p) < 2:
            continue
        tag = p[0]
        if tag in ('S', 'F') and len(p) == 4:
            d[(tag, p[1], p[2] if tag == 'F' else '')] = \
                (p[2] + '/' + p[3]) if tag == 'S' else p[3]
        elif tag in ('D', 'X', 'Z') and len(p) == 3:
            d[(tag, p[1], '')] = p[2]
    return d


def same(k, a, b):
    """Сравнение записи дампа: числа с допуском, остальное — строки.

    Вещественные константы (f32) печатаются в фиксированном формате, поэтому
    их сравнение обязано быть числовым: repr двух одинаковых float различается
    на последней цифре, и строковое сравнение давало бы ложные расхождения.
    """
    if k[0] == 'D':
        try:
            x, y = float(a), float(b)
        except ValueError:
            return a == b
        return abs(x - y) <= max(1e-9, abs(x) * 1e-9)
    return a == b


def main():
    c = load(os.path.join(AUD, 'abi_c.txt'))
    r = load(os.path.join(AUD, 'abi_rust.txt'))
    # X| — значения unsoldered C-макросов, которых в Rust нет по замыслу; их
    # сверяет conform.py по реестру, здесь они не считаются расхождением.
    xonly = {k for k in c if k[0] == 'X'}
    c = {k: v for k, v in c.items() if k[0] != 'X'}
    only_c = sorted(set(c) - set(r))
    only_r = sorted(set(r) - set(c))
    bad = []
    for k in sorted(set(c) & set(r)):
        if not same(k, c[k], r[k]):
            bad.append((k, c[k], r[k]))
    sizes = sum(1 for k in c if k[0] == 'S')
    offs = sum(1 for k in c if k[0] == 'F')
    consts = sum(1 for k in c if k[0] in ('D', 'Z'))
    out = []
    out.append('ABI-гейт forma-sys ↔ продакшн-заголовки (целевая тройка: %s)'
               % toolver(['rustc', '-V']))
    out.append('заголовки C: %s (production HEAD %s)'
               % (os.path.join(REPO, 'src', 'includes', 'forma').replace('\\', '/'),
                  toolver(['git', '-C', REPO, 'rev-parse', '--short', 'HEAD'])))
    out.append('компилятор C: %s' % toolver([os.environ.get('CC', 'gcc'), '--version']))
    out.append('Rust: %s, repr(C) из rust/forma-sys/src/bindings.rs' % toolver(['rustc', '-V']))
    out.append('')
    out.append('проверено типов (size+align): %d' % sizes)
    out.append('проверено смещений полей:   %d' % offs)
    out.append('сверено значений D|Z (в C):  %d' % consts)
    out.append('C-only значений X|:          %d' % len(xonly))
    out.append('есть только в C:            %d' % len(only_c))
    out.append('есть только в Rust:         %d' % len(only_r))
    out.append('расхождений:                %d' % len(bad))
    out.append('')
    for k, a, b in bad[:80]:
        out.append('RAZNOGLASIE %s|%s|%s: C=%s Rust=%s' % (k[0], k[1], k[2], a, b))
    for k in only_c[:40]:
        out.append('NET_V_RUST  %s' % '|'.join(k))
    for k in only_r[:40]:
        out.append('NET_V_C     %s' % '|'.join(k))
    out.append('')
    ok = not (bad or only_c or only_r) and sizes > 0 and offs > 0 and consts > 0
    # Пустой дамп — не «совпадение пустых множеств», а снятый не тем прогоном вход.
    out.append('VERDIKT: %s' % ('PASS' if ok else 'FAIL'))
    txt = chr(10).join(out) + chr(10)
    os.makedirs(AUD, exist_ok=True)
    io.open(os.path.join(AUD, 'ABI-MATRIX.log'), 'w', encoding='utf-8',
            newline=chr(10)).write(txt)
    sys.stdout.write(txt)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
