#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""check_deps.py — гейт нулевых внешних зависимостей Rust-слоя.

SDK обязан не тянуть ничего из crates.io: `forma`/`forma-macros` живут только на
std, `forma-sys` — на std + линковку ядра. Проверка механическая и не читает
`cargo tree` (тот требует сети для индекса): в `Cargo.lock` пакет считается
внешним, если у него есть поле `source` — у path-пакетов его нет.

Отдельно проверяется, что манифесты не объявляют `[dependencies]` вне workspace:
lock-файл можно подделовать руками, манифесты — источник намерения.

Выход: build/rust-gates/DEPS.log, код возврата 0 только при нулевом внешнем
множестве.

Запуск: python rust/tools/check_deps.py
"""
import io
import sys
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
GATES = os.environ.get('RUST_GATES_DIR') or os.path.join(REPO, 'build', 'rust-gates')
LOCK = os.path.join(RUST, 'Cargo.lock')
MANIFESTS = ['Cargo.toml', 'forma/Cargo.toml', 'forma-sys/Cargo.toml',
             'forma-macros/Cargo.toml', 'examples/Cargo.toml']
WORKSPACE = {'forma', 'forma-sys', 'forma-macros', 'forma-examples'}
# Разрешённые секции зависимостей: у примеров есть путь на `forma`, у `forma` — на
# `forma-sys`/`forma-macros`. Внешним считается только то, чего нет в workspace.
DEP_SECT = re.compile(r'^\[(?:[a-z.]*)?dependencies\]\s*$', re.M)


# Консоль Windows в cp1251 не печатает кириллицу: поток переводится на UTF-8
# (лог шага пишется в файл той же кодировкой), ср. rust/tools/gates.py.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

def lock_packages():
    if not os.path.exists(LOCK):
        return None
    pkgs, cur = [], None
    for line in io.open(LOCK, encoding='utf-8'):
        line = line.rstrip('\n')
        if line.strip() == '[[package]]':
            if cur:
                pkgs.append(cur)
            cur = {}
        elif cur is not None and '=' in line:
            k, v = line.split('=', 1)
            cur[k.strip()] = v.strip().strip('"')
    if cur:
        pkgs.append(cur)
    return pkgs


def manifest_external():
    """Имена зависимостей в манифестах, которых нет среди пакетов workspace."""
    bad = []
    for rel in MANIFESTS:
        p = os.path.join(RUST, rel)
        if not os.path.exists(p):
            bad.append('%s: манифест не найден' % rel)
            continue
        in_dep = False
        for line in io.open(p, encoding='utf-8'):
            st = line.strip()
            if st.startswith('['):
                in_dep = bool(DEP_SECT.match(st))
                continue
            if not in_dep or not st or st.startswith('#'):
                continue
            name = st.split('=', 1)[0].strip().strip('"')
            if name and name not in WORKSPACE:
                bad.append('%s: зависимость вне workspace — %s' % (rel, name))
    return bad


def main():
    out = []
    pkgs = lock_packages()
    if pkgs is None:
        out.append('Cargo.lock отсутствует — сгенерируйте `cargo generate-lockfile --offline` '
                   'в rust/ до прогона гейта')
        external = []
        ok = False
    else:
        external = sorted({p.get('name', '?') for p in pkgs if p.get('source')})
        names = sorted({p.get('name', '?') for p in pkgs})
        out.append('пакетов в lock: %d (%s)' % (len(names), ', '.join(names)))
        ok = not external
    bad = manifest_external()
    out.append('пакетов с `source` (внешние из индекса): %d %s'
               % (len(external), external))
    out.append('объявленных зависимостей вне workspace: %d' % len(bad))
    for b in bad:
        out.append('  ' + b)
    ok = ok and not bad
    out.append('VERDICT: %s' % ('PASS' if ok else 'FAIL'))
    txt = '\n'.join(out) + '\n'
    os.makedirs(GATES, exist_ok=True)
    io.open(os.path.join(GATES, 'DEPS.log'), 'w', encoding='utf-8',
            newline='\n').write(txt)
    print(txt)
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
