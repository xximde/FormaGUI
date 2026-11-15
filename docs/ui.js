(function () {
    "use strict";

    const SIDEBAR_SCROLL_KEY = "formagui-docs-sidebar-scroll";
    const menuButton = document.querySelector("#menu-button");
    const sidebar = document.querySelector("#sidebar");
    const scrim = document.createElement("div");

    function addSkipLink() {
        const main = document.querySelector("main");
        if (!main) {
            return;
        }
        if (!main.id) {
            main.id = "main-content";
        }
        const link = document.createElement("a");
        link.className = "skip-link";
        link.href = "#" + main.id;
        link.textContent = "Перейти к содержимому";
        document.body.prepend(link);
    }

    function loadHighlighter() {
        if (!document.querySelector("pre > code")) {
            return;
        }
        const script = document.createElement("script");
        script.src = "highlight.js";
        document.head.append(script);
    }

    function closeSidebar() {
        sidebar.classList.remove("open");
        scrim.classList.remove("visible");
        menuButton.setAttribute("aria-expanded", "false");
    }

    function setupSidebarScrim() {
        scrim.className = "sidebar-scrim";
        document.body.append(scrim);
        scrim.addEventListener("click", closeSidebar);
        document.addEventListener("keydown", function closeOnEscape(event) {
            if (event.key === "Escape" && sidebar.classList.contains("open")) {
                closeSidebar();
                menuButton.focus();
            }
        });
    }

    function toggleSidebar() {
        const isOpen = sidebar.classList.toggle("open");
        scrim.classList.toggle("visible", isOpen);
        menuButton.setAttribute("aria-expanded", String(isOpen));
        if (isOpen) {
            restoreSidebarScroll();
        }
    }

    function saveSidebarScroll() {
        try {
            sessionStorage.setItem(SIDEBAR_SCROLL_KEY, String(sidebar.scrollTop));
        } catch (_error) {
            /* хранилище недоступно */
        }
    }

    function restoreSidebarScroll() {
        let saved = null;
        try {
            saved = sessionStorage.getItem(SIDEBAR_SCROLL_KEY);
        } catch (_error) {
            /* хранилище недоступно */
        }
        if (saved) {
            sidebar.scrollTop = parseInt(saved, 10) || 0;
            return;
        }
        const active = sidebar.querySelector("a.active");
        if (active) {
            active.scrollIntoView({ block: "nearest" });
        }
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

    function addCopyButtons() {
        document.querySelectorAll("pre > code").forEach(function addButton(codeElement) {
            const button = document.createElement("button");
            button.type = "button";
            button.className = "copy-button";
            button.textContent = "Копировать";
            button.addEventListener("click", function handleCopy() {
                copyCode(button, codeElement);
            });
            codeElement.parentElement.append(button);
        });
    }

    function buildTableOfContents() {
        const container = document.querySelector("#toc-links");
        if (!container) {
            return;
        }
        let hasSubEntries = false;
        document.querySelectorAll("main section > h2[id], main section h3[id]").forEach(function addLink(heading) {
            const link = document.createElement("a");
            link.href = "#" + heading.id;
            link.textContent = heading.textContent;
            if (heading.tagName === "H3") {
                link.classList.add("toc-sub");
                hasSubEntries = true;
            }
            container.append(link);
        });
        if (!hasSubEntries) {
            container.querySelectorAll(".toc-sub").forEach(function unwrap(link) {
                link.classList.remove("toc-sub");
            });
        }
        if (!container.children.length) {
            container.closest(".page-toc").hidden = true;
        }
    }

    function observeSections() {
        const links = Array.from(document.querySelectorAll("#sidebar a[href^='#']"));
        const observer = new IntersectionObserver(function updateActiveLink(entries) {
            entries.forEach(function updateEntry(entry) {
                if (!entry.isIntersecting) {
                    return;
                }
                links.forEach(function setActive(link) {
                    link.classList.toggle("active", link.hash === "#" + entry.target.id);
                });
            });
        }, { rootMargin: "-10% 0px -75%" });
        document.querySelectorAll("main section[id]").forEach(function observe(section) {
            observer.observe(section);
        });
    }

    function markCurrentPage() {
        const page = document.body.dataset.page;
        if (!page) {
            return;
        }

        document.querySelectorAll("#sidebar a").forEach(function markLink(link) {
            link.classList.toggle("active", link.getAttribute("href") === page);
        });
    }

    function initializeApiPopups() {
        const buttons = Array.from(document.querySelectorAll(".api-info-button"));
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
            openPopup.hidden = true;
            openPopup.style.removeProperty("top");
            openPopup.style.removeProperty("left");
            openButton.setAttribute("aria-expanded", "false");
            openButton = null;
            openPopup = null;
        }

        function openFor(button) {
            const popup = document.getElementById(button.getAttribute("aria-controls"));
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

        buttons.forEach(function bindPopup(button) {
            button.addEventListener("click", function togglePopup(event) {
                event.stopPropagation();
                openFor(button);
            });
        });

        document.addEventListener("click", function closeOutside(event) {
            if (openPopup && !openPopup.contains(event.target)) {
                closePopup();
            }
        });
        document.addEventListener("keydown", function closeOnEscape(event) {
            if (event.key === "Escape" && openPopup) {
                const buttonToFocus = openButton;
                closePopup();
                buttonToFocus.focus();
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
    }

    function redirectLegacyWidgetAnchors() {
        const match = /^#widget-(box|float|label|button|input|slider|separator|checkbox|switch|progress|spinner|image|recycler)$/.exec(location.hash);
        if (!match || document.getElementById(match[0].slice(1))) {
            return;
        }
        const target = (match[1] === "box" || match[1] === "float")
            ? "containers.html"
            : "widget-" + match[1] + ".html";
        location.replace(target + match[0]);
    }

    function redirectMovedAnchors() {
        const map = window.FORMA_MOVED_ANCHORS;
        if (!map) {
            return;
        }
        const match = /^#([A-Za-z0-9_-]+)$/.exec(location.hash);
        if (!match || document.getElementById(match[1])) {
            return;
        }
        const target = map[match[1]];
        if (target && target !== document.body.dataset.page) {
            location.replace(target + match[0]);
        }
    }

    redirectLegacyWidgetAnchors();
    redirectMovedAnchors();
    addSkipLink();
    addCopyButtons();
    buildTableOfContents();
    observeSections();
    markCurrentPage();
    restoreSidebarScroll();
    initializeApiPopups();
    setupSidebarScrim();
    loadHighlighter();
    menuButton.addEventListener("click", toggleSidebar);
    let sidebarScrollScheduled = false;
    sidebar.addEventListener("scroll", function trackSidebarScroll() {
        if (sidebarScrollScheduled) {
            return;
        }
        sidebarScrollScheduled = true;
        window.requestAnimationFrame(function saveSidebarScrollFrame() {
            sidebarScrollScheduled = false;
            saveSidebarScroll();
        });
    }, { passive: true });
    window.addEventListener("pagehide", saveSidebarScroll);
}());
