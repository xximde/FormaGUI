#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""sysgen.py — генерация forma-sys из публичных C-заголовков FormaGUI.

forma-sys — механическое зеркало публичного C API: биндинги выводятся из
заголовков `src/includes/forma/*.h` без bindgen/clang и без ручной переписки, а
тот же проход даёт механизм синхронизации с C API (повторный запуск + diff +
ABI-гейт). Проверка соответствия — `tools/abi_diff.py` и `tools/coverage.py`.

Запуск (из корня репозитория):  python rust/tools/sysgen.py
Выход:   rust/forma-sys/src/bindings.rs
         rust/tools/abi_probe.c           (печатает sizeof/offsetof по C)
         build/rust-gates/SYSGEN-REPORT.txt (что распарсено, что вручную)
"""
import io
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.abspath(os.path.join(HERE, '..'))
ROOT = os.path.abspath(os.path.join(RUST, '..'))
# Источник истины — публичные заголовки этого дерева: тот же вход, что у сборки
# ядра (src/includes/forma), копий не делается.
HDRS = os.path.join(ROOT, 'src', 'includes', 'forma')
OUT_RS = os.path.join(RUST, 'forma-sys', 'src', 'bindings.rs')
OUT_C = os.path.join(HERE, 'abi_probe.c')
OUT_LOG = os.path.join(ROOT, 'build', 'rust-gates', 'SYSGEN-REPORT.txt')

PRIM = {
    'void': None, 'bool': 'bool', '_Bool': 'bool',
    'char': 'std::os::raw::c_char', 'signed char': 'std::os::raw::c_schar',
    'unsigned char': 'u8', 'short': 'std::os::raw::c_short',
    'unsigned short': 'u16', 'int': 'std::os::raw::c_int',
    'unsigned int': 'u32', 'unsigned': 'u32', 'long': 'std::os::raw::c_long',
    'unsigned long': 'std::os::raw::c_ulong', 'long long': 'i64', 'unsigned long long': 'u64',
    'float': 'f32', 'double': 'f64',
    'int8_t': 'i8', 'uint8_t': 'u8', 'int16_t': 'i16', 'uint16_t': 'u16',
    'int32_t': 'i32', 'uint32_t': 'u32', 'int64_t': 'i64', 'uint64_t': 'u64',
    'size_t': 'usize', 'uintptr_t': 'usize', 'intptr_t': 'isize',
    # FormaBool/FormaCount — структуры-обёртки со set-флагом, НЕ bool/u32:
    # их ABI проверяет гейт, руками примитивами не подменяем.
}


def strip_comments(text):
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            out.append(' ')
            i = (j + 2) if j >= 0 else n
        elif c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            i = j if j >= 0 else n
        elif c == '"' or c == "'":
            q = c
            out.append(c)
            i += 1
            while i < n:
                out.append(text[i])
                if text[i] == '\\':
                    i += 2
                    if i - 1 < n:
                        out.append(text[i - 1])
                    continue
                if text[i] == q:
                    i += 1
                    break
                i += 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def strip_static_inline(text):
    """ вырезает определения `static inline ... { ... }` (header-only хелперы) """
    out = text
    while True:
        m = re.search(r'\b(?:static\s+)?inline\b', out)
        if not m:
            return out
        i = out.find('{', m.start())
        if i < 0:
            return out[:m.start()] + ' ' + out[m.end():]
        depth = 0
        j = i
        while j < len(out):
            if out[j] == '{':
                depth += 1
            elif out[j] == '}':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        out = out[:m.start()] + ' ' + out[j + 1:]


def split_top(text):
    """ statements separated by ';' at brace depth 0 """
    stmts = []
    buf = []
    depth = 0
    for ch in text:
        if ch == '{':
            depth += 1
        elif ch == '}':
            if depth:
                depth -= 1
            else:
                # одиночная } (остаток блока вида extern "C"): граница заявления
                s = ''.join(buf).strip()
                if s:
                    stmts.append(s)
                buf = []
                continue
        if ch == ';' and depth == 0:
            s = ''.join(buf).strip()
            if s:
                stmts.append(s)
            buf = []
        else:
            buf.append(ch)
    tail = ''.join(buf).strip()
    if tail:
        stmts.append(tail)
    return stmts


def find_body(s, start):
    """ return (body, index_after_closing_brace ) for '{' at start """
    depth = 0
    for i in range(start, len(s)):
        if s[i] == '{':
            depth += 1
        elif s[i] == '}':
            depth -= 1
            if depth == 0:
                return s[start + 1:i], i
    raise ValueError('unbalanced brace')


def map_type(ctype, known, todo, ctx):
    """ C type text -> Rust type text """
    t = ' '.join(ctype.split())
    if not t:
        return None
    # указатель-сам-по-себе-const: `const char *const x` -> *const c_char
    m = re.match(r'^(.*?)\s*\*\s*const$', t)
    if m:
        return map_type(m.group(1) + ' *', known, todo, ctx)
    if t == 'FILE':
        return 'std::ffi::c_void'
    # pointers
    m = re.match(r'^(.*?)\s*\*\s*$', t)
    if m:
        inner = map_type(m.group(1), known, todo, ctx)
        if inner is None:
            return '*mut std::ffi::c_void'
        if inner == 'u8' and 'char' in m.group(1):
            inner = 'std::os::raw::c_char'
        return '*const ' + inner if 'const' in m.group(1) else '*mut ' + inner
    t = t.replace('const ', '').strip()
    t = re.sub(r'\s+', ' ', t).strip()
    # array handled by caller
    if t in PRIM:
        return PRIM[t]
    if t in known:
        return known[t]
    # struct/enum forward names
    t2 = re.sub(r'^(struct|union|enum)\s+', '', t)
    if t2 in PRIM:
        return PRIM[t2]
    if t2 in known:
        return known[t2]
    todo.append('%s: не распознан тип %r' % (ctx, ctype))
    return '*mut std::ffi::c_void'


LAYOUT = {}
CSUB = {}
TYPES = []  # (kind, name, body) — сырые тела, нужны safegen.py для enum'ов


def parse_fields(body, name, known, types, todo):
    """ returns list of (rust_name, rust_type, c_name) """
    fields = []
    pos = 0
    while pos < len(body):
        ch = body[pos]
        if ch == '{':
            # anonymous struct/union member: handled by caller pattern
            break
        # read one declaration up to ';' at depth 0
        depth = 0
        j = pos
        while j < len(body):
            if body[j] == '{':
                depth += 1
            elif body[j] == '}':
                depth -= 1
            elif body[j] == ';' and depth == 0:
                break
            j += 1
        decl = body[pos:j].strip()
        pos = j + 1
        if not decl:
            continue
        # anonymous aggregate: `union { ... } as;` / `struct { ... } x;`
        m = re.match(r'^(union|struct)\s*$', decl)
        if re.match(r'^(union|struct)\b\s*\{', decl):
            kind = decl.split()[0]
            open_i = decl.index('{')
            agg_body, after = find_body(decl, open_i)
            tail = decl[after + 1:].strip()
            member = tail.rstrip(';').strip() or 'anon'
            sub = '%s_%s' % (name, member)
            types.append((kind, sub, agg_body))
            CSUB[sub] = (name, member)
            fields.append((rust_field(member), sub, member))
            continue
        # function pointer field: `bool (*fn)(void *a, void *b)`
        m = re.match(r'^(.*?)\(\s*\*\s*(\w+)\s*\)\s*\((.*)\)$', ' '.join(decl.split()))
        if m:
            ret = map_type(m.group(1), known, todo, name + '.' + m.group(2))
            args = []
            a = m.group(3).strip()
            if a and a != 'void':
                for part in split_args(a):
                    at = map_type(part, known, todo, name + '.' + m.group(2))
                    args.append(at if at else '*mut std::ffi::c_void')
            rt = ret if ret else ''
            sig = 'unsafe extern "C" fn(%s)%s' % (', '.join(args), (' -> ' + rt) if rt else '')
            fields.append((rust_field(m.group(2)), 'Option<%s>' % sig, m.group(2)))
            continue
        # ordinary declarator list: `type a, b[3], *c;`
        m = re.match(r'^(.*?)(\w+)\s*(\[[^\]]*\])?\s*(?:=\s*(.*))?$', ' '.join(decl.split()))
        if not m:
            todo.append('%s: не разобрано объявление %r' % (name, decl[:90]))
            continue
        ctype, nm, arr = m.group(1), m.group(2), m.group(3)
        # множественные деклараторы: `float l, a, b;` -> первый срез по запятой
        base, decls = split_declarators(decl)
        if decls:
            for d in decls:
                fields.append((rust_field(d[1]), map_decl(base, d[0], known, todo, name), d[1]))
            continue
        # ctype уже содержит все звёздочки декларатора (`FormaWidget **out` ->
        # 'FormaWidget **'); дополнительно умножать указатель нельзя.
        rt = map_type(ctype, known, todo, name + '.' + nm)
        if rt is None:
            rt = '()'
        if arr:
            n = re.match(r'\[(\w+)\]', arr).group(1)
            size = {'FORMA_MAX_EFFECTS': 'FORMA_MAX_EFFECTS'}.get(n, n)
            rt = '[%s; %s]' % (rt, size)
        fields.append((rust_field(nm), rt, nm))
    return fields


def split_args(s):
    parts = []
    depth = 0
    buf = []
    for ch in s:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(''.join(buf).strip())
            buf = []
        else:
            buf.append(ch)
    if buf:
        parts.append(''.join(buf).strip())
    return [p for p in parts if p]


KEYWORDS = {'as', 'match', 'type', 'ref', 'in', 'for', 'fn', 'box', 'move', 'priv', 'true', 'false'}


def split_declarators(decl):
    """ `float l, a, b;` / `unsigned char r, g, b, a;` -> ('float', [('l','l'), ...]) """
    parts = split_args(decl)
    if len(parts) < 2:
        return None, []
    m = re.match(r'^(.*?)(\*?)\s*(\w+)\s*(\[[^\]]*\])?$', ' '.join(parts[0].split()))
    if not m or not re.fullmatch(r'[\w\s]+', m.group(1).strip()):
        return None, []
    base = m.group(1).strip()
    out = [(m.group(2) + m.group(3) + (m.group(4) or ''), m.group(3))]
    for p in parts[1:]:
        mm = re.match(r'^(\*?)\s*(\w+)\s*(\[[^\]]*\])?$', ' '.join(p.split()))
        if not mm:
            return None, []
        out.append((mm.group(1) + mm.group(2) + (mm.group(3) or ''), mm.group(2)))
    return base, out


def map_decl(base, decl_text, known, todo, ctx):
    stars = decl_text.count('*')
    arr = re.search(r'\[[^\]]*\]', decl_text)
    t = (base + ' ' + '* ' * stars).strip() if stars else base
    rt = map_type(t, known, todo, ctx)
    if rt is None:
        rt = '*mut std::ffi::c_void'
    if arr:
        rt = '[%s; %s]' % (rt, arr.group(0)[1:-1].strip())
    return rt


def rust_field(nm):
    return nm + '_' if nm in KEYWORDS else nm


def clean(s):
    return ' '.join(s.split())


def collect(headers):
    types = []      # (kind, name, body)
    protos = []     # raw statements
    defines = []
    opaque = []
    counts = {}
    for h in headers:
        raw = io.open(os.path.join(HDRS, h), encoding='utf-8', errors='replace').read()
        txt = strip_comments(raw)
        txt = re.sub(r'\\\s*\n\s*', ' ', txt)
        # #define numeric / macro names
        for m in re.finditer(r'^\s*#\s*define\s+(FORMA_\w+|FUI_\w+|Fui\w*)\s+([^\n]*)$', txt, re.M):
            defines.append((h, m.group(1), clean(m.group(2))))
        body = re.sub(r'^\s*#.*$', '', txt, flags=re.M)
        for tok in ('FORMA_EXTERN_C_BEGIN', 'FORMA_EXTERN_C_END', 'FORMA_API'):
            body = body.replace(tok, ' ')
        body = strip_static_inline(body)
        body = body.replace('extern "C"', ' ')
        body = re.sub(r'\bextern\b', '', body)
        stmt0 = split_top(body)
        stmts2 = []
        for st in stmt0:
            st = st.strip()
            if st.startswith('{') and 'typedef' not in st:
                stmts2.extend(x for x in st.strip('{}').split(';') if x.strip())
                continue
            stmts2.append(st)
        for st in stmts2:
            st = st.strip()
            if not st:
                continue
            if re.match(r'^(_?Static_assert|static_assert|template\b|using\b|namespace\b)', st):
                continue
            m = re.match(r'^typedef\s+(struct|union)\s*(\w+)?\s*\{', st)
            if m:
                open_i = st.index('{')
                b, after = find_body(st, open_i)
                tail = st[after + 1:].strip()
                nm = tail.rstrip(';').strip()
                if not nm:
                    nm = m.group(2) or ('anon_%d' % len(types))
                types.append((m.group(1), nm, b))
                if m.group(2) and m.group(2) != nm:
                    types.append(('alias', m.group(2), nm))
                continue
            # оголение вида `struct Name { ... };` без typedef (FormaUINode, FormaUIChildren)
            m = re.match(r'^(struct|union)\s+(\w+)\s*\{', st)
            if m:
                open_i = st.index('{')
                b, after = find_body(st, open_i)
                types.append((m.group(1), m.group(2), b))
                continue
            m = re.match(r'^typedef\s+struct\s+(\w+)\s*;\s*$', st)
            if m:
                opaque.append(m.group(1))
                continue
            m = re.match(r'^typedef\s+enum\s*(?:\w+\s*)?\{', st)
            if m:
                open_i = st.index('{')
                b, after = find_body(st, open_i)
                nm = st[after + 1:].strip().rstrip(';').strip()
                if not nm:
                    nm = re.match(r'^typedef\s+enum\s+(\w+)', st).group(1)
                types.append(('enum', nm, b))
                continue
            m = re.match(r'^typedef\s+(.+?)\s*\(\s*\*\s*(\w+)\s*\)\s*\((.*)\)$', ' '.join(st.split()))
            if m:
                types.append(('fntypedef', m.group(2), ' '.join(st.split())))
                continue
            m = re.match(r'^typedef\s+([^;]+?)\s+(\w+)\s*$', ' '.join(st.split()))
            if m and '(' not in st:
                target = clean(m.group(1))
                if target in (m.group(2), 'struct ' + m.group(2), 'union ' + m.group(2),
                              'enum ' + m.group(2)):
                    # forward-объявление непрозрачного хендла: `typedef struct X X;`
                    opaque.append(m.group(2))
                    continue
                types.append(('alias', m.group(2), target))
                continue
            if re.search(r'\w+\s*\(', st):
                protos.append((h, clean(st)))
                counts[h] = counts.get(h, 0)
    return types, protos, defines, opaque, counts


def run():
    headers = sorted(f for f in os.listdir(HDRS) if f.endswith('.h'))
    types, protos, defines, opaque, counts = collect(headers)
    del TYPES[:]
    TYPES.extend(types)
    todo = []
    known = {}
    for kind, nm, b in types:
        known.setdefault(nm, nm)
    for o in opaque:
        known.setdefault(o, o)
    out = []
    done = set()
    queue = list(types)
    guard = 0
    while queue:
        guard += 1
        if guard > 4000:
            todo.append('pipeline: превышен лимит итераций (циклические вложенные агрегаты)')
            break
        kind, nm, b = queue.pop(0)
        if nm in done:
            continue
        done.add(nm)
        if kind in ('struct', 'union'):
            nested = []
            fields = parse_fields(b, nm, known, nested, todo)
            LAYOUT[nm] = (kind, fields)
            for k2, n2, b2 in nested:
                if n2 not in done:
                    queue.append((k2, n2, b2))
            out.append(render_aggregate(kind, nm, fields))
        elif kind == 'enum':
            LAYOUT[nm] = ('enum', [])
            out.append(render_enum(nm, b))
        elif kind == 'fntypedef':
            out.append(render_fntypedef(nm, b, known, todo))
        elif kind == 'alias':
            rt = map_type(b, known, todo, nm)
            if rt and rt != nm:
                out.append('pub type %s = %s;' % (nm, rt))
    # opaque handles
    real = {n for _, n, _ in types}
    for o in sorted(set(opaque)):
        if o in real:
            continue
        out.append('#[repr(C)]\n#[derive(Clone, Copy)]\npub struct %s {\n    _opaque: [u8; 0],\n}' % o)
    # extern functions
    ext = []
    seen_fn = set()
    for h, st in protos:
        r = render_proto(st, known, todo, seen_fn)
        if r:
            ext.append(r)
    out.append('#[allow(dead_code, non_snake_case, clippy::missing_safety_doc)]\nextern "C" {')
    out.extend(ext)
    out.append('}')
    # defines
    dlines = []
    for h, nm, val in defines:
        r = render_define(nm, val)
        if r:
            dlines.append(r)
    out.append('\n'.join(dlines))

    hdr = ('//! forma-sys: зеркало публичного C API FormaGUI (безопасность: none, ABI only).\n'
           '//! Сгенерировано rust/tools/sysgen.py — НЕ править руками; правки в генераторе.\n'
           '//! Проверка соответствия: rust/tools/abi_diff.py по дампам rust/tools/abi_probe.c\n'
           '//! и rust/forma-sys/examples/abi_dump.rs (обе программы генерирует abigen.py).\n'
           '#![allow(non_camel_case_types, non_upper_case_globals, dead_code, non_snake_case)]\n'
           '#![allow(clippy::all)]\n')
    os.makedirs(os.path.dirname(OUT_RS), exist_ok=True)
    io.open(OUT_RS, 'w', encoding='utf-8', newline='\n').write(hdr + '\n\n'.join(out) + '\n')
    log = []
    log.append('заголовков: %d' % len(headers))
    log.append('типов объявлено: %d (struct/union/enum/alias/fntypedef)' % len(done))
    log.append('функций в extern-блоке: %d' % len(ext))
    log.append('#define обработано: %d' % len(dlines))
    log.append('не распознано/на доработку: %d' % len(todo))
    for t in todo[:200]:
        log.append('  ' + t)
    os.makedirs(os.path.dirname(OUT_LOG), exist_ok=True)
    io.open(OUT_LOG, 'w', encoding='utf-8', newline='\n').write('\n'.join(log) + '\n')
    print('structs=%d fns=%d todo=%d' % (len(done), len(ext), len(todo)))


def render_aggregate(kind, name, fields):
    kw = 'union' if kind == 'union' else 'struct'
    lines = ['#[repr(C)]', '#[derive(Clone, Copy)]', 'pub %s %s {' % (kw, name)]
    for fn, ft, _cn in fields:
        lines.append('    pub %s: %s,' % (fn, ft))
    lines.append('}')
    lines.append('impl Default for %s {' % name)
    lines.append('    fn default() -> Self {')
    lines.append('        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.')
    lines.append('        unsafe { ::core::mem::zeroed() }')
    lines.append('    }')
    lines.append('}')
    return '\n'.join(lines)


def render_enum(name, body):
    items = []
    auto = 0
    for part in split_args(body):
        part = part.strip().rstrip(',')
        if not part:
            continue
        m = re.match(r'^(\w+)\s*(?:=\s*(-?0[xX][0-9a-fA-F]+|-?\d+))?$', part)
        if not m:
            continue
        val = m.group(2)
        v = auto if val is None else int(val, 0)
        auto = v + 1
        items.append('pub const %s: %s = %d;' % (m.group(1), name, v))
    return ('#[allow(non_upper_case_globals)]\npub type %s = ::std::os::raw::c_int;\n%s'
            % (name, '\n'.join(items)))


def render_fntypedef(name, stmt, known, todo):
    m = re.match(r'^typedef\s+(.+?)\s*\(\s*\*\s*(\w+)\s*\)\s*\((.*)\)$', ' '.join(stmt.split()))
    if not m:
        todo.append('fntypedef %s: не разобрано' % name)
        return ''
    ret = map_type(m.group(1), known, todo, name)
    args = []
    a = m.group(3).strip()
    if a and a != 'void':
        for part in split_args(a):
            at = map_type(re.sub(r'\b\w+\s*$', '', part) if re.search(r'\w+\s*$', part) else part,
                          known, todo, name)
            args.append(at if at else '*mut std::ffi::c_void')
    rt = ' -> %s' % ret if ret else ''
    return 'pub type %s = Option<unsafe extern "C" fn(%s)%s>;' % (name, ', '.join(args), rt)


def render_proto(st, known, todo, seen_fn):
    m = re.match(r'^([\w\s\*_:,]+?)\s*(\w+)\s*\((.*)\)\s*$', ' '.join(st.split()))
    if not m:
        todo.append('proto: не разобрано %r' % st[:80])
        return ''
    ret_t, fn, arg_s = m.group(1), m.group(2), m.group(3)
    if fn in seen_fn:
        return ''
    seen_fn.add(fn)
    ret = map_type(ret_t, known, todo, fn)
    ret_rs = ' -> %s' % ret if ret else ''
    args = []
    a = arg_s.strip()
    if a and a != 'void':
        for idx, part in enumerate(split_args(a)):
            part = ' '.join(part.split())
            nm = re.search(r'(\w+)\s*$', part)
            base = part[:nm.start()].strip() if nm else part
            if base.endswith('*'):
                base = base[:-1].strip() + ' *'
            at = map_type(base, known, todo, fn)
            pn = nm.group(1) if nm else ''
            if not pn or re.match(r'^\d', pn) or pn in ('const', 'void', 'struct', 'union', 'enum'):
                pn = 'arg%d' % idx
            args.append('%s: %s' % (rust_field(pn), at if at else '*mut std::ffi::c_void'))
    return 'pub fn %s(%s)%s;' % (fn, ', '.join(args), ret_rs)


def render_define(nm, val):
    m = re.match(r'^\(?\s*(?:\(?\s*(?:unsigned|signed)\s+)?(?:int|long|void\s*\*)?\s*\)?\s*\+?(-?0[xX][0-9a-fA-F]+|-?\d+)([uUlL]*)\s*$', val)
    if not m:
        m = re.match(r'^\+?(-?0[xX][0-9a-fA-F]+|-?\d+)([uUlL]*)$', val.strip())
    if not m:
        return ''
    v = int(m.group(1), 0)
    uns = 'u' in m.group(2).lower()
    if uns:
        ty = 'u32' if 0 <= v <= 0xFFFFFFFF else 'u64'
    elif -(1 << 31) <= v < (1 << 31):
        ty = 'i32'
    elif 0 <= v < (1 << 32):
        ty = 'u32'
    elif -(1 << 63) <= v < (1 << 63):
        ty = 'i64'
    else:
        ty = 'u64'
    return 'pub const %s: %s = %d;' % (nm, ty, v)


if __name__ == '__main__':
    run()
