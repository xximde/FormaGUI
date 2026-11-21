#!/usr/bin/env python3
"""Проверяет статическую документацию FormaGUI средствами стандартной библиотеки.

Запуск: python3 docs/validate_docs.py [--fix]
  --fix — перед проверкой перезаписывает счётчики Inventory в index.html
          актуальными значениями (числовые слоты; структурные расхождения
          остаются ошибками).
"""

from __future__ import annotations

import html
import importlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from dataclasses import dataclass, field
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit


DOCS = Path(__file__).resolve().parent
ROOT = DOCS.parent
PUBLIC_HEADERS = ROOT / "src" / "includes" / "forma"
REQUIRED_API_LABELS = {"Что делает", "Что передать", "Что вернёт"}
EMPTY_PATTERNS = (
    "Выполняет операцию, заданную именем функции",
    "Возвращает результат операции",
    "Применяет конфигурацию",
    "Создаёт optional GUI-метрику",
    "Value-структура с set = true",
)


@dataclass
class CheckReport:
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    passed: list[str] = field(default_factory=list)
    skipped: list[str] = field(default_factory=list)
    fixed: list[str] = field(default_factory=list)

    def error(self, check: str, detail: str) -> None:
        self.errors.append(f"{check}: {detail}")

    def show(self) -> None:
        for item in self.fixed:
            print("FIXED:", item)
        for item in self.passed:
            print("PASSED:", item)
        for item in self.skipped:
            print("SKIPPED:", item)
        for item in self.warnings:
            print("WARNING:", item)
        for item in self.errors:
            print("FAILED:", item)


class DocumentParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.ids: list[str] = []
        self.links: list[str] = []
        self.resources: list[str] = []
        self.code_blocks: list[str] = []
        self._pre_depth = 0
        self._in_code = False
        self._code_text: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        attributes = dict(attrs)
        if attributes.get("id"):
            self.ids.append(attributes["id"] or "")
        if tag == "a" and attributes.get("href"):
            self.links.append(attributes["href"] or "")
        if tag == "link" and attributes.get("href"):
            self.resources.append(attributes["href"] or "")
        if tag == "script" and attributes.get("src"):
            self.resources.append(attributes["src"] or "")
        if tag == "pre":
            self._pre_depth += 1
        if tag == "code":
            self._in_code = True
            self._code_text = []

    def handle_endtag(self, tag: str) -> None:
        if tag == "code" and self._in_code:
            if self._pre_depth:
                self.code_blocks.append("".join(self._code_text))
            self._in_code = False
        if tag == "pre":
            self._pre_depth = max(0, self._pre_depth - 1)

    def handle_data(self, data: str) -> None:
        if self._in_code:
            self._code_text.append(data)


def normalize_c(declaration: str) -> str:
    declaration = html.unescape(declaration).strip().rstrip(";").strip()
    return re.sub(r"\s+", " ", declaration)


def public_function_declarations() -> dict[str, str]:
    """Ограниченный extractor: API macros и inline functions, без C AST."""
    declarations: dict[str, str] = {}
    pattern = re.compile(
        r"^(?:FORMA_API\s+|static\s+inline\s+)(?P<signature>[^;{]+?\b"
        r"(?P<name>forma_[A-Za-z0-9_]+)\s*\([^;{]*?\))\s*(?:;|\{)",
        re.MULTILINE | re.DOTALL,
    )
    for header in sorted(PUBLIC_HEADERS.glob("*.h")):
        source = header.read_text(encoding="utf-8")
        for match in pattern.finditer(source):
            name = match.group("name")
            signature = normalize_c(match.group("signature"))
            if name in declarations and declarations[name] != signature:
                raise RuntimeError(f"Конфликт деклараций {name}")
            declarations[name] = signature
    return declarations


def public_type_names() -> set[str]:
    names: set[str] = set()
    for header in PUBLIC_HEADERS.glob("*.h"):
        source = header.read_text(encoding="utf-8")
        names.update(re.findall(r"}\s*(Forma[A-Za-z0-9_]+)\s*;", source))
        names.update(re.findall(r"typedef\s+void\s*\(\*(Forma[A-Za-z0-9_]+)\)", source))
        names.update(re.findall(r"typedef\s+struct\s+(Forma[A-Za-z0-9_]+)\s+\1\s*;", source))
    return names


def public_macro_names() -> set[str]:
    names: set[str] = set()
    pattern = re.compile(
        r"^#define\s+((?:forma_[a-z0-9_]+)|FORMA_COUNT_OF|FORMA_SPINNER_NO_SELECTION)\b",
        re.MULTILINE,
    )
    for header in PUBLIC_HEADERS.glob("*.h"):
        names.update(pattern.findall(header.read_text(encoding="utf-8")))
    return names


def api_entries(source: str) -> dict[str, tuple[str, str, set[str]]]:
    entries: dict[str, tuple[str, str, set[str]]] = {}
    pattern = re.compile(
        r'<article class="api-entry" id="(?P<name>forma_[^"]+)".*?</article>',
        re.DOTALL,
    )
    for match in pattern.finditer(source):
        article = match.group(0)
        signature = re.search(r"<pre><code>(.*?)</code></pre>", article, re.DOTALL)
        purpose = re.search(r"<dt>Что делает</dt><dd>(.*?)</dd>", article, re.DOTALL)
        labels = set(re.findall(r"<dt>(.*?)</dt>", article, re.DOTALL))
        entries[match.group("name")] = (
            normalize_c(signature.group(1)) if signature else "",
            re.sub(r"<[^>]+>", " ", purpose.group(1)).strip() if purpose else "",
            labels,
        )
    return entries


def resolve_local(page: Path, value: str) -> tuple[Path, str] | None:
    parsed = urlsplit(value)
    if parsed.scheme:
        return None
    target = page if not parsed.path else (page.parent / unquote(parsed.path)).resolve()
    return target, unquote(parsed.fragment)


def parse_documents(report: CheckReport) -> dict[Path, DocumentParser]:
    documents: dict[Path, DocumentParser] = {}
    for page in sorted(DOCS.glob("*.html")):
        parser = DocumentParser()
        parser.feed(page.read_text(encoding="utf-8"))
        documents[page.resolve()] = parser
        duplicates = [key for key, count in Counter(parser.ids).items() if count > 1]
        if duplicates:
            report.error("HTML ids", f"{page.name}: {', '.join(duplicates)}")
    if not any(error.startswith("HTML ids") for error in report.errors):
        report.passed.append(f"HTML ids: проверено {len(documents)} страниц, дубликатов нет")
    return documents


def check_links(documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    failures_before = len(report.errors)
    for page, parser in documents.items():
        for value in parser.links + parser.resources:
            resolved = resolve_local(page, value)
            if resolved is None:
                if urlsplit(value).scheme in {"http", "https", "data"}:
                    report.error("Автономность", f"{page.name}: внешняя ссылка/ресурс {value}")
                continue
            target, fragment = resolved
            if not target.exists():
                report.error("Локальная ссылка", f"{page.name}: отсутствует {value}")
                continue
            if fragment and target.suffix.lower() == ".html":
                parser_for_target = documents.get(target.resolve())
                if parser_for_target is None or fragment not in parser_for_target.ids:
                    report.error("Anchor", f"{page.name}: не существует {value}")
    if len(report.errors) == failures_before:
        report.passed.append("Локальные ссылки, anchors, ресурсы и автономность")


def api_reference_pages() -> list[Path]:
    """Справочник API — обзор api.html плюс все модульные страницы api-*.html."""
    pages = [DOCS / "api.html"]
    pages.extend(sorted(DOCS.glob("api-*.html")))
    return pages


def api_reference_source() -> str:
    return "\n".join(page.read_text(encoding="utf-8") for page in api_reference_pages())


def check_api(report: CheckReport) -> None:
    declarations = public_function_declarations()
    pages = api_reference_pages()
    source = api_reference_source()
    entry_page: dict[str, str] = {}
    for page in pages:
        for name in re.findall(r'<article class="api-entry" id="(forma_[^"]+)"', page.read_text(encoding="utf-8")):
            entry_page[name] = page.name
    entries = api_entries(source)
    missing = sorted(set(declarations) - set(entries))
    extra = sorted(set(entries) - set(declarations))
    if missing:
        report.error("API coverage", "нет entries: " + ", ".join(missing))
    if extra:
        report.error("API coverage", "лишние entries: " + ", ".join(extra))
    for name in sorted(set(declarations) & set(entries)):
        documented_signature, purpose, labels = entries[name]
        if documented_signature != declarations[name]:
            report.error(
                "API signature",
                f"{entry_page.get(name, 'api.html')}#{name}: '{documented_signature}' != '{declarations[name]}'",
            )
        absent = REQUIRED_API_LABELS - labels
        if absent:
            report.error("API fields", f"{entry_page.get(name, 'api.html')}#{name}: нет {', '.join(sorted(absent))}")
        if not purpose or any(pattern in purpose for pattern in EMPTY_PATTERNS):
            report.error("API purpose", f"{entry_page.get(name, 'api.html')}#{name}: бессодержательное описание")
        article_match = re.search(
            rf'<article class="api-entry" id="{re.escape(name)}".*?</article>',
            source,
            re.DOTALL,
        )
        article = article_match.group(0) if article_match else ""
        expected_popup = f"tech-{name}"
        button_match = re.search(
            r'<button class="api-info-button"[^>]*aria-controls="([^"]+)"[^>]*>',
            article,
        )
        if button_match is None:
            report.error("API popup", f"{entry_page.get(name, 'api.html')}#{name}: нет информационной кнопки")
        elif button_match.group(1) != expected_popup:
            report.error(
                "API popup",
                f"{entry_page.get(name, 'api.html')}#{name}: aria-controls указывает на {button_match.group(1)}, ожидался {expected_popup}",
            )
        if 'aria-expanded="false"' not in (button_match.group(0) if button_match else ""):
            report.error("API popup", f"{entry_page.get(name, 'api.html')}#{name}: нет начального aria-expanded=false")
        popup_match = re.search(
            rf'<div class="api-tech-popup" id="{re.escape(expected_popup)}"[^>]*>(.*?)</div>',
            article,
            re.DOTALL,
        )
        if popup_match is None:
            report.error("API popup", f"{entry_page.get(name, 'api.html')}#{name}: нет связанного технического блока")
        else:
            popup_text = re.sub(r"<[^>]+>", " ", popup_match.group(1)).strip()
            if not popup_text:
                report.error("API popup", f"{entry_page.get(name, 'api.html')}#{name}: технический блок пуст")
    documented_text = html.unescape(re.sub(r"<[^>]+>", " ", source))
    missing_types = sorted(name for name in public_type_names() if name not in documented_text)
    missing_macros = sorted(name for name in public_macro_names() if name not in documented_text)
    if missing_types:
        report.error("Public types", "не упомянуты: " + ", ".join(missing_types))
    if missing_macros:
        report.error("Public macros", "не упомянуты: " + ", ".join(missing_macros))
    popup_ids = re.findall(r'<div class="api-tech-popup" id="([^"]+)"', source)
    duplicate_popups = [key for key, count in Counter(popup_ids).items() if count > 1]
    if duplicate_popups:
        report.error("API popup", "дублирующиеся id: " + ", ".join(duplicate_popups))
    if len(popup_ids) != len(declarations):
        report.error("API popup", f"popup {len(popup_ids)}, функций {len(declarations)}")
    if not any(error.startswith(("API ", "Public ")) for error in report.errors):
        report.passed.append(
            f"API: {len(entries)}/{len(declarations)} функций, сигнатуры, обязательные поля, "
            f"{len(public_type_names())} типов, {len(public_macro_names())} макросов и {len(popup_ids)} popup"
        )


def check_javascript(report: CheckReport) -> None:
    node = shutil.which("node")
    if node is None:
        report.skipped.append("JavaScript syntax: Node.js не найден")
        return
    failures_before = len(report.errors)
    scripts = sorted(DOCS.glob("*.js"))
    scripts.extend(sorted((DOCS / "shared" / "js").glob("*.js")))
    for script in scripts:
        result = subprocess.run(
            [node, "--check", str(script)], capture_output=True, text=True, check=False
        )
        if result.returncode:
            report.error("JavaScript syntax", f"{script.name}: {result.stderr.strip()}")
    if len(report.errors) == failures_before:
        report.passed.append(f"JavaScript syntax: {len(scripts)} файлов")


def check_asset_links(report: CheckReport) -> None:
    """Все локальные stylesheet/script ссылки сгенерированных страниц обязаны указывать на существующие файлы."""
    failures_before = len(report.errors)
    checked = 0
    for page in sorted(DOCS.glob("*.html")):
        text = page.read_text(encoding="utf-8")
        for url in re.findall(r'<link rel="stylesheet" href="([^"]+)"', text):
            checked += 1
            if url.startswith("http") or url.startswith("//"):
                continue
            if not (DOCS / url.split("?")[0]).is_file():
                report.error("Asset links", f"{page.name}: stylesheet {url} не найден")
        for url in re.findall(r'<script src="([^"]+)"></script>', text):
            checked += 1
            if url.startswith("http") or url.startswith("//"):
                continue
            if not (DOCS / url.split("?")[0]).is_file():
                report.error("Asset links", f"{page.name}: script {url} не найден")
    if len(report.errors) == failures_before:
        report.passed.append(f"Asset links: {checked} локальных ссылок на ассеты разрешаются")


def check_widget_config_tables(report: CheckReport) -> None:
    """Сверяет таблицы конфигураций виджетов с точными именованными typedef из заголовков.

    Таблица каждого виджета обязана существовать ровно один раз во всём наборе
    страниц (обычно — на собственной странице виджета)."""
    widgets = (
        "Box", "Float", "Label", "Button", "Input", "Slider",
        "Separator", "Checkbox", "Switch", "Progress", "Spinner", "Image",
        "Recycler",
    )
    failures_before = len(report.errors)
    pages = sorted(path.name for path in DOCS.glob("*.html"))

    for widget in widgets:
        type_name = f"Forma{widget}Config"
        header = (PUBLIC_HEADERS / f"forma_{widget.lower()}.h").read_text(encoding="utf-8")
        # Комментарии внутри typedef — легальный C; парсер полей должен их игнорировать.
        header = re.sub(r"/\*.*?\*/", "", header, flags=re.S)
        end = header.find(f"}} {type_name};")
        start = header.rfind("typedef struct {", 0, end)
        if start < 0 or end < 0:
            report.error("Widget configs", f"не найден точный typedef {type_name}")
            continue
        body = header[start + len("typedef struct {") : end]
        expected = [re.sub(r"\s+", " ", field.strip()) + ";" for field in body.split(";") if field.strip()]

        article_pattern = re.compile(
            rf'<article class="widget-guide" id="widget-{widget.lower()}".*?</article>', re.S
        )
        matches = []
        for page in pages:
            text = (DOCS / page).read_text(encoding="utf-8")
            matches.extend((page, match.group(0)) for match in article_pattern.finditer(text))
        if len(matches) != 1:
            found = ", ".join(page for page, _ in matches) or "нигде"
            report.error("Widget configs", f"раздел {widget} обязан существовать ровно один раз (сейчас: {found})")
            continue
        table = re.search(r"<tbody>(.*?)</tbody>", matches[0][1], re.S)
        if not table:
            report.error("Widget configs", f"нет таблицы полей {type_name}")
            continue
        actual = [
            re.sub(r"\s+", " ", html.unescape(value).strip())
            for value in re.findall(r"<td><code>(.*?)</code></td>", table.group(1), re.S)
        ]
        if actual != expected:
            report.error("Widget configs", f"поля {type_name} не совпадают с заголовком")

    all_pages = "".join((DOCS / page).read_text(encoding="utf-8") for page in pages)
    if "/* explicit fields */" in all_pages:
        report.error("Widget examples", "осталась заглушка /* explicit fields */")
    if len(report.errors) == failures_before:
        report.passed.append("Widget configs: 12 таблиц точно совпадают с публичными typedef; заглушек нет")


def check_config_reference(report: CheckReport) -> None:
    """Не даёт отдельному справочнику конфигураций потерять публичное поле."""
    page = (DOCS / "configurations.html").read_text(encoding="utf-8")
    failures_before = len(report.errors)
    checked = 0
    for header_path in PUBLIC_HEADERS.glob("*.h"):
        header = header_path.read_text(encoding="utf-8")
        for match in re.finditer(r"}\s+(Forma\w+Config)\s*;", header):
            type_name = match.group(1)
            start = header.rfind("typedef struct {", 0, match.start())
            if start < 0:
                report.error("Config reference", f"не найден typedef {type_name}")
                continue
            body = header[start + len("typedef struct {") : match.start()]
            section = re.search(
                rf'<h3[^>]*>{type_name}</h3>(.*?)(?=<h3|<footer)', page, re.S
            )
            if not section:
                report.error("Config reference", f"нет раздела {type_name}")
                continue
            identifiers: list[str] = []
            for declaration in body.split(";"):
                declaration = re.sub(r"/\*.*?\*/", "", declaration, flags=re.S).strip()
                if not declaration:
                    continue
                for part in declaration.split(","):
                    found = re.search(r"([A-Za-z_]\w*)\s*$", part.strip())
                    if found:
                        identifiers.append(found.group(1))
            text = html.unescape(re.sub(r"<[^>]+>", " ", section.group(1)))
            missing = [name for name in identifiers if not re.search(rf"\b{re.escape(name)}\b", text)]
            if missing:
                report.error("Config reference", f"{type_name}: отсутствуют поля {', '.join(missing)}")
            checked += 1
    if len(report.errors) == failures_before:
        report.passed.append(f"Config reference: {checked} публичных Config сверены с заголовками")


C_EXAMPLE_PRELUDE = """#include <forma/forma.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FormaWindow *window;
static FormaWidget *widget, *child, *parent, *root, *panel, *box, *button, *label, *input, *toggle;
static FormaFont *font;
static FormaImage *image;
static void *userdata;
static char buffer[256];
/* имя index занято legacy-функцией из <strings.h> на glibc (_DEFAULT_SOURCE) */
static size_t frag_index;
static float value;
static bool checked;
"""

C_FRAGMENT_DEF = re.compile(r"^\s*(?:static\s+)?(?:void|bool|int|size_t|float|Forma\w+)[\w \t*]*\b\w+\s*\([^;]*\)\s*\{", re.M)
PYTHON_FRAGMENT = re.compile(r"^\s*(?:from|import)\s|argtypes")


def compile_variant(gcc: str, include_dir: Path, source: Path, code: str) -> subprocess.CompletedProcess[str]:
    source.write_text(code, encoding="utf-8")
    return subprocess.run(
        [gcc, "-std=gnu17", "-fsyntax-only", "-w", "-I", str(include_dir), str(source)],
        capture_output=True,
        text=True,
        check=False,
    )


def check_c_examples(documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    gcc = shutil.which("gcc")
    include_dir = ROOT / "src" / "includes"
    if gcc is None:
        report.skipped.append("C syntax: GCC не найден, проверка примеров пропущена")
        return
    checked = 0
    failures_before = len(report.errors)
    # Проверка не должна писать за пределами docs/: это позволяет запускать
    # валидатор в read-only checkout, где единственная writable-область — docs/.
    with tempfile.TemporaryDirectory(prefix=".validate-", dir=DOCS) as temp:
        temp_dir = Path(temp)
        for page, parser in documents.items():
            for block, code in enumerate(parser.code_blocks, start=1):
                if PYTHON_FRAGMENT.search(code):
                    continue
                complete = "#include <forma/forma.h>" in code
                if not complete and not re.search(r"\bforma_|^#define|\bsize_t\b", code, re.M):
                    continue
                candidates = []
                if complete:
                    candidates.append(code)
                else:
                    if C_FRAGMENT_DEF.search(code):
                        candidates.append(C_EXAMPLE_PRELUDE + code)
                    candidates.append(C_EXAMPLE_PRELUDE + "\nstatic void forma_docs_probe(void) {\n" + code + "\n}\n")
                    if not C_FRAGMENT_DEF.search(code):
                        candidates.append(C_EXAMPLE_PRELUDE + code)
                source = temp_dir / f"{page.stem}-{block}.c"
                for attempt in candidates:
                    result = compile_variant(gcc, include_dir, source, attempt)
                    if not result.returncode:
                        break
                checked += 1
                if result.returncode:
                    detail = result.stderr.strip().splitlines()
                    detail = next((line for line in detail if "error" in line), detail[0] if detail else "")
                    report.error("C syntax", f"{page.name}, code block {block}: {detail}")
    if len(report.errors) == failures_before:
        report.passed.append(f"C syntax: GCC проверил {checked} фрагментов (полные примеры и обрывки кода)")


def check_inventory(report: CheckReport, fix: bool = False) -> None:
    """Сверяет публикуемые счётчики с текущим деревом исходников.

    fix=True перед проверкой перезаписывает числовые слоты счётчиков в
    исходнике pages/index.html и собранном артефакте docs/index.html
    (структурные расхождения — новые модули, отсутствующие слоты —
    остаются ошибками проверки).
    """
    source_dirs = (ROOT / "src" / "core", ROOT / "src" / "rendering", ROOT / "src" / "shaders", ROOT / "src" / "platform")
    c_files = sorted(path for directory in source_dirs for path in directory.rglob("*.c"))
    c_files.append(ROOT / "demos" / "basic" / "main.c")
    headers = sorted(PUBLIC_HEADERS.glob("*.h"))
    tests = sorted((ROOT / "tests").glob("*.c"))
    declarations = public_function_declarations()
    exported = 0
    inline = 0
    for header in headers:
        text = header.read_text(encoding="utf-8")
        exported += len(re.findall(r"^FORMA_API\s+", text, re.MULTILINE))
        inline += len(re.findall(r"^static\s+inline\s+", text, re.MULTILINE))

    expected = {
        "C-файлов проекта": len(c_files),
        "строк C": sum(len(path.read_text(encoding="utf-8", errors="replace").splitlines()) for path in c_files),
        "строк public headers": sum(len(path.read_text(encoding="utf-8", errors="replace").splitlines()) for path in headers),
        "публичные функции": len(declarations),
        "public headers": len(headers),
        "тестов": len(tests),
    }
    # newline="": файл LF-only, без перевода окончаний при чтении/записи.
    page_path = DOCS / "index.html"
    page = page_path.read_text(encoding="utf-8", newline="")
    failures_before = len(report.errors)
    if fix:
        # Счётчики живут в исходнике docs/pages/index.html (из него build_pages
        # пересобирает артефакт при каждой сборке) и в собранном артефакте:
        # правятся оба, иначе следующая сборка затирает правку артефакта.
        fix_targets = [page_path, DOCS / "pages" / "index.html"]
        for target in fix_targets:
            if not target.is_file():
                continue
            target_text = target.read_text(encoding="utf-8", newline="")
            target_text, fixed_slots = fix_inventory_counters(target_text, expected, exported, inline)
            if fixed_slots:
                target.write_text(target_text, encoding="utf-8", newline="")
                report.fixed.extend(
                    f"Inventory: {target.relative_to(ROOT).as_posix()} {item}" for item in fixed_slots
                )
        page = page_path.read_text(encoding="utf-8", newline="")
    for label, value in expected.items():
        shown = f"{value:,}".replace(",", " ")
        pattern = rf"<strong>{re.escape(shown)}</strong>{re.escape(label)}"
        if not re.search(pattern, page):
            report.error("Inventory", f"index.html: ожидалось {shown} — {label}")
    split = f"{exported} + {inline}"
    if f"<strong>{split}</strong>exported + inline" not in page:
        report.error("Inventory", f"index.html: ожидалось {split} — exported + inline")
    check_inventory_modules(page, c_files, report)
    if len(report.errors) == failures_before:
        report.passed.append("Inventory: счётчики исходников, заголовков, функций и тестов актуальны")


MODULE_GROUPS = (
    ("Widgets, layout-контейнеры и шрифты", ("src/core/widgets", "src/core/layouts", "src/core/resources"), ()),
    ("Components: RecyclerView и Popup", ("src/core/components",), ()),
    ("Declarative UI", ("src/core/ui",), ()),
    ("Диагностика: журнал и error-cursor", ("src/core/diag",), ()),
    ("Tree, Window, Object, Runtime, Screen, Overlay",
     ("src/core/tree", "src/core/window", "src/core/object", "src/core/screen", "src/core/overlay"),
     ("src/core/forma.c", "src/core/forma_version.c")),
    ("Core: события, фокус, скролл и индексы", (),
     ("src/core/events/forma_event.c", "src/core/focus/forma_focus.c", "src/core/forma_idmap.c", "src/core/forma_namemap.c",
      "src/core/scroll/forma_scroll.c", "src/core/scroll/forma_scroll_route.c", "src/core/scroll/forma_scrollbar.c")),
    ("Effect bridge и шейдеры", ("src/rendering", "src/shaders"), ()),
    ("System: окружение и буфер обмена", ("src/core/system",), ()),
    ("Platform", ("src/platform",), ()),
    ("Demo", (), ("demos/basic/main.c",)),
)


def module_files(directory: Path, roots: tuple[str, ...], singletons: tuple[str, ...]) -> list[Path]:
    files = sorted(path for root in roots for path in (directory / root).rglob("*.c"))
    files += [directory / singleton for singleton in singletons]
    return files


def lines_of(files: list[Path]) -> int:
    return sum(len(path.read_text(encoding="utf-8", errors="replace").splitlines()) for path in files)


def fix_inventory_counters(
    page: str, expected: dict[str, int], exported: int, inline: int
) -> tuple[str, list[str]]:
    """Перезаписывает числовые слоты index.html актуальными значениями.

    Слот считается найденным, только если паттерн совпал ровно один раз:
    неоднозначные совпадения не трогаются и остаются ошибками проверки.
    """
    fixed: list[str] = []
    result = page

    def replace_unique(pattern: str, replacement: str, label: str) -> None:
        nonlocal result
        new, count = re.subn(pattern, replacement, result)
        if count != 1:
            return
        if new != result:
            fixed.append(label)
        result = new

    for label, value in expected.items():
        shown = f"{value:,}".replace(",", " ")
        replace_unique(
            rf"<strong>[0-9 ]+</strong>{re.escape(label)}",
            f"<strong>{shown}</strong>{label}",
            f"{label} -> {shown}")

    split = f"{exported} + {inline}"
    replace_unique(
        r"<strong>[0-9 ]+ \+ [0-9 ]+</strong>exported \+ inline",
        f"<strong>{split}</strong>exported + inline",
        f"exported + inline -> {split}")

    for label, roots, singletons in MODULE_GROUPS:
        files = module_files(ROOT, roots, singletons)
        shown = f"{len(files)} / {lines_of(files):,}".replace(",", " ")
        replace_unique(
            rf"<tr><td>{re.escape(label)}</td><td>[0-9]+ / [0-9 ]+</td>",
            f"<tr><td>{label}</td><td>{shown}</td>",
            f"модуль «{label}» -> {shown}")

    return result, fixed


def check_inventory_modules(page: str, c_files: list[Path], report: CheckReport) -> None:
    """Таблица модулей на index.html обязана сходиться с деревом исходников и с общим счётчиком строк.

    Числовые слоты строк модулей при fix=True уже перезаписаны в
    check_inventory (fix_inventory_counters); здесь только проверка.
    """

    counted: set[Path] = set()
    for label, roots, singletons in MODULE_GROUPS:
        files = module_files(ROOT, roots, singletons)
        counted.update(files)
        shown = f"{len(files)} / {lines_of(files):,}".replace(",", " ")
        if f"<td>{shown}</td>" not in page:
            report.error("Inventory", f"index.html: строка модуля «{label}» ожидалась как «{shown}»")
    missing = sorted(path.relative_to(ROOT).as_posix() for path in set(c_files) - counted)
    if missing:
        report.error("Inventory", "инвентарь модулей не покрывает файлы: " + ", ".join(missing))


def check_example_identifiers(documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    header_text = "\n".join(
        header.read_text(encoding="utf-8") for header in PUBLIC_HEADERS.glob("*.h")
    )
    public_names = set(re.findall(r"\bforma_[A-Za-z0-9_]+\b", header_text))
    code = "\n".join(block for parser in documents.values() for block in parser.code_blocks)
    used = set(re.findall(r"\bforma_[A-Za-z0-9_]+\b", code))
    unknown = sorted(used - public_names)
    if unknown:
        report.error("C identifiers", "неизвестные public identifiers: " + ", ".join(unknown))
    else:
        report.passed.append("C identifiers: неизвестных public identifiers нет")


def check_search_index(documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    """Индекс поиска не должен отставать от HTML: ни битых ссылок, ни потерянных карточек."""
    index_path = DOCS / "search-index.js"
    if not index_path.exists():
        report.error("Search index", "нет файла search-index.js")
        return
    raw = index_path.read_text(encoding="utf-8")
    payload = raw[raw.index("[") : raw.rindex("]") + 1]
    try:
        entries = json.loads(payload)
    except json.JSONDecodeError as error:
        report.error("Search index", f"не разобран JSON: {error}")
        return

    failures_before = len(report.errors)
    broken = []
    for entry in entries:
        url = entry.get("url", "")
        page_name, _, fragment = url.partition("#")
        target = (DOCS / page_name).resolve()
        parser = documents.get(target)
        if parser is None:
            broken.append(url + " (нет страницы)")
        elif fragment and fragment not in parser.ids:
            broken.append(url)
    if broken:
        report.error("Search index", "битые адреса: " + ", ".join(sorted(broken)[:15]))

    api_reference_pages_list = api_reference_pages()
    api_parsers = [documents[page.resolve()] for page in api_reference_pages_list]
    declared = public_function_declarations()
    indexed = {entry.get("url", "") for entry in entries}
    missing = sorted(
        name for name in declared
        if not any(f"{page.name}#{name}" in indexed for page in api_reference_pages_list)
    )
    if missing:
        report.error("Search index", "в индексе нет функций: " + ", ".join(missing[:15]))
    api_anchor_ids = {
        anchor
        for parser in api_parsers
        for anchor in parser.ids
        if anchor.startswith(("t-", "v-", "c-", "cf-"))
    }
    missing_types = sorted(
        anchor for anchor in api_anchor_ids
        if not any(f"{page.name}#{anchor}" in indexed for page in api_reference_pages_list)
        and f"configurations.html#{anchor}" not in indexed
    )
    if missing_types:
        report.error("Search index", "в индексе нет типов/значений: " + ", ".join(missing_types[:15]))
    if len(report.errors) == failures_before:
        report.passed.append(
            f"Search index: {len(entries)} записей актуальны, "
            f"{len(declared)} функций и все якоря типов/значений/полей представлены"
        )


def check_enum_values(report: CheckReport) -> None:
    """Каждый перечислитель публичного enum обязан иметь собственный якорь значения."""
    source = api_reference_source()
    anchors = set(re.findall(r'id="v-([A-Z0-9_]+)"', source))
    enumerators: set[str] = set()
    for header in sorted(PUBLIC_HEADERS.glob("*.h")):
        text = header.read_text(encoding="utf-8")
        for body in re.findall(r"typedef enum\s*\{(.*?)\}\s*Forma[A-Za-z0-9_]+;", text, re.S):
            for name in re.findall(r"\b([A-Z][A-Z0-9_]{3,})\b", body):
                if name.startswith("FORMA_"):
                    enumerators.add(name)
    missing = sorted(enumerators - anchors)
    if missing:
        report.error("Enum values", "нет якорей значений: " + ", ".join(missing))
    extra = sorted(anchors - enumerators)
    if extra:
        report.error("Enum values", "якоря несуществующих значений: " + ", ".join(extra))
    if not missing and not extra:
        report.passed.append(f"Enum values: {len(enumerators)} перечислителей имеют якоря")


def check_stale_wording(report: CheckReport) -> None:
    """Не даёт вернуться утверждениям, которые исходники прямо опровергают."""
    stale = (
        ("render освобождает окно", "Window освобождает только forma_window_destroy"),
        ("в конце отрисовки окно освобождается", "освобождение отложено до явного destroy"),
        ("автоматически освобождается вместе с отрисовкой", "render не освобождает ресурсы"),
        ("после успешного создания присоедините виджет к уже attached", "шаблонная повторяющаяся фраза"),
        ("после создания присоедините виджет к уже attached", "шаблонная повторяющаяся фраза"),
        ("перечисляют разные core-файлы", "оба скрипта читают единый sources.txt"),
        ("рядом с exe должны находиться", "SDL3 линкуется статически, рядом нужен только FormaGUI.dll"),
        ("нулевым внешним padding", "обнуляется внутренний style.window.padding"),
    )
    failures_before = len(report.errors)
    for page in sorted(DOCS.glob("*.html")):
        text = re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", page.read_text(encoding="utf-8")))).lower()
        for needle, why in stale:
            if needle in text:
                report.error("Устаревшая формулировка", f"{page.name}: «{needle}» — {why}")

    for page in api_reference_pages():
        page_source = page.read_text(encoding="utf-8")
        for match in re.finditer(r'<article class="api-entry" id="(forma_\w+_create)".*?</article>', page_source, re.S):
            # Единственный create, где конфигурация обязательна: окно без размеров создать нельзя.
            if match.group(1) == "forma_window_create":
                continue
            if "не может быть <code>NULL</code>" in match.group(0):
                report.error(
                    "Устаревшая формулировка",
                    f"{page.name}#{match.group(1)}: create-функция принимает нулевую конфигурацию",
                )
    if len(report.errors) == failures_before:
        report.passed.append("Устаревшие формулировки: опровергнутых утверждений нет")


def check_source_citations(report: CheckReport) -> None:
    """Каждая ссылка вида файл.c:строки должна вести к реальному файлу src/ и в диапазон его строк."""
    token = re.compile(r"([A-Za-z0-9_+-]+\.(?:c|h))\s*:\s*(\d+)(?:\s*-\s*(\d+))?")
    known: dict[str, list[Path]] = {}
    for source in sorted((ROOT / "src").rglob("*")):
        if source.is_file() and source.suffix in {".c", ".h"}:
            known.setdefault(source.name, []).append(source)
    for source in sorted((ROOT / "demos").rglob("*.c")):
        known.setdefault(source.name, []).append(source)
    total = 0
    failures_before = len(report.errors)
    for page in sorted(DOCS.glob("*.html")):
        text = page.read_text(encoding="utf-8")
        plain = re.sub(r"<[^>]+>", " ", text)
        for match in token.finditer(plain):
            name, start, end = match.group(1), int(match.group(2)), match.group(3)
            line = plain[: match.start()].count("\n") + 1
            total += 1
            candidates = known.get(name, [])
            if not candidates:
                report.error("Ссылки на исходники", f"{page.name}:{line}: файла {name} нет в src/")
                continue
            if len(candidates) > 1:
                paths = ", ".join(str(c.relative_to(ROOT)) for c in candidates)
                report.error("Ссылки на исходники", f"{page.name}:{line}: {name} неоднозначен ({paths})")
                continue
            lines = len(candidates[0].read_text(encoding="utf-8", errors="replace").splitlines())
            last = int(end) if end else start
            if start < 1 or last > lines or last < start:
                report.error(
                    "Ссылки на исходники",
                    f"{page.name}:{line}: {name}:{start}-{last} вне диапазона 1-{lines}",
                )
    if len(report.errors) == failures_before:
        report.passed.append(f"Ссылки на исходники: {total} ссылок ведут на существующие файлы и строки")


def check_nav(report: CheckReport) -> None:
    """Карта навигации обязана покрывать все фрагменты, корневые страницы и сайдбар.

    Валидатор сверяет три множества: фрагменты docs/pages/*.html, страницы,
    перечисленные в build_pages.NAV, и ссылки сайдбара корневого index.html.
    Ошибки: фрагмент вне NAV (сирота), NAV без фрагмента, страница NAV без
    корневого HTML, ссылка сайдбара вне NAV или недостающая ссылка NAV.
    """
    nav_module = None
    try:
        if str(DOCS) not in sys.path:
            sys.path.insert(0, str(DOCS))
        nav_module = importlib.import_module("build_pages")
    except Exception as error:
        report.error("Navigation", f"не удалось прочитать build_pages.NAV: {error}")
        return
    nav_files = {entry[0] for group in nav_module.NAV for entry in group[1]}
    failures_before = len(report.errors)
    fragment_files = {path.name for path in (DOCS / "pages").glob("*.html")}
    for orphan in sorted(fragment_files - nav_files):
        report.error("Navigation", f"фрагмент pages/{orphan} отсутствует в NAV (сирота)")
    for missing in sorted(nav_files - fragment_files):
        report.error("Navigation", f"страница {missing} числится в NAV, но фрагмента нет")
    root_files = {path.name for path in DOCS.glob("*.html")}
    for missing in sorted(nav_files - root_files):
        report.error("Navigation", f"страница {missing} не сгенерирована в корень docs/")
    index_text = (DOCS / "index.html").read_text(encoding="utf-8")
    sidebar_match = re.search(r'<aside[^>]*id="sidebar".*?</aside>', index_text, re.S)
    if not sidebar_match:
        report.error("Navigation", "в index.html не найден сайдбар <aside id=\"sidebar\">")
        return
    sidebar_links = set(re.findall(r'href="([a-z0-9-]+\.html)"', sidebar_match.group(0)))
    for stray in sorted(sidebar_links - nav_files):
        report.error("Navigation", f"сайдбар ссылается на {stray} вне NAV")
    for absent in sorted(nav_files - sidebar_links):
        report.error("Navigation", f"страница {absent} отсутствует в сайдбаре")
    if len(report.errors) == failures_before:
        report.passed.append(
            "Navigation: NAV, фрагменты, корневые страницы и сайдбар согласованы "
            f"({len(nav_files)} страниц)")


def main() -> int:
    fix = "--fix" in sys.argv[1:]
    report = CheckReport()
    try:
        documents = parse_documents(report)
        check_nav(report)
        check_links(documents, report)
        check_api(report)
        check_widget_config_tables(report)
        check_config_reference(report)
        check_javascript(report)
        check_asset_links(report)
        check_inventory(report, fix=fix)
        check_c_examples(documents, report)
        check_example_identifiers(documents, report)
        check_enum_values(report)
        check_source_citations(report)
        check_stale_wording(report)
        check_search_index(documents, report)
    except Exception as error:  # diagnostic boundary for CI use
        report.error("Validator", f"необработанная ошибка: {error}")
    report.show()
    if report.errors:
        print(f"RESULT: FAILED ({len(report.errors)} ошибок)")
        return 1
    print("RESULT: PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
