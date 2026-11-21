#!/usr/bin/env python3
"""Сборка HTML-страниц документации FormaGUI по версиям.

Манифест docs/versions.json перечисляет версии документации. Для каждой
версии: фрагменты pages (содержимое <main>), реестр NAV (сайдбар и порядок
страниц), каталог артефактов docs/<dir>/ и source_root (дерево исходников,
с которым валидатор сверяет именно эту версию).

Development живёт в docs/pages + docs/dev; релизные версии — в
docs/versions/<id>/pages + docs/<id>/ (фрагменты и снимок исходников
извлечены из соответствующего git-тега и не зависят от состояния main).

Каркас един для всех страниц версии: это контракт SPA-клиента app.js — при
клиентской навигации меняется только внутренность #page-content, сайдбар и
топбар не пересоздаются. Версия выбирается переключателем в топбаре: он
полностью перезагружает страницу (у версий разные сайдбары и поисковые
индексы), сохраняя текущую страницу и anchor, если они существуют в целевой
версии (данные для этого генерируются в versions-data.js).

Контракты, обязательные для каркаса:
- body[data-page="<file>"][data-version="<id>"][data-asset-highlight="<digest>"]
  — подсветка активной ссылки, текущая версия, digest highlight.js для
  ленивой загрузки (app.js)
- header.topbar > #search-trigger, #version-select, #theme-button,
  #nav-toggle, #menu-button
- aside#sidebar > .nav-group > button.nav-group-toggle + ul.nav-list > a
  (все ссылки реестра обязаны физически присутствовать в разметке: их сверяет
  validate_docs.check_nav, а раскрытие групп — чисто клиентское поведение)
- #page-content (tabindex="-1")               — единственная область SPA-свопа
- aside.page-toc > #toc-links                 — оглавление строит app.js по h2/h3[id]
- div#search-modal                            — модальный поиск (Ctrl+K)
- скрипты: ../versions-data.js, search-index.js, api-anchors.js, ../app.js
  (highlight.js грузится лениво из ../highlight.js); у каждого ресурса
  параметр ?v=<sha256[:8]> содержимого — кэш-инвалидация без ручных констант
"""

from __future__ import annotations

import hashlib
import importlib.util
import json
import re
import sys
from pathlib import Path

from build_search_index import build_index_from_pages, search_index_js

ROOT = Path(__file__).resolve().parent
MANIFEST_PATH = ROOT / "versions.json"

# Кэш-инвалидация ресурсов: параметр ?v= — короткий SHA-256 дайджест
# содержимого файла. Статические ресурсы читаются с диска; генерируемые
# (versions-data.js, api-anchors.js, search-index.js) дайджестируются в
# памяти до записи. Одинаковые байты — одинаковый ?v=, пересборка без
# изменений побайтово идентична.
DIGEST_LEN = 8

# Плейсхолдер дайджеста для чернового рендера. Поисковый индекс строится из
# текста страниц, а значения ?v= живут внутри атрибутов тегов, которые
# извлечение текста отбрасывает, — поэтому индекс и его дайджест не зависят
# от значений ?v= и сходятся за один дополнительный проход.
PLACEHOLDER_DIGEST = "0" * DIGEST_LEN

STATIC_ASSETS: dict[str, str] = {
    "site-css": "shared/css/site.css",
    "theme": "shared/js/theme.js",
    "app": "app.js",
    "highlight": "highlight.js",
}

# Режим сборки: standalone (по умолчанию) — самодостаточный docs/ со ссылкой на
# синхронизируемую копию shared/ рядом; site — публикация в дерево
# docs.xximde.tech/forma/: префикс "../" ведёт на shared внутри forma/ и на
# главную страницу портала (publish_docsweb кладёт shared/ внутрь forma/).
SITE_MODE = False
OUTPUT_DIR = ROOT

# Порядок групп и страниц = порядок сайдбара и ссылок «назад/вперёд».
NAV: list[tuple[str, tuple[tuple[str, str, str], ...]]] = [
    (
        "Руководство",
        (
            ("index.html", "Обзор", "FormaGUI — retained-mode GUI на C17, Nuklear и SDL3"),
            ("getting-started.html", "Начало работы", "Сборка, SDK, первое приложение FormaGUI"),
            ("window.html", "Окно", "Конфигурация окна, DPI, жизненный цикл, потоковая модель"),
            ("layout.html", "Компоновка и размеры", "Модель компоновки: размеры, оси, justify, позиции, прокрутка"),
            ("containers.html", "Вложенные контейнеры", "Правила вложенности Box и Float, передача области"),
            ("widgets.html", "Виджеты", "Обзор виджетов, изменение свойств, прикрепление"),
            ("declarative.html", "Декларативный UI", "Макросы FUI_*, построение дерева, компоненты"),
            ("events.html", "События и ввод", "Модель событий, подписки, drag, клавиатура, Drag & Drop"),
            ("styling.html", "Стилизация и графика", "Цвета, шрифты, изображения, эффекты"),
            ("screens-overlays.html", "Экраны и overlay", "Менеджер экранов, Popup, Context Menu, Dialog"),
            ("desktop.html", "Интеграция с ОС", "Буфер обмена, файловые диалоги, tray, пути, прогресс"),
            ("resources-lifecycle.html", "Владение и жизненный цикл", "Владение, удаление, отложенные операции, ресурсы"),
            ("examples.html", "Примеры", "Практические рецепты: размеры, события, ресурсы, компоненты"),
        ),
    ),
    (
        "Виджеты",
        (
            ("widget-label.html", "Label", "Текстовая метка: перенос, ellipsis, выравнивание"),
            ("widget-button.html", "Button", "Кнопка: клик, состояния, стилизация"),
            ("widget-checkbox.html", "Checkbox", "Флажок: отметка, событие изменения"),
            ("widget-switch.html", "Switch", "Переключатель: toggle-состояние"),
            ("widget-slider.html", "Slider", "Слайдер: диапазон, шаг, drag"),
            ("widget-spinner.html", "Spinner", "Spinner: значение, шаг, dropdown-режим"),
            ("widget-input.html", "Input", "Текстовый ввод: однострочный и multiline, фильтры"),
            ("widget-progress.html", "Progress", "Индикатор прогресса и неопределённый режим"),
            ("widget-separator.html", "Separator", "Разделитель контента"),
            ("widget-image.html", "Image", "Изображение: масштабирование, кроп, tint"),
            ("widget-recycler.html", "RecyclerView", "Виртуализированный список: dataset, rebind, события"),
        ),
    ),
    (
        "Устройство",
        (
            ("architecture.html", "Архитектура", "Слои FormaGUI, кадр, потоки и повторный вход"),
            ("internals.html", "Сборка и внутренности", "Слои тестов, раскладка и прокрутка изнутри"),
            ("known-issues.html", "Известные проблемы", "Актуальные ограничения и их причины"),
        ),
    ),
    (
        "Справочник",
        (
            ("configurations.html", "Конфигурации", "Все Forma*Config: поля, типы, значения по умолчанию"),
            ("api.html", "API: обзор", "Модули справочника API и правила поиска по нему"),
            ("api-types.html", "API: типы", "Все публичные типы, перечисления и их значения"),
            ("api-values.html", "API: значения", "Конструкторы FormaBool/Float/Metric/Color/Size/Pos"),
            ("api-window.html", "API: окно", "Функции Window: жизненный цикл, задачи, события, интеграция"),
            ("api-widget.html", "API: виджеты", "Дерево, layout, свойства, фокус и подписки виджетов"),
            ("api-containers.html", "API: контейнеры", "Box, Float и Gaussian-эффекты"),
            ("api-controls-basic.html", "API: базовые контролы", "Label, Button, Checkbox, Switch, Progress, Separator"),
            ("api-controls-input.html", "API: ввод и значения", "Input, Slider, Spinner"),
            ("api-media.html", "API: шрифты и изображения", "Загрузка шрифтов и изображений, fit и tint"),
            ("api-screens.html", "API: экраны и Popup", "Screen Manager, overlay, Popup и Context Menu"),
            ("api-declarative.html", "API: декларативный UI", "forma_ui_build, узлы, popup, коды FormaUIResult"),
            ("api-recycler.html", "API: RecyclerView", "Dataset, шаблон записей, высоты, уведомления"),
            ("api-system.html", "API: система и ОС", "Пути, окружение, буфер обмена, диалоги, tray, версия"),
            ("api-diagnostics.html", "API: диагностика", "Журнал диагностики, последняя ошибка потока, отчёты по операциям"),
        ),
    ),
]


def content_digest(data: bytes | str) -> str:
    if isinstance(data, str):
        data = data.encode("utf-8")
    return hashlib.sha256(data).hexdigest()[:DIGEST_LEN]


def load_manifest() -> dict:
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    ids = [version["id"] for version in manifest["versions"]]
    if len(set(ids)) != len(ids):
        raise SystemExit("build_pages: дублирующиеся id версий в versions.json")
    if manifest.get("default") not in ids:
        raise SystemExit("build_pages: versions.json default не входит в список версий")
    return manifest


def load_nav(version: dict):
    registry = version["registry"]
    module_part, _, attribute = registry.partition(":")
    if module_part == "build_pages":
        return globals()[attribute]
    path = ROOT / module_part
    spec = importlib.util.spec_from_file_location(
        f"forma_docs_nav_{re.sub(r'[^0-9a-zA-Z_]', '_', version['id'])}", path
    )
    if spec is None or spec.loader is None:
        raise SystemExit(f"build_pages: не удалось загрузить реестр {registry}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return getattr(module, attribute)


def fragments_dir(version: dict) -> Path:
    return ROOT / version["fragments"]


def find_page(nav, filename: str) -> tuple[str, str] | None:
    for _, pages in nav:
        for file, label, desc in pages:
            if file == filename:
                return label, desc
    return None


def render_nav(nav, current: str) -> str:
    """Сайдбар: раскрывающиеся группы. Группы по умолчанию раскрыты — без JS
    навигация полностью доступна; app.js сворачивает группы без активной
    страницы и помнит выбор в sessionStorage."""
    parts = ['<nav class="sidebar-nav" aria-label="Основная навигация">']
    for gi, (group, pages) in enumerate(nav):
        parts.append('            <div class="nav-group">')
        parts.append(
            f'                <button class="nav-group-toggle" id="nav-g{gi}" type="button" '
            f'aria-expanded="true" aria-controls="nav-list-{gi}">{group}</button>'
        )
        parts.append(f'                <ul class="nav-list" id="nav-list-{gi}">')
        for file, label, _desc in pages:
            active = ' class="active" aria-current="page"' if file == current else ""
            parts.append(f'                    <li><a href="{file}"{active}>{label}</a></li>')
        parts.append("                </ul>")
        parts.append("            </div>")
    parts.append("            </nav>")
    return "\n".join(parts)


def render_pagination(nav, current: str) -> str:
    flat = [file for _, pages in nav for file, _, _ in pages]
    try:
        pos = flat.index(current)
    except ValueError:
        return ""
    prev_html = ""
    next_html = ""
    if pos > 0:
        prev_file = flat[pos - 1]
        prev_label = find_page(nav, prev_file)[0]
        prev_html = f'<a class="pager-link prev" href="{prev_file}">&larr; {prev_label}</a>'
    if pos < len(flat) - 1:
        next_file = flat[pos + 1]
        next_label = find_page(nav, next_file)[0]
        next_html = f'<a class="pager-link next" href="{next_file}">{next_label} &rarr;</a>'
    if not prev_html and not next_html:
        return ""
    return f'            <nav class="pager" aria-label="Страницы">{prev_html}{next_html}</nav>'


def render_switcher(manifest: dict, current_id: str) -> str:
    options = []
    for version in manifest["versions"]:
        selected = " selected" if version["id"] == current_id else ""
        options.append(
            f'<option value="{version["id"]}"{selected}>{version["label"]}</option>'
        )
    return (
        '<select class="version-select" id="version-select" '
        'aria-label="Версия документации">' + "".join(options) + "</select>"
    )


def render_page(manifest: dict, version: dict, nav, filename: str, av: dict[str, str]) -> str:
    entry = find_page(nav, filename)
    if entry is None:
        raise SystemExit(f"build_pages: {filename} отсутствует в реестре NAV версии {version['id']}")
    label, desc = entry
    fragment_path = fragments_dir(version) / filename
    if not fragment_path.exists():
        raise SystemExit(f"build_pages: нет фрагмента {fragment_path}")
    content = fragment_path.read_text(encoding="utf-8")
    suffix = "" if filename == "index.html" else f"{label} — "
    title = f"FormaGUI — документация ({version['label']})" if filename == "index.html" \
        else f"{suffix}FormaGUI {version['label']}"
    nav_html = render_nav(nav, filename)
    pager = render_pagination(nav, filename)
    asset_prefix = "../"
    site_brand = (
        '<a class="site-brand" href="../../"><span class="brand-mark">X</span>XXIMDE Docs</a>'
        if SITE_MODE
        else '<span class="site-brand"><span class="brand-mark">X</span>XXIMDE Docs</span>'
    )
    switcher = render_switcher(manifest, version["id"])
    return f"""<!doctype html>
<html lang="ru">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <meta name="description" content="{desc}">
    <title>{title}</title>
    <script>try{{var t=localStorage.getItem("xximde-docs-theme");if(t!=="light"&&t!=="dark")t=window.matchMedia("(prefers-color-scheme: dark)").matches?"dark":"light";document.documentElement.dataset.theme=t;if(t==="dark"){{document.documentElement.style.background="#101419";document.documentElement.style.colorScheme="dark"}}}}catch(e){{}}</script>
    <link rel="stylesheet" href="{asset_prefix}shared/css/site.css?v={av["site-css"]}">
</head>
<body data-page="{filename}" data-version="{version["id"]}" data-asset-highlight="{av["highlight"]}">
    <a class="skip-link" href="#page-content">Перейти к содержимому</a>
    <header class="topbar">
        {site_brand}
        <span class="crumb-sep">/</span><span class="crumb-current">FormaGUI</span>
        {switcher}
        <span class="version-badge" data-stable="{str(version["stable"]).lower()}">{version["banner"]}</span>
        <button class="search-trigger" id="search-trigger" type="button" aria-haspopup="dialog" aria-controls="search-modal">
            <span class="search-trigger-label">Поиск по документации</span>
            <span class="kbd" aria-hidden="true">Ctrl K</span>
        </button>
        <span class="topbar-actions">
            <button class="icon-button" id="theme-button" type="button" aria-pressed="false">Тёмная тема</button>
            <button class="icon-button" id="nav-toggle" type="button" aria-pressed="false" title="Скрыть боковое меню">Свернуть</button>
            <button class="icon-button mobile-menu-button" id="menu-button" type="button" aria-expanded="false" aria-controls="sidebar">Меню</button>
        </span>
    </header>
    <div class="shell">
        <aside class="sidebar" id="sidebar">
            <div class="brand"><span class="brand-mark">F</span> FormaGUI</div>
{nav_html}
        </aside>
        <main id="main">
            <div class="content" id="page-content" tabindex="-1">
{content}
{pager}
            </div>
            <footer>Документация FormaGUI {version["label"]} · локальная версия без сетевых зависимостей.</footer>
        </main>
        <aside class="page-toc" aria-label="Оглавление страницы"><div class="nav-heading">На этой странице</div><nav id="toc-links"></nav></aside>
    </div>
    <div class="search-modal" id="search-modal" hidden>
        <div class="search-backdrop" data-search-close></div>
        <div class="search-panel" role="dialog" aria-modal="true" aria-label="Глобальный поиск">
            <div class="search-bar">
                <input class="search-input" id="search-input" type="search" placeholder="Функция, тип, виджет…" autocomplete="off" spellcheck="false">
                <button class="icon-button" type="button" data-search-close aria-label="Закрыть поиск">Esc</button>
            </div>
            <div class="search-status" id="search-status" aria-live="polite"></div>
            <div class="search-results" id="search-results"></div>
        </div>
    </div>
    <script src="{asset_prefix}shared/js/theme.js?v={av["theme"]}"></script>
    <script src="{asset_prefix}versions-data.js?v={av["versions-data"]}"></script>
    <script src="search-index.js?v={av["search-index"]}"></script>
    <script src="api-anchors.js?v={av["api-anchors"]}"></script>
    <script src="{asset_prefix}app.js?v={av["app"]}"></script>
</body>
</html>
"""


def fragment_ids(version: dict) -> dict[str, set[str]]:
    ids: dict[str, set[str]] = {}
    for fragment in sorted(fragments_dir(version).glob("*.html")):
        ids[fragment.name] = set(
            re.findall(r'id="([^"]+)"', fragment.read_text(encoding="utf-8"))
        )
    return ids


def anchor_owners(version: dict, nav) -> tuple[str, ...]:
    """Страницы, чьи якоря попадают в карту перенаправления устаревших ссылок."""
    names = {file for _, pages in nav for file, _, _ in pages}
    owners = sorted(name for name in names if re.fullmatch(r"api(-[a-z-]+)?\.html", name))
    owners += [name for name in ("internals.html", "containers.html") if name in names]
    owners += sorted(name for name in names if re.fullmatch(r"widget-[a-z]+\.html", name))
    return tuple(owners)


def anchor_map_js(version: dict, nav, counted: dict[str, int]) -> str:
    """Содержимое api-anchors.js: статическая карта якорей для старых deep-ссылок.

    Старые адреса вида api.html#forma_button_set после разделения справочника
    указывают на страницу, где якоря больше нет. Карта хранит якоря страниц,
    куда содержимое было перенесено (модули API, страницы виджетов, internals,
    containers); app.js перенаправляет, если на текущей странице якоря нет.
    Якоря, живущие в нескольких фрагментах, исключаются: для них перенаправление
    неоднозначно.
    """
    mapping: dict[str, str] = {}
    for owner in anchor_owners(version, nav):
        text = (fragments_dir(version) / owner).read_text(encoding="utf-8")
        for anchor in re.findall(r'id="([^"]+)"', text):
            if counted[anchor] == 1:
                mapping[anchor] = owner
    body = json.dumps(dict(sorted(mapping.items())), ensure_ascii=False, indent=1)
    return "window.FORMA_MOVED_ANCHORS = " + body + ";\n"


def versions_data_js(manifest: dict, all_ids: dict[str, dict[str, set[str]]]) -> str:
    """Содержимое versions-data.js — данные переключателя версий для клиента.

    Генерируется из versions.json и фрагментов: список версий, набор страниц
    каждой версии и набор якорей каждой страницы. app.js использует их, чтобы
    при переключении версии сохранить текущую страницу и anchor, если они
    существуют в целевой версии, и открыть index целевой версии, если нет.
    """
    data = {
        "default": manifest["default"],
        "versions": [
            {
                "id": version["id"],
                "label": version["label"],
                "dir": version["dir"],
                "stable": version["stable"],
            }
            for version in manifest["versions"]
        ],
        "pages": {vid: sorted(pages) for vid, pages in ((v["id"], all_ids.get(v["id"], {})) for v in manifest["versions"])},
        "anchors": {
            vid: {page: sorted(ids) for page, ids in sorted(all_ids.get(vid, {}).items())}
            for vid in (v["id"] for v in manifest["versions"])
        },
    }
    body = json.dumps(data, ensure_ascii=False, indent=1, sort_keys=False)
    return "window.FORMA_VERSIONS_DATA = " + body + ";\n"


def prepare_version(version: dict) -> dict:
    """Проверка NAV/фрагментов версии и содержимое карты якорей (без записи)."""
    nav = load_nav(version)
    source = fragments_dir(version)
    if not source.is_dir():
        raise SystemExit(f"build_pages: нет каталога фрагментов {source}")
    all_pages = [file for _, pages in nav for file, _, _ in pages]
    fragments = sorted(path.name for path in source.glob("*.html"))
    orphans = [name for name in fragments if name not in all_pages]
    if orphans:
        raise SystemExit(
            "build_pages: фрагменты вне реестра NAV (добавьте страницу в реестр версии "
            f"{version['id']}): " + ", ".join(orphans)
        )
    missing = [name for name in all_pages if name not in fragments]
    if missing:
        raise SystemExit(
            f"build_pages: в реестре NAV версии {version['id']} нет фрагментов: "
            + ", ".join(missing)
        )
    page_ids = fragment_ids(version)
    counted: dict[str, int] = {}
    for anchors in page_ids.values():
        for anchor in anchors:
            counted[anchor] = counted.get(anchor, 0) + 1
    return {
        "version": version,
        "nav": nav,
        "all_pages": all_pages,
        "page_ids": page_ids,
        "anchor_js": anchor_map_js(version, nav, counted),
    }


def main() -> None:
    global SITE_MODE, OUTPUT_DIR
    args = sys.argv[1:]
    while args:
        if args[0] == "--site":
            SITE_MODE = True
            args = args[1:]
        elif args[0] == "--out":
            if len(args) < 2:
                raise SystemExit("build_pages: --out требует путь к каталогу")
            OUTPUT_DIR = Path(args[1]).resolve()
            OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
            args = args[2:]
        else:
            raise SystemExit("build_pages: использование: build_pages.py [--site] [--out DIR]")
    manifest = load_manifest()
    states = [prepare_version(version) for version in manifest["versions"]]
    all_ids = {state["version"]["id"]: state["page_ids"] for state in states}
    versions_data = versions_data_js(manifest, all_ids)

    digests = {
        slot: content_digest((ROOT / path).read_bytes())
        for slot, path in STATIC_ASSETS.items()
    }
    digests["versions-data"] = content_digest(versions_data)

    # Проход 1: черновой рендер всех страниц с плейсхолдером ?v=. Извлечение
    # поискового индекса работает с текстом страниц и отбрасывает атрибуты
    # тегов, поэтому индекс не зависит от значений ?v= — дайджест, полученный
    # из черновых страниц, совпадает с дайджестом финальных.
    for state in states:
        version = state["version"]
        draft_av = dict.fromkeys(
            [*STATIC_ASSETS, "versions-data", "search-index", "api-anchors"],
            PLACEHOLDER_DIGEST,
        )
        draft_pages = {
            name: render_page(manifest, version, state["nav"], name, draft_av)
            for name in state["all_pages"]
        }
        state["search_js"] = search_index_js(build_index_from_pages(draft_pages))

    # Проход 2: финальный рендер с реальными дайджестами и запись артефактов.
    mode = "site (forma/)" if SITE_MODE else "standalone (shared/)"
    for state in states:
        version = state["version"]
        out_dir = OUTPUT_DIR / version["dir"]
        out_dir.mkdir(parents=True, exist_ok=True)
        av = dict(digests)
        av["api-anchors"] = content_digest(state["anchor_js"])
        av["search-index"] = content_digest(state["search_js"])
        for name in state["all_pages"]:
            (out_dir / name).write_text(
                render_page(manifest, version, state["nav"], name, av),
                encoding="utf-8", newline="\n")
        (out_dir / "api-anchors.js").write_text(state["anchor_js"], encoding="utf-8", newline="\n")
        (out_dir / "search-index.js").write_text(state["search_js"], encoding="utf-8", newline="\n")
        print(f"build_pages: {version['id']}: собрано {len(state['all_pages'])} страниц [{mode}] "
              f"в {out_dir}, api-anchors.js и search-index.js записаны")
    (OUTPUT_DIR / "versions-data.js").write_text(versions_data, encoding="utf-8", newline="\n")
    print(f"build_pages: versions-data.js записан ({len(manifest['versions'])} версий)")


if __name__ == "__main__":
    main()
