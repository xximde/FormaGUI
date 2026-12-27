//! Ошибки сборки/операций: зеркало `FormaUIError` + случаи самого SDK.

use forma_sys as f;

/// Код отказа. `Ui*`-варианты повторяют `FormaUIError` 1:1 (forma_ui.h:96-120);
/// варианты `Sdk*` возникают до входа в ядро — ядро о них ничего не знает.
#[derive(Clone, PartialEq, Eq, Debug)]
pub enum FormaError {
    Null,
    Kind,
    ConfigMissing,
    Property,
    Create,
    Add,
    Event,
    Depth,
    RootKind,
    RootInstall,
    Component,
    Thread,
    Meta,
    Unknown(i32),
    /// Дескриптор указывает на уже уничтоженный виджет/шрифт/изображение.
    Stale,
    /// Отказ после установки корня: `forma_ui_build` не атомарна, поэтому к
    /// моменту отказа прежнее дерево уже снято, а нового нет.
    RootLost,
    /// Паника пользовательского обработчика, удержанная трамплином: наружу через
    /// C она не выпускается, а поднимается как ошибка из `run()`/`set_ui()`.
    Panicked(String),
    /// Имя виджета попало в зарезервированный SDK префикс `__fui_` (пространство
    /// автоматических имён) либо не проходит грамматику ядра `^[a-z0-9_]+$`.
    /// Проверка слоя, а не ядра: ядро дубликаты запрещает, но префикс не резервирует.
    ReservedName(String),
    /// hex-строка цвета не разобралась (`FormaColor::from_hex`).
    BadColor(String),
    /// Два узла одного дерева заявлены одним именем: ядро отказало бы второму
    /// на создании, слой сообщает причину до обращения к ядру.
    DuplicateName(String),
    /// Имя занято живым виджетом прежнего дерева окна: `forma_ui_build` создаёт
    /// новый корень до замены прежнего, поэтому пересборка с тем же именем
    /// невозможна (контракт `forma_ui.h:820-825`).
    NameOccupied(String),
}

impl FormaError {
    pub(crate) fn from_ui(e: f::FormaUIError) -> Self {
        match e {
            f::FORMA_UI_ERR_NULL => Self::Null,
            f::FORMA_UI_ERR_KIND => Self::Kind,
            f::FORMA_UI_ERR_CONFIG_MISSING => Self::ConfigMissing,
            f::FORMA_UI_ERR_PROPERTY => Self::Property,
            f::FORMA_UI_ERR_CREATE => Self::Create,
            f::FORMA_UI_ERR_ADD => Self::Add,
            f::FORMA_UI_ERR_EVENT => Self::Event,
            f::FORMA_UI_ERR_DEPTH => Self::Depth,
            f::FORMA_UI_ERR_ROOT_KIND => Self::RootKind,
            f::FORMA_UI_ERR_ROOT_INSTALL => Self::RootInstall,
            f::FORMA_UI_ERR_COMPONENT => Self::Component,
            f::FORMA_UI_ERR_THREAD => Self::Thread,
            f::FORMA_UI_ERR_META => Self::Meta,
            other => Self::Unknown(other),
        }
    }

    /// Имя ядра (`forma_ui_error_name`) — для `Unknown` и `Sdk*` своё.
    pub fn name(&self) -> &'static str {
        match self {
            Self::Null => "null",
            Self::Kind => "kind",
            Self::ConfigMissing => "config_missing",
            Self::Property => "property",
            Self::Create => "create",
            Self::Add => "add",
            Self::Event => "event",
            Self::Depth => "depth",
            Self::RootKind => "root_kind",
            Self::RootInstall => "root_install",
            Self::Component => "component",
            Self::Thread => "thread",
            Self::Meta => "meta",
            Self::Stale => "stale_handle",
            Self::RootLost => "root_lost",
            Self::Panicked(_) => "handler_panic",
            Self::ReservedName(_) => "reserved_name",
            Self::BadColor(_) => "bad_color",
            Self::DuplicateName(_) => "duplicate_name",
            Self::NameOccupied(_) => "name_occupied",
            Self::Unknown(_) => "unknown",
        }
    }

    /// Был ли отказ таким, после которого окно осталось без корня.
    /// Ядро документально отвечает «да» для отказов валидации до установки и
    /// для отказов после установки (forma_ui.h:827-838).
    pub fn root_lost(&self) -> bool {
        matches!(
            self,
            Self::Property | Self::Add | Self::Event | Self::Depth | Self::RootKind
                | Self::Component | Self::Meta | Self::RootLost
        )
    }
}

impl std::fmt::Display for FormaError {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Panicked(msg) => write!(out, "FormaGUI: паника в обработчике: {msg}"),
            Self::ReservedName(n) => write!(out, "FormaGUI: имя `{n}` зарезервировано SDK (префикс `__fui_`)"),
            Self::BadColor(s) => write!(out, "FormaGUI: цвет `{s}` не в формате #rrggbb[aa]"),
            Self::DuplicateName(n) => write!(out, "FormaGUI: имя `{n}` заявлено дважды в одном дереве"),
            Self::NameOccupied(n) => write!(out, "FormaGUI: имя `{n}` занято живым виджетом прежнего дерева — пересборка требует других имён либо освобождения root"),
            other => write!(out, "FormaGUI: {}", other.name()),
        }
    }
}

impl std::error::Error for FormaError {}

/// Результат операции SDK.
pub type FormaResult<T> = Result<T, FormaError>;

/// Отказ `forma_ui_build`/`forma_ui_add` вместе с узлом, его вызвавшим.
#[derive(Clone, Debug)]
pub struct BuildFailure {
    pub error: FormaError,
    /// `FormaUIKind` узла из `FormaUIResult.kind`.
    pub kind: i32,
    pub depth: u32,
    pub child_index: u32,
    /// Потеряно ли прежнее дерево (см. `FormaError::root_lost`).
    pub root_lost: bool,
    /// Сообщение паники пользовательского кода, перехваченной трамплином в этом
    /// же вызове. `error` при этом остаётся ядерной классификацией отказа:
    /// паника компоненты превращается в `FORMA_UI_ERR_COMPONENT`, и именно по
    /// коду ядра слой вычисляет `root_lost`. Поле есть и у отказа без
    /// ядерного кода (`error: Panicked`) — чтобы разбор не зависил от того,
    /// какая из двух веток сработала.
    pub panic: Option<String>,
}

impl BuildFailure {
    /// Из `FormaUIResult`, возвращённого ядром.
    pub(crate) fn from_sys(r: f::FormaUIResult) -> Self {
        let error = FormaError::from_ui(r.error);
        Self {
            root_lost: error.root_lost(),
            error,
            kind: r.kind,
            depth: r.depth,
            child_index: r.child_index,
            panic: None,
        }
    }

    /// Отказ ядра в вызове, внутри которого трамплин перехватил панику: код
    /// остаётся классификацией (по нему считается `root_lost`), а сообщение
    /// уходит в `panic`. Снятие флага обязательно здесь же — иначе паника
    /// этого вызова была бы поднята как отказ следующего, успешного.
    pub(crate) fn from_sys_capturing_panic(r: f::FormaUIResult) -> Self {
        let mut f = Self::from_sys(r);
        f.panic = crate::node::first_panic();
        f
    }

    /// Паника при успешно вернувшимся ядре: ядерного кода нет, поэтому причиной
    /// становится сама паника.
    pub(crate) fn panicked(msg: String) -> Self {
        Self {
            error: FormaError::Panicked(msg.clone()),
            kind: 0,
            depth: 0,
            child_index: 0,
            root_lost: false,
            panic: Some(msg),
        }
    }

    /// Имя ошибки на стороне ядра (`forma_ui_error_name`).
    pub fn kernel_name(&self) -> String {
        unsafe {
            let p = f::forma_ui_error_name(self.error_kernel_code());
            if p.is_null() {
                return self.error.name().to_string();
            }
            std::ffi::CStr::from_ptr(p).to_string_lossy().into_owned()
        }
    }

    fn error_kernel_code(&self) -> f::FormaUIError {
        match self.error {
            FormaError::Null => f::FORMA_UI_ERR_NULL,
            FormaError::Kind => f::FORMA_UI_ERR_KIND,
            FormaError::ConfigMissing => f::FORMA_UI_ERR_CONFIG_MISSING,
            FormaError::Property => f::FORMA_UI_ERR_PROPERTY,
            FormaError::Create => f::FORMA_UI_ERR_CREATE,
            FormaError::Add => f::FORMA_UI_ERR_ADD,
            FormaError::Event => f::FORMA_UI_ERR_EVENT,
            FormaError::Depth => f::FORMA_UI_ERR_DEPTH,
            FormaError::RootKind => f::FORMA_UI_ERR_ROOT_KIND,
            FormaError::RootInstall => f::FORMA_UI_ERR_ROOT_INSTALL,
            FormaError::Component => f::FORMA_UI_ERR_COMPONENT,
            FormaError::Thread => f::FORMA_UI_ERR_THREAD,
            FormaError::Meta => f::FORMA_UI_ERR_META,
            FormaError::Unknown(c) => c,
            _ => f::FORMA_UI_ERR_NULL,
        }
    }
}

impl std::fmt::Display for BuildFailure {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(
            out,
            "FormaGUI: сборка отклонена ({}), kind={}, depth={}, child={}, root_lost={}{}",
            self.error.name(),
            self.kind,
            self.depth,
            self.child_index,
            self.root_lost,
            match &self.panic {
                Some(msg) => format!(", panic={msg:?}"),
                None => String::new(),
            }
        )
    }
}

impl std::error::Error for BuildFailure {}

/// Отказ, у которого нет build-контекста: создание окна, попапа, шрифта.
/// `kind/depth/child_index` остаются нулевыми, значим только `error`.
/// Нужен, чтобы `FormaWindowConfig::build()` (создание + сборка) отдавал
/// один тип ошибки вместо двух.
impl BuildFailure {
    /// Отказ уровня SDK (не ядра): поля ядра не заполнены, контекст в `error`.
    pub(crate) fn layer(error: FormaError) -> Self {
        Self { error, kind: 0, depth: 0, child_index: 0, root_lost: false, panic: None }
    }
}

impl From<FormaError> for BuildFailure {
    fn from(e: FormaError) -> Self {
        Self { error: e, kind: 0, depth: 0, child_index: 0, root_lost: false, panic: None }
    }
}

/// Сужение для `?` в функциях, возвращающих `FormaResult`: build-контекст
/// (`kind`/`depth`/`child_index`) при этом теряется, поэтому для разбора
/// «кто именно в дереве отказал» матчится сам `BuildFailure`.
impl From<BuildFailure> for FormaError {
    fn from(f: BuildFailure) -> Self {
        f.error
    }
}
