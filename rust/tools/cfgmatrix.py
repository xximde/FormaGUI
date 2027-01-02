#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""cfgmatrix.py — генератор исчерпывающей матрицы round-trip полей конфигов.

Вход:  build/rust-gates/API-MODEL.json (модель C API) и rust/forma/src/gen_cfg.rs.
       Если модели нет — она регенерируется sysgen.py во ВРЕМЕННЫЙ sandbox;
       файлы дерева sandbox-содержимым никогда не перезаписываются.
Выход: rust/forma/tests/gen_cfg_matrix.rs + build/rust-gates/CFG-MATRIX.log.

Инварианты гейта:
  * каждое листовое C-поле покрытой конфиг-структуры либо EXERCISED (round-trip
    sentinel-значением через kernel *_get + проверка явного Some(0) против
    unset), либо явно SKIPPED с машинной причиной из замкнутого словаря;
  * safe-слой (fill_cfg_*/read_cfg_*) и модель не расходятся по полям/путям;
  * таблицы внутри теста проверяют полноту и дизъюнктивность, поэтому новое
    C-поле без классификации валит и гейт (exit!=0), и тест.

Выход nonzero: неклассифицированное поле, расхождение модель/gen_cfg,
отсутствующий план sentinel, неклассифицированный режим.

Детерминизм: сортировки везде, LF, без абсолютных путей и времени в выходных
файлах. Envs: RUST_GATES_DIR (каталог логов гейтов), FORMA_GEN_OUT (sandbox в
стиле sysgen.py: корень sandbox = корень репозитория).

Запуск:  python rust/tools/cfgmatrix.py
"""

import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.dirname(HERE)
ROOT = os.path.dirname(RUST)
SANDBOX = os.environ.get('FORMA_GEN_OUT')
GATES = os.environ.get('RUST_GATES_DIR') or (
    os.path.join(SANDBOX, 'build', 'rust-gates') if SANDBOX
    else os.path.join(ROOT, 'build', 'rust-gates'))

REL_MODEL = 'build/rust-gates/API-MODEL.json'
REL_TEST = 'rust/forma/tests/gen_cfg_matrix.rs'
REL_GENCFG = 'rust/forma/src/gen_cfg.rs'


def sp(rel):
    """Путь порождения в песочнице.

    Соглашение генераторов — relative к `rust/` (sysgen.gen_out и
    gates.GEN_RELS): `forma/src/gen_cfg.rs`, а не `rust/forma/src/gen_cfg.rs`.
    Без снятия префикса песочная копия уезжала в отдельное дерево, и гейт
    «поколения совпали» сравнивал файл с несуществующим.
    """
    if not SANDBOX:
        return None
    p = rel[len('rust/'):] if rel.startswith('rust/') else rel
    return os.path.join(SANDBOX, *p.split('/'))


def resolve_paths():
    tmp = None
    model = None
    cands = [sp(REL_MODEL),
             os.path.join(GATES, 'API-MODEL.json') if os.environ.get('RUST_GATES_DIR') else None,
             os.path.join(ROOT, REL_MODEL)]
    for cand in cands:
        if cand and os.path.isfile(cand):
            model = cand
            break
    if model is None:  # регенерируем во временный sandbox; дерево не трогаем
        tmp = tempfile.mkdtemp(prefix='formacfgmx')
        env = dict(os.environ, FORMA_GEN_OUT=tmp)
        if subprocess.run([sys.executable, os.path.join(HERE, 'sysgen.py')], env=env).returncode != 0:
            sys.stderr.write('cfgmatrix: sysgen.py (sandbox) завершился ошибкой\n')
            sys.exit(2)
        model = os.path.join(tmp, 'build', 'rust-gates', 'API-MODEL.json')
    gc = sp(REL_GENCFG)
    gencfg = gc if (gc and os.path.isfile(gc)) else os.path.join(ROOT, REL_GENCFG)
    out = sp(REL_TEST) or os.path.join(ROOT, REL_TEST)
    return model, gencfg, out, tmp


def load_model(path):
    with open(path, 'rb') as fh:
        return json.loads(fh.read().decode('utf-8'))


# ---------------------------------------------------------- parsing ------

RE_STRUCT = re.compile(r'pub struct (\w+) \{\n(.*?)\n\}', re.S)
RE_FIELD_OPT = re.compile(r'^\s+pub (\w+): Option<(.+?)>,$')
RE_FIELD_RAW = re.compile(r'^\s+pub (\w+): (\w+),$')
RE_FILLFN = re.compile(r'pub\(crate\) fn fill_cfg_(\w+)\(p: &(\w+),')
RE_READFN = re.compile(r'pub\(crate\) fn read_cfg_(\w+)\(s: &f::(\w+)\)')
RE_PFIELD = re.compile(r'\bp\.(\w+)')
RE_DPATH = re.compile(r'\bd\.([\w.]+)')
RE_OUTF = re.compile(r'out\.(\w+) = ')
RE_SPATH = re.compile(r'\bs\.([\w.]+)')

EXPAND_COMPOSITE = {'FormaDimensions', 'FormaConstraints'}


def parse_gen_cfg(path):
    with open(path, 'rb') as fh:
        src = fh.read().decode('utf-8')
    structs = {}
    for m in RE_STRUCT.finditer(src):
        fields = []
        for line in m.group(2).splitlines():
            mf = RE_FIELD_OPT.match(line)
            if mf:
                fields.append((mf.group(1), mf.group(2), True))
                continue
            mr = RE_FIELD_RAW.match(line)
            if mr:
                fields.append((mr.group(1), mr.group(2), False))
        structs[m.group(1)] = fields
    fills, reads = {}, {}
    for rx, store, kind in ((RE_FILLFN, fills, 'fill'), (RE_READFN, reads, 'read')):
        for m in rx.finditer(src):
            start = src.index('{', m.end()) + 1
            end = src.index('\n}', start)
            body = src[start:end]
            key = m.group(2)
            if kind == 'fill':
                fmap, cur = {}, None
                for line in body.splitlines():
                    pfs = RE_PFIELD.findall(line)
                    dps = RE_DPATH.findall(line)
                    if pfs:
                        cur = pfs[0]
                    if dps and cur:
                        fmap.setdefault(cur, set()).update(dps)
                    elif dps:
                        fmap.setdefault('?', set()).update(dps)
                store[key] = fmap
            else:
                rmap = {}
                for line in body.splitlines():
                    mo = RE_OUTF.search(line)
                    sps = RE_SPATH.findall(line)
                    if mo and sps:
                        rmap[mo.group(1)] = sps[0]
                store[key] = rmap
    return structs, fills, reads


def leaf_paths(types, struct, max_depth=4):
    out = []

    def walk(name, ftype, depth):
        base = ftype.replace('const ', '').replace('*', '').strip()
        if base in EXPAND_COMPOSITE and base in types and depth < max_depth:
            for sub in types[base]['fields']:
                walk(name + '.' + sub['rs_name'], sub['rs_type'], depth + 1)
        else:
            out.append(name)

    for f in types[struct]['fields']:
        walk(f['rs_name'], f['rs_type'], 0)
    return out


# ------------------------------------------------------------- plan ------

ENUM_SENT = {
    'FormaDirection': 'FormaDirection::Horizontal',
    'FormaJustify': 'FormaJustify::SpaceEvenly',
    'FormaHorizontalAlign': 'FormaHorizontalAlign::Right',
    'FormaVerticalAlign': 'FormaVerticalAlign::Bottom',
    'FormaTextOverflow': 'FormaTextOverflow::Ellipsis',
    'FormaInputCaret': 'FormaInputCaret::Block',
    'FormaInputFilter': 'FormaInputFilter::Decimal',
    'FormaImageFit': 'FormaImageFit::Cover',
    'FormaSeparatorStyle': 'FormaSeparatorStyle::Dashed',
    'FormaSeparatorOrientation': 'FormaSeparatorOrientation::Vertical',
    'FormaFileDialogKind': 'FormaFileDialogKind::Open',
}

TY = {  # rust-тип -> (sentinel-выражение, zero-выражение или None)
    'FormaMetric': ('forma_metric(23.5)', 'forma_metric(0.0)'),
    'FormaSize': ('FormaSize::fixed(77.5)', 'FormaSize::fixed(0.0)'),
    'FormaColor': ('FormaColor::from([0.25f32, 0.5, 0.75, 1.0])', 'FormaColor::transparent()'),
    'FormaBool': ('forma_bool(true)', 'forma_bool(false)'),
    'FormaPadding': ('FormaPadding::trbl(1.5, 2.5, 3.5, 4.5)', 'forma_padding(0.0)'),
    'FormaSpacing': ('forma_spacing(2.5)', 'forma_spacing(0.0)'),
    'FormaRounding': ('forma_rounding(6.5)', 'forma_rounding(0.0)'),
    'FormaBorder': ('forma_border(Some(FormaColor::from([0.25f32, 0.5, 0.75, 1.0])), Some(forma_metric(3.5)))', None),
    'FormaCount': ('forma_count(7)', 'forma_count(0)'),
    'FormaDuration': ('FormaDuration::sec(0.25)', 'FormaDuration::ms(0.0)'),
    'FormaImageRegion': ('forma_image_region(0.25, 0.5, 0.75, 0.125)', None),
    'Vec<FormaEffect>': ('vec![forma_effect_gauss_backdrop(3.5)]', 'vec![]'),
    'FormaFloat': ('forma_float(0.75)', 'forma_float(0.0)'),
    'FormaText': ('forma_string("mx_text_%F")', 'forma_string("")'),
}

VALUES_SENT = ('vec![forma_string("mx_val_a"), forma_string("mx_val_b"), '
               'forma_string("mx_val_c"), forma_string("mx_val_d")]')

OVR = {  # (struct, field) -> план-переопределение
    ('FormaSliderConfig', 'min'): {'s': 'forma_float(-128.5)'},
    ('FormaSliderConfig', 'max'): {'s': 'forma_float(128.5)'},
    ('FormaSliderConfig', 'value'): {'s': 'forma_float(0.75)'},
    ('FormaSliderConfig', 'step'): {'s': 'forma_float(0.25)'},
    ('FormaProgressConfig', 'min'): {'s': 'forma_float(-128.5)'},
    ('FormaProgressConfig', 'max'): {'s': 'forma_float(128.5)'},
    ('FormaProgressConfig', 'value'): {'s': 'forma_float(0.75)'},
    ('FormaImageConfig', 'source'): {'kind': 'handle-img'},
    ('FormaTooltipStyle', 'font'): {'kind': 'handle-font'},
    ('FormaSpinnerConfig', 'values'): {'s': VALUES_SENT, 'z': 'vec![]', 'kind': 'values'},
    ('FormaSpinnerConfig', 'selected'): {'s': 'FormaSpinnerSelection::Index(1)', 'z': None, 'kind': 'selected'},
}

# Переопределения sentinel в set-all-блоке: где ядро законно отклоняет
# комбинацию полей (кросс-полевые инварианты), значение в set-all отличается
# от одиночного sentinel; одиночная проверка поля это не отменяет.
# ФормаInput: src/core/widgets/input/forma_input.c:349 — create отклоняет
# strlen(text) > max_length; одиночные блоки text (max_length unset=unlimited)
# и max_length (text пустой) проходят по отдельности.
SETALL_OVR = {
    'FormaInputConfig': {'max_length': 'forma_count(64)'},
}

# Режимы без zero-блока: (kind|mode) -> обоснование для отчёта/комментария
NOZERO_NOTE = {
    'handle': 'handle-identity: ресурсная ручка без PartialEq, сличение same_as',
    'border': 'border-no-set: FormaBorder без set-флага (forma_types.h); kernel не затирает_unset-подполя (forma_button.c:287-288)',
    'name': 'kernel-reject-zero: пустое имя отклоняет forma_widget_name_valid (forma_widget.c:148-153)',
    'selected': 'enum-no-set-flag: FormaSpinnerSelection не различает unset и «нет выбора» (forma_types.h)',
    'enum': 'enum-no-set-flag: C-enum без set-флага, unset == дефолтный вариант',
    'region': 'kernel-reject-zero: image_create с region (0,0,0,0) возвращает NULL (probe-прогон)',
    'rejectz': 'kernel-reject-zero: create с явным Some(0) отклонён ядром',
    'lossz': 'kernel-no-roundtrip: явный Some(0) потерян ядром',
    'defectS': 'kernel-no-roundtrip: sentinel не вернулся',
}

STRUCT_SKIP = {
    'FormaFileDialogConfig': 'нет forma_file_dialog_get; диалог — нативная модалка, конфиг только transmit (forma_dialog.h; imperative.rs::show_file_dialog)',
    'FormaRecyclerConfig': 'нет forma_recycler_get в ядре (forma_recycler.h экспортирует get_count/height, но не конфиг); read_cfg_forma_recycler_config в safe-слое недостижима',
}

WIDGET_API = {
    'FormaBoxConfig': dict(mk='box_create(c)', get='box_get()', tag='box', base='FormaBoxConfig::default()'),
    'FormaButtonConfig': dict(mk='button_create(c)', get='button_get()', tag='btn', base='FormaButtonConfig::default()'),
    'FormaCheckboxConfig': dict(mk='checkbox_create(c, None::<fn(Widget, bool)>)', get='checkbox_get()', tag='chk', base='FormaCheckboxConfig::default()'),
    'FormaFloatConfig': dict(mk='float_create(c)', get='float_get()', tag='flt', base='FormaFloatConfig::default()'),
    'FormaImageConfig': dict(mk='image_create(c)', get='image_get()', tag='img', base='FormaImageConfig::default()', img=True),
    'FormaInputConfig': dict(mk='input_create(c)', get='input_get()', tag='inp', base='FormaInputConfig::default()'),
    'FormaLabelConfig': dict(mk='label_create(c)', get='label_get()', tag='lbl', base='FormaLabelConfig::default()'),
    'FormaProgressConfig': dict(mk='progress_create(c)', get='progress_get()', tag='prg', base='FormaProgressConfig::default()'),
    'FormaSeparatorConfig': dict(mk='separator_create(c)', get='separator_get()', tag='sep', base='FormaSeparatorConfig::default()'),
    'FormaSliderConfig': dict(mk='slider_create(c, None::<fn(Widget, f32)>)', get='slider_get()', tag='sld', base='FormaSliderConfig::default()'),
    'FormaSpinnerConfig': dict(mk='spinner_create(c)', get='spinner_get()', tag='spn',
                               base='FormaSpinnerConfig { values: Some(vec![forma_string("mxb_1"), forma_string("mxb_2"), forma_string("mxb_3")]), ..Default::default() }'),
    'FormaSwitchConfig': dict(mk='switch_create(c, None::<fn(Widget, bool)>)', get='switch_get()', tag='swt', base='FormaSwitchConfig::default()'),
    'FormaTooltipStyle': dict(tag='tip', style=True),
    'FormaFileDialogConfig': dict(tag='dlg'),
    'FormaRecyclerConfig': dict(tag='rec'),
}

# MODES: struct -> field -> режим поля. Режимы выведены поведением ядра и закреплены
# ассертами матрицы: смена поведения ядра валит тест, а не остаётся наблюдением.
#   defnone  — unset читается None, явный Some(0) отличается (полный три-стейт)
#   defzero  — kernel материализует default==0 при create: unset ≡ Some(0)
#   defdist  — unset читается Some(default≠0): явный 0 отличается от baseline
#   rejectz  — create с явным Some(0) отклоняется ядром (положительные размеры
#              и т.п.): zero-блок пропущен с причиной, sentinel проверен
MODES = {
    'FormaBoxConfig': {'background': 'defnone', 'clip': 'defzero', 'effects': 'defzero',
                       'height': 'defdist', 'max_height': 'defnone', 'max_width': 'defnone',
                       'min_height': 'defnone', 'min_width': 'defnone', 'padding': 'defnone',
                       'rounding': 'defzero', 'scrollable': 'defzero', 'spacing': 'defnone',
                       'width': 'defdist'},
    'FormaButtonConfig': {'active_background': 'defnone', 'active_text_color': 'defnone',
                          'background': 'defnone', 'disabled': 'defzero', 'effects': 'defzero',
                          'height': 'defdist', 'hover_background': 'defnone',
                          'hover_text_color': 'defnone', 'max_height': 'defnone',
                          'max_width': 'defnone', 'min_height': 'defnone', 'min_width': 'defnone',
                          'padding': 'defdist', 'rounding': 'defzero', 'text': 'defzero',
                          'text_color': 'defnone', 'width': 'defdist'},
    'FormaCheckboxConfig': {'active_background': 'defdist', 'background': 'defdist',
                            'checked': 'defzero', 'checked_background': 'defdist',
                            'disabled': 'defzero', 'height': 'defdist',
                            'hover_background': 'defdist', 'indicator_size': 'defdist',
                            'mark_color': 'defdist', 'mark_inset': 'defdist',
                            'max_height': 'defnone', 'max_width': 'defnone',
                            'min_height': 'defnone', 'min_width': 'defnone',
                            'rounding': 'defzero', 'width': 'defdist'},
    'FormaFloatConfig': {'background': 'defnone', 'clip': 'defzero', 'effects': 'defzero',
                         'height': 'defdist', 'max_height': 'defnone', 'max_width': 'defnone',
                         'min_height': 'defnone', 'min_width': 'defnone', 'padding': 'defnone',
                         'rounding': 'defzero', 'scrollable': 'defzero', 'width': 'defdist'},
    'FormaImageConfig': {'height': 'defdist', 'max_height': 'defnone', 'max_width': 'defnone',
                         'min_height': 'defnone', 'min_width': 'defnone', 'tint': 'defdist',
                         'width': 'defdist'},
    'FormaInputConfig': {'background': 'defdist', 'cursor_color': 'defdist',
                         'cursor_width': 'defdist', 'focus_background': 'defdist',
                         'height': 'defdist', 'hover_background': 'defdist',
                         'max_height': 'defnone', 'max_length': 'defzero', 'max_width': 'defnone',
                         'min_height': 'defnone', 'min_width': 'defnone', 'multiline': 'defzero',
                         'padding': 'defdist', 'placeholder': 'defzero',
                         'placeholder_color': 'defdist', 'read_only': 'defzero',
                         'rounding': 'defzero', 'select_all_on_focus': 'defzero',
                         'selected_text_color': 'defdist', 'selection_color': 'defdist',
                         'text': 'defzero', 'text_color': 'defdist', 'width': 'defdist'},
    'FormaLabelConfig': {'background': 'defnone', 'effects': 'defzero', 'height': 'defdist',
                         'max_height': 'defnone', 'max_width': 'defnone', 'min_height': 'defnone',
                         'min_width': 'defnone', 'padding': 'defzero', 'rounding': 'defzero',
                         'text': 'defzero', 'text_color': 'defnone', 'width': 'defdist'},
    'FormaProgressConfig': {'background': 'defdist', 'fill_color': 'defdist', 'height': 'defdist',
                            'max': 'rejectz', 'max_height': 'defnone', 'max_width': 'defnone',
                            'min': 'defzero', 'min_height': 'defnone', 'min_width': 'defnone',
                            'rounding': 'defdist', 'track_height': 'defdist',
                            'value': 'defzero', 'width': 'defdist'},
    'FormaSeparatorConfig': {'color': 'defdist', 'dash_length': 'rejectz', 'gap_length': 'defdist',
                             'height': 'defdist', 'max_height': 'defnone', 'max_width': 'defnone',
                             'min_height': 'defnone', 'min_width': 'defnone',
                             'thickness': 'defdist', 'width': 'defdist'},
    'FormaSliderConfig': {'active_background': 'defdist', 'background': 'defdist',
                          'disabled': 'defzero', 'fill_active_color': 'defdist',
                          'fill_color': 'defdist', 'fill_hover_color': 'defdist',
                          'height': 'defdist', 'hover_background': 'defdist', 'max': 'rejectz',
                          'max_height': 'defnone', 'max_width': 'defnone', 'min': 'defzero',
                          'min_height': 'defnone', 'min_width': 'defnone', 'rounding': 'defdist',
                          'step': 'rejectz', 'thumb_active_color': 'defdist',
                          'thumb_color': 'defdist', 'thumb_height': 'rejectz',
                          'thumb_hover_color': 'defdist', 'thumb_rounding': 'defdist',
                          'thumb_width': 'rejectz', 'track_height': 'defdist',
                          'value': 'defzero', 'width': 'defdist'},
    'FormaSpinnerConfig': {'active_background': 'defdist', 'background': 'defdist',
                           'disabled': 'defzero', 'height': 'defdist',
                           'hover_background': 'defdist', 'indicator_color': 'defdist',
                           'indicator_size': 'rejectz', 'indicator_spacing': 'defdist',
                           'item_active_background': 'defdist', 'item_background': 'defdist',
                           'item_height': 'rejectz', 'item_hover_background': 'defdist',
                           'item_hover_text_color': 'defdist', 'item_padding': 'defdist',
                           'item_rounding': 'defdist', 'item_spacing': 'defdist',
                           'item_text_color': 'defdist', 'max_height': 'defnone',
                           'max_visible_items': 'rejectz', 'max_width': 'defnone',
                           'min_height': 'defnone', 'min_width': 'defnone',
                           'open_background': 'defdist', 'padding': 'defdist',
                           'placeholder': 'defzero', 'placeholder_color': 'defdist',
                           'popup_background': 'defdist', 'popup_offset': 'defdist',
                           'popup_padding': 'defdist', 'popup_rounding': 'defdist',
                           'rounding': 'defdist', 'selected_item_background': 'defdist',
                           'selected_item_text_color': 'defdist', 'text_color': 'defdist',
                           'values': 'defdist', 'width': 'defdist'},
    'FormaSwitchConfig': {'active_background': 'defdist', 'background': 'defdist',
                          'checked': 'defzero', 'checked_background': 'defdist',
                          'disabled': 'defzero', 'height': 'defdist',
                          'hover_background': 'defdist', 'max_height': 'defnone',
                          'max_width': 'defnone', 'min_height': 'defnone', 'min_width': 'defnone',
                          'rounding': 'defdist', 'thumb_color': 'defdist',
                          'thumb_padding': 'defdist', 'width': 'defdist'},
    'FormaTooltipStyle': {'background': 'defnone', 'delay': 'defnone', 'font_size': 'rejectz',
                          'max_width': 'rejectz', 'padding': 'defnone', 'rounding': 'defnone',
                          'text_color': 'defnone'},
}

DEFAULT_MODE_BY_KIND = {'enum': 'enum', 'selected': 'selected', 'handle-img': 'handle',
                        'handle-font': 'handle', 'name': 'name', 'border': 'border',
                        'region': 'defnone'}


# ------------------------------------------------------------- emit ------

RUST_HEADER = '''// @generated by rust/tools/cfgmatrix.py — НЕ ПРАВИТЬ ВРУЧНУЮ.
// Вход: build/rust-gates/API-MODEL.json + rust/forma/src/gen_cfg.rs.
// Регенерация: python rust/tools/cfgmatrix.py
// Матрица round-trip полей конфигов (Block C 6): на покрытый конфиг — один
// #[test] и две таблицы (поля + строки матрицы), общий раннер `run` делает
// sentinel-проход, изоляцию всех остальных полей, режимную проверку нуля и
// set-all; для непередаваемых полей — статические таблицы причин с самотестом
// полноты (любое новое C-поле без классификации валит тест и гейт).
#![allow(dead_code, unused_imports, clippy::needless_update)]

use forma::prelude::*;

/// PNG 6x4 RGBA (тот же детерминированный паттерн, что в domain.rs).
const PNG: [u8; 135] = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x04, 0x08, 0x06, 0x00, 0x00, 0x00, 0xad,
    0x04, 0x4e, 0x43, 0x00, 0x00, 0x00, 0x4e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x05, 0xc1,
    0x31, 0x01, 0xc0, 0x20, 0x00, 0x03, 0xc1, 0x28, 0xe9, 0x8c, 0x88, 0x88, 0x60, 0x46, 0x49,
    0x94, 0x30, 0x23, 0x22, 0x22, 0x98, 0xab, 0xa4, 0x0e, 0xbe, 0x77, 0x92, 0xc4, 0xd0, 0xc3,
    0x94, 0x89, 0x16, 0x47, 0xe1, 0x6a, 0x23, 0xf9, 0x61, 0xd8, 0x4c, 0x2f, 0xe2, 0x70, 0xbc,
    0xb9, 0x2e, 0x52, 0xcc, 0xc8, 0x62, 0x26, 0x24, 0x9b, 0x93, 0x72, 0xf3, 0x22, 0x75, 0x31,
    0x1a, 0x66, 0x37, 0x69, 0x39, 0x7d, 0xb9, 0xfd, 0xf8, 0x01, 0xed, 0xdc, 0x34, 0xf9, 0xc4,
    0x15, 0x12, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
];

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn fonts_dir() -> String {
    std::env::var("FORMA_FONTS_DIR")
        .unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string())
}

fn make_image(w: &FormaWindow, tag: &str) -> FormaImage {
    let mut p = std::env::temp_dir();
    p.push(format!("forma_cfgmatrix_{}_{}.png", tag, std::process::id()));
    std::fs::write(&p, &PNG).expect("запись png");
    let img = FormaImage::load(w, &p.to_string_lossy()).expect("forma_image_load");
    let _ = std::fs::remove_file(&p);
    img
}

/// Стиль тултипа живёт на окне: каждый случай — свежее окно.
fn tip_set(w: &FormaWindow, c: &FormaTooltipStyle) -> Option<FormaTooltipStyle> {
    w.set_tooltip_style(Some(c)).ok().and_then(|_| w.get_tooltip_style())
}
'''


def q(opt, expr):
    if expr is None:
        return 'None'
    return ('Some(%s)' % expr) if opt else expr


def mkget(p, var):
    api = p['api']
    call = api['mk'].replace('(c', '(' + var)
    return 'w.%s.ok().and_then(|x| x.%s)' % (call, api['get'])



RUST_RUNTIME = '''
/// Одна строка матрицы round-trip: поле, режим, присваивания sentinel/zero,
/// переопределение для set-all, ожидание от baseline-readback и обоснование
/// отсутствующего zero-прохода. Таблица вместо построчных блоков: сравнение
/// всех полей делает одна функция (`diff_*`), поэтому объём файла линеен по
/// числу полей, а не квадратичен.
struct Row<T> {
    id: &'static str,
    mode: &'static str,
    sent: fn(&mut T),
    zero: Option<fn(&mut T)>,
    all: Option<fn(&mut T)>,
    chk: Option<(fn(&T) -> bool, &'static str)>,
    note: &'static str,
}

/// Поля, в которых два конфигa различаются: (имя, значение a, значение b).
type Diff<T> = fn(&T, &T, &str) -> Vec<(&'static str, String, String)>;

fn dbg<T: std::fmt::Debug>(v: &T) -> String {
    format!("{:?}", v)
}

/// Применить строку матрицы в set-all: переопределение, если оно задано
/// (уникальное имя, иной счётчик), иначе обычный sentinel.
fn apply_all<T>(r: &Row<T>, c: &mut T) {
    match r.all {
        Some(g) => g(c),
        None => (r.sent)(c),
    }
}

/// Замкнутый словарь режимов: неизвестный режим валит тест, а не молча
/// пропускает zero-проверку.
const MODES_KNOWN: &[&str] = &["defnone", "defzero", "defdist", "enum", "rejectz",
                               "border", "name", "selected"];

/// Sentinel-проход: поле вернулось записанным значением, изменилось ровно оно
/// одно (изоляция), baseline от него отличается (сентинел не слабый).
fn probe<T: Clone>(st: &str, r: &Row<T>, base: &T, g0: &T, diff: Diff<T>,
                   mk: &dyn Fn(&T) -> Option<T>) -> T {
    let mut cs = base.clone();
    (r.sent)(&mut cs);
    let gs = mk(&cs).unwrap_or_else(|| panic!("{}.{}: create+get не вернул конфиг", st, r.id));
    let d = diff(g0, &gs, "");
    assert_eq!(d.len(), 1, "{}.{}: ожидалось отличие ровно в этом поле, отличия: {:?}", st, r.id, d);
    assert_eq!(d[0].0, r.id, "{}.{}: изменено не то поле: {:?}", st, r.id, d);
    // Повторное присваивание sentinel-значения не меняет readback <=> значение
    // вернулось ровно то, что просили (сравнение типизированное, без Debug struct'а).
    let mut ck = gs.clone();
    (r.sent)(&mut ck);
    let e = diff(&ck, &gs, "");
    assert!(e.is_empty(), "{}.{}: sentinel не вернулся round-trip, отличия: {:?}", st, r.id, e);
    gs
}

/// Zero-проход: явный ноль сохранился, и (по режиму) unset с ним сливается
/// (`defzero`) или отличается (`defnone`, `defdist`).
fn zero_pass<T: Clone>(st: &str, r: &Row<T>, base: &T, g0: &T, diff: Diff<T>,
                       mk: &dyn Fn(&T) -> Option<T>) {
    let z = r.zero.unwrap_or_else(|| panic!("{}.{}: режим {} без zero-значения", st, r.id, r.mode));
    let mut cz = base.clone();
    z(&mut cz);
    if r.mode == "rejectz" {
        assert!(mk(&cz).is_none(),
                "{}.{}: ядро приняло нулевое значение (ожидался отказ create)", st, r.id);
        return;
    }
    let gz = mk(&cz).unwrap_or_else(|| panic!("{}.{}: create+get zero не удался", st, r.id));
    let mut ck = gz.clone();
    z(&mut ck);
    let e = diff(&ck, &gz, "");
    assert!(e.is_empty(),
            "{}.{}: явный Some(0) не сохранился ({}) — слит с unset или потерян, отличия: {:?}",
            st, r.id, r.mode, e);
    let d = diff(g0, &gz, "");
    match r.mode {
        "defzero" => assert!(d.is_empty(),
                             "{}.{}: unset и явный 0 разошлись (ожидалось слияние), отличия: {:?}",
                             st, r.id, d),
        "defnone" | "defdist" => assert_eq!(d.len(), 1,
                             "{}.{}: unset неотличим от явного 0 либо затронуто другое поле: {:?}",
                             st, r.id, d),
        _ => assert!(d.is_empty(), "{}.{}: нулевой проход разошёлся с baseline: {:?}", st, r.id, d),
    }
    if r.mode == "defnone" || r.mode == "defdist" {
        assert_eq!(d[0].0, r.id, "{}.{}: отличается не то поле: {:?}", st, r.id, d);
    }
}

/// Проход строк матрицы: sentinel, режимный zero, baseline-ожидание.
fn probe_rows<T: Clone>(st: &str, base: &T, g0: &T, diff: Diff<T>,
                        mk: &dyn Fn(&T) -> Option<T>, rows: &[Row<T>]) {
    for r in rows {
        assert!(MODES_KNOWN.contains(&r.mode), "{}.{}: режим `{}` вне словаря", st, r.id, r.mode);
        probe(st, r, base, g0, diff, mk);
        if let Some((f, msg)) = r.chk {
            assert!(f(g0), "{}.{}: {}", st, r.id, msg);
        }
        if r.zero.is_some() {
            zero_pass(st, r, base, g0, diff, mk);
        } else {
            assert!(r.mode == "defnone" || r.mode == "enum" || r.mode == "name"
                    || r.mode == "border" || r.mode == "selected",
                    "{}.{}: режим {} обязан иметь zero-значение", st, r.id, r.mode);
        }
    }
}

/// Полный проход struct'а: строки матрицы и set-all «всё сразу».
fn run<T: Clone>(st: &str, base: &T, g0: &T, diff: Diff<T>,
                 mk: &dyn Fn(&T) -> Option<T>, rows: &[Row<T>]) {
    probe_rows(st, base, g0, diff, mk, rows);
    set_all(st, base, rows, diff, mk);
}

/// Set-all: все sentinel-значения сразу — ловит перепутанные пары fill/read,
/// которые поодиночке не видны (поле A читается из слота B того же значения).
fn set_all<T: Clone>(st: &str, base: &T, rows: &[Row<T>], diff: Diff<T>,
                     mk: &dyn Fn(&T) -> Option<T>) {
    let mut ca = base.clone();
    for r in rows {
        apply_all(r, &mut ca);
    }
    let ga = mk(&ca).unwrap_or_else(|| panic!("{}.set-all: create+get не удался", st));
    for r in rows {
        let mut ck = ga.clone();
        apply_all(r, &mut ck);
        let d = diff(&ck, &ga, "");
        assert!(d.is_empty(), "{}.set-all: {} не вернулся, отличия: {:?}", st, r.id, d);
    }
}
'''


def diff_fn(p, L):
    """Поле-в-поле сравнение двух конфигов: одна строка на поле вместо O(n²)."""
    api, st = p['api'], p['struct']
    L.append('/// Поля %s, в которых два конфигa различаются (кроме `skip`):' % st)
    L.append('/// (имя поля, значение a, значение b). Основа контроля загрязнений.')
    L.append("fn diff_%s(a: &%s, b: &%s, skip: &str) -> Vec<(&'static str, String, String)> {"
             % (api['tag'], st, st))
    L.append('    let mut d: Vec<(&\'static str, String, String)> = Vec::new();')
    for h in p['comparable']:
        L.append('    if skip != "%s" && a.%s != b.%s { d.push(("%s", dbg(&a.%s), dbg(&b.%s))); }'
                 % (h, h, h, h, h, h))
    L.append('    d')
    L.append('}')
    L.append('')


# Ожидание от baseline-readback: то, что раньше было типизированным ассертом
# `g0.<pole> == None` / `.is_some()` в режиме поля.
BASE_CHK = {
    'defnone': ('|g| g.%s.is_none()', 'unset читается не как None (defnone рассинхрон)'),
    'defdist': ('|g| g.%s.is_some()', 'baseline должен быть Some(дефолт) (defdist)'),
    'enum': ('|g| g.%s.is_some()', 'enum baseline не смаппился'),
}


def rows_static(p, L):
    """Строки матрицы: присваивания и ожидания уходят в таблицу, ассерты — в раннер."""
    api, st = p['api'], p['struct']
    L.append('/// Строки матрицы: sentinel/zero-присваивания, режим, ожидание baseline.')
    L.append('static %s_ROWS: &[Row<%s>] = &[' % (api['tag'].upper(), st))
    for sf in sorted(p['exercised']):
        e = p['exercised'][sf]
        if e['kind'].startswith('handle'):
            continue
        zero = e['zero']
        zsrc = ('Some(|c| { c.%s = %s; })' % (sf, q(e['opt'], zero))) if zero is not None else 'None'
        ov = SETALL_OVR.get(st, {}).get(sf)
        if ov:
            asrc = 'Some(|c| { c.%s = Some(%s); })' % (sf, ov)
        elif e['kind'] == 'name':
            # set-all обязан дать другое имя: иначе отказ тонет в дубликате имени
            asrc = 'Some(|c| { c.%s = Some(forma_string("mx_%s_all")); })' % (sf, api['tag'])
        else:
            asrc = 'None'
        chk = BASE_CHK.get(e['mode'])
        csrc = ('Some((%s, "%s"))' % (chk[0] % sf, chk[1])) if chk else 'None'
        note = (NOZERO_NOTE.get(e['mode'], NOZERO_NOTE.get(e['kind'], 'см. таблицы'))
                if e['mode'] not in ('defnone', 'defzero', 'defdist', 'enum') else '')
        L.append('    Row { id: "%s", mode: "%s", sent: |c| { c.%s = %s; }, zero: %s, all: %s,'
                 % (sf, e['mode'], sf, q(e['opt'], e['sent']), zsrc, asrc))
        L.append('        chk: %s, note: "%s" },' % (csrc, note))
    L.append('];')
    L.append('')


def handle_blocks(p, L):
    """Ручные блоки для handle-полей: сличение идёт по идентичности ресурса."""
    api, st = p['api'], p['struct']
    dfn = 'diff_%s' % api['tag']
    for sf in sorted(p['exercised']):
        e = p['exercised'][sf]
        if e['kind'] == 'handle-img':
            L.append('    // --- %s.%s [C: %s] kind=handle-img mode=handle'
                     % (st, sf, '.'.join(sorted(e['paths']))))
            L.append('    {')
            L.append('        let mut cs = base.clone();')
            L.append('        cs.%s = Some(img.clone());' % sf)
            L.append('        let g = %s.expect("create (source handle)");' % mkget(p, '&cs'))
            L.append('        let got = g.%s.as_ref().expect("%s.%s: source потерян на readback");'
                     % (sf, st, sf))
            L.append('        assert!(got.same_as(&img), "%s.%s: handle identity не совпал");' % (st, sf))
            L.append('        assert!(%s(&g0, &g, "%s").is_empty(), "%s.%s: handle загрязнил другие поля");'
                     % (dfn, sf, st, sf))
            L.append('    }')
        elif e['kind'] == 'handle-font':
            L.append('    // --- %s.%s [C: %s] kind=handle-font mode=handle'
                     % (st, sf, '.'.join(sorted(e['paths']))))
            L.append('    {')
            L.append('        if let Ok(font) = FormaFont::load(&tw, &format!("{}/sharetech.otf", fonts_dir()), 16.0) {')
            L.append('            let mut cs = base.clone();')
            L.append('            cs.%s = Some(FormaFontRef::Font(font.clone()));' % sf)
            L.append('            tip_set(&tw, &cs).expect("tip font set (%s.%s)");' % (st, sf))
            L.append('            let g = tw.get_tooltip_style().expect("tip font get");')
            L.append('            match &g.%s {' % sf)
            L.append('                Some(FormaFontRef::Font(f)) => assert!(f.same_as(&font), "%s.%s: handle identity"),' % (st, sf))
            L.append('                other => panic!("%s.%s: font вернулся как {:?}", other),' % (st, sf))
            L.append('            }')
            L.append('            assert!(%s(&g0, &g, "%s").is_empty(), "%s.%s: handle загрязнил другие поля");'
                     % (dfn, sf, st, sf))
            L.append('            tw.set_tooltip_style(None).expect("tip reset font");')
            L.append('        } else { println!("SKIP %s.%s: шрифт недоступен"); }' % (st, sf))
            L.append('    }')


def test_fn(p, L):
    st, api = p['struct'], p['api']
    fn = 'matrix_' + re.sub(r'(?<!^)(?=[A-Z])', '_', st).lower()
    if st not in STRUCT_SKIP:
        diff_fn(p, L)
        rows_static(p, L)
    L.append('#[test]')
    L.append('fn %s() {' % fn)
    if st in STRUCT_SKIP:
        L.append('    // struct-level skip: все C-поля в SKIPPED (класс no-readback).')
        L.append('    let n = SKIPPED.iter().filter(|(s, _f, _r)| *s == "%s").count();' % st)
        L.append('    let cf = C_FIELDS.iter().filter(|(s, _f)| *s == "%s").count();' % st)
        L.append('    assert!(n > 0 && n == cf, "%s struct-level skip неполный");' % (st,))
        L.append('}')
        L.append('')
        return
    dfn = 'diff_%s' % api['tag']
    rows = '%s_ROWS' % api['tag'].upper()
    if api.get('style'):
        L.append('    let tw = win("mx_tip0");')
        L.append('    let g0 = tw.get_tooltip_style().expect("tooltip baseline");')
        L.append('    let base = FormaTooltipStyle::default();')
    else:
        L.append('    let w = win("mx_%s");' % api['tag'])
        if api.get('img'):
            L.append('    let img = make_image(&w, "%s");' % api['tag'])
        L.append('    let base = %s;' % api['base'])
        L.append('    let g0 = mk_%s(&w, &base).expect("baseline create+get");' % api['tag'])
    handle_blocks(p, L)
    has_h = any(e['kind'] == 'handle-img' for e in p['exercised'].values())
    if api.get('style'):
        L.append('    run("%s", &base, &g0, %s, &|c| tip_set(&tw, c), %s);' % (st, dfn, rows))
    else:
        # handle-поля нет в таблице (нет PartialEq), поэтому общий проход строк
        # идёт без set-all: «всё сразу» делает блок с источником. Отдельный
        # set-all перед ним создал бы второй виджет с тем же именем — ядро
        # отклоняет такое повторное создание.
        step = 'probe_rows' if has_h else 'run'
        L.append('    %s("%s", &base, &g0, %s, &|c| mk_%s(&w, c), %s);'
                 % (step, st, dfn, api['tag'], rows))
        if has_h:
            hf = [sf for sf, e in sorted(p['exercised'].items()) if e['kind'] == 'handle-img'][0]
            L.append('    {')
            L.append('        let mut ca = base.clone();')
            L.append('        for r in %s { apply_all(r, &mut ca); }' % rows)
            L.append('        ca.%s = Some(img.clone());' % hf)
            L.append('        let ga = mk_%s(&w, &ca).expect("set-all (source)");' % api['tag'])
            L.append('        assert!(ga.%s.as_ref().map(|s| s.same_as(&img)).unwrap_or(false), "%s.set-all: %s потерян");'
                     % (hf, st, hf))
            # handle не входит в таблицу полей, поэтому слияние «всё сразу» с ним
            # проверяется отдельно: ни одно поле не теряется рядом с источником.
            L.append('        for r in %s {' % rows)
            L.append('            let mut ck = ga.clone();')
            L.append('            apply_all(r, &mut ck);')
            L.append('            let dd = %s(&ck, &ga, "");' % dfn)
            L.append('            assert!(dd.is_empty(), "%s.set-all: {} не вернулся рядом с %s: {:?}", r.id, dd);'
                     % (st, hf))
            L.append('        }')
            L.append('    }')
    L.append('}')
    L.append('')


def mk_helpers(p, L):
    api = p['api']
    if p['struct'] in STRUCT_SKIP or api.get('style'):
        return
    L.append('fn mk_%s(w: &FormaWindow, c: &%s) -> Option<%s> {' % (api['tag'], p['struct'], p['struct']))
    L.append('    w.%s.ok().and_then(|x| x.%s)' % (api['mk'], api['get']))
    L.append('}')
    L.append('')


def tables(plans, L):
    L.append('/// Снимок листовых C-путей покрытых конфигов (из модели API).')
    L.append('const C_FIELDS: &[(&str, &str)] = &[')
    for p in plans:
        for leaf in sorted(p['leaves']):
            L.append('    ("%s", "%s"),' % (p['struct'], leaf))
    L.append('];')
    L.append('')
    L.append('/// Передоваемые поля: (struct, safe-поле, корень C-пути, kind, режим).')
    L.append('const EXERCISED: &[(&str, &str, &str, &str, &str)] = &[')
    for p in plans:
        for sf in sorted(p['exercised']):
            e = p['exercised'][sf]
            L.append('    ("%s", "%s", "%s", "%s", "%s"),' % (p['struct'], sf, '.'.join(sorted(e['paths'])), e['kind'], e['mode']))
    L.append('];')
    L.append('')
    L.append('/// Непередоваемые C-поля: (struct, C-лист, "класс: причина").')
    L.append('const SKIPPED: &[(&str, &str, &str)] = &[')
    for p in plans:
        for leaf in sorted(p['skipped']):
            cls, why = p['skipped'][leaf]
            L.append('    ("%s", "%s", "%s: %s"),' % (p['struct'], leaf, cls, why))
    L.append('];')
    L.append('')
    L.append('''#[test]
fn cfg_matrix_tables_consistency() {
    // Замкнутый словарь классов пропуска (расширять только вместе с гейтом).
    const CLASSES: &[&str] = &["reserved", "fnptr", "userdata", "caller-array", "no-readback"];
    let mut cf: std::collections::BTreeSet<(&str, &str)> = std::collections::BTreeSet::new();
    for &(s, f) in C_FIELDS {
        assert!(cf.insert((s, f)), "C_FIELDS: дубль {}.{}", s, f);
    }
    let mut ex: std::collections::BTreeSet<(&str, &str)> = std::collections::BTreeSet::new();
    for &(s, f, _p, _k, m) in EXERCISED {
        // один C-корень (напр. constraints) законно обслуживает несколько Rust-полей,
        // поэтому дубли считаем по имени Rust-поля
        assert!(ex.insert((s, f)), "EXERCISED: дубль {}.{}", s, f);
        assert!(m != "record", "{}.{} не классифицирован (record-режим в финальном файле)", s, f);
    }
    let mut sk: std::collections::BTreeSet<(&str, &str)> = std::collections::BTreeSet::new();
    for &(s, f, r) in SKIPPED {
        let cls = r.split(':').next().unwrap();
        assert!(CLASSES.contains(&cls), "SKIPPED {}.{}: класс '{}' вне словаря", s, f, cls);
        assert!(r.trim().len() > cls.len() + 1, "SKIPPED {}.{}: пустая причина", s, f);
        assert!(sk.insert((s, f)), "SKIPPED: дубль {}.{}", s, f);
    }
    // дизъюнктивность и полнота на уровне C-листьев
    let mut covered: std::collections::BTreeSet<(&str, &str)> = std::collections::BTreeSet::new();
    let mut covered_ex: std::collections::BTreeSet<(&str, &str)> = std::collections::BTreeSet::new();
    for &(s, _f, p, _k, _m) in EXERCISED {
        let pre = format!("{}.", p);
        let hit: Vec<(&str, &str)> = cf.iter()
            .filter(|(cs, cfl)| *cs == s && (*cfl == p || cfl.starts_with(&pre)))
            .copied().collect();
        assert!(!hit.is_empty(), "EXERCISED: корень {}.{} не найден в C_FIELDS", s, p);
        for e in hit {
            assert!(!sk.contains(&e), "лист {}.{} одновременно exercised и skipped", e.0, e.1);
            covered.insert(e);
            covered_ex.insert(e);
        }
    }
    for &(s, f) in &sk {
        assert!(cf.contains(&(s, f)), "SKIPPED ⊄ C_FIELDS: {}.{}", s, f);
        covered.insert((s, f));
    }
    assert_eq!(covered.len(), C_FIELDS.len(), "полнота: покрыто {} из {} C-полей", covered.len(), C_FIELDS.len());
    println!("CFG-MATRIX: C={} exercised={} skipped={}", C_FIELDS.len(), covered_ex.len(), sk.len());
}''')


def emit(plans, path):
    L = [RUST_HEADER.rstrip('\n'), RUST_RUNTIME.rstrip('\n'), '']
    for p in plans:
        mk_helpers(p, L)
    for p in plans:
        test_fn(p, L)
    tables(plans, L)
    text = '\n'.join(L) + '\n'
    d = os.path.dirname(path)
    if d:
        os.makedirs(d, exist_ok=True)
    data = text.replace('\r\n', '\n').encode('utf-8')
    with open(path, 'wb') as fh:
        fh.write(data)
    return len(data)


# -------------------------------------------------------------- main -----

def is_fnptr(rs_type, c_type):
    return rs_type.endswith('Fn') or '(*)' in rs_type or '(*)' in c_type


def skip_class(struct, f):
    n, t = f['rs_name'], f['rs_type'].strip()
    if n == 'forma_reserved':
        return ('reserved', 'ABI-маркер, не конфиг-значение (обнуляется to_defaults)')
    if is_fnptr(t, f['c_type']):
        return ('fnptr', 'callback-функция: трampoline принадлежит handler.rs, не data-value')
    if t == 'void *' or 'c_void' in t:
        return ('userdata', 'caller-owned opaque userdata pointer, в safe-слое отсутствует')
    if struct == 'FormaFileDialogConfig' and n in ('filters', 'filter_count'):
        return ('caller-array', 'caller-owned массив фильтров + count: отдельный аргумент show_file_dialog (imperative.rs)')
    if struct in STRUCT_SKIP:
        return ('no-readback', STRUCT_SKIP[struct])
    return None


def build_plans(model, structs, fills, reads, errs, warns):
    types = model['types']
    covered = [s for s in structs if s in WIDGET_API]
    for s in sorted(structs):
        if s not in WIDGET_API:
            warns.append('gen_cfg struct %s не описана в WIDGET_API — вне матрицы' % s)
    for s in sorted(types):
        if (s.endswith('Config') or s == 'FormaTooltipStyle') and s not in structs:
            warns.append('config-структура %s есть в модели, но не в gen_cfg.rs (ручной слой, вне матрицы)' % s)
    plans = []
    for struct in sorted(covered):
        api = WIDGET_API[struct]
        leaves = leaf_paths(types, struct)
        fmap_model = {f['rs_name']: f for f in types[struct]['fields']}
        ffills = fills.get(struct, {})
        freads = reads.get(struct, {})
        exercised = {}
        if struct not in STRUCT_SKIP:
            for (sf, typ, opt) in structs[struct]:
                paths = ffills.get(sf)
                if paths is None:
                    errs.append('%s.%s: safe-поле нет в fill_cfg — модель и генератор разошлись' % (struct, sf))
                    continue
                if sf not in freads:
                    errs.append('%s.%s: safe-поле нет в read_cfg' % (struct, sf))
                    continue
                roots = set(x.split('.')[0] for x in paths)
                for r in roots:
                    if r not in fmap_model:
                        errs.append('%s.%s: fill пишет неизвестный модели C-путь d.%s' % (struct, sf, r))
                ov = OVR.get((struct, sf), {})
                kind = ov.get('kind')
                if kind is None:
                    if sf == 'name':
                        kind = 'name'
                    elif typ in ENUM_SENT:
                        kind = 'enum'
                    elif typ == 'FormaImageRegion':
                        kind = 'region'
                    elif typ == 'FormaBorder':
                        kind = 'border'
                    else:
                        kind = 'scalar'
                _MISS = object()
                sent, zero = ov.get('s', _MISS), ov.get('z', _MISS)
                if sent is _MISS or zero is _MISS:
                    if kind == 'name':
                        sent = 'forma_string("mx_%s_nm")' % api['tag'] if sent is _MISS else sent
                        if zero is _MISS:
                            zero = None
                    elif typ in ENUM_SENT:
                        if sent is _MISS:
                            sent = ENUM_SENT[typ]
                        if zero is _MISS:
                            zero = None
                    elif typ == 'FormaText' or (kind == 'scalar' and typ == 'FormaText'):
                        if sent is _MISS:
                            sent = 'forma_string("mx_text_%s_%s")' % (api['tag'], sf)
                        if zero is _MISS:
                            zero = 'forma_string("")'
                    elif typ in TY:
                        if sent is _MISS:
                            sent = TY[typ][0]
                        if zero is _MISS:
                            zero = TY[typ][1]
                    elif kind.startswith('handle'):
                        sent = zero = None
                    else:
                        errs.append('%s.%s: нет плана sentinel для типа %s' % (struct, sf, typ))
                        continue
                mode = MODES.get(struct, {}).get(sf) or DEFAULT_MODE_BY_KIND.get(kind, 'record')
                if mode == 'record':
                    errs.append('%s.%s: режим не классифицирован — добавьте его в MODES' % (struct, sf))
                    mode = 'defnone'
                exercised[sf] = dict(paths=roots, sent=sent, zero=zero, kind=kind,
                                     mode=mode, opt=opt)
        cover_roots = set()
        for sf, e in exercised.items():
            cover_roots |= e['paths']
        skipped = {}
        for leaf in leaves:
            root = leaf.split('.')[0]
            mf = fmap_model[root]
            if struct in STRUCT_SKIP:
                skipped[leaf] = skip_class(struct, mf)
                continue
            if root in cover_roots:
                continue
            sc = skip_class(struct, mf)
            if sc:
                skipped[leaf] = sc
            else:
                errs.append('%s.%s: C-поле ни exercised, ни skipped' % (struct, leaf))
        comparable = sorted(sf for sf in exercised if exercised[sf]['kind'] not in ('handle-img', 'handle-font'))
        plans.append(dict(struct=struct, api=api, leaves=leaves, exercised=exercised,
                          skipped=skipped, comparable=comparable))
    return plans


def counts(plans):
    tot = ex = 0
    skcls, tri = {}, {}
    for p in plans:
        tot += len(p['leaves'])
        ex += len(p['exercised'])
        for _leaf, (cls, _why) in p['skipped'].items():
            skcls[cls] = skcls.get(cls, 0) + 1
        for _sf, e in p['exercised'].items():
            tri[e['mode']] = tri.get(e['mode'], 0) + 1
    return tot, ex, skcls, tri


def main():
    model_path, gencfg_path, out_path, tmp = resolve_paths()
    model = load_model(model_path)
    structs, fills, reads = parse_gen_cfg(gencfg_path)
    errs, warns = [], []
    plans = build_plans(model, structs, fills, reads, errs, warns)
    # сверка fill/read по путям (model-независимая)
    for struct in sorted(fills):
        for sf in sorted(fills[struct]):
            rp = reads.get(struct, {}).get(sf, '')
            rroot = rp.split('.')[0]
            froots = {x.split('.')[0] for x in fills[struct][sf]}
            if rroot and froots and rroot not in froots:
                errs.append('%s.%s: read читает s.%s, fill пишет %s — пути разошлись'
                            % (struct, sf, rp, sorted(fills[struct][sf])))
    nsize = emit(plans, out_path)
    tot, ex, skcls, tri = counts(plans)
    rel = lambda p: os.path.relpath(p, ROOT).replace(os.sep, '/')
    lines = ['cfgmatrix: model=%s' % rel(model_path),
             'cfgmatrix: gen_cfg=%s' % rel(gencfg_path),
             'cfgmatrix: out=%s (%d bytes)' % (rel(out_path), nsize),
             'covered structs: %d (exercised: %d, struct-level skip: %d)'
             % (len(plans), sum(1 for p in plans if p['exercised']), len(STRUCT_SKIP)),
             'C leaf fields total: %d' % tot,
             'exercised fields: %d' % ex,
             'skipped fields: %d' % (tot - ex)]
    for cls in sorted(skcls):
        lines.append('  skip.%s = %d' % (cls, skcls[cls]))
    for m in sorted(tri):
        lines.append('  mode.%s = %d' % (m, tri[m]))
    for w in warns:
        lines.append('note: %s' % w)
    for e in errs:
        lines.append('error: %s' % e)
    lines.append('VERDICT: %s' % ('OK' if not errs else 'FAIL: %d ошибок классификации/сверки' % len(errs)))
    text = '\n'.join(lines) + '\n'
    os.makedirs(GATES, exist_ok=True)
    with open(os.path.join(GATES, 'CFG-MATRIX.log'), 'wb') as fh:
        fh.write(text.replace('\r\n', '\n').encode('utf-8'))
    sys.stdout.write(text)
    if tmp:
        import shutil
        shutil.rmtree(tmp, ignore_errors=True)
    sys.exit(0 if not errs else 1)


if __name__ == '__main__':
    main()
