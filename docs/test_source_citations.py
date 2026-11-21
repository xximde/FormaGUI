#!/usr/bin/env python3
"""Негативные и позитивные тесты check_source_citations из validate_docs.py.

Строит синтетическое дерево исходников и страницы артефактов, прогоняет
проверку и требует конкретную ошибку для каждого основного класса
некорректных ссылок: отсутствующий файл, неоднозначное имя, выход за
конец файла (начало и конец диапазона), инвертированный диапазон, битый
член комбинированного списка, неверный путь-квалификатор и изоляция
версий (файл есть в одном дереве, отсутствует в другом).

Запуск: python docs/test_source_citations.py  (из любого каталога)
"""

from __future__ import annotations

import sys
import tempfile
from pathlib import Path

DOCS = Path(__file__).resolve().parent
sys.path.insert(0, str(DOCS))

from validate_docs import CheckReport, VersionContext, check_source_citations


def make_context(entry_id: str, artifacts_dir: Path, source_root: Path) -> VersionContext:
    return VersionContext(
        entry={"id": entry_id},
        artifacts_dir=artifacts_dir,
        fragments_dir=artifacts_dir,
        source_root=source_root,
        nav=None,
    )


def write_page(artifacts_dir: Path, name: str, citations: list[str]) -> None:
    body = "".join(f"<p><code>{c}</code></p>\n" for c in citations)
    (artifacts_dir / name).write_text(
        f"<!doctype html><html><body>\n{body}</body></html>\n", encoding="utf-8"
    )


def build_source_tree(root: Path, with_beta: bool = True) -> None:
    alpha = root / "src" / "one" / "forma_alpha.c"
    alpha.parent.mkdir(parents=True)
    alpha.write_text("\n".join(f"int alpha_{i}(void) {{ return {i}; }}" for i in range(30)) + "\n", encoding="utf-8")
    if with_beta:
        beta = root / "src" / "one" / "forma_beta.c"
        beta.write_text("\n".join(f"int beta_{i}(void) {{ return {i}; }}" for i in range(10)) + "\n", encoding="utf-8")
    second = root / "src" / "two" / "forma_alpha.c"
    second.parent.mkdir(parents=True)
    second.write_text("int two_alpha(void) { return 0; }\n", encoding="utf-8")


CASES: list[tuple[str, str]] = [
    # (цитата, обязательная подстрока ошибки)
    ("forma_ghost.c:1", "файла forma_ghost.c нет в дереве"),
    ("forma_alpha.c:1", "неоднозначен"),
    ("forma_beta.c:99", "forma_beta.c:99 вне диапазона 1-10"),
    ("forma_beta.c:1-99", "forma_beta.c:1-99 вне диапазона 1-10"),
    ("forma_beta.c:8-3", "forma_beta.c:8-3 вне диапазона 1-10"),
    ("forma_beta.c:1-5, 999-1002", "forma_beta.c:999-1002 вне диапазона 1-10"),
    ("src/nowhere/forma_beta.c:1", "файла src/nowhere/forma_beta.c нет по указанному пути"),
]

GOOD_CASES = [
    "forma_beta.c:5",
    "forma_beta.c:1-3, 7, 9-10",
    "src/one/forma_beta.c:1-2",
    "src/one/forma_alpha.c:10-12",
]


def expect(condition: bool, message: str) -> None:
    if not condition:
        print(f"ОШИБКА: {message}")
        raise SystemExit(1)


with tempfile.TemporaryDirectory(prefix="formagui-cites-") as tmp:
    base = Path(tmp)

    root = base / "tree"
    build_source_tree(root)
    pages = base / "pages"
    pages.mkdir()
    write_page(pages, "bad.html", [c for c, _ in CASES])
    report = CheckReport()
    check_source_citations(make_context("t", pages, root), report)
    expect(len(report.errors) == len(CASES),
           f"ожидались {len(CASES)} ошибки, получено {len(report.errors)}: {report.errors}")
    for citation, marker in CASES:
        expect(any(marker in e for e in report.errors),
               f"нет ошибки «{marker}» для {citation}: {report.errors}")
    expect(not report.passed, "битые ссылки не должны давать PASSED")
    expect(all(e.startswith("Ссылки на исходники: t/bad.html:") for e in report.errors),
           f"ошибка без страницы/строки: {report.errors}")
    print("PASSED: негативные классы ошибок (7)")

    good_pages = base / "good"
    good_pages.mkdir()
    write_page(good_pages, "ok.html", GOOD_CASES)
    report = CheckReport()
    check_source_citations(make_context("t", good_pages, root), report)
    expect(not report.errors, f"корректные ссылки дали ошибки: {report.errors}")
    expect(report.passed and "4 ссылок" in report.passed[0], f"нет PASSED-строки: {report.passed}")
    print("PASSED: позитивные случаи (4), включая комбинированный список и путь")

    iso_root = base / "iso"
    build_source_tree(iso_root, with_beta=False)
    iso_pages = base / "iso-pages"
    iso_pages.mkdir()
    write_page(iso_pages, "same.html", ["forma_beta.c:5", "src/one/forma_alpha.c:10"])
    report = CheckReport()
    check_source_citations(make_context("iso", iso_pages, iso_root), report)
    expect(len(report.errors) == 1 and "файла forma_beta.c нет в дереве версии iso" in report.errors[0],
           f"изоляция версий не сработала: {report.errors}")
    print("PASSED: изоляция версий (файл есть в dev-дереве, отсутствует в снимке)")

print("test_source_citations: все проверки пройдены")
