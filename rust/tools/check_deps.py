#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""check_deps.py — гейт нулевых внешних зависимостей Rust-слоя.

SDK обязан не тянуть ничего из crates.io: `forma`/`forma-macros` живут только на
std, `forma-sys` — на std + линковку ядра. Проверка механическая и не читает
`cargo tree` (тот требует сети для индекса): в `Cargo.lock` пакет считается
внешним, если у него есть поле `source` — у path-пакетов его нет.

Состав манифестов НЕ задаётся списком в этом файле: он выводится из
`[workspace] members` в `rust/Cargo.toml` и сверяется с каталогами на диске.
Ручной список расходится с reality молча — добавленный в workspace crate просто
переставал проверяться.

Что валит гейт (каждый пункт — отдельный класс отказа, с именем и ожиданием):
  D-MEMBER-NOMANIFEST  объявленный member без `Cargo.toml`;
  D-MEMBER-DISK        crate на диске не объявлен в `[workspace] members`
                       (или объявлен вне `rust/probes`, где допустимы только
                       самодостаточные мини-crate зондов со своим `[workspace]`);
  D-WORKSPACE-EMPTY    `[workspace] members` пуст или не разбирается;
  D-LOCK-EMPTY         `Cargo.lock` есть, но `[[package]]` в нём ноль —
                       пустой инвентарь неотличим от чистого;
  D-LOCK-SHAPE         набор path-пакетов в lock не совпадает с именами пакетов
                       workspace (вырезанный/подделанный lock);
  D-EXTERNAL           любой пакет в lock с полем `source` — внешняя зависимость;
  D-MANIFEST-DEP       `[…dependencies]` любого вида (включая `[target.…]` и
                       `[dependencies.x]`) называет пакет вне workspace;
  D-PATCH              `[patch]`/`[replace]` в манифесте члена ИЛИ в корневом
                       `rust/Cargo.toml` — обходной канал к внешнему регистру, в
                       dependency-free SDK его быть не может;
  (там же)             `[workspace.dependencies]` корня с внешним пакетом — наследуется
                       членами через `workspace = true` и потому валит D-MANIFEST-DEP.

Выход: $RUST_GATES_DIR/DEPS.log (по умолчанию build/rust-gates), код возврата 0
только при пустых всех множествах отказа И непустом инвентаре.

Запуск: python rust/tools/check_deps.py [--rust DIR]
"""
import argparse
import io
import sys
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
GATES = os.environ.get('RUST_GATES_DIR') or os.path.join(REPO, 'build', 'rust-gates')
# Каталоги, которые никогда не бывают членами workspace: сборочные деревья и
# служебные папки. `probes` — выход prop_matrix.py, там лежат изолированные
# мини-crate со СВОИМ `[workspace]`; вне probes самодостаточный workspace —
# признак crate'а, спрятанного от members.
NON_CRATE_DIRS = {'target', 'probes', 'docs', 'tools', '.git', '__pycache__'}
# Секция-заголовок, после которого идут зависимости: `[dependencies]`,
# `[dev-dependencies]`, `[build-dependencies]`, `[target.'cfg(..)'.dependencies]`,
# а также табличная форма `[dependencies.foo]`. Прежний шаблон
# `^\[(?:[a-z.]*)?dependencies\]` не видел ни кавычек со скобками в target-секциях,
# ни табличной формы — зависимость могла прятаться именно там.
DEP_SECT = re.compile(r"^\s*\[\s*[^\]]*?dependencies\s*\]\s*$")
DEP_TABLE = re.compile(r"^\s*\[\s*([^\]]*?)dependencies\s*\.\s*([^.\]]+)\s*\]\s*$")


# Консоль Windows в cp1251 не печатает кириллицу: поток переводится на UTF-8
# (лог шага пишется в файл той же кодировкой), ср. rust/tools/gates.py.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")


def _read(path):
    return io.open(path, encoding='utf-8', errors='replace').read()


def _table_body(text, table):
    """Строки тела секции `[table]` до следующей секции того же уровня."""
    out, seen = [], False
    for ln in text.splitlines():
        st = ln.strip()
        if st.startswith('[') and not st.startswith('[['):
            name = st.strip('[]').strip().strip('"')
            if seen:
                break
            seen = (name == table)
            continue
        if seen:
            out.append(ln)
    return out


def workspace_members(root_manifest):
    """`[workspace] members` из корневых слов `rust/Cargo.toml`.

    Мини-парсер TOML на stdlib: массив может быть записан в строку или столбиком,
    поэтому берётся текст от `members` до закрывающей скобки и вырезаются
    кавычки. Пустой/неразобранный массив возвращается как [] — вызывающий код
    обязан отличить его от успеха (D-WORKSPACE-EMPTY).
    """
    if not os.path.isfile(root_manifest):
        return []
    body = _table_body(_read(root_manifest), 'workspace')
    text = '\n'.join(body)
    m = re.search(r"^\s*members\s*=\s*\[", text, re.M)
    if not m:
        return []
    rest = text[m.end():]
    close = rest.find(']')
    if close < 0:
        return []
    return [x for x in re.findall(r'"([^"]*)"', rest[:close])]


def workspace_excludes(root_manifest):
    if not os.path.isfile(root_manifest):
        return []
    text = '\n'.join(_table_body(_read(root_manifest), 'workspace'))
    m = re.search(r"^\s*exclude\s*=\s*\[", text, re.M)
    if not m:
        return []
    rest = text[m.end():]
    close = rest.find(']')
    return [] if close < 0 else re.findall(r'"([^"]*)"', rest[:close])


def package_name(manifest):
    """`[package] name` манифеста; None — секции пакета нет (virtual manifest)."""
    if not os.path.isfile(manifest):
        return None
    for ln in _table_body(_read(manifest), 'package'):
        m = re.match(r"\s*name\s*=\s*\"([^\"]*)\"", ln)
        if m:
            return m.group(1)
    return None


def has_own_workspace(manifest):
    text = _read(manifest)
    return bool(re.search(r"^\s*\[workspace\]\s*$", text, re.M))


def declares_patch(manifest):
    """Заголовки `[patch…]`/`[replace…]` — печатается ровно найденный заголовок."""
    return sorted({m.group(0).strip() for m in
                   re.finditer(r"^\s*\[\s*(?:patch|replace)\b[^\]\n]*\]", _read(manifest), re.M)})


def disk_manifests(rust):
    """Все `Cargo.toml` под rust/ кроме сборочных деревьев."""
    found = []
    for dirpath, dirnames, filenames in os.walk(rust):
        dirnames[:] = [d for d in dirnames
                       if d not in NON_CRATE_DIRS and not d.startswith('target')]
        if 'Cargo.toml' in filenames:
            found.append(os.path.normpath(os.path.join(dirpath, 'Cargo.toml')))
    return sorted(found)


def lock_packages(lock):
    if not os.path.exists(lock):
        return None
    pkgs, cur = [], None
    for line in io.open(lock, encoding='utf-8', errors='replace'):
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


def manifest_deps(manifest):
    """Имена зависимостей во всех dependency-секциях манифеста."""
    if not os.path.isfile(manifest):
        return []
    names, in_dep, sect = [], False, ''
    for line in io.open(manifest, encoding='utf-8', errors='replace'):
        st = line.strip()
        if st.startswith('['):
            mt = DEP_TABLE.match(st)
            if mt:
                # `[dependencies.foo]` — имя прямо в заголовке.
                sect = st.strip('[] ').split('.', 1)[0]
                names.append((sect, mt.group(2).strip('"')))
                in_dep = True
                continue
            in_dep = bool(DEP_SECT.match(st))
            sect = st.strip('[] ').lower() if in_dep else ''
            continue
        if not in_dep or not st or st.startswith('#'):
            continue
        name = st.split('=', 1)[0].strip().strip('"')
        if name:
            names.append((sect, name))
    return names


def collect(rust):
    """Инвентарь + все отказы. Возвращает (строки отчёта, ошибки, инвентарь)."""
    root_manifest = os.path.join(rust, 'Cargo.toml')
    lock = os.path.join(rust, 'Cargo.lock')
    errs = []
    members = workspace_members(root_manifest)
    excludes = set(workspace_excludes(root_manifest))
    lines = ['корень workspace: %s' % root_manifest]
    lines.append('[workspace] members: %s' % (', '.join(members) or '(пусто)'))
    if not os.path.isfile(root_manifest):
        errs.append('D-MEMBER-NOMANIFEST  %s: корневой манифест workspace не найден' % root_manifest)
    elif not members:
        errs.append('D-WORKSPACE-EMPTY    %s: `[workspace] members` пуст или не разобран — '
                    'инвентарь манифестов нулевой, проверять нечего' % root_manifest)

    member_paths = []
    for rel in members:
        p = os.path.normpath(os.path.join(rust, rel.replace('/', os.sep)))
        if not os.path.isfile(os.path.join(p, 'Cargo.toml')):
            errs.append('D-MEMBER-NOMANIFEST  %s: member `%s` объявлен в [workspace] members, '
                        'но %s отсутствует' % (root_manifest, rel, os.path.join(rel, 'Cargo.toml')))
            continue
        member_paths.append(p)

    names = {}
    for p in member_paths:
        rel = os.path.relpath(p, rust).replace('\\', '/')
        nm = package_name(os.path.join(p, 'Cargo.toml'))
        if not nm:
            errs.append('D-MEMBER-NOMANIFEST  %s/Cargo.toml: нет `[package] name` — пакет '
                        'нельзя опознать в Cargo.lock' % rel)
            continue
        names[nm] = rel

    dm = disk_manifests(rust)
    root_real = os.path.normpath(root_manifest)
    member_set = {os.path.normpath(p) for p in member_paths}
    for p in dm:
        if os.path.normpath(p) == root_real:
            continue
        rel = os.path.relpath(os.path.dirname(p), rust).replace('\\', '/')
        if os.path.normpath(os.path.dirname(p)) in member_set:
            continue
        if rel in excludes:
            errs.append('D-MEMBER-DISK        %s: crate на диске, но исключён через '
                        '[workspace] exclude — зависимость вне проверок' % rel)
            continue
        if has_own_workspace(p):
            if rel.startswith('probes'):
                continue  # изолированный мини-crate зонда — вне workspace по замыслу
            errs.append('D-MEMBER-DISK        %s/Cargo.toml: собственный [workspace] вне '
                        'rust/probes — crate скрыт от [workspace] members' % rel)
            continue
        errs.append('D-MEMBER-DISK        %s/Cargo.toml: crate на диске не объявлен в '
                    '[workspace] members (%s)' % (rel, ', '.join(members) or 'пусто'))
    lines.append('манифестов на диске (кроме сборочных деревьев): %d %s'
                 % (len(dm), [os.path.relpath(x, rust).replace('\\', '/') for x in dm]))

    if not member_paths and members:
        errs.append('D-WORKSPACE-EMPTY    %s: из %d member'
                    'ов не найден ни один читаемый манифест' % (root_manifest, len(members)))

    # --- Cargo.lock -------------------------------------------------------
    pkgs = lock_packages(lock)
    if pkgs is None:
        errs.append('D-LOCK-EMPTY         %s: отсутствует — сгенерируйте '
                    '`cargo generate-lockfile --offline` в %s до прогона гейта' % (lock, rust))
        pkgs = []
    elif not pkgs:
        errs.append('D-LOCK-EMPTY         %s: ни одного `[[package]]` — пустой lock '
                    'неотличим от чистого, инвентарь нулевой' % lock)
    external = sorted({p.get('name', '?') for p in pkgs if p.get('source')})
    if pkgs and external:
        errs.append('D-EXTERNAL           %s: пакеты с `source` (из индекса) — SDK обязан '
                    'жить без внешних зависимостей: %s' % (lock, ', '.join(external)))
    local = sorted({p.get('name', '?') for p in pkgs if not p.get('source')})
    lines.append('пакетов в lock: %d (path: %s)' % (len(pkgs), ', '.join(local) or '(нет)'))
    lines.append('пакетов с `source` (внешние из индекса): %d %s' % (len(external), external))
    if pkgs:
        missing_lock = sorted(set(names) - set(local))
        extra_lock = sorted(set(local) - set(names))
        if missing_lock:
            errs.append('D-LOCK-SHAPE         %s: пакеты workspace отсутствуют в lock: %s'
                        % (lock, ', '.join(missing_lock)))
        if extra_lock:
            errs.append('D-LOCK-SHAPE         %s: path-пакеты в lock, которых нет среди '
                        'members: %s' % (lock, ', '.join(extra_lock)))

    # --- манифесты --------------------------------------------------------
    bad = 0
    scanned = 0
    # Корневой манифест virtual (своих пакетов у него нет), поэтому в список `names`
    # он не входит — а `[patch]`/`[replace]` и `[workspace.dependencies]` действуют
    # отсюда на весь workspace. Прежний гейт корень не читал вовсе.
    if os.path.isfile(root_manifest):
        for tag in declares_patch(root_manifest):
            errs.append('D-PATCH              %s: секция %s — канал к внешнему регистру, '
                        'действует на весь workspace' % (root_manifest, tag))
        for sect, dep in manifest_deps(root_manifest):
            if dep not in names:
                errs.append('D-MANIFEST-DEP       %s: `[workspace]`-зависимость `%s` '
                            '(секция [%s]) вне workspace — члены, наследующие её через '
                            '`workspace = true`, получают внешнюю crate' %
                            (root_manifest, dep, sect))
                bad += 1
    for rel in sorted(names.values()):
        p = os.path.join(rust, rel.replace('/', os.sep), 'Cargo.toml')
        scanned += 1
        for tag in declares_patch(p):
            errs.append('D-PATCH              %s: секция %s — канал к внешнему регистру '
                        'в dependency-free SDK' % (rel, tag))
        for sect, dep in manifest_deps(p):
            if dep not in names:
                errs.append('D-MANIFEST-DEP       %s: зависимость `%s` (секция [%s]) вне '
                            'workspace; пакеты workspace: %s'
                            % (rel, dep, sect, ', '.join(sorted(names)) or '(нет)'))
                bad += 1
    lines.append('манифестов проверено: %d' % scanned)
    lines.append('объявленных зависимостей вне workspace: %d' % bad)
    if scanned and not member_paths:
        errs.append('D-WORKSPACE-EMPTY    ни одного манифеста member не проверено')
    return lines, errs, {'members': members, 'packages': sorted(names), 'lock_pkgs': len(pkgs),
                         'external': external, 'manifests_scanned': scanned}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rust', default=RUST,
                    help='корень rust-дерева для проверки (по умолчанию — у своего репозитория)')
    a = ap.parse_args()
    rust = os.path.abspath(a.rust)
    lines, errs, inv = collect(rust)
    # Условие PASS: пустой инвентарь — не успех. `not errs` само по себе пропустило
    # бы пустой Cargo.lock и пустой список манифестов (мут-тест 27.12: rc=0).
    ok = not errs and (inv['lock_pkgs'] > 0) and (inv['manifests_scanned'] > 0) \
        and (inv['packages'] or inv['lock_pkgs'])
    lines.append('внешних пакетов: %d' % len(inv['external']))
    lines.append('отказов: %d' % len(errs))
    for e in errs:
        lines.append('  ' + e)
    lines.append('VERDICT: %s' % ('PASS' if ok else 'FAIL'))
    txt = '\n'.join(lines) + '\n'
    os.makedirs(GATES, exist_ok=True)
    io.open(os.path.join(GATES, 'DEPS.log'), 'w', encoding='utf-8',
            newline='\n').write(txt)
    print(txt)
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
