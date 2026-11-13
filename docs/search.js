(function () {
    "use strict";

    const input = document.querySelector("#search-input");
    const status = document.querySelector("#search-status");
    const results = document.querySelector("#search-results");
    const searchIndex = Array.isArray(window.FORMA_SEARCH_INDEX)
        ? window.FORMA_SEARCH_INDEX
        : [];

    function normalize(value) {
        return value.toLocaleLowerCase("ru-RU").replace(/\s+/g, " ").trim();
    }

    function matches(entry, queryWords) {
        const searchText = normalize(entry.title + " " + entry.text + " " + entry.kind);
        return queryWords.every(function containsWord(word) {
            return searchText.includes(word);
        });
    }

    function updateSearch() {
        const query = normalize(input.value);
        const queryWords = query === "" ? [] : query.split(" ");
        results.replaceChildren();

        if (queryWords.length === 0) {
            status.textContent = "";
            return;
        }

        const matchesFromIndex = searchIndex.filter(function filterEntry(entry) {
            return matches(entry, queryWords);
        }).slice(0, 25);

        status.textContent = matchesFromIndex.length === 0
            ? "Ничего не найдено"
            : matchesFromIndex.length + " результатов";

        matchesFromIndex.forEach(function addResult(entry) {
            const link = document.createElement("a");
            link.className = "search-result";
            link.href = entry.url;

            const title = document.createElement("strong");
            title.textContent = entry.title;
            const kind = document.createElement("small");
            kind.textContent = entry.kind;

            link.append(title, kind);
            results.append(link);
        });
    }

    input.addEventListener("input", updateSearch);
    input.addEventListener("keydown", function clearOnEscape(event) {
        if (event.key === "Escape") {
            input.value = "";
            updateSearch();
            input.blur();
        }
    });
}());
