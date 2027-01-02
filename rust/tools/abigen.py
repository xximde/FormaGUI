#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""abigen.py — парные дамп-программы ABI: сторона C и сторона Rust.

Формат вывода обеих программ идентичен и машинно-сравнивается tools/abi_diff.py:
    S|<Тип>|<sizeof>|<alignof>
    F|<Тип>|<поле>|<offsetof>

Источник данных — LAYOUT/CSUB, которые заполняет sysgen.py при генерации
forma-sys/src/bindings.rs. Ничего не угадывается: сравнивается ровно то,
что реально объявлено в зеркале.
"""
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sysgen  # noqa: E402

NL = chr(10)
RN = chr(92) + chr(110)  # перевод строки внутри C-литерала


def c_prologue(headers):
    L = ['/* Генерируется rust/tools/abigen.py — НЕ править руками.',
         '   Дамп ABI-представления публичных типов FormaGUI со стороны C.',
         '   C11; выравнивание выражения через __alignof__ — расширение gcc/clang.',
         '*/',
         '#include <stdio.h>',
         '#include <stddef.h>']
    for h in headers:
        L.append('#include "forma/%s"' % h)
    L += ['',
          '#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L',
          '#  define ALGN(T) ((size_t)_Alignof(T))',
          '#elif defined(__GNUC__)',
          '#  define ALGN(T) ((size_t)__alignof__(T))',
          '#else',
          '#  define ALGN(T) (offsetof(struct { char _c; T _v; }, _v))',
          '#endif',
          '#if defined(__GNUC__) || defined(__clang__)',
          '#  define ALGX(e) ((size_t)__alignof__(e))',
          '#else',
          '#  define ALGX(e) ((size_t)0)',
          '#endif',
          '',
          '#define PS(T) printf("S|" #T "|%zu|%zu' + RN + '", sizeof(T), ALGN(T))',
          '#define PF(T, F) printf("F|" #T "|" #F "|%zu' + RN + '", offsetof(T, F))',
          '',
          'int main(void) {']
    return L


def cpath(nm):
    """ (корневое C-имя, цепочка участников) для безымянного вложенного агрегата """
    parts = []
    cur = nm
    while cur in sysgen.CSUB:
        parent, member = sysgen.CSUB[cur]
        parts.append(member)
        cur = parent
    return cur, '.'.join(reversed(parts))


def emit():
    headers = sorted(f for f in os.listdir(sysgen.HDRS) if f.endswith('.h'))
    c = c_prologue(headers)
    rs = ['//! Генерируется rust/tools/abigen.py — парный дамп ABI со стороны Rust.',
          '//! Сравнение со стороной C выполняет tools/abi_diff.py.',
          'use forma_sys::*;',
          'use std::mem::{align_of, offset_of, size_of};',
          '',
          'fn main() {']
    types = 0
    fields = 0
    for nm in sorted(sysgen.LAYOUT):
        kind, flds = sysgen.LAYOUT[nm]
        types += 1
        root, chain = cpath(nm)
        if kind == 'enum' or not chain:
            c.append('    PS(%s);' % nm)
        elif chain == 'anon':
            # Безымянное объединение в C не имеет имени участника: его размер и
            # выравнивание снимаются с первого члена (все члены FormaUINode —
            # указатели, поэтому размер объединения им равен).
            first = flds[0][2]
            expr = '((%s*)0)->%s' % (root, first)
            c.append('    printf("S|%s|%%zu|%%zu' % nm + RN + '", sizeof(%s), ALGX(%s));'
                     % (expr, expr))
        else:
            expr = '((%s*)0)->%s' % (root, chain)
            c.append('    printf("S|%s|%%zu|%%zu' % nm + RN + '", sizeof(%s), ALGX(%s));'
                     % (expr, expr))
        rs.append('    println!("S|%s|{}|{}", size_of::<%s>(), align_of::<%s>());'
                  % (nm, nm, nm))
        if kind == 'union':
            # offset_of! по полям union не гарантирован — сравниваем только размер/выравнивание
            continue
        for rn, _rt, cn in flds:
            if cn == 'anon':
                continue
            fields += 1
            if chain:
                # смещение мерым относительно начала самого безымянного агрегата,
                # иначе C и Rust считают от разных баз; для анонимного объединения
                # участники в C доступны плоско (base = первый член).
                if chain == 'anon':
                    path, base = cn, flds[0][2]
                else:
                    path, base = '%s.%s' % (chain, cn), chain
                c.append('    printf("F|%s|%s|%%zu' % (nm, cn) + RN
                         + '", offsetof(%s, %s) - offsetof(%s, %s));'
                         % (root, path, root, base))
            else:
                c.append('    PF(%s, %s);' % (nm, cn))
            rs.append('    println!("F|%s|%s|{}", offset_of!(%s, %s));' % (nm, cn, nm, rn))

    consts = 0
    for nm, info in sorted(getattr(sysgen, 'DEFS', {}).items()):
        kind = info['kind']
        if kind not in ('const', 'manual'):
            continue
        # D| — значение есть с обеих сторон (генерируемая константа); сверка
        # строк D| и доказывает, что Python-свёртка sysgen совпала с компилятором.
        # X| — только сторона C: sysgen не свернул макрос (sizeof, внешнее
        # выражение), значение снимается с компилятора и проверяется conform.py.
        tag = 'D' if kind == 'const' else 'X'
        rt = info.get('rust_type') or ''
        if rt == '&str' or str(info.get('raw', '')).lstrip().startswith('"'):
            c.append('    printf("Z|%s|%%s' % nm + RN + '", %s);' % nm)
            if kind == 'const':
                rs.append('    println!("Z|%s|{}", %s);' % (nm, nm))
        else:
            c.append('    printf("%s|%s|%%.9f' % (tag, nm) + RN + '", (double)(%s));' % nm)
            if kind == 'const':
                rs.append('    println!("%s|%s|{:.9}", %s as f64);' % (tag, nm, nm))
        consts += 1

    c.append('    return 0;')
    c.append('}')
    rs.append('}')

    io.open(sysgen.gen_out('tools/abi_probe.c'), 'w', encoding='utf-8',
            newline=NL).write(NL.join(c) + NL)
    d = sysgen.gen_out('forma-sys/examples')
    os.makedirs(d, exist_ok=True)
    io.open(os.path.join(d, 'abi_dump.rs'), 'w', encoding='utf-8', newline=NL).write(NL.join(rs) + NL)
    print('abi_probe: types=%d fields=%d consts=%d' % (types, fields, consts))


if __name__ == '__main__':
    sysgen.run()
    emit()
