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
OUT_MODEL = os.path.join(ROOT, 'build', 'rust-gates', 'API-MODEL.json')

# Блок C: песочница для проверок. FORMA_GEN_OUT=<каталог> перенаправляет ВСЕ
# записи генераторов туда, сохраняя относительную структуру, — так гейт
# сравнения («сгенерируй в песочницу и сверь с деревом») и мутационный
# самоконтроль работают, не трогая рабочее дерево. Пусто = писать в дерево.
GEN_SANDBOX = os.environ.get('FORMA_GEN_OUT') or ''


def gen_out(rel):
    """Путь выхода генератора: `rel` — путь относительно каталога rust/.

    В песочнице (`FORMA_GEN_OUT`) выходные артефакты не имеют права выходить из
    его корня: `../build/...` трактуется как `build/...` внутри песочницы, иначе
    проверка «сгенерируй и сверь» молча писала бы в рабочее дерево.
    """
    if not GEN_SANDBOX:
        return os.path.join(RUST, *rel.split('/'))
    while rel.startswith('../'):
        rel = rel[3:]
    p = os.path.join(GEN_SANDBOX, *rel.split('/'))
    # Каталог-получатель создаётся здесь, а не в каждом писателе: иначе первый
    # же новый выход генератора в песочнице падает FileNotFoundError, и гейт
    # сравнения выглядит как регрессия генерации (FORMA_GEN_OUT=... abigen).
    os.makedirs(os.path.dirname(p), exist_ok=True)
    return p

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
    """Удаляет комментарии, СОХРАНЯЯ нумерацию строк (переносы внутри
    блочного комментария возвращаются) — по этому тексту гейты определяют
    номера строк объявлений, и сдвиг молча указал бы неверное место."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            seg = text[i + 2:j] if j >= 0 else text[i + 2:]
            out.append('\n' * seg.count('\n'))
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
        NOTES.append(('opaque-type', ctx, 'FILE -> c_void'))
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
# Замены, которые генератор выполнил «по правилу», а не по типу из заголовка:
# FILE -> c_void, подставленный аргумент, неразобранный тип. Каждая запись
# обязана иметь строку в rust/tools/LEDGER.tsv — иначе гейт conform FAIL
# (молчаливое упрощение типа запрещено: блок C, §4.7).
NOTES = []
# C-имя -> C-тип каждого поля разобранного агрегата: {type: [(c_name, c_type_text)]}.
# LAYOUT хранит типы Rust, а гейтам нужна именно C-форма (conform.py, §6).
CFIELDS = {}
# Заполняются run(): классификация #define и каноническая модель API.
DEFS = {}
MODEL = {}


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
            CFIELDS.setdefault(name, []).append((member, '%s {…}' % kind))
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
            CFIELDS.setdefault(name, []).append(
                (m.group(2), ' '.join(decl.split())))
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
                CFIELDS.setdefault(name, []).append((d[1], '%s %s' % (base, d[0])))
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
        CFIELDS.setdefault(name, []).append(
            (nm, ' '.join(('%s %s%s' % (ctype, nm, arr or '')).split())))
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


_HDR_TXT = {}


def hdr_text(h):
    if h not in _HDR_TXT:
        _HDR_TXT[h] = strip_comments(io.open(os.path.join(HDRS, h), encoding='utf-8',
                                             errors='replace').read())
    return _HDR_TXT[h]


def locate(h, *pats):
    """Номер строки объявления в заголовке (комментарии сняты, нумерация
    совпадает с оригиналом). Первый совпавший шаблон выигрывает; 0 — не найдено."""
    txt = hdr_text(h)
    for p in pats:
        m = re.search(p, txt, re.M)
        if m:
            return txt.count('\n', 0, m.start()) + 1
    return 0


def build_model(headers, protos, types, opaque, known):
    """Каноническая модель публичного C API — единственный источник для гейтов
    соответствия (conform.py, coverage.py, gate_selftest.py). Всё извлечено из
    заголовков этим же парсером; ничего не добавляет от себя и не содержит
    ни времени, ни путей."""
    fn = {}
    for h, st in protos:
        m = re.match(r'^(.*?)\b(forma_\w+)\s*\((.*)\)\s*$', ' '.join(st.split()))
        if not m:
            continue
        ret, nm, args = m.group(1).strip(), m.group(2), m.group(3)
        plist = []
        if args.strip() and args.strip() != 'void':
            for part in split_args(args):
                mm = re.match(r'^(.*?)(\w+)\s*(\[[^\]]*\])?$', ' '.join(part.split()))
                if mm:
                    plist.append({'c_type': ' '.join(mm.group(1).split()),
                                  'name': mm.group(2), 'array': (mm.group(3) or '').strip()})
                else:
                    plist.append({'c_type': ' '.join(part.split()), 'name': '', 'array': ''})
        fn[nm] = {
            'header': h,
            'line': locate(h, r'^\s*FORMA_API\b[^;]*?\b%s\s*\(' % re.escape(nm),
                           r'\b%s\s*\(' % re.escape(nm)),
            'ret': ret,
            'args': plist,
        }
    ty = {}
    for nm in sorted(LAYOUT):
        kind, flds = LAYOUT[nm]
        hdr = next((h for h in headers
                    if re.search(r'\b%s\b\s*;' % re.escape(nm), hdr_text(h))
                    or re.search(r'\benum\s+%s\b' % re.escape(nm), hdr_text(h))), '')
        cf = CFIELDS.get(nm, [])
        ty[nm] = {
            'kind': kind, 'header': hdr,
            'line': locate(hdr, r'\}\s*%s\s*;' % re.escape(nm),
                           r'\benum\s+%s\b' % re.escape(nm),
                           r'\b(?:struct|union)\s+%s\s*\{' % re.escape(nm)) if hdr else 0,
            'fields': [{'rs_name': rn, 'rs_type': rt, 'c_name': cn,
                        'c_type': next((ct for cnm, ct in cf if cnm == cn), '')}
                       for rn, rt, cn in flds],
        }
    en = {}
    for kind, nm, body in types:
        if kind != 'enum':
            continue
        items = []
        for part in split_args(body):
            m = re.match(r'^(\w+)\s*(?:=\s*(.+))?$', ' '.join(part.split()))
            if m:
                items.append([m.group(1), (m.group(2) or '').strip()])
        en[nm] = {'header': next((h for h in headers if re.search(r'\b%s\b' % re.escape(nm),
                                                                 hdr_text(h))), ''),
                  'line': locate(next((h for h in headers
                                       if re.search(r'\b%s\b' % re.escape(nm),
                                                    hdr_text(h))), ''),
                                 r'typedef\s+enum', r'\benum\s+%s' % re.escape(nm)),
                  'members': items}
    return {
        'headers': list(headers),
        'functions': fn,
        'types': ty,
        'enums': en,
        'defines': {k: dict(v) for k, v in sorted(DEFS.items())},
        'node_builders': sorted([v['name'], v['member'], v['descriptor'], v['kind_const']]
                                for v in DEFS.values() if v['kind'] == 'node-builder'),
        'opaque': sorted(set(opaque)),
        'notes': [list(x) for x in sorted(set(NOTES))],
        'fntypedefs': sorted(nm for kind, nm, _b in types if kind == 'fntypedef'),
        'aliases': sorted(nm for kind, nm, _b in types if kind == 'alias'),
    }


def jesc(s):
    return (s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')
             .replace('\r', '\\r').replace('\t', '\\t'))


def jval(v, indent):
    pad = '  ' * (indent + 1)
    if v is None:
        return 'null'
    if isinstance(v, bool):
        return 'true' if v else 'false'
    if isinstance(v, int):
        return str(v)
    if isinstance(v, float):
        return repr(v)
    if isinstance(v, str):
        return '"%s"' % jesc(v)
    if isinstance(v, (list, tuple)):
        if not v:
            return '[]'
        return ('[\n' + ',\n'.join(pad + jval(x, indent + 1) for x in v) + '\n'
                + '  ' * indent + ']')
    if isinstance(v, dict):
        if not v:
            return '{}'
        return ('{\n' + ',\n'.join('%s"%s": %s' % (pad, k, jval(v[k], indent + 1))
                                   for k in sorted(v)) + '\n' + '  ' * indent + '}')
    raise TypeError(type(v))


def dump_json(obj):
    return jval(obj, 0) + '\n'


def run():
    headers = sorted(f for f in os.listdir(HDRS) if f.endswith('.h'))
    del NOTES[:]
    CFIELDS.clear()
    types, protos, defines, opaque, counts = collect(headers)
    TYPES[:] = types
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
    # константы заголовков: каждый #define классифицирован, ничего не теряется
    DEFS.clear()
    DEFS.update(classify_defines(headers))
    dlines = []
    for h, nm, val in defines:
        r = render_define(nm, DEFS.get(nm) or {'kind': 'manual'})
        if r:
            dlines.append(r)
    out.append('\n'.join(dlines))

    hdr = ('//! forma-sys: зеркало публичного C API FormaGUI (безопасность: none, ABI only).\n'
           '//! Сгенерировано rust/tools/sysgen.py — НЕ править руками; правки в генераторе.\n'
           '//! Проверка соответствия: rust/tools/abi_diff.py по дампам rust/tools/abi_probe.c\n'
           '//! и rust/forma-sys/examples/abi_dump.rs (обе программы генерирует abigen.py).\n'
           '#![allow(non_camel_case_types, non_upper_case_globals, dead_code, non_snake_case)]\n'
           '#![allow(clippy::all)]\n')
    p_rs = gen_out('forma-sys/src/bindings.rs')
    os.makedirs(os.path.dirname(p_rs), exist_ok=True)
    io.open(p_rs, 'w', encoding='utf-8', newline='\n').write(hdr + '\n\n'.join(out) + '\n')
    global MODEL
    MODEL = build_model(headers, protos, types, opaque, known)
    p_model = gen_out('../build/rust-gates/API-MODEL.json')
    os.makedirs(os.path.dirname(p_model), exist_ok=True)
    io.open(p_model, 'w', encoding='utf-8', newline='\n').write(dump_json(MODEL))
    log = []
    log.append('заголовков: %d' % len(headers))
    log.append('типов объявлено: %d (struct/union/enum/alias/fntypedef)' % len(done))
    log.append('функций в extern-блоке: %d' % len(ext))
    log.append('#define в заголовках: %d (классифицировано)' % len(DEFS))
    for k in ('const', 'guard', 'visibility', 'c-constructor', 'manual'):
        n = sum(1 for v in DEFS.values() if v['kind'] == k)
        log.append('  %-14s %d' % (k, n))
    log.append('#define сгенерировано констант: %d' % len(dlines))
    log.append('замен по правилу (нужен реестр): %d' % len(set(NOTES)))
    for cls, ctx, txt in sorted(set(NOTES)):
        log.append('  %-14s %-40s %s' % (cls, ctx, txt))
    log.append('не распознано/на доработку: %d' % len(todo))
    for t in todo[:200]:
        log.append('  ' + t)
    p_log = gen_out('../build/rust-gates/SYSGEN-REPORT.txt')
    os.makedirs(os.path.dirname(p_log), exist_ok=True)
    io.open(p_log, 'w', encoding='utf-8', newline='\n').write('\n'.join(log) + '\n')
    print('structs=%d fns=%d todo=%d defs=%d manual_defs=%d notes=%d'
          % (len(done), len(ext), len(todo), len(DEFS),
             sum(1 for v in DEFS.values() if v['kind'] == 'manual'),
             len(set(NOTES))))
    # Блок C: неразобранная конструкция — это провал шага, а не строчка в логе.
    return 1 if todo else 0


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
    def eval_const(e, vals):
        e = e.strip()
        if '|' in e:
            acc = 0
            for t in e.split('|'):
                tv = eval_const(t, vals)
                if tv is None:
                    return None
                acc |= tv
            return acc
        m = re.match(r'^(-?0[xX][0-9a-fA-F]+|-?\d+)([uUlL]*)$', e)
        if m:
            return int(m.group(1), 0)
        m = re.match(r'^(-?\d+)([uUlL]*)\s*<<\s*(\d+)([uUlL]*)$', e)
        if m:
            return int(m.group(1), 0) << int(m.group(3))
        return vals.get(e)

    items, vals, auto, unsigned = [], {}, 0, False
    for part in split_args(body):
        part = part.strip().rstrip(',')
        if not part:
            continue
        m = re.match(r'^(\w+)\s*(?:=\s*(.+))?$', part)
        if not m:
            continue
        nm, expr = m.group(1), m.group(2)
        if expr is None:
            v = auto
        else:
            # Битовые маски C (`1u << N`) и композитные пресеты (`A | B | C`)
            # разбираются; u-суффикс в литералах делает тип беззнаковым —
            # в C такой enum и есть беззнаковая маска (FormaFontRange).
            if re.search(r'\d[uU]', expr):
                unsigned = True
            v = eval_const(expr, vals)
            if v is None:
                continue
        if v < 0:
            unsigned = False
        auto = v + 1
        vals[nm] = v
        items.append('pub const %s: %s = %d;' % (nm, name, v))
    rt = '::std::os::raw::c_uint' if unsigned else '::std::os::raw::c_int'
    return ('#[allow(non_upper_case_globals)]\npub type %s = %s;\n%s'
            % (name, rt, '\n'.join(items)))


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


# ---------------------------------------------------------------------------
# Константы и макросы заголовков. Блок C: ни один `#define` публичного
# заголовка не имеет права молча исчезнуть из зеркала — каждый получает
# классификацию (kind), а неразрешимые без компилятора требуют строки реестра.
# ---------------------------------------------------------------------------
INTERNAL_DEFINE = ('FORMA_API', 'FORMA_EXTERN_C_BEGIN', 'FORMA_EXTERN_C_END')
LIMIT_CONST = {
    'SIZE_MAX': ('usize', 'usize::MAX'), 'UINTPTR_MAX': ('usize', 'usize::MAX'),
    'UINT8_MAX': ('u8', 'u8::MAX'), 'INT8_MAX': ('i8', 'i8::MAX'),
    'UINT16_MAX': ('u16', 'u16::MAX'), 'INT16_MAX': ('i16', 'i16::MAX'),
    'UINT32_MAX': ('u32', 'u32::MAX'), 'INT32_MAX': ('i32', 'i32::MAX'),
    'UINT64_MAX': ('u64', 'u64::MAX'), 'INT64_MAX': ('i64', 'i64::MAX'),
}
CAST_RE = re.compile(r'\(\s*(?:unsigned\s+|signed\s+)?'
                     r'(?:u?int(?:8|16|32|64)_t|size_t|ptrdiff_t|intptr_t|uintptr_t|'
                     r'long\s+long|long|int|short|char|bool|_Bool|float|double)\s*\)')
ARITH_OK = re.compile(r"^[0-9A-Za-z_.()<>&|+\-*/%,\s]*$")
NODE_RE = re.compile(r'\.kind\s*=\s*(FORMA_UI_\w+)\s*,\s*\.(\w+)\s*=.*?(FormaUI\w+Node)')


def scan_defines(raw):
    """Все `#define` заголовка (комментарии уже сняты) с номерами строк;
    продолжения через backslash склеены. -> [(name, params|None, value, line)]"""
    out = []
    lines = raw.split('\n')
    for idx, ln in enumerate(lines):
        m = re.match(r'^\s*#\s*define\s+([A-Za-z_]\w*)(\([^\n)]*\))?[ \t]*(.*)$', ln)
        if not m:
            continue
        val = m.group(3).strip()
        j = idx
        while val.endswith('\\') and j + 1 < len(lines):
            j += 1
            val = val[:-1].strip() + ' ' + lines[j].strip()
        out.append((m.group(1), m.group(2), ' '.join(val.split()), idx + 1))
    return out


def _int_lit(tok):
    m = re.fullmatch(r'(-?0[xX][0-9a-fA-F]+|-?\d+)([uUlL]*)', tok.strip())
    return int(m.group(1), 0) if m else None


LIMIT_VALUES = {
    'SIZE_MAX': (1 << 64) - 1, 'UINTPTR_MAX': (1 << 64) - 1,
    'UINT8_MAX': 0xFF, 'INT8_MAX': 127, 'UINT16_MAX': 0xFFFF, 'INT16_MAX': 32767,
    'UINT32_MAX': (1 << 32) - 1, 'INT32_MAX': (1 << 31) - 1,
    'UINT64_MAX': (1 << 64) - 1, 'INT64_MAX': (1 << 63) - 1,
}
CALL_RE = re.compile(r'\b([A-Za-z_]\w*)\s*\(')


def inline_calls(t, macros, depth=0):
    """Подставляет тела function-like макросов (`FORMA_VERSION_MAKE(a, b, c)`),
    чтобы арифметическое выражение стало сворачиваемым. Неизвестный вызов -> None.
    `sizeof` сворачивать нельзя: его знает только компилятор."""
    if depth > 8:
        return None
    pos = 0
    while True:
        m = CALL_RE.search(t, pos)
        if not m:
            return t
        nm = m.group(1)
        if CAST_RE.match(t, m.start()):
            # приведение типа (`(uint32_t)x`) — не вызов макроса
            pos = m.end()
            continue
        if nm == 'sizeof' or nm not in macros:
            return None
        break
    open_i = m.end() - 1
    depth_p = 0
    close = -1
    for j in range(open_i, len(t)):
        if t[j] == '(':
            depth_p += 1
        elif t[j] == ')':
            depth_p -= 1
            if depth_p == 0:
                close = j
                break
    if close < 0:
        return None
    params, body = macros[nm]
    args = split_args(t[open_i + 1:close])
    if len(args) != len(params):
        return None
    sub = body
    for pn, av in zip(params, args):
        sub = re.sub(r'\b%s\b' % re.escape(pn), '( %s )' % av, sub)
    return inline_calls(sub, macros, depth + 1)


def fold_define(val, env, macros=None):
    """Арифметика `#define` -> ('i', int) | ('u', int) | ('f', float) | None.

    Разрешены: литералы (в том числе с суффиксами `u`/`f`), ссылки на уже
    свёрнутые имена этого дерева, стандартные лимиты (`SIZE_MAX`), приведения
    типов, битовые и арифметические операторы, тела арифметических
    function-like макросов. `sizeof` и любые прочие вызовы не сворачиваются:
    их знает только компилятор, и такая константа требует строки LEDGER.tsv со
    сверкой по дампу C (`abigen.py` печатает значения макросов)."""
    if not val or not ARITH_OK.match(val):
        return None
    unsigned = [False]

    def drop_casts(text):
        """Снимает приведения типов, запоминая беззнаковые: тип целой константы
        в C задаётся именно приведением (в теле `FORMA_VERSION_MAKE`)."""
        for m in CAST_RE.finditer(text):
            c = m.group(0)
            if ('unsigned' in c or 'uint' in c or 'size_t' in c
                    or 'uintptr' in c or 'wchar' in c):
                unsigned[0] = True
        return CAST_RE.sub(' ', text)

    def drop_suffixes(text):
        """Убирает суффиксы целых литералов; `u`/`U` означает беззнаковый тип."""
        def rep(m):
            if 'u' in m.group(2) or 'U' in m.group(2):
                unsigned[0] = True
            return m.group(1)
        return re.sub(r'\b(0[xX][0-9a-fA-F]+|\d+)([uUlL]{1,3})\b', rep, text)

    t = drop_suffixes(drop_casts(val))
    is_float = bool(re.search(r'\d\.\d|\d[fF]\b', t))
    t = re.sub(r'\b([0-9][0-9.]*)[fF]\b', r'\1', t)

    def sub(m):
        key = m.group(0)
        if key in ('true', 'false'):
            return '1' if key == 'true' else '0'
        if macros and key in macros:
            return key
        if key in LIMIT_VALUES:
            return str(LIMIT_VALUES[key])
        v = env.get(key)
        if v is None:
            return '?'
        if v[0] == 'u':
            unsigned[0] = True   # `#define B A`: alias сохраняет беззнаковый тип A
        return repr(v[1])

    t = re.sub(r'[A-Za-z_]\w*', sub, t)
    if '?' in t:
        return None
    for _ in range(8):
        if not CALL_RE.search(t):
            break
        t = inline_calls(t, macros or {})
        if t is None:
            return None
        # тело макроса приносит свои суффиксы, приведения и имена
        t = re.sub(r'[A-Za-z_]\w*', sub, drop_suffixes(drop_casts(t)))
        if '?' in t:
            return None
    t = re.sub(r'(?<=\d)\s*/\s*(?=[\d(])', '//', t)
    if not re.fullmatch(r'[0-9a-fA-Fx_.()<>&|+\-*/%\s]*', t):
        return None
    try:
        v = eval(t, {'__builtins__': {}}, {})   # noqa: S307 — класс символов ограничен выше
    except Exception:
        return None
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        return None
    if isinstance(v, float) and v.is_integer() and not is_float:
        v = int(v)
    if isinstance(v, float):
        return ('f', float(v))
    return ('u', int(v)) if unsigned[0] else ('i', int(v))


def int_type(v):
    """Тип Rust, вмещающий целое значение C-литерала."""
    if -(1 << 31) <= v < (1 << 31):
        return 'i32', str(v)
    if 0 <= v < (1 << 32):
        return 'u32', str(v)
    if -(1 << 63) <= v < (1 << 63):
        return 'i64', str(v)
    return 'u64', str(v)


def classify_defines(headers):
    """-> {name: disposition} по всем `#define` публичных заголовков.

    kind:
      guard          — охранка включения
      visibility     — `FORMA_API`, `FORMA_EXTERN_C_*` (слой сборки, не API)
      c-constructor  — function-like макрос-конструктор (`__VA_ARGS__`,
                       compound literal, `static_cast`): синтаксис C, в зеркале
                       не нужен
      const          — свёрнут, сгенерирован в bindings.rs
      manual         — публичное значение, которое Python свернуть не смог:
                       обязательна строка LEDGER.tsv со сверкой по дампу C
    """
    raws, order = {}, []
    for h in headers:
        txt = strip_comments(io.open(os.path.join(HDRS, h), encoding='utf-8',
                                     errors='replace').read())
        for nm, params, val, line in scan_defines(txt):
            key = nm if nm not in raws else '%s@%s:%d' % (nm, h, line)
            raws[key] = (val, params, h, line)
            order.append(key)
    env = {}
    macros = {}
    for key in order:
        val, params, _h, _l = raws[key]
        if not params or '{' in val or '__VA_ARGS__' in val or 'static_cast' in val:
            continue
        ps = [x.strip() for x in params.strip('()').split(',') if x.strip()]
        macros.setdefault(key.split('@')[0], (ps, val))
    for _ in range(6):
        for key in order:
            val, params, _h, _l = raws[key]
            nm = key.split('@')[0]
            if params or nm in env:
                continue
            base = _int_lit(val)
            if base is None:
                env[nm] = fold_define(val, env, macros)
            else:
                env[nm] = ('u' if re.search('[uU]', val) else 'i', base)
            if env[nm] is None:
                del env[nm]
    out = {}
    for key in order:
        val, params, h, line = raws[key]
        nm = key.split('@')[0]
        row = {'name': nm, 'header': h, 'line': line, 'raw': val,
               'params': bool(params)}
        constructor = bool(params) and ('{' in val or '__VA_ARGS__' in val
                                        or 'static_cast' in val)
        node = NODE_RE.search(val) if params else None
        if row['params'] and not val:
            row['kind'] = 'guard'
        elif not val or (nm.endswith('_H') and val.startswith('#')):
            row['kind'] = 'guard'
        elif node and nm.startswith('Fui'):
            # Макрос-строитель декларативного узла: несёт всю тройку
            # «имя билдера -> участник FormaUINode -> дескриптор -> FormaUIKind»,
            # поэтому таблица KINDS в safegen.py из него выводится, а не ведется
            # руками (блок C, §4.2).
            row['kind'] = 'node-builder'
            row['kind_const'], row['member'], row['descriptor'] = (
                node.group(1), node.group(2), node.group(3))
        elif constructor:
            row['kind'] = 'c-constructor'
        elif params:
            # function-like макрос без составного литерала: C-хелпер
            # (`FORMA_COUNT_OF`, `FORMA_VERSION_MAKE`). Значением константы не
            # является, в зеркале не нужен; участвует в свёртке других констант.
            row['kind'] = 'c-helper'
        elif nm in INTERNAL_DEFINE or val.startswith('#') or '__declspec' in val \
                or '__attribute' in val or val.startswith('extern'):
            row['kind'] = 'visibility'
        elif val.startswith('"') and val.endswith('"') and len(val) >= 2:
            row['kind'] = 'const'
            row['rust_type'], row['rust_expr'] = '&str', val
        elif nm in LIMIT_CONST:
            row['kind'] = 'const'
            row['rust_type'], row['rust_expr'] = LIMIT_CONST[nm]
            row['value'] = None
        else:
            f = env.get(nm)
            if f is None:
                row['kind'] = 'manual'
            else:
                row['kind'] = 'const'
                row['value'] = f[1]
                if f[0] == 'f':
                    row['rust_type'], row['rust_expr'] = 'f32', repr(f[1])
                elif f[0] == 'u' or re.search(r'\b0[xX][0-9a-fA-F]+[uU]\b|\b\d+[uU]\b|\(\s*unsigned', val):
                    v = f[1]
                    row['rust_type'] = 'u32' if 0 <= v <= 0xFFFFFFFF else 'u64'
                    row['rust_expr'] = str(v)
                else:
                    row['rust_type'], row['rust_expr'] = int_type(f[1])
        prev = out.get(nm)
        if prev is not None and prev.get('kind') != row['kind']:
            row['conflict'] = '%s:%d -> %s' % (prev['header'], prev['line'], prev['kind'])
        out.setdefault(nm, row)
    return out


def render_define(nm, info):
    if info['kind'] != 'const':
        return ''
    return 'pub const %s: %s = %s;' % (nm, info['rust_type'], info['rust_expr'])


if __name__ == '__main__':
    sys.exit(run())
