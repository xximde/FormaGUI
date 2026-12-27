#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""coverage.py — карта покрытия публичного C API зеркалом forma-sys.

Для каждой `FORMA_API` прототипы из заголовков ядра: заголовок, имя,
сигнатура, группа по префиксу, присутствие в bindings.rs. Плюс итоговые счётчики.
Владение Rust-safe-слоем добавляется в колонку safe_layer из
build/rust-gates/SAFE-MAP.txt (пары `c_name<TAB>safe_item`), чтобы карту можно
было достраивать по ходу развития слоя.

Источник заголовков — production-репо (`src/includes/forma`): зеркало обязано
идти за реальным API, а не за копией. База гейта равна числу экспортов в
`tests/exports/`, поэтому расхождение добавления/удаления функции в C API ловится
здесь, а не молча.
"""
import io
import sys
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
AUD = os.path.join(REPO, 'build', 'rust-gates')
HDRS = os.path.join(REPO, 'src', 'includes', 'forma')
BIND = os.path.join(RUST, 'forma-sys', 'src', 'bindings.rs')

GROUPS = [
    ('forma_window', 'окно'), ('forma_popup', 'popup'), ('forma_floatwin', 'floatwin'),
    ('forma_widget', 'виджет (общее)'), ('forma_ui', 'декларативный слой (FUI)'),
    ('forma_button', 'виджет: кнопка'), ('forma_label', 'виджет: метка'),
    ('forma_checkbox', 'виджет: чекбокс'), ('forma_switch', 'виджет:.switch'),
    ('forma_slider', 'виджет: слайдер'), ('forma_input', 'виджет: input'),
    ('forma_spinner', 'виджет: spinner'), ('forma_image', 'image'),
    ('forma_recycler', 'recycler'), ('forma_progress', 'progress'),
    ('forma_separator', 'separator'), ('forma_box', 'box'),
    ('forma_tooltip', 'tooltip'), ('forma_font', 'шрифты'), ('forma_diag', 'диагностика'),
    ('forma_clipboard', 'clipboard'), ('forma_screen', 'screen'), ('forma_tray', 'tray'),
    ('forma_dialog', 'dialog'), ('forma_event', 'события'), ('forma_version', 'версия'),
    ('forma_', 'прочее C API'),
]


# Консоль Windows в cp1251 не печатает кириллицу: поток переводится на UTF-8
# (лог шага пишется в файл той же кодировкой), ср. rust/tools/gates.py.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

def group(nm):
    for pre, g in GROUPS:
        if nm.startswith(pre):
            return g
    return 'прочее'


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', ' ', text)


def main():
    os.makedirs(AUD, exist_ok=True)
    safe = {}
    p = os.path.join(AUD, 'SAFE-MAP.txt')
    if os.path.exists(p):
        for line in io.open(p, encoding='utf-8'):
            if '\t' in line:
                a, b = line.rstrip('\n').split('\t', 1)
                safe[a] = b
    rs = io.open(BIND, encoding='utf-8').read()
    mirr = set(re.findall(r'pub fn (\w+)', rs))
    rows = []
    for h in sorted(os.listdir(HDRS)):
        if not h.endswith('.h'):
            continue
        txt = strip_comments(io.open(os.path.join(HDRS, h), encoding='utf-8',
                                     errors='replace').read())
        txt = re.sub(r'\\\s*\n\s*', ' ', txt)
        for m in re.finditer(r'\bFORMA_API\s+([\w\s\*]+?)\s*\b(forma_\w+)\s*\(([^;]*)\)\s*;', txt):
            ret, nm, args = ' '.join(m.group(1).split()), m.group(2), ' '.join(m.group(3).split())
            rows.append((h, nm, ret + ' ' + nm + '(' + args + ')', group(nm),
                         'да' if nm in mirr else 'НЕТ', safe.get(nm, '')))
    names = [r[1] for r in rows]
    dup = sorted({n for n in names if names.count(n) > 1})
    missing = [r for r in rows if r[4] == 'НЕТ']
    extra = sorted(mirr - set(names))
    out = [u'Карта покрытия публичного C API ↔ forma-sys']
    out.append(u'прототипов FORMA_API: %d' % len(rows))
    out.append(u'уникальных имён:       %d' % len(set(names)))
    out.append(u'дубликатов имён:       %d %s' % (len(dup), dup[:8]))
    out.append(u'нет в зеркале:         %d %s' % (len(missing), [r[1] for r in missing][:8]))
    out.append(u'лишних в зеркале:      %d %s' % (len(extra), extra[:8]))
    out.append(u'заполнено safe_layer:  %d' % sum(1 for r in rows if r[5]))
    # Код возврата обязателен: без него в CI «успех» значил бы только «скрипт не
    # упал», а пустая карта или полное расхождение выглядели бы как PASS.
    ok = not (dup or missing or extra)
    out.append(u'VERDICT: %s' % ('PASS' if ok else 'FAIL'))
    txt = chr(10).join(out) + chr(10)
    io.open(os.path.join(AUD, 'COVERAGE.log'), 'w', encoding='utf-8', newline=chr(10)).write(txt)
    csv = [u'header,c_name,c_signature,group,in_sys,safe_layer']
    for r in rows:
        csv.append(','.join('"%s"' % c.replace('"', "'") for c in r))
    io.open(os.path.join(AUD, 'COVERAGE.csv'), 'w', encoding='utf-8', newline=chr(10)).write(chr(10).join(csv) + chr(10))
    print(txt)
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
