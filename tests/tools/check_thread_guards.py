#!/usr/bin/env python3
"""TEST-02: синхронизация thread-guard инвентаря.

Каждая публичная FORMA_API-функция из src/includes/forma/*.h обязана либо
вызывать в своём определении guard-макрос (FORMA_THREAD_REJECT /
FORMA_THREAD_REJECT_VOID), либо быть перечисленной в явном whitelist-файле
tests/tools/thread_guard_whitelist.txt (формат: name<TAB>причина).

Ловит: снятие/опечатку макроса в любой из ~215 функций (регресс guards),
расхождение whitelist (устаревшие записи), исчезновение функции из заголовков.
Не заменяет runtime-проверки (test_api_thread_guards.c) — закрепляет полноту.

Выход: 0 — ОК; 1 — нарушения (печатных по категориям).
"""
import re
import sys
from pathlib import Path

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
headers = sorted((root / "src" / "includes" / "forma").glob("*.h"))
src_dirs = [root / "src"]
whitelist_path = Path(__file__).resolve().parent / "thread_guard_whitelist.txt"

decl_re = re.compile(r"FORMA_API\s+[\w\s\*]+?\b(\w+)\s*\(", re.MULTILINE)

names = set()
for h in headers:
    text = h.read_text(encoding="utf-8", errors="replace")
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)  # комментарии
    text = re.sub(r"^\s*//.*$", "", text, flags=re.MULTILINE)
    for m in decl_re.finditer(text):
        if m.group(1).startswith("forma_"):
            names.add(m.group(1))

# Определения в .c: построчный скан (многострочный regex склеивает соседние
# строки и «съедает» определения). Строка определения: без отступа.
# Сигнатура может быть многострочной — накопляем до «{» (до «;» это decl).
sig_re = re.compile(r"^[A-Za-z_][\w\*\s]*\b(\w+)\s*\(")

defs = {}
for d in src_dirs:
    for c in d.rglob("*.c"):
        lines = c.read_text(encoding="utf-8", errors="replace").splitlines()
        i = 0
        while i < len(lines):
            m = sig_re.match(lines[i])
            name = m.group(1) if m else None
            if name is None or name not in names or name in defs:
                i += 1
                continue
            buf = lines[i]
            j = i + 1
            while "{" not in buf and ";" not in buf and j < len(lines) \
                    and not lines[j].startswith("}"):
                buf += "\n" + lines[j]
                j += 1
            if "{" not in buf:
                i += 1
                continue
            body = buf.split("{", 1)[1]
            if buf.count("{") == buf.count("}") and buf.rstrip().endswith("}"):
                defs[name] = body  # полное однострочное определение
                i += 1
                continue
            while j < len(lines) and not lines[j].startswith("}"):
                body += "\n" + lines[j]
                j += 1
            defs[name] = body
            i = j if j > i else i + 1

whitelist = {}
if whitelist_path.exists():
    for line in whitelist_path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        name, _, reason = line.partition("\t")
        whitelist[name.strip()] = reason.strip() or "(no reason)"

errors = []
guarded = unguarded_listed = 0
for name in sorted(names):
    body = defs.get(name)
    if body is None:
        errors.append(f"no-definition: {name} declared in headers but no .c definition found")
        continue
    has_guard = "FORMA_THREAD_REJECT" in body
    if has_guard:
        guarded += 1
        if name in whitelist:
            errors.append(f"stale-whitelist: {name} has a guard - whitelist entry is obsolete")
    else:
        if name in whitelist:
            unguarded_listed += 1
        else:
            errors.append(f"unguarded: {name} calls no FORMA_THREAD_REJECT and is not whitelisted")

for name in sorted(whitelist):
    if name not in names:
        errors.append(f"ghost-whitelist: {name} in whitelist but absent from headers")

print(f"check_thread_guards: {len(names)} FORMA_API, guarded={guarded}, "
      f"unguarded-whitelisted={unguarded_listed}, whitelist={len(whitelist)}")
if errors:
    print(f"check_thread_guards: FAIL ({len(errors)})")
    for e in errors:
        print("  " + e)
    sys.exit(1)
print("check_thread_guards: OK")
