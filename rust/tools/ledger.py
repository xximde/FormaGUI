#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""ledger.py — реестр ручных адаптаций safe-слоя к C API.

Смысл: любое отступление от автоматической генерации (не сгенерированная
константа, поле, отданное вручную, обёртка без пары) обязано быть названо
явно, с классом и ссылкой на место в Rust. Реестр — не оправдание, а данные:
`conform.py` проверяет в обе стороны

  * каждая молча пропущенная конструкция C имеет здесь строку;
  * каждая строка здесь ссылается на живой символ C (иначе строка устарела)
    и на непустую строку Rust (иначе ссылка указывает в никуда);
  * неиспользованная строка — ошибка: список исключений не имеет права
    обрастать мёртвыми записями.

Формат — TSV, колонки: id, class, c_symbol, c_location, rust_evidence, reason.
`rust_evidence` — `путь:строка` или `путь:строка-выражение` (для сверки
значений констант). Разделитель колонок — таб; `#` с начала строки — комментарий.
"""
from __future__ import annotations

import io
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.abspath(os.path.join(HERE, '..'))
ROOT = os.path.abspath(os.path.join(RUST, '..'))
LEDGER = os.path.join(HERE, 'LEDGER.tsv')

COLUMNS = ['id', 'class', 'c_symbol', 'c_location', 'rust_evidence', 'reason']

# Закрытый словарь классов. Новый класс = новое правило в conform.py; молча
# расширять список нельзя, иначе реестр превращается в свалку.
CLASSES = {
    'constant-manual': 'значение C-константы живёт в Rust вручную; гейт сверяет '
                       'его с дампом C',
    'constant-not-needed': 'C-константа не нужна слою (служебная, дубль другого '
                           'механизма)',
    'handler-field': 'поле-указатель на функцию: обработка через trampoline и '
                     'Store, не генерируется',
    'opaque-type': 'непрозрачный или платформенный тип аргумента/поля (FILE*, '
                   'void*, вариадика)',
    'manual-wrapper': 'обёртка написана руками вместо генерации',
    'no-rust-analog': 'у символа C нет корректного аналога в Rust',
    'field-not-transmitted': 'поле C-структуры намеренно не передаётся (padding, '
                             'reserved, trailing array, алиас union)',
    'manual-converter': 'конвертация всей структуры сделана руками; поле покрыто '
                        'этим кодом',
}

_ID_RE = re.compile(r'^[a-z0-9][a-z0-9-]*$')
_SYM_RE = re.compile(r'^[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z_][A-Za-z0-9_]*)?$')


def load(path=LEDGER):
    """-> (rows, errors). rows: список dict по COLUMNS."""
    rows, errs = [], []
    if not os.path.exists(path):
        return rows, ['реестр не найден: %s' % path]
    seen = set()
    header_skipped = False
    for i, line in enumerate(io.open(path, encoding='utf-8').read().split('\n'), 1):
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        parts = line.split('\t')
        if not header_skipped and [p.strip() for p in parts] == COLUMNS:
            header_skipped = True      # строка имён колонок — документация, не запись
            continue
        if len(parts) != len(COLUMNS):
            errs.append('%s:%d: ожидалось %d колонок, найдено %d'
                        % (os.path.basename(path), i, len(COLUMNS), len(parts)))
            continue
        row = dict(zip(COLUMNS, [p.strip() for p in parts]))
        row['_line'] = i
        if not _ID_RE.match(row['id']):
            errs.append('%s:%d: id %r не slug' % (os.path.basename(path), i, row['id']))
        if row['id'] in seen:
            errs.append('%s:%d: повтор id %r' % (os.path.basename(path), i, row['id']))
        seen.add(row['id'])
        if row['class'] not in CLASSES:
            errs.append('%s:%d: класс %r вне словаря (%s)'
                        % (os.path.basename(path), i, row['class'],
                           ', '.join(sorted(CLASSES))))
        if not _SYM_RE.match(row['c_symbol']):
            errs.append('%s:%d: c_symbol %r не C-имя (Type или Type.field или func)'
                        % (os.path.basename(path), i, row['c_symbol']))
        if not row['c_location']:
            errs.append('%s:%d: пуст c_location' % (os.path.basename(path), i))
        if not row['rust_evidence']:
            errs.append('%s:%d: пуст rust_evidence' % (os.path.basename(path), i))
        if len(row['reason']) < 12:
            errs.append('%s:%d: обоснование короче 12 символов' % (os.path.basename(path), i))
        rows.append(row)
    return rows, errs


def by_symbol(rows):
    out = {}
    for r in rows:
        out.setdefault(r['c_symbol'], []).append(r)
    return out


REF_RE = re.compile(r'^([^\s:]+):(\d+)(?:=([^=]+))?$')


def check_evidence(row, root=ROOT):
    """rust_evidence живёт? -> (ok, пояснение). Дополнительно, для формы
    `путь:строка=выражение`, выражение должно встречаться в этой строке."""
    ev = row['rust_evidence']
    m = REF_RE.match(ev)
    if not m:
        return False, 'форма не путь:строка[=выражение]'
    rel, ln, expr = m.group(1), int(m.group(2)), m.group(3)
    p = os.path.join(root, rel.replace('/', os.sep))
    if not os.path.exists(p):
        return False, 'файл не найден: %s' % rel
    body = io.open(p, encoding='utf-8', errors='replace').read().split('\n')
    if ln > len(body):
        return False, 'строки %d нет (файл %d строк)' % (ln, len(body))
    text = body[ln - 1]
    if not text.strip():
        return False, 'строка %d пуста' % ln
    if expr is not None and expr.strip() not in text:
        return False, 'выражение %r не найдено в %s:%d' % (expr, rel, ln)
    return True, ''


REF_RE2 = re.compile(r'([A-Za-z_][\w:]*)\s*:\s*([A-Za-z_][\w:]*)\s*=\s*([^;]+);')


def const_expr_at(path, ln):
    """Из строки `pub const NAME: T = EXPR;` достаёт EXPR (для сверки с C)."""
    body = io.open(path, encoding='utf-8', errors='replace').read().split('\n')
    if ln < 1 or ln > len(body):
        return None
    m = REF_RE2.search(body[ln - 1])
    return m.group(3).strip() if m else None


# --- вычисление Rust-выражения константы (арифметика без вызовов) -----------
_RUST_LIMITS = {'usize::MAX': (1 << 64) - 1, 'u64::MAX': (1 << 64) - 1,
                'u32::MAX': (1 << 32) - 1, 'u16::MAX': 0xFFFF, 'u8::MAX': 0xFF,
                'isize::MIN': -(1 << 63)}
_RUST_OK = re.compile(r'^[0-9A-Za-z_:.<>()\s+\-*/%&|^]+$')


def eval_rust_const(expr):
    """-> int|float|None. Только литералы, арифметика и именованные лимиты."""
    if expr is None:
        return None
    t = ' '.join(expr.split())
    t = t.replace('_self.', '').replace('self.', '')
    if not _RUST_OK.match(t):
        return None
    t = re.sub(r'\b\d[\d_]*[uif](?:8|16|32|64|128|size)\b', lambda m: m.group(0).split('u')[0].split('i')[0].split('f')[0], t)
    t = re.sub(r'(?<=\d)[uif](?:8|16|32|64|128|size)\b', '', t)
    if '.' not in t:
        # C и Rust делят целые с усечением; Python дал бы точное рациональное.
        t = t.replace('/', ' // ')
    t = t.replace('<<', '\x01').replace('>>', '\x02')
    for k, v in _RUST_LIMITS.items():
        t = t.replace(k, str(v))
    t = t.replace('\x01', '<<').replace('\x02', '>>')
    if re.search(r'[A-Za-z_]', t):
        return None
    try:
        v = eval(t, {'__builtins__': {}}, {})   # noqa: S307 — ввод ограничен regex выше
    except Exception:
        return None
    return v if isinstance(v, (int, float)) and not isinstance(v, bool) else None
