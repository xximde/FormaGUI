#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""gate_selftest.py — самоконтроль гейтов на управляемых расхождениях (блок C, §9).

Гейт, который никогда не падал, ничего не доказывает: «потерь нет» на пустом
множестве случаев выглядит как успех. Здесь в каждый структурный гейт внедряется
контролируемое расхождение, и успехом самоконтроля считается ПРОВОЛ гейта с
внятным диагнозом (в выводе назван именно тот символ, который испорчен).

Изоляция. Копируются только нужные фрагменты репозитория:
`build/rust-gates-selftest/sandbox/{src/includes, rust/…}`. Генераторы и
конформ вычисляют корни путей от расположения собственного файла, поэтому запуск
`<sandbox>/rust/tools/<gate>.py` видит песочницу как репозиторий — заголовки,
зеркала и реестр правятся внутри песочницы, рабочее дерево не меняется ни на
байт (проверяется в конце: снимок хешов отслеживаемых файлов).

Живость контроля. Перед инъекциями весь быстрый конвейер прогоняется в
песочнице без правок и обязан дать PASS: иначе падение на инъекции объясняется
окружением, а не проверкой.

Кейсы (id — стабильный, для отчёта и CI):
  wrapper-missing      удалить зазеркаленную функцию из bindings.rs  -> conform F2
  config-field-skipped удалить поле конфиг-структуры из зеркал       -> conform F6
  type-mapping-wrong   поменять rs-тип поля (f32 -> f64)            -> abi-diff (размер)
  callback-signature   расширить C-typdef колбэка аргументом        -> conform F9 (эталон отказов)
  ledger-dead-row      добавить строку реестра, которая ничего не объясняет -> conform F8
  ledger-dead-evidence перевести живую строку реестра на генерируемый файл  -> conform F1
  generated-stale      испортить сгенерированный файл в песочнице   -> gates.sandbox_regen
  inventory-empty      обнулить модель и реестр (вакуум)            -> conform (страж пустоты)
  external-dep         внешний crate в [dependencies]               -> check-deps
  raw-in-public        публичная fn отдаёт *mut c_void              -> pub-surface
  doc-line-ref         ссылка docs на несуществующую строку         -> doc-refs
  explicit-zero-lost   safe-слой теряет явный 0 (поведение)         -> cargo test gen_cfg_matrix
  prop-empty-selection выбранка prop-матрицы без кейсов             -> prop-matrix
                                                     только с --behavioral

Выход: `build/rust-gates-selftest/GATE-SELFTEST.log`, код возврата 0 — только
если каждый заявленный кейс уронил свой гейт с ожидаемым маркером. Кейс, который
нельзя прогнать (нет ядра, нет cargo, сборка падает по другой причине), помечается
NOT-RUN и валит вердикт: молчаливый пропуск здесь — тот же дефект, что и
пассивный гейт.
"""
import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.dirname(HERE)
REPO = os.path.dirname(RUST)
PY = sys.executable
EXE = '.exe' if os.name == 'nt' else ''
sys.path.insert(0, HERE)
import kernel  # noqa: E402

ST = os.environ.get('RUST_GATES_SELFTEST') or os.path.join(REPO, 'build',
                                                           'rust-gates-selftest')
SB = os.path.join(ST, 'sandbox')
SB_RUST = os.path.join(SB, 'rust')
SB_TOOLS = os.path.join(SB_RUST, 'tools')
SB_AUD = os.path.join(SB, 'build', 'rust-gates')
SB_BIND = os.path.join(SB_RUST, 'forma-sys', 'src', 'bindings.rs')
SB_MODEL = os.path.join(SB_AUD, 'API-MODEL.json')
SB_TARGET = os.path.join(SB_RUST, 'target-st')
LOG = os.path.join(ST, 'GATE-SELFTEST.log')

# Что копируется в песочницу: (путь от корня репо, excluded-имена каталогов).
# `rust/forma/tests` копируется обязательно: forma/Cargo.toml перечисляет
# [[test]] с явными путями, и без файлов манифест не пардится — cargo падает ещё
# на разборе, а не на гейте.
COPY_DIRS = [('src/includes', set()),
             ('rust/tools', {'__pycache__'}),
             ('rust/docs', set()),
             ('rust/forma-sys', {'target'}),
             ('rust/forma', {'target'}),
             ('rust/forma-macros', {'target'}),
             ('rust/examples', {'target'})]
COPY_FILES = ['rust/Cargo.toml', 'rust/Cargo.lock']

TRACKED_HINT = ['rust/forma-sys/src/bindings.rs', 'rust/forma/src/gen_nodes.rs',
                'rust/forma/src/gen_cfg.rs', 'rust/tools/abi_probe.c',
                'rust/forma-sys/examples/abi_dump.rs']

for _s in (sys.stdout, sys.stderr):
    if hasattr(_s, 'reconfigure'):
        _s.reconfigure(encoding='utf-8', errors='replace')


def read(p):
    return io.open(p, encoding='utf-8').read()


def write(p, t):
    io.open(p, 'w', encoding='utf-8', newline='\n').write(t)


def sha256(p):
    if not os.path.exists(p):
        return None
    h = hashlib.sha256()
    h.update(io.open(p, 'rb').read())
    return h.hexdigest()


def env_for():
    """Окружение шага: тот же контур, что у gates.py (PATH с образом ядра и
    FORMA_KERNEL_*), но без FORMA_GEN_OUT — песочница и есть «корень репо»."""
    d, lib = kernel.resolve()
    e = dict(os.environ)
    e['PYTHONIOENCODING'] = 'utf-8'
    key = next((k for k in e if k.upper() == 'PATH'), 'PATH')
    if os.name == 'nt':
        e[key] = d + os.pathsep + e.get(key, '')
    e['FORMA_KERNEL_DIR'] = d.replace('\\', '/')
    e['FORMA_KERNEL_LIB'] = lib
    e.setdefault('FORMA_FONTS_DIR', os.path.join(REPO, 'fonts').replace('\\', '/'))
    e['CARGO_TARGET_DIR'] = SB_TARGET.replace('\\', '/')
    return e, d, lib


ENV, KERNEL_DIR, KERNEL_LIB = env_for()


def wipe(path):
    """Удаление дерева с повтором. На Windows каталог остаётся занятым ещё немного
    после того, как державший его процесс умер; `ignore_errors=True` проглатывает это,
    и следующая `copytree` падает на существующем каталоге — а если бы он содержал
    файл прошлой инъекции, кейс вообще дал бы ложный успех."""
    for _ in range(10):
        if not os.path.exists(path):
            return
        try:
            shutil.rmtree(path)
        except OSError:
            time.sleep(0.5)
    raise SystemExit('самопроверка: %s не удаляется — каталог держит другой процесс '
                     '(запущенный параллельно самоконтроль); удалите его вручную' % path)


def copy_tree(src, dst):
    """`copytree` поверх гарантированно удалённого дерева. Первый заход без
    `dirs_exist_ok`, второй — с ним: между `rmtree` и созданием каталога Windows
    удерживает имя ещё немного («delete pending»), и тогда `FileExistsError` — это
    гонка удаления, а не остаток прошлой инъекции."""
    wipe(dst)
    try:
        shutil.copytree(src, dst, symlinks=False)
    except FileExistsError:
        time.sleep(0.5)
        shutil.copytree(src, dst, symlinks=False, dirs_exist_ok=True)


def copy_base():
    """Копия нужных фрагментов путями, а не содержимым: песочница воспроизводима
    на любой ОС без платформенных утилит (блок C, §2)."""
    wipe(SB)
    os.makedirs(SB, exist_ok=True)
    for rel, skip in COPY_DIRS:
        src = os.path.join(REPO, *rel.split('/'))
        if not os.path.isdir(src):
            raise SystemExit('самопроверка: нет исходного каталога %s' % rel)
        dst = os.path.join(SB, *rel.split('/'))
        for attempt in range(10):
            try:
                shutil.copytree(src, dst, symlinks=False, dirs_exist_ok=attempt > 0,
                                ignore=shutil.ignore_patterns(*sorted(skip)) if skip else None)
                break
            except FileExistsError:
                time.sleep(0.5)
    for rel in COPY_FILES:
        dst = os.path.join(SB, *rel.split('/'))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(os.path.join(REPO, *rel.split('/')), dst)
    os.makedirs(SB_AUD, exist_ok=True)


def step(name, args, cwd=None, dump=None, env=None):
    """Шаг = subprocess в песочнице; возвращает (rc, объединённый вывод)."""
    p = subprocess.run(args, cwd=cwd or SB, capture_output=True, text=True,
                       encoding='utf-8', errors='replace', env=env or ENV)
    out = (p.stdout or '') + '\n' + (p.stderr or '')
    io.open(os.path.join(ST, name + '.txt'), 'w', encoding='utf-8',
            newline='\n').write('$ %s\nrc=%s\n%s\n' % (' '.join(args), p.returncode, out))
    if dump is not None and p.returncode == 0:
        write(dump, p.stdout)
    return p.returncode, out


def gate(script, *args):
    """Запуск гейта ИЗ ПЕСОЧНИЦЫ: HERE у него = sandbox/rust/tools, значит и
    заголовки, и зеркала, и реестр читаются песочницы."""
    return step(script, [PY, os.path.join(SB_TOOLS, script + '.py')] + list(args),
                cwd=SB)


def gen(stage):
    """Генерация в песочнице: sysgen -> abigen -> safegen -> safemap -> coverage."""
    order = ('sysgen', 'abigen', 'safegen', 'safemap', 'coverage')[:stage]
    fails = []
    for name in order:
        rc, out = gate(name)
        if rc != 0:
            fails.append('%s rc=%d' % (name, rc))
    return fails


def dump_c():
    """C-сторона дампа ABI: компиляция и запуск abi_probe.c из песочницы."""
    src = os.path.join(SB_TOOLS, 'abi_probe.c')
    exe = os.path.join(ST, 'abi_probe' + EXE)
    cc = os.environ.get('CC') or ('gcc' if os.name == 'nt' else 'cc')
    rc, out = step('probe-build', [cc, '-std=c11', '-w', src, '-o', exe,
                                   '-I', os.path.join(SB, 'src', 'includes')])
    if rc != 0:
        return False, 'abi_probe.c не собрался (%s): %s' % (cc, out.strip()[-200:])
    rc, out = step('probe-run', [exe])
    if rc != 0 or not out.strip():
        return False, 'дамп C пуст (rc=%d)' % rc
    write(os.path.join(SB_AUD, 'abi_c.txt'), out)
    return True, 'дамп C: %d строк' % len(out.splitlines())


def dump_rust(tag):
    """Rust-сторона дампа: пересборка и запуск abi_dump.rs из песочницы."""
    cargo = os.environ.get('CARGO', 'cargo')
    rc, out = step('abi-dump-' + tag,
                   [cargo, 'run', '--release', '--offline', '--manifest-path',
                    os.path.join(SB_RUST, 'Cargo.toml'), '-p', 'forma-sys',
                    '--example', 'abi_dump'],
                   cwd=SB_RUST, dump=os.path.join(SB_AUD, 'abi_rust.txt'))
    if rc != 0:
        return False, 'abi_dump не собрался/не запустился (rc=%d): %s' % (
            rc, ' | '.join([l for l in out.splitlines() if l.strip()][-3:]))
    return True, 'дамп Rust обновлён'


def model():
    return json.loads(read(SB_MODEL))


def wrapped_names():
    """C-имена, у которых есть safe-обёртка (из SAFE-MAP.txt песочницы)."""
    p = os.path.join(SB_AUD, 'SAFE-MAP.txt')
    if not os.path.exists(p):
        return []
    names = set()
    for line in read(p).splitlines():
        f = line.split('\t')
        if len(f) >= 2 and f[1].strip():
            names.add(f[0])
    m = model()['functions']
    return sorted(n for n in m if n in names)


def cfg_struct_with(m, need_rs_type=None, min_fields=3):
    """Первая (по алфавиту) конфиг-структура модели с пригодным полем.

    Поле берётся не «любое», а помеченное как передаваемое: служебный
    `forma_reserved` и поля-заполнители не годятся, иначе инъекция провалила бы
    гейт по чужой причине.
    """
    for tname in sorted(m['types']):
        t = m['types'][tname]
        if not tname.startswith('Forma') or not tname.endswith('Config'):
            continue
        flds = t.get('fields') or []
        if len(flds) < min_fields:
            continue
        for f in flds:
            if f['c_name'] == 'forma_reserved':
                continue
            if need_rs_type and f['rs_type'] != need_rs_type:
                continue
            if f['rs_type'].startswith(('FormaHandle', '*')):
                continue
            return tname, f
    return None, None


# Смены типа, которые обязаны дать расхождение ABI (размер или смещение).
RESIZE = [('f32', 'f64'), ('u32', 'u64'), ('i32', 'i64'), ('u16', 'u32')]


def resize_field(m):
    """(тип, поле, было, стало) для инъекции неверного отображения типа.

    Перебираются все агрегаты, а не только `*Config`: метрики в конфигах лежат в
    `FormaMetric`/`FormaDimensions`, и поиск только по конфигам не нашёл бы поля
    подходящего скалярного типа (проверено на живой модели).
    """
    for old, new in RESIZE:
        for tname in sorted(m['types']):
            t = m['types'][tname]
            if t.get('kind') not in ('struct', 'union'):
                continue
            for f in t.get('fields') or []:
                if f['c_name'] == 'forma_reserved' or f['rs_type'] != old:
                    continue
                return tname, f, old, new
    return None, None, None, None


# ------------------------------------------------------------------ песочница

BASE = SB + '.base'


def reset_sandbox():
    """Восстановление песочницы из эталона: дёшево (несколько МБ) и надёжнее,
    чем отменять правки по одной — кейсы не влияют друг на друга."""
    copy_tree(BASE, SB)


def struct_field_line(txt, tname, fld):
    """Строка поля `fld` внутри блока `pub struct tname { … }` (или None)."""
    m = re.search(r'^pub struct %s \{\n(.*?)^\}' % re.escape(tname), txt, re.M | re.S)
    if not m:
        return None
    for line in m.group(1).splitlines():
        if re.match(r'\s*pub %s\s*:' % re.escape(fld), line):
            return line
    return None


def replace_in_struct(txt, tname, old, new):
    m = re.search(r'^(pub struct %s \{\n)(.*?)(^})' % re.escape(tname), txt, re.M | re.S)
    if not m or old not in m.group(2):
        return None
    body = m.group(2).replace(old, new, 1)
    return txt[:m.start(2)] + body + txt[m.end(2):]


# ---------------------------------------------------------------------- кейсы

def case_wrapper_missing():
    names = wrapped_names()
    if not names:
        return notrun('wrapper-missing', 'нет ни одной функции с safe-обёрткой в SAFE-MAP.txt')
    nm = names[0]
    txt = read(SB_BIND)
    new = re.sub(r'^pub fn %s\(.*?;\n' % re.escape(nm), '', txt, count=1, flags=re.M)
    if new == txt:
        return notrun('wrapper-missing', 'объявление %s не найдено в зеркале' % nm)
    write(SB_BIND, new)
    rc, out = gate('conform')
    return rec('wrapper-missing', 'conform F2', rc, out, [nm], nm)


def case_config_field_skipped():
    tname, f = cfg_struct_with(model())
    if not tname:
        return notrun('config-field-skipped', 'нет пригодной конфиг-структуры в модели')
    txt = read(SB_BIND)
    line = struct_field_line(txt, tname, f['rs_name'])
    if line is None:
        return notrun('config-field-skipped', 'поле %s.%s не найдено в зеркале'
                      % (tname, f['rs_name']))
    write(SB_BIND, txt.replace(line, '\n', 1))
    rc, out = gate('conform')
    return rec('config-field-skipped', 'conform F6', rc, out,
               [f['c_name'], tname], '%s.%s' % (tname, f['c_name']))


def case_type_mapping_wrong():
    tname, f, old, new = resize_field(model())
    if not tname:
        return notrun('type-mapping-wrong', 'нет поля скалярного типа из таблицы RESIZE')
    txt = read(SB_BIND)
    got = replace_in_struct(txt, tname, 'pub %s: %s,' % (f['rs_name'], old),
                           'pub %s: %s,' % (f['rs_name'], new))
    if got is None:
        return notrun('type-mapping-wrong', 'строка поля %s.%s не найдена в зеркале'
                      % (tname, f['rs_name']))
    write(SB_BIND, got)
    ok, why = dump_rust('type')
    if not ok:
        return notrun('type-mapping-wrong', why)
    rc, out = gate('abi_diff')
    return rec('type-mapping-wrong', 'abi-diff (размер/смещения)', rc, out, [tname],
               '%s.%s: %s -> %s' % (tname, f['rs_name'], old, new))


def case_callback_signature():
    hdr = os.path.join(SB, 'src', 'includes', 'forma', 'forma_button.h')
    txt = read(hdr)
    m = re.search(r'^typedef\s+\w+\s*\(\s*\*\s*FormaButtonClickFn\s*\)\s*\(([^)]*)\)\s*;',
                  txt, re.M)
    if not m:
        return notrun('callback-signature', 'typedef FormaButtonClickFn не найден в заголовке')
    write(hdr, txt[:m.start(1)] + m.group(1) + ', int probe' + txt[m.end(1):])
    fails = gen(3)
    if fails:
        out = ''
        for name in ('sysgen', 'abigen', 'safegen'):
            p = os.path.join(ST, name + '.txt')
            out += read(p) if os.path.exists(p) else ''
        return rec('callback-signature', 'генерация (строгий разбор)', 1, out,
                   ['FormaButtonClickFn', 'on_click', 'не распознан', 'без класса'],
                   'FormaButtonClickFn(+int probe) -> %s' % '; '.join(fails))
    # Поколения пересгенерированы целиком, поэтому трамплин и зеркало меняются
    # согласованно: компилятор расхождения не видит (проверено — `cargo check`
    # зелёный, а связь просто выпала из safe-слоя). Authority здесь — F9:
    # множество отказов сверяется с отслеживаемым эталоном, и новый отказ валит
    # гейт с именами символа и typedef.
    rc, out = gate('conform')
    if rc != 0:
        return rec('callback-signature', 'conform F9 (эталон отказов)', rc, out,
                   ['defer-new', 'FormaButtonClickFn', 'forma_button_set_on_click',
                    'on_click'], 'FormaButtonClickFn(+int probe)')
    # Если и F9 промолчал, последняя инстанция — компилятор: трамплин safe-слоя
    # перестаёт совпадать с typedef (`cargo check -p forma` падает на E0308).
    cargo = os.environ.get('CARGO', 'cargo')
    rc, out = step('cb-check', [cargo, 'check', '--release', '--offline',
                                '--manifest-path', os.path.join(SB_RUST, 'Cargo.toml'),
                                '-p', 'forma'], cwd=SB_RUST)
    return rec('callback-signature', 'cargo check -p forma (трамплин ↔ typedef)',
               rc, out, ['FormaButtonClickFn', 'E0308', 'extern', 'on_click'],
               'FormaButtonClickFn(+int probe)')


def case_ledger_dead_row():
    led = os.path.join(SB_TOOLS, 'LEDGER.tsv')
    names = wrapped_names()
    if len(names) < 2:
        return notrun('ledger-dead-row', 'нужны две функции с обёрткой для мёртвой строки')
    nm = names[1]
    # evidence обязан быть живым, иначе сработает f1 раньше f8 — берём живую
    # ссылку из существующего реестра.
    live = None
    for line in read(led).splitlines():
        if line.startswith('#') or line.startswith('id\t'):
            continue
        c = line.split('\t')
        if len(c) >= 5 and c[4].startswith('rust/forma/src/') and 'gen_' not in c[4]:
            live = c[4]
            break
    if not live:
        return notrun('ledger-dead-row', 'нет живой rust_evidence для подмены')
    row = 'selftest-dead\tmanual-wrapper\t%s\tforma_button.h:101\t%s\tсамоконтроль гейта' % (nm, live)
    write(led, read(led).rstrip('\n') + '\n' + row + '\n')
    rc, out = gate('conform')
    return rec('ledger-dead-row', 'conform F8', rc, out, [nm, 'реестра'], nm)


def case_ledger_dead_evidence():
    led = os.path.join(SB_TOOLS, 'LEDGER.tsv')
    lines = read(led).splitlines()
    idx = None
    for i, line in enumerate(lines):
        if line.startswith('#') or line.startswith('id\t'):
            continue
        c = line.split('\t')
        if len(c) >= 5 and c[1] == 'handler-field':
            idx = i
            break
    if idx is None:
        return notrun('ledger-dead-evidence', 'нет строки класса handler-field')
    c = lines[idx].split('\t')
    c[4] = 'rust/forma/src/gen_nodes.rs:5'      # ссылка в генерируемый файл
    lines[idx] = '\t'.join(c)
    write(led, '\n'.join(lines) + '\n')
    rc, out = gate('conform')
    return rec('ledger-dead-evidence', 'conform F1', rc, out,
               ['gen_nodes.rs', c[0]], c[0] + ' -> rust/forma/src/gen_nodes.rs:5')


def case_generated_stale():
    import gates  # тот же код гейта, что в CI: подменяем только корни путей
    tgt = os.path.join(SB_RUST, 'forma', 'src', 'gen_nodes.rs')
    write(tgt, read(tgt) + '\n// правка после генерации\n')
    gates.GATES = SB_AUD
    gates.STEPS = os.path.join(SB_AUD, 'steps')
    gates.RUST = SB_RUST
    os.makedirs(gates.STEPS, exist_ok=True)
    ok, note = gates.sandbox_regen()
    return {'id': 'generated-stale', 'gate': 'gates.sandbox_regen',
            'rc': 0 if ok else 1, 'out': note or '', 'markers': ['gen_nodes.rs'],
            'injected': 'gen_nodes.rs +1 строка поверх генерации',
            'verdict': ('FAIL-AS-EXPECTED' if (not ok and 'gen_nodes.rs' in note)
                        else ('NOT-RUN' if ok is None else 'PASSED-WHEN-IT-SHOULD-FAIL')),
            'why': (note or '')[:200]}


def case_inventory_empty():
    m = json.loads(read(SB_MODEL))
    for k in ('functions', 'types', 'enums', 'defines', 'node_builders', 'fntypedefs',
              'aliases', 'opaque', 'notes', 'headers'):
        m[k] = {} if isinstance(m.get(k), dict) else []
    write(SB_MODEL, json.dumps(m, ensure_ascii=False))
    led = os.path.join(SB_TOOLS, 'LEDGER.tsv')
    keep = [l for l in read(led).splitlines() if l.startswith('#')]
    write(led, '\n'.join(keep) + '\n')
    rc, out = gate('conform')
    return rec('inventory-empty', 'conform (страж пустоты)', rc, out,
               ['пустой инвентарь'], 'модель обнулена, реестр очищен')


# Поле → предикат «значение НЕ нулевое»: `filter` оставляет только ненулевые,
# то есть явный Some(0) превращается в unset. Кандидаты перечислены по типам, а не
# выбраны регэкспом по первой fill-строке: `*x != 0` не компилируется для
# перечислений ( падает сборщик, а не матрица), а поля режима `defzero`
# (например, `rounding`) теряют явный 0 молча — по контракту unset и явный 0 там
# совпадают, так что проверка на них ничего не нарушает. Подходят только
# `defnone`/`defdist`, где различимость входит в проверяемое свойство.
ZERO_MUT = [('min_width', '|x| x.value != 0.0'),
            ('max_width', '|x| x.value != 0.0')]


def case_explicit_zero_lost():
    """Поведенческий кейс: safe-слой теряет явный 0 (блок C, §6).

    Мутация в fill-функции: `if let Some(v) = p.rounding` становится
    `… .filter(|x| x.value != 0.0)`. Ловить обязан тест матрицы round-trip, а не
    статический гейт — поэтому кейс собран отдельно (--behavioral).
    """
    gc = os.path.join(SB_RUST, 'forma', 'src', 'gen_cfg.rs')
    test = os.path.join(SB_RUST, 'forma', 'tests', 'gen_cfg_matrix.rs')
    if not os.path.exists(test):
        return notrun('explicit-zero-lost', 'rust/forma/tests/gen_cfg_matrix.rs отсутствует '
                                            '(прогон с --behavioral)')
    txt = read(gc)
    fid, pred = None, None
    for cand, pred_src in ZERO_MUT:
        if re.search(r'^    if let Some\(v\) = p\.%s \{ ' % cand, txt, re.M):
            fid, pred = cand, pred_src
            break
    if not fid:
        return notrun('explicit-zero-lost', 'ни один кандидат %s не найден в fill-строках '
                                           'gen_cfg.rs' % [c for c, _ in ZERO_MUT])
    m = re.search(r'^    if let Some\(v\) = (p\.%s) \{ ' % fid, txt, re.M)
    write(gc, txt[:m.start()] + '    if let Some(v) = %s.filter(%s) { ' % (m.group(1), pred)
          + txt[m.end():])
    cargo = os.environ.get('CARGO', 'cargo')
    rc, out = step('zero-test', [cargo, 'test', '--release', '--offline',
                                 '--manifest-path', os.path.join(SB_RUST, 'Cargo.toml'),
                                 '-p', 'forma', '--test', 'gen_cfg_matrix',
                                 '--', '--test-threads=1'],
                   cwd=os.path.join(SB_RUST, 'forma'))
    if 'test result:' not in (out or ''):
        # Тесты не запускались: падение сборки (или окружения) доказательством
        # потери нуля не считается.
        return notrun('explicit-zero-lost', 'прогон теста не начался (сборка упала): %s'
                      % ' '.join((out or '').splitlines()[-3:]))
    return rec('explicit-zero-lost', 'cargo test gen_cfg_matrix', rc, out,
               ['слит с unset', 'Some(0)', fid], 'p.%s: явный 0 слит с unset' % fid)


# Инъекции ниже бьют по гейтам, которые не относятся к зеркалам: зависимости,
# публичная поверхность, ссылки документации. Смысл тот же — доказать, что у
# проверки есть красная ветка, а не только зелёная.
def case_external_dep():
    man = os.path.join(SB_RUST, 'forma', 'Cargo.toml')
    txt = read(man)
    m = re.search(r'^\[dependencies\][^\n]*$', txt, re.M)
    if not m:
        return notrun('external-dep', 'в forma/Cargo.toml нет [dependencies]')
    write(man, txt[:m.end()] + '\nrand = "0.8"\n' + txt[m.end():])
    rc, out = gate('check_deps')
    return rec('external-dep', 'check-deps (манифест)', rc, out,
               ['rand', 'вне workspace', 'внешних пакетов'],
               '[dependencies] rand = "0.8"')


def case_raw_in_public():
    src = os.path.join(SB_RUST, 'forma', 'src', 'window.rs')
    txt = read(src)
    if 'pub struct FormaWindow' not in txt:
        return notrun('raw-in-public', 'в window.rs нет FormaWindow')
    write(src, txt + '\n// Инъекция самоконтроля §9: наружу уходит сырой указатель.\n'
                'pub fn selftest_raw_leak() -> *mut std::ffi::c_void {\n'
                '    std::ptr::null_mut()\n}\n')
    rc, out = gate('pub_surface_scan')
    return rec('raw-in-public', 'pub-surface (достижимость RAW)', rc, out,
               ['selftest_raw_leak', 'RAW-RET', 'сырых указателей'],
               'pub fn selftest_raw_leak() -> *mut c_void')


def case_doc_line_ref():
    # Источник инъекции — первая сканируемая страница (01-install.md): docsrefs
    # печатает не более 40 отказов, а в песочнице нет дерева C, поэтому его
    # собственный шум («файла нет») вытеснил бы строку кейса из вывода. Цель —
    # тоже скопированная страница, иначе отказ был бы «файла нет», а не «строки
    # нет». Номер считается от фактической длины цели: зашитый литерал
    # «путь:номер» в этом файле был бы реальной битой ссылкой (гейт сканирует и
    # исходники инструментов) и ловил бы сам себя.
    doc = os.path.join(SB, 'rust', 'docs', '01-install.md')
    tgt = 'rust/docs/17-c-api.md'
    if not os.path.exists(doc) or not os.path.exists(os.path.join(SB, tgt)):
        return notrun('doc-line-ref', 'rust/docs не скопирован в песочницу')
    lineno = len(read(os.path.join(SB, tgt)).splitlines()) + 1
    # Разрыв на две литеры: единая строка «rust/docs/…md:» в этом файле сама
    # попала бы под разбор doc-refs (он сканирует и исходники инструментов) и
    # зарезервировала бы отказ на ровном месте.
    fake = '%s' % tgt + ':%d' % lineno
    write(doc, read(doc) + '\nСамоконтроль §9: `%s` — строки нет.\n' % fake)
    rc, out = gate('docsrefs')
    return rec('doc-line-ref', 'doc-refs (номера строк)', rc, out,
               ['01-install.md', 'строки нет', str(lineno)], fake)


def case_prop_empty_selection():
    """Пустая выбранка prop-матрицы не считается успехом (§5).

    Сборки зондов здесь не запускаются (`--only` не зацепил ни одного кейса),
    поэтому кейс дешёвый и лежит в долгом контуре только из-за пути `--prop`.
    """
    rc, out = gate('prop_matrix', '--only', 'нет-такого-кейса', '--no-stamp')
    return rec('prop-empty-selection', 'prop-matrix (выбранка)', rc, out,
               ['PROP-EMPTY-SELECTION', 'ВЫБРАНКА'], '--only=нет-такого-кейса')


CASES_FAST = [case_wrapper_missing, case_config_field_skipped, case_type_mapping_wrong,
              case_callback_signature, case_ledger_dead_row, case_ledger_dead_evidence,
              case_generated_stale, case_inventory_empty, case_external_dep,
              case_raw_in_public, case_doc_line_ref]
CASES_SLOW = [case_explicit_zero_lost, case_prop_empty_selection]
# Те же id, что возвращают медленные кейсы: нужны, чтобы в быстром tier каждый из
# них попал в журнал отложенным, а не пропал молча.
SLOW_IDS = ('explicit-zero-lost', 'prop-empty-selection')


def rec(case_id, gate_name, rc, out, markers, injected):
    hit = [k for k in markers if k in (out or '')]
    if rc == 0:
        verdict, why = 'PASSED-WHEN-IT-SHOULD-FAIL', 'гейт не заметил расхождение'
    elif not hit:
        verdict, why = 'FAIL-WITHOUT-DIAGNOSTIC', 'в выводе нет маркеров %s' % markers
    else:
        verdict, why = 'FAIL-AS-EXPECTED', 'маркер: %s' % ', '.join(hit[:3])
    return {'id': case_id, 'gate': gate_name, 'rc': rc, 'out': out or '',
            'markers': markers, 'injected': injected, 'verdict': verdict, 'why': why[:200]}


def notrun(case_id, why):
    return {'id': case_id, 'gate': '—', 'rc': None, 'out': '', 'markers': [],
            'injected': '—', 'verdict': 'NOT-RUN', 'why': why}


# ----------------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--behavioral', action='store_true',
                    help='добавить поведенческий кейс (пересборка crate и тест матрицы)')
    ap.add_argument('--keep', action='store_true', help='не удалять песочницу после прогона')
    ap.add_argument('--case', help='прогнать только кейсы через запятую (ид из таблицы): '
                                   'для локальной отладки инъекции и для разнесения tiers в CI')
    a = ap.parse_args()
    t0 = time.time()
    os.makedirs(ST, exist_ok=True)
    pre = dict((f, sha256(os.path.join(REPO, *f.split('/')))) for f in TRACKED_HINT)

    copy_base()
    fails = gen(5)
    if fails:
        raise SystemExit('самопроверка: базовая генерация в песочнице упала (%s) — '
                         'контроль недействителен' % ', '.join(fails))
    ok, why = dump_c()
    if not ok:
        raise SystemExit('самопроверка: %s' % why)
    ok, why = dump_rust('base')
    if not ok:
        raise SystemExit('самопроверка: %s' % why)
    rc_cov, _o = gate('coverage')
    rc_con, _o = gate('conform')
    rc_ab, _o = gate('abi_diff')
    if (rc_cov, rc_con, rc_ab) != (0, 0, 0):
        raise SystemExit('самопроверка: чистая песочница не проходит гейты '
                         '(coverage=%d conform=%d abi-diff=%d) — контроль недействителен'
                         % (rc_cov, rc_con, rc_ab))
    copy_tree(SB, BASE)
    print('sandbox: базовый прогон PASS (coverage, conform, abi-diff), %.1f с'
          % (time.time() - t0))

    rows = []
    cases = CASES_FAST + (CASES_SLOW if a.behavioral else [])
    if a.case:
        # Ид кейса в таблице — через дефис, имя функции — через подчёркивание;
        # принимаем обе формы, чтобы идентификатор из отчёта работал без правок.
        want = {c.strip().replace('-', '_') for c in a.case.split(',') if c.strip()}
        cases = [f for f in cases if f.__name__[len('case_'):] in want]
        if len(cases) != len(want):
            raise SystemExit('самопроверка: запрошены кейсы %s, доступны %s'
                             % (', '.join(sorted(want)),
                                ', '.join(f.__name__[len('case_'):].replace('_', '-')
                                          for f in CASES_FAST + CASES_SLOW)))
    for fn in cases:
        reset_sandbox()
        t = time.time()
        r = fn()
        r['secs'] = round(time.time() - t, 1)
        rows.append(r)
        print('%-22s %-26s %-10s %s (%.0f с)'
              % (r['id'], r['gate'], r['verdict'], r['why'][:56], r['secs']))
    if not a.behavioral and not a.case:
        # Каждый медленный кейс обязан попасть в журнал и в быстром tier — как
        # отложенный: «нет данных» и «не входит в tier» — разные утверждения, и
        # смешивать их нельзя; молча исчезнувший кейс выглядел бы как «их нет».
        for cid in SLOW_IDS:
            rows.append(dict(notrun(cid,
                                    'поведенческий tier: доказывается прогоном '
                                    '`gate_selftest.py --behavioral`'),
                             secs=0.0, verdict='DEFERRED'))

    post = dict((f, sha256(os.path.join(REPO, *f.split('/')))) for f in TRACKED_HINT)
    dirty = [f for f in TRACKED_HINT if post[f] != pre[f]]
    bad = [r for r in rows if r['verdict'] not in ('FAIL-AS-EXPECTED', 'DEFERRED')]
    lines = ['GATE-SELFTEST — управляемые расхождения (блок C, §9)', '',
             'песочница: %s' % SB.replace('\\', '/'),
             'ядро: %s / %s' % (KERNEL_DIR.replace('\\', '/'), KERNEL_LIB), '',
             '%-22s %-26s %-10s %s' % ('кейс', 'гейт', 'вердикт', 'пояснение')]
    for r in rows:
        lines.append('%-22s %-26s %-10s %s' % (r['id'], r['gate'], r['verdict'], r['why']))
    lines += ['',
              'кейсов: %d, провалено как ожидалось: %d, отложено в другой tier: %d, '
              'вне ожидания: %d'
              % (len(rows), sum(1 for r in rows if r['verdict'] == 'FAIL-AS-EXPECTED'),
                 sum(1 for r in rows if r['verdict'] == 'DEFERRED'), len(bad)),
              'рабочее дерево сдвинуто: %s' % (', '.join(dirty) if dirty else 'нет'),
              'длительность: %.0f с' % (time.time() - t0), '',
              'ВЕРДИКТ: %s' % ('PASS' if not bad and not dirty else 'FAIL')]
    txt = '\n'.join(lines) + '\n'
    # Выборочный прогон (--case) — отладочный: полный журнал перезаписывать
    # частичной таблицей нельзя, иначе в CI остаётся недостоверный след.
    write(LOG if not a.case else LOG + '.partial', txt)
    print('\n' + txt)
    if not a.keep:
        shutil.rmtree(SB, ignore_errors=True)
        shutil.rmtree(BASE, ignore_errors=True)
    return 1 if (bad or dirty) else 0


if __name__ == '__main__':
    sys.exit(main())
