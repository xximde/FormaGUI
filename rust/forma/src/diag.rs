//! Diagnostic Journal (`forma_diag.h`): уровень, курсор ошибок потока, кольцо
//! журнала, отчёты операций.
//!
//! зеркала: `forma_diag_set_level`, `get_level`, `error_last`, `error_clear`,
//! `error_describe`, `journal_snapshot`, `journal_capacity`,
//! `journal_set_capacity`, `op_report`.
//!
//! `forma_diag_print(FILE*)` намеренно НЕ зеркалится: портативного
//! эквивалента C `FILE*` в Rust без сырых указателей нет (stdout ядра —
//! вообще вне процесса библиотеки-потребителя). Вместо него —
//! [`journal_text`]: текстовый дамп живых записей, отформатированный на
//! стороне Rust из [`journal_snapshot`] (тот же источник данных, что у
//! kernel-печатника), поэтому расхождение двух источников видно сразу.
//!
//! Памяти в API нет: все структуры — POD фиксированного размера (48 байт,
//! заверено `_Static_assert` в заголовке), все строковые отчёты
//! пишутся в буфер, который слой аллоцирует сам (двухфазный контракт
//! «запрос размера → запись»). Освобождать ядру нечего.

use forma_sys as f;
use std::vec::Vec;

/// Ёмкость кольца по умолчанию (FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT).
pub const JOURNAL_CAPACITY_DEFAULT: u32 = f::FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT;
/// Предельная ёмкость кольца (FORMA_DIAG_JOURNAL_CAPACITY_LIMIT, 5 МиБ / 48).
pub const JOURNAL_CAPACITY_LIMIT: u32 = 5242880 / 48;

/// Флаги записи (FORMA_DIAG_FLAG_*).
pub mod flags {
    /// Событие из не-owner потока.
    pub const WORKER: u8 = 0x1;
    /// Первая запись операции в журнале потока (иначе отчёт TRUNCATED).
    pub const FIRST_OF_OP: u8 = 0x2;
    pub const LATCHED: u8 = 0x4;
}

/// Уровень диагностики — зеркало `FormaDiagLevel`. Process-global,
/// работает без активного runtime.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FormaDiagLevel {
    /// Выработка отключена; курсор/кольцо обслуживают накопленное.
    Off,
    /// ERROR/CAUSE/SECONDARY (по умолчанию).
    Errors,
    /// Все виды, включая STEP/INFO.
    Full,
}

impl FormaDiagLevel {
    pub(crate) fn to_sys(self) -> f::FormaDiagLevel {
        match self {
            Self::Off => f::FORMA_DIAG_OFF,
            Self::Errors => f::FORMA_DIAG_ERRORS,
            Self::Full => f::FORMA_DIAG_FULL,
        }
    }

    /// Неизвестное C-значение => `Errors` (в ядро этот путь не попадает:
    /// setter принимает только три значения).
    pub fn from_sys(v: f::FormaDiagLevel) -> Self {
        match v {
            f::FORMA_DIAG_OFF => Self::Off,
            f::FORMA_DIAG_FULL => Self::Full,
            _ => Self::Errors,
        }
    }
}

/// Вид события — зеркало `FormaDiagKind`.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FormaDiagKind {
    Step,
    Cause,
    Error,
    Secondary,
    Info,
    /// Резерв ядра на будущее: неизвестный код сохраняется как число.
    Unknown(u8),
}

impl FormaDiagKind {
    fn from_raw(v: u8) -> Self {
        match i32::from(v) {
            f::FORMA_DIAG_KIND_STEP => Self::Step,
            f::FORMA_DIAG_KIND_CAUSE => Self::Cause,
            f::FORMA_DIAG_KIND_ERROR => Self::Error,
            f::FORMA_DIAG_KIND_SECONDARY => Self::Secondary,
            f::FORMA_DIAG_KIND_INFO => Self::Info,
            _ => Self::Unknown(v),
        }
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Step => "STEP",
            Self::Cause => "CAUSE",
            Self::Error => "ERROR",
            Self::Secondary => "SECONDARY",
            Self::Info => "INFO",
            Self::Unknown(_) => "UNKNOWN",
        }
    }
}

/// Категория подсистемы — зеркало `FormaDiagCategory`.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FormaDiagCategory {
    Lifecycle,
    Tree,
    Event,
    Render,
    Resource,
    Thread,
    Test,
    Ui,
    Popup,
    Unknown(u8),
}

impl FormaDiagCategory {
    fn from_raw(v: u8) -> Self {
        match i32::from(v) {
            f::FORMA_DIAG_CAT_LIFECYCLE => Self::Lifecycle,
            f::FORMA_DIAG_CAT_TREE => Self::Tree,
            f::FORMA_DIAG_CAT_EVENT => Self::Event,
            f::FORMA_DIAG_CAT_RENDER => Self::Render,
            f::FORMA_DIAG_CAT_RESOURCE => Self::Resource,
            f::FORMA_DIAG_CAT_THREAD => Self::Thread,
            f::FORMA_DIAG_CAT_TEST => Self::Test,
            f::FORMA_DIAG_CAT_UI => Self::Ui,
            f::FORMA_DIAG_CAT_POPUP => Self::Popup,
            _ => Self::Unknown(v),
        }
    }
}

impl FormaDiagCategory {
    pub fn name(self) -> &'static str {
        match self {
            Self::Lifecycle => "LIFECYCLE",
            Self::Tree => "TREE",
            Self::Event => "EVENT",
            Self::Render => "RENDER",
            Self::Resource => "RESOURCE",
            Self::Thread => "THREAD",
            Self::Test => "TEST",
            Self::Ui => "UI",
            Self::Popup => "POPUP",
            Self::Unknown(_) => "UNKNOWN",
        }
    }
}

/// Код причины — отдельный новый тип, чтобы не смешиваться с `u16`-полями
/// и прочими кодами (правило домена). Реестр формы: значения из
/// forma_diag.h:65-286; расширение ядра — новыми числами, `name()` для
/// неизвестного возвращает `UNKNOWN`.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Hash)]
pub struct FormaDiagReason(pub u16);

#[rustfmt::skip]
impl FormaDiagReason {
    pub const NONE: Self = Self(f::FORMA_DIAG_REASON_NONE as u16);
    pub const GENERIC_FAILED: Self = Self(f::FORMA_DIAG_REASON_GENERIC_FAILED as u16);
    pub const OOM: Self = Self(f::FORMA_DIAG_REASON_OOM as u16);
    /// Нарушение thread-affinity; `object_id` записи — id потока-нарушителя.
    pub const WRONG_THREAD: Self = Self(f::FORMA_DIAG_REASON_WRONG_THREAD as u16);
    pub const INVALID_ARG: Self = Self(f::FORMA_DIAG_REASON_INVALID_ARG as u16);
    pub const WINDOW_CREATE_BEGIN: Self = Self(f::FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN as u16);
    pub const WINDOW_CONFIG_INVALID: Self = Self(f::FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID as u16);
    pub const WINDOW_ALLOC_FAILED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED as u16);
    pub const WINDOW_RUNTIME_START_FAILED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED as u16);
    pub const WINDOW_RUNTIME_ALREADY_ACTIVE: Self = Self(f::FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE as u16);
    pub const WINDOW_LOCK_FAILED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_LOCK_FAILED as u16);
    pub const WINDOW_TREE_INIT_FAILED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED as u16);
    pub const WINDOW_PLATFORM_FAILED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED as u16);
    pub const WINDOW_CLEANUP_SECONDARY: Self = Self(f::FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY as u16);
    pub const WINDOW_TRANSPARENCY_UNAVAILABLE: Self = Self(f::FORMA_DIAG_REASON_WINDOW_TRANSPARENCY_UNAVAILABLE as u16);
    pub const POPUP_OPEN_BEGIN: Self = Self(f::FORMA_DIAG_REASON_POPUP_OPEN_BEGIN as u16);
    pub const POPUP_INVALID_ARGS: Self = Self(f::FORMA_DIAG_REASON_POPUP_INVALID_ARGS as u16);
    pub const POPUP_OVERLAY_FAILED: Self = Self(f::FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED as u16);
    pub const POPUP_ANCHOR_SYNC_FAILED: Self = Self(f::FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED as u16);
    pub const POPUP_AREA_SYNC_FAILED: Self = Self(f::FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED as u16);
    pub const POPUP_OPEN_FAILED: Self = Self(f::FORMA_DIAG_REASON_POPUP_OPEN_FAILED as u16);
    pub const UI_BUILD_BEGIN: Self = Self(f::FORMA_DIAG_REASON_UI_BUILD_BEGIN as u16);
    pub const UI_ERR_NULL: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_NULL as u16);
    pub const UI_ERR_KIND: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_KIND as u16);
    pub const UI_ERR_CONFIG_MISSING: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING as u16);
    pub const UI_ERR_PROPERTY: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_PROPERTY as u16);
    pub const UI_ERR_CREATE: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_CREATE as u16);
    pub const UI_ERR_ADD: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_ADD as u16);
    pub const UI_ERR_EVENT: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_EVENT as u16);
    pub const UI_ERR_DEPTH: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_DEPTH as u16);
    pub const UI_ERR_ROOT_KIND: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_ROOT_KIND as u16);
    pub const UI_ERR_ROOT_INSTALL: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL as u16);
    pub const UI_ERR_COMPONENT: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_COMPONENT as u16);
    pub const UI_ERR_THREAD: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_THREAD as u16);
    pub const UI_ERR_META: Self = Self(f::FORMA_DIAG_REASON_UI_ERR_META as u16);
    pub const UI_BUILD_ROLLBACK: Self = Self(f::FORMA_DIAG_REASON_UI_BUILD_ROLLBACK as u16);
    pub const UI_BUILD_FAILED: Self = Self(f::FORMA_DIAG_REASON_UI_BUILD_FAILED as u16);
    pub const WIDGET_INIT_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_INIT_FAILED as u16);
    pub const WIDGET_ADD_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_ADD_FAILED as u16);
    pub const WIDGET_DELETE_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_DELETE_FAILED as u16);
    pub const WIDGET_REPARENT_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED as u16);
    pub const WIDGET_DETACH_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_DETACH_FAILED as u16);
    pub const WIDGET_ATTACH_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED as u16);
    pub const WIDGET_DESTROY_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED as u16);
    pub const WIDGET_REORDER_FAILED: Self = Self(f::FORMA_DIAG_REASON_WIDGET_REORDER_FAILED as u16);
    pub const TREE_MUTATION_QUEUED: Self = Self(f::FORMA_DIAG_REASON_TREE_MUTATION_QUEUED as u16);
    pub const TREE_MUTATION_APPLIED: Self = Self(f::FORMA_DIAG_REASON_TREE_MUTATION_APPLIED as u16);
    pub const TREE_MUTATION_APPLY_FAILED: Self = Self(f::FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED as u16);
    pub const POST_SUBMITTED: Self = Self(f::FORMA_DIAG_REASON_POST_SUBMITTED as u16);
    pub const POST_SUBMIT_FAILED: Self = Self(f::FORMA_DIAG_REASON_POST_SUBMIT_FAILED as u16);
    pub const POST_EXECUTION_BEGIN: Self = Self(f::FORMA_DIAG_REASON_POST_EXECUTION_BEGIN as u16);
    pub const POST_EXECUTION_END: Self = Self(f::FORMA_DIAG_REASON_POST_EXECUTION_END as u16);
    pub const POST_TASK_DROPPED: Self = Self(f::FORMA_DIAG_REASON_POST_TASK_DROPPED as u16);
    pub const WINDOW_ROUNDING_IGNORED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED as u16);
    pub const WINDOW_ROLE_UNSUPPORTED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED as u16);
    pub const HIT_REGION_PUBLISH_FAILED: Self = Self(f::FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED as u16);
    pub const EVENT_BATCH_INCOMPLETE: Self = Self(f::FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE as u16);
    pub const EVENT_TEXT_DROPPED: Self = Self(f::FORMA_DIAG_REASON_EVENT_TEXT_DROPPED as u16);
    pub const SPACING_CROSS_IGNORED: Self = Self(f::FORMA_DIAG_REASON_SPACING_CROSS_IGNORED as u16);
    pub const RECYCLER_JUSTIFY_UNSUPPORTED: Self = Self(f::FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED as u16);
    pub const IMAGE_DIMENSION_LIMIT: Self = Self(f::FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT as u16);
    pub const DPI_UPDATE_FAILED: Self = Self(f::FORMA_DIAG_REASON_DPI_UPDATE_FAILED as u16);
    pub const WINDOW_SET_ROOT_REFUSED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED as u16);
    pub const EVENT_TEXT_TRUNCATED: Self = Self(f::FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED as u16);
    pub const EVENT_EDGES_SUPERSEDED: Self = Self(f::FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED as u16);
    pub const WINDOW_PHASE_REFUSED: Self = Self(f::FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED as u16);
    pub const WINDOW_WAKEUP_UNAVAILABLE: Self = Self(f::FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE as u16);
    pub const GL_CONTEXT_LOST: Self = Self(f::FORMA_DIAG_REASON_GL_CONTEXT_LOST as u16);
    pub const OVERLAY_RENDER_ROUNDS_EXCEEDED: Self = Self(f::FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED as u16);
    pub const EFFECT_BLUR_RETRY: Self = Self(f::FORMA_DIAG_REASON_EFFECT_BLUR_RETRY as u16);
    pub const OVERLAY_DEFERRED_DROPPED: Self = Self(f::FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED as u16);
    pub const DIALOG_FILTER_LIMIT: Self = Self(f::FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT as u16);
    pub const RENDER_BUFFER_LIMIT: Self = Self(f::FORMA_DIAG_REASON_RENDER_BUFFER_LIMIT as u16);
    pub const RENDER_BUFFER_OOM: Self = Self(f::FORMA_DIAG_REASON_RENDER_BUFFER_OOM as u16);
    pub const RENDER_CONVERT_PARAM: Self = Self(f::FORMA_DIAG_REASON_RENDER_CONVERT_PARAM as u16);
    pub const PIPELINE_LINEAR_FALLBACK: Self = Self(f::FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK as u16);
    /// Движок OpenGL старше 3.3 — контекст отвергнут до создания окна.
    /// `value` записи — версия в кодировке GLAD (`10001` = 1.1).
    pub const GL_VERSION_UNSUPPORTED: Self = Self(f::FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED as u16);
    pub const CLIP_RECORD_PUBLISH_FAILED: Self = Self(f::FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED as u16);
    pub const TEST_A: Self = Self(f::FORMA_DIAG_REASON_TEST_A as u16);
    pub const TEST_B: Self = Self(f::FORMA_DIAG_REASON_TEST_B as u16);
    pub const TEST_C: Self = Self(f::FORMA_DIAG_REASON_TEST_C as u16);

    pub const fn raw(self) -> u16 { self.0 }

    /// Имя реестра (без префикса `FORMA_DIAG_REASON_`). Ядро печатает те же
    /// имена в `op_report`/`error_describe`; здесь имя нужно для Rust-дампа.
    pub fn name(self) -> &'static str {
        match self.0 {
            0 => "NONE", 1 => "GENERIC_FAILED", 2 => "OOM", 3 => "WRONG_THREAD",
            4 => "INVALID_ARG", 10 => "WINDOW_CREATE_BEGIN", 11 => "WINDOW_CONFIG_INVALID",
            12 => "WINDOW_ALLOC_FAILED", 13 => "WINDOW_RUNTIME_START_FAILED",
            14 => "WINDOW_RUNTIME_ALREADY_ACTIVE", 15 => "WINDOW_LOCK_FAILED",
            16 => "WINDOW_TREE_INIT_FAILED", 17 => "WINDOW_PLATFORM_FAILED",
            18 => "WINDOW_CLEANUP_SECONDARY", 19 => "WINDOW_TRANSPARENCY_UNAVAILABLE",
            20 => "POPUP_OPEN_BEGIN", 21 => "POPUP_INVALID_ARGS", 22 => "POPUP_OVERLAY_FAILED",
            23 => "POPUP_ANCHOR_SYNC_FAILED", 24 => "POPUP_AREA_SYNC_FAILED",
            25 => "POPUP_OPEN_FAILED", 30 => "UI_BUILD_BEGIN", 31 => "UI_ERR_NULL",
            32 => "UI_ERR_KIND", 33 => "UI_ERR_CONFIG_MISSING", 34 => "UI_ERR_PROPERTY",
            35 => "UI_ERR_CREATE", 36 => "UI_ERR_ADD", 37 => "UI_ERR_EVENT", 38 => "UI_ERR_DEPTH",
            39 => "UI_ERR_ROOT_KIND", 40 => "UI_ERR_ROOT_INSTALL", 41 => "UI_ERR_COMPONENT",
            42 => "UI_ERR_THREAD", 43 => "UI_ERR_META", 44 => "UI_BUILD_ROLLBACK",
            45 => "UI_BUILD_FAILED", 50 => "WIDGET_INIT_FAILED", 51 => "WIDGET_ADD_FAILED",
            52 => "WIDGET_DELETE_FAILED", 53 => "WIDGET_REPARENT_FAILED",
            54 => "WIDGET_DETACH_FAILED", 55 => "WIDGET_ATTACH_FAILED",
            56 => "WIDGET_DESTROY_FAILED", 57 => "WIDGET_REORDER_FAILED",
            58 => "TREE_MUTATION_QUEUED", 59 => "TREE_MUTATION_APPLIED",
            60 => "TREE_MUTATION_APPLY_FAILED", 70 => "POST_SUBMITTED",
            71 => "POST_SUBMIT_FAILED", 72 => "POST_EXECUTION_BEGIN",
            73 => "POST_EXECUTION_END", 74 => "POST_TASK_DROPPED",
            75 => "WINDOW_ROUNDING_IGNORED", 76 => "WINDOW_ROLE_UNSUPPORTED",
            77 => "HIT_REGION_PUBLISH_FAILED", 78 => "EVENT_BATCH_INCOMPLETE",
            79 => "EVENT_TEXT_DROPPED", 80 => "SPACING_CROSS_IGNORED",
            81 => "RECYCLER_JUSTIFY_UNSUPPORTED", 82 => "IMAGE_DIMENSION_LIMIT",
            83 => "DPI_UPDATE_FAILED", 84 => "WINDOW_SET_ROOT_REFUSED",
            85 => "EVENT_TEXT_TRUNCATED", 86 => "EVENT_EDGES_SUPERSEDED",
            87 => "WINDOW_PHASE_REFUSED", 88 => "WINDOW_WAKEUP_UNAVAILABLE",
            89 => "GL_CONTEXT_LOST", 90 => "OVERLAY_RENDER_ROUNDS_EXCEEDED",
            91 => "EFFECT_BLUR_RETRY", 92 => "OVERLAY_DEFERRED_DROPPED",
            93 => "DIALOG_FILTER_LIMIT", 94 => "RENDER_BUFFER_LIMIT",
            95 => "RENDER_BUFFER_OOM", 96 => "RENDER_CONVERT_PARAM",
            97 => "PIPELINE_LINEAR_FALLBACK", 98 => "GL_VERSION_UNSUPPORTED",
            99 => "CLIP_RECORD_PUBLISH_FAILED",
            100 => "TEST_A", 101 => "TEST_B", 102 => "TEST_C",
            _ => "UNKNOWN",
        }
    }
}

/// Причина отказа структурной операции — зеркало `FormaDiagCause` (смысл
/// числа в `FormaDiagRecord::value` для WIDGET_*/POST_SUBMIT_FAILED).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FormaDiagCause {
    None,
    InvalidArgs,
    Lifecycle,
    ParentInvalid,
    NotInTree,
    PendingDelete,
    RootForbidden,
    Cycle,
    Oom,
    ObjectId,
    Depth,
    TreeRejected,
    Unknown(u32),
}

impl FormaDiagCause {
    /// Расшифровка `FormaDiagRecord::value` для структурных отказов.
    pub fn from_value(v: u32) -> Self {
        match v {
            0 => Self::None,
            1 => Self::InvalidArgs,
            2 => Self::Lifecycle,
            3 => Self::ParentInvalid,
            4 => Self::NotInTree,
            5 => Self::PendingDelete,
            6 => Self::RootForbidden,
            7 => Self::Cycle,
            8 => Self::Oom,
            9 => Self::ObjectId,
            10 => Self::Depth,
            11 => Self::TreeRejected,
            other => Self::Unknown(other),
        }
    }
}

/// Живая копия kernel-записи (POD 48 байт -> owned Rust-структура с
/// типизированными полями).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FormaDiagRecord {
    pub seq: u64,
    pub op_id: u64,
    pub parent_op_id: u64,
    /// ObjectId объекта-контекста; для WRONG_THREAD — id потока-нарушителя.
    pub object_id: u64,
    pub value: u32,
    pub timestamp_ms: u32,
    pub reason: FormaDiagReason,
    pub kind: FormaDiagKind,
    pub category: FormaDiagCategory,
    pub flags: u8,
}

impl FormaDiagRecord {
    fn from_sys(r: f::FormaDiagRecord) -> Self {
        Self {
            seq: r.seq,
            op_id: r.op_id,
            parent_op_id: r.parent_op_id,
            object_id: r.object_id,
            value: r.value,
            timestamp_ms: r.timestamp_ms,
            reason: FormaDiagReason(r.reason),
            kind: FormaDiagKind::from_raw(r.kind),
            category: FormaDiagCategory::from_raw(r.category),
            flags: r.flags,
        }
    }

    pub fn is_worker(&self) -> bool { self.flags & flags::WORKER != 0 }
    pub fn is_first_of_op(&self) -> bool { self.flags & flags::FIRST_OF_OP != 0 }
    pub fn is_latched(&self) -> bool { self.flags & flags::LATCHED != 0 }
}

/// Последняя ошибка потока — зеркало `FormaDiagError` (полная копия записи,
/// переживает вытеснение из кольца).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct FormaDiagError {
    pub record: FormaDiagRecord,
    /// Запись ещё жива в кольце: полный контекст доступен через [`op_report`].
    pub detail_available: bool,
}

/// `forma_diag_set_level`.
pub fn set_level(level: FormaDiagLevel) {
    unsafe { f::forma_diag_set_level(level.to_sys()) };
}

/// `forma_diag_get_level`.
pub fn get_level() -> FormaDiagLevel {
    FormaDiagLevel::from_sys(unsafe { f::forma_diag_get_level() })
}

/// `forma_diag_error_last`: последняя ERROR-запись ТЕКУЩЕГО потока.
/// `None` — ошибки нет (ни записей, был clear, либо курсор недоступен).
pub fn error_last() -> Option<FormaDiagError> {
    let mut out = f::FormaDiagError::default();
    if !unsafe { f::forma_diag_error_last(std::ptr::from_mut(&mut out)) } {
        return None;
    }
    Some(FormaDiagError { record: FormaDiagRecord::from_sys(out.record), detail_available: out.detail_available })
}

/// `forma_diag_error_clear`.
pub fn error_clear() {
    unsafe { f::forma_diag_error_clear() };
}

/// Двухфазный контракт kernel-форматтеров: `f(NULL, 0)` — запрос размера,
/// положительный возврат — полный размер без NUL; затем запись в owned буфер
/// с повтором при рассинхроне (кольцо/курсор меняются). NUL в буфере всегда есть.
fn read_report(mut call: impl FnMut(*mut std::os::raw::c_char, usize) -> usize) -> String {
    let mut need = call(std::ptr::null_mut(), 0);
    for _ in 0..3 {
        if need == 0 {
            return String::new();
        }
        let mut buf = vec![0u8; need + 1];
        let ret = call(buf.as_mut_ptr() as *mut std::os::raw::c_char, buf.len());
        if ret == 0 {
            return String::new();
        }
        if ret <= need {
            buf.truncate(ret);
            return String::from_utf8_lossy(&buf).into_owned();
        }
        need = ret;
    }
    // Так и не сошлось (кольцо активно меняется): возвращаем усечённый снимок.
    let mut buf = vec![0u8; need + 1];
    let ret = call(buf.as_mut_ptr() as *mut std::os::raw::c_char, buf.len());
    let cut = ret.min(need);
    buf.truncate(cut);
    String::from_utf8_lossy(&buf).into_owned()
}

/// `forma_diag_error_describe`: читаемое описание последней ошибки потока
/// (работает до runtime_start и после shutdown). Пусто — ошибки нет.
pub fn error_describe() -> String {
    read_report(|b, c| unsafe { f::forma_diag_error_describe(b, c) })
}

/// `forma_diag_journal_snapshot`: живые записи кольца от старейшей к
/// новейшей. Пусто — кольца нет (до runtime_start, после shutdown, capacity 0).
pub fn journal_snapshot() -> Vec<FormaDiagRecord> {
    let cap = journal_capacity() as usize;
    if cap == 0 {
        return Vec::new();
    }
    let mut buf: Vec<f::FormaDiagRecord> = vec![f::FormaDiagRecord::default(); cap];
    let n = unsafe { f::forma_diag_journal_snapshot(buf.as_mut_ptr(), cap) };
    let n = n.min(cap);
    buf.truncate(n);
    buf.into_iter().map(FormaDiagRecord::from_sys).collect()
}

/// `forma_diag_journal_capacity`: фактическая ёмкость кольца (0 — хранилища нет).
pub fn journal_capacity() -> u32 {
    unsafe { f::forma_diag_journal_capacity() }
}

/// `forma_diag_journal_set_capacity`: 0 отключает хранилище,
/// `> JOURNAL_CAPACITY_LIMIT` — false без изменений; без активного runtime — false.
pub fn journal_set_capacity(capacity: u32) -> bool {
    unsafe { f::forma_diag_journal_set_capacity(capacity) }
}

/// `forma_diag_op_report`: читаемый отчёт операции по `op_id` (пусто — 0,
/// операция не найдена или кольцо отсутствует).
pub fn op_report(op_id: u64) -> String {
    read_report(|b, c| unsafe { f::forma_diag_op_report(op_id, b, c) })
}

/// Замена `forma_diag_print(FILE*)` (см. docs-mod): Rust-форматированный
/// дамп живого кольца + ёмкости. Тот же источник записей, другой форматтер;
/// статистика вытеснений в ядре непублична, в дамп не входит.
pub fn journal_text() -> String {
    let recs = journal_snapshot();
    let mut out = String::with_capacity(recs.len() * 96 + 64);
    out.push_str("FormaGUI Diagnostic Journal\n");
    out.push_str(&format!("Capacity: {}\nRecords: {}\n", journal_capacity(), recs.len()));
    for r in &recs {
        out.push_str(&format!(
            "  [{}] {} {} op={} obj={} value={} ts={} flags=0x{:02X}\n",
            r.seq,
            r.kind.name(),
            r.reason.name(),
            r.op_id,
            r.object_id,
            r.value,
            r.timestamp_ms,
            r.flags,
        ));
    }
    out
}
