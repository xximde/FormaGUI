/* Единая тема документаций XXIMDE.
 * Источник правды: FormaGUI/docs/shared/js/theme.js — DOCS-Web/shared получает
 * копию синхронизацией в publish_docsweb.py (направление FormaGUI -> DOCS-Web).
 * Ключ хранилища один для всего сайта — тема, выбранная на портале,
 * сохраняется при переходе в любую документацию и обратно.
 */
(function () {
    "use strict";

    const THEME_STORAGE_KEY = "xximde-docs-theme";
    const root = document.documentElement;
    const themeButton = document.querySelector("#theme-button");

    function readStoredTheme() {
        try {
            return localStorage.getItem(THEME_STORAGE_KEY);
        } catch (_error) {
            return null;
        }
    }

    function preferredTheme() {
        const savedTheme = readStoredTheme();
        if (savedTheme === "light" || savedTheme === "dark") {
            return savedTheme;
        }
        return window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
    }

    function applyTheme(theme) {
        root.dataset.theme = theme;
        root.style.background = theme === "dark" ? "#101419" : "";
        root.style.colorScheme = theme;
        if (themeButton) {
            themeButton.setAttribute("aria-pressed", String(theme === "dark"));
            themeButton.textContent = theme === "dark" ? "Светлая тема" : "Тёмная тема";
        }
    }

    function toggleTheme() {
        const nextTheme = root.dataset.theme === "dark" ? "light" : "dark";
        try {
            localStorage.setItem(THEME_STORAGE_KEY, nextTheme);
        } catch (_error) {
            /* хранилище недоступно — тема применяется до перезагрузки */
        }
        applyTheme(nextTheme);
    }

    applyTheme(preferredTheme());
    if (themeButton) {
        themeButton.addEventListener("click", toggleTheme);
    }
}());
