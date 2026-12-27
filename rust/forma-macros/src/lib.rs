//! `ui!` — единственный декларатный макрос FormaGUI Rust SDK.
//!
//! Реализация только на `proc_macro` из std: syn/quote не подключены, потому что
//! установка внешних crates = изменение окружения, согласуемое владельцем.
//!
//! Грамматика (одна для всех корневых сущностей):
//!
//! ```text
//! ui! { Root[prop: expr, …] { Child[…]{…}, Child[…], … } }
//! ```
//!
//! Макрос не знает ничего о семантике свойств: он понижает `prop: expr` в метод
//! билдера с тем же именем (имена взяты из C API) и `child` в `.add(child)`.
//! Поэтому `ui!` и императивный API дают буквально один и тот же код,
//! а несуществующее свойство отклоняется компилятором с перечислением реальных
//! методов типа — контракт C API остаётся источником истины.
//!
//! Корневая сущность определяет результирующий тип:
//!  * `FormaWindow[…]`   -> `FormaWindow`
//!  * `FormaPopup[…]`    -> `FormaPopup` (свойство `window:` — носитель, как первый аргумент `forma_popup_create`)
//!  * узел `Fui*`/контейнер -> `Tree` (для `window.set_ui(tree)`)

extern crate proc_macro;

use proc_macro::{Delimiter, TokenStream, TokenTree};

/// Свойство `name: expr` — name это имя метода билдера, expr — токены как есть.
struct Prop {
    name: String,
    value: String,
}

/// Узел грамматики: имя, свойства, дети.
struct Node {
    name: String,
    props: Vec<Prop>,
    children: Vec<Node>,
}

impl Node {
    /// Вызов конструктора билдера: `forma::FormaWindowConfig::new()` и т. п.
    fn ctor(&self) -> String {
        match self.name.as_str() {
            "FormaWindow" => "forma::FormaWindowConfig::new()".to_string(),
            "FormaPopup" => "forma::FormaPopupConfig::new()".to_string(),
            other => format!("forma::{}::new()", other),
        }
    }

    /// Цепочка свойств.
    fn chain(&self) -> String {
        let mut s = self.ctor();
        for p in &self.props {
            s.push_str(&format!(".{}({})", p.name, p.value));
        }
        s
    }

    /// Как дочерний узел: всегда виджет/контейнер дерева.
    fn as_child(&self) -> String {
        let mut s = self.chain();
        for c in &self.children {
            s.push_str(&format!(".add({})", c.as_child()));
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

/// Разбивает поток токенов по запятым верхнего уровня (внутри групп запятые не считаются).
fn split_top(tts: Vec<TokenTree>) -> Vec<Vec<TokenTree>> {
    let mut out: Vec<Vec<TokenTree>> = Vec::new();
    let mut cur: Vec<TokenTree> = Vec::new();
    for tt in tts {
        if let TokenTree::Punct(p) = &tt {
            if p.as_char() == ',' {
                out.push(std::mem::take(&mut cur));
                continue;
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
        let value = text(&part[colon + 1..]);
        if value.is_empty() {
            return Err(format!("свойство `{}:` без значения", name));
        }
        // Дубликат имени в одном блоке: без проверки он молча понижаётся в
        // цепочку сеттеров, и последнее значение побеждает (PROP-MATRIX n45).
        if props.iter().any(|p| p.name == name) {
            return Err(format!("свойство `{}` указано дважды в одном узле", name));
        }
        props.push(Prop { name, value });
    }
    Ok(props)
}

fn parse_children(stream: TokenStream) -> Result<Vec<Node>, String> {
    let tts: Vec<TokenTree> = stream.into_iter().collect();
    let mut out = Vec::new();
    for part in split_top(tts) {
        out.push(parse_node(&part)?);
    }
    Ok(out)
}

/// `Name[props]{children}` из последовательности токенов.
fn parse_node(tts: &[TokenTree]) -> Result<Node, String> {
    let (name, used) = match read_name(tts) {
        Some(v) => v,
        None => return Err(format!("ожидалось имя узла, получено `{}`", text(tts))),
    };
    let mut props: Vec<Prop> = Vec::new();
    let mut children: Vec<Node> = Vec::new();
    let mut i = used;
    let mut saw_bracket = false;
    let mut saw_brace = false;
    while i < tts.len() {
        match &tts[i] {
            TokenTree::Group(g) if g.delimiter() == Delimiter::Bracket && !saw_bracket => {
                props = parse_props(g.stream())?;
                saw_bracket = true;
            }
            TokenTree::Group(g) if g.delimiter() == Delimiter::Brace && !saw_brace => {
                children = parse_children(g.stream())?;
                saw_brace = true;
            }
            other => return Err(format!("лишний токен после `{}`: `{}`", name, other)),
        }
        i += 1;
    }
    Ok(Node { name, props, children })
}

fn take_prop(node: &Node, name: &str) -> Option<String> {
    node.props.iter().find(|p| p.name == name).map(|p| p.value.clone())
}

fn lower(root: &Node) -> Result<String, String> {
    match root.name.as_str() {
        "FormaWindow" => {
            if root.children.len() != 1 {
                return Err(format!(
                    "FormaWindow требует ровно один корневой контейнер, найдено {}",
                    root.children.len()
                ));
            }
            Ok(format!(
                "{}.build(forma::Tree::new({}))",
                root.chain(),
                root.children[0].as_child()
            ))
        }
        "FormaPopup" => {
            let host = match take_prop(root, "window") {
                Some(h) => h,
                None => {
                    return Err(
                        "FormaPopup требует свойство `window:` — носитель попапа (первый аргумент forma_popup_create)".to_string(),
                    )
                }
            };
            if root.children.len() != 1 {
                return Err("FormaPopup требует ровно один корневой контейнер".to_string());
            }
            let mut cfg = "forma::FormaPopupConfig::new()".to_string();
            for p in &root.props {
                if p.name == "window" {
                    continue;
                }
                cfg.push_str(&format!(".{}({})", p.name, p.value));
            }
            Ok(format!(
                "forma::FormaPopup::build(&mut {}, {}, forma::Tree::new({}))",
                host,
                cfg,
                root.children[0].as_child()
            ))
        }
        "FormaFloatWin" => Err(
            "корень FormaFloatWin пока не понижается: форма требует согласования, используйте FormaWindow::floatwin"
                .to_string(),
        ),
        other => {
            if other.starts_with("Fui") || other.starts_with("FormaUI") {
                let mut s = root.chain();
                for c in &root.children {
                    s.push_str(&format!(".add({})", c.as_child()));
                }
                Ok(format!("forma::Tree::new({})", s))
            } else {
                Err(format!("неизвестная корневая сущность `{}`", other))
            }
        }
    }
}

/// Единственный декларатный макрос SDK.
#[proc_macro]
pub fn ui(input: TokenStream) -> TokenStream {
    let tts: Vec<TokenTree> = input.into_iter().collect();
    if tts.is_empty() {
        return err("ui! требует корневую сущность: ui! { FormaWindow[…] { … } }");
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
