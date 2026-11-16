#!/usr/bin/env python3
"""Проверка побайтовой идентичности публикации FormaGUI в DOCS-Web.

FormaGUI — единственный источник истины для своей документации; DOCS-Web —
место публикации. Скрипт сравнивает полный набор относительных путей и
SHA-256 хэшей управляемого раздела <DOCS-Web>/forma/ с эталонным набором,
собранным из текущего дерева FormaGUI тем же генератором, которым выполняется
публикация (build_pages.py --site), с тем же правилом выбора файлов
(collect_publish_set из publish_docsweb.py — логика генерации не дублируется).

Выявляет: изменение содержимого любого файла (HTML, CSS, JS, изображения —
все файлы раздела), отсутствие файла, лишний файл в управляемом разделе,
изменение относительного пути (перемещение даёт одновременно «отсутствие» и
«лишний»), устаревшую версию документации (устаревший файл имеет чужой хэш).
Сравниваются сырые байты: никакой нормализации переводов строк, кодировок
или форматирования.

Единственное намеренное исключение — .forma-managed.json: служебный манифест
публикации, принадлежащий механизму publish_docsweb.py и не развёртываемый
на сайт (rsync в DOCS-Web/.woodpecker/deploy.yml исключает его). Для него
требуется не байтовая идентичность, а соответствие эталонному набору имён.

Скрипт только читает DOCS-Web. Использование:
    python check_docsweb_identity.py --to H:/code/Projects/DOCS-Web
    python check_docsweb_identity.py --to PATH --staging PATH  # готовый сайт-вариант

Код выхода: 0 — побайтовая идентичность подтверждена, 1 — расхождение.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

DOCS = Path(__file__).resolve().parent
sys.path.insert(0, str(DOCS))
from publish_docsweb import MANIFEST_NAME, collect_publish_set  # noqa: E402


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_staging() -> Path:
    tmp = tempfile.mkdtemp(prefix="formagui-identity-")
    staging = Path(tmp) / "site"
    result = subprocess.run(
        [sys.executable, "build_pages.py", "--site", "--out", str(staging)],
        cwd=DOCS, capture_output=True, text=True)
    if result.returncode:
        sys.stdout.write(result.stdout)
        sys.stderr.write(result.stderr)
        print("check_docsweb_identity: ОШИБКА: сборка сайт-варианта завершилась "
              f"с кодом {result.returncode}")
        raise SystemExit(1)
    return staging


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Побайтовая идентичность документации FormaGUI в DOCS-Web")
    parser.add_argument("--to", required=True, help="путь к DOCS-Web")
    parser.add_argument("--staging", help="готовый сайт-вариант вместо пересборки")
    options = parser.parse_args()

    forma = Path(options.to).resolve() / "forma"
    if not forma.is_dir():
        print(f"check_docsweb_identity: ОШИБКА: {forma} не существует")
        return 1

    staging = Path(options.staging).resolve() if options.staging else build_staging()
    sources = collect_publish_set(staging)
    expected = {name: sha256(source) for name, source in sources.items()}
    actual = {
        path.relative_to(forma).as_posix(): sha256(path)
        for path in forma.rglob("*") if path.is_file()
    }

    missing = sorted(set(expected) - set(actual))
    extra = sorted(set(actual) - set(expected) - {MANIFEST_NAME})
    changed = sorted(name for name in set(expected) & set(actual)
                     if expected[name] != actual[name])

    manifest_path = forma / MANIFEST_NAME
    manifest_ok = False
    if manifest_path.is_file():
        try:
            manifest_ok = json.loads(
                manifest_path.read_text(encoding="utf-8")) == sorted(expected)
        except ValueError:
            manifest_ok = False

    verified = sorted(set(expected) & set(actual) - set(changed))
    bytes_forma = sum((forma / name).stat().st_size for name in sorted(actual))
    bytes_source = sum(source.stat().st_size for source in sources.values())

    print(f"check_docsweb_identity: эталон {len(expected)} файл(ов) / {bytes_source} байт, "
          f"в DOCS-Web {len(actual)} файл(ов) / {bytes_forma} байт")

    if verified:
        print(f"check_docsweb_identity: совпало SHA-256: {len(verified)} файл(ов)")
    for name in missing:
        print(f"check_docsweb_identity: ОТСУТСТВУЕТ: {name}")
    for name in extra:
        print(f"check_docsweb_identity: ЛИШНИЙ файл: {name}")
    for name in changed:
        print(f"check_docsweb_identity: РАСХОЖДЕНИЕ: {name}: "
              f"эталон {expected[name][:16]}..., в DOCS-Web {actual[name][:16]}...")
    if not manifest_ok:
        print(f"check_docsweb_identity: ОШИБКА: {MANIFEST_NAME} отсутствует, "
              f"нечитаем или перечисляет не эталонный набор файлов")

    if missing or extra or changed or not manifest_ok:
        print("check_docsweb_identity: РЕЗУЛЬТАТ: FAILED — документация FormaGUI "
              "в DOCS-Web не идентична источнику")
        return 1
    print("check_docsweb_identity: РЕЗУЛЬТАТ: PASSED — побайтовая идентичность "
          f"{len(expected)} файл(ов) подтверждена")
    return 0


if __name__ == "__main__":
    sys.exit(main())
