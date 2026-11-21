#!/usr/bin/env python3
"""Тест динамичности publish_docsweb: добавление версии без правок скрипта.

Воспроизводит сценариев §1: в манифест (копия versions.json) добавляется
третья версия 0.9.0, собирается синтетический staging, и publish_docsweb
(collect_publish_set + publish) обязаны опубликовать её без каких-либо
изменений логики публикации. Дополнительно проверяются:

- stub index.html перенаправляет на версию по умолчанию из манифеста;
  смена default меняет только манифест, не скрипт;
- повторная публикация идемпотентна (ни один файл не переписывается);
- посторонний файл в forma/ не трогается и не удаляется;
- коллизия «существующий файл по пути публикации, но вне управления»
  прерывает публикацию с ошибкой (защита от перезаписи чужого файла);
- удаление версии из манифеста удаляет только её управляемые файлы.

Публикация выполняется во временный каталог, похожий на DOCS-Web
(маркер shared/css/site.css); реальный DOCS-Web не используется.

Запуск: python docs/test_publish_docsweb.py  (из любого каталога)
"""

from __future__ import annotations

import copy
import hashlib
import json
import shutil
import sys
import tempfile
from pathlib import Path

DOCS = Path(__file__).resolve().parent
sys.path.insert(0, str(DOCS))

import publish_docsweb as pw


def fail(message: str):
    print(f"ОШИБКА: {message}")
    raise SystemExit(1)


def expect(condition: bool, message: str) -> None:
    if not condition:
        fail(message)


def build_staging(staging: Path, version_dirs: list[str]) -> None:
    for d in version_dirs:
        vdir = staging / d
        vdir.mkdir(parents=True)
        (vdir / "index.html").write_text(f"<html>{d}</html>\n", encoding="utf-8")
        (vdir / "guide.html").write_text(f"<html>{d} guide</html>\n", encoding="utf-8")
        (vdir / "search-index.js").write_text(f"window.X = '{d}';\n", encoding="utf-8")
        (vdir / "api-anchors.js").write_text(f"window.Y = '{d}';\n", encoding="utf-8")
    (staging / "versions-data.js").write_text("window.FORMA_VERSIONS_DATA = {};\n", encoding="utf-8")


def make_manifest(base: dict, extra_version: dict | None = None) -> dict:
    manifest = copy.deepcopy(base)
    if extra_version:
        manifest["versions"].append(extra_version)
    return manifest


def hash_tree(root: Path) -> dict[str, str]:
    return {
        p.relative_to(root).as_posix().replace("\\", "/"): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in sorted(root.rglob("*")) if p.is_file()
    }


NEW_VERSION = {
    "id": "0.9.0", "dir": "0.9.0", "label": "v0.9.0",
    "banner": "FormaGUI v0.9.0 — Stable", "stable": True,
    "fragments": "versions/1.0.0/pages", "registry": "versions/1.0.0/nav.py:NAV",
    "source_root": "versions/1.0.0/reference", "module_groups": [],
}


def main() -> None:
    base_manifest = json.loads((DOCS / "versions.json").read_text(encoding="utf-8"))
    real_version_dirs = [v["dir"] for v in base_manifest["versions"]]

    with tempfile.TemporaryDirectory(prefix="formagui-publish-") as tmp:
        tmp_path = Path(tmp)
        staging = tmp_path / "site"
        build_staging(staging, real_version_dirs + [NEW_VERSION["dir"]])

        manifest = make_manifest(base_manifest, NEW_VERSION)
        sources = pw.collect_publish_set(manifest, staging)
        for suffix in ("index.html", "guide.html", "search-index.js", "api-anchors.js"):
            expect(f"{NEW_VERSION['dir']}/{suffix}" in sources,
                   f"новая версия отсутствует в публикуемом наборе: {NEW_VERSION['dir']}/{suffix}")
        print("PASSED: collect_publish_set подхватывает новую версию из манифеста")

        target = tmp_path / "web"
        (target / "shared" / "css").mkdir(parents=True)
        (target / "shared" / "css" / "site.css").write_text("/* css */\n", encoding="utf-8")

        stub = pw.build_index_stub(manifest)
        expect('url=dev/index.html' in stub and 'location.replace("dev/index.html")' in stub,
               f"stub не перенаправляет на default из манифеста: {stub}")
        pw.publish(target, sources, stub)
        forma = target / "forma"
        expect((forma / NEW_VERSION["dir"] / "index.html").is_file(),
               "новая версия не опубликована")
        expect((forma / "index.html").read_text(encoding="utf-8") == stub,
               "stub /forma/ не соответствует версии по умолчанию")
        managed = set(json.loads((forma / pw.MANIFEST_NAME).read_text(encoding="utf-8")))
        expect(f"{NEW_VERSION['dir']}/index.html" in managed,
               "файлы новой версии не внесены в .forma-managed.json")
        print("PASSED: публикация добавленной версии без изменения скрипта")

        before = hash_tree(forma)
        pw.publish(target, sources, stub)
        expect(hash_tree(forma) == before, "повторная публикация переписала файлы")
        print("PASSED: идемпотентность повторной публикации")

        (forma / "keepme.txt").write_text("посторонний файл\n", encoding="utf-8")
        pw.publish(target, sources, stub)
        expect((forma / "keepme.txt").read_text(encoding="utf-8") == "посторонний файл\n",
               "посторонний файл был изменён или удалён")
        expect("keepme.txt" not in set(json.loads((forma / pw.MANIFEST_NAME).read_text(encoding="utf-8"))),
               "посторонний файл попал в управляемый манифест")
        del before
        print("PASSED: посторонние файлы не трогаются")

        fresh = tmp_path / "web2"
        (fresh / "shared" / "css").mkdir(parents=True)
        (fresh / "shared" / "css" / "site.css").write_text("/* css */\n", encoding="utf-8")
        (fresh / "forma").mkdir()
        (fresh / "forma" / "app.js").write_text("чужой файл\n", encoding="utf-8")
        try:
            pw.publish(fresh, sources, stub)
            fail("коллизия с неуправляемым файлом не прервала публикацию")
        except SystemExit:
            pass
        expect((fresh / "forma" / "app.js").read_text(encoding="utf-8") == "чужой файл\n",
               "чужой файл был перезаписан")
        print("PASSED: коллизия с неуправляемым файлом прерывает публикацию")

        flipped = make_manifest(base_manifest, NEW_VERSION)
        flipped["default"] = NEW_VERSION["id"]
        pw.publish(target, sources, pw.build_index_stub(flipped))
        new_stub = (forma / "index.html").read_text(encoding="utf-8")
        expect("url=0.9.0/index.html" in new_stub
               and 'location.replace("0.9.0/index.html")' in new_stub
               and "Основная документация — v0.9.0" in new_stub,
               f"смена default не изменила перенаправление в stub: {new_stub}")
        print("PASSED: смена default меняет stub через манифест, без правки скрипта")

        removed = make_manifest(base_manifest)
        removed_sources = pw.collect_publish_set(removed, staging)
        pw.publish(target, removed_sources, pw.build_index_stub(removed))
        expect(not (forma / NEW_VERSION["dir"]).exists(),
               "файлы удалённой из манифеста версии не удалены")
        expect((forma / "keepme.txt").is_file(),
               "удаление версии затронуло посторонний файл")
        managed = set(json.loads((forma / pw.MANIFEST_NAME).read_text(encoding="utf-8")))
        expect(not any(name.startswith(f"{NEW_VERSION['dir']}/") for name in managed),
               "манифест всё ещё содержит файлы удалённой версии")
        print("PASSED: удаление версии из манифеста удаляет только её файлы")

    print("test_publish_docsweb: все проверки пройдены")


if __name__ == "__main__":
    main()
