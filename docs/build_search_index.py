#!/usr/bin/env python3
"""Собирает офлайн-индекс поиска из актуального статического HTML каждой версии.

Версии и каталоги артефактов берутся из docs/versions.json: индекс версии
строится только из её собственных страниц, поэтому поиск Development не
возвращает API релиза и наоборот.
"""

from __future__ import annotations

import html
import json
import re
from pathlib import Path


DOCS = Path(__file__).resolve().parent


def plain_text(fragment: str) -> str:
    fragment = re.sub(r"<(script|style)\b.*?</\1>", " ", fragment, flags=re.I | re.S)
    fragment = re.sub(r"<[^>]+>", " ", fragment)
    return re.sub(r"\s+", " ", html.unescape(fragment)).strip()


def add_entry(entries, seen, title, text, kind, url):
    if not title or url in seen:
        return
    seen.add(url)
    entries.append({"title": title, "text": text, "kind": kind, "url": url})


def build_index_from_pages(pages: dict[str, str]) -> list[dict[str, str]]:
    """Индекс из готовых HTML-страниц: {имя страницы: содержимое}.

    Используется и standalone-сборкой (страницы читаются с диска), и
    build_pages.py, который дайджестирует индекс в памяти до записи
    (кэш-инвалидация по содержимому).
    """
    entries: list[dict[str, str]] = []
    seen: set[str] = set()

    for name in sorted(pages):
        source = pages[name]

        for match in re.finditer(
            r'<article class="api-entry" id="([^"]+)".*?</article>', source, re.S
        ):
            function_name = match.group(1)
            add_entry(
                entries,
                seen,
                function_name,
                plain_text(match.group(0)),
                "API",
                f"{name}#{function_name}",
            )

        for match in re.finditer(
            r'<article class="widget-guide" id="([^"]+)".*?</article>', source, re.S
        ):
            article = match.group(0)
            title_match = re.search(r"<h3[^>]*>(.*?)</h3>", article, re.S)
            title = plain_text(title_match.group(1)) if title_match else match.group(1)
            add_entry(
                entries,
                seen,
                title,
                plain_text(article),
                "Виджет",
                f"{name}#{match.group(1)}",
            )

        for match in re.finditer(
            r'<article class="type-entry" id="([^"]+)".*?</article>', source, re.S
        ):
            anchor = match.group(1)
            title_match = re.search(r"<h4[^>]*>(.*?)</h4>", match.group(0), re.S)
            title = plain_text(title_match.group(1)) if title_match else anchor
            add_entry(
                entries,
                seen,
                title,
                plain_text(match.group(0)),
                "Тип",
                f"{name}#{anchor}",
            )

        # Якоря отдельных значений перечислений, констант и полей конфигураций.
        for match in re.finditer(
            r'<(?:dt|code|span)\s+id="(cf-[A-Za-z0-9_-]+|v-[A-Z0-9_]+|c-[A-Za-z0-9_]+)"[^>]*>(.*?)</(?:dt|code|span)>',
            source,
            re.S,
        ):
            anchor, fragment = match.group(1), match.group(2)
            title = plain_text(fragment) or anchor
            kind = (
                "Значение enum"
                if anchor.startswith("v-")
                else "Константа"
                if anchor.startswith("c-")
                else "Поле конфигурации"
            )
            context = plain_text(source[match.end() : match.end() + 400])
            add_entry(entries, seen, title, context, kind, f"{name}#{anchor}")

        for match in re.finditer(r"<h([23])\b([^>]*)>(.*?)</h\1>", source, re.S):
            id_match = re.search(r'\bid="([^"]+)"', match.group(2))
            if not id_match:
                continue
            title = plain_text(match.group(3))
            add_entry(
                entries,
                seen,
                title,
                title,
                "Раздел",
                f"{name}#{id_match.group(1)}",
            )

    return entries


def build_index(version_dir: Path) -> list[dict[str, str]]:
    return build_index_from_pages(
        {page.name: page.read_text(encoding="utf-8")
         for page in sorted(version_dir.glob("*.html"))}
    )


def search_index_js(entries: list[dict[str, str]]) -> str:
    return "window.FORMA_SEARCH_INDEX = " + json.dumps(
        entries, ensure_ascii=False, indent=2
    ) + ";\n"


def main() -> None:
    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    for version in manifest["versions"]:
        version_dir = DOCS / version["dir"]
        if not version_dir.is_dir():
            raise SystemExit(f"build_search_index: нет каталога артефактов {version_dir}")
        entries = build_index(version_dir)
        (version_dir / "search-index.js").write_text(
            search_index_js(entries), encoding="utf-8", newline="\n")
        print(f"{version['id']}: записано элементов поиска: {len(entries)}")


if __name__ == "__main__":
    main()
