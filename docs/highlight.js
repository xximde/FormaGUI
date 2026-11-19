(function () {
    "use strict";

    const KEYWORDS = new Set([
        "auto", "break", "case", "const", "continue", "default", "do", "else",
        "enum", "extern", "for", "goto", "if", "inline", "register", "restrict",
        "return", "sizeof", "static", "struct", "switch", "typedef", "union",
        "volatile", "while", "_Static_assert", "_Alignas", "_Alignof",
        "_Atomic", "_Generic", "_Noreturn", "_Thread_local",
    ]);

    const TYPES = new Set([
        "void", "char", "short", "int", "long", "float", "double", "signed",
        "unsigned", "bool", "size_t", "ssize_t", "ptrdiff_t", "intptr_t",
        "uintptr_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t",
        "uint16_t", "uint32_t", "uint64_t", "va_list", "FILE",
    ]);

    const TOKEN_RE = /(\/\*[\s\S]*?\*\/|\/\/[^\n]*)|(#[^\n]*)|("(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')|(\b\d[\w.]*\b)|([A-Za-z_]\w*(?=\s*\())|([A-Za-z_]\w*)/g;

    function classify(identifier) {
        if (KEYWORDS.has(identifier)) {
            return "tok-kw";
        }
        if (TYPES.has(identifier)) {
            return "tok-type";
        }
        if (/^[A-Z]/.test(identifier)) {
            return "tok-type";
        }
        return null;
    }

    function classifyCall(identifier) {
        if (KEYWORDS.has(identifier)) {
            return "tok-kw";
        }
        return "tok-fn";
    }

    function appendToken(fragment, text, cls) {
        if (cls) {
            const span = document.createElement("span");
            span.className = cls;
            span.textContent = text;
            fragment.append(span);
        } else {
            fragment.append(document.createTextNode(text));
        }
    }

    function highlight(codeElement) {
        const source = codeElement.textContent;
        if (!source) {
            return;
        }
        const fragment = document.createDocumentFragment();
        let lastIndex = 0;
        TOKEN_RE.lastIndex = 0;
        let match = TOKEN_RE.exec(source);
        while (match) {
            if (match.index > lastIndex) {
                appendToken(fragment, source.slice(lastIndex, match.index), null);
            }
            const text = match[0];
            let cls = null;
            if (match[1]) {
                cls = "tok-com";
            } else if (match[2]) {
                cls = "tok-pre";
            } else if (match[3]) {
                cls = "tok-str";
            } else if (match[4]) {
                cls = "tok-num";
            } else if (match[5]) {
                cls = classifyCall(text);
            } else {
                cls = classify(text);
            }
            appendToken(fragment, text, cls);
            lastIndex = match.index + text.length;
            match = TOKEN_RE.exec(source);
        }
        if (lastIndex < source.length) {
            appendToken(fragment, source.slice(lastIndex), null);
        }
        codeElement.replaceChildren(fragment);
    }

    function looksLikeC(text) {
        return /[{}]/.test(text) || /^#\s*(include|define)\b/m.test(text);
    }

    /* Публичный хук для SPA-клиента app.js: после клиентской навигации
     * подсвечивается свежий контент; текстовые узлы не меняются, повторный
     * проход по уже подсвеченному коду идемпотентен. */
    function highlightAll(root) {
        (root || document).querySelectorAll("pre > code").forEach(function process(codeElement) {
            if (!codeElement.dataset.hl && looksLikeC(codeElement.textContent)) {
                highlight(codeElement);
                codeElement.dataset.hl = "1";
            }
        });
    }

    window.FORMA_HIGHLIGHT = { highlightAll: highlightAll };
    highlightAll(document);
}());
