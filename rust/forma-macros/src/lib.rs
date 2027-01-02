//! `ui!` — единственный декларативный макрос FormaGUI Rust SDK: описание
//! СОДЕРЖИМОГО. Выбор операции материализации — за четырьмя оригинальными
//! операциями ядра (директива «четыре канонические операции»):
//!
//!  * `window.ui_build(ui! { … })`      — построить дерево окна;
//!  * `widget.ui_add(ui! { … })`        — добавить поддерево живому виджету;
//!  * `window.ui_popup(config, ui! { … })` — панель с содержимым;
//!  * `window.ui_floatwin(config, ui! { … })` — спутник с содержимым.
//!
//! Корневые сущности `FormaWindow`/`FormaPopup`/`FormaFloatWin` в `ui!`
//! удалены: макрос не создаёт оконных сущностей, не выбирает владельца и не
//! выбирает операцию. Первый аргумент C-операции — Rust-приёмник метода.
//!
//! Реализация только на `proc_macro` из std: syn/quote не подключены, потому что
//! установка внешних crates = изменение окружения, согласуемое владельцем.
//!
//! Грамматика узла: `Name[props] { children }`; `[]` обязательна — узел без
//! свойств пишется `FuiBox[]`. Ребёнок — узел-литерал, структурная конструкция
//! (`if`/`else`, `match`, `for`) или произвольное выражение, дающее билдер.
//! Макрос понижает `prop: expr` в метод билдера с тем же именем (имена взяты
//! из C API) и ребёнка в `.add(...)`, поэтому `ui!` и императивный API дают
//! буквально один и тот же код, а несуществующее свойство отклоняется
//! компилятором с перечислением реальных методов типа — контракт C API
//! остаётся источником истины.

extern crate proc_macro;

use proc_macro::{Delimiter, TokenStream, TokenTree};

/// Свойство `name: value` — name это имя метода билдера, value — токены как есть.
/// `events` — уже разобранные пары (вариант, обработчик) из `FuiEvents[…]`.
struct Prop {
    name: String,
    value: Vec<TokenTree>,
    events: Option<Vec<(String, String)>>,
}

/// Ребёнок узла.
enum Child {
    /// Узел-литерал грамматики.
    Node(Box<Node>),
    /// Произвольное выражение, дающее билдер: переменная, вызов, ветвление.
    Expr(String),
    /// Низложенный `for` — готовый итератор билдеров (родитель зовёт `.extend`).
    Iter(String),
}

/// Узел грамматики: имя, свойства, дети.
struct Node {
    name: String,
    props: Vec<Prop>,
    children: Vec<Child>,
}

impl Node {
    /// Цепочка конструктора и свойств.
    fn chain(&self) -> String {
        let mut s = format!("forma::{}::new()", self.name);
        for p in &self.props {
            s.push_str(&lower_prop(p));
        }
        s
    }

    /// Как дочерний узел: всегда виджет/контейнер дерева.
    fn as_expr(&self) -> String {
        let mut s = self.chain();
        for c in &self.children {
            match c {
                Child::Iter(code) => s.push_str(&format!(".extend({})", code)),
                Child::Expr(code) => s.push_str(&format!(".add({})", code)),
                Child::Node(n) => s.push_str(&format!(".add({})", n.as_expr())),
            }
        }
        s
    }
}

fn err(msg: &str) -> TokenStream {
    // Сообщение попадает в строковый литерал: переносы строк из токенов (`Group::to_string`
    // сохраняет исходную разбивку) заменяются пробелом, иначе `compile_error!` сам
    // становится синтаксической ошибкой вместо диагностики.
    let flat: String = msg.chars().map(|c| if c == '\n' || c == '\r' { ' ' } else { c }).collect();
    let esc = flat.replace('\\', "\\\\").replace('"', "\\\"");
    format!("compile_error!(\"{}\")", esc).parse().unwrap()
}

/// Разбивает поток токенов по запятым верхнего уровня (внутри групп запятые не
/// считаются). Между `| … |` (список параметров замыкания в значении свойства
/// или выражении-ребёнке) запятая тоже не разделяет: у замыкания с двумя
/// параметрами запятая стоит на верхнем уровне и без трекинга разорвала бы
/// `component: F::new(d, |p: &mut Widget, ud| …)`.
fn split_top(tts: Vec<TokenTree>) -> Vec<Vec<TokenTree>> {
    let mut out: Vec<Vec<TokenTree>> = Vec::new();
    let mut cur: Vec<TokenTree> = Vec::new();
    let mut in_closure_params = false;
    for tt in tts {
        if let TokenTree::Punct(p) = &tt {
            match p.as_char() {
                '|' => {
                    in_closure_params = !in_closure_params;
                }
                ',' if !in_closure_params => {
                    out.push(std::mem::take(&mut cur));
                    continue;
                }
                _ => {}
            }
        }
        cur.push(tt);
    }
    if !cur.is_empty() {
        out.push(cur);
    }
    out
}

fn text(tts: &[TokenTree]) -> String {
    let mut s = String::new();
    for tt in tts {
        // `Spacing::Joint` означает, что пунктуация склеена со следующим токеном
        // (`::`, `->`, `==`). Пробел между ними ломает синтаксис пути.
        if let TokenTree::Punct(p) = tt {
            if p.spacing() == proc_macro::Spacing::Joint {
                s.push(p.as_char());
                continue;
            }
        }
        s.push_str(&tt.to_string());
        s.push(' ');
    }
    s.trim().to_string()
}

/// Имя узла — один идентификатор (пути в качестве имени узла не поддерживаются).
fn read_name(tts: &[TokenTree]) -> Option<(String, usize)> {
    match tts.first() {
        Some(TokenTree::Ident(id)) => Some((id.to_string(), 1)),
        _ => None,
    }
}

fn parse_props(stream: TokenStream) -> Result<Vec<Prop>, String> {
    let tts: Vec<TokenTree> = stream.into_iter().collect();
    let mut props: Vec<Prop> = Vec::new();
    for part in split_top(tts) {
        let colon = part.iter().position(|tt| {
            matches!(tt, TokenTree::Punct(p) if p.as_char() == ':' && p.spacing() == proc_macro::Spacing::Alone)
        });
        let colon = match colon {
            Some(c) => c,
            None => return Err(format!("свойство без `:`: `{}`", text(&part))),
        };
        let name = text(&part[..colon]);
        if name.is_empty() || !name.chars().all(|c| c.is_alphanumeric() || c == '_') {
            return Err(format!("некорректное имя свойства: `{}`", name));
        }
        let value: Vec<TokenTree> = part[colon + 1..].to_vec();
        if value.is_empty() {
            return Err(format!("свойство `{}:` без значения", name));
        }
        // Дубликат имени в одном блоке: без проверки он молча понижается в
        // цепочку сеттеров, и последнее значение побеждает (PROP-MATRIX n45).
        if props.iter().any(|p| p.name == name) {
            return Err(format!("свойство `{}` указано дважды в одном узле", name));
        }
        if name == "events" {
            // `FuiEvents[on_xxx: handler, …]` разбирается здесь: неизвестное
            // имя обработчика — ошибка разбора, а не мусор в пониженном коде.
            if let Some(handlers) = parse_fui_events(&value) {
                props.push(Prop { name, value, events: Some(handlers?) });
                continue;
            }
        }
        props.push(Prop { name, value, events: None });
    }
    Ok(props)
}

// --- события: `events: FuiEvents[on_xxx: handler, …]` -----------------------

/// Все 21 вариант `FormaEventType` — PascalCase имени C-константы.
const EVENT_TYPES: &[&str] = &[
    "MouseMove", "MouseDown", "MouseUp", "MouseDoubleClick", "MouseWheel",
    "MouseEnter", "MouseLeave", "KeyDown", "KeyUp", "WindowFocus",
    "DragStart", "DragMove", "DragEnd", "TextInput", "WindowResized",
    "WindowCloseRequested", "DropFile", "DropText", "WindowMinimized",
    "WindowMaximized", "WindowRestored",
];

/// Короткие имена слотов `FormaUIEvents` (C-поля `on_move`, `on_down`, …):
/// то же событие, что полное имя типа.
const EVENT_ALIASES: &[(&str, &str)] = &[
    ("move", "MouseMove"), ("down", "MouseDown"), ("up", "MouseUp"),
    ("double_click", "MouseDoubleClick"), ("wheel", "MouseWheel"),
    ("enter", "MouseEnter"), ("leave", "MouseLeave"),
    ("drag_start", "DragStart"), ("drag_move", "DragMove"), ("drag_end", "DragEnd"),
];

fn snake_to_pascal(s: &str) -> String {
    s.split('_')
        .map(|c| {
            let mut ch = c.chars();
            match ch.next() {
                Some(f) => f.to_uppercase().collect::<String>() + ch.as_str(),
                None => String::new(),
            }
        })
        .collect()
}

/// `on_xxx` -> вариант `FormaEventType`. Полные имена — snake->Pascal
/// (`on_key_down` -> `KeyDown`); короткие слоты C — алиасы (`on_move` ->
/// `MouseMove`). Неизвестное имя — ошибка со списком допустимых.
fn event_variant(name: &str) -> Result<String, String> {
    let Some(base) = name.strip_prefix("on_") else {
        return Err(format!(
            "имя обработчика `{name}` не начинается с `on_` — допустимы {}",
            EVENT_TYPES.iter().map(|t| format!("on_{}", t.to_lowercase())).collect::<Vec<_>>().join(", ")
        ));
    };
    if let Some(t) = EVENT_TYPES.iter().find(|t| **t == snake_to_pascal(base)) {
        return Ok(t.to_string());
    }
    if let Some((_, t)) = EVENT_ALIASES.iter().find(|(a, _)| *a == base) {
        return Ok(t.to_string());
    }
    Err(format!(
        "неизвестный обработчик `on_{base}` — допустимы {}",
        EVENT_TYPES.iter().map(|t| format!("on_{}", t.to_lowercase())).collect::<Vec<_>>().join(", ")
    ))
}

/// Значение свойства `events` начинается с `FuiEvents[…]`? Возвращает пары
/// (вариант, выражение обработчика) — иначе `None` (старая форма: выражение,
/// дающее `Events`).
fn parse_fui_events(value: &[TokenTree]) -> Option<Result<Vec<(String, String)>, String>> {
    let first_is_entity = matches!(value.first(), Some(TokenTree::Ident(id)) if id.to_string() == "FuiEvents");
    if !first_is_entity {
        return None;
    }
    let Some(TokenTree::Group(g)) = value.get(1) else {
        return Some(Err("FuiEvents: после имени ожидается `[on_xxx: handler, …]`".to_string()));
    };
    if g.delimiter() != Delimiter::Bracket {
        return Some(Err("FuiEvents: после имени ожидается `[on_xxx: handler, …]`".to_string()));
    }
    Some((|| {
        let tts: Vec<TokenTree> = g.stream().into_iter().collect();
        let mut out = Vec::new();
        for part in split_top(tts) {
            let colon = part.iter().position(|tt| {
                matches!(tt, TokenTree::Punct(p) if p.as_char() == ':' && p.spacing() == proc_macro::Spacing::Alone)
            });
            let Some(colon) = colon else {
                return Err(format!("FuiEvents: обработчик без `:`: `{}`", text(&part)));
            };
            let name = text(&part[..colon]);
            let handler = text(&part[colon + 1..]);
            if handler.is_empty() {
                return Err(format!("FuiEvents: обработчик `{}` без значения", name));
            }
            out.push((event_variant(&name)?, handler));
        }
        Ok(out)
    })())
}

fn lower_prop(p: &Prop) -> String {
    if let Some(list) = &p.events {
        let mut s = ".events(forma::events::Events::new()".to_string();
        for (ev, h) in list {
            s.push_str(&format!(".on(forma::events::FormaEventType::{}, {})", ev, h));
        }
        s.push(')');
        return s;
    }
    format!(".{}({})", p.name, text(&p.value))
}

// --- дети: узлы, выражения, структурные конструкции -------------------------

fn parse_children(stream: TokenStream) -> Result<Vec<Child>, String> {
    let tts: Vec<TokenTree> = stream.into_iter().collect();
    let mut out = Vec::new();
    for part in split_top(tts) {
        out.push(parse_child(&part)?);
    }
    Ok(out)
}

/// Один ребёнок: узел-литерал (`Ident[…]`), структурная конструкция
/// (`for`/`if`/`match`) или произвольное выражение.
fn parse_child(part: &[TokenTree]) -> Result<Child, String> {
    if let Some(TokenTree::Ident(id)) = part.first() {
        match id.to_string().as_str() {
            "for" => return parse_for(part).map(Child::Iter),
            "if" => return parse_if(part).map(Child::Expr),
            "match" => return parse_match(part).map(Child::Expr),
            _ => {}
        }
        if matches!(part.get(1), Some(TokenTree::Group(g)) if g.delimiter() == Delimiter::Bracket) {
            return parse_node(part).map(|n| Child::Node(Box::new(n)));
        }
    }
    Ok(Child::Expr(text(part)))
}

/// Понижение тела ветвления/замыкания к выражению билдера.
fn lower_branch(tts: &[TokenTree]) -> Result<String, String> {
    // Блок `{ … }` раскрывается в единственного ребёнка; блок с обычным
    // Rust-выражением проходит как есть.
    if tts.len() == 1 {
        if let TokenTree::Group(g) = &tts[0] {
            if g.delimiter() == Delimiter::Brace {
                let inner: Vec<TokenTree> = g.stream().into_iter().collect();
                return lower_branch(&inner);
            }
        }
    }
    match parse_child(tts)? {
        Child::Node(n) => Ok(n.as_expr()),
        Child::Expr(code) => Ok(code),
        Child::Iter(_) => Err("for не даёт значения — итератор не узел".to_string()),
    }
}

/// `for PAT in ITER { BODY }` -> `(ITER).map(|PAT| BODY)`; в родителя идёт
/// через `.extend`. Тело — ровно один ребёнок (итератор даёт значение).
fn parse_for(part: &[TokenTree]) -> Result<String, String> {
    let in_pos = part
        .iter()
        .position(|tt| matches!(tt, TokenTree::Ident(id) if id.to_string() == "in"))
        .ok_or("for: ожидался `in`")?;
    let body_pos = part
        .iter()
        .rposition(|tt| matches!(tt, TokenTree::Group(g) if g.delimiter() == Delimiter::Brace))
        .ok_or("for: ожидалось тело `{ … }`")?;
    if body_pos != part.len() - 1 {
        return Err("for: тело должно быть последним".to_string());
    }
    let pat = text(&part[1..in_pos]);
    let iter = text(&part[in_pos + 1..body_pos]);
    if pat.is_empty() || iter.is_empty() {
        return Err("for: ожидались `паттерн in итератор` перед телом".to_string());
    }
    let body = match &part[body_pos] {
        TokenTree::Group(g) => {
            let tts: Vec<TokenTree> = g.stream().into_iter().collect();
            lower_branch(&tts)?
        }
        _ => unreachable!(),
    };
    Ok(format!("({}).map(|{}| {})", iter, pat, body))
}

/// `if COND { A } else { B }` / `else if` — оба плеча понижаются; ребёнок
/// обязан иметь значение, поэтому `else` обязателен (совпадение типов плеч —
/// ограничение самого Rust).
fn parse_if(part: &[TokenTree]) -> Result<String, String> {
    let mut i = 1;
    while i < part.len() {
        if let TokenTree::Group(g) = &part[i] {
            if g.delimiter() == Delimiter::Brace {
                break;
            }
        }
        i += 1;
    }
    if i == part.len() {
        return Err("if: ожидалась ветка `{ … }`".to_string());
    }
    let cond = text(&part[1..i]);
    if cond.is_empty() {
        return Err("if: ожидалось условие".to_string());
    }
    let a = match &part[i] {
        TokenTree::Group(g) if g.delimiter() == Delimiter::Brace => {
            let tts: Vec<TokenTree> = g.stream().into_iter().collect();
            lower_branch(&tts)?
        }
        _ => unreachable!(),
    };
    let rest = &part[i + 1..];
    match rest.first() {
        Some(TokenTree::Ident(id)) if id.to_string() == "else" => {}
        _ => {
            return Err(
                "if: требуется `else` — ребёнок обязан быть ровно одним значением".to_string(),
            )
        }
    }
    let rest = &rest[1..];
    let b = if matches!(rest.first(), Some(TokenTree::Ident(id)) if id.to_string() == "if") {
        parse_if(rest)?
    } else {
        match rest.first() {
            Some(TokenTree::Group(g)) if g.delimiter() == Delimiter::Brace => {
                let tts: Vec<TokenTree> = g.stream().into_iter().collect();
                lower_branch(&tts)?
            }
            _ => return Err("else: ожидалась ветка `{ … }` либо `else if`".to_string()),
        }
    };
    Ok(format!("if {} {{ {} }} else {{ {} }}", cond, a, b))
}

/// `match SCRUTINEE { PAT => CHILD, … }` — тела рук понижаются; полнота
/// покрытия — ограничение самого Rust.
fn parse_match(part: &[TokenTree]) -> Result<String, String> {
    let brace_pos = part
        .iter()
        .position(|tt| matches!(tt, TokenTree::Group(g) if g.delimiter() == Delimiter::Brace))
        .ok_or("match: ожидалось тело `{ … }`")?;
    if brace_pos != part.len() - 1 {
        return Err("match: тело должно быть последним".to_string());
    }
    let scrut = text(&part[1..brace_pos]);
    if scrut.is_empty() {
        return Err("match: ожидалось scrutinee".to_string());
    }
    let arms = match &part[brace_pos] {
        TokenTree::Group(g) => g.stream().into_iter().collect::<Vec<_>>(),
        _ => unreachable!(),
    };
    if arms.is_empty() {
        return Err("match: тело пусто".to_string());
    }
    let mut lowered = format!("match {} {{ ", scrut);
    for arm in split_top(arms) {
        let arrow = arm.iter().position(|tt| {
            matches!(tt, TokenTree::Punct(p) if p.as_char() == '=' && p.spacing() == proc_macro::Spacing::Joint)
        })
        .ok_or("match: в руке ожидался `=>`")?;
        if !matches!(arm.get(arrow + 1), Some(TokenTree::Punct(p)) if p.as_char() == '>') {
            return Err("match: в руке ожидался `=>`".to_string());
        }
        let pat = text(&arm[..arrow]);
        let body = lower_branch(&arm[arrow + 2..])?;
        lowered.push_str(&format!("{} => {}, ", pat, body));
    }
    lowered.push('}');
    Ok(lowered)
}

/// `Name[props]{children}` из последовательности токенов. Скобки `[]`
/// обязательны (Р-8).
fn parse_node(tts: &[TokenTree]) -> Result<Node, String> {
    let (name, used) = match read_name(tts) {
        Some(v) => v,
        None => return Err(format!("ожидалось имя узла, получено `{}`", text(tts))),
    };
    let Some(TokenTree::Group(g)) = tts.get(used) else {
        return Err(format!(
            "узел `{}` без `[props]` — скобки обязательны: `{}[props]{{children}}`, пустые свойства — `{}[]`",
            name, name, name
        ));
    };
    if g.delimiter() != Delimiter::Bracket {
        return Err(format!("узел `{}`: после имени ожидается `[props]`", name));
    }
    if name == "FuiComponent" {
        // Узел-компонента (Р-11): единственное свойство `component:
        // <FormaUIComponent>` — пара (колбэк, типизированный userdata) по
        // C-контракту FormaUIComponentFn(parent, userdata); содержимое колбэк
        // строит `parent.ui_add(ui!{…})`. Прочие имена свойств у узла нет —
        // компилятор отвергнет вызов несуществующего сеттера; детей узел не
        // принимает (у FormaUIComponentNode нет слота children).
        if let Some(TokenTree::Punct(p)) = g.stream().into_iter().next() {
            if p.as_char() == '|' {
                return Err(
                    "FuiComponent: позиционное замыкание удалено (Р-11) — используйте свойство `component`: \
                     `let c = FormaUIComponent::new(userdata, build); FuiComponent[component: c]`"
                        .to_string(),
                );
            }
        }
        let props = parse_props(g.stream())?;
        if let Some(extra) = tts.get(used + 1) {
            return Err(format!(
                "FuiComponent не принимает детей: у `FormaUIComponentNode` нет слота children, содержимое строит колбэк через `parent.ui_add` (лишний токен `{}`)",
                extra
            ));
        }
        return Ok(Node { name, props, children: Vec::new() });
    }
    let props = parse_props(g.stream())?;
    let mut children: Vec<Child> = Vec::new();
    let mut i = used + 1;
    let mut saw_brace = false;
    while i < tts.len() {
        match &tts[i] {
            TokenTree::Group(gg) if gg.delimiter() == Delimiter::Brace && !saw_brace => {
                children = parse_children(gg.stream())?;
                saw_brace = true;
            }
            other => return Err(format!("лишний токен после `{}`: `{}`", name, other)),
        }
        i += 1;
    }
    Ok(Node { name, props, children })
}

fn lower(root: &Node) -> Result<String, String> {
    match root.name.as_str() {
        "FormaWindow" => Err(
            "корень FormaWindow удалён: создание окна — императивный API (`FormaWindowConfig { .. }.create()`), содержимое — `window.ui_build(ui! { … })?`"
                .to_string(),
        ),
        "FormaPopup" => Err(
            "корень FormaPopup удалён: панель с содержимым — `window.ui_popup(FormaPopupConfig { .. }, ui! { … })?`"
                .to_string(),
        ),
        "FormaFloatWin" => Err(
            "корень FormaFloatWin удалён: спутник с содержимым — `window.ui_floatwin(FormaFloatWinConfig { .. }, ui! { … })?`"
                .to_string(),
        ),
        other => {
            if other.starts_with("Fui") || other.starts_with("FormaUI") {
                Ok(format!("forma::Tree::new({})", root.as_expr()))
            } else {
                Err(format!(
                    "неизвестная корневая сущность `{}` — узел `Fui*`/`FormaUI*`; выбор операции материализации не в `ui!`: window.ui_build / widget.ui_add / window.ui_popup / window.ui_floatwin",
                    other
                ))
            }
        }
    }
}

/// Единственный декларативный макрос SDK.
#[proc_macro]
pub fn ui(input: TokenStream) -> TokenStream {
    let tts: Vec<TokenTree> = input.into_iter().collect();
    if tts.is_empty() {
        return err("ui! требует узел содержимого: ui! { FuiBox[] { … } } — материализация через window.ui_build / widget.ui_add / window.ui_popup / window.ui_floatwin");
    }
    let root = match parse_node(&tts) {
        Ok(n) => n,
        Err(e) => return err(&format!("ui!: {}", e)),
    };
    match lower(&root) {
        Ok(code) => {
            if std::env::var("FORMA_UI_DEBUG").is_ok() {
                eprintln!("ui! => {}", code);
            }
            code.parse().unwrap_or_else(|_| err("ui!: не удалось разобрать пониженное выражение"))
        }
        Err(e) => err(&format!("ui!: {}", e)),
    }
}
