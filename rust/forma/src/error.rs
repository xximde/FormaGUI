//! Ошибки сборки/операций: зеркало `FormaUIError` + случаи самого SDK.

use crate::diag::{forma_diag_journal_snapshot, FormaDiagCategory, FormaDiagKind, FormaDiagLevel,
                FormaDiagReason, FormaDiagRecord};
use forma_sys as f;

/// Р-14: снимок diag-курсора на момент отказа. Вызывается синхронно сразу
/// после ядерного UI-вызова: любая отказная ветка `forma_ui_*` пишет минимум
/// одну ERROR-запись (`forma_ui_fail`), поэтому курсор потока (`forma_diag_error_last`,
/// latch, переживает вытеснение из кольца) несёт запись именно этого вызова.
/// Её `op_id` — op-контекст ядерной операции (forma_diag_op_begin на входе
/// forma_ui_*), отличающий записи этого вызова от чужих операций и вложенных
/// component-add. При уровне Off записи нет вовсе: error_last вернул бы
/// устаревший курсор прошлой ошибки, поэтому захват пропускается.
fn capture_diag() -> Option<FormaDiagRecord> {
    if crate::diag::forma_diag_get_level() == FormaDiagLevel::Off {
        return None;
    }
    crate::diag::forma_diag_error_last().map(|e| e.record)
}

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
    /// Паника пользовательского обработчика, удержанная трамплином: наружу через
    /// C она не выпускается, а поднимается как ошибка из `run()`/`set_ui()`.
    Panicked(String),
    /// hex-строка цвета не разобралась (`FormaColor::from_hex`).
    BadColor(String),
    /// Путь/строка с внутренним NUL: в C-строку не переводится (усёкся бы),
    /// до ядра не доходит (`FormaFont::load*` и другие загрузки по пути).
    BadPath(String),
    /// Ядро отказало во временно недоступной операции: ресурс жив, вызов
    /// можно повторить (уничтожение изображения при рендерящемся кадре группы
    /// или `destroy_pending` окна — forma_image.c:193).
    Busy,
    /// Два узла одного дерева заявлены одним именем: ядро отказало бы второму
    /// на создании, слой сообщает причину до обращения к ядру.
    DuplicateName(String),
    /// Имя занято живым виджетом прежнего дерева окна: `forma_ui_build` создаёт
    /// новый корень до замены прежнего, поэтому пересборка с тем же именем
    /// невозможна (контракт `forma_ui.h:820-825`).
    NameOccupied(String),
    /// Ядро отклонило операцию при живом ресурсе и аргументах, прошедших
    /// слойные проверки. C-контракт этих операций отвечает `bool` без
    /// диагностического кода, поэтому слой сообщает сам факт отказа; типичные
    /// причины перечислены в документации метода (несоответствие типа
    /// виджета, невалидное значение свойства, снимаемое окно/платформа).
    Rejected,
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
            Self::Panicked(_) => "handler_panic",
            Self::BadColor(_) => "bad_color",
            Self::BadPath(_) => "bad_path",
            Self::Busy => "busy",
            Self::DuplicateName(_) => "duplicate_name",
            Self::NameOccupied(_) => "name_occupied",
            Self::Rejected => "rejected",
            Self::Unknown(_) => "unknown",
        }
    }
}

impl std::fmt::Display for FormaError {
    fn fmt(&self, out: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Panicked(msg) => write!(out, "FormaGUI: паника в обработчике: {msg}"),
            Self::BadColor(s) => write!(out, "FormaGUI: цвет `{s}` не в формате #rrggbb[aa]"),
            Self::BadPath(s) => write!(out, "FormaGUI: путь `{s}` содержит внутренний NUL"),
            Self::Busy => write!(out, "FormaGUI: ресурс занят (кадр группы в рендере) — операцию можно повторить"),
            Self::DuplicateName(n) => write!(out, "FormaGUI: имя `{n}` заявлено дважды в одном дереве"),
            Self::NameOccupied(n) => write!(out, "FormaGUI: имя `{n}` занято живым виджетом прежнего дерева — пересборка требует других имён либо освобождения root"),
            Self::Rejected => write!(out, "FormaGUI: операция отклонена ядром (C-контракт отвечает bool; типичные причины — в документации метода)"),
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
    /// Потеряно ли прежнее дерево окна. Классифицируется на месте отказа:
    /// корень окна способен снять только `forma_ui_build`, и она проверяет
    /// ядерный корень после отказа (`forma_window_get_root`) — код отказа
    /// сам по себе этого не различает (отказ до установки корень хранит,
    /// а post-install-потеря приходит терминальным `ROOT_INSTALL`,
    /// forma_ui.c:1327-1328). `ui_add`/`ui_popup`/`ui_floatwin` корень
    /// окна не трогают — всегда `false`.
    pub root_lost: bool,
    /// Сообщение паники пользовательского кода, перехваченной трамплином в этом
    /// же вызове. `error` при этом остаётся ядерной классификацией отказа:
    /// паника компоненты превращается в `FORMA_UI_ERR_COMPONENT`. Поле есть и у
    /// отказа без ядерного кода (`error: Panicked`) — чтобы разбор не зависил
    /// от того, какая из двух веток сработала.
    pub panic: Option<String>,
    /// Р-14: последняя ERROR-запись diag-курсора на момент отказа
    /// (захват синхронно после ядерного вызова, см. [`capture_diag`]).
    /// Наружу отдаётся только через [`BuildFailure::diag_record`].
    pub(crate) diag: Option<FormaDiagRecord>,
}

impl BuildFailure {
    /// Из `FormaUIResult`, возвращённого ядром. Потеря корня по коду не
    /// вычисляется — операция классифицирует её сама (см. [`BuildFailure::root_lost`]).
    pub(crate) fn from_sys(r: f::FormaUIResult) -> Self {
        let error = FormaError::from_ui(r.error);
        Self {
            root_lost: false,
            error,
            kind: r.kind,
            depth: r.depth,
            child_index: r.child_index,
            panic: None,
            diag: capture_diag(),
        }
    }

    /// Отказ ядра в вызове, внутри которого трамплин перехватил панику: код
    /// остаётся классификацией отказа, а сообщение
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
            diag: None,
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

    /// Р-14 (вариант B): ядерный код — один на весь класс setter-отказов
    /// (`Property` и прочие UI-коды); различение причины — через diag-журнал.
    /// Отказавший узел ядро пишет отдельной ERROR-записью (`forma_ui_fail`,
    /// forma_ui.c:338-361: category=UI, reason — персональный код ошибки,
    /// value = child_index<<8 | depth). Возвращает запись РОВНО операции
    /// отказа: op_id захваченной записи (см. [`capture_diag`]) выдан
    /// `forma_diag_op_begin` на входе ядерного вызова, поэтому записи чужих
    /// операций — в том числе подряд идущие одинаковые отказы и операции,
    /// выполненные между отказом и чтением, — фильтром не проходят, а записи
    /// вложенных component-add несут собственный вложенный op_id. Финальная
    /// запись `UI_BUILD_FAILED` хранит в `value` сам код ошибки и отличима по
    /// reason, поэтому узловая запись находится даже когда после неё шли
    /// SECONDARY-записи и терминал. Корреляция сознательно строгая: чужая
    /// запись не подставляется, `None` (выключенное кольцо, вытеснение,
    /// слойные отказы без ядерной записи) читается как «причина недоступна»,
    /// а не как «отказа не было».
    pub fn diag_record(&self) -> Option<FormaDiagRecord> {
        let reason = self.diag_reason()?;
        let value = ((self.child_index & 0x00FF_FFFF) << 8) | (self.depth & 0xFF);
        let captured = self.diag.as_ref()?;
        let matches = |r: &FormaDiagRecord| {
            r.kind == FormaDiagKind::Error
                && r.category == FormaDiagCategory::Ui
                && r.reason == reason
                && r.value == value
        };
        // Latch-запись совпала классификацией: кольца может не быть вовсе
        // (capacity 0, shutdown) — тогда это единственный доступный источник.
        if captured.op_id != 0 && matches(captured) {
            return Some(*captured);
        }
        if captured.op_id == 0 {
            // Запись без op-контекста (thread-отказ вне операции): связать её
            // с другими записями кольца нельзя — атрибуция недостоверна.
            return None;
        }
        forma_diag_journal_snapshot().into_iter().rev().find(|r| r.op_id == captured.op_id && matches(r))
    }

    /// Персональный diag-код ядерной ошибки (`forma_ui_diag_reason`,
    /// forma_ui.c:338-355). Слойные (`Sdk*`) и неизвестные коды записи узла
    /// не имеют — ядро о них ничего не писало.
    fn diag_reason(&self) -> Option<FormaDiagReason> {
        Some(match self.error {
            FormaError::Null => FormaDiagReason::UI_ERR_NULL,
            FormaError::Kind => FormaDiagReason::UI_ERR_KIND,
            FormaError::ConfigMissing => FormaDiagReason::UI_ERR_CONFIG_MISSING,
            FormaError::Property => FormaDiagReason::UI_ERR_PROPERTY,
            FormaError::Create => FormaDiagReason::UI_ERR_CREATE,
            FormaError::Add => FormaDiagReason::UI_ERR_ADD,
            FormaError::Event => FormaDiagReason::UI_ERR_EVENT,
            FormaError::Depth => FormaDiagReason::UI_ERR_DEPTH,
            FormaError::RootKind => FormaDiagReason::UI_ERR_ROOT_KIND,
            FormaError::RootInstall => FormaDiagReason::UI_ERR_ROOT_INSTALL,
            FormaError::Component => FormaDiagReason::UI_ERR_COMPONENT,
            FormaError::Thread => FormaDiagReason::UI_ERR_THREAD,
            FormaError::Meta => FormaDiagReason::UI_ERR_META,
            _ => return None,
        })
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

    /// Обратное преобразование для трамплина компоненты: C-компонента возвращает
    /// ядро результат своего `forma_ui_add`, Rust-колбэк — `Err(BuildFailure)`;
    /// слой отдаёт классификацию отказа колбэка. Ядро на границе узла всё равно
    /// переводит любой отказ в `ERR_COMPONENT` узла (forma_ui.c:1114-1190),
    /// поэтому точность нужна слойным отказам: `Sdk*`-кода в ядре нет —
    /// `FORMA_UI_ERR_COMPONENT` (нулевой код выглядел бы успехом).
    pub(crate) fn to_sys(&self) -> f::FormaUIResult {
        let code = self.error_kernel_code();
        f::FormaUIResult {
            error: if code == f::FORMA_UI_OK { f::FORMA_UI_ERR_COMPONENT } else { code },
            kind: self.kind,
            depth: self.depth,
            child_index: self.child_index,
            root: std::ptr::null_mut(),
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
        Self { error, kind: 0, depth: 0, child_index: 0, root_lost: false, panic: None, diag: None }
    }
}

impl From<FormaError> for BuildFailure {
    fn from(e: FormaError) -> Self {
        Self { error: e, kind: 0, depth: 0, child_index: 0, root_lost: false, panic: None, diag: None }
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
