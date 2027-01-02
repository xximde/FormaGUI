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
     (список попадает в лог гейта, а не молча исчезает);
  build/rust-gates/SAFE-DEFERRED.tsv — те же записи колонками
     `class/symbol/detail`: класс причины берётся из закрытого словаря
     DEFER_CLASSES, неклассифицированная запись валит прогон (блок C, §4.7).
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
SRC = sysgen.gen_out('forma/src')
# Отчёты гейтов — туда же, куда и поколения: иначе прогон в песочнице
# (`FORMA_GEN_OUT`) затирает артефакт рабочего дерева, и «изоляция» фиктивная.
AUD = (os.environ.get('RUST_GATES_DIR')
       or os.path.join(sysgen.GEN_SANDBOX or REPO, 'build', 'rust-gates'))
os.makedirs(AUD, exist_ok=True)

# Строители узлов берутся из заголовков: `Fui*`-макрос в forma_ui.h несёт всю
# тройку «билдер -> участник FormaUINode -> дескриптор», поэтому ручная таблица
# не нужна (блок C, §4.2). Порядок — по месту дескриптора в заголовке, он же
# порядок объявления виджетов: так вывод не зависит от обхода словаря и совпадает
# с прежней ручной таблицей побайтово.
#
# Исключения объявлены явно и проверяются на живость: если макрос исчезнет из
# заголовка, генератор упадёт, а не потеряет строитель молча.
MANUAL_BUILDERS = ('FuiComponent',)   # компонент собирается руками (component.rs)


def read_model():
    """Каноническая модель sysgen: из памяти после sysgen.run(), иначе из файла
    (другие тулзы импортируют safegen без прогона генератора)."""
    if sysgen.MODEL:
        return sysgen.MODEL
    import json
    return json.loads(io.open(os.path.join(AUD, 'API-MODEL.json'),
                              encoding='utf-8').read())


def kinds_from_model(model):
    rows = [r for r in model['node_builders'] if r[0] not in MANUAL_BUILDERS]
    missing = [b for b in MANUAL_BUILDERS
               if b not in {r[0] for r in model['node_builders']}]
    if missing:
        raise SystemExit('safegen: MANUAL_BUILDERS называет строитель(ы) %s, '
                         'которого нет среди `Fui*`-макросов заголовков — '
                         'исключение устарело' % ', '.join(missing))
    for r in rows:
        if r[2] not in model['types']:
            raise SystemExit('safegen: строитель %s ссылается на дескриптор %s, '
                             'которого нет в модели' % (r[0], r[2]))
    def key(r):
        t = model['types'][r[2]]
        return (t.get('header', ''), t.get('line', 0))
    return [(r[2], r[0], rs(r[1])) for r in sorted(rows, key=key)]


# Заполняется init_kinds() после разбора заголовков (см. __main__).
KINDS = []


def init_kinds():
    KINDS[:] = kinds_from_model(read_model())
    return KINDS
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
# Скалярные домены C восстановлены как именованные типы (value.rs), а не
# примитивы; unset остаётся `Option<T>` (см. шапку value.rs).
SCALAR_C = {'FormaBool': 'FormaBool', 'FormaFloat': 'FormaFloat', 'FormaMetric': 'FormaMetric',
            'FormaRounding': 'FormaRounding', 'FormaCount': 'FormaCount', 'FormaDuration': 'FormaDuration'}
# readback: имя C-типа -> helper `crate::value::*` (Option<домен> из set-поля).
SCALAR_READ = {'FormaBool': 'bool', 'FormaFloat': 'float', 'FormaMetric': 'metric',
               'FormaRounding': 'rounding', 'FormaCount': 'count', 'FormaDuration': 'duration'}
DOMAIN = {'FormaColor': 'FormaColor', 'FormaPadding': 'FormaPadding',
          'FormaSpacing': 'FormaSpacing', 'FormaSize': 'FormaSize',
          'FormaPos': 'FormaPos',
          # Единые доменные типы вместо разворота в листья: поля независимы,
          # unset каждого поля выражен внутри типа (FormaBorder) или сам тип
          # несёт set (FormaImageRegion/FormaSpinnerSelection).
          'FormaBorder': 'FormaBorder',
          'FormaImageRegion': 'FormaImageRegion',
          'FormaSpinnerSelection': 'FormaSpinnerSelection'}
# Домены, несущие unset ВНУТРИ типа (решение A3.2/A2.3: «не задано» не
# дублируется внешним Option). Prop идёт без Option, Default типа = unset,
# fill пишет значение безусловно (Unset.to_sys() = set:false = C-ноль).
DOMAIN_UNSET = {'FormaPos', 'FormaSpinnerSelection'}
# `FormaDimensions`/`FormaConstraints` остаются развёрнутыми: в C это
# агрегаты из независимых значений (FormaSize ×2 / FormaMetric ×4),
# отдельного типа-обёртки в C нет.
FLAT = {'FormaDimensions': [('width', 'FormaSize'), ('height', 'FormaSize')],
        'FormaConstraints': [('min_width', 'FormaMetric'), ('max_width', 'FormaMetric'),
                             ('min_height', 'FormaMetric'), ('max_height', 'FormaMetric')]}
PASS = {'i32', 'u32', 'i64', 'u64', 'usize', 'f32', 'f64', 'bool', 'u8', 'u16', 'i8', 'i16'}
SKIP = {'forma_reserved', 'kind', 'anon', 'children', 'events', 'out', 'component'}
# (C-структура, C-поле): счётчик массива, зеркалом которого заведует ручной
# слой (`forma::imperative::FormaFileFilter`), а не механическое зеркало.
DROP_WITH_ARRAY = {('FormaFileDialogConfig', 'filter_count')}
# Конфиги, владельцем публичного типа которых является ручной модуль
# (window.rs/popup.rs/tray.rs определяют их с доменными сеттерами): генерировать
# второй публичный тип с тем же C-именем = дубликат сущности.
HAND_CFG = {'FormaWindowConfig', 'FormaPopupConfig', 'FormaFloatWinConfig',
            'FormaTrayConfig', 'FormaTrayEntryConfig'}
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
    # Recycler: height_fn/template_fn — не виджетные сигнатуры (u64-индекс).
    'Option<unsafe extern "C" fn(u64, *mut std::ffi::c_void) -> f32>':
        ('tr_h', 'u64', 'f32'),
    'Option<unsafe extern "C" fn(u64, *mut std::ffi::c_void) -> u32>':
        ('tr_t', 'u64', 'u32'),
}
deferred = []
# Закрытый словарь причин, по которой C-символ не связан безопасным кодом.
# Каждая запись обязана быть названа классом: `unclassified` падает в конце
# прогона, поэтому новое «не разобрано» не может протихо пройти в отчёт.
# Классы перечислены только те, что реально возникают на текущих заголовках;
# новое значение сюда попадает вместе с местом вызова, иначе оно упадёт как
# `unclassified` — расширить словарь дешевле, чем потерять проверку.
DEFER_CLASSES = ('unmapped-field', 'no-trampoline', 'no-slot-tag',
                 'handler-is-widget-method', 'reverse-mapping',
                 'unsupported-arg', 'unsupported-return')


def defer(cls, sym, detail):
    """Отложить связь можно только по известной причине (блок C, §4.7)."""
    deferred.append((cls if cls in DEFER_CLASSES else 'unclassified', sym, detail))


def write_deferred():
    """Отчёт об отложенных связях: человекочитаемый TXT и машиночитаемый TSV.

    Порядок записей детерминирован (сортировка по классу и символу), поэтому
    файл стабилен между прогонами и его изменение видно в диффе. Возвращает
    (всего записей, число `unclassified`) — вызывающий завершает прогон с
    ненулевым кодом, если классификации не хватает (§4.7, §5).
    """
    rows = sorted(deferred)
    unc = [r for r in rows if r[0] == 'unclassified']
    io.open(os.path.join(AUD, 'SAFE-DEFERRED.txt'), 'w', encoding='utf-8',
            newline='\n').write('\n'.join('%-25s %-34s %s' % r for r in rows) + '\n')
    io.open(os.path.join(AUD, 'SAFE-DEFERRED.tsv'), 'w', encoding='utf-8',
            newline='\n').write('class\tsymbol\tdetail\n'
                                + '\n'.join('\t'.join(r) for r in rows) + '\n')
    return len(rows), len(unc)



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
    elif base in SCALAR_C:
        out.append((rs(cn), SCALAR_C[base], 'scalar', cn))
    elif base == 'FormaString':
        out.append((rs(cn), 'FormaText', 'text', cn))
    elif base in DOMAIN:
        out.append((rs(cn), DOMAIN[base], 'domain_u' if base in DOMAIN_UNSET else 'domain', cn))
    elif base == 'FormaEffects':
        out.append((rs(cn), 'Vec<FormaEffect>', 'effects', cn))
    elif base == 'FormaSpinnerValues':
        out.append((rs(cn), 'Vec<FormaText>', 'values', cn))
    elif base in FLAT:
        for sub, srt in FLAT[base]:
            pn = sub if cn in ('size', 'constraints') else '%s_%s' % (cn, sub)
            if srt in SCALAR_C:
                out.append((rs(pn), SCALAR_C[srt], 'scalar', '%s.%s' % (cn, sub)))
            else:
                out.append((rs(pn), DOMAIN[srt], 'domain', '%s.%s' % (cn, sub)))
    elif base in sysgen.LAYOUT and sysgen.LAYOUT[base][0] == 'enum':
        out.append((rs(cn), base, 'enum', cn))
    elif rt == '*mut FormaImage':
        out.append((rs(cn), 'crate::image::FormaImage', 'image', cn))
    elif rt == 'FormaFontRef':
        out.append((rs(cn), 'FormaFontRef', 'font_ref', cn))
    else:
        defer('unmapped-field', '%s.%s' % (b, cn), rt)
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
    p = sysgen.gen_out('forma-sys/src/bindings.rs')
    for line in io.open(p, encoding='utf-8'):
        # `-> ret` в конце сигнатуры: `.*` жадно съедает строку до `;`
        m = re.match(r'pub type (\w+) = (Option<unsafe extern "C" fn\(.*);', line)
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
         'use crate::value::{FormaBool, FormaBorder, FormaColor, FormaCount, FormaDimensions, FormaDuration,',
         '                FormaEffect, FormaFloat, FormaFontRef, FormaImageRegion, FormaMetric, FormaPadding,',
         '                FormaPos, FormaRounding, FormaSize, FormaSpinnerSelection, FormaSpacing, FormaText};',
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
                    defer('no-trampoline', '%s.%s' % (b, cfn), rt)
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
        for _p, st, k, _path in props:
            if k == 'domain_u':
                L.append('    pub %s: %s,' % (_p, st))
            else:
                L.append('    pub %s: Option<%s>,' % (_p, st))
        L.append('}')
        L.append('')
        fl = low(b)
        L.append('pub(crate) fn fill_%s(p: &%s, d: &mut f::%s, st: &mut crate::node::Store) {' % (fl, pn, cn))
        for p, st, k, path in props:
            if k == 'direct':
                L.append('    if let Some(v) = p.%s { d.%s = v; }' % (p, rspath(path)))
            elif k == 'scalar':
                L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
            elif k == 'text':
                L.append('    if let Some(v) = &p.%s { d.%s = st.text(v); }' % (p, rspath(path)))
            elif k == 'domain_u':
                L.append('    d.%s = p.%s.to_sys();' % (rspath(path), p))
            elif k in ('domain', 'enum'):
                L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
            elif k == 'image':
                # Владелец-обёртка (Arc): заимствуем, а не перемещаем, иначе
                # билдер терял бы ресурс после первой materialize.
                L.append('    if let Some(v) = &p.%s { d.%s = v.as_raw_mut(); }' % (p, rspath(path)))
            elif k == 'font_ref':
                L.append('    if let Some(v) = &p.%s { d.%s = v.clone().to_sys(); }' % (p, rspath(path)))
            elif k == 'effects':
                # Пустой список = явная очистка (set:true, count:0 =
                # forma_effects_clear); отсутствие пропа = set:false.
                L.append('    if let Some(v) = &p.%s { d.%s = st.effects(v); }' % (p, rspath(path)))
            elif k == 'values':
                L.append('    if let Some(v) = &p.%s {' % p)
                L.append('        let (__items, __count) = st.cstr_array(v);')
                L.append('        d.%s = f::FormaSpinnerValues { items: __items, count: __count, set: true };' % rspath(path))
                L.append('    }')
        L.append('}')
        L.append('')
        L.append('/// Узел `%s` (forma_ui.h) <=> дескриптор `%s`.' % (b, cn))
        L.append('#[derive(Default)]')
        L.append('pub struct %s { pub(crate) p: %s, pub(crate) base: crate::node::Base }' % (b, pn))
        L.append('impl %s {' % b)
        L.append('    pub fn new() -> Self { Self::default() }')
        for p, st, k, _path in props:
            if k in ('domain', 'text', 'scalar'):
                # Сеттер с неявным Into: литерал/примитив -> доменный тип C
                # (правило A1: один неявный путь в ui! и императивном API).
                L.append('    pub fn %s(mut self, v: impl Into<%s>) -> Self { self.p.%s = Some(v.into()); self }'
                         % (p, st, p))
            elif k == 'domain_u':
                # Unset внутри типа: сеттер пишет значение без Option,
                # «не менять» = не вызывать сеттер (Default = Unset).
                L.append('    pub fn %s(mut self, v: impl Into<%s>) -> Self { self.p.%s = v.into(); self }'
                         % (p, st, p))
            elif k == 'image':
                L.append('    pub fn %s(mut self, v: &%s) -> Self { self.p.%s = Some(v.clone()); self }' % (p, st, p))
            elif k == 'font_ref':
                # Три состояния = FormaFontRef::Default (set+NULL, сброс к
                # дефолту) / Font(&font); unset — просто не вызывать сеттер.
                L.append('    pub fn %s(mut self, v: impl Into<FormaFontRef>) -> Self { self.p.%s = Some(v.into()); self }'
                         % (p, p))
            elif k == 'effects':
                L.append('    pub fn %s(mut self, v: impl IntoIterator<Item = impl Into<FormaEffect>>) -> Self '
                         '{ self.p.%s = Some(v.into_iter().map(Into::into).collect()); self }' % (p, p))
            elif k == 'values':
                L.append('    pub fn %s(mut self, v: impl IntoIterator<Item = impl Into<FormaText>>) -> Self '
                         '{ self.p.%s = Some(v.into_iter().map(Into::into).collect()); self }' % (p, p))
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
        L.append('        let (named, cell) = st.slot(nm, self.base.out);')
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
    print('safegen: builders=%d props=%d handlers=%d deferred=%d'
          % (len(KINDS), tot_props, tot_h, len(deferred)))


def parse_fns():
    """все `pub fn` из bindings.rs: (имя, [(arg, тип)], возврат) — со split по верхнему уровню."""
    p = sysgen.gen_out('forma-sys/src/bindings.rs')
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
                defer('handler-is-widget-method', '%s.%s' % (hint, cfn), rt)
                continue
            spec = sig_of(rt)
            ud = userdata_of(cfn, flds)
            if not spec or not ud:
                defer('no-trampoline', '%s.%s' % (hint, cfn), rt)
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


FILL_KINDS = ('direct', 'text', 'domain', 'scalar', 'enum', 'image', 'font_ref', 'effects', 'values')


def emit_fill(L, pn, cn, fl):
    """fill-функция props -> sys-структура (общий код для узлов и конфигов)."""
    props, _h = props_of(cn, fl, want_handlers=False)
    L.append('#[derive(Default, Clone)]')
    L.append('pub struct %s {' % pn)
    for p, st, k, _path in props:
        if k == 'domain_u':
            L.append('    pub %s: %s,' % (p, st))
        else:
            L.append('    pub %s: Option<%s>,' % (p, st))
    L.append('}')
    L.append('')
    L.append('pub(crate) fn fill_%s(p: &%s, d: &mut f::%s, st: &mut crate::node::Store) {' % (fl, pn, cn))
    for p, st, k, path in props:
        if k == 'direct':
            L.append('    if let Some(v) = p.%s { d.%s = v; }' % (p, rspath(path)))
        elif k == 'scalar':
            L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
        elif k == 'text':
            L.append('    if let Some(v) = &p.%s { d.%s = st.text(v); }' % (p, rspath(path)))
        elif k == 'domain_u':
            L.append('    d.%s = p.%s.to_sys();' % (rspath(path), p))
        elif k in ('domain', 'enum'):
            L.append('    if let Some(v) = p.%s { d.%s = v.to_sys(); }' % (p, rspath(path)))
        elif k == 'image':
            # Владелец-обёртка (Arc): заимствуем, а не перемещаем, иначе
            # билдер терял бы ресурс после первой materialize.
            L.append('    if let Some(v) = &p.%s { d.%s = v.as_raw_mut(); }' % (p, rspath(path)))
        elif k == 'font_ref':
            # Три состояния C FormaFontRef: None = set:false (не трогать),
            # Default = set+NULL (сброс), Font = set+указатель.
            L.append('    if let Some(v) = &p.%s { d.%s = v.clone().to_sys(); }' % (p, rspath(path)))
        elif k == 'effects':
            # Пустой список = явная очистка (set:true, count:0 =
            # forma_effects_clear); отсутствие пропа = set:false «не трогать».
            L.append('    if let Some(v) = &p.%s { d.%s = st.effects(v); }' % (p, rspath(path)))
        elif k == 'values':
            L.append('    if let Some(v) = &p.%s {' % p)
            L.append('        let (__items, __count) = st.cstr_array(v);')
            L.append('        d.%s = f::FormaSpinnerValues { items: __items, count: __count, set: true };' % rspath(path))
            L.append('    }')
    L.append('}')
    L.append('')
    return props


def emit_read(L, pn, cn, fl, props):
    """Readback sys-структуры -> безопасное зеркало (обратная сторона fill).

    Нужен для `forma_*_get`: ядро заполняет C-дескриптор, слой обязан вернуть
    значения без единого указателя наружу. Указатели на ресурсы ядра
    (`*mut FormaImage`, `FormaFontRef`) восстанавливаются через реестры
    владельцев (font.rs/image.rs): пока ресурс жив, реестр даёт дескриптор.
    """
    L.append('/// Readback `f::%s`: поля без флага `set` дают `None`.' % cn)
    L.append('#[allow(unused_assignments, unused_variables)]')
    L.append('pub(crate) fn read_%s(s: &f::%s) -> %s {' % (fl, cn, pn))
    L.append('    let mut out = %s::default();' % pn)
    for p, st, k, path in props:
        sp = 's.' + rspath(path)
        if k == 'direct':
            L.append('    out.%s = Some(%s);' % (p, sp))
        elif k == 'scalar':
            L.append('    out.%s = crate::value::%s(%s);' % (p, SCALAR_READ[st], sp))
        elif k == 'text':
            L.append('    out.%s = unsafe { crate::value::FormaText::from_sys(%s) };' % (p, sp))
        elif k in ('domain', 'domain_u', 'enum'):
            L.append('    out.%s = %s::from_sys(%s);' % (p, st, sp))
        elif k == 'image':
            L.append('    if !%s.is_null() { out.%s = crate::image::image_from_raw(%s); }' % (sp, p, sp))
        elif k == 'font_ref':
            L.append('    out.%s = crate::font::font_ref_from_sys(%s);' % (p, sp))
        elif k == 'effects':
            L.append('    out.%s = unsafe { crate::value::effects_from_sys(%s) };' % (p, sp))
        elif k == 'values':
            L.append('    out.%s = unsafe { crate::value::values_from_sys(%s) };' % (p, sp))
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
         'use crate::value::{FormaBool, FormaBorder, FormaColor, FormaCount, FormaDimensions, FormaDuration,',
         '                FormaEffect, FormaFloat, FormaFontRef, FormaImageRegion, FormaMetric, FormaPadding,',
         '                FormaPos, FormaRounding, FormaSize, FormaSpinnerSelection, FormaSpacing, FormaText};',
         '']
    n = 0
    for cn in sorted(sysgen.LAYOUT):
        if sysgen.LAYOUT[cn][0] != 'struct':
            continue
        # Конфиги, которыми владеют ручные модули (window.rs/popup.rs/tray.rs):
        # генерация второго публичного типа с тем же C-именем = дубликат.
        if cn in HAND_CFG:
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
    'forma_widget_get_name', 'forma_widget_get_bounds',
    'forma_widget_get_dimensions',
}

# Сигнатуры колбэков внутри конфигов (поле + парный `*_userdata`): такие
# конфиги разворачиваются генератором в дополнительные Option<impl FnMut>
# аргументы метода, payload крепится pin'ом после успешного вызова.
def config_handlers(cn):
    out = []
    flds = sysgen.LAYOUT[cn][1]
    for rn, rt, cfn in flds:
        if cfn in SKIP:
            continue
        if is_fnptr(rt) or rt in FNTYPE:
            spec = sig_of(rt)
            ud = userdata_of(cfn, flds)
            if spec and ud:
                out.append((cfn, ud, spec))
    return out

# Операции, физически уничтожающие виджет: sparse-запись слоя снимается тем же
# вызовом — это точки релиза «delete» и «destroy».
FORGET = {'forma_widget_destroy', 'forma_recycler_destroy'}

# Операции, снимающие поведение без уничтожения виджета: слой освобождает их
# payload сразу, а не к смерти виджета. Ключ — C-имя, значение — имя
# аргумента id подписки в прототипе заголовка.
UNPIN = {'forma_widget_off': 'subscription'}

# Логические bool-возвраты (A9): C false = ответ о состоянии («не снят»,
# «нет подписки», «не перетаскивается»), а не отказ операции — остаются
# `-> bool`. Остальные bool-возвраты — операции: отказ -> Err(Rejected).
LOGICAL_BOOL = {'forma_widget_off', 'forma_widget_clear_focus',
                'forma_widget_is_draggable'}

# Тег слота обработчика по C-typedef колбэка = имя поля в структуре виджета,
# куда ядро пишет fn+userdata (forma_button.c:466 `button->on_click`,
# forma_checkbox.c:383 `checkbox->on_change`, ...). Standalone-сеттер
# (`forma_*_set_on_*`, пишет всегда — NULL = сброс) и config-поле
# (`forma_recycler_set`, заменяет только если fn||userdata != NULL) работают
# с одним слотом ядра: ключ замены payload обязан совпадать, иначе замена
# обработчика теряла бы payload предыдущего (A7.1).
SLOT_TAG = {
    'FormaButtonClickFn': 'on_click',
    'FormaCheckboxChangeFn': 'on_change',
    'FormaInputChangeFn': 'on_change',
    'FormaInputSubmitFn': 'on_submit',
    'FormaSliderChangeFn': 'on_change',
    'FormaSpinnerSelectFn': 'on_select',
    'FormaSwitchChangeFn': 'on_change',
    'FormaRecyclerHeightFn': 'height_fn',
    'FormaRecyclerTemplateFn': 'template_fn',
}
SLOT_IDS = {}


def slot_const(tag):
    if tag not in SLOT_IDS:
        SLOT_IDS[tag] = len(SLOT_IDS) + 1
    return 'SLOT_' + tag.upper()

# Конфиги, чьи обработчики ядро реально читает при `create` (копия fn+userdata:
# forma_checkbox.c:317-320, forma_slider.c:500-503, forma_switch.c:245,
# forma_recycler.c:1257-1260). У button/input/spinner поля конфига ядром
# игнорируются (set_on_* — единственный путь), у всех `*_set`, кроме
# recycler_set, поля обработчиков тоже игнорируются — распаковка их в
# аргументы методов была фантомным API с мёртвым payload.
CONFIG_HANDLER_COPY = {'FormaCheckboxConfig', 'FormaSliderConfig',
                       'FormaSwitchConfig', 'FormaRecyclerConfig'}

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
         'use crate::error::{FormaError, FormaResult};',
         'use crate::node::Store;',
         'use crate::value::{FormaBool, FormaBorder, FormaColor, FormaConstraints, FormaCount, FormaDimensions,',
         '                FormaDuration, FormaEffect, FormaFloat, FormaImageRegion, FormaMetric, FormaPos,',
         '                FormaRounding, FormaSpinnerSelection};',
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
        # A9: bool-возврат операции (не из LOGICAL_BOOL) -> FormaResult<()>.
        res = ret == 'bool' and nm not in LOGICAL_BOOL
        fail = 'Err(FormaError::Stale)' if res else dflt(nm, ret)
        body, ps, es, skip = [], [], [], False
        cfg_h = []
        ud_tag = None
        i = 1
        ud_for = None
        while i < len(args):
            a, t = args[i]
            i += 1
            if t in WIDGET_ARG:
                ps.append('%s: &Widget' % a)
                body.append('        let Some(%s) = %s.resolve() else { return %s };' % (a, a, fail))
                es.append('%s as *const _ as *mut _' % a if t == '*const FormaWidget' else a)
            elif t == '*mut FormaWindow':
                ps.append('%s: &crate::window::FormaWindow' % a)
                es.append('%s.as_raw()' % a)
            elif t == '*const std::os::raw::c_char':
                ps.append('%s: &str' % a)
                body.append('        let Ok(__c_%s) = CString::new(%s) else { return %s };'
                            % (a, a, 'Err(FormaError::BadPath(%s.to_string()))' % a if res else fail))
                es.append('__c_%s.as_ptr()' % a)
            elif t == 'FormaColor':
                ps.append('%s: impl Into<FormaColor>' % a)
                es.append('%s.into().to_sys()' % a)
            elif t == 'FormaPos':
                ps.append('%s: impl Into<FormaPos>' % a)
                es.append('%s.into().to_sys()' % a)
            elif t in ('FormaMetric', 'FormaRounding', 'FormaBool', 'FormaFloat',
                       'FormaCount', 'FormaDuration', 'FormaBorder', 'FormaImageRegion',
                       'FormaSpinnerSelection'):
                ps.append('%s: impl Into<%s>' % (a, t))
                es.append('%s.into().to_sys()' % a)
            elif t == 'FormaDimensions':
                ps.append('%s: FormaDimensions' % a)
                es.append('%s.to_sys()' % a)
            elif t == 'FormaConstraints':
                ps.append('%s: FormaConstraints' % a)
                es.append('%s.to_sys()' % a)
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
                    defer('no-trampoline', nm, t)
                    break
                tr, cargs, _r2 = spec
                r2 = (' -> ' + _r2) if _r2 else ''
                # None = явный сброс колбэка (C NULL) — контракт A2/A7.
                if t not in SLOT_TAG:
                    skip = True
                    defer('no-slot-tag', nm, t)
                    break
                ps.append('%s: Option<impl FnMut(%s)%s + \'static>' % (a, cargs, r2))
                body.append('        let __h = %s.map(crate::handler::pack_%s);' % (a, tr))
                body.append('        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);')
                es.append('if __h.is_some() { Some(crate::handler::%s) } else { None }' % tr)
                ud_for = a
                ud_tag = SLOT_TAG[t]
                if i < len(args) and args[i][1] == '*mut std::ffi::c_void':
                    i += 1
                    es.append('__ud')
            elif t.startswith('*const Forma') and t.endswith('Config'):
                cn = t.split()[-1]
                ps.append('%s: &%s' % (a, cn))
                body.append('        let mut __st = Store::default();')
                body.append('        let mut __cfg = f::%s::default();' % cn)
                body.append('        fill_cfg_%s(%s, &mut __cfg, &mut __st);' % (snake(cn), a))
                # Ядро читает поля обработчиков из конфига только в
                # forma_recycler_set (замена при fn||userdata != NULL); в
                # остальных `*_set` они игнорируются — фантомные аргументы
                # с мёртвым payload не генерируем.
                if cn == 'FormaRecyclerConfig':
                    for cfn, cud, cspec in config_handlers(cn):
                        tr, cargs, cret = cspec
                        cr2 = (' -> ' + cret) if cret else ''
                        ps.append('%s: Option<impl FnMut(%s)%s + \'static>' % (cfn, cargs, cr2))
                        body.append('        let __h_%s = %s.map(crate::handler::pack_%s);' % (cfn, cfn, tr))
                        body.append('        __cfg.%s = if __h_%s.is_some() { Some(crate::handler::%s) } else { None };'
                                    % (cfn, cfn, tr))
                        body.append('        if let Some(h) = &__h_%s { __cfg.%s = crate::handler::Handler::ptr(h); }'
                                    % (cfn, cud))
                        cfg_h.append(cfn)
                es.append('&__cfg')
            elif t.startswith('*mut Forma') or t in ('*mut f32', '*mut FormaPos', '*mut FormaRect'):
                skip = True
                defer('reverse-mapping', nm, t)
                break
            else:
                skip = True
                defer('unsupported-arg', '%s:%s' % (nm, a), t)
                break
        if skip:
            continue
        call = 'f::%s(%s)' % (nm, ', '.join(['w'] + es))
        if ret == 'bool':
            body.append('        let __r = unsafe { %s };' % call)
            if res:
                body.append('        if !__r { return Err(FormaError::Rejected); }')
            if ud_for:
                # Standalone-сеттер пишет слот ядра всегда (NULL = сброс):
                # Some -> замена payload, None -> снятие старого payload.
                sc = slot_const(ud_tag)
                body.append('        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, %s, h); }'
                            ' else { crate::handle::unpin_slot(self.id, %s); } }' % (sc, sc))
            for cfn in cfg_h:
                # recycler_set: ядро заменяет только при fn||userdata != NULL;
                # None+None = «не трогать» — payload не снимается.
                sc = slot_const(cfn)
                body.append('        if __r { if let Some(h) = __h_%s { crate::handle::pin_slot(self.id, %s, h); } }'
                            % (cfn, sc))
            if nm in UNPIN:
                body.append('        if __r { crate::handle::unpin(self.id, %s); }' % UNPIN[nm])
            if nm in FORGET:
                body.append('        if __r { crate::handle::forget_widget(self.id); }')
            if res:
                body.append('        Ok(())')
                sig = 'pub fn %s(&self%s) -> FormaResult<()>' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
            else:
                body.append('        __r')
                sig = 'pub fn %s(&self%s) -> bool' % (strip_nm(nm), (', ' + ', '.join(ps)) if ps else '')
        elif ret == '*mut FormaWidget':
            body.append('        let __r = unsafe { %s };' % call)
            body.append('        let Some(__child) = self.child(__r) else { return None };')
            # Обработчик принадлежит СОЗДАННОМУ виджету (ядро пишет его
            # слот), а не родителю: payload живёт и умирает с ребёнком.
            if ud_for:
                sc = slot_const(ud_tag)
                body.append('        if let Some(h) = __h { crate::handle::pin_slot(__child.id, %s, h); }' % sc)
            for cfn in cfg_h:
                sc = slot_const(cfn)
                body.append('        if let Some(h) = __h_%s { crate::handle::pin_slot(__child.id, %s, h); }' % (cfn, sc))
            body.append('        Some(__child)')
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
            defer('unsupported-return', nm, ret)
            continue
        L.append('    /// `%s`.' % nm)
        L.append('    %s {' % sig)
        L.append('        let Some(w) = self.resolve() else { return %s };' % fail)
        L.extend(body)
        L.append('    }')
        L.append('')
        done += 1
    L.append('}')
    L.append('')
    if SLOT_IDS:
        L.append('/// Теги слотов обработчиков: ядро хранит один fn+userdata на слот,')
        L.append('/// повторный set = замена; `pin_slot` снимает payload прежнего')
        L.append('/// обработчика того же слота (A7.1).')
    for tag, idx in SLOT_IDS.items():
        L.append('pub(crate) const SLOT_%s: u32 = %d;' % (tag.upper(), idx))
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
    'use crate::error::FormaResult;',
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
        # Ядро копирует fn+userdata из конфига только у этих конфигов
        # (см. CONFIG_HANDLER_COPY); button/input/spinner читают обработчики
        # исключительно через set_on_* — фантомные аргументы не генерируем.
        handlers = config_handlers(cn) if cn in CONFIG_HANDLER_COPY else []
        ps = []
        for cfn, _cud, cspec in handlers:
            tr, cargs, cret = cspec
            cr2 = (' -> ' + cret) if cret else ''
            ps.append('%s: Option<impl FnMut(%s)%s + \'static>' % (cfn, cargs, cr2))
        m.append('    /// `%s`. `None` обработчика = явный сброс (C NULL).' % nm)
        m.append('    pub fn %s(&self, config: &%s%s) -> FormaResult<Widget> {' % (
            nm[len('forma_'):], cn, (', ' + ', '.join(ps)) if ps else ''))
        m.append('        let mut __st = Store::default();')
        m.append('        let mut __cfg = f::%s::default();' % cn)
        m.append('        fill_cfg_%s(config, &mut __cfg, &mut __st);' % snake(cn))
        for cfn, cud, cspec in handlers:
            tr, _ca, _cr = cspec
            m.append('        let __h_%s = %s.map(crate::handler::pack_%s);' % (cfn, cfn, tr))
            m.append('        __cfg.%s = if __h_%s.is_some() { Some(crate::handler::%s) } else { None };'
                     % (cfn, cfn, tr))
            m.append('        if let Some(h) = &__h_%s { __cfg.%s = crate::handler::Handler::ptr(h); }'
                     % (cfn, cud))
        m.append('        let __r = unsafe { f::%s(self.raw(), &__cfg) };' % nm)
        m.append('        if __r.is_null() { return Err(crate::error::FormaError::Create); }')
        m.append('        let __w = crate::imperative::created(self.raw(), __r)')
        m.append('            .ok_or(crate::error::FormaError::Create)?;')
        for cfn, _cud, _cs in handlers:
            m.append('        if let Some(h) = __h_%s { crate::handle::pin(__w.id, h); }' % cfn)
        m.append('        Ok(__w)')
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
            L.append('    /// `%s`: каждая ось независимо задана (`Unset` = не задана).' % nm)
            L.append('    pub fn %s(&self) -> Option<(FormaPos, FormaPos)> {' % meth)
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


def dflt(nm, ret):
    # C NULL-семантика get-функций: forma_widget_get_weight(NULL) -> 1
    # (forma_widget.c:705); остальные числовые get — 0/None по C-контракту.
    if nm == 'forma_widget_get_weight':
        return '1.0'
    return {'bool': 'false', 'f32': '0.0', 'u64': '0'}.get(
        ret, 'None' if ret.startswith('*') or ret == 'FormaDimensions' else 'Default::default()')


if __name__ == '__main__':
    sysgen.run()
    init_kinds()
    print('enums:', ', '.join(used_enums()))
    emit_enums()
    gen_nodes()
    print('safegen: cfg=%d widget_methods=%d creates=%d getters=%d deferred_total=%d'
          % (gen_cfg(), gen_widgets(), gen_creates(), gen_getters(), len(deferred)))
    n_def, n_unc = write_deferred()
    print('safegen: отложено %d, без класса %d (%s)'
          % (n_def, n_unc, os.path.join(AUD, 'SAFE-DEFERRED.tsv')))
    if n_unc:
        sys.exit('safegen: %d отложенных связей не классифицированы — словари '
                 'DEFER_CLASSES неполон (блок C, §4.7)' % n_unc)
