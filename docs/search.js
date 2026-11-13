(function () {
    "use strict";

    const MAX_RESULTS = 25;
    const input = document.querySelector("#search-input");
    const status = document.querySelector("#search-status");
    const results = document.querySelector("#search-results");
    const searchIndex = Array.isArray(window.FORMA_SEARCH_INDEX)
        ? window.FORMA_SEARCH_INDEX
        : [];

    let activeIndex = -1;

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

    function setExpanded(expanded) {
        input.setAttribute("aria-expanded", String(expanded));
        results.hidden = !expanded;
    }

    function setActive(index) {
        const options = results.querySelectorAll(".search-result");
        activeIndex = Math.max(0, Math.min(index, options.length - 1));
        options.forEach(function markOption(option, i) {
            option.classList.toggle("active", i === activeIndex);
            option.setAttribute("aria-selected", String(i === activeIndex));
        });
        if (activeIndex >= 0 && options[activeIndex]) {
            input.setAttribute("aria-activedescendant", options[activeIndex].id);
            options[activeIndex].scrollIntoView({ block: "nearest" });
        } else {
            input.removeAttribute("aria-activedescendant");
        }
    }

    function clearActive() {
        activeIndex = -1;
        input.removeAttribute("aria-activedescendant");
    }

    function updateSearch() {
        const query = normalize(input.value);
        const queryWords = query === "" ? [] : query.split(" ");
        results.replaceChildren();
        clearActive();

        if (queryWords.length === 0) {
            status.textContent = "";
            setExpanded(false);
            return;
        }

        const matchesFromIndex = searchIndex.filter(function filterEntry(entry) {
            return matches(entry, queryWords);
        }).slice(0, MAX_RESULTS);

        status.textContent = matchesFromIndex.length === 0
            ? "Ничего не найдено"
            : matchesFromIndex.length + " результатов";

        matchesFromIndex.forEach(function addResult(entry, i) {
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
            results.append(link);
        });

        setExpanded(true);
    }

    function moveActive(step) {
        const count = results.querySelectorAll(".search-result").length;
        if (count === 0) {
            return;
        }
        const next = activeIndex === -1
            ? (step > 0 ? 0 : count - 1)
            : (activeIndex + step + count) % count;
        setActive(next);
    }

    function followActive() {
        if (activeIndex === -1) {
            return;
        }
        const option = results.querySelectorAll(".search-result")[activeIndex];
        if (option) {
            window.location.assign(option.href);
        }
    }

    function collapse() {
        clearActive();
        setExpanded(false);
    }

    function addAria() {
        input.setAttribute("role", "combobox");
        input.setAttribute("aria-expanded", "false");
        input.setAttribute("aria-controls", "search-results");
        input.setAttribute("aria-autocomplete", "list");
        results.setAttribute("role", "listbox");
        results.setAttribute("aria-label", "Результаты поиска");
        results.hidden = true;
    }

    input.addEventListener("input", updateSearch);
    input.addEventListener("focus", function revealOnFocus() {
        if (results.childElementCount > 0) {
            setExpanded(true);
        }
    });
    input.addEventListener("keydown", function handleKeys(event) {
        switch (event.key) {
            case "ArrowDown":
                event.preventDefault();
                moveActive(1);
                break;
            case "ArrowUp":
                event.preventDefault();
                moveActive(-1);
                break;
            case "Home":
                if (activeIndex !== -1) {
                    event.preventDefault();
                    setActive(0);
                }
                break;
            case "End":
                if (activeIndex !== -1) {
                    event.preventDefault();
                    setActive(results.querySelectorAll(".search-result").length - 1);
                }
                break;
            case "Enter":
                if (activeIndex !== -1) {
                    event.preventDefault();
                    followActive();
                }
                break;
            case "Escape":
                input.value = "";
                updateSearch();
                input.blur();
                break;
            case "Tab":
                collapse();
                break;
            default:
                break;
        }
    });

    document.addEventListener("keydown", function focusOnShortcut(event) {
        if ((event.ctrlKey || event.metaKey) && (event.key === "k" || event.key === "K")) {
            event.preventDefault();
            input.focus();
            input.select();
        }
    });

    document.addEventListener("click", function closeOutside(event) {
        if (!results.hidden && !results.contains(event.target) && event.target !== input) {
            collapse();
        }
    });

    addAria();
}());
