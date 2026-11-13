#!/usr/bin/env python3
"""Собирает офлайн-индекс поиска из актуального статического HTML."""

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


def build_index() -> list[dict[str, str]]:
    entries: list[dict[str, str]] = []
    seen: set[str] = set()

    for page in sorted(DOCS.glob("*.html")):
        source = page.read_text(encoding="utf-8")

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
                f"{page.name}#{function_name}",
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
                f"{page.name}#{match.group(1)}",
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
                f"{page.name}#{anchor}",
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
            add_entry(entries, seen, title, context, kind, f"{page.name}#{anchor}")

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
                f"{page.name}#{id_match.group(1)}",
            )

    return entries


def main() -> None:
    entries = build_index()
    output = "window.FORMA_SEARCH_INDEX = " + json.dumps(
        entries, ensure_ascii=False, indent=2
    ) + ";\n"
    (DOCS / "search-index.js").write_text(output, encoding="utf-8", newline="\n")
    print(f"Записано элементов поиска: {len(entries)}")


if __name__ == "__main__":
    main()
