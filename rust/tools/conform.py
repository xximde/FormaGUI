#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""conform.py — сверка модели C API с зеркалом, safe-слоем и реестром адаптаций.

Модель (`build/rust-gates/API-MODEL.json`, её пишет sysgen.py) отвечает на вопрос
«что есть в C». Зеркало и safe-слой — на вопрос «что дошло до Rust». Реестр
(`rust/tools/LEDGER.tsv`) — на вопрос «почему остального нет». Гейт проверяет
ЗАМКНУТОСТЬ множества: каждая сущность C либо найдена в Rust, либо названа в
реестре; и наоборот — каждая строка реестра обязана объяснять реальную потерю,
иначе она устарела и удаляется.

Проверяемое (каждый пункт умеет падать, см. `-v`):

  F1  структура реестра (ledger.py) + живость rust_evidence + запрет ссылаться
      на генерируемые файлы (реестр указывает на человеческий код);
  F2  функции: каждая C-функция отражена в bindings.rs, и для неё либо есть
      safe-обёртка (SAFE-MAP.txt), либо строка реестра;
  F3  константы: классификация `#define` полная; kind=const => `pub const` со
      значением модели; kind=manual => строка реестра + сверка с дампом C;
  F4  правила замены: каждая NOTE генератора имеет строку реестра;
  F5  перечисления: каждый член => `pub const`; каждый тип-перечисление либо
      имеет safe-аналог, либо в реестре;
  F6  поля структур конфигурации: поле либо присваивается/читается в коде,
      который ссылается на этот тип ядра, либо в реестре. Единственная льгота
      вне реестра — `placeholder()` (ведущий `bool forma_reserved`, которым
      C-макрос делает составной литерал непустым); льготные поля печатаются
      числом в статистике, а при `-v` поимённо, чтобы правило не стало
      свалкой;
  F7  декларативные узлы: kinds из `FormaUIKind`, строители `Fui*` из заголовков
      и сгенерированные `Fui*` в safe-слое замкнуты;
  F8  реестр не обрастает мёртвыми строками (каждая использована).

Всё читается из артефактов, ничего не хардкодится числами: устаревание
обнаруживается расхождением, а не памятью о прошщем прогоне.
"""
import io
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUST = os.path.abspath(os.path.join(HERE, '..'))
ROOT = os.path.abspath(os.path.join(RUST, '..'))
AUD = os.path.join(os.environ.get('RUST_GATES_DIR') or os.path.join(ROOT, 'build',
                        'rust-gates'), '')
HDRS = os.path.join(ROOT, 'src', 'includes', 'forma')
GEN_OUT = os.environ.get('FORMA_GEN_OUT') or ''

BIND = (os.path.join(GEN_OUT, 'forma-sys/src/bindings.rs') if GEN_OUT
        else os.path.join(RUST, 'forma-sys', 'src', 'bindings.rs'))
# Слой = весь собственный Rust-код SDK: безопасный crate, макрос `ui!` и ручные
# реализации forma-sys. Окно возможностей генератора проверяется в их сумме,
# иначе обёртка, живущая в forma-macros, выглядела бы отсутствующей.
SAFE_SRC_DIRS = (os.path.join(RUST, 'forma', 'src'),
                 os.path.join(RUST, 'forma-macros', 'src'),
                 os.path.join(RUST, 'forma-sys', 'src'))
MODEL = os.path.join(AUD, 'API-MODEL.json')
SAFE_MAP = os.path.join(AUD, 'SAFE-MAP.txt')
ABI_DUMP = os.path.join(AUD, 'abi_c.txt')          # дамп значений со стороны C
LEDGER_PATH = os.path.join(HERE, 'LEDGER.tsv')
# Отказы генератора (классифицированные «не перенесли») сверяются помножеству с
# отслеживаемым эталоном, а не только «каждый отказ имеет класс»: см. f9.
DEFER_RUN = os.path.join(AUD, 'SAFE-DEFERRED.tsv')
DEFER_BASE = os.path.join(HERE, 'SAFE-DEFERRED.BASELINE.tsv')

sys.path.insert(0, HERE)
import ledger  # noqa: E402

# Файлы, которые генерируются: ссылка реестра на них не доказывает существование
# человеческой адаптации (номер строки исчезнет при первой же перегенерации).
GENERATED = re.compile(r'(^|/)(bindings|gen_[a-z_]+|abi_dump)\.rs$|abi_probe\.c$')


def generated_evidence(ev):
    """Ссылка реестра ведёт в генерируемый файл?

    Суффикс `:строка[=выражение]` отсекается: иначе запись
    `rust/forma/src/gen_nodes.rs:5` проходила как человеческий код, а номер
    строки в поколении умирает при первой же перегенерации (самоконтроль §9,
    кейс ledger-dead-evidence).
    """
    return bool(GENERATED.search((ev or '').split(':')[0]))

# Строки реестра, которые гейт имеет право считать «использованными» только для
# своего класса проверок; перекрёстное использование запрещено, иначе одна
# широкая строка закроет произвольный список потерь.
FN_CLASSES = ('manual-wrapper', 'no-rust-analog', 'manual-converter', 'opaque-type')
FIELD_CLASSES = ('field-not-transmitted', 'handler-field', 'manual-converter',
                 'opaque-type', 'no-rust-analog')
CONST_CLASSES = ('constant-manual', 'constant-not-needed')
NOTE_CLASSES = ('opaque-type', 'no-rust-analog', 'manual-wrapper')
KIND_CLASSES = ('no-rust-analog', 'manual-wrapper')


def read(path):
    return io.open(path, encoding='utf-8', errors='replace').read()


def snake(name):
    return re.sub(r'(?<!^)(?=[A-Z])', '_', name).lower()


# ---------------------------------------------------------------- Rust--side
FN_RE = re.compile(r'\b(?:pub(?:\([^)]*\))?\s+)?(?:const\s+)?unsafe\s+fn\s+(\w+)'
                   r'|\b(?:pub(?:\([^)]*\))?\s+)?fn\s+(\w+)')


def strip_rust(text):
    """Убирает комментарии и содержимое строковых литералов, чтобы скобочный
    обход функций не сбивался на `{` внутри текста."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append('\n' * text[i:j].count('\n'))
            i = j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append('\n' * text[i:j].count('\n'))
            i = j
        elif c == '"':
            j = i + 1
            while j < n:
                if text[j] == '\\':
                    j += 2
                    continue
                if text[j] == '"':
                    break
                j += 1
            out.append('""')
            i = min(j + 1, n)
        elif c == "'":
            # Различать символьный литерал ('a', '\\n', 'x') и жизнь-тайм ('a):
            # иначе сканер съедал бы код между одиночными кавычками.
            if i + 1 < n and text[i + 1] == '\\':
                j = text.find("'", i + 2)
                j = n if j < 0 else j
            elif i + 2 < n and text[i + 2] == "'":
                j = i + 2
            else:
                out.append(c)
                i += 1
                continue
            out.append("''")
            i = min(j + 1, n)
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def rust_units(path):
    """-> [(имя элемента, текст сигнатуры+тела)]. Тела вложенных элементов
    включаются в родителя — для поискового гейта это намеренно: важно, что код
    рядом с именем типа обращается к полю."""
    src = strip_rust(read(path))
    units = []
    for m in FN_RE.finditer(src):
        nm = m.group(1) or m.group(2)
        brace = src.find('{', m.end())
        semi = src.find(';', m.end())
        if brace < 0 or (semi >= 0 and semi < brace):
            units.append((nm, src[m.start():m.end()]))
            continue
        depth = 0
        end = brace
        while end < len(src):
            if src[end] == '{':
                depth += 1
            elif src[end] == '}':
                depth -= 1
                if depth == 0:
                    break
            end += 1
        units.append((nm, src[m.start():end + 1]))
    return units


KERN = r'(?:\bf::|\bforma_sys::)'


class RustIndex:
    """Индекс human+generated кода safe-слоя: чем представлен каждый тип ядра."""

    def __init__(self, src_dirs):
        self.files = {}
        self.texts = {}
        for base in src_dirs:
            for root, _dirs, names in os.walk(base):
                for f in sorted(names):
                    if not f.endswith('.rs'):
                        continue
                    p = os.path.join(root, f)
                    rel = os.path.relpath(p, RUST).replace('\\', '/')
                    src = strip_rust(read(p))
                    self.texts[rel] = src
                    self.files[rel] = rust_units(p)
        self._cache = {}

    def bodies_for(self, c_type):
        """Тексты элементов Rust, ссылающихся на тип ядра (с префиксом `f::`
        или как на `forma_sys::T`), плюс ссылки на его snake-имя fill/read-пары."""
        if c_type in self._cache:
            return self._cache[c_type]
        pat = re.compile(r'(?<!\w)%s\b' % re.escape(c_type))
        out = []
        for rel, units in self.files.items():
            for nm, txt in units:
                if pat.search(txt):
                    out.append((rel, nm, txt))
        self._cache[c_type] = out
        return out

    def mentions(self, word):
        """Файлы, где имя вообще встречается (в том числе в объявлениях
        `pub struct`/`pub fn`, которые не попадают в тела функций)."""
        pat = re.compile(r'(?<!\w)%s\b' % re.escape(word))
        return [rel for rel, txt in self.texts.items() if pat.search(txt)]

    def kernel_refs(self, c_type):
        pat = re.compile(KERN + re.escape(c_type) + r'\b')
        return [rel for rel, txt in self.texts.items() if pat.search(txt)]


ASSIGN_RE = r'(?<![\w.])\w+\.%s\s*(?:=[^=]|[,;)])'

# Нормализация, после которой `(*p).x`, `p.as_mut().unwrap().x` и `p->x`
# сводятся к пути `p.x`: имена полей ищутся по путям, привязанным к типу ядра.
DROP_TOKENS = ('as_mut()', 'as_ref()', 'unwrap()', 'take()', 'as_ptr()',
               'addr_of_mut!', 'Some(', 'core::mem::zeroed()')
PATH_RE = re.compile(r'(?<![\w.])([a-z_][a-z0-9_]*)((?:\.[a-z_][a-z0-9_]*)+)')
# Объявление переменной как типа ядра: только квалифицированное имя (`f::T`)
# доказывает, что путь идёт по структуре ядра, а не по одноимённому safe-зеркалу.
DECL_RE = re.compile(r'\b([a-z_][a-z0-9_]*)\s*:\s*(?:&\s*)?(?:mut\s+|const\s+)?'
                     r'(?:\*\s*)?(?:mut\s+|const\s+)?' + KERN + r'([A-Z][A-Za-z0-9_]*)')
LET_RE = re.compile(r'\blet\s+(?:mut\s+)?([a-z_][a-z0-9_]*)\s*=\s*' + KERN
                    + r'([A-Z][A-Za-z0-9_]*)\s*::\s*(?:default|zeroed)\s*\(')
LIT_RE = re.compile(KERN + r'([A-Z][A-Za-z0-9_]*)\s*\{')
CALL_RE = re.compile(r'\.\s*[a-z_][a-z0-9_]*\s*\(')


def normalize(src):
    t = src
    for tok in DROP_TOKENS:
        t = t.replace(tok, '')
    t = re.sub(r'\(\s*\*\s*([a-z_][a-z0-9_]*)\s*\)', r'\1', t)
    t = re.sub(r'\.\s*\.\s*', '.', t)
    return t


def var_types(text, names):
    """-> {имя: тип ядра} для этого элемента кода."""
    out = {}
    for m in DECL_RE.finditer(text):
        if m.group(2) in names:
            out[m.group(1)] = m.group(2)
    for m in LET_RE.finditer(text):
        if m.group(2) in names:
            out.setdefault(m.group(1), m.group(2))
    return out


def literal_labels(text, names):
    """Метки структурных литералов ядра: `f::T { a: .., b: .. }` -> [(T, a), (T, b)].
    Вложенные литералы находятся тем же проходом по всему тексту отдельно."""
    out = []
    for m in LIT_RE.finditer(text):
        t = m.group(1)
        if t not in names:
            continue
        i = text.index('{', m.start())
        depth = 0
        cur = ''
        while i < len(text):
            ch = text[i]
            if ch == '{':
                depth += 1
                cur = ''
            elif ch == '}':
                depth -= 1
                if depth == 0:
                    break
            elif depth == 1 and ch == ':':
                nm = cur.strip()
                if nm.startswith('r#'):
                    nm = nm[2:]        # `r#type` — экранирование ключевого слова
                if re.fullmatch(r'[a-z_]\w*', nm) and \
                        (i + 1 >= len(text) or text[i + 1] != ':'):
                    out.append((t, nm))
                cur = ''
            elif depth == 1 and ch == ',':
                cur = ''
            elif depth == 1:
                cur += ch
            i += 1
    return out


def collect_marks(units, types):
    """(метки (тип, поле), типы-носители) по всем элементам Rust-кода.

    Тип поля продолжения берётся из модели, поэтому путь `d.constraints.min_width`
    засчитывается и FormaSliderConfig.constraints, и FormaConstraints.min_width,
    но не засчитается FormaWindowConfig.width, если окно в этом коде ни при чём.
    """
    names = set(types)
    marks = set()
    seen_types = set()

    def field_of(t, comp):
        """Поле C по имени в Rust: ключевые слова ядро-зеркало пишет с
        подчёркиванием (`type_` для `type`), поэтому снимаем хвостовое `_`."""
        for f in types[t]['fields']:
            if f['c_name'] == comp or ('%s_' % f['c_name']) == comp:
                return f
        return None

    def ref_type(f):
        for cand in re.findall(r'[A-Za-z_]\w*', f['rs_type']):
            if cand in names:
                return cand
        for cand in re.findall(r'[A-Za-z_]\w*', f['c_type']):
            if cand in names:
                return cand
        return None

    for _rel, _nm, src in units:
        text = normalize(src)
        for t, label in literal_labels(text, names):
            f = field_of(t, label)
            if f is not None:
                marks.add((t, f['c_name']))
                seen_types.add(t)
        vt = var_types(text, names)
        for t in vt.values():
            seen_types.add(t)
        for m in PATH_RE.finditer(text):
            var, rest = m.group(1), m.group(2)
            t = vt.get(var)
            if not t:
                continue
            for comp in rest.lstrip('.').split('.'):
                f = field_of(t, comp) if t in names else None
                if f is None:
                    break
                marks.add((t, f['c_name']))
                nxt = ref_type(f)
                if nxt is None:
                    break
                t = nxt
    return marks, seen_types


MIRROR_AGG = re.compile(r'^pub (?:struct|union) (\w+) \{\n(.*?)^\}', re.M | re.S)
MIRROR_FIELD = re.compile(r'^\s*pub\s+(\w+)\s*:', re.M)


def mirror_fields(bindings):
    """{имя типа: множество имён полей} из агрегатных объявлений зеркала.

    `bindings.rs` — единственный источник: имена берётся после `rust_field()`
    (ключевые слова с подчёркиванием), поэтому сравнение идёт по фактической
    раскладке, а не по предположению о нейминге.
    """
    out = {}
    for m in MIRROR_AGG.finditer(bindings):
        names = set(MIRROR_FIELD.findall(m.group(2)))
        if names:
            out.setdefault(m.group(1), set()).update(names)
    return out


class Conform:
    def __init__(self, model, bindings, idx, rows, cvals):
        self.m = model
        self.b = bindings
        self.idx = idx
        self.rows = rows
        self.by_sym = ledger.by_symbol(rows)
        self.cvals = cvals          # {'NAME': value} из дампа C
        self.used = set()
        self.gaps = []              # (проверка, символ, пояснение)
        self.pads = []            # поля, снятые правилом placeholder
        self.stats = {}
        all_units = [(rel, nm, txt)
                     for rel, units in idx.files.items() for nm, txt in units]
        self.marks, self.kernel_types = collect_marks(all_units, model['types'])
        # Поля, объявленные в зеркале (`pub struct T { pub x: .. }`). Текстового
        # «поле где-то присваивается» недостаточно: если член исчез из самой
        # структуры, присваивание компилируется только пока его не заметил
        # линкер, а ABI уже расходится (самоконтроль §9, config-field-skipped).
        self.mirror = mirror_fields(self.b)

    # --- реестр ------------------------------------------------------------
    def claim(self, sym, classes, what):
        """Найдено ли объяснение потери. True — если строка есть и её класс
        подходит для этой проверки; строка помечается использованной."""
        for r in self.by_sym.get(sym, []):
            if r['class'] in classes:
                self.used.add(r['id'])
                return True
        return False

    def gap(self, check, sym, why):
        self.gaps.append((check, sym, why))

    # --- F1 реестр ---------------------------------------------------------
    def f1_ledger(self):
        errs = []
        for r in self.rows:
            ok, why = ledger.check_evidence(r)
            if not ok:
                errs.append('%s:%d: %s' % (r['id'], r['_line'], why))
            if generated_evidence(r['rust_evidence']):
                errs.append('%s:%d: rust_evidence указывает на генерируемый файл '
                            '(%s) — номер строки живёт до первой перегенерации'
                            % (r['id'], r['_line'], r['rust_evidence']))
        return errs

    # --- F2 функции -------------------------------------------------------
    def f2_functions(self):
        mirrored = set(re.findall(r'\bpub fn (\w+)', self.b))
        wrapped = set()
        if os.path.exists(SAFE_MAP):
            for line in io.open(SAFE_MAP, encoding='utf-8'):
                if '\t' in line:
                    wrapped.add(line.split('\t', 1)[0].strip())
        n_mir = n_wrap = n_led = 0
        for nm, info in sorted(self.m['functions'].items()):
            if nm not in mirrored:
                self.gap('func-mirror', nm,
                         'нет в bindings.rs (%s:%d)' % (info['header'], info['line']))
                continue
            n_mir += 1
            if nm in wrapped:
                n_wrap += 1
                continue
            if self.claim(nm, FN_CLASSES, 'safe-обёртка'):
                n_led += 1
                continue
            self.gap('func-safe', nm, 'функция отражена в зеркале, но safe-обёртки нет и '
                     'реестр её не объясняет (%s:%d)' % (info['header'], info['line']))
        self.stats['functions'] = (len(self.m['functions']), n_mir, n_wrap, n_led)
        return mirrored, wrapped

    # --- F3 константы -----------------------------------------------------
    def f3_defines(self):
        consts = {nm: expr for nm, _ty, expr
                  in re.findall(r'pub const (\w+):\s*([\w&:]+)\s*=\s*([^;]+);', self.b)}
        kinds = {}
        for nm, info in self.m['defines'].items():
            kinds[info['kind']] = kinds.get(info['kind'], 0) + 1
        errs = []
        n_gen = n_led = 0
        for nm, info in sorted(self.m['defines'].items()):
            k = info['kind']
            if k == 'const':
                if nm not in consts:
                    self.gap('const-missing', nm, 'классифицирована как константа, '
                             'но в bindings.rs её нет (%s:%d)' % (info['header'], info['line']))
                    continue
                want = ' '.join(info['rust_expr'].split())
                got = ' '.join(consts[nm].split())
                if want != got:
                    errs.append('%s: значение в bindings.rs (%s) не совпадает с '
                                'моделью (%s)' % (nm, got, want))
                cv = self.cvals.get(nm)
                if cv is not None:
                    mv = ledger.eval_rust_const(got)
                    if mv is None or abs(mv - cv) > 1e-6:
                        errs.append('%s: дамп C=%s, bindings.rs=%s — свёртка Python '
                                    'разошлась с компилятором' % (nm, cv, got))
                n_gen += 1
            elif k == 'manual':
                if not self.claim(nm, CONST_CLASSES, 'константа'):
                    self.gap('const-manual', nm, 'публичное значение C не свёрнуто и '
                             'не внесено в реестр (%s:%d: %s)'
                             % (info['header'], info['line'], info['raw']))
                    continue
                n_led += 1
                rows = self.by_sym.get(nm, [])
                if any(r['class'] == 'constant-not-needed' for r in rows):
                    continue      # слой сознательно не называет значение
                row = [r for r in rows if r['class'] == 'constant-manual']
                cv = self.cvals.get(nm)
                if cv is None:
                    errs.append('%s: строка реестра есть, но дампа значения C нет '
                                '(abigen не эмитировал X| для неё)' % nm)
                    continue
                if not row:
                    errs.append('%s: класс %r требует дампа и сверки, а строки '
                                'constant-manual нет' % (nm, rows[0]['class']))
                    continue
                ev = row[0]['rust_evidence']
                if '=' not in ev:
                    errs.append('%s: constant-manual обязан иметь rust_evidence вида '
                                'путь:строка=выражение — иначе значение не с чем '
                                'сверить' % nm)
                    continue
                expr = ledger.const_expr_at(*ev_parts(ev))
                rv = ledger.eval_rust_const(expr)
                if rv is None:
                    errs.append('%s: выражение Rust (%s) не вычисляется гейтом' % (nm, expr))
                elif abs(rv - cv) > 1e-9:
                    errs.append('%s: дамп C=%s, Rust (%s)=%s — ручное значение '
                                'разошлось с компилятором' % (nm, cv, expr, rv))
            elif k not in ('guard', 'visibility', 'c-constructor', 'c-helper',
                           'node-builder'):
                errs.append('%s: класс %r вне закрытого набора sysgen.py' % (nm, k))
        self.stats['defines'] = (len(self.m['defines']), n_gen, n_led, kinds)
        return errs

    # --- F4 правила замены -----------------------------------------------
    def f4_notes(self):
        n = 0
        for cls, ctx, txt in self.m.get('notes', []):
            if self.claim(ctx, NOTE_CLASSES, 'замена %s' % cls):
                n += 1
                continue
            self.gap('note', ctx, 'молчаливая замена %s: %s требует строки '
                     'реестра' % (cls, txt))
        self.stats['notes'] = (len(self.m.get('notes', [])), n)

    # --- F5 перечисления --------------------------------------------------
    def f5_enums(self):
        consts = set(re.findall(r'pub const (\w+):', self.b))
        n_mem = n_types = n_led = 0
        for en, info in sorted(self.m['enums'].items()):
            # Представлен ли перечислимый тип в Rust: как `pub type`/`pub enum`
            # в зеркале и как именованный тип или enum safe-слоя.
            has_safe = bool(re.search(r'pub (?:type|enum) %s\b' % en, self.b)) and \
                bool(self.idx.mentions(en) or self.idx.kernel_refs(en))
            if not has_safe:
                if self.claim(en, KIND_CLASSES, 'enum'):
                    n_led += 1
                    continue
                self.gap('enum-type', en, 'тип-перечисление не представлен в Rust '
                         'и не в реестре (%s:%d)' % (info['header'], info['line']))
            else:
                n_types += 1
            for mem, _val in info['members']:
                if mem not in consts:
                    self.gap('enum-member', mem, 'член %s не эмитирован (значение %r)'
                             % (en, _val))
                else:
                    n_mem += 1
        self.stats['enums'] = (len(self.m['enums']), n_mem, n_types, n_led)

    # --- F6 поля конфигураций --------------------------------------------
    def real_named(self, tname):
        """Тип назван в заголовке (`} T;` / `struct T {`)? Безымянные агрегаты
        sysgen именует сам; их поля проверяются через родителя."""
        info = self.m['types'][tname]
        txt = read(os.path.join(HDRS, info['header']))
        return bool(re.search(r'\}\s*%s\s*;' % re.escape(tname), txt)
                    or re.search(r'\b(struct|union)\s+%s\s*\{' % re.escape(tname), txt))

    def scope_types(self):
        """Замыкание: типы, которые C передаёт указателем (значит слой обязан их
        собрать или разобрать), плюс типы их полей."""
        names = set(self.m['types'])
        scope = set()
        for _nm, info in self.m['functions'].items():
            for a in info['args']:
                for t in re.findall(r'[A-Za-z_]\w*', a['c_type']):
                    if t in names:
                        scope.add(t)
        for _ in range(6):
            add = set()
            for t in scope:
                for f in self.m['types'][t]['fields']:
                    for ty in re.findall(r'[A-Za-z_]\w*', f['c_type']):
                        if ty in names:
                            add.add(ty)
            if add <= scope:
                break
            scope |= add
        return scope

    def f6_fields(self):
        n_ok = n_led = n_pad = 0
        for t in sorted(self.scope_types()):
            info = self.m['types'][t]
            if info['kind'] not in ('struct', 'union'):
                continue
            if not self.real_named(t):
                continue
            if t not in self.kernel_types:
                if self.claim(t, ('no-rust-analog', 'manual-wrapper'), 'тип'):
                    n_led += 1
                    continue
                self.gap('type-absent', t, 'тип ядра не собирается и не разбирается '
                         'в Rust (%s:%d), реестр молчит'
                         % (info['header'], info['line']))
                continue
            for i, f in enumerate(info['fields']):
                cn = f['c_name']
                if self.placeholder(t, i, f):
                    n_pad += 1
                    self.pads.append('%s.%s' % (t, cn))
                    continue
                mir = self.mirror.get(t)
                if mir and f['rs_name'] not in mir:
                    if self.claim('%s.%s' % (t, cn), FIELD_CLASSES, 'поле'):
                        n_led += 1
                        continue
                    self.gap('field-not-mirrored', '%s.%s' % (t, cn),
                             'поля нет в зеркале `%s`, хотя заголовок его объявляет '
                             '(%s:%d)' % (t, info['header'], info['line']))
                    continue
                if (t, cn) in self.marks:
                    n_ok += 1
                    continue
                if self.claim('%s.%s' % (t, cn), FIELD_CLASSES, 'поле'):
                    n_led += 1
                    continue
                self.gap('field-lost', '%s.%s' % (t, cn),
                         'поле не присваивается и не читается по пути ядра: ни '
                         'fill/read, ни литерал, ни конвертер (%s:%d)'
                         % (info['header'], info['line']))
        self.stats['fields'] = (n_ok, n_led, n_pad)

    @staticmethod
    def placeholder(t, i, f):
        """Служебный член C-макроса: ведущий `bool forma_reserved`, которым
        `forma_*_config(...)` делает составной литерал непустым в строгом C17
        (см. комментарий к полю в заголовке). Семантики не несёт: ядро его
        только зеркалит, нулю соответствует Rust-инициализация `::default()`.

        Правило намеренно узкое и выводится из структуры заголовка, а не из
        ручной таблицы: имя + тип + позиция. Любое изменение (переименование,
        смена типа, перемещение не первым) снимает льготу, и поле снова
        требует строки реестра.
        """
        ty = f['c_type'].rsplit(f['c_name'], 1)[0].replace('const', '').strip()
        return i == 0 and f['c_name'] == 'forma_reserved' and ty == 'bool'

    # --- F7 декларативные узлы -------------------------------------------
    def f7_nodes(self):
        builders = {b[0]: b for b in self.m['node_builders']}
        kinds = {mem for mem, _v in self.m['enums'].get('FormaUIKind',
                                                        {'members': []})['members']}
        n_b = 0
        for kind in sorted(kinds):
            if kind == 'FORMA_UI_NONE':
                continue
            hit = [b for b in builders.values() if b[3] == kind]
            if not hit:
                if self.claim(kind, KIND_CLASSES, 'узел без строителя'):
                    continue
                self.gap('node-kind', kind, 'kind объявлен в FormaUIKind, строителя '
                         '`Fui*` в заголовке нет, реестр молчит')
                continue
            nm, member, descr = hit[0][0], hit[0][1], hit[0][2]
            if not self.idx.mentions(nm):
                self.gap('node-builder', nm, 'строитель есть в заголовке, но в Rust '
                         'его никто не объявляет (участник %s, дескриптор %s)'
                         % (member, descr))
            else:
                n_b += 1
        for nm, b in sorted(builders.items()):
            if b[3] not in kinds:
                self.gap('node-kind-alias', nm,
                         'строитель ссылается на несуществующий kind %s' % b[3])
        self.stats['node_builders'] = (len(builders), n_b)

    # --- F8 мёртвые строки реестра ---------------------------------------
    def f8_stale(self):
        for r in self.rows:
            if r['id'] not in self.used:
                self.gap('ledger-stale', r['c_symbol'],
                         'строка %s (%s) не объясняет ни одной реальной потери — '
                         'устарела: удалить или обновить' % (r['id'], r['class']))

    # --- F9 дрейф отказов генератора ---------------------------------------
    def f9_defer_drift(self):
        """Множество отказов — часть контракта, а не свободный вывод прогона.

        Классификация («нет трамплина», «нет слота-тега») честна для текущего
        прогона, но тиха для истории: если заголовок изменили так, что связь
        перестала строиться, генератор сам придумает ей класс, и «потерь без
        объяснения» останется нулём. Эталон `SAFE-DEFERRED.BASELINE.tsv` лежит в
        репозитории и обновляется только явным прогоном, поэтому новый отказ
        (C API ушёл из-под обёртки) и исчезнувший отказ (обёртка появилась, а
        сверять не с чем) валют гейт одинаково.
        """
        cur = read_defer(DEFER_RUN)
        if cur is None:
            self.gap('defer-missing', 'SAFE-DEFERRED.tsv',
                     'safegen не оставил отчёт об отказах — полноту передачи сверять '
                     'нечем (%s)' % DEFER_RUN)
            return
        base = read_defer(DEFER_BASE)
        if base is None:
            self.gap('defer-baseline-absent', 'SAFE-DEFERRED.BASELINE.tsv',
                     'эталон отказов отсутствует: обновить осознанно — '
                     '`python rust/tools/conform.py --record-defer`')
            self.stats['deferrals'] = (len(cur), 0, 0)
            return
        new = sorted(set(cur) - set(base))
        gone = sorted(set(base) - set(cur))
        for cls, sym, det in new:
            self.gap('defer-new', sym,
                     'связь перестала строиться (%s, %s): заголовок разошёлся с '
                     'safe-слоем — чинить передачу либо `--record-defer` с обоснованием '
                     'в коммите' % (cls, det))
        for cls, sym, det in gone:
            self.gap('defer-gone', sym,
                     'отказ исчез (%s, %s), эталон не обновлён: слой начал передавать '
                     'то, что числилось отложенным' % (cls, det))
        self.stats['deferrals'] = (len(cur), len(new), len(gone))


def ev_parts(ev):
    """`путь:строка[=выражение]` реестра -> (абсолютный путь, номер строки)."""
    m = ledger.REF_RE.match(ev)
    return (os.path.join(ROOT, m.group(1).replace('/', os.sep)), int(m.group(2)))


def load_cvals():
    """Значения констант со стороны C: строки `D|name|value` / `X|name|value`
    из дампа, который генерирует abigen.py и собирает gates.py."""
    out = {}
    if not os.path.exists(ABI_DUMP):
        return out
    for line in io.open(ABI_DUMP, encoding='utf-8'):
        p = line.rstrip(chr(10)).split('|')
        if len(p) == 3 and p[0] in ('D', 'X'):
            try:
                out[p[1]] = float(p[2])
            except ValueError:
                pass
    return out


def read_defer(path):
    """Тройки (класс, символ, деталь) из TSV отказов; None — файла нет.

    Строка `class\\tsymbol\\tdetail` — заголовок формата, а не данные; пустое
    множество после заголовка означает «отказов нет», что само по себе
    проверяется эталоном, а не домысливается. Деталь входит в ключ: один символ
    может отложиться дважды (у поля и у сеттера разные сигнатуры), и сводка
    «63 отказа» должна сравниваться с тем же числом, а не дедуплицироваться.
    """
    if not os.path.exists(path):
        return None
    out = []
    for line in io.open(path, encoding='utf-8').read().splitlines():
        if not line or line.startswith('class\t'):
            continue
        p = line.split('\t')
        if len(p) >= 3:
            out.append((p[0], p[1], p[2]))
    return out


def record_defer():
    """Явная фиксация множества отказов (dev-действие, аналог пересъёмки golden)."""
    txt = read(DEFER_RUN) if os.path.exists(DEFER_RUN) else None
    if txt is None:
        print(u'CONFORM: FAIL — %s не найден: сначала safegen.py' % DEFER_RUN)
        return 2
    old = set(read_defer(DEFER_BASE) or [])
    new = set(read_defer(DEFER_RUN))
    io.open(DEFER_BASE, 'w', encoding='utf-8', newline=chr(10)).write(txt)
    print(u'CONFORM: эталон отказов записан — %d строк (+%d новых, -%d ушло)'
          % (len(new), len(new - old), len(old - new)))
    for cls, sym, det in sorted(new - old):
        print(u'  + %-25s %-34s %s' % (cls, sym, det))
    for cls, sym, det in sorted(old - new):
        print(u'  - %-25s %-34s %s' % (cls, sym, det))
    return 0


def main(argv):
    if '--record-defer' in argv:
        return record_defer()
    verbose = '-v' in argv
    for p, why in ((MODEL, 'модель не найдена — сначала sysgen.py'),
                   (BIND, 'зеркало не найдено')):
        if not os.path.exists(p):
            print('CONFORM: FAIL — %s (%s)' % (why, p))
            return 2
    model = json.loads(read(MODEL))
    # Пустой инвентарь — не успех, а сломанный вход: нули на нуле дают
    # «потерь нет», хотя сверять было нечего. Отдельно от порчи модели это ловит
    # и случай «sysgen не отработал / заголовки не найдены».
    empty = [n for n, k in (('functions', 'functions'), ('types', 'types'),
                            ('enums', 'enums'), ('defines', 'defines'),
                            ('headers', 'headers'))
             if not model.get(k)]
    if empty:
        print(u'CONFORM: FAIL — пустой инвентарь модели: %s. Замкнутость на пустом '
              u'множестве случаев не проверяется (блок C, §5)' % ', '.join(empty))
        return 2
    bindings = read(BIND)
    rows, lerrs = ledger.load()
    idx = RustIndex(SAFE_SRC_DIRS)
    c = Conform(model, bindings, idx, rows, load_cvals())
    f1 = c.f1_ledger()
    c.f2_functions()
    f3 = c.f3_defines()
    c.f4_notes()
    c.f5_enums()
    c.f6_fields()
    c.f7_nodes()
    c.f8_stale()
    c.f9_defer_drift()

    out = [u'Сверка C API ↔ зеркало ↔ safe-слой ↔ реестр']
    out.append(u'строк реестра: %d (использовано %d)' % (len(rows), len(c.used)))
    for k in ('functions', 'defines', 'notes', 'enums', 'fields', 'node_builders',
              'deferrals'):
        if k in c.stats:
            out.append(u'%-14s %s' % (k, c.stats[k]))
    bychk = {}
    for chk, sym, why in c.gaps:
        bychk.setdefault(chk, []).append((sym, why))
    out.append(u'потерь без объяснения: %d' % len(c.gaps))
    for chk in sorted(bychk):
        head = ', '.join(s for s, _w in bychk[chk][:12])
        tail = u' …' if len(bychk[chk]) > 12 else u''
        out.append(u'  %-16s %d: %s%s' % (chk, len(bychk[chk]), head, tail))
    if lerrs or f1:
        out.append(u'дефекты реестра: %d' % (len(lerrs) + len(f1)))
        out.extend(u'  ' + e for e in (lerrs + f1)[:20])
    if f3:
        out.append(u'расхождения констант: %d' % len(f3))
        out.extend(u'  ' + e for e in f3[:20])
    if verbose:
        for chk, sym, why in c.gaps:
            out.append(u'GAP %-16s %-44s %s' % (chk, sym, why))
        for sym in c.pads:
            out.append(u'PAD %-16s %s' % ('placeholder', sym))
    ok = not c.gaps and not f1 and not f3 and not lerrs
    out.append(u'VERDICT: %s' % (u'PASS' if ok else u'FAIL'))
    txt = chr(10).join(out) + chr(10)
    os.makedirs(AUD, exist_ok=True)
    io.open(os.path.join(AUD, 'CONFORM.log'), 'w', encoding='utf-8',
            newline=chr(10)).write(txt)
    print(txt)
    return 0 if ok else 1


if __name__ == '__main__':
    for _s in (sys.stdout, sys.stderr):
        if hasattr(_s, 'reconfigure'):
            _s.reconfigure(encoding='utf-8', errors='replace')
    raise SystemExit(main(sys.argv[1:]))
