#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""demount_gates.py — исполнимая форма гейтов REMOVAL-REGISTRY.md §11.

Назначение: механическая проверка того, что снятые семейства Nuklear не
возвращаются, и что переходные контракты демонтажа не обрастают новыми
потребителями. Гейты текстовые, но вердикт выносят только по КОДУ: комментарии и
содержимое строковых литералов вырезаются до поиска, поэтому упоминание в доке
форка, в комментарии теста или в захваченном логе не создаёт ложной
зависимости. Ничего не теряется молча — по каждому гейту печатается число
буквенных вхождений (то, что даёт `grep -rn`) и первые отброшенные как не-код
адреса, так что состав исключений виден в отчёте.

Корни, фильтры расширений и исключения по дереву форка совпадают с командами
§11 построчно; отличия зафиксированы в таблице GATES.

Запуск из корня репозитория:
    python tools/demount_gates.py                  # таблица + вердикт по --require
    python tools/demount_gates.py --require G5,G6  # гейты, обязанные быть пусты сейчас
    python tools/demount_gates.py --all-empty      # критерий закрытия §11 целиком
    python tools/demount_gates.py --out <файл>     # копия отчёта

Код выхода: 0 — все требуемые гейты пусты; 1 — есть незакрытые требования;
2 — ошибка самого инструмента (нечитаемый файл, неизвестный гейт).
"""
import argparse
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FORK = "src/includes"

# §11 задаёт обязательную часть шестью проверками; состав и границы сохранены
# пословно. К G5 добавлен nk_group_begin_titled: без него гейт не закрывал ровно
# тот путь, который снимает K5a (единственный потребитель семейства значений).
GATES = [
    ("G1", r"nk_scope_(open|close|publish|unlink|set_read_only|set_active)",
     ("src", "tests", "demos", "examples", "rust"), None, True,
     "контракт форка nk_scope_* (§1): пуст после снятия носителя в K5b"),
    ("G2", r"forma_scope_",
     ("src/core", "src/rendering", "src/platform", "tests", "demos", "examples", "rust"),
     None, False,
     "переходный слой скоупа (§2): пуст после переноса владения состоянием"),
    ("G3", r"FORMA_SCOPE_|NK_WINDOW_",
     ("src",), {".c", ".h"}, False,
     "словарь флагов (§3): вне src/includes остаётся одноканальным"),
    ("G4", r"widgets_disabled",
     ("src", "tests"), None, False,
     "переходное зеркало подавления ввода (§4)"),
    ("G5", r"nk_(create_table|push_table|add_value|find_value|tree_)|nk_group_begin_titled",
     ("src", "tests", "demos", "examples", "rust"), None, False,
     "семейство таблиц значений и nk_tree_* (§6, §7) — снято K5a"),
    ("G6", r"nk_begin|nk_end|nk_window_get_canvas|nk_window_find",
     ("src", "tests", "demos", "examples", "rust"), None, False,
     "lifecycle-реестр и его canvas-мост (§10) — снят K1"),
]

# Артефактные каталоги внутри корней: сборки, захваченные прогоны VQLab, растровые
# эталоны. Не зависят от кода и не могут создать зависимость от Nuklear.
SKIP_DIR_NAMES = {"build", "build-san", "build-rel", "target", "_work", "vendor",
                  "__pycache__", ".git", "golden", "goldens", "results", "logs",
                  "sdk-stage", "node_modules", "Testing"}
SKIP_SUFFIXES = {".bmp", ".png", ".jpg", ".jpeg", ".gif", ".ico", ".ttf", ".otf",
                 ".woff", ".woff2", ".exe", ".dll", ".a", ".o", ".obj", ".lib",
                 ".pdb", ".ilk", ".exp", ".zip", ".gz", ".7z", ".pdf", ".bin",
                 ".glsl", ".vert", ".frag", ".spv", ".gcno", ".gcda", ".so", ".dylib"}

# Классы файлов. "code" участвует в вердикте, "data" — только в числе вхождений.
STYLE_BY_EXT = {
    ".c": "c", ".h": "c", ".cpp": "c", ".hpp": "c", ".cc": "c", ".rs": "c",
    ".py": "py", ".cmake": "hash", ".in": "hash", ".sh": "hash",
    ".md": None, ".txt": None, ".rst": None, ".json": None, ".log": None,
    ".yaml": None, ".yml": None, ".csv": None, ".html": None, ".css": None,
    ".toml": None, ".xml": None, ".properties": None, ".ps1": None,
}

# Утверждённые исключения §11 с обоснованием. Совпадение проверяется по гейту,
# пути и тексту строки; исключение без фактического попадания помечено устаревшим.
ALLOW = [
    ("G4", "tests/vqlab/src/scene_forma.c", "scene_widgets_disabled",
     "эталонный харнесс VQLab: имя пробы, поле форка не читается (§4, §11)"),
]

MAX_LIST = 25


def strip_code(text, style):
    """Вырезает комментарии и содержимое строк; переводы строк сохраняются,
    поэтому номера строк в находках совпадают с файлом."""
    if style is None:
        return text
    out = []
    i = 0
    n = len(text)
    line_comment = "//" if style == "c" else "#"
    while i < n:
        ch = text[i]
        if ch == "\n":
            out.append("\n")
            i += 1
            continue
        if text.startswith(line_comment, i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append("\n" * text.count("\n", i, j))
            i = j
            continue
        if style == "c" and text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
            continue
        if style == "py" and text.startswith(('"""', "'''"), i):
            quote = text[i:i + 3]
            j = text.find(quote, i + 3)
            j = n if j < 0 else j + 3
            out.append("\n" * text.count("\n", i, j))
            i = j
            continue
        if ch in ("'", '"'):
            quote = ch
            j = i + 1
            while j < n:
                if text[j] == "\\":
                    j += 2
                    continue
                if text[j] == quote or text[j] == "\n":
                    j += 1 if text[j] == quote else 0
                    break
                j += 1
            out.append(" ")
            i = min(j, n)
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def file_style(rel):
    base = os.path.basename(rel)
    if base == "CMakeLists.txt":
        return "hash"
    ext = os.path.splitext(base)[1].lower()
    if ext in STYLE_BY_EXT:
        return STYLE_BY_EXT[ext]
    return "hash"  # неизвестное расширение считаем кодом, чтобы не потерять зависимость


def gate_files(roots):
    files = []
    missing = []
    for root in roots:
        base = os.path.join(REPO, root)
        if not os.path.isdir(base):
            missing.append(root)
            continue
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIR_NAMES)
            for name in sorted(filenames):
                if os.path.splitext(name)[1].lower() in SKIP_SUFFIXES:
                    continue
                files.append(os.path.relpath(os.path.join(dirpath, name), REPO).replace("\\", "/"))
    return files, missing


def allowed_by(gate, hit):
    return any(a[0] == gate and a[1] == hit[0] and a[2] in hit[3] for a in ALLOW)


def scan(gate):
    _gid, pat, roots, exts, include_fork, _why = gate
    rx = re.compile(pat)
    files, missing = gate_files(roots)
    res = {"code": [], "fork": [], "comment": [], "data": [], "mention": 0,
           "files": len(files), "missing": missing}
    for rel in files:
        is_fork = rel == FORK or rel.startswith(FORK + "/")
        ext = os.path.splitext(rel)[1].lower()
        style = file_style(rel)
        # G3 в §11 ограничен --include=*.c --include=*.h: остальные расширения
        # остаются в числе вхождений, но кодовыми находками не считаются
        if exts is not None and ext not in exts:
            style = None
        try:
            raw = open(os.path.join(REPO, rel), "rb").read().decode("utf-8", "replace")
        except OSError as exc:
            raise RuntimeError("cannot read %s: %s" % (rel, exc))
        lines = raw.split("\n")
        if style is None:
            for idx, line in enumerate(lines):
                for m in rx.finditer(line):
                    res["mention"] += 1
                    res["data"].append((rel, idx + 1, m.group(0), line.strip()[:120]))
            continue
        clines = strip_code(raw, style).split("\n")
        for idx in range(max(len(lines), len(clines))):
            src_line = lines[idx] if idx < len(lines) else ""
            code_line = clines[idx] if idx < len(clines) else ""
            code_ids = [m.group(0) for m in rx.finditer(code_line)]
            raw_ids = [m.group(0) for m in rx.finditer(src_line)]
            res["mention"] += len(raw_ids)
            extra = list(raw_ids)
            for tok in code_ids:
                if tok in extra:
                    extra.remove(tok)
            for tok in extra:
                res["comment"].append((rel, idx + 1, tok, src_line.strip()[:120]))
            for tok in code_ids:
                hit = (rel, idx + 1, tok, src_line.strip()[:120])
                if is_fork:
                    res["fork"].append(hit)
                if is_fork and not include_fork:
                    continue
                res["code"].append(hit)
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--require", default="G5,G6",
                    help="гейты, обязанные быть пустыми в текущем этапе (список через запятую)")
    ap.add_argument("--all-empty", action="store_true",
                    help="требовать пустоты всех гейтов (§11: реестр закрыт)")
    ap.add_argument("--out", help="куда положить копию отчёта")
    args = ap.parse_args()

    require = [g.strip().upper() for g in args.require.split(",") if g.strip()]
    if args.all_empty:
        require = [g[0] for g in GATES]
    unknown = [g for g in require if g not in {x[0] for x in GATES}]
    if unknown:
        print("unknown gate(s): %s" % ", ".join(unknown))
        return 2

    rows = []
    verdict = 0
    try:
        for gate in GATES:
            res = scan(gate)
            rows.append((gate, res))
    except RuntimeError as exc:
        print("tool error: %s" % exc)
        return 2

    out = []
    out.append("REMOVAL-REGISTRY.md §11 — демонтаж-гейты в исполнимой форме")
    out.append("инструмент: tools/demount_gates.py; вердикт считается по коду Forma; "
               "комментарии и строковые литералы вырезаны")
    out.append("code — код Forma; fork — src/includes (справочно); "
               "comment — комментарии и строки кода; data — вне-кодовые файлы")
    out.append("")
    out.append("%-4s %-5s %-6s %-8s %-6s %-8s %-9s %s" %
               ("gate", "code", "fork", "comment", "data", "mention", "required", "смысл"))
    for gate, res in rows:
        gid = gate[0]
        real = [h for h in res["code"] if not allowed_by(gid, h)]
        n_req = gid in require
        out.append("%-4s %-5d %-6d %-8d %-6d %-8d %-9s %s" %
                   (gid, len(real), len(res["fork"]), len(res["comment"]), len(res["data"]),
                    res["mention"], "yes" if n_req else "-", gate[5]))
        accounted = len(res["code"]) + len(res["comment"]) + len(res["data"]) + \
            (0 if gate[4] else len(res["fork"]))
        if accounted != res["mention"]:
            out.append("      РАСХОЖДЕНИЕ УЧЁТА: корзины %d != вхождений %d"
                       % (accounted, res["mention"]))
            verdict = 1
        for h in real[:MAX_LIST]:
            out.append("      code    %s:%d  %s  |  %s" % (h[0], h[1], h[2], h[3]))
        if len(real) > MAX_LIST:
            out.append("      ... ещё %d кодовых находок" % (len(real) - MAX_LIST))
        if n_req:
            for key in ("fork", "comment", "data"):
                for h in res[key][:MAX_LIST]:
                    out.append("      %-7s %s:%d  %s  |  %s" % (key, h[0], h[1], h[2], h[3]))
                if len(res[key]) > MAX_LIST:
                    out.append("      ... ещё %d (%s)" % (len(res[key]) - MAX_LIST, key))
        if res["missing"]:
            out.append("      roots absent: %s" % ", ".join(res["missing"]))
        if n_req and real:
            verdict = 1
    out.append("")
    for gate_id, path, sub, why in ALLOW:
        hits = next(res["code"] for g, res in rows if g[0] == gate_id)
        state = "применено" if any(allowed_by(gate_id, h) for h in hits) else "УСТАРЕЛО (0 попаданий)"
        out.append("исключение %s %s :: %s -> %s (%s)" % (gate_id, path, sub, state, why))
    out.append("")
    out.append("вердикт: %s (требуемые гейты: %s)" %
               ("OK" if verdict == 0 else "FAIL", ", ".join(require)))
    text = "\n".join(out) + "\n"
    sys.stdout.write(text)
    if args.out:
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
    return verdict


if __name__ == "__main__":
    sys.exit(main())
