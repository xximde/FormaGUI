#!/usr/bin/env python3
"""Скан публичной сигнатурной поверхности безопасного слоя на утечки ABI.

Гейт заморозки публичного API (D12): считает только то, что пользователь действительно может
вызвать. Видимость берётся из `lib.rs` (объявления модулей и `pub use`, включая
glob), а метод достижим тогда, когда достижим его `Self`-тип — механические
модули `gen_*` сами по себе закрыты, но пишут `impl` на публичные типы.

Три класса следа:
  RAW-RET / RAW-IN — сырой `*mut`/`*const` в позиции возврата/аргумента;
  ABI:<Type>       — тип из `forma-sys` (`f::Forma*`);
  FFI:<scalar>     — псевдоним `core::ffi` (`c_void`, `c_char`, ...).

Единственный разрешённый выход сырых указателей — модуль `forma::raw`, объявленный
в `lib.rs` как `#[cfg(feature = "internals")] pub mod raw;`: вне этого
флага его нет, и счётчик `RAW-*` обязан быть нулевым.

Достижимость (то, что раньше не гейтилось кодом возврата, а только печаталось):
  PS-INVENTORY-EMPTY — пустой инвентарь (нет `lib.rs`, нет исходников, ноль
                       объявленных модулей) неотличим от чистой поверхности;
  PS-UNWIRED-FILE    — `src/<m>.rs` не объявлен ни в одном `mod <m>;`: такой файл
                       не компилируется, и его сырые указатели выпадали из счёта
                       молча (мут-тест 28.12: `*mut` в необъявленном bar.rs, rc=0);
  PS-MOD-NOFILE      — обратная сторона: `mod <m>;` без файла (`<m>.rs`);
  PS-DOC-HIDDEN      — `pub`-объявление с ABI-следом, единственная дорога к которому
                       идёт через `#[doc(hidden)]` (публично достижимо, но
                       спрятано от документации — обход заморозки поверхности);
  PS-ROOT-SYS        — `pub use forma_sys::…` в КОРНЕ crate: раньше lib.rs целиком
                       не сканировался (`files()` исключает lib.rs), и реэкспорт
                       sys-символов в корень был слепым пятном. Разрешены только
                       константы-маски в ВЕРХНЕМ РЕГИСТРЕ (`FORMA_FONT_RANGE_*`);
                       sys-функция или sys-тип в корне отдаёт сырое FFI каждому
                       пользователю, а glob — ещё и делает поверхность
                       непредсказуемой.

Выход: $RUST_GATES_DIR/PUB-SURFACE.log. Код возврата 0 — только если сырых
указателей нет И ни одно из правил достижимости не сработало.
"""
import argparse
import io
import os
import re
import sys

RUST = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
REPO = os.path.normpath(os.path.join(RUST, ".."))
SRC = os.path.join(RUST, "forma", "src")
OUT = os.path.join(os.environ.get("RUST_GATES_DIR")
             or os.path.join(REPO, "build", "rust-gates"), "PUB-SURFACE.log")

FN_RE = re.compile(r"^\s*pub\s+(?:const\s+|async\s+)?(?:unsafe\s+)?fn\s+(\w+)")
FIELD_RE = re.compile(r"^\s*pub\s+(\w+)\s*:\s*(.+?)\s*,?\s*$")
ALIAS_RE = re.compile(r"^\s*pub\s+type\s+(\w+)")
CONST_RE = re.compile(r"^\s*pub\s+(?:const|static)\s+(?:mut\s+)?(\w+)\s*:\s*(.+?)\s*=")
GATE_RE = re.compile(r"#\[(cfg\(\s*feature|cfg_attr\([^)]*feature)")
DEF_RE = re.compile(r"^\s*(pub(?:\([^)]*\))?)\s+(struct|enum|trait|union)\s+(\w+)")
# Объявление модуля, живущего в файле: `mod x;` / `pub mod x;`. Фигурные формы
# (`mod tests { .. }`, `pub mod prelude { .. }`) сюда не попадают сознательно —
# у них нет файла, а значит, и невыловленного исходника быть не может.
MOD_DECL_RE = re.compile(r"^\s*(?:pub(?:\([^)]*\))?\s+)?mod\s+(\w+)\s*;")
# Константы-маски из forma-sys — единственная форма sys-имени, разрешённая в корне.
SYS_CONST_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")
FFI_SCALARS = ("c_void", "c_char", "c_uchar", "c_int", "c_uint", "c_float", "c_double", "c_long")


def read(path):
    return io.open(path, encoding="utf-8", errors="replace").read().split("\n")


def files():
    return [f[:-3] for f in sorted(os.listdir(SRC)) if f.endswith(".rs") and f != "lib.rs"]


def load_visibility():
    """mod -> {pub, glob, names, gated, hidden}: из объявлений `mod` и `pub use` в `lib.rs`.

    Разбирается только область до `pub mod prelude` — предlude повторяет те же
    имена и при наивном разборе рождает фантомные модули вроде `crate::{...`.
    Сегмент считается модулем, только если совпадает с именем файла в `src`.
    `gated` — модь объявлен под `#[cfg(feature = ...)]`: в сборке по умолчанию
    его нет вовсе, поэтому его объявления не входят в публичную поверхность.
    `hidden` — объявление под `#[doc(hidden)]`: наружу достижимо, из документации
    спрята́но (для правил достижимости — отдельный класс, см. PS-DOC-HIDDEN).
    """
    known = set(files())
    mods = dict((m, {"pub": False, "glob": False, "names": set(), "gated": False,
                     "hidden": False}) for m in known)
    lines = read(os.path.join(SRC, "lib.rs"))
    body = []
    for ln in lines:
        if ln.strip().startswith("pub mod prelude"):
            break
        body.append(ln)
    text = " ".join(x.strip() for x in body)
    text = re.sub(r"\s+", " ", text)
    for m in re.finditer(r"(?:^|\s)(#\[([^\]]*)\]\s*)?(pub\s+)mod\s+(\w+)\s*;", text):
        attr, mod = m.group(2), m.group(4)
        e = mods.setdefault(mod, {"pub": False, "glob": False, "names": set(),
                                  "gated": False, "hidden": False})
        e["pub"] = bool(m.group(3))
        e["gated"] = bool(attr and "feature" in attr)
        e["hidden"] = bool(attr and "doc(hidden)" in attr)
    for stmt in re.findall(r"pub\s+use\s+[^;]+;", text):
        for mm in re.finditer(r"(\w+)::\{([^{}]*)\}", stmt):
            mod, inner = mm.group(1), mm.group(2)
            if mod not in known:
                continue
            e = mods[mod]
            for piece in inner.split(","):
                piece = piece.strip().strip("}{")
                if piece == "*":
                    e["glob"] = True
                elif piece:
                    e["names"].add(piece.split(" as ")[0].strip())
        for mm in re.finditer(r"(\w+)::(\w+)", stmt):
            mod, what = mm.group(1), mm.group(2)
            if mod in known and what not in ("crate",):
                e = mods[mod]
                if what == "*":
                    e["glob"] = True
                else:
                    e["names"].add(what)
        for mm in re.finditer(r"(\w+)::\*", stmt):
            if mm.group(1) in known:
                mods[mm.group(1)]["glob"] = True
    return mods, known


def load_mod_tree():
    """(объявленные_модули -> множество файлов-объявителей, все объявления).

    Собирается по всем `src/*.rs` включая lib.rs: `mod x;` имеет право быть не
    только в корне crate. Возвращает ({имя: объявивший файл}, [(файл, строка, имя)]).
    """
    decl = {}
    all_decls = []
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith(".rs"):
            continue
        for i, ln in enumerate(read(os.path.join(SRC, fn)), 1):
            m = MOD_DECL_RE.match(ln)
            if m:
                decl.setdefault(m.group(1), fn)
                all_decls.append((fn, i, m.group(1)))
    return decl, all_decls


def load_doc_hidden():
    """[(файл, строка, объявление)] — всё, что закрыто `#[doc(hidden)]`.

    Отдельный проход по строкам (а не разбор склеенного текста, как в
    load_visibility): аттрибут обычно стоит на своей строке над `pub mod` /
    `pub use`, и при склейке он теряется вместе с признаком скрытия.
    """
    out = []
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith(".rs"):
            continue
        lines = read(os.path.join(SRC, fn))
        for i, ln in enumerate(lines, 1):
            if "doc(hidden)" not in ln:
                continue
            for nxt in lines[i:i + 4]:
                s = nxt.strip()
                if not s or s.startswith("///") or s.startswith("//"):
                    continue
                out.append((fn, i, s[:120]))
                break
    return out


def load_root_sys_reexports():
    """[(строка, имя)] — `pub use forma_sys::…` в корне crate (lib.rs).

    Это ABI-поверхность, доступная каждому без всяких фич: lib.rs предыдущим
    разбором исключался совсем (`files()` отбрасывает lib.rs), поэтому корневые
    реэкспорты sys не попадали ни в rows, ни в hidden, ни в gated.
    """
    out = []
    p = os.path.join(SRC, "lib.rs")
    if not os.path.isfile(p):
        return out
    stmt = None
    for i, ln in enumerate(read(p), 1):
        if stmt is None:
            m = re.search(r"^\s*pub\s+use\s+forma_sys\s*::\s*(.*)$", ln)
            if not m:
                continue
            stmt = m.group(1)
            start = i
        else:
            stmt += " " + ln.strip()
        if ";" in stmt:
            body = stmt.split(";", 1)[0]
            inner = body[body.find("{") + 1:body.rfind("}")] if "{" in body else body
            for piece in inner.split(","):
                nm = piece.split(" as ")[0].strip().strip("{}")
                if nm:
                    out.append((start, nm))
            stmt = None
    return out


def load_types(known):
    """тип -> множество модулей, где он объявлен как публичный."""
    types = {}
    for mod in known:
        lines = read(os.path.join(SRC, mod + ".rs"))
        for ln in lines:
            m = DEF_RE.match(ln)
            if m and m.group(1) == "pub":
                types.setdefault(m.group(3), set()).add(mod)
    return types


def item_exported(mods, types, mod, ident):
    e = mods.get(mod, {"pub": False, "glob": False, "names": set()})
    if e["pub"] or e["glob"] or ident in e["names"]:
        return True
    # тип, расширенный impl'ом в закрытом модуле: смотрим, экспортирован ли он дома
    if ident in types:
        for home in types[ident]:
            h = mods.get(home, {"pub": False, "glob": False, "names": set()})
            if h["pub"] or h["glob"] or ident in h["names"]:
                return True
    return False


def enclosing_self(lines, idx):
    """Имя типа `Self` для метода; `None` — свободная функция."""
    for k in range(idx - 1, max(-1, idx - 160), -1):
        s = lines[k].strip()
        if s.startswith("impl"):
            head = s[len("impl"):].strip()
            if " for " in head:
                head = head.split(" for ")[-1]
            head = re.sub(r"^<[^>]*>", "", head).strip()
            m = re.match(r"(?:\w+::)*(\w+)", head)
            return m.group(1) if m else None
        if re.match(r"^(pub(\([^)]*\))?\s+)?(struct|enum|trait|mod|type)\b", s):
            return None
    return None


def enclosing_struct(lines, idx):
    for k in range(idx - 1, max(-1, idx - 160), -1):
        s = lines[k].strip()
        m = re.match(r"^(pub(?:\([^)]*\))?)?\s*struct\s+(\w+)", s)
        if m:
            return m.group(2), (m.group(1) or "") == "pub"
        if re.match(r"^(pub(\([^)]*\))?\s+)?(enum|union)\s", s):
            return None, False
    return None, False


def header(lines, start):
    """Заголовок объявления, обрезанный до первого `{` или `;` (тело не смотрим)."""
    buf = []
    i = start
    while i < len(lines):
        ln = lines[i]
        buf.append(ln)
        if "{" in ln or ln.strip().endswith(";"):
            break
        i += 1
        if i - start > 24:
            break
    txt = "\n".join(buf)
    for stop in ("{", ";"):
        p = txt.find(stop)
        if p >= 0:
            txt = txt[:p]
    return txt


def top_arrow(sig):
    """Позиция `->` вне любых скобок: `dyn Fn() -> bool` не сойдёт за тип возврата."""
    depth = 0
    i = 0
    while i < len(sig) - 1:
        c = sig[i]
        if c in "(<[":
            depth += 1
        elif c in ")>]":
            depth -= 1
        elif depth == 0 and c == "-" and sig[i + 1] == ">":
            return i
        i += 1
    return -1


def classify(sig):
    kinds = []
    arrow = top_arrow(sig)
    for m in re.finditer(r"\*(?:mut|const)\b", sig):
        kinds.append("RAW-RET" if arrow >= 0 and m.start() > arrow else "RAW-IN")
    for m in re.finditer(r"\bf::(\w+)", sig):
        t = m.group(1)
        if t.startswith("Forma") or t.startswith("forma_"):
            kinds.append("ABI:" + t)
    for t in FFI_SCALARS:
        if re.search(r"\b" + t + r"\b", sig):
            kinds.append("FFI:" + t)
    return sorted(set(kinds))


def main():
    global SRC
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=SRC,
                    help="каталог исходников слоя (для проверок на копии дерева)")
    a = ap.parse_args()
    SRC = os.path.abspath(a.src)
    errors = []

    # --- PS-INVENTORY-EMPTY: пустой инвентарь != чистая поверхность ---------
    # Считается до разбора видимости: без lib.rs предыдущая версия падала с
    # FileNotFoundError вместо вердикта, а без исходников вообще выдавала «пустой
    # ноль» как успех.
    absent = (not os.path.isdir(SRC) or not os.path.isfile(os.path.join(SRC, "lib.rs")))
    if not os.path.isdir(SRC):
        errors.append("PS-INVENTORY-EMPTY  %s: каталог исходников слоя не найден" % SRC)
    elif not os.path.isfile(os.path.join(SRC, "lib.rs")):
        errors.append("PS-INVENTORY-EMPTY  %s/lib.rs: нет корневого файла — видимость "
                      "модулей неоткуда брать, счётчик поверхности неинформативен" % SRC)
    elif not files():
        errors.append("PS-INVENTORY-EMPTY  %s: ни одного .rs кроме lib.rs — скан нечего "
                      "считать" % SRC)

    if absent:
        mods, known, types, decl, all_decls = {}, set(), {}, {}, []
        hidden_paths, root_sys = [], []
    else:
        mods, known = load_visibility()
        types = load_types(known)
        decl, all_decls = load_mod_tree()
        hidden_paths = load_doc_hidden()
        root_sys = load_root_sys_reexports()
        if not all_decls:
            errors.append("PS-INVENTORY-EMPTY  %s: в дереве нет ни одного объявления "
                          "`mod <имя>;` — модель видимости пуста, утечки не будут найдены "
                          "никогда" % SRC)

    # --- PS-UNWIRED-FILE / PS-MOD-NOFILE -----------------------------------
    for f in sorted(files()):
        if f not in decl:
            errors.append("PS-UNWIRED-FILE   %s: файл слоя не объявлен ни одним `mod %s;` — "
                          "он не компилируется, и его ABI-след выпадал из счёта молча"
                          % (os.path.join(SRC, f + ".rs"), f))
    for name, fn in sorted(decl.items()):
        if name not in known:
            errors.append("PS-MOD-NOFILE     %s: `mod %s;` объявлен, файла %s.rs нет — "
                          "поверхность разбирается по неполному дереву" % (fn, name, name))

    # --- PS-DOC-HIDDEN ------------------------------------------------------
    # Проверяется ниже, когда известны все ABI-следы: скрытым путям подлежит только
    # то объявление, за которым стоит реальный ABI-след (иначе это штатный
    # `#[doc(hidden)]`-хелпер, а не обход заморозки поверхности).

    # --- PS-ROOT-SYS --------------------------------------------------------
    for ln, nm in root_sys:
        if not SYS_CONST_RE.match(nm):
            errors.append("PS-ROOT-SYS       %s:%d: `pub use forma_sys::%s` — в корень crate "
                          "реэкспортирован sys-символ, не являющийся константой в ВЕРХНЕМ "
                          "РЕГИСТРЕ: сырое FFI (функция, тип или glob) становится доступно "
                          "каждому без feature-флага" % (os.path.join(SRC, "lib.rs"), ln, nm))

    rows = []
    gated = []
    hidden = []
    closed_fields = []
    for mod in known:
        lines = read(os.path.join(SRC, mod + ".rs"))
        for idx, ln in enumerate(lines):
            ident = None
            kind_key = None
            sig = ""
            target = None
            m = FN_RE.match(ln)
            if m:
                kind_key = "fn"
                ident = m.group(1)
                full = header(lines, idx)
                j = full.find("(")
                sig = full[j:] if j >= 0 else full
                target = enclosing_self(lines, idx) or ident
            elif CONST_RE.match(ln):
                mm = CONST_RE.match(ln)
                kind_key, ident, sig, target = "const", mm.group(1), mm.group(2), mm.group(1)
            elif ALIAS_RE.match(ln):
                mm = ALIAS_RE.match(ln)
                kind_key, ident, target = "type", mm.group(1), mm.group(1)
                sig = ln.split("=", 1)[1] if "=" in ln else ""
            elif "//" in ln or "/*" in ln:
                continue
            elif FIELD_RE.match(ln):
                mm = FIELD_RE.match(ln)
                sname, spub = enclosing_struct(lines, idx)
                if not spub or sname is None:
                    if "*" in ln or re.search(r"f::", ln):
                        closed_fields.append((mod + ".rs", idx + 1, sname or "?", " ".join(ln.split())[:120]))
                    continue
                kind_key, ident, sig, target = "field", mm.group(1), mm.group(2), sname
            elif re.match(r"^\s*pub\s+use\s+forma_sys", ln):
                rows.append((mod + ".rs", idx + 1, "re-export", ln.strip(), ["ABI:re-export"]))
                continue
            else:
                continue
            kinds = classify(sig)
            if not kinds:
                continue
            entry = (mod + ".rs", idx + 1, "%s %s" % (kind_key, ident), " ".join(sig.split())[:150], kinds)
            if mods.get(mod, {}).get("gated"):
                # Весь модуль под `#[cfg(feature = ...)]` — в сборке по умолчанию
                # его нет, поэтому его сырые указатели не достижимы наружу.
                gated.append(entry)
                continue
            if not item_exported(mods, types, mod, target):
                hidden.append(entry)
                continue
            if GATE_RE.search("\n".join(lines[max(0, idx - 4):idx])):
                gated.append(entry)
            else:
                rows.append(entry)

    raw = [r for r in rows if any(k.startswith("RAW") for k in r[4])]
    abi = [r for r in rows if any(k.startswith("ABI:") for k in r[4])]
    ffi = [r for r in rows if any(k.startswith("FFI:") for k in r[4])]
    uniq_types = sorted({k.split(":", 1)[1] for r in rows for k in r[4] if k.startswith("ABI:")})

    # --- PS-DOC-HIDDEN: ABI-след, к которому ведёт только скрытый путь ------
    traced_idents, traced_mods = set(), set()
    for r in rows + hidden + gated:
        traced_mods.add(r[0][:-3])
        tok = r[2].split()
        if len(tok) == 2:
            traced_idents.add(tok[1])
    for r in closed_fields:
        traced_mods.add(r[0][:-3])
    STOP = {"pub", "use", "mod", "crate", "doc", "hidden", "forma_sys", "cfg", "feature"}
    for fn, ln, stmt in hidden_paths:
        names = [t for t in re.findall(r"\w+", stmt) if t not in STOP]
        hit = [t for t in names if t in traced_idents or t in traced_mods]
        if hit:
            errors.append("PS-DOC-HIDDEN     %s:%d: %s — публичный путь к ABI-следам %s закрыт "
                          "`#[doc(hidden)]`: наружу достижимо, из документации спря́тано "
                          "(обход заморозки публичной поверхности)"
                          % (os.path.join(SRC, fn), ln, stmt, ", ".join(sorted(set(hit)))))

    out = []
    out.append("PUB-SURFACE SCAN — forma (безопасный слой)")
    out.append("каталог: %s" % SRC)
    out.append("видимость модулей: %s" % ", ".join(
        "%s=%s%s" % (k, "pub" if v["pub"] else ("glob" if v["glob"] else ",".join(sorted(v["names"])) or "закрыт"),
                     "/feature" if v.get("gated") else "")
        for k, v in sorted(mods.items()) if v["pub"] or v["glob"] or v["names"]))
    out.append("закрытых модулей (только impl на чужих типах): %s" % ", ".join(
        k for k, v in sorted(mods.items()) if not v["pub"] and not v["glob"] and not v["names"]))
    out.append("")
    out.append("публично достижимых объявлений с ABI-следом: %d" % len(rows))
    out.append("  с сырым указателем (*mut/*const): %d" % len(raw))
    out.append("  с типом из forma-sys: %d" % len(abi))
    out.append("  с FFI-скаляром: %d" % len(ffi))
    out.append("уникальных ABI-типов в публичных сигнатурах: %d" % len(uniq_types))
    out.append("  " + ", ".join(uniq_types))
    out.append("объявлений под #[cfg(feature=...)]: %d" % len(gated))
    out.append("объявлений с ABI-следом, но недостижимых наружу: %d" % len(hidden))
    out.append("pub-полей с ABI-следом в непубличных struct (наружу не видны): %d" % len(closed_fields))
    out.append("модулей в инвентаре: %d (объявлений `mod …;`: %d)" % (len(known), len(all_decls)))
    out.append("корневых реэкспортов из forma_sys (lib.rs): %d %s" % (
        len(root_sys), ", ".join(sorted({n for _, n in root_sys}))[:160]))
    out.append("путей под #[doc(hidden)]: %d" % len(hidden_paths))
    out.append("")
    out.append("%-16s %5s %-26s %s" % ("file", "line", "item", "kinds"))
    for r in rows:
        out.append("%-16s %5d %-26s %s" % (r[0], r[1], r[2], ",".join(r[4])))
        out.append("%-16s %5s %-26s %s" % ("", "", "", r[3]))
    out.append("")
    out.append("--- недостижимы наружу (при правке учитывать, утечкой не считать) ---")
    for r in closed_fields:
        out.append("%-16s %5d field (struct %s)        %s" % (r[0], r[1], r[2], r[3]))
    for r in hidden:
        out.append("%-16s %5d %-26s %s" % (r[0], r[1], r[2], ",".join(r[4])))
    if gated:
        out.append("")
        out.append("--- под feature-гейтом (в сборке по умолчанию недоступно) ---")
        for r in gated:
            out.append("%-16s %5d %-26s %s" % (r[0], r[1], r[2], ",".join(r[4])))
    out.append("")
    out.append("--- правила достижимости (отказы) ---")
    out.append("сырых указателей в публично достижимых сигнатурах: %d" % len(raw))
    out.append("прочих отказов: %d" % len(errors))
    for e in errors:
        out.append("  " + e)
    # Код возврата: раньше только `raw`. Пустой инвентарь, невырожденный mod-дерево,
    # скрытый doc(hidden)-путь и sys-реэкспорт в корне теперь тоже отказы.
    ok = not raw and not errors
    out.append("VERDICT: %s" % ("PASS" if ok else "FAIL"))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    io.open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    print("\n".join(out[:14]))
    print("...полный список:", OUT)
    print("=== RAW ===")
    for r in raw:
        print("  %s:%d  %s  %s" % (r[0], r[1], r[2], ",".join(r[4])))
    print("=== HIDDEN ===")
    for r in hidden:
        print("  %s:%d  %s  %s" % (r[0], r[1], r[2], ",".join(r[4])))
    for e in errors:
        print("  " + e)
    print("VERDICT: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
