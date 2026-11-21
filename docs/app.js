/* FormaGUI docs client v2 — SPA-роутер на fetch+swap поверх статических страниц.
 *
 * Архитектура: каркас (топбар, сайдбар, оглавление) одинаков на всех страницах
 * и не пересоздаётся; при клиентской навигации меняется только #page-content,
 * <title> и body[data-page]. Прокрутка сайдбара и раскрытые группы поэтому
 * живут между переходами без дополнительного состояния. Без JS сайт остаётся
 * обычным многостраничным: группы раскрыты, ссылки ведут на реальные страницы.
 *
 * Контракты каркаса — см. docs/build_pages.py.
 */
(function () {
    "use strict";

    const NAVGROUP_KEY = "xximde-docs-navgroups";
    const NAV_COLLAPSED_KEY = "xximde-docs-nav";
    const MAX_RESULTS = 25;

    const content = document.querySelector("#page-content");
    const sidebar = document.querySelector("#sidebar");
    const tocLinks = document.querySelector("#toc-links");
    const menuButton = document.querySelector("#menu-button");
    const navToggle = document.querySelector("#nav-toggle");
    const searchTrigger = document.querySelector("#search-trigger");

    if (!content || !sidebar) {
        return;
    }

    /* ── Безопасное хранилище ─────────────────────────────────────────── */

    function storageGet(store, key) {
        try {
            return store.getItem(key);
        } catch (_error) {
            return null;
        }
    }

    function storageSet(store, key, value) {
        try {
            store.setItem(key, value);
        } catch (_error) {
            /* хранилище недоступно — состояние живёт до перезагрузки */
        }
    }

    /* ── Сайдбар: раскрывающиеся группы ──────────────────────────────── */

    const groupToggles = Array.from(sidebar.querySelectorAll(".nav-group-toggle"));

    function readGroupState() {
        const raw = storageGet(sessionStorage, NAVGROUP_KEY);
        if (!raw) {
            return null;
        }
        try {
            return JSON.parse(raw);
        } catch (_error) {
            return null;
        }
    }

    function writeGroupState() {
        const state = {};
        groupToggles.forEach(function remember(button) {
            state[button.id] = button.getAttribute("aria-expanded") === "true";
        });
        storageSet(sessionStorage, NAVGROUP_KEY, JSON.stringify(state));
    }

    function groupOfActiveLink() {
        const active = sidebar.querySelector("a.active");
        return active ? active.closest(".nav-group") : null;
    }

    function initGroups() {
        const saved = readGroupState();
        const activeGroup = groupOfActiveLink();
        groupToggles.forEach(function apply(button) {
            const group = button.closest(".nav-group");
            let expanded;
            if (saved && Object.prototype.hasOwnProperty.call(saved, button.id)) {
                expanded = saved[button.id];
            } else {
                expanded = group === activeGroup;
            }
            button.setAttribute("aria-expanded", String(expanded));
        });
        groupToggles.forEach(function bind(button) {
            button.addEventListener("click", function toggle() {
                const next = button.getAttribute("aria-expanded") !== "true";
                button.setAttribute("aria-expanded", String(next));
                writeGroupState();
            });
        });
    }

    function expandGroupOf(page) {
        const link = sidebar.querySelector('a[href="' + page + '"]');
        if (!link) {
            return;
        }
        const group = link.closest(".nav-group");
        if (!group) {
            return;
        }
        const toggle = group.querySelector(".nav-group-toggle");
        if (toggle && toggle.getAttribute("aria-expanded") !== "true") {
            toggle.setAttribute("aria-expanded", "true");
            writeGroupState();
        }
    }

    function setActivePage(page) {
        sidebar.querySelectorAll("a.active").forEach(function clear(link) {
            link.classList.remove("active");
            link.removeAttribute("aria-current");
        });
        const link = sidebar.querySelector('a[href="' + page + '"]');
        if (link) {
            link.classList.add("active");
            link.setAttribute("aria-current", "page");
        }
        expandGroupOf(page);
    }

    /* ── Сайдбар: сворачивание (десктоп) и drawer (мобильный) ────────── */

    const scrim = document.createElement("div");
    scrim.className = "sidebar-scrim";
    document.body.append(scrim);

    function initCollapse() {
        if (!navToggle) {
            return;
        }
        const collapsed = storageGet(localStorage, NAV_COLLAPSED_KEY) === "collapsed";
        document.body.classList.toggle("nav-collapsed", collapsed);
        navToggle.setAttribute("aria-pressed", String(collapsed));
        navToggle.addEventListener("click", function toggleNav() {
            const next = !document.body.classList.contains("nav-collapsed");
            document.body.classList.toggle("nav-collapsed", next);
            navToggle.setAttribute("aria-pressed", String(next));
            storageSet(localStorage, NAV_COLLAPSED_KEY, next ? "collapsed" : "expanded");
        });
    }

    function closeDrawer() {
        document.body.classList.remove("sidebar-open");
        scrim.classList.remove("visible");
        if (menuButton) {
            menuButton.setAttribute("aria-expanded", "false");
        }
    }

    function initDrawer() {
        if (!menuButton) {
            return;
        }
        menuButton.addEventListener("click", function toggleDrawer() {
            const open = !document.body.classList.contains("sidebar-open");
            document.body.classList.toggle("sidebar-open", open);
            scrim.classList.toggle("visible", open);
            menuButton.setAttribute("aria-expanded", String(open));
        });
        scrim.addEventListener("click", closeDrawer);
        document.addEventListener("keydown", function closeOnEscape(event) {
            if (event.key === "Escape" && document.body.classList.contains("sidebar-open")) {
                closeDrawer();
                menuButton.focus();
            }
        });
    }

    /* ── Подсветка кода (ленивая, переиспользуется после SPA-свопа) ──── */

    let highlightPromise = null;

    function highlightPage(root) {
        if (!root.querySelector("pre > code")) {
            return;
        }
        if (window.FORMA_HIGHLIGHT) {
            window.FORMA_HIGHLIGHT.highlightAll(root);
            return;
        }
        if (!highlightPromise) {
            highlightPromise = new Promise(function load(resolve, reject) {
                const script = document.createElement("script");
                script.src = "../highlight.js?v=" + document.body.dataset.assetHighlight;
                script.onload = resolve;
                script.onerror = reject;
                document.head.append(script);
            }).then(function ready() {
                if (window.FORMA_HIGHLIGHT) {
                    window.FORMA_HIGHLIGHT.highlightAll(content);
                }
            }).catch(function failed() {
                highlightPromise = null;
            });
        }
    }

    /* ── Оглавление страницы + scrollspy ─────────────────────────────── */

    let tocObserver = null;

    function buildTableOfContents() {
        if (!tocLinks) {
            return;
        }
        tocLinks.replaceChildren();
        if (tocObserver) {
            tocObserver.disconnect();
            tocObserver = null;
        }
        /* Селектор из области видимости #page-content: после SPA-свопа
         * внутренности не имеют обёртки <main>. */
        const headings = Array.from(
            content.querySelectorAll("section > h2[id], section h3[id]")
        );
        const observed = [];
        let hasSubEntries = false;
        headings.forEach(function addLink(heading) {
            const link = document.createElement("a");
            link.href = "#" + heading.id;
            link.textContent = heading.textContent;
            if (heading.tagName === "H3") {
                link.classList.add("toc-sub");
                hasSubEntries = true;
            }
            tocLinks.append(link);
            observed.push(heading);
        });
        if (!hasSubEntries) {
            tocLinks.querySelectorAll(".toc-sub").forEach(function unwrap(link) {
                link.classList.remove("toc-sub");
            });
        }
        const tocAside = tocLinks.closest(".page-toc");
        if (tocAside) {
            tocAside.hidden = observed.length === 0;
        }
        if (!observed.length) {
            return;
        }
        const linksById = {};
        tocLinks.querySelectorAll("a").forEach(function index(link) {
            linksById[link.hash.slice(1)] = link;
        });
        tocObserver = new IntersectionObserver(function updateActiveLink(entries) {
            entries.forEach(function updateEntry(entry) {
                if (!entry.isIntersecting) {
                    return;
                }
                const link = linksById[entry.target.id];
                if (!link) {
                    return;
                }
                Object.keys(linksById).forEach(function clear(id) {
                    linksById[id].classList.toggle("active", id === entry.target.id);
                });
            });
        }, { rootMargin: "-10% 0px -75%" });
        observed.forEach(function observe(heading) {
            tocObserver.observe(heading);
        });
    }

    /* ── Кнопки копирования (делегирование — переживает SPA-свопы) ───── */

    function addCopyButtons() {
        content.querySelectorAll("pre > code").forEach(function addButton(codeElement) {
            if (codeElement.parentElement.querySelector(".copy-button")) {
                return;
            }
            const button = document.createElement("button");
            button.type = "button";
            button.className = "copy-button";
            button.textContent = "Копировать";
            codeElement.parentElement.append(button);
        });
    }

    async function copyCode(button, codeElement) {
        try {
            await navigator.clipboard.writeText(codeElement.innerText);
            button.textContent = "Скопировано";
        } catch (_error) {
            const selection = window.getSelection();
            const range = document.createRange();
            range.selectNodeContents(codeElement);
            selection.removeAllRanges();
            selection.addRange(range);
            button.textContent = "Выделено";
        }
        window.setTimeout(function restoreCopyLabel() {
            button.textContent = "Копировать";
        }, 1200);
    }

    document.addEventListener("click", function handleCopyClick(event) {
        const button = event.target.closest(".copy-button");
        if (!button) {
            return;
        }
        const codeElement = button.parentElement.querySelector("code");
        if (codeElement) {
            copyCode(button, codeElement);
        }
    });

    /* ── Технологические попапы API-справочника (делегирование) ──────── */

    let openButton = null;
    let openPopup = null;

    function positionPopup(button, popup) {
        const viewportPadding = 12;
        const gap = 8;
        const buttonRect = button.getBoundingClientRect();
        const popupRect = popup.getBoundingClientRect();
        const roomBelow = window.innerHeight - buttonRect.bottom - viewportPadding;
        const roomAbove = buttonRect.top - viewportPadding;
        const openAbove = roomBelow < popupRect.height + gap && roomAbove > roomBelow;
        let top = openAbove
            ? buttonRect.top - popupRect.height - gap
            : buttonRect.bottom + gap;
        let left = buttonRect.right - popupRect.width;

        top = Math.max(
            viewportPadding,
            Math.min(top, window.innerHeight - popupRect.height - viewportPadding),
        );
        left = Math.max(
            viewportPadding,
            Math.min(left, window.innerWidth - popupRect.width - viewportPadding),
        );

        popup.style.top = top + "px";
        popup.style.left = left + "px";
    }

    function closePopup() {
        if (!openButton || !openPopup) {
            return;
        }
        if (openPopup.isConnected) {
            openPopup.hidden = true;
            openPopup.style.removeProperty("top");
            openPopup.style.removeProperty("left");
        }
        if (openButton.isConnected) {
            openButton.setAttribute("aria-expanded", "false");
        }
        openButton = null;
        openPopup = null;
    }

    function openFor(button) {
        const popupId = button.getAttribute("aria-controls");
        const popup = popupId ? document.getElementById(popupId) : null;
        if (!popup) {
            return;
        }
        if (button === openButton) {
            closePopup();
            return;
        }
        closePopup();
        popup.hidden = false;
        button.setAttribute("aria-expanded", "true");
        openButton = button;
        openPopup = popup;
        positionPopup(button, popup);
    }

    document.addEventListener("click", function handlePopupClicks(event) {
        const button = event.target.closest(".api-info-button");
        if (button) {
            event.stopPropagation();
            openFor(button);
            return;
        }
        if (openPopup && !openPopup.contains(event.target)) {
            closePopup();
        }
    });
    document.addEventListener("keydown", function closePopupOnEscape(event) {
        if (event.key === "Escape" && openPopup && !searchModalOpen()) {
            const buttonToFocus = openButton;
            closePopup();
            if (buttonToFocus && buttonToFocus.isConnected) {
                buttonToFocus.focus();
            }
        }
    });
    window.addEventListener("resize", function repositionOnResize() {
        if (openButton && openPopup) {
            positionPopup(openButton, openPopup);
        }
    });
    window.addEventListener("scroll", function repositionOnScroll() {
        if (openButton && openPopup) {
            positionPopup(openButton, openPopup);
        }
    }, true);

    /* ── Перенаправление устаревших якорей ───────────────────────────── */

    function resolveRedirect(hash) {
        if (!hash || hash === "#") {
            return null;
        }
        if (document.getElementById(hash.slice(1))) {
            return null;
        }
        const moved = window.FORMA_MOVED_ANCHORS;
        if (moved && moved[hash.slice(1)]) {
            return moved[hash.slice(1)] + hash;
        }
        const legacy = /^#widget-(box|float|label|button|input|slider|separator|checkbox|switch|progress|spinner|image|recycler)$/.exec(hash);
        if (legacy) {
            const target = (legacy[1] === "box" || legacy[1] === "float")
                ? "containers.html"
                : "widget-" + legacy[1] + ".html";
            return target + hash;
        }
        return null;
    }

    function applyInitialRedirects() {
        const target = resolveRedirect(location.hash);
        if (target && target.split("#")[0] !== document.body.dataset.page) {
            location.replace(target);
        }
    }

    /* ── SPA-роутер: fetch + swap #page-content ──────────────────────── */

    history.scrollRestoration = "manual";
    let currentController = null;
    let currentPath = location.pathname + location.search;

    function saveCurrentScroll() {
        const entry = history.state;
        if (entry && entry.formaScroll) {
            entry.formaScroll = { x: window.scrollX, y: window.scrollY };
            history.replaceState(entry, "");
        }
    }

    function scrollToHash(hash) {
        if (!hash || hash === "#") {
            return false;
        }
        const target = document.getElementById(hash.slice(1));
        if (!target) {
            return false;
        }
        target.scrollIntoView({ block: "start" });
        return true;
    }

    function initPage() {
        closePopup();
        buildTableOfContents();
        addCopyButtons();
        highlightPage(content);
    }

    async function navigate(url, options) {
        const push = !options || options.push !== false;
        const parsed = new URL(url, location.href);
        const hash = parsed.hash;

        if (currentController) {
            currentController.abort();
        }
        const controller = new AbortController();
        currentController = controller;
        document.body.classList.add("is-navigating");

        let fetchedDoc = null;
        try {
            const response = await fetch(parsed.pathname + parsed.search, {
                signal: controller.signal,
            });
            if (!response.ok) {
                throw new Error("HTTP " + response.status);
            }
            const text = await response.text();
            fetchedDoc = new DOMParser().parseFromString(text, "text/html");
        } catch (error) {
            if (controller.signal.aborted) {
                return;
            }
            /* Клиентская навигация не удалась (офлайн, файл:// и т.п.) —
             * откатываемся к обычному переходу страницы. */
            window.location.assign(parsed.href);
            return;
        }

        const nextContent = fetchedDoc.querySelector("#page-content");
        const nextPage = fetchedDoc.body ? fetchedDoc.body.dataset.page : null;
        if (!nextContent || !nextPage) {
            window.location.assign(parsed.href);
            return;
        }
        /* Смена версии через back/forward: у версий разные сайдбары,
         * селекторы версий и поисковые индексы — SPA-своп оставил бы чужой
         * шелл вокруг контента другой версии. Полная загрузка, как в
         * переключателе версий. */
        const nextVersion = fetchedDoc.body.dataset.version;
        if (nextVersion && nextVersion !== document.body.dataset.version) {
            window.location.assign(parsed.href);
            return;
        }

        saveCurrentScroll();
        currentPath = parsed.pathname + parsed.search;
        if (push) {
            history.pushState({ formaScroll: { x: 0, y: 0 } }, "", parsed.href);
        } else {
            history.replaceState(history.state, "", parsed.href);
        }

        closeDrawer();
        closeSearch();
        content.innerHTML = nextContent.innerHTML;
        document.title = fetchedDoc.title || document.title;
        document.body.dataset.page = nextPage;
        setActivePage(nextPage);
        initPage();
        document.body.classList.remove("is-navigating");

        if (hash && scrollToHash(hash)) {
            /* прокрутка к якорю выполнена */
        } else if (!push && history.state && history.state.formaScroll && !hash) {
            const savedScroll = history.state.formaScroll;
            window.scrollTo(savedScroll.x, savedScroll.y);
        } else if (!hash) {
            window.scrollTo(0, 0);
        }
        content.focus({ preventScroll: true });
    }

    window.addEventListener("popstate", function handlePopstate() {
        const samePath = location.pathname + location.search === currentPath;
        currentPath = location.pathname + location.search;
        if (samePath) {
            /* сменился только хэш — своп не нужен, прокручиваем к якорю */
            if (!scrollToHash(location.hash) && !location.hash) {
                window.scrollTo(0, 0);
            }
            return;
        }
        navigate(location.href, { push: false });
    });

    document.addEventListener("click", function interceptLinks(event) {
        if (event.defaultPrevented || event.button !== 0
            || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) {
            return;
        }
        const link = event.target.closest("a");
        if (!link || link.target === "_blank" || link.hasAttribute("download")) {
            return;
        }
        const href = link.getAttribute("href");
        if (!href || href.startsWith("#")) {
            return;
        }
        const parsed = new URL(link.href, location.href);
        if (parsed.origin !== location.origin || !parsed.pathname.endsWith(".html")) {
            return;
        }
        if (parsed.pathname === location.pathname) {
            /* та же страница: прокрутка к якорю без свопа */
            event.preventDefault();
            saveCurrentScroll();
            if (parsed.hash) {
                if (parsed.hash !== location.hash) {
                    history.pushState(history.state, "", parsed.hash);
                }
                if (!scrollToHash(parsed.hash)) {
                    const redirect = resolveRedirect(parsed.hash);
                    if (redirect && redirect.split("#")[0] !== document.body.dataset.page) {
                        navigate(redirect, { replace: true });
                    }
                }
            } else {
                window.scrollTo({ top: 0, behavior: "smooth" });
            }
            return;
        }
        event.preventDefault();
        navigate(parsed.href);
    });

    /* ── Модальный поиск (Ctrl+K) ────────────────────────────────────── */

    const searchModal = document.querySelector("#search-modal");
    const searchInput = document.querySelector("#search-input");
    const searchStatus = document.querySelector("#search-status");
    const searchResults = document.querySelector("#search-results");
    const searchIndex = Array.isArray(window.FORMA_SEARCH_INDEX)
        ? window.FORMA_SEARCH_INDEX
        : [];
    let searchActiveIndex = -1;
    let searchOpener = null;

    function searchModalOpen() {
        return Boolean(searchModal) && !searchModal.hidden;
    }

    function normalize(value) {
        return value.toLocaleLowerCase("ru-RU").replace(/\s+/g, " ").trim();
    }

    function matches(entry, queryWords) {
        const searchText = normalize(entry.title + " " + entry.text + " " + entry.kind);
        return queryWords.every(function containsWord(word) {
            return searchText.includes(word);
        });
    }

    function makeSnippet(entry, queryWords) {
        const haystack = entry.text;
        if (!haystack) {
            return "";
        }
        const lower = haystack.toLocaleLowerCase("ru-RU");
        let position = -1;
        queryWords.some(function findWord(word) {
            position = lower.indexOf(word);
            return position !== -1;
        });
        if (position === -1) {
            return haystack.slice(0, 140);
        }
        const start = Math.max(0, position - 45);
        const end = Math.min(haystack.length, position + 100);
        const prefix = start > 0 ? "…" : "";
        const suffix = end < haystack.length ? "…" : "";
        return prefix + haystack.slice(start, end).trim() + suffix;
    }

    function searchOptions() {
        return searchResults ? Array.from(searchResults.querySelectorAll(".search-result")) : [];
    }

    function setSearchActive(index) {
        const options = searchOptions();
        if (!options.length) {
            searchActiveIndex = -1;
            if (searchInput) {
                searchInput.removeAttribute("aria-activedescendant");
            }
            return;
        }
        searchActiveIndex = Math.max(0, Math.min(index, options.length - 1));
        options.forEach(function mark(option, i) {
            option.classList.toggle("active", i === searchActiveIndex);
            option.setAttribute("aria-selected", String(i === searchActiveIndex));
        });
        if (searchInput) {
            searchInput.setAttribute("aria-activedescendant", options[searchActiveIndex].id);
        }
        options[searchActiveIndex].scrollIntoView({ block: "nearest" });
    }

    function clearSearchActive() {
        searchActiveIndex = -1;
        if (searchInput) {
            searchInput.removeAttribute("aria-activedescendant");
        }
    }

    function renderSearchResults(queryWords) {
        if (!searchResults || !searchStatus) {
            return;
        }
        searchResults.replaceChildren();
        clearSearchActive();
        const found = searchIndex.filter(function filter(entry) {
            return matches(entry, queryWords);
        }).slice(0, MAX_RESULTS);

        searchStatus.textContent = found.length === 0
            ? "Ничего не найдено"
            : found.length + " результатов";

        found.forEach(function add(entry, i) {
            const link = document.createElement("a");
            link.className = "search-result";
            link.href = entry.url;
            link.id = "search-option-" + i;
            link.setAttribute("role", "option");
            link.setAttribute("aria-selected", "false");

            const title = document.createElement("strong");
            title.textContent = entry.title;
            const kind = document.createElement("small");
            kind.textContent = entry.kind;
            const snippet = document.createElement("span");
            snippet.className = "search-snippet";
            snippet.textContent = makeSnippet(entry, queryWords);

            link.append(title, kind, snippet);
            searchResults.append(link);
        });
    }

    function updateSearch() {
        if (!searchInput) {
            return;
        }
        const query = normalize(searchInput.value);
        const queryWords = query === "" ? [] : query.split(" ");
        if (queryWords.length === 0) {
            if (searchResults) {
                searchResults.replaceChildren();
            }
            if (searchStatus) {
                searchStatus.textContent = "";
            }
            clearSearchActive();
            return;
        }
        renderSearchResults(queryWords);
    }

    function openSearch(opener) {
        if (!searchModal || !searchInput) {
            return;
        }
        searchOpener = opener || document.activeElement;
        searchModal.hidden = false;
        document.body.classList.add("modal-open");
        searchInput.focus();
        searchInput.select();
        updateSearch();
    }

    function closeSearch() {
        if (!searchModal || searchModal.hidden) {
            return;
        }
        searchModal.hidden = true;
        document.body.classList.remove("modal-open");
        if (searchOpener && searchOpener.isConnected) {
            searchOpener.focus();
        }
        searchOpener = null;
    }

    function followSearchResult() {
        const options = searchOptions();
        if (!options.length) {
            return;
        }
        const index = searchActiveIndex === -1 ? 0 : searchActiveIndex;
        const option = options[index];
        if (option) {
            navigate(option.href);
        }
    }

    function initSearch() {
        if (!searchModal || !searchInput || !searchResults) {
            return;
        }
        searchInput.setAttribute("role", "combobox");
        searchInput.setAttribute("aria-expanded", "false");
        searchInput.setAttribute("aria-controls", "search-results");
        searchInput.setAttribute("aria-autocomplete", "list");
        searchResults.setAttribute("role", "listbox");
        searchResults.setAttribute("aria-label", "Результаты поиска");

        searchInput.addEventListener("input", updateSearch);
        searchInput.addEventListener("keydown", function handleKeys(event) {
            const count = searchOptions().length;
            switch (event.key) {
                case "ArrowDown":
                    event.preventDefault();
                    if (count) {
                        searchInput.setAttribute("aria-expanded", "true");
                        setSearchActive(searchActiveIndex === -1
                            ? 0
                            : (searchActiveIndex + 1) % count);
                    }
                    break;
                case "ArrowUp":
                    event.preventDefault();
                    if (count) {
                        setSearchActive(searchActiveIndex <= 0 ? count - 1 : searchActiveIndex - 1);
                    }
                    break;
                case "Home":
                    if (searchActiveIndex !== -1) {
                        event.preventDefault();
                        setSearchActive(0);
                    }
                    break;
                case "End":
                    if (searchActiveIndex !== -1) {
                        event.preventDefault();
                        setSearchActive(count - 1);
                    }
                    break;
                case "Enter":
                    if (count) {
                        event.preventDefault();
                        followSearchResult();
                    }
                    break;
                case "Escape":
                    event.preventDefault();
                    closeSearch();
                    break;
                default:
                    break;
            }
        });

        searchModal.addEventListener("click", function panelClicks(event) {
            if (event.target.closest("[data-search-close]")) {
                closeSearch();
                return;
            }
            if (event.target.closest(".search-result")) {
                /* навигацию перехватит роутер; здесь только закрываем */
                return;
            }
            if (!event.target.closest(".search-panel")) {
                closeSearch();
            }
        });

        searchModal.addEventListener("keydown", function trapFocus(event) {
            if (event.key !== "Tab") {
                return;
            }
            const focusable = [searchInput].concat(searchOptions());
            const closeButtons = searchModal.querySelectorAll("[data-search-close]");
            closeButtons.forEach(function include(button) {
                focusable.push(button);
            });
            if (!focusable.length) {
                return;
            }
            const first = focusable[0];
            const last = focusable[focusable.length - 1];
            if (event.shiftKey && document.activeElement === first) {
                event.preventDefault();
                last.focus();
            } else if (!event.shiftKey && document.activeElement === last) {
                event.preventDefault();
                first.focus();
            }
        });

        if (searchTrigger) {
            searchTrigger.addEventListener("click", function openFromTrigger() {
                openSearch(searchTrigger);
            });
        }
        document.addEventListener("keydown", function globalSearchKeys(event) {
            if ((event.ctrlKey || event.metaKey) && (event.key === "k" || event.key === "K")) {
                event.preventDefault();
                if (searchModalOpen()) {
                    closeSearch();
                } else {
                    openSearch(searchTrigger);
                }
                return;
            }
            if (event.key === "/" && !searchModalOpen()) {
                const target = event.target;
                const typing = target instanceof HTMLInputElement
                    || target instanceof HTMLTextAreaElement
                    || target.isContentEditable;
                if (!typing) {
                    event.preventDefault();
                    openSearch(searchTrigger);
                }
            }
        });

        searchInput.setAttribute("aria-expanded", "false");
    }

    /* ── Переключатель версий документации ───────────────────────────── */

    function initVersionSwitcher() {
        const select = document.querySelector("#version-select");
        if (!select) {
            return;
        }
        const data = window.FORMA_VERSIONS_DATA;
        if (!data || !Array.isArray(data.versions) || !data.pages || !data.anchors) {
            return;
        }
        const current = document.body.dataset.version;
        select.addEventListener("change", function switchVersion() {
            const target = data.versions.find(function match(version) {
                return version.id === select.value;
            });
            if (!target || target.id === current) {
                return;
            }
            /* У версий разные сайдбары и поисковые индексы — навигация
             * полной загрузкой страницы, а не SPA-свопом. */
            const base = "../" + target.dir + "/";
            const page = document.body.dataset.page;
            const pages = data.pages[target.id] || [];
            if (pages.indexOf(page) === -1) {
                window.location.assign(base);
                return;
            }
            const anchor = window.location.hash;
            const anchors = (data.anchors[target.id] || {})[page] || [];
            if (anchor.length > 1 && anchors.indexOf(anchor.slice(1)) !== -1) {
                window.location.assign(base + page + anchor);
            } else {
                window.location.assign(base + page);
            }
        });
    }

    /* ── Инициализация ───────────────────────────────────────────────── */

    applyInitialRedirects();
    initGroups();
    initCollapse();
    initDrawer();
    initSearch();
    initVersionSwitcher();
    initPage();
    history.replaceState({ formaScroll: { x: window.scrollX, y: window.scrollY } }, "");
}());
