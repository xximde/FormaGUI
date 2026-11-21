#!/usr/bin/env python3
"""Сборка HTML-страниц документации FormaGUI.

Каждая страница = фрагмент docs/pages/<file> (содержимое <main>) + общий каркас
(топбар, сайдбар с раскрывающимися группами, оглавление, скрипты). Каркас един
для всех страниц: это контракт SPA-клиента app.js — при клиентской навигации
меняется только внутренность #page-content, сайдбар и топбар не пересоздаются,
поэтому прокрутка меню и раскрытые группы сохраняются между переходами.

Контракты, обязательные для каркаса:
- body[data-page="<file>"]                    — подсветка активной ссылки (app.js)
- header.topbar > #search-trigger, #theme-button, #nav-toggle, #menu-button
- aside#sidebar > .nav-group > button.nav-group-toggle + ul.nav-list > a
  (все 41 ссылка обязаны физически присутствовать в разметке: их сверяет
  validate_docs.check_nav, а раскрытие групп — чисто клиентское поведение)
- #page-content (tabindex="-1")               — единственная область SPA-свопа
- aside.page-toc > #toc-links                 — оглавление строит app.js по h2/h3[id]
- div#search-modal                            — модальный поиск (Ctrl+K)
- скрипты: search-index.js, api-anchors.js, app.js (highlight.js грузится лениво)
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
PAGES_DIR = ROOT / "pages"

# Версия статических ассетов: меняется при правках styles.css/ui.js/search.js,
# чтобы браузер не подмешивал закэшированные старые файлы к новой разметке.
ASSET_VERSION = "20261119"

# Режим сборки: standalone (по умолчанию) — самодостаточный docs/ со ссылкой на
# синхронизируемую копию shared/ рядом; site — публикация в дерево
# docs.xximde.tech: префикс "../" ведёт на корневой /shared/ портала и на
# главную страницу (работает при любом base path без хардкода домена).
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


def find_page(filename: str) -> tuple[str, str] | None:
    for _, pages in NAV:
        for file, label, desc in pages:
            if file == filename:
                return label, desc
    return None


def render_nav(current: str) -> str:
    """Сайдбар: раскрывающиеся группы. Группы по умолчанию раскрыты — без JS
    навигация полностью доступна; app.js сворачивает группы без активной
    страницы и помнит выбор в sessionStorage."""
    parts = ['<nav class="sidebar-nav" aria-label="Основная навигация">']
    for gi, (group, pages) in enumerate(NAV):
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


def render_pagination(current: str) -> str:
    flat = [file for _, pages in NAV for file, _, _ in pages]
    try:
        pos = flat.index(current)
    except ValueError:
        return ""
    prev_html = ""
    next_html = ""
    if pos > 0:
        prev_file = flat[pos - 1]
        prev_label = find_page(prev_file)[0]
        prev_html = f'<a class="pager-link prev" href="{prev_file}">&larr; {prev_label}</a>'
    if pos < len(flat) - 1:
        next_file = flat[pos + 1]
        next_label = find_page(next_file)[0]
        next_html = f'<a class="pager-link next" href="{next_file}">{next_label} &rarr;</a>'
    if not prev_html and not next_html:
        return ""
    return f'            <nav class="pager" aria-label="Страницы">{prev_html}{next_html}</nav>'


def render_page(filename: str) -> str:
    entry = find_page(filename)
    if entry is None:
        raise SystemExit(f"build_pages: {filename} отсутствует в реестре NAV")
    label, desc = entry
    fragment_path = PAGES_DIR / filename
    if not fragment_path.exists():
        raise SystemExit(f"build_pages: нет фрагмента {fragment_path}")
    content = fragment_path.read_text(encoding="utf-8")
    title = f"{label} — FormaGUI" if filename != "index.html" else "FormaGUI — документация"
    nav = render_nav(filename)
    pager = render_pagination(filename)
    asset_prefix = "../" if SITE_MODE else ""
    site_brand = (
        '<a class="site-brand" href="../"><span class="brand-mark">X</span>XXIMDE Docs</a>'
        if SITE_MODE
        else '<span class="site-brand"><span class="brand-mark">X</span>XXIMDE Docs</span>'
    )
    return f"""<!doctype html>
<html lang="ru">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <meta name="description" content="{desc}">
    <title>{title}</title>
    <script>try{{var t=localStorage.getItem("xximde-docs-theme");if(t!=="light"&&t!=="dark")t=window.matchMedia("(prefers-color-scheme: dark)").matches?"dark":"light";document.documentElement.dataset.theme=t;if(t==="dark"){{document.documentElement.style.background="#101419";document.documentElement.style.colorScheme="dark"}}}}catch(e){{}}</script>
    <link rel="stylesheet" href="{asset_prefix}shared/css/site.css?v={ASSET_VERSION}">
</head>
<body data-page="{filename}">
    <a class="skip-link" href="#page-content">Перейти к содержимому</a>
    <header class="topbar">
        {site_brand}
        <span class="crumb-sep">/</span><span class="crumb-current">FormaGUI</span>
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
{nav}
        </aside>
        <main id="main">
            <div class="content" id="page-content" tabindex="-1">
{content}
{pager}
            </div>
            <footer>Документация FormaGUI · локальная версия без сетевых зависимостей.</footer>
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
    <script src="{asset_prefix}shared/js/theme.js?v={ASSET_VERSION}"></script>
    <script src="search-index.js?v={ASSET_VERSION}"></script>
    <script src="api-anchors.js?v={ASSET_VERSION}"></script>
    <script src="app.js?v={ASSET_VERSION}"></script>
</body>
</html>
"""


def write_anchor_map(out_dir: Path) -> None:
    """Статическая карта якорей для старых deep-ссылок.

    Старые адреса вида api.html#forma_button_set после разделения справочника
    указывают на страницу, где якоря больше нет. Карта хранит якоря страниц,
    куда содержимое было перенесено (модули API, страницы виджетов, internals,
    containers); ui.js перенаправляет, если на текущей странице якоря нет.
    Якоря, живущие в нескольких фрагментах, исключаются: для них перенаправление
    неоднозначно.
    """
    owners = ("api-types.html", "api-values.html", "api-window.html", "api-widget.html",
              "api-containers.html", "api-controls-basic.html", "api-controls-input.html",
              "api-media.html", "api-screens.html", "api-declarative.html", "api-recycler.html",
              "api-system.html", "internals.html", "containers.html")
    owners += tuple(f"widget-{name}.html" for name in
                    ("label", "button", "checkbox", "switch", "slider", "spinner",
                     "input", "progress", "separator", "image", "recycler"))
    counted: dict[str, int] = {}
    for fragment in PAGES_DIR.glob("*.html"):
        for anchor in re.findall(r'id="([^"]+)"', fragment.read_text(encoding="utf-8")):
            counted[anchor] = counted.get(anchor, 0) + 1
    mapping: dict[str, str] = {}
    for owner in owners:
        text = (PAGES_DIR / owner).read_text(encoding="utf-8")
        for anchor in re.findall(r'id="([^"]+)"', text):
            if counted[anchor] == 1:
                mapping[anchor] = owner
    body = json.dumps(dict(sorted(mapping.items())), ensure_ascii=False, indent=1)
    (out_dir / "api-anchors.js").write_text(
        "window.FORMA_MOVED_ANCHORS = " + body + ";\n", encoding="utf-8", newline="\n")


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
    all_pages = [file for _, pages in NAV for file, _, _ in pages]
    fragments = sorted(path.name for path in PAGES_DIR.glob("*.html")) if PAGES_DIR.exists() else []
    orphans = [name for name in fragments if name not in all_pages]
    if orphans:
        raise SystemExit(
            "build_pages: фрагменты вне реестра NAV (добавьте страницу в NAV): " + ", ".join(orphans)
        )
    for filename in all_pages:
        (OUTPUT_DIR / filename).write_text(render_page(filename), encoding="utf-8", newline="\n")
    write_anchor_map(OUTPUT_DIR)
    mode = "site (../shared)" if SITE_MODE else "standalone (shared/)"
    print(f"build_pages: собрано {len(all_pages)} страниц [{mode}] в {OUTPUT_DIR}, "
          f"карта якорей api-anchors.js записана")


if __name__ == "__main__":
    main()
