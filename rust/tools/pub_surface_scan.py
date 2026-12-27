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

Выход: build/rust-gates/PUB-SURFACE.log. Код возврата 0 — только если сырых указателей 0.
"""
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
FFI_SCALARS = ("c_void", "c_char", "c_uchar", "c_int", "c_uint", "c_float", "c_double", "c_long")


def read(path):
    return io.open(path, encoding="utf-8", errors="replace").read().split("\n")


def files():
    return [f[:-3] for f in sorted(os.listdir(SRC)) if f.endswith(".rs") and f != "lib.rs"]


def load_visibility():
    """mod -> {pub, glob, names, gated}: из объявлений `mod` и `pub use` в `lib.rs`.

    Разбирается только область до `pub mod prelude` — предlude повторяет те же
    имена и при наивном разборе рождает фантомные модули вроде `crate::{...`.
    Сегмент считается модулем, только если совпадает с именем файла в `src`.
    `gated` — модь объявлен под `#[cfg(feature = ...)]`: в сборке по умолчанию
    его нет вовсе, поэтому его объявления не входят в публичную поверхность.
    """
    known = set(files())
    mods = dict((m, {"pub": False, "glob": False, "names": set(), "gated": False}) for m in known)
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
        e = mods.setdefault(mod, {"pub": False, "glob": False, "names": set(), "gated": False})
        e["pub"] = bool(m.group(3))
        e["gated"] = bool(attr and "feature" in attr)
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
    mods, known = load_visibility()
    types = load_types(known)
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
    return 1 if raw else 0


if __name__ == "__main__":
    sys.exit(main())
