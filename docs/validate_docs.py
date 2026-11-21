#!/usr/bin/env python3
"""Проверяет статическую документацию FormaGUI всех версий средствами stdlib.

Каждая версия (docs/versions.json) проверяется независимо против собственного
дерева исходников: Development — против рабочего дерева репозитория, релизные
версии — против снимка исходников соответствующего git-тега в
docs/versions/<id>/reference. Поэтому несоответствие API, сигнатур, счётчиков
или цитат строк в релизной версии ловится так же строго, как и в Development.

Запуск: python3 docs/validate_docs.py [--fix]
  --fix — перед проверкой перезаписывает счётчики Inventory в index.html
          актуальными значениями (числовые слоты; структурные расхождения
          остаются ошибками).
Дополнительно проверяется консистентность версионирования: манифест,
переключатель версий в каркасе, versions-data.js, изоляция ссылок между
версиями.
"""

from __future__ import annotations

import html
import importlib
import importlib.util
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
REPO_ROOT = DOCS.parent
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


@dataclass
class VersionContext:
    entry: dict
    artifacts_dir: Path
    fragments_dir: Path
    source_root: Path
    nav: object

    @property
    def id(self) -> str:
        return self.entry["id"]

    @property
    def headers_dir(self) -> Path:
        return self.source_root / "src" / "includes" / "forma"

    @property
    def include_dir(self) -> Path:
        return self.source_root / "src" / "includes"

    @property
    def module_groups(self) -> tuple:
        return tuple(
            (label, tuple(roots), tuple(singletons))
            for label, roots, singletons in self.entry["module_groups"]
        )


def load_contexts() -> list[VersionContext]:
    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    ids = [version["id"] for version in manifest["versions"]]
    if len(set(ids)) != len(ids):
        raise SystemExit("validate_docs: дублирующиеся id версий в versions.json")
    if manifest.get("default") not in ids:
        raise SystemExit("validate_docs: versions.json default не входит в список версий")
    contexts = []
    for version in manifest["versions"]:
        fragments_dir = DOCS / version["fragments"]
        artifacts_dir = DOCS / version["dir"]
        if not fragments_dir.is_dir():
            raise SystemExit(f"validate_docs: нет каталога фрагментов {fragments_dir}")
        if not artifacts_dir.is_dir():
            raise SystemExit(f"validate_docs: нет каталога артефактов {artifacts_dir}")
        registry = version["registry"]
        module_part, _, attribute = registry.partition(":")
        if module_part == "build_pages":
            if str(DOCS) not in sys.path:
                sys.path.insert(0, str(DOCS))
            nav = getattr(importlib.import_module("build_pages"), attribute)
        else:
            spec = importlib.util.spec_from_file_location(
                f"forma_docs_nav_{re.sub(r'[^0-9a-zA-Z_]', '_', version['id'])}",
                DOCS / module_part,
            )
            if spec is None or spec.loader is None:
                raise SystemExit(f"validate_docs: не удалось загрузить реестр {registry}")
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            nav = getattr(module, attribute)
        contexts.append(
            VersionContext(
                entry=version,
                artifacts_dir=artifacts_dir,
                fragments_dir=fragments_dir,
                source_root=(REPO_ROOT if version["source_root"] == "." else DOCS / version["source_root"]).resolve(),
                nav=nav,
            )
        )
    return contexts


def public_function_declarations(headers_dir: Path) -> dict[str, str]:
    """Ограниченный extractor: API macros и inline functions, без C AST."""
    declarations: dict[str, str] = {}
    pattern = re.compile(
        r"^(?:FORMA_API\s+|static\s+inline\s+)(?P<signature>[^;{]+?\b"
        r"(?P<name>forma_[A-Za-z0-9_]+)\s*\([^;{]*?\))\s*(?:;|\{)",
        re.MULTILINE | re.DOTALL,
    )
    for header in sorted(headers_dir.glob("*.h")):
        source = header.read_text(encoding="utf-8")
        for match in pattern.finditer(source):
            name = match.group("name")
            signature = normalize_c(match.group("signature"))
            if name in declarations and declarations[name] != signature:
                raise RuntimeError(f"Конфликт деклараций {name}")
            declarations[name] = signature
    return declarations


def public_type_names(headers_dir: Path) -> set[str]:
    names: set[str] = set()
    for header in headers_dir.glob("*.h"):
        source = header.read_text(encoding="utf-8")
        names.update(re.findall(r"}\s*(Forma[A-Za-z0-9_]+)\s*;", source))
        names.update(re.findall(r"typedef\s+void\s*\(\*(Forma[A-Za-z0-9_]+)\)", source))
        names.update(re.findall(r"typedef\s+struct\s+(Forma[A-Za-z0-9_]+)\s+\1\s*;", source))
    return names


def public_macro_names(headers_dir: Path) -> set[str]:
    names: set[str] = set()
    pattern = re.compile(
        r"^#define\s+((?:forma_[a-z0-9_]+)|FORMA_COUNT_OF|FORMA_SPINNER_NO_SELECTION)\b",
        re.MULTILINE,
    )
    for header in headers_dir.glob("*.h"):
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


def parse_version_documents(ctx: VersionContext, report: CheckReport) -> dict[Path, DocumentParser]:
    documents: dict[Path, DocumentParser] = {}
    for page in sorted(ctx.artifacts_dir.glob("*.html")):
        parser = DocumentParser()
        parser.feed(page.read_text(encoding="utf-8"))
        documents[page.resolve()] = parser
        duplicates = [key for key, count in Counter(parser.ids).items() if count > 1]
        if duplicates:
            report.error("HTML ids", f"{ctx.id}/{page.name}: {', '.join(duplicates)}")
    if not any(error.startswith("HTML ids") for error in report.errors):
        report.passed.append(f"HTML ids [{ctx.id}]: проверено {len(documents)} страниц, дубликатов нет")
    return documents


def check_nav(ctx: VersionContext, report: CheckReport) -> None:
    """Реестр NAV версии обязан покрывать все фрагменты, артефакты и сайдбар."""
    nav = ctx.nav
    nav_files = {entry[0] for group in nav for entry in group[1]}
    failures_before = len(report.errors)
    fragment_files = {path.name for path in ctx.fragments_dir.glob("*.html")}
    for orphan in sorted(fragment_files - nav_files):
        report.error("Navigation", f"{ctx.id}: фрагмент {orphan} отсутствует в NAV (сирота)")
    for missing in sorted(nav_files - fragment_files):
        report.error("Navigation", f"{ctx.id}: страница {missing} числится в NAV, но фрагмента нет")
    artifact_files = {path.name for path in ctx.artifacts_dir.glob("*.html")}
    for missing in sorted(nav_files - artifact_files):
        report.error("Navigation", f"{ctx.id}: страница {missing} не сгенерирована в {ctx.artifacts_dir.name}/")
    for stray in sorted(artifact_files - nav_files):
        report.error("Navigation", f"{ctx.id}: лишний артефакт {stray} вне NAV")
    index_text = (ctx.artifacts_dir / "index.html").read_text(encoding="utf-8")
    sidebar_match = re.search(r'<aside[^>]*id="sidebar".*?</aside>', index_text, re.S)
    if not sidebar_match:
        report.error("Navigation", f"{ctx.id}: в index.html не найден сайдбар <aside id=\"sidebar\">")
        return
    sidebar_links = set(re.findall(r'href="([a-z0-9-]+\.html)"', sidebar_match.group(0)))
    for stray in sorted(sidebar_links - nav_files):
        report.error("Navigation", f"{ctx.id}: сайдбар ссылается на {stray} вне NAV")
    for absent in sorted(nav_files - sidebar_links):
        report.error("Navigation", f"{ctx.id}: страница {absent} отсутствует в сайдбаре")
    if len(report.errors) == failures_before:
        report.passed.append(
            f"Navigation [{ctx.id}]: NAV, фрагменты, артефакты и сайдбар согласованы "
            f"({len(nav_files)} страниц)")


def check_links(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    failures_before = len(report.errors)
    for page, parser in documents.items():
        for value in parser.links + parser.resources:
            resolved = resolve_local(page, value)
            if resolved is None:
                if urlsplit(value).scheme in {"http", "https", "data"}:
                    report.error("Автономность", f"{ctx.id}/{page.name}: внешняя ссылка/ресурс {value}")
                continue
            target, fragment = resolved
            if not target.exists():
                report.error("Локальная ссылка", f"{ctx.id}/{page.name}: отсутствует {value}")
                continue
            if fragment and target.suffix.lower() == ".html":
                parser_for_target = documents.get(target.resolve())
                if parser_for_target is None or fragment not in parser_for_target.ids:
                    report.error("Anchor", f"{ctx.id}/{page.name}: не существует {value}")
    if len(report.errors) == failures_before:
        report.passed.append(f"Локальные ссылки, anchors, ресурсы и автономность [{ctx.id}]")


def check_version_isolation(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    """Страницы версии не ссылаются внутрь чужих версий и в непубликуемые фрагменты."""
    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    other_dirs = {
        DOCS / version["dir"]
        for version in manifest["versions"]
        if version["id"] != ctx.id
    }
    failures_before = len(report.errors)
    for page, parser in documents.items():
        for value in parser.links:
            parsed = urlsplit(value)
            if parsed.scheme:
                continue
            if not parsed.path:
                continue
            target = (page.parent / unquote(parsed.path)).resolve()
            for other in other_dirs:
                if other == target or other in target.parents:
                    report.error("Изоляция версий", f"{ctx.id}/{page.name}: ссылка в чужую версию {value}")
            if (DOCS / "versions") in target.parents:
                report.error("Изоляция версий", f"{ctx.id}/{page.name}: ссылка в непубликуемые фрагменты {value}")
    if len(report.errors) == failures_before:
        report.passed.append(f"Изоляция версий [{ctx.id}]: ссылок в чужие версии и во фрагменты нет")


def api_reference_pages(ctx: VersionContext) -> list[Path]:
    """Справочник API — обзор api.html плюс все модульные страницы api-*.html."""
    pages = [ctx.artifacts_dir / "api.html"]
    pages.extend(sorted(ctx.artifacts_dir.glob("api-*.html")))
    return pages


def api_reference_source(ctx: VersionContext) -> str:
    return "\n".join(page.read_text(encoding="utf-8") for page in api_reference_pages(ctx))


def check_api(ctx: VersionContext, report: CheckReport) -> None:
    declarations = public_function_declarations(ctx.headers_dir)
    pages = api_reference_pages(ctx)
    source = api_reference_source(ctx)
    entry_page: dict[str, str] = {}
    for page in pages:
        for name in re.findall(r'<article class="api-entry" id="(forma_[^"]+)"', page.read_text(encoding="utf-8")):
            entry_page[name] = f"{ctx.id}/{page.name}"
    entries = api_entries(source)
    missing = sorted(set(declarations) - set(entries))
    extra = sorted(set(entries) - set(declarations))
    if missing:
        report.error("API coverage", f"[{ctx.id}] нет entries: " + ", ".join(missing))
    if extra:
        report.error("API coverage", f"[{ctx.id}] лишние entries: " + ", ".join(extra))
    for name in sorted(set(declarations) & set(entries)):
        documented_signature, purpose, labels = entries[name]
        if documented_signature != declarations[name]:
            report.error(
                "API signature",
                f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: '{documented_signature}' != '{declarations[name]}'",
            )
        absent = REQUIRED_API_LABELS - labels
        if absent:
            report.error("API fields", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: нет {', '.join(sorted(absent))}")
        if not purpose or any(pattern in purpose for pattern in EMPTY_PATTERNS):
            report.error("API purpose", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: бессодержательное описание")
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
            report.error("API popup", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: нет информационной кнопки")
        elif button_match.group(1) != expected_popup:
            report.error(
                "API popup",
                f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: aria-controls указывает на {button_match.group(1)}, ожидался {expected_popup}",
            )
        if 'aria-expanded="false"' not in (button_match.group(0) if button_match else ""):
            report.error("API popup", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: нет начального aria-expanded=false")
        popup_match = re.search(
            rf'<div class="api-tech-popup" id="{re.escape(expected_popup)}"[^>]*>(.*?)</div>',
            article,
            re.DOTALL,
        )
        if popup_match is None:
            report.error("API popup", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: нет связанного технического блока")
        else:
            popup_text = re.sub(r"<[^>]+>", " ", popup_match.group(1)).strip()
            if not popup_text:
                report.error("API popup", f"{entry_page.get(name, ctx.id + '/api.html')}#{name}: технический блок пуст")
    documented_text = html.unescape(re.sub(r"<[^>]+>", " ", source))
    missing_types = sorted(name for name in public_type_names(ctx.headers_dir) if name not in documented_text)
    missing_macros = sorted(name for name in public_macro_names(ctx.headers_dir) if name not in documented_text)
    if missing_types:
        report.error("Public types", f"[{ctx.id}] не упомянуты: " + ", ".join(missing_types))
    if missing_macros:
        report.error("Public macros", f"[{ctx.id}] не упомянуты: " + ", ".join(missing_macros))
    popup_ids = re.findall(r'<div class="api-tech-popup" id="([^"]+)"', source)
    duplicate_popups = [key for key, count in Counter(popup_ids).items() if count > 1]
    if duplicate_popups:
        report.error("API popup", f"[{ctx.id}] дублирующиеся id: " + ", ".join(duplicate_popups))
    if len(popup_ids) != len(declarations):
        report.error("API popup", f"[{ctx.id}] popup {len(popup_ids)}, функций {len(declarations)}")
    if not any(error.startswith(("API ", "Public ")) for error in report.errors):
        report.passed.append(
            f"API [{ctx.id}]: {len(entries)}/{len(declarations)} функций, сигнатуры, обязательные поля, "
            f"{len(public_type_names(ctx.headers_dir))} типов, {len(public_macro_names(ctx.headers_dir))} макросов и {len(popup_ids)} popup"
        )


def check_widget_config_tables(ctx: VersionContext, report: CheckReport) -> None:
    """Сверяет таблицы конфигураций виджета с точными именованными typedef из заголовков версии."""
    widgets = (
        "Box", "Float", "Label", "Button", "Input", "Slider",
        "Separator", "Checkbox", "Switch", "Progress", "Spinner", "Image",
        "Recycler",
    )
    failures_before = len(report.errors)
    pages = sorted(path.name for path in ctx.artifacts_dir.glob("*.html"))

    for widget in widgets:
        type_name = f"Forma{widget}Config"
        header_path = ctx.headers_dir / f"forma_{widget.lower()}.h"
        if not header_path.is_file():
            report.error("Widget configs", f"[{ctx.id}] нет заголовка {header_path.name}")
            continue
        header = header_path.read_text(encoding="utf-8")
        # Комментарии внутри typedef — легальный C; парсер полей должен их игнорировать.
        header = re.sub(r"/\*.*?\*/", "", header, flags=re.S)
        end = header.find(f"}} {type_name};")
        start = header.rfind("typedef struct {", 0, end)
        if start < 0 or end < 0:
            report.error("Widget configs", f"[{ctx.id}] не найден точный typedef {type_name}")
            continue
        body = header[start + len("typedef struct {") : end]
        expected = [re.sub(r"\s+", " ", field.strip()) + ";" for field in body.split(";") if field.strip()]

        article_pattern = re.compile(
            rf'<article class="widget-guide" id="widget-{widget.lower()}".*?</article>', re.S
        )
        matches = []
        for page in pages:
            text = (ctx.artifacts_dir / page).read_text(encoding="utf-8")
            matches.extend((page, match.group(0)) for match in article_pattern.finditer(text))
        if len(matches) != 1:
            found = ", ".join(page for page, _ in matches) or "нигде"
            report.error("Widget configs", f"[{ctx.id}] раздел {widget} обязан существовать ровно один раз (сейчас: {found})")
            continue
        table = re.search(r"<tbody>(.*?)</tbody>", matches[0][1], re.S)
        if not table:
            report.error("Widget configs", f"[{ctx.id}] нет таблицы полей {type_name}")
            continue
        actual = [
            re.sub(r"\s+", " ", html.unescape(value).strip())
            for value in re.findall(r"<td><code>(.*?)</code></td>", table.group(1), re.S)
        ]
        if actual != expected:
            report.error("Widget configs", f"[{ctx.id}] поля {type_name} не совпадают с заголовком")

    all_pages = "".join((ctx.artifacts_dir / page).read_text(encoding="utf-8") for page in pages)
    if "/* explicit fields */" in all_pages:
        report.error("Widget examples", f"[{ctx.id}] осталась заглушка /* explicit fields */")
    if len(report.errors) == failures_before:
        report.passed.append(f"Widget configs [{ctx.id}]: 13 таблиц точно совпадают с публичными typedef; заглушек нет")


def check_config_reference(ctx: VersionContext, report: CheckReport) -> None:
    """Не даёт отдельному справочнику конфигураций версии потерять публичное поле."""
    page_path = ctx.artifacts_dir / "configurations.html"
    if not page_path.is_file():
        report.error("Config reference", f"[{ctx.id}] нет страницы configurations.html")
        return
    page = page_path.read_text(encoding="utf-8")
    failures_before = len(report.errors)
    checked = 0
    for header_path in ctx.headers_dir.glob("*.h"):
        header = header_path.read_text(encoding="utf-8")
        for match in re.finditer(r"}\s+(Forma\w+Config)\s*;", header):
            type_name = match.group(1)
            start = header.rfind("typedef struct {", 0, match.start())
            if start < 0:
                report.error("Config reference", f"[{ctx.id}] не найден typedef {type_name}")
                continue
            body = header[start + len("typedef struct {") : match.start()]
            section = re.search(
                rf'<h3[^>]*>{type_name}</h3>(.*?)(?=<h3|<footer)', page, re.S
            )
            if not section:
                report.error("Config reference", f"[{ctx.id}] нет раздела {type_name}")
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
                report.error("Config reference", f"[{ctx.id}] {type_name}: отсутствуют поля {', '.join(missing)}")
            checked += 1
    if len(report.errors) == failures_before:
        report.passed.append(f"Config reference [{ctx.id}]: {checked} публичных Config сверены с заголовками")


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


def check_c_examples(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    gcc = shutil.which("gcc")
    include_dir = ctx.include_dir
    if gcc is None:
        report.skipped.append(f"C syntax [{ctx.id}]: GCC не найден, проверка примеров пропущена")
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
                source = temp_dir / f"{ctx.id}-{page.stem}-{block}.c"
                for attempt in candidates:
                    result = compile_variant(gcc, include_dir, source, attempt)
                    if not result.returncode:
                        break
                checked += 1
                if result.returncode:
                    detail = result.stderr.strip().splitlines()
                    detail = next((line for line in detail if "error" in line), detail[0] if detail else "")
                    report.error("C syntax", f"{ctx.id}/{page.name}, code block {block}: {detail}")
    if len(report.errors) == failures_before:
        report.passed.append(f"C syntax [{ctx.id}]: GCC проверил {checked} фрагментов против заголовков этой версии")


def check_example_identifiers(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    header_text = "\n".join(
        header.read_text(encoding="utf-8") for header in ctx.headers_dir.glob("*.h")
    )
    public_names = set(re.findall(r"\bforma_[A-Za-z0-9_]+\b", header_text))
    code = "\n".join(block for parser in documents.values() for block in parser.code_blocks)
    used = set(re.findall(r"\bforma_[A-Za-z0-9_]+\b", code))
    unknown = sorted(used - public_names)
    if unknown:
        report.error("C identifiers", f"[{ctx.id}] неизвестные public identifiers: " + ", ".join(unknown))
    else:
        report.passed.append(f"C identifiers [{ctx.id}]: неизвестных public identifiers нет")


def check_search_index(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    """Индекс поиска версии не должен отставать от её HTML: ни битых ссылок, ни потерянных карточек."""
    index_path = ctx.artifacts_dir / "search-index.js"
    if not index_path.exists():
        report.error("Search index", f"[{ctx.id}] нет файла search-index.js")
        return
    raw = index_path.read_text(encoding="utf-8")
    payload = raw[raw.index("[") : raw.rindex("]") + 1]
    try:
        entries = json.loads(payload)
    except json.JSONDecodeError as error:
        report.error("Search index", f"[{ctx.id}] не разобран JSON: {error}")
        return

    failures_before = len(report.errors)
    broken = []
    for entry in entries:
        url = entry.get("url", "")
        page_name, _, fragment = url.partition("#")
        target = (ctx.artifacts_dir / page_name).resolve()
        parser = documents.get(target)
        if parser is None:
            broken.append(url + " (нет страницы)")
        elif fragment and fragment not in parser.ids:
            broken.append(url)
    if broken:
        report.error("Search index", f"[{ctx.id}] битые адреса: " + ", ".join(sorted(broken)[:15]))

    api_reference_pages_list = api_reference_pages(ctx)
    api_parsers = [documents[page.resolve()] for page in api_reference_pages_list]
    declared = public_function_declarations(ctx.headers_dir)
    indexed = {entry.get("url", "") for entry in entries}
    missing = sorted(
        name for name in declared
        if not any(f"{page.name}#{name}" in indexed for page in api_reference_pages_list)
    )
    if missing:
        report.error("Search index", f"[{ctx.id}] в индексе нет функций: " + ", ".join(missing[:15]))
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
        report.error("Search index", f"[{ctx.id}] в индексе нет типов/значений: " + ", ".join(missing_types[:15]))
    if len(report.errors) == failures_before:
        report.passed.append(
            f"Search index [{ctx.id}]: {len(entries)} записей актуальны, "
            f"{len(declared)} функций и все якоря типов/значений/полей представлены"
        )


def check_enum_values(ctx: VersionContext, report: CheckReport) -> None:
    """Каждый перечислитель публичного enum версии обязан иметь собственный якорь значения."""
    source = api_reference_source(ctx)
    anchors = set(re.findall(r'id="v-([A-Z0-9_]+)"', source))
    enumerators: set[str] = set()
    for header in sorted(ctx.headers_dir.glob("*.h")):
        text = header.read_text(encoding="utf-8")
        for body in re.findall(r"typedef enum\s*\{(.*?)\}\s*Forma[A-Za-z0-9_]+;", text, re.S):
            for name in re.findall(r"\b([A-Z][A-Z0-9_]{3,})\b", body):
                if name.startswith("FORMA_"):
                    enumerators.add(name)
    missing = sorted(enumerators - anchors)
    if missing:
        report.error("Enum values", f"[{ctx.id}] нет якорей значений: " + ", ".join(missing))
    extra = sorted(anchors - enumerators)
    if extra:
        report.error("Enum values", f"[{ctx.id}] якоря несуществующих значений: " + ", ".join(extra))
    if not missing and not extra:
        report.passed.append(f"Enum values [{ctx.id}]: {len(enumerators)} перечислителей имеют якоря")


def check_stale_wording(ctx: VersionContext, report: CheckReport) -> None:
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
    for page in sorted(ctx.artifacts_dir.glob("*.html")):
        text = re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", page.read_text(encoding="utf-8")))).lower()
        for needle, why in stale:
            if needle in text:
                report.error("Устаревшая формулировка", f"{ctx.id}/{page.name}: «{needle}» — {why}")

    for page in api_reference_pages(ctx):
        page_source = page.read_text(encoding="utf-8")
        for match in re.finditer(r'<article class="api-entry" id="(forma_\w+_create)".*?</article>', page_source, re.S):
            # Единственный create, где конфигурация обязательна: окно без размеров создать нельзя.
            if match.group(1) == "forma_window_create":
                continue
            if "не может быть <code>NULL</code>" in match.group(0):
                report.error(
                    "Устаревшая формулировка",
                    f"{ctx.id}/{page.name}#{match.group(1)}: create-функция принимает нулевую конфигурацию",
                )
    if len(report.errors) == failures_before:
        report.passed.append(f"Устаревшие формулировки [{ctx.id}]: опровергнутых утверждений нет")


def check_source_citations(ctx: VersionContext, report: CheckReport) -> None:
    """Каждая ссылка вида файл.c:строки должна вести к реальному файлу дерева этой версии.

    Поддерживаются: одиночная строка, диапазон ``N-M``, комбинированный список
    ``name.c:321, 350-368`` (каждый член проверяется отдельно) и
    путь-квалифицированная форма ``src/core/window/forma_window.c:96-100``
    (путь обязан существовать относительно корня дерева версии — откат к
    поиску по имени не допускается).
    """
    citation = re.compile(
        r"((?:[A-Za-z0-9_+-]+/)*[A-Za-z0-9_+-]+\.(?:c|h))\s*:\s*"
        r"(\d+(?:\s*-\s*\d+)?(?:\s*,\s*\d+(?:\s*-\s*\d+)?)*)"
    )
    known: dict[str, list[Path]] = {}
    for source in sorted((ctx.source_root / "src").rglob("*")):
        if source.is_file() and source.suffix in {".c", ".h"}:
            known.setdefault(source.name, []).append(source)
    for source in sorted((ctx.source_root / "demos").rglob("*.c")):
        known.setdefault(source.name, []).append(source)
    total = 0
    failures_before = len(report.errors)

    def check_member(where: str, label: str, member: str, lines: int) -> None:
        first, _, second = member.partition("-")
        start = int(first.strip())
        last = int(second.strip()) if second.strip() else start
        if start < 1 or last > lines or last < start:
            report.error(
                "Ссылки на исходники",
                f"{where}: {label}:{member} вне диапазона 1-{lines}",
            )

    for page in sorted(ctx.artifacts_dir.glob("*.html")):
        text = page.read_text(encoding="utf-8")
        plain = re.sub(r"<[^>]+>", " ", text)
        for match in citation.finditer(plain):
            line = plain[: match.start()].count("\n") + 1
            total += 1
            where = f"{ctx.id}/{page.name}:{line}"
            target = match.group(1)
            if "/" in target:
                path = ctx.source_root / target
                if not path.is_file():
                    report.error(
                        "Ссылки на исходники",
                        f"{where}: файла {target} нет по указанному пути "
                        f"в дереве версии {ctx.id}",
                    )
                    continue
            else:
                candidates = known.get(target, [])
                if not candidates:
                    report.error("Ссылки на исходники", f"{where}: файла {target} нет в дереве версии {ctx.id}")
                    continue
                if len(candidates) > 1:
                    paths = ", ".join(str(c.relative_to(ctx.source_root)) for c in candidates)
                    report.error("Ссылки на исходники", f"{where}: {target} неоднозначен ({paths})")
                    continue
                path = candidates[0]
            lines = len(path.read_text(encoding="utf-8", errors="replace").splitlines())
            for member in match.group(2).split(","):
                check_member(where, target, member.strip(), lines)
    if len(report.errors) == failures_before:
        report.passed.append(f"Ссылки на исходники [{ctx.id}]: {total} ссылок ведут на существующие файлы и строки")


def module_files(source_root: Path, roots: tuple[str, ...], singletons: tuple[str, ...]) -> list[Path]:
    files = sorted(path for root in roots for path in (source_root / root).rglob("*.c"))
    files += [source_root / singleton for singleton in singletons]
    return files


def lines_of(files: list[Path]) -> int:
    return sum(len(path.read_text(encoding="utf-8", errors="replace").splitlines()) for path in files)


def fix_inventory_counters(
    page: str, expected: dict[str, int], exported: int, inline: int, ctx: VersionContext
) -> tuple[str, list[str]]:
    """Перезаписывает числовые слоты index.html актуальными значениями версии.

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

    for label, roots, singletons in ctx.module_groups:
        files = module_files(ctx.source_root, roots, singletons)
        shown = f"{len(files)} / {lines_of(files):,}".replace(",", " ")
        replace_unique(
            rf"<tr><td>{re.escape(label)}</td><td>[0-9]+ / [0-9 ]+</td>",
            f"<tr><td>{label}</td><td>{shown}</td>",
            f"модуль «{label}» -> {shown}")

    return result, fixed


def check_inventory(ctx: VersionContext, report: CheckReport, fix: bool = False) -> None:
    """Сверяет публикуемые счётчики версии с её деревом исходников.

    fix=True перед проверкой перезаписывает числовые слоты счётчиков в
    исходнике фрагмента index.html и собранном артефакте (структурные
    расхождения — новые модули, отсутствующие слоты — остаются ошибками).
    """
    source_dirs = tuple(ctx.source_root / directory for directory in ("src/core", "src/rendering", "src/shaders", "src/platform"))
    c_files = sorted(path for directory in source_dirs for path in directory.rglob("*.c"))
    demo = ctx.source_root / "demos" / "basic" / "main.c"
    if demo.is_file():
        c_files.append(demo)
    headers = sorted(ctx.headers_dir.glob("*.h"))
    tests = sorted((ctx.source_root / "tests").glob("*.c"))
    declarations = public_function_declarations(ctx.headers_dir)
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
    page_path = ctx.artifacts_dir / "index.html"
    page = page_path.read_text(encoding="utf-8", newline="")
    failures_before = len(report.errors)
    if fix:
        # Счётчики живут в исходнике фрагмента index.html (из него build_pages
        # пересобирает артефакт при каждой сборке) и в собранном артефакте:
        # правятся оба, иначе следующая сборка затирает правку артефакта.
        fix_targets = [page_path, ctx.fragments_dir / "index.html"]
        for target in fix_targets:
            if not target.is_file():
                continue
            target_text = target.read_text(encoding="utf-8", newline="")
            target_text, fixed_slots = fix_inventory_counters(target_text, expected, exported, inline, ctx)
            if fixed_slots:
                target.write_text(target_text, encoding="utf-8", newline="")
                report.fixed.extend(
                    f"Inventory [{ctx.id}]: {target.relative_to(REPO_ROOT).as_posix()} {item}" for item in fixed_slots
                )
        page = page_path.read_text(encoding="utf-8", newline="")
    for label, value in expected.items():
        shown = f"{value:,}".replace(",", " ")
        pattern = rf"<strong>{re.escape(shown)}</strong>{re.escape(label)}"
        if not re.search(pattern, page):
            report.error("Inventory", f"{ctx.id}/index.html: ожидалось {shown} — {label}")
    split = f"{exported} + {inline}"
    if f"<strong>{split}</strong>exported + inline" not in page:
        report.error("Inventory", f"{ctx.id}/index.html: ожидалось {split} — exported + inline")
    check_inventory_modules(ctx, page, c_files, report)
    if len(report.errors) == failures_before:
        report.passed.append(f"Inventory [{ctx.id}]: счётчики исходников, заголовков, функций и тестов актуальны")


def check_inventory_modules(ctx: VersionContext, page: str, c_files: list[Path], report: CheckReport) -> None:
    """Таблица модулей на index.html обязана сходиться с деревом исходников версии."""
    counted: set[Path] = set()
    for label, roots, singletons in ctx.module_groups:
        files = module_files(ctx.source_root, roots, singletons)
        counted.update(files)
        shown = f"{len(files)} / {lines_of(files):,}".replace(",", " ")
        if f"<td>{shown}</td>" not in page:
            report.error("Inventory", f"{ctx.id}/index.html: строка модуля «{label}» ожидалась как «{shown}»")
    missing = sorted(path.relative_to(ctx.source_root).as_posix() for path in set(c_files) - counted)
    if missing:
        report.error("Inventory", f"[{ctx.id}] инвентарь модулей не покрывает файлы: " + ", ".join(missing))


def check_asset_links(ctx: VersionContext, documents: dict[Path, DocumentParser], report: CheckReport) -> None:
    """Все локальные stylesheet/script ссылки страниц версии обязаны указывать на существующие файлы."""
    failures_before = len(report.errors)
    checked = 0
    for page in sorted(ctx.artifacts_dir.glob("*.html")):
        text = page.read_text(encoding="utf-8")
        for url in re.findall(r'<link rel="stylesheet" href="([^"]+)"', text):
            checked += 1
            if url.startswith("http") or url.startswith("//"):
                continue
            if not (ctx.artifacts_dir / url.split("?")[0]).resolve().is_file():
                report.error("Asset links", f"{ctx.id}/{page.name}: stylesheet {url} не найден")
        for url in re.findall(r'<script src="([^"]+)"></script>', text):
            checked += 1
            if url.startswith("http") or url.startswith("//"):
                continue
            if not (ctx.artifacts_dir / url.split("?")[0]).resolve().is_file():
                report.error("Asset links", f"{ctx.id}/{page.name}: script {url} не найден")
    if len(report.errors) == failures_before:
        report.passed.append(f"Asset links [{ctx.id}]: {checked} локальных ссылок на ассеты разрешаются")


def check_javascript(report: CheckReport) -> None:
    node = shutil.which("node")
    if node is None:
        report.skipped.append("JavaScript syntax: Node.js не найден")
        return
    failures_before = len(report.errors)
    scripts = sorted(DOCS.glob("*.js"))
    scripts.extend(sorted((DOCS / "shared" / "js").glob("*.js")))
    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    for version in manifest["versions"]:
        scripts.extend(sorted((DOCS / version["dir"]).glob("*.js")))
    for script in scripts:
        result = subprocess.run(
            [node, "--check", str(script)], capture_output=True, text=True, check=False
        )
        if result.returncode:
            report.error("JavaScript syntax", f"{script.relative_to(REPO_ROOT).as_posix()}: {result.stderr.strip()}")
    if len(report.errors) == failures_before:
        report.passed.append(f"JavaScript syntax: {len(scripts)} файлов")


def check_versioning(contexts: list[VersionContext], report: CheckReport) -> None:
    """Консистентность версионирования: манифест, каркас страниц, versions-data.js, stub."""
    failures_before = len(report.errors)
    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    ids = [version["id"] for version in manifest["versions"]]

    for ctx in contexts:
        for page in sorted(ctx.artifacts_dir.glob("*.html")):
            text = page.read_text(encoding="utf-8")
            version_match = re.search(r'<body[^>]*data-version="([^"]+)"', text)
            if not version_match or version_match.group(1) != ctx.id:
                report.error("Versioning", f"{ctx.id}/{page.name}: body data-version отсутствует или неверен")
                continue
            select_match = re.search(
                r'<select class="version-select" id="version-select"[^>]*>(.*?)</select>', text, re.S
            )
            if not select_match:
                report.error("Versioning", f"{ctx.id}/{page.name}: нет переключателя версий #version-select")
                continue
            options = re.findall(r'<option value="([^"]+)"( selected)?>', select_match.group(1))
            if [value for value, _ in options] != ids:
                report.error("Versioning", f"{ctx.id}/{page.name}: опции переключателя {options} != манифест {ids}")
            selected = [value for value, marker in options if marker]
            if selected != [ctx.id]:
                report.error("Versioning", f"{ctx.id}/{page.name}: выбранная опция {selected} != версия {ctx.id}")
            badge = re.search(r'<span class="version-badge" data-stable="([^"]+)">(.*?)</span>', text)
            if not badge:
                report.error("Versioning", f"{ctx.id}/{page.name}: нет бейджа версии")
            else:
                expected_stable = str(ctx.entry["stable"]).lower()
                if badge.group(1) != expected_stable:
                    report.error("Versioning", f"{ctx.id}/{page.name}: data-stable {badge.group(1)} != {expected_stable}")
                if badge.group(2) != ctx.entry["banner"]:
                    report.error("Versioning", f"{ctx.id}/{page.name}: бейдж «{badge.group(2)}» != манифест «{ctx.entry['banner']}»")

    # versions-data.js: пересобираем ожидаемое содержимое из фрагментов и сверяем.
    data_path = DOCS / "versions-data.js"
    if not data_path.is_file():
        report.error("Versioning", "нет файла versions-data.js")
        return
    raw = data_path.read_text(encoding="utf-8")
    match = re.search(r"window\.FORMA_VERSIONS_DATA = (.*);\s*$", raw, re.S)
    if not match:
        report.error("Versioning", "versions-data.js не содержит window.FORMA_VERSIONS_DATA")
        return
    try:
        data = json.loads(match.group(1))
    except json.JSONDecodeError as error:
        report.error("Versioning", f"versions-data.js не разобран: {error}")
        return
    expected_versions = [
        {"id": ctx.entry["id"], "label": ctx.entry["label"], "dir": ctx.entry["dir"], "stable": ctx.entry["stable"]}
        for ctx in contexts
    ]
    if data.get("versions") != expected_versions:
        report.error("Versioning", "versions-data.js: список версий не совпадает с манифестом")
    if data.get("default") != manifest["default"]:
        report.error("Versioning", "versions-data.js: default не совпадает с манифестом")
    for ctx in contexts:
        expected_pages = sorted(path.name for path in ctx.fragments_dir.glob("*.html"))
        if sorted(data.get("pages", {}).get(ctx.id, [])) != expected_pages:
            report.error("Versioning", f"versions-data.js: список страниц {ctx.id} не совпадает с фрагментами")
        expected_anchors = {
            fragment.name: sorted(re.findall(r'id="([^"]+)"', fragment.read_text(encoding="utf-8")))
            for fragment in sorted(ctx.fragments_dir.glob("*.html"))
        }
        if data.get("anchors", {}).get(ctx.id) != expected_anchors:
            report.error("Versioning", f"versions-data.js: якоря {ctx.id} не совпадают с фрагментами")

    # Корневой stub: ведёт на default-версию.
    stub = DOCS / "index.html"
    if not stub.is_file():
        report.error("Versioning", "нет корневого stub index.html (основной URL /forma/)")
    else:
        default_ctx = next(ctx for ctx in contexts if ctx.id == manifest["default"])
        stub_text = stub.read_text(encoding="utf-8")
        if f'{default_ctx.id}/index.html' not in stub_text:
            report.error("Versioning", f"stub index.html не ссылается на {default_ctx.id}/index.html (default)")
        stub_parser = DocumentParser()
        stub_parser.feed(stub_text)
        for value in stub_parser.links:
            resolved = resolve_local(stub, value)
            if resolved is None:
                if urlsplit(value).scheme in {"http", "https", "data"}:
                    report.error("Автономность", f"index.html: внешняя ссылка {value}")
                continue
            target, _fragment = resolved
            if not target.exists():
                report.error("Локальная ссылка", f"index.html: отсутствует {value}")

    if len(report.errors) == failures_before:
        report.passed.append(
            f"Versioning: манифест, переключатель на {sum(len(list((c.artifacts_dir).glob('*.html'))) for c in contexts)} страницах, "
            "versions-data.js и корневой stub согласованы"
        )


def main() -> int:
    fix = "--fix" in sys.argv[1:]
    report = CheckReport()
    try:
        contexts = load_contexts()
        documents_by_version: list[tuple[VersionContext, dict[Path, DocumentParser]]] = []
        for ctx in contexts:
            documents_by_version.append((ctx, parse_version_documents(ctx, report)))
        check_javascript(report)
        check_versioning(contexts, report)
        for ctx, documents in documents_by_version:
            check_nav(ctx, report)
            check_links(ctx, documents, report)
            check_version_isolation(ctx, documents, report)
            check_api(ctx, report)
            check_widget_config_tables(ctx, report)
            check_config_reference(ctx, report)
            check_asset_links(ctx, documents, report)
            check_inventory(ctx, report, fix=fix)
            check_c_examples(ctx, documents, report)
            check_example_identifiers(ctx, documents, report)
            check_enum_values(ctx, report)
            check_source_citations(ctx, report)
            check_stale_wording(ctx, report)
            check_search_index(ctx, documents, report)
    except Exception as error:  # diagnostic boundary for CI use
        import traceback
        report.error("Validator", f"необработанная ошибка: {error}")
        traceback.print_exc()
    report.show()
    if report.errors:
        print(f"RESULT: FAILED ({len(report.errors)} ошибок)")
        return 1
    print("RESULT: PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
