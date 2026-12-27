#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""safemap.py — механически строит build/rust-gates/SAFE-MAP.txt для coverage.py.

Для каждого публичного (или pub(crate)) элемента безопасного слоя ищутся вызовы
`f::<импорт>` внутри его тела; результат — пары `c_name<TAB>crate::path`. Карта
выводится из исходников, а не пишется руками: она обязана обновляться вместе с
слоем, иначе покрытие врёт.

Ограничение метода (честно): вложенные замыкания приписываются внешней функции,
а генераторы (gen_*.rs) дают имена по шаблону, поэтому для них путь указывается
по факту объявления. Точечная сверка — покрывающим тестом, а не комментарием.
"""
import io
import os
import re
import json

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
SRC = os.path.join(RUST, 'forma', 'src')
AUD = os.environ.get("RUST_GATES_DIR") or os.path.join(REPO, 'build', 'rust-gates')

FN = re.compile(r'^\s*(?:pub(?:\([^)]*\))?\s+)?(?:const\s+|unsafe\s+)*fn\s+(\w+)')
IMPL = re.compile(r'^\s*impl(?:\s*<[^>]*>)?\s+(?:\w+\s+for\s+)?(\w+)')
MOD = re.compile(r'^\s*(?:pub(?:\([^)]*\))?\s+)?mod\s+(\w+)\s*\{?')
CALL = re.compile(r'\bf::([a-z_0-9]+)\s*(?:::|\()')

# Эквивалентности, закреплённые контрактом заголовка, а не буквальным вызовом.
# Печатаются в карте с суффиксом `=экв`, чтобы алиас не выглядел обнаруженным в
# коде вызовом: покрытие обязано быть проверяемым, а не правдоподобным.
EQUIV = {
    # forma_window.h:216-217: `forma_window_post(w, fn, ud)` определена как
    # `forma_window_post_with_dtor(w, fn, NULL, ud)`; слой публикует единый мост
    # `FormaWindow::post`, который всегда несёт dtor коробки.
    'forma_window_post': 'forma::window::FormaWindow::post',
}


def build():
    out = {}
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith('.rs'):
            continue
        mod = fn[:-3]
        cur = mod
        impl = ''
        path = os.path.join(SRC, fn)
        for line in io.open(path, encoding='utf-8'):
            m = IMPL.match(line)
            if m:
                impl = m.group(1)
                cur = None
                continue
            m = FN.match(line)
            if m:
                name = m.group(1)
                cur = f'{impl}::{name}' if impl else name
                # Однострочные тела (`pub fn x() { unsafe { f::y() } }`) сканируются
                # сразу: иначе владелец теряется и покрытие занижается.
                for c in CALL.findall(line):
                    if not c.startswith('FORMA'):
                        out.setdefault(c, set()).add(f'{mod}::{name}')
                continue
            m = MOD.match(line)
            if m and not line.rstrip().endswith(';'):
                impl = ''
                cur = None
                continue
            if cur is None:
                continue
            for c in CALL.findall(line):
                if c.startswith('FORMA'):
                    continue
                key = c
                val = f'forma::{mod}::{cur}'
                out.setdefault(key, set()).add(val)
    for k, v in EQUIV.items():
        out.setdefault(k, set()).add(v + '=экв')
    return out


def main():
    os.makedirs(AUD, exist_ok=True)
    m = build()
    with io.open(os.path.join(AUD, 'SAFE-MAP.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for k in sorted(m):
            for v in sorted(m[k]):
                f.write(f'{k}\t{v}\n')
    json.dump({k: sorted(v) for k, v in m.items()},
              io.open(os.path.join(AUD, 'SAFE-MAP.json'), 'w', encoding='utf-8', newline='\n'),
              ensure_ascii=False, indent=1)
    print('карта: %d имён, %d связей' % (len(m), sum(len(v) for v in m.values())))


if __name__ == '__main__':
    main()
