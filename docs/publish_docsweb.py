#!/usr/bin/env python3
"""Публикационная сборка документации FormaGUI в репозиторий DOCS-Web.

Поток: синхронизация дизайн-системы (FormaGUI/docs/shared -> DOCS-Web/shared;
FormaGUI — единственный источник правды, ручные правки DOCS-Web/shared
перезаписываются) -> автономная сборка docs/ -> валидатор -> сайт-вариант
(--site) во временный каталог -> управляемая публикация в <DOCS-Web>/forma/
-> проверка целостности.

Использование:
    python publish_docsweb.py --to H:/code/Projects/DOCS-Web
    python publish_docsweb.py                # путь берётся из docs/.publish-target
    python publish_docsweb.py --no-sync ...  # без шага синхронизации (офлайн-проверка)

Гарантии:
- валидация выполняется ДО любых изменений в DOCS-Web: ошибка сборки или
  валидатора оставляет предыдущую публикацию нетронутой;
- удаляются только файлы из манифеста прошлой публикации (.forma-managed.json);
- посторонние файлы в forma/ не трогаются и не перезаписываются;
- публикация идемпотентна: без изменений контента ни один файл не переписывается;
- после копирования каждый файл сверяется хэшем с источником.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

DOCS = Path(__file__).resolve().parent
MANIFEST_NAME = ".forma-managed.json"
RUNTIME_ASSETS = ("search-index.js", "app.js", "highlight.js")


def fail(message: str):
    print(f"publish_docsweb: ОШИБКА: {message}")
    raise SystemExit(1)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def copy_if_changed(source: Path, destination: Path) -> bool:
    if destination.is_file() and destination.read_bytes() == source.read_bytes():
        return False
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)
    return True


def resolve_target(explicit: str | None) -> Path:
    if explicit:
        target = Path(explicit).resolve()
    else:
        marker = DOCS / ".publish-target"
        if not marker.is_file():
            fail("не задан целевой репозиторий: укажите --to PATH или создайте "
                 f"docs/.publish-target с путём к DOCS-Web")
        target = Path(marker.read_text(encoding="utf-8").strip()).resolve()
    if not (target / "shared" / "css" / "site.css").is_file():
        fail(f"{target} не похож на репозиторий DOCS-Web: не найден shared/css/site.css")
    return target


def sync_shared(target: Path) -> int:
    """Направление FormaGUI -> DOCS-Web: docs/shared — источник дизайн-системы.

    Единая реализация интерфейса живёт в FormaGUI (см. docs/build_pages.py и
    shared/js/theme.js): генератор каркаса и клиент поставляются вместе с CSS.
    DOCS-Web/shared — публикуемая копия для портала; правки там живут до
    следующей публикации."""
    source_root = DOCS / "shared"
    local_root = target / "shared"
    source_files = sorted(
        path.relative_to(source_root).as_posix()
        for path in source_root.rglob("*") if path.is_file()
    )
    if not source_files:
        fail(f"в {source_root} нет файлов дизайн-системы")
    local_root.mkdir(exist_ok=True)
    changed = 0
    for relative in source_files:
        if copy_if_changed(source_root / relative, local_root / relative):
            changed += 1
            print(f"publish_docsweb: sync shared/{relative}")
    stale = sorted(
        path.relative_to(local_root).as_posix()
        for path in local_root.rglob("*") if path.is_file()
        and path.relative_to(local_root).as_posix() not in source_files
    )
    for relative in stale:
        (local_root / relative).unlink()
        print(f"publish_docsweb: sync удалила устаревший shared/{relative}")
    return changed


def run_step(title: str, command: list[str]) -> None:
    print(f"publish_docsweb: {title}")
    result = subprocess.run(command, cwd=DOCS, check=False)
    if result.returncode:
        fail(f"шаг «{title}» завершился с кодом {result.returncode}; "
             f"публикация прервана, предыдущая версия в DOCS-Web не тронута")


def collect_publish_set(staging: Path) -> dict[str, Path]:
    pages = sorted(staging.glob("*.html"))
    if len(pages) != 42:
        fail(f"в сайт-варианте {len(pages)} страниц вместо 42")
    sources: dict[str, Path] = {page.name: page for page in pages}
    for name in ("api-anchors.js", *RUNTIME_ASSETS):
        candidate = staging / name if (staging / name).is_file() else DOCS / name
        if not candidate.is_file():
            fail(f"не найден обязательный артефакт {name}")
        sources[name] = candidate
    return sources


def publish(target: Path, sources: dict[str, Path]) -> None:
    forma = target / "forma"
    forma.mkdir(exist_ok=True)
    manifest_path = forma / MANIFEST_NAME
    old_managed: set[str] = set()
    if manifest_path.is_file():
        old_managed = set(json.loads(manifest_path.read_text(encoding="utf-8")))

    for name in sorted(sources):
        destination = forma / name
        if destination.exists() and name not in old_managed:
            fail(f"{destination.name} уже существует, но не принадлежит публикации; "
                 f"удалите или переименуйте посторонний файл вручную")

    removals = sorted(old_managed - set(sources))
    for name in removals:
        victim = forma / name
        if victim.is_file():
            victim.unlink()
            print(f"publish_docsweb: удалён управляемый {name}")

    changed, unchanged = 0, 0
    for name, source in sorted(sources.items()):
        if copy_if_changed(source, forma / name):
            changed += 1
        else:
            unchanged += 1

    manifest = json.dumps(sorted(sources), indent=1) + "\n"
    if not manifest_path.is_file() or manifest_path.read_text(encoding="utf-8") != manifest:
        manifest_path.write_text(manifest, encoding="utf-8", newline="\n")

    mismatches = [
        name for name, source in sorted(sources.items())
        if sha256(forma / name) != sha256(source)
    ]
    if mismatches:
        fail("проверка целостности не пройдена: " + ", ".join(mismatches))
    print(f"publish_docsweb: опубликовано {len(sources)} файлов в {forma} "
          f"(изменено {changed}, без изменений {unchanged}, удалено {len(removals)})")


def main() -> int:
    parser = argparse.ArgumentParser(description="Публикация документации FormaGUI в DOCS-Web")
    parser.add_argument("--to", help="путь к репозиторию DOCS-Web")
    parser.add_argument("--no-sync", action="store_true",
                        help="пропустить синхронизацию дизайн-системы (офлайн-режим)")
    options = parser.parse_args()
    target = resolve_target(options.to)

    if options.no_sync:
        print("publish_docsweb: синхронизация shared пропущена (--no-sync)")
    else:
        changed = sync_shared(target)
        print(f"publish_docsweb: дизайн-система синхронизирована "
              f"({changed} файл(ов) обновлено)")

    run_step("автономная сборка docs/", [sys.executable, "build_pages.py"])
    run_step("пересборка поискового индекса", [sys.executable, "build_search_index.py"])
    run_step("валидатор документации", [sys.executable, "validate_docs.py"])

    with tempfile.TemporaryDirectory(prefix="formagui-publish-") as tmp:
        staging = Path(tmp) / "site"
        run_step("сборка сайт-варианта (--site)",
                 [sys.executable, "build_pages.py", "--site", "--out", str(staging)])
        sources = collect_publish_set(staging)
        publish(target, sources)

    print("publish_docsweb: публикация завершена успешно")
    return 0


if __name__ == "__main__":
    sys.exit(main())
