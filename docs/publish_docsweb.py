#!/usr/bin/env python3
"""Публикационная сборка документации FormaGUI в репозиторий DOCS-Web.

Версионируемая раскладка (docs/versions.json):
    docs/dev/    -> DOCS-Web/forma/dev/     — Development (основная документация)
    docs/1.0.0/  -> DOCS-Web/forma/1.0.0/   — релизная документация
    docs/versions-data.js, docs/versions.json, app.js, highlight.js
                 -> DOCS-Web/forma/<...>
    docs/shared/ -> DOCS-Web/forma/shared/  — копия дизайн-системы внутри forma/
                                              (страницы ссылаются на ../shared/)

Поток: синхронизация дизайн-системы (FormaGUI/docs/shared -> DOCS-Web/shared;
FormaGUI — единственный источник правды) -> автономная сборка docs/ -> валидатор
-> сайт-вариант (--site) во временный каталог -> управляемая публикация в
<DOCS-Web>/forma/ -> проверка целостности.

Основной URL /forma/ открывает версию по умолчанию из versions.json
(manifest["default"]): publish пишет статический index.html-stub с
перенаправлением на <default-dir>/index.html. Серверный редирект не
требуется; требования к необязательному server-side rewrite перечислены в
docs/VERSIONING.md.

Гарантии:
- валидация выполняется ДО любых изменений в DOCS-Web: ошибка сборки или
  валидатора оставляет предыдущую публикацию нетронутой;
- удаляются только файлы из манифеста прошлой публикации (.forma-managed.json);
- посторонние файлы в forma/ не трогаются и не перезаписываются;
- публикация идемпотентна: без изменений контента ни один файл не переписывается;
- после копирования каждый файл сверяется хэшем с источником.

Использование:
    python publish_docsweb.py --to H:/code/Projects/DOCS-Web
    python publish_docsweb.py                # путь берётся из docs/.publish-target
    python publish_docsweb.py --no-sync ...  # без шага синхронизации (офлайн-проверка)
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

INDEX_STUB = """<!doctype html>
<html lang="ru">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>FormaGUI — документация</title>
    <meta http-equiv="refresh" content="0; url={default_dir}/index.html">
    <script>location.replace("{default_dir}/index.html");</script>
    <style>body {{ font-family: system-ui, sans-serif; padding: 2rem; }}</style>
</head>
<body>
    <p>Документация FormaGUI версионируется. Основная документация — {default_label}:
    <a href="{default_dir}/index.html">{default_dir}/index.html</a>.{example} перечень версий — в
    <a href="versions.json">versions.json</a>.</p>
</body>
</html>
"""


def build_index_stub(manifest: dict) -> str:
    """Стаб /forma/: перенаправление на версию по умолчанию из versions.json.

    Версии, их каталоги и default читаются из манифеста — добавление версии
    или смена default не требуют правок publish_docsweb.
    """
    versions = manifest["versions"]
    default = next(v for v in versions if v["id"] == manifest["default"])
    others = [v for v in versions if v["dir"] != default["dir"]]
    example = ""
    if others:
        first = others[0]
        example = (" Релизные версии — в подкаталогах (например, "
                   f"<a href=\"{first['dir']}/index.html\">{first['dir']}/index.html</a>);")
    return INDEX_STUB.format(default_dir=default["dir"], default_label=default["label"],
                             example=example)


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
    следующей публикации. Та же копия кладётся и внутрь forma/shared: страницы
    версий ссылаются на ../shared/ относительно своей версии, поэтому forma/
    самодостаточен как поддерево."""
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


def collect_publish_set(manifest: dict, staging: Path) -> dict[str, Path]:
    """Полный публикуемый набор: артефакты каждой версии + общие ресурсы + stub.

    Возвращает словарь «путь внутри forma/» -> «исходный файл».
    """
    sources: dict[str, Path] = {}
    for version in manifest["versions"]:
        version_dir = staging / version["dir"]
        if not (version_dir / "index.html").is_file():
            fail(f"в сайт-варианте нет {version['id']}/index.html")
        for required in ("search-index.js", "api-anchors.js"):
            if not (version_dir / required).is_file():
                fail(f"в сайт-варианте нет {version['id']}/{required}")
        pages = sorted(version_dir.glob("*.html"))
        if len(pages) < 2:
            fail(f"версия {version['id']} не собралась: {len(pages)} страниц")
        for page in pages:
            sources[f"{version['dir']}/{page.name}"] = page
        for asset in ("search-index.js", "api-anchors.js"):
            sources[f"{version['dir']}/{asset}"] = version_dir / asset
    for name in ("versions-data.js",):
        candidate = staging / name
        if not candidate.is_file():
            fail(f"не найден обязательный артефакт {name}")
        sources[name] = candidate
    for name in ("versions.json", "app.js", "highlight.js"):
        candidate = DOCS / name
        if not candidate.is_file():
            fail(f"не найден обязательный файл {name}")
        sources[name] = candidate
    shared_root = DOCS / "shared"
    for path in sorted(shared_root.rglob("*")):
        if path.is_file():
            sources[f"shared/{path.relative_to(shared_root).as_posix()}"] = path
    sources["index.html"] = None  # stub, генерируется на месте (см. publish)
    return sources


def publish(target: Path, sources: dict[str, Path], index_stub: str) -> None:
    forma = target / "forma"
    forma.mkdir(exist_ok=True)
    manifest_path = forma / MANIFEST_NAME
    old_managed: set[str] = set()
    if manifest_path.is_file():
        old_managed = set(json.loads(manifest_path.read_text(encoding="utf-8")))

    for name in sorted(sources):
        destination = forma / name
        if destination.exists() and name not in old_managed and name != "index.html":
            fail(f"{destination.name} уже существует, но не принадлежит публикации; "
                 f"удалите или переименуйте посторонний файл вручную")

    removals = sorted(old_managed - set(sources))
    for name in removals:
        victim = forma / name
        if victim.is_file():
            victim.unlink()
            print(f"publish_docsweb: удалён управляемый {name}")
            parent = victim.parent
            while parent != forma and not any(parent.iterdir()):
                parent.rmdir()
                parent = parent.parent
        elif victim.is_dir():
            shutil.rmtree(victim)
            print(f"publish_docsweb: удалён управляемый каталог {name}/")

    changed, unchanged = 0, 0
    for name, source in sorted(sources.items()):
        destination = forma / name
        if name == "index.html":
            if destination.is_file() and destination.read_text(encoding="utf-8") == index_stub:
                unchanged += 1
                continue
            destination.write_text(index_stub, encoding="utf-8", newline="\n")
            changed += 1
            continue
        if copy_if_changed(source, destination):
            changed += 1
        else:
            unchanged += 1

    manifest = json.dumps(sorted(sources), indent=1) + "\n"
    if not manifest_path.is_file() or manifest_path.read_text(encoding="utf-8") != manifest:
        manifest_path.write_text(manifest, encoding="utf-8", newline="\n")

    mismatches = []
    for name, source in sorted(sources.items()):
        published = forma / name
        if not published.is_file():
            mismatches.append(name)
        elif name == "index.html":
            if published.read_text(encoding="utf-8") != index_stub:
                mismatches.append(name)
        elif sha256(published) != sha256(source):
            mismatches.append(name)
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

    manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    run_step("автономная сборка docs/", [sys.executable, "build_pages.py"])
    run_step("пересборка поисковых индексов", [sys.executable, "build_search_index.py"])
    run_step("валидатор документации", [sys.executable, "validate_docs.py"])

    with tempfile.TemporaryDirectory(prefix="formagui-publish-") as tmp:
        staging = Path(tmp) / "site"
        run_step("сборка сайт-варианта (--site)",
                 [sys.executable, "build_pages.py", "--site", "--out", str(staging)])
        sources = collect_publish_set(manifest, staging)
        publish(target, sources, build_index_stub(manifest))

    print("publish_docsweb: публикация завершена успешно")
    return 0


if __name__ == "__main__":
    sys.exit(main())
