#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""safegen.py — генератор безопасного слоя свойств узлов.

Вход — те же разборы публичных заголовков, что и для forma-sys (sysgen.LAYOUT /
sysgen.TYPES), поэтому имена типов, имена свойств и их порядок берутся из C, а не
из предположения: строгие имена и полное покрытие публичного C API закрываются
механически, синхронизация с заголовками остаётся одноточечной — её обеспечивает
сам генератор, а расхождение ловят гейты abi_diff.py и coverage.py.

Выход:
  rust/forma/src/gen_enums.rs — безопасные enum'ы для всех перечислений,
     встречающихся в полях дескрипторов узлов (имена участников = C-константы
     без префикса перечисления);
  rust/forma/src/gen_nodes.rs — билдеры Fui*: сеттер = поле C, materialize() =
     FormaUINode поверх реального дескриптора forma-sys;
  build/rust-gates/SAFE-DEFERRED.txt — поля, не связанные безопасными сеттерами
     (список попадает в лог гейта, а не молча исчезает).
"""
import io
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sysgen  # noqa: E402

RUST = os.path.normpath(os.path.join(HERE, '..'))
REPO = os.path.normpath(os.path.join(RUST, '..'))
SRC = os.path.join(RUST, 'forma', 'src')
AUD = os.environ.get('RUST_GATES_DIR') or os.path.join(REPO, 'build', 'rust-gates')
os.makedirs(AUD, exist_ok=True)

# (дескриптор C, имя билдера = имя C-макроса, имя члена анонимного union в FormaUINode)
KINDS = [
    ('FormaUIBoxNode', 'FuiBox', 'box_'),
    ('FormaUIFloatNode', 'FuiFloat', 'fbox'),
    ('FormaUILabelNode', 'FuiLabel', 'label'),
    ('FormaUIButtonNode', 'FuiButton', 'button'),
    ('FormaUIInputNode', 'FuiInput', 'input'),
    ('FormaUICheckboxNode', 'FuiCheckbox', 'checkbox'),
    ('FormaUISwitchNode', 'FuiSwitch', 'switch_cfg'),
    ('FormaUISliderNode', 'FuiSlider', 'slider'),
    ('FormaUISpinnerNode', 'FuiSpinner', 'spinner'),
    ('FormaUIProgressNode', 'FuiProgress', 'progress'),
    ('FormaUIImageNode', 'FuiImage', 'image'),
    ('FormaUISeparatorNode', 'FuiSeparator', 'separator'),
    ('FormaUIRecyclerNode', 'FuiRecycler', 'recycler'),
]
RESERVED = {'type', 'match', 'fn', 'impl', 'box', 'ref', 'move', 'as', 'in', 'for',
            'struct', 'enum', 'union', 'true', 'false', 'self', 'super', 'crate',
            'where', 'while', 'loop', 'if', 'else', 'pub', 'mod', 'use', 'let', 'mut'}


def rs(n):
    return n + '_' if n in RESERVED else n


def rspath(path):
    """Путь участника C-структуры с экранированием ключевого слова Rust в
    последнем сегменте (`type` -> `type_`)."""
    seg = path.split('.')
    seg[-1] = rs(seg[-1])
    return '.'.join(seg)


def kind_const(b):
    return 'FORMA_UI_' + b[3:].upper()


def low(b):
    return b[3:].lower()


def props_name(b):
    return b[3:] + 'Props'


# sys-тип поля -> безопасный тип + способ записи
SCALAR = {'FormaBool': 'bool', 'FormaFloat': 'f32', 'FormaMetric': 'f32',
          'FormaRounding': 'f32', 'FormaCount': 'usize', 'FormaDuration': 'f64'}
SCALAR_C = {'FormaBool': 'FormaBool', 'FormaFloat': 'FormaFloat', 'FormaMetric': 'FormaMetric',
            'FormaRounding': 'FormaRounding', 'FormaCount': 'FormaCount', 'FormaDuration': 'FormaDuration'}
# `FormaDuration` хранит секунды в поле `seconds`, остальные скаляры — в `value`.
SCALAR_FIELD = {'FormaDuration': 'seconds'}
DOMAIN = {'FormaColor': 'FormaColor', 'FormaPadding': 'FormaPadding',
          'FormaSpacing': 'FormaSpacing', 'FormaSize': 'FormaSize',
          'FormaPos': 'FormaPos'}
PLAIN = {'FormaImageRegion': [('x', 'f32'), ('y', 'f32'), ('width', 'f32'), ('height', 'f32')],
         'FormaSpinnerSelection': [('index', 'usize')]}
FLAT = {'FormaDimensions': [('width', 'FormaSize'), ('height', 'FormaSize')],
        'FormaConstraints': [('min_width', 'FormaMetric'), ('max_width', 'FormaMetric'),
                             ('min_height', 'FormaMetric'), ('max_height', 'FormaMetric')],
        'FormaBorder': [('color', 'FormaColor'), ('width', 'FormaMetric')]}
PASS = {'i32', 'u32', 'i64', 'u64', 'usize', 'f32', 'f64', 'bool', 'u8', 'u16', 'i8', 'i16'}
SKIP = {'forma_reserved', 'kind', 'anon', 'children', 'events', 'out', 'component'}
# (C-структура, C-поле): счётчик массива, зеркалом которого заведует ручной
# слой (`forma::imperative::FormaFileFilter`), а не механическое зеркало.
DROP_WITH_ARRAY = {('FormaFileDialogConfig', 'filter_count')}
# C-сигнатура колбэка поля -> (трамплин, аргументы замыкания, возврат)
HSIG = {
    'Option<unsafe extern "C" fn(*mut FormaWidget, *mut std::ffi::c_void)>':
        ('tr_w', 'Widget', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, bool, *mut std::ffi::c_void)>':
        ('tr_wb', 'Widget, bool', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, f32, *mut std::ffi::c_void)>':
        ('tr_wf', 'Widget, f32', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, i32, *mut std::ffi::c_void)>':
        ('tr_wi', 'Widget, i32', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, usize, *mut std::ffi::c_void)>':
        ('tr_wu', 'Widget, usize', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, u64, *mut std::ffi::c_void)>':
        ('tr_w64', 'Widget, u64', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, *const std::os::raw::c_char, *mut std::ffi::c_void)>':
        ('tr_wc', 'Widget, &std::ffi::CStr', None),
    'Option<unsafe extern "C" fn(*mut FormaWidget, usize, *const std::os::raw::c_char, *mut std::ffi::c_void)>':
        ('tr_wuc', 'Widget, usize, &std::ffi::CStr', None),
}
deferred = []


def enum_body(nm):
    for kind, n, body in sysgen.TYPES:
        if n == nm and kind == 'enum':
            return body
    for n, (k, _f) in sysgen.LAYOUT.items():
        if n == nm and k == 'enum':
            return None
    return None


def enum_members(nm):
    b = enum_body(nm)
    if not b:
        return None
    out = []
    for part in b.split(','):
        part = part.split('/*')[0].split('//')[0].strip()
        m = re.match(r'^(FORMA_[A-Z0-9_]+)\s*(?:=\s*[-\w]+)?$', part)
        if m:
            out.append(m.group(1))
    return out or None


def node_fields():
    out = []
    for cn, _b, _u in KINDS:
        out.extend(sysgen.LAYOUT[cn][1])
    return out


SKIP_ENUMS = {'FormaEventType', 'FormaUIError'}


def fn_arg_types():
    """Типы аргументов и возвращаемых значений публичных функций.

    Перечисления, которые встречаются только в сигнатурах (`FormaWindowState`,
    `FormaProgressState`, `FormaFlashOperation`), нужны безопасному слою так же,
    как и поля структур: иначе императивные методы пропускают sys-enum наружу.
    """
    out = []
    for _name, args, ret in parse_fns():
        out.append(ret)
        for _nm, ty in args:
            out.append(ty)
    return out


def used_enums():
    names = []

    def add(t):
        if t in sysgen.LAYOUT and sysgen.LAYOUT[t][0] == 'enum' and t not in names:
            names.append(t)

    scan = list(node_fields())
    for rt in fn_arg_types():
        add(rt.strip('* ').split('<')[0].strip())
    for cn in sorted(sysgen.LAYOUT):
        if sysgen.LAYOUT[cn][0] == 'struct':
            scan.extend(sysgen.LAYOUT[cn][1])
    for _rn, rt, _cn in scan:
        add(rt)
    for extra in ('FormaSizeMode', 'FormaAlign'):
        if enum_members(extra) and extra not in names:
            names.append(extra)
    return [n for n in names if enum_members(n) and n not in SKIP_ENUMS]


def variant(cname, prefix):
    v = cname[len(prefix):] if cname.startswith(prefix) else cname
    v = ''.join(w[:1].upper() + w[1:].lower() for w in v.split('_') if w)
    v = re.sub(r'[^A-Za-z0-9]', '', v)
    if not v or v[0].isdigit():
        v = 'V' + (v or '?')
    return {'False': 'False_', 'True': 'True_', 'Type': 'Type_'}.get(v, v)


def emit_enums():
    L = ['//! Генерируется rust/tools/safegen.py — НЕ править руками.',
         '//! Безопасные зеркала перечислений публичного C API, встречающихся в',
         '//! дескрипторах узлов. Имена участников = C-константы без префикса.',
         '//! C хранит их как `c_int` и допускает неизвестное значение, поэтому',
         '//! `from_sys` возвращает `Option`: неизвестное число легально со стороны C,',
         '//! поэтому оно отвергается значением типа, а не паникой.',
         '',
         'use forma_sys as f;',
         '']
    n = 0
    for nm in used_enums():
        mem = enum_members(nm)
        pref = os.path.commonprefix(mem).rstrip('_')
        n += 1
        L.append('#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]')
        L.append('pub enum %s {' % nm)
        for c in mem:
            L.append('    %s,' % variant(c, pref))
        L.append('}')
        L.append('impl %s {' % nm)
        L.append('    pub(crate) fn to_sys(self) -> f::%s {' % nm)
        L.append('        match self {')
        for c in mem:
            L.append('            Self::%s => f::%s,' % (variant(c, pref), c))
        L.append('        }')
        L.append('    }')
        L.append('    /// Неизвестное C-значение => None (C допускает произвольный int).')
        L.append('    pub fn from_sys(v: f::%s) -> Option<Self> {' % nm)
        L.append('        match v {')
        for c in mem:
            L.append('            f::%s => Some(Self::%s),' % (c, variant(c, pref)))
        L.append('            _ => None,')
        L.append('        }')
        L.append('    }')
        L.append('}')
        L.append('impl Default for %s { fn default() -> Self { Self::%s } }' % (nm, variant(mem[0], pref)))
        L.append('')
    w(SRC, 'gen_enums.rs', L)
    return n


def classify(rt, cn, b, flds):
    """возвращает список (prop, safe_type, kind, path) для одного C-поля"""
    out = []
    if is_fnptr(rt):
        return None
    base = rt.replace('*', '').strip()
    if rt in PASS:
        out.append((rs(cn), rt, 'direct', cn))
    elif base in SCALAR:
        out.append((rs(cn), SCALAR[base], 'scalar:' + base, cn))
    elif base == 'FormaString':
        out.append((rs(cn), 'FormaText', 'text', cn))
    elif base in DOMAIN:
        out.append((rs(cn), DOMAIN[base], 'domain', cn))
    elif base in FLAT:
        for sub, srt in FLAT[base]:
            pn = sub if cn in ('size', 'constraints') else '%s_%s' % (cn, sub)
            if srt in SCALAR:
                out.append((rs(pn), SCALAR[srt], 'scalar:' + srt, '%s.%s' % (cn, sub)))
            else:
                out.append((rs(pn), DOMAIN[srt], 'leaf_domain', '%s.%s' % (cn, sub)))
    elif base in PLAIN:
        for sub, srt in PLAIN[base]:
            pn = sub if cn in ('selected',) else '%s_%s' % (cn, sub)
            out.append((rs(pn), srt, 'direct', '%s.%s' % (cn, sub)))
    elif base in sysgen.LAYOUT and sysgen.LAYOUT[base][0] == 'enum':
        out.append((rs(cn), base, 'enum', cn))
    elif rt == '*mut FormaImage':
        out.append((rs(cn), 'crate::image::FormaImage', 'image', cn))
    elif rt == 'FormaFontRef':
        out.append(('font', 'crate::font::FormaFont', 'font', cn))
    else:
        deferred.append('%s.%s : %s' % (b, cn, rt))
    return out


def is_fnptr(rt):
    return rt.startswith('Option<unsafe extern "C" fn(')


def userdata_of(cn, flds):
    cand = cn + '_userdata'
    if any(c == cand for _r, _t, c in flds):
        return cand
    # C-пара `height_fn` / `height_userdata`: сuffикс _fn отброшен
    if cn.endswith('_fn'):
        cand = cn[:-3] + '_userdata'
        if any(c == cand for _r, _t, c in flds):
            return cand
    if sum(1 for _r, _t, c in flds if c == 'userdata') == 1:
        return 'userdata'
    return None


ALLOW = '#![allow(unused_imports, unused_variables, dead_code)]'


def w(d, fn, lines):
    os.makedirs(d, exist_ok=True)
    out = list(lines)
    i = 0
    while i < len(out) and out[i].startswith('//!'):
        i += 1
    out.insert(i, ALLOW)
    io.open(os.path.join(d, fn), 'w', encoding='utf-8', newline='\n').write('\n'.join(out).rstrip('\n') + '\n')


def load_fntypes():
    """имя C-typedef колбэка => развёрнутая сигнатура из bindings.rs"""
    d = {}
    p = os.path.join(RUST, 'forma-sys', 'src', 'bindings.rs')
    for line in io.open(p, encoding='utf-8'):
        m = re.match(r'pub type (\w+) = (Option<unsafe extern "C" fn\(.*\)>);', line)
        if m:
            d[m.group(1)] = m.group(2)
    return d


FNTYPE = load_fntypes()


def sig_of(rt):
    return HSIG.get(rt) or HSIG.get(FNTYPE.get(rt, ''))


def gen_nodes():
    L = ['//! Генерируется rust/tools/safegen.py — НЕ править руками.',
         '//!',
         '//! Билдеры узлов. Имена типов = имена C-макросов `Fui*` (forma_ui.h);',
         '//! имена свойств = имена полей `FormaUI*Node` (для вложенных агрегатов —',
         '//! путь участника: `size.width` -> `width`, `constraints.min_width` ->',
         '//! `min_width`, `border.color` -> `border_color`).',
         '//! Каждый сеттер помечает C-поле `set = true`, т.е. передаёт ядру ровно',
         '//! ту же пару (значение, флаг), что и designated-initializer в C.',
         '',
         'use forma_sys as f;',
         'use crate::handle::Widget;',
         'use crate::gen_enums::*;',
         'use crate::value::{FormaColor, FormaDimensions, FormaPadding, FormaPos, FormaSize, FormaSpacing, FormaText};',
         '']
    tot_props = tot_h = 0
    for cn, b, umem in KINDS:
        flds = sysgen.LAYOUT[cn][1]
        props = []
        handlers = []
        bound_ud = set()
        for rn, rt, cfn in flds:
            if cfn in SKIP:
                continue
            if is_fnptr(rt) or rt in FNTYPE:
                spec = sig_of(rt)
                ud = userdata_of(cfn, flds)
                if not spec or not ud:
                    deferred.append('%s.%s : %s (нет трамплина или пары userdata)' % (b, cfn, rt))
                    continue
                handlers.append((cfn, ud, spec, len(handlers)))
                bound_ud.add(ud)
                continue
            if cfn in bound_ud:
                continue
            got = classify(rt, cfn, b, flds)
            if got:
                props.extend(got)
        # userdata, привязанный к трамплину, наружу не отдаём
        props = [x for x in props if x[3].split('.')[0] not in bound_ud]
        pn = props_name(b)
        L.append('#[derive(Default, Clone)]')
        L.append('pub struct %s {' % pn)
        for _p, st, _k, _path in props:
            L.append('    pub %s: Option<%s>,' % (_p, st))
        L.append('}')
        L.append('')
        fl = low(b)
        L.append('pub(crate) fn fill_%s(p: &%s, d: &mut f::%s, st: &mut crate::node::Store) {' % (fl, pn, cn))
        for p, st, k, path in props:
            if k == 'direct':
                L.append('    if let Some(v) = p.%s { d.%s = v; }' % (p, rspath(path)))
            elif k.startswith('scalar:'):
                c = SCALAR_C[k.split(':', 1)[1]]
                L.append('    if let Some(v) = p.%s { d.%s = f::%s { value: v, set: true }; }' % (p, rspath(path), c))
            elif k == 'text':
                L.append('    if let Some(v) = &p.%s { d.%s = st.text(v); }' % (p, rspath(path)))
            elif k in ('domain', 'leaf_domain'):
                L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
            elif k == 'enum':
                L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
            elif k == 'image':
                # Владелец-обёртка (Arc): заимствуем, а не перемещаем, иначе
                # билдер терял бы ресурс после первой materialize.
                L.append('    if let Some(v) = &p.%s { d.%s = v.as_raw_mut(); }' % (p, rspath(path)))
            elif k == 'font':
                L.append('    if let Some(v) = &p.%s { d.%s = f::FormaFontRef { value: v.as_raw(), set: true }; }'
                         % (p, rspath(path)))
        L.append('}')
        L.append('')
        L.append('/// Узел `%s` (forma_ui.h) <=> дескриптор `%s`.' % (b, cn))
        L.append('#[derive(Default)]')
        L.append('pub struct %s { pub(crate) p: %s, pub(crate) base: crate::node::Base }' % (b, pn))
        L.append('impl %s {' % b)
        L.append('    pub fn new() -> Self { Self::default() }')
        for p, st, k, _path in props:
            if k in ('domain', 'leaf_domain', 'text'):
                L.append('    pub fn %s(mut self, v: impl Into<%s>) -> Self { self.p.%s = Some(v.into()); self }'
                         % (p, st, p))
            elif k in ('image', 'font'):
                L.append('    pub fn %s(mut self, v: &%s) -> Self { self.p.%s = Some(v.clone()); self }' % (p, st, p))
            else:
                L.append('    pub fn %s(mut self, v: %s) -> Self { self.p.%s = Some(v); self }' % (p, st, p))
        for cfn, ud, spec, idx in handlers:
            args, ret = spec[1], (' -> ' + spec[2]) if spec[2] else ''
            L.append('    /// Обработчик `d.%s` с C-`userdata` = `d.%s`.' % (cfn, ud))
            L.append('    pub fn %s<F: FnMut(%s)%s + \'static>(mut self, f: F) -> Self {' % (cfn, args, ret))
            L.append('        self.base.h.push((%d, crate::handler::pack_%s(f)));' % (idx, spec[0]))
            L.append('        self')
            L.append('    }')
        L.append('    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {')
        L.append('        let mut d = f::%s::default();' % cn)
        L.append('        fill_%s(&self.p, &mut d, st);' % fl)
        has_name = any(c == 'name' for _r, _t, c in flds)
        if has_name:
            L.append('        let nm = self.p.name.as_ref();')
        else:
            L.append('        let nm: Option<&FormaText> = None;')
        L.append('        let (named, cell) = st.slot(nm);')
        if has_name:
            L.append('        d.name = named;')
        L.append('        d.events = self.base.events(st);')
        L.append('        d.children = self.base.children(st);')
        L.append('        d.out = cell;')
        for cfn, ud, spec, idx in handlers:
            L.append('        for (i, hb) in self.base.h.iter() {')
            L.append('            if *i == %d { d.%s = Some(crate::handler::%s); d.%s = hb.ptr(); }'
                     % (idx, cfn, spec[0], ud))
            L.append('        }')
        L.append('        let dp: *const f::%s = st.put(d);' % cn)
        L.append('        f::FormaUINode { kind: f::%s, anon: f::FormaUINode_anon { %s: dp } }'
                 % (kind_const(b), umem))
        L.append('    }')
        L.append('}')
        L.append('impl crate::node::Node for %s {' % b)
        L.append('    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }')
        L.append('    fn kind(&self) -> f::FormaUIKind { f::%s }' % kind_const(b))
        L.append('    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {')
        L.append('        %s::materialize(self, st)' % b)
        L.append('    }')
        L.append('}')
        L.append('')
        tot_props += len(props)
        tot_h += len(handlers)
    w(SRC, 'gen_nodes.rs', L)
    io.open(os.path.join(AUD, 'SAFE-DEFERRED.txt'), 'w', encoding='utf-8', newline='\n').write(
        '\n'.join(deferred) + '\n')
    print('safegen: builders=%d props=%d handlers=%d deferred=%d'
          % (len(KINDS), tot_props, tot_h, len(deferred)))


def parse_fns():
    """все `pub fn` из bindings.rs: (имя, [(arg, тип)], возврат) — со split по верхнему уровню."""
    p = os.path.join(RUST, 'forma-sys', 'src', 'bindings.rs')
    out = []
    for line in io.open(p, encoding='utf-8'):
        m = re.match(r'pub fn (\w+)\((.*)\) -> (.*);\s*$', line)
        if not m:
            continue
        nm, argtxt, ret = m.group(1), m.group(2), m.group(3)
        args, buf, depth = [], '', 0
        for ch in argtxt:
            if ch in '<([{':
                depth += 1
            elif ch in '>)]}':
                depth -= 1
            if ch == ',' and depth == 0:
                args.append(buf.strip())
                buf = ''
            else:
                buf += ch
        if buf.strip():
            args.append(buf.strip())
        al = []
        for a in args:
            if ': ' in a:
                k, t = a.split(': ', 1)
                al.append((k.strip(), t.strip()))
            else:
                al.append(('', a))
        out.append((nm, al, ret.strip()))
    return out


def props_of(cn, hint, want_handlers=True):
    """[(prop, safe_type, kind, path)] + handlers для одного C-структурного типа."""
    flds = sysgen.LAYOUT[cn][1]
    props, handlers, bound_ud = [], [], set()
    for rn, rt, cfn in flds:
        # Массив-указатель остаётся в `deferred`, а его счётчик в зеркале только
        # вводит в заблуждение: длину знает слой (срез в аргументе метода).
        if (cn, cfn) in DROP_WITH_ARRAY:
            continue
        # `kind` — двойной случай: в `FormaUIConfig` это дискриминатор узла,
        # который задаёт макрос, а в `FormaFileDialogConfig` — предметное поле
        # (`FormaFileDialogKind`), обязанное остаться в зеркале.
        if cfn == 'kind' and rt == 'FormaUIKind':
            continue
        if cfn in SKIP and cfn != 'kind':
            continue
        if is_fnptr(rt) or rt in FNTYPE:
            if not want_handlers:
                deferred.append('%s.%s : %s (обработчик config-слоя = метод виджета)' % (hint, cfn, rt))
                continue
            spec = sig_of(rt)
            ud = userdata_of(cfn, flds)
            if not spec or not ud:
                deferred.append('%s.%s : %s (нет трамплина или пары userdata)' % (hint, cfn, rt))
                continue
            handlers.append((cfn, ud, spec, len(handlers)))
            bound_ud.add(ud)
            continue
        if cfn in bound_ud:
            continue
        got = classify(rt, cfn, hint, flds)
        if got:
            props.extend(got)
    props = [x for x in props if x[3].split('.')[0] not in bound_ud]
    return props, handlers


FILL_KINDS = ('direct', 'text', 'domain', 'leaf_domain', 'enum', 'image', 'font')


def emit_fill(L, pn, cn, fl):
    """fill-функция props -> sys-структура (общий код для узлов и конфигов)."""
    props, _h = props_of(cn, fl, want_handlers=False)
    L.append('#[derive(Default, Clone)]')
    L.append('pub struct %s {' % pn)
    for p, st, _k, _path in props:
        L.append('    pub %s: Option<%s>,' % (p, st))
    L.append('}')
    L.append('')
    L.append('pub(crate) fn fill_%s(p: &%s, d: &mut f::%s, st: &mut crate::node::Store) {' % (fl, pn, cn))
    for p, st, k, path in props:
        if k == 'direct':
            L.append('    if let Some(v) = p.%s { d.%s = v; }' % (p, rspath(path)))
        elif k.startswith('scalar:'):
            c = SCALAR_C[k.split(':', 1)[1]]
            fld = SCALAR_FIELD.get(c, 'value')
            L.append('    if let Some(v) = p.%s { d.%s = f::%s { %s: v, set: true }; }' % (p, rspath(path), c, fld))
        elif k == 'text':
            L.append('    if let Some(v) = &p.%s { d.%s = st.text(v); }' % (p, rspath(path)))
        elif k in ('domain', 'leaf_domain', 'enum'):
            L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
        elif k == 'image':
            L.append('    if let Some(v) = &p.%s { d.%s = v.as_raw_mut(); }' % (p, rspath(path)))
        elif k == 'font':
            L.append('    if let Some(v) = &p.%s { d.%s = f::FormaFontRef { value: v.as_raw(), set: true }; }'
                     % (p, rspath(path)))
    L.append('}')
    L.append('')
    return props


def emit_read(L, pn, cn, fl, props):
    """Readback sys-структуры -> безопасное зеркало (обратная сторона fill).

    Нужен для `forma_*_get`: ядро заполняет C-дескриптор, слой обязан вернуть
    значения без единого указателя наружу. Поля, которые нельзя
    восстановить безопасно (`*mut FormaImage`, `FormaFontRef` — указатели на
    ресурсы ядра, а не значения), остаются `None` и перечислены в комментарии.
    """
    skipped = [p for p, _st, k, _pa in props if k in ('image', 'font')]
    L.append('/// Readback `f::%s`: поля без флага `set` дают `None`.' % cn)
    if skipped:
        L.append('/// Не восстанавливаются (указатели на ресурсы ядра): %s.' % ', '.join(skipped))
    L.append('#[allow(unused_assignments, unused_variables)]')
    L.append('pub(crate) fn read_%s(s: &f::%s) -> %s {' % (fl, cn, pn))
    L.append('    let mut out = %s::default();' % pn)
    for p, st, k, path in props:
        sp = 's.' + rspath(path)
        if k == 'direct':
            L.append('    out.%s = Some(%s);' % (p, sp))
        elif k.startswith('scalar:'):
            c = SCALAR_C[k.split(':', 1)[1]]
            fld = SCALAR_FIELD.get(c, 'value')
            L.append('    if %s.set { out.%s = Some(%s.%s); }' % (sp, p, sp, fld))
        elif k == 'text':
            L.append('    out.%s = unsafe { crate::value::FormaText::from_sys(%s) };' % (p, sp))
        elif k in ('domain', 'leaf_domain', 'enum'):
            L.append('    out.%s = %s::from_sys(%s);' % (p, st, sp))
    L.append('    out')
    L.append('}')
    L.append('')


def gen_cfg():
    """Безопасные зеркала `Forma*Config` — тот же набор полей и имён, что в C."""
    L = ['//! Генерируется rust/tools/safegen.py — НЕ править руками.',
         '//!',
         '//! Безопасные зеркала конфигураций императивного слоя (`Forma*Config`).',
         '//! Имя типа = имя C-структуры, имена полей = имена её полей; владение',
         '//! строками остаётся на стороне Rust (Store живёт весь вызов), поэтому',
         '//! в публичной сигнатуре нет сырых указателей.',
         '',
         'use forma_sys as f;',
         'use crate::gen_enums::*;',
         'use crate::value::{FormaColor, FormaDimensions, FormaPadding, FormaPos, FormaSize, FormaSpacing, FormaText};',
         '']
    n = 0
    for cn in sorted(sysgen.LAYOUT):
        if sysgen.LAYOUT[cn][0] != 'struct':
            continue
        # `FormaTooltipStyle` — не *Config, но тот же узор set/unset-полей, и
        # требует и записи, и чтения (forma_window_set/get_tooltip_style).
        if not (cn.endswith('Config') or cn == 'FormaTooltipStyle'):
            continue
        if not has_cfg_fields(cn):
            continue
        n += 1
        props = emit_fill(L, cn, cn, 'cfg_' + snake(cn))
        emit_read(L, cn, cn, 'cfg_' + snake(cn), props)
    w(SRC, 'gen_cfg.rs', L)
    return n


def snake(camel):
    s = re.sub(r'(?<!^)(?=[A-Z])', '_', camel)
    return s.lower().replace('__', '_')


def has_cfg_fields(cn):
    try:
        props, _h = props_of(cn, 'x', want_handlers=False)
    except KeyError:
        return False
    return bool(props)


WIDGET_ARG = ('*mut FormaWidget', '*const FormaWidget')
RAW_ARG = ('f32', 'bool', 'u64', 'u32', 'i32', 'usize', 'FormaSubscription',
           'std::os::raw::c_int', 'i64', 'u64 ')


HAND_WIDGET = {
    'forma_widget_detach', 'forma_widget_attach', 'forma_widget_is_detached',
    'forma_widget_delete', 'forma_widget_set_background', 'forma_widget_set_tooltip',
    'forma_widget_set_name', 'forma_widget_set_focus', 'forma_widget_is_focused',
    'forma_widget_set_weight', 'forma_widget_get_name', 'forma_widget_get_bounds',
    'forma_widget_get_dimensions',
}

# Операции, физически уничтожающие виджет: sparse-запись слоя снимается тем же
# вызовом — это точки релиза «delete» и «destroy».
FORGET = {'forma_widget_destroy', 'forma_recycler_destroy'}

# Операции, снимающие поведение без уничтожения виджета: слой освобождает их
# payload сразу, а не к смерти виджета. Ключ — C-имя, значение — имя
# аргумента id подписки в прототипе заголовка.
UNPIN = {'forma_widget_off': 'subscription'}

def gen_widgets():
    """impl Widget: все публичные C-функции, чей первый аргумент — виджет."""
    fns = parse_fns()
    L = ['//! Генерируется rust/tools/safegen.py — НЕ править руками.',
         '//!',
         '//! Императивный слой поверх проверенных дескрипторов: каждый метод',
         '//! = одна публичная C-функция, имя = имя функции без `forma_widget_`',
         '//! (общие операции) или без `forma_` (операции вида). Перед вызовом',
         '//! дескриптор резолвится ядром, поэтому метод не может работать с уже',
         '//! уничтоженным виджетом. Payload обработчика крепится к записи',
         '//! реестра и снимается вместе с ней.',
         '',
         'use forma_sys as f;',
         'use crate::handle::Widget;',
         'use crate::node::Store;',
         'use crate::value::{FormaColor, FormaConstraints, FormaDimensions, FormaPos};',
         'use crate::gen_cfg::*;',
         'use crate::events::FormaEventType;',
         'use std::ffi::CString;',
         '',
         'impl Widget {']
    done = 0
    for nm, args, ret in fns:
        if not nm.startswith('forma_') or not args:
            continue
        if nm in HAND_WIDGET:
            continue
        a0, t0 = args[0]
        if t0 not in WIDGET_ARG:
            continue
        body, ps, es, skip = [], [], [], False
        i = 1
        ud_for = None
        while i < len(args):
            a, t = args[i]
            i += 1
            if t in WIDGET_ARG:
                ps.append('%s: &Widget' % a)
                body.append('        let Some(%s) = %s.resolve() else { return %s };' % (a, a, dflt(ret)))
                es.append('%s as *const _ as *mut _' % a if t == '*const FormaWidget' else a)
            elif t == '*mut FormaWindow':
                ps.append('%s: &crate::window::FormaWindow' % a)
                es.append('%s.as_raw()' % a)
            elif t == '*const std::os::raw::c_char':
                ps.append('%s: &str' % a)
                body.append('        let Ok(__c_%s) = CString::new(%s) else { return %s };' % (a, a, dflt(ret)))
                es.append('__c_%s.as_ptr()' % a)
            elif t == 'FormaColor':
                ps.append('%s: impl Into<FormaColor>' % a)
                es.append('%s.into().to_sys()' % a)
            elif t == 'FormaPos':
                ps.append('%s: FormaPos' % a)
                es.append('%s.to_sys()' % a)
            elif t == 'FormaDimensions':
                ps.append('%s: FormaDimensions' % a)
                es.append('%s.to_sys()' % a)
            elif t == 'FormaConstraints':
                ps.append('%s: FormaConstraints' % a)
                es.append('%s.to_sys()' % a)
            elif t == 'FormaMetric':
                ps.append('%s: f32' % a)
                es.append('f::FormaMetric { value: %s, set: true }' % a)
            elif t == 'FormaEventType':
                ps.append('%s: FormaEventType' % a)
                es.append('%s.to_sys()' % a)
            elif t == 'FormaWidgetReorder':
                ps.append('%s: crate::widget::FormaWidgetReorder' % a)
                es.append('%s.to_sys()' % a)
            elif t in RAW_ARG:
                ps.append('%s: %s' % (a, 'u64' if t == 'FormaSubscription' else t))
                es.append(a)
            elif t in FNTYPE or is_fnptr(t):
                spec = sig_of(t)
                if not spec:
                    skip = True
                    deferred.append('%s: нет трамплина для %s' % (nm, t))
                    break
                tr, cargs, _r2 = spec
                ps.append('%s: impl FnMut(%s) + \'static' % (a, cargs))
                body.append('        let __h = crate::handler::pack_%s(%s);' % (tr, a))
                body.append('        let __ud = __h.ptr();')
                es.append('Some(crate::handler::%s)' % tr)
                ud_for = a
                if i < len(args) and args[i][1] == '*mut std::ffi::c_void':
                    i += 1
                    es.append('__ud')
            elif t.startswith('*const Forma') and t.endswith('Config'):
                cn = t.split()[-1]
                ps.append('%s: &%s' % (a, cn))
                body.append('        let mut __st = Store::default();')
                body.append('        let mut __cfg = f::%s::default();' % cn)
                body.append('        fill_cfg_%s(%s, &mut __cfg, &mut __st);' % (snake(cn), a))
                es.append('&__cfg')
            elif t.startswith('*mut Forma') or t in ('*mut f32', '*mut FormaPos', '*mut FormaRect'):
                skip = True
                deferred.append('%s: обратный маппинг %s (нужен from_sys-слой)' % (nm, t))
                break
            else:
                skip = True
                deferred.append('%s: неподдержанный аргумент %s: %s' % (nm, a, t))
                break
        if skip:
            continue
        call = 'f::%s(%s)' % (nm, ', '.join(['w'] + es))
        if ret == 'bool':
            body.append('        let __r = unsafe { %s };' % call)
            if ud_for:
                body.append('        if __r { crate::handle::pin(self.id, __h); }')
            if nm in UNPIN:
                body.append('        if __r { crate::handle::unpin(self.id, %s); }' % UNPIN[nm])
            if nm in FORGET:
                body.append('        if __r { crate::handle::forget_widget(self.id); }')
            body.append('        __r')
            sig = 'pub fn %s(&self%s) -> bool' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
        elif ret == '*mut FormaWidget':
            body.append('        let __r = unsafe { %s };' % call)
            if ud_for:
                body.append('        if !__r.is_null() { crate::handle::pin(self.id, __h); }')
            body.append('        self.child(__r)')
            sig = 'pub fn %s(&self%s) -> Option<Widget>' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
        elif ret in ('f32', 'u64', 'bool'):
            body.append('        unsafe { %s }' % call)
            sig = 'pub fn %s(&self%s) -> %s' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '', ret)
        elif ret == '*const std::os::raw::c_char':
            body.append('        let __r = unsafe { %s };' % call)
            body.append('        if __r.is_null() { return None; }')
            body.append('        Some(unsafe { std::ffi::CStr::from_ptr(__r) }.to_string_lossy().into_owned())')
            sig = 'pub fn %s(&self%s) -> Option<String>' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
        elif ret == 'FormaDimensions':
            body.append('        let __r = unsafe { %s };' % call)
            body.append('        FormaDimensions::from_sys(__r)')
            sig = 'pub fn %s(&self%s) -> Option<FormaDimensions>' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
        else:
            deferred.append('%s: необработанный возврат %s' % (nm, ret))
            continue
        L.append('    /// `%s`.' % nm)
        L.append('    %s {' % sig)
        L.append('        let Some(w) = self.resolve() else { return %s };' % dflt(ret))
        L.extend(body)
        L.append('    }')
        L.append('')
        done += 1
    L.append('}')
    w(SRC, 'gen_widgets.rs', L)
    return done


CREATE_DOC = [
    '//! Генерируется rust/tools/safegen.py — НЕ править руками.',
    '//!',
    '//! Императивное создание виджетов (`forma_<вид>_create`) поверх живого окна',
    '//! (полное покрытие императивного API). Контракт ядра: `create` строит',
    '//! виджет ВНЕ дерева (forma_box.c:860-886), в дерево его ставит',
    '//! `forma_widget_add` или `forma_window_set_root`; unattached-виджет',
    '//! уничтожается `forma_widget_destroy` (forma_widget.h:112-128).',
    '//! Дескриптор выдаёт `crate::imperative::created`: имя виджету не нужно —',
    '//! живость держится на ядреном `FormaObjectId`, который читается из самого',
    '//! объекта (`forma_widget_get_id`), а не из поиска по имени.',
    '',
    'use forma_sys as f;',
    'use crate::gen_cfg::*;',
    'use crate::handle::Widget;',
    'use crate::imperative::FormaUiContext;',
    'use crate::node::Store;',
    'use crate::window::FormaWindow;',
    '',
    'impl FormaWindow {',
]


def gen_creates():
    """impl FormaWindow и impl FormaUiContext: все `forma_<вид>_create`."""
    L, m, n = list(CREATE_DOC), [], 0
    for nm, args, ret in parse_fns():
        if ret != '*mut FormaWidget' or len(args) != 2 or not nm.endswith('_create'):
            continue
        (_a0, t0), (_a1, t1) = args
        if t0 != '*mut FormaWindow' or not (t1.startswith('*const Forma') and t1.endswith('Config')):
            continue
        cn = t1.split()[-1]
        m.append('    /// `%s`.' % nm)
        m.append('    pub fn %s(&self, config: &%s) -> Option<Widget> {' % (nm[len('forma_'):], cn))
        m.append('        let mut __st = Store::default();')
        m.append('        let mut __cfg = f::%s::default();' % cn)
        m.append('        fill_cfg_%s(config, &mut __cfg, &mut __st);' % snake(cn))
        m.append('        let __r = unsafe { f::%s(self.raw(), &__cfg) };' % nm)
        m.append('        crate::imperative::created(self.raw(), __r)')
        m.append('    }')
        m.append('')
        n += 1
    L.extend(m)
    L.append('}')
    # Тот же набор методов доступен из колбэков ядра, где `&FormaWindow`
    # передать нельзя (замыкание обязано быть `'static`): см. FormaUiContext.
    L.append('')
    L.append('/// Те же фабрики для контекста построения: колбэки ядра')
    L.append('/// (`FormaTemplate::create`/`fill`) не могут получить `&FormaWindow`.')
    L.append('impl FormaUiContext<\'_> {')
    L.extend(m)
    L.append('}')
    w(SRC, 'gen_create.rs', L)
    return n


def gen_getters():
    """impl Widget: readback-операции (`forma_<вид>_get`, общие get-пары)."""
    L = ['//! Генерируется rust/tools/safegen.py — НЕ править руками.',
         '//!',
         '//! Обратная сторона императивного слоя: `forma_*_get` возвращает',
         '//! текущую конфигурацию виджета. Ядро копирует значения в C-дескриптор,',
         '//! слой разворачивает его в безопасное зеркало без указателей;',
         '//! unset-поля остаются `None`, потому что unset в C — это «не задано»,',
         '//! а не ноль (forma_widget.h:153-155, 216-221).',
         '',
         'use forma_sys as f;',
         'use crate::gen_cfg::*;',
         'use crate::handle::Widget;',
         'use crate::value::{FormaConstraints, FormaPos};',
         '',
         'impl Widget {']
    n = 0
    for nm, args, ret in parse_fns():
        if ret != 'bool' or len(args) < 2 or not args[0][1] == '*const FormaWidget':
            continue
        outs = [a for a in args[1:] if a[1].startswith('*mut')]
        ins = [a for a in args[1:] if not a[1].startswith('*mut')]
        if ins:
            continue
        meth = strip_nm(nm)
        warg = 'w'
        if len(outs) == 1 and outs[0][1].startswith('*mut Forma') and outs[0][1].endswith('Config'):
            cn = outs[0][1].split()[-1]
            L.append('    /// `%s`.' % nm)
            L.append('    pub fn %s(&self) -> Option<%s> {' % (meth, cn))
            L.append('        let Some(w) = self.resolve() else { return None };')
            L.append('        let mut __c = f::%s::default();' % cn)
            L.append('        if !unsafe { f::%s(%s, &mut __c) } {' % (nm, warg))
            L.append('            return None;')
            L.append('        }')
            L.append('        Some(read_cfg_%s(&__c))' % snake(cn))
            L.append('    }')
            L.append('')
            n += 1
        elif len(outs) == 1 and outs[0][1] == '*mut FormaConstraints':
            L.append('    /// `%s`.' % nm)
            L.append('    pub fn %s(&self) -> Option<FormaConstraints> {' % meth)
            L.append('        let Some(w) = self.resolve() else { return None };')
            L.append('        let mut __c = f::FormaConstraints::default();')
            L.append('        if !unsafe { f::%s(%s, &mut __c) } {' % (nm, warg))
            L.append('            return None;')
            L.append('        }')
            L.append('        Some(FormaConstraints::from_sys(__c))')
            L.append('    }')
            L.append('')
            n += 1
        elif len(outs) == 2 and all(a[1] == '*mut FormaPos' for a in outs):
            L.append('    /// `%s`: каждая ось независимо задана/не задана.' % nm)
            L.append('    pub fn %s(&self) -> Option<(Option<FormaPos>, Option<FormaPos>)> {' % meth)
            L.append('        let Some(w) = self.resolve() else { return None };')
            L.append('        let (mut __a, mut __b) = (f::FormaPos::default(), f::FormaPos::default());')
            L.append('        if !unsafe { f::%s(%s, &mut __a, &mut __b) } {' % (nm, warg))
            L.append('            return None;')
            L.append('        }')
            L.append('        Some((FormaPos::from_sys(__a), FormaPos::from_sys(__b)))')
            L.append('    }')
            L.append('')
            n += 1
        elif len(outs) == 2 and all(a[1] == '*mut f32' for a in outs):
            L.append('    /// `%s`.' % nm)
            L.append('    pub fn %s(&self) -> Option<(f32, f32)> {' % meth)
            L.append('        let Some(w) = self.resolve() else { return None };')
            L.append('        let (mut __a, mut __b) = (0.0f32, 0.0f32);')
            L.append('        if !unsafe { f::%s(%s, &mut __a, &mut __b) } {' % (nm, warg))
            L.append('            return None;')
            L.append('        }')
            L.append('        Some((__a, __b))')
            L.append('    }')
            L.append('')
            n += 1
    L.append('}')
    w(SRC, 'gen_get.rs', L)
    return n


def strip_nm(nm):
    if nm.startswith('forma_widget_'):
        return nm[len('forma_widget_'):]
    return nm[len('forma_'):]


def dflt(ret):
    return {'bool': 'false', 'f32': '0.0', 'u64': '0'}.get(
        ret, 'None' if ret.startswith('*') or ret == 'FormaDimensions' else 'Default::default()')


if __name__ == '__main__':
    sysgen.run()
    print('enums:', ', '.join(used_enums()))
    emit_enums()
    gen_nodes()
    print('safegen: cfg=%d widget_methods=%d creates=%d getters=%d deferred_total=%d'
          % (gen_cfg(), gen_widgets(), gen_creates(), gen_getters(), len(deferred)))
    io.open(os.path.join(AUD, 'SAFE-DEFERRED.txt'), 'w', encoding='utf-8', newline='\n').write(
        '\n'.join(deferred) + '\n')
