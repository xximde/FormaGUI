//! forma-sys: зеркало публичного C API FormaGUI (безопасность: none, ABI only).
//! Сгенерировано rust/tools/sysgen.py — НЕ править руками; правки в генераторе.
//! Проверка соответствия: rust/tools/abi_diff.py по дампам rust/tools/abi_probe.c
//! и rust/forma-sys/examples/abi_dump.rs (обе программы генерирует abigen.py).
#![allow(non_camel_case_types, non_upper_case_globals, dead_code, non_snake_case)]
#![allow(clippy::all)]
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaBoxConfig {
    pub forma_reserved: bool,
    pub direction: FormaDirection,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub spacing: FormaSpacing,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub name: FormaString,
    pub justify: FormaJustify,
}
impl Default for FormaBoxConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaButtonClickFn = Option<unsafe extern "C" fn(*mut FormaWidget, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaButtonConfig {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub text_color: FormaColor,
    pub hover_text_color: FormaColor,
    pub active_text_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub overflow: FormaTextOverflow,
    pub disabled: FormaBool,
    pub effects: FormaEffects,
    pub on_click: FormaButtonClickFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaButtonConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaCheckboxChangeFn = Option<unsafe extern "C" fn(*mut FormaWidget, bool, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaCheckboxConfig {
    pub forma_reserved: bool,
    pub checked: FormaBool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub checked_background: FormaColor,
    pub mark_color: FormaColor,
    pub indicator_size: FormaMetric,
    pub mark_inset: FormaMetric,
    pub rounding: FormaRounding,
    pub disabled: FormaBool,
    pub on_change: FormaCheckboxChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaCheckboxConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaClipboardDataFn = Option<unsafe extern "C" fn(*mut std::ffi::c_void, *const std::os::raw::c_char, *mut usize) -> *mut std::ffi::c_void>;

pub type FormaClipboardCleanupFn = Option<unsafe extern "C" fn(*mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaColor {
    pub r: f32,
    pub g: f32,
    pub b: f32,
    pub a: f32,
    pub set: bool,
}
impl Default for FormaColor {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaLinearRGB {
    pub r: f32,
    pub g: f32,
    pub b: f32,
}
impl Default for FormaLinearRGB {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaXYZ {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}
impl Default for FormaXYZ {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaLab {
    pub l: f32,
    pub a: f32,
    pub b: f32,
}
impl Default for FormaLab {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaLCh {
    pub l: f32,
    pub c: f32,
    pub h_deg: f32,
}
impl Default for FormaLCh {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaOKLab {
    pub l: f32,
    pub a: f32,
    pub b: f32,
}
impl Default for FormaOKLab {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaOKLCh {
    pub l: f32,
    pub c: f32,
    pub h_deg: f32,
}
impl Default for FormaOKLCh {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaHSL {
    pub h_deg: f32,
    pub s: f32,
    pub l: f32,
}
impl Default for FormaHSL {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaHSV {
    pub h_deg: f32,
    pub s: f32,
    pub v: f32,
}
impl Default for FormaHSV {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaHWB {
    pub h_deg: f32,
    pub w: f32,
    pub b: f32,
}
impl Default for FormaHWB {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaDisplayP3 {
    pub r: f32,
    pub g: f32,
    pub b: f32,
}
impl Default for FormaDisplayP3 {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaColorMix = ::std::os::raw::c_int;
pub const FORMA_COLOR_MIX_UNSET: FormaColorMix = 0;
pub const FORMA_COLOR_MIX_SRGB: FormaColorMix = 1;
pub const FORMA_COLOR_MIX_LINEAR: FormaColorMix = 2;
pub const FORMA_COLOR_MIX_OKLAB: FormaColorMix = 3;
pub const FORMA_COLOR_MIX_OKLCH: FormaColorMix = 4;

#[allow(non_upper_case_globals)]
pub type FormaDiagLevel = ::std::os::raw::c_int;
pub const FORMA_DIAG_OFF: FormaDiagLevel = 0;
pub const FORMA_DIAG_ERRORS: FormaDiagLevel = 1;
pub const FORMA_DIAG_FULL: FormaDiagLevel = 2;

#[allow(non_upper_case_globals)]
pub type FormaDiagKind = ::std::os::raw::c_int;
pub const FORMA_DIAG_KIND_STEP: FormaDiagKind = 0;
pub const FORMA_DIAG_KIND_CAUSE: FormaDiagKind = 1;
pub const FORMA_DIAG_KIND_ERROR: FormaDiagKind = 2;
pub const FORMA_DIAG_KIND_SECONDARY: FormaDiagKind = 3;
pub const FORMA_DIAG_KIND_INFO: FormaDiagKind = 4;

#[allow(non_upper_case_globals)]
pub type FormaDiagCategory = ::std::os::raw::c_int;
pub const FORMA_DIAG_CAT_LIFECYCLE: FormaDiagCategory = 0;
pub const FORMA_DIAG_CAT_TREE: FormaDiagCategory = 1;
pub const FORMA_DIAG_CAT_EVENT: FormaDiagCategory = 2;
pub const FORMA_DIAG_CAT_RENDER: FormaDiagCategory = 3;
pub const FORMA_DIAG_CAT_RESOURCE: FormaDiagCategory = 4;
pub const FORMA_DIAG_CAT_THREAD: FormaDiagCategory = 5;
pub const FORMA_DIAG_CAT_TEST: FormaDiagCategory = 6;
pub const FORMA_DIAG_CAT_UI: FormaDiagCategory = 7;
pub const FORMA_DIAG_CAT_POPUP: FormaDiagCategory = 8;

#[allow(non_upper_case_globals)]
pub type FormaDiagReason = ::std::os::raw::c_int;
pub const FORMA_DIAG_REASON_NONE: FormaDiagReason = 0;
pub const FORMA_DIAG_REASON_GENERIC_FAILED: FormaDiagReason = 1;
pub const FORMA_DIAG_REASON_OOM: FormaDiagReason = 2;
pub const FORMA_DIAG_REASON_WRONG_THREAD: FormaDiagReason = 3;
pub const FORMA_DIAG_REASON_INVALID_ARG: FormaDiagReason = 4;
pub const FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN: FormaDiagReason = 10;
pub const FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID: FormaDiagReason = 11;
pub const FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED: FormaDiagReason = 12;
pub const FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED: FormaDiagReason = 13;
pub const FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE: FormaDiagReason = 14;
pub const FORMA_DIAG_REASON_WINDOW_LOCK_FAILED: FormaDiagReason = 15;
pub const FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED: FormaDiagReason = 16;
pub const FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED: FormaDiagReason = 17;
pub const FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY: FormaDiagReason = 18;
pub const FORMA_DIAG_REASON_WINDOW_TRANSPARENCY_UNAVAILABLE: FormaDiagReason = 19;
pub const FORMA_DIAG_REASON_POPUP_OPEN_BEGIN: FormaDiagReason = 20;
pub const FORMA_DIAG_REASON_POPUP_INVALID_ARGS: FormaDiagReason = 21;
pub const FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED: FormaDiagReason = 22;
pub const FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED: FormaDiagReason = 23;
pub const FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED: FormaDiagReason = 24;
pub const FORMA_DIAG_REASON_POPUP_OPEN_FAILED: FormaDiagReason = 25;
pub const FORMA_DIAG_REASON_UI_BUILD_BEGIN: FormaDiagReason = 30;
pub const FORMA_DIAG_REASON_UI_ERR_NULL: FormaDiagReason = 31;
pub const FORMA_DIAG_REASON_UI_ERR_KIND: FormaDiagReason = 32;
pub const FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING: FormaDiagReason = 33;
pub const FORMA_DIAG_REASON_UI_ERR_PROPERTY: FormaDiagReason = 34;
pub const FORMA_DIAG_REASON_UI_ERR_CREATE: FormaDiagReason = 35;
pub const FORMA_DIAG_REASON_UI_ERR_ADD: FormaDiagReason = 36;
pub const FORMA_DIAG_REASON_UI_ERR_EVENT: FormaDiagReason = 37;
pub const FORMA_DIAG_REASON_UI_ERR_DEPTH: FormaDiagReason = 38;
pub const FORMA_DIAG_REASON_UI_ERR_ROOT_KIND: FormaDiagReason = 39;
pub const FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL: FormaDiagReason = 40;
pub const FORMA_DIAG_REASON_UI_ERR_COMPONENT: FormaDiagReason = 41;
pub const FORMA_DIAG_REASON_UI_ERR_THREAD: FormaDiagReason = 42;
pub const FORMA_DIAG_REASON_UI_ERR_META: FormaDiagReason = 43;
pub const FORMA_DIAG_REASON_UI_BUILD_ROLLBACK: FormaDiagReason = 44;
pub const FORMA_DIAG_REASON_UI_BUILD_FAILED: FormaDiagReason = 45;
pub const FORMA_DIAG_REASON_WIDGET_INIT_FAILED: FormaDiagReason = 50;
pub const FORMA_DIAG_REASON_WIDGET_ADD_FAILED: FormaDiagReason = 51;
pub const FORMA_DIAG_REASON_WIDGET_DELETE_FAILED: FormaDiagReason = 52;
pub const FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED: FormaDiagReason = 53;
pub const FORMA_DIAG_REASON_WIDGET_DETACH_FAILED: FormaDiagReason = 54;
pub const FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED: FormaDiagReason = 55;
pub const FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED: FormaDiagReason = 56;
pub const FORMA_DIAG_REASON_WIDGET_REORDER_FAILED: FormaDiagReason = 57;
pub const FORMA_DIAG_REASON_TREE_MUTATION_QUEUED: FormaDiagReason = 58;
pub const FORMA_DIAG_REASON_TREE_MUTATION_APPLIED: FormaDiagReason = 59;
pub const FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED: FormaDiagReason = 60;
pub const FORMA_DIAG_REASON_POST_SUBMITTED: FormaDiagReason = 70;
pub const FORMA_DIAG_REASON_POST_SUBMIT_FAILED: FormaDiagReason = 71;
pub const FORMA_DIAG_REASON_POST_EXECUTION_BEGIN: FormaDiagReason = 72;
pub const FORMA_DIAG_REASON_POST_EXECUTION_END: FormaDiagReason = 73;
pub const FORMA_DIAG_REASON_POST_TASK_DROPPED: FormaDiagReason = 74;
pub const FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED: FormaDiagReason = 75;
pub const FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED: FormaDiagReason = 76;
pub const FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED: FormaDiagReason = 77;
pub const FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE: FormaDiagReason = 78;
pub const FORMA_DIAG_REASON_EVENT_TEXT_DROPPED: FormaDiagReason = 79;
pub const FORMA_DIAG_REASON_SPACING_CROSS_IGNORED: FormaDiagReason = 80;
pub const FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED: FormaDiagReason = 81;
pub const FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT: FormaDiagReason = 82;
pub const FORMA_DIAG_REASON_DPI_UPDATE_FAILED: FormaDiagReason = 83;
pub const FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED: FormaDiagReason = 84;
pub const FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED: FormaDiagReason = 85;
pub const FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED: FormaDiagReason = 86;
pub const FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED: FormaDiagReason = 87;
pub const FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE: FormaDiagReason = 88;
pub const FORMA_DIAG_REASON_GL_CONTEXT_LOST: FormaDiagReason = 89;
pub const FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED: FormaDiagReason = 90;
pub const FORMA_DIAG_REASON_EFFECT_BLUR_RETRY: FormaDiagReason = 91;
pub const FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED: FormaDiagReason = 92;
pub const FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT: FormaDiagReason = 93;
pub const FORMA_DIAG_REASON_RENDER_BUFFER_LIMIT: FormaDiagReason = 94;
pub const FORMA_DIAG_REASON_RENDER_BUFFER_OOM: FormaDiagReason = 95;
pub const FORMA_DIAG_REASON_RENDER_CONVERT_PARAM: FormaDiagReason = 96;
pub const FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK: FormaDiagReason = 97;
pub const FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED: FormaDiagReason = 98;
pub const FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED: FormaDiagReason = 99;
pub const FORMA_DIAG_REASON_TEST_A: FormaDiagReason = 100;
pub const FORMA_DIAG_REASON_TEST_B: FormaDiagReason = 101;
pub const FORMA_DIAG_REASON_TEST_C: FormaDiagReason = 102;

#[allow(non_upper_case_globals)]
pub type FormaDiagCause = ::std::os::raw::c_int;
pub const FORMA_DIAG_CAUSE_NONE: FormaDiagCause = 0;
pub const FORMA_DIAG_CAUSE_INVALID_ARGS: FormaDiagCause = 1;
pub const FORMA_DIAG_CAUSE_LIFECYCLE: FormaDiagCause = 2;
pub const FORMA_DIAG_CAUSE_PARENT_INVALID: FormaDiagCause = 3;
pub const FORMA_DIAG_CAUSE_NOT_IN_TREE: FormaDiagCause = 4;
pub const FORMA_DIAG_CAUSE_PENDING_DELETE: FormaDiagCause = 5;
pub const FORMA_DIAG_CAUSE_ROOT_FORBIDDEN: FormaDiagCause = 6;
pub const FORMA_DIAG_CAUSE_CYCLE: FormaDiagCause = 7;
pub const FORMA_DIAG_CAUSE_OOM: FormaDiagCause = 8;
pub const FORMA_DIAG_CAUSE_OBJECT_ID: FormaDiagCause = 9;
pub const FORMA_DIAG_CAUSE_DEPTH: FormaDiagCause = 10;
pub const FORMA_DIAG_CAUSE_TREE_REJECTED: FormaDiagCause = 11;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaDiagRecord {
    pub seq: u64,
    pub op_id: u64,
    pub parent_op_id: u64,
    pub object_id: u64,
    pub value: u32,
    pub timestamp_ms: u32,
    pub reason: u16,
    pub kind: u8,
    pub category: u8,
    pub flags: u8,
    pub reserved: u8,
}
impl Default for FormaDiagRecord {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaDiagError {
    pub record: FormaDiagRecord,
    pub detail_available: bool,
}
impl Default for FormaDiagError {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaFileDialogKind = ::std::os::raw::c_int;
pub const FORMA_FILE_DIALOG_OPEN: FormaFileDialogKind = 0;
pub const FORMA_FILE_DIALOG_SAVE: FormaFileDialogKind = 1;
pub const FORMA_FILE_DIALOG_OPEN_FOLDER: FormaFileDialogKind = 2;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFileDialogFilter {
    pub name: *const std::os::raw::c_char,
    pub pattern: *const std::os::raw::c_char,
}
impl Default for FormaFileDialogFilter {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaFileDialogCallbackFn = Option<unsafe extern "C" fn(*const *const std::os::raw::c_char, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFileDialogConfig {
    pub forma_reserved: bool,
    pub kind: FormaFileDialogKind,
    pub title: FormaString,
    pub accept: FormaString,
    pub cancel: FormaString,
    pub location: FormaString,
    pub filters: *const FormaFileDialogFilter,
    pub filter_count: usize,
    pub many: FormaBool,
    pub callback: FormaFileDialogCallbackFn,
    pub userdata: *mut std::ffi::c_void,
}
impl Default for FormaFileDialogConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaEffectType = ::std::os::raw::c_int;
pub const FORMA_EFFECT_NONE: FormaEffectType = 0;
pub const FORMA_EFFECT_GAUSS_BACKDROP: FormaEffectType = 1;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEffect {
    pub type_: FormaEffectType,
    pub value: FormaEffect_value,
}
impl Default for FormaEffect {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEffects {
    pub items: *const FormaEffect,
    pub count: usize,
    pub set: bool,
}
impl Default for FormaEffects {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaEventType = ::std::os::raw::c_int;
pub const FORMA_EVENT_MOUSE_MOVE: FormaEventType = 0;
pub const FORMA_EVENT_MOUSE_DOWN: FormaEventType = 1;
pub const FORMA_EVENT_MOUSE_UP: FormaEventType = 2;
pub const FORMA_EVENT_MOUSE_DOUBLE_CLICK: FormaEventType = 3;
pub const FORMA_EVENT_MOUSE_WHEEL: FormaEventType = 4;
pub const FORMA_EVENT_MOUSE_ENTER: FormaEventType = 5;
pub const FORMA_EVENT_MOUSE_LEAVE: FormaEventType = 6;
pub const FORMA_EVENT_KEY_DOWN: FormaEventType = 7;
pub const FORMA_EVENT_KEY_UP: FormaEventType = 8;
pub const FORMA_EVENT_WINDOW_FOCUS: FormaEventType = 9;
pub const FORMA_EVENT_DRAG_START: FormaEventType = 10;
pub const FORMA_EVENT_DRAG_MOVE: FormaEventType = 11;
pub const FORMA_EVENT_DRAG_END: FormaEventType = 12;
pub const FORMA_EVENT_TEXT_INPUT: FormaEventType = 13;
pub const FORMA_EVENT_WINDOW_RESIZED: FormaEventType = 14;
pub const FORMA_EVENT_WINDOW_CLOSE_REQUESTED: FormaEventType = 15;
pub const FORMA_EVENT_DROP_FILE: FormaEventType = 16;
pub const FORMA_EVENT_DROP_TEXT: FormaEventType = 17;
pub const FORMA_EVENT_WINDOW_MINIMIZED: FormaEventType = 18;
pub const FORMA_EVENT_WINDOW_MAXIMIZED: FormaEventType = 19;
pub const FORMA_EVENT_WINDOW_RESTORED: FormaEventType = 20;

#[allow(non_upper_case_globals)]
pub type FormaEventTargetKind = ::std::os::raw::c_int;
pub const FORMA_EVENT_TARGET_NONE: FormaEventTargetKind = 0;
pub const FORMA_EVENT_TARGET_BLOCKED: FormaEventTargetKind = 1;
pub const FORMA_EVENT_TARGET_WIDGET: FormaEventTargetKind = 2;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent {
    pub type_: FormaEventType,
    pub target_kind: FormaEventTargetKind,
    pub target: *mut FormaWidget,
    pub target_enabled: bool,
    pub handled: bool,
    pub default_prevented: bool,
    pub as_: FormaEvent_as,
}
impl Default for FormaEvent {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaEventCallbackFn = Option<unsafe extern "C" fn(*mut FormaEvent, *mut std::ffi::c_void)>;

pub type FormaSubscription = u64;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFloatConfig {
    pub forma_reserved: bool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub name: FormaString,
}
impl Default for FormaFloatConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFloatWinConfig {
    pub forma_reserved: bool,
    pub window: FormaWindowConfig,
    pub focusable: FormaBool,
}
impl Default for FormaFloatWinConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFontRef {
    pub value: *mut FormaFont,
    pub set: bool,
}
impl Default for FormaFontRef {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaFontGlyphs = ::std::os::raw::c_int;
pub const FORMA_FONT_GLYPHS_TEXT: FormaFontGlyphs = 0;
pub const FORMA_FONT_GLYPHS_ICONS: FormaFontGlyphs = 1;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFontRangeSpan {
    pub first: u32,
    pub last: u32,
}
impl Default for FormaFontRangeSpan {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaFontRange = ::std::os::raw::c_uint;
pub const FORMA_FONT_RANGE_LATIN: FormaFontRange = 1;
pub const FORMA_FONT_RANGE_LATIN_EXTENDED: FormaFontRange = 2;
pub const FORMA_FONT_RANGE_GREEK: FormaFontRange = 4;
pub const FORMA_FONT_RANGE_CYRILLIC: FormaFontRange = 8;
pub const FORMA_FONT_RANGE_HEBREW: FormaFontRange = 16;
pub const FORMA_FONT_RANGE_ARABIC: FormaFontRange = 32;
pub const FORMA_FONT_RANGE_PUNCTUATION: FormaFontRange = 64;
pub const FORMA_FONT_RANGE_SYMBOLS: FormaFontRange = 128;
pub const FORMA_FONT_RANGE_CJK: FormaFontRange = 256;
pub const FORMA_FONT_RANGE_CYRILLIC_EXTENDED: FormaFontRange = 512;
pub const FORMA_FONT_RANGE_ICONS: FormaFontRange = 1024;
pub const FORMA_FONT_RANGE_TEXT: FormaFontRange = 73;
pub const FORMA_FONT_RANGE_ICONS_FULL: FormaFontRange = 1097;
pub const FORMA_FONT_RANGE_EUROPEAN: FormaFontRange = 207;
pub const FORMA_FONT_RANGE_MULTILINGUAL: FormaFontRange = 1023;

pub type FormaFontRangeMask = u32;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFontDesc {
    pub path: *const std::os::raw::c_char,
    pub size: f32,
    pub glyphs: FormaFontGlyphs,
    pub ranges: FormaFontRangeMask,
    pub spans: *const FormaFontRangeSpan,
    pub span_count: usize,
}
impl Default for FormaFontDesc {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaImageFit = ::std::os::raw::c_int;
pub const FORMA_IMAGE_FIT_UNSET: FormaImageFit = 0;
pub const FORMA_IMAGE_FIT_FILL: FormaImageFit = 1;
pub const FORMA_IMAGE_FIT_CONTAIN: FormaImageFit = 2;
pub const FORMA_IMAGE_FIT_COVER: FormaImageFit = 3;
pub const FORMA_IMAGE_FIT_NONE: FormaImageFit = 4;
pub const FORMA_IMAGE_FIT_SCALE_DOWN: FormaImageFit = 5;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaImageRegion {
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
    pub set: bool,
}
impl Default for FormaImageRegion {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaImageConfig {
    pub forma_reserved: bool,
    pub source: *mut FormaImage,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub fit: FormaImageFit,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub vertical_alignment: FormaVerticalAlign,
    pub region: FormaImageRegion,
    pub tint: FormaColor,
    pub name: FormaString,
}
impl Default for FormaImageConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaInputChangeFn = Option<unsafe extern "C" fn(*mut FormaWidget, *mut std::ffi::c_void)>;

pub type FormaInputSubmitFn = Option<unsafe extern "C" fn(*mut FormaWidget, *mut std::ffi::c_void)>;

#[allow(non_upper_case_globals)]
pub type FormaInputFilter = ::std::os::raw::c_int;
pub const FORMA_INPUT_FILTER_UNSET: FormaInputFilter = 0;
pub const FORMA_INPUT_FILTER_TEXT: FormaInputFilter = 1;
pub const FORMA_INPUT_FILTER_ASCII: FormaInputFilter = 2;
pub const FORMA_INPUT_FILTER_INTEGER: FormaInputFilter = 3;
pub const FORMA_INPUT_FILTER_DECIMAL: FormaInputFilter = 4;
pub const FORMA_INPUT_FILTER_HEXADECIMAL: FormaInputFilter = 5;

#[allow(non_upper_case_globals)]
pub type FormaInputCaret = ::std::os::raw::c_int;
pub const FORMA_INPUT_CARET_UNSET: FormaInputCaret = 0;
pub const FORMA_INPUT_CARET_LINE: FormaInputCaret = 1;
pub const FORMA_INPUT_CARET_BLOCK: FormaInputCaret = 2;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaInputConfig {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub placeholder: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub focus_background: FormaColor,
    pub text_color: FormaColor,
    pub placeholder_color: FormaColor,
    pub cursor_color: FormaColor,
    pub selection_color: FormaColor,
    pub selected_text_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub cursor_width: FormaMetric,
    pub caret: FormaInputCaret,
    pub rounding: FormaRounding,
    pub max_length: FormaCount,
    pub read_only: FormaBool,
    pub select_all_on_focus: FormaBool,
    pub multiline: FormaBool,
    pub filter: FormaInputFilter,
    pub on_change: FormaInputChangeFn,
    pub on_submit: FormaInputSubmitFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaInputConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaLabelConfig {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub text_color: FormaColor,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub vertical_alignment: FormaVerticalAlign,
    pub overflow: FormaTextOverflow,
    pub effects: FormaEffects,
    pub name: FormaString,
}
impl Default for FormaLabelConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaPopupConfig {
    pub forma_reserved: bool,
    pub modal: FormaBool,
    pub close_on_outside_click: FormaBool,
    pub close_on_escape: FormaBool,
    pub background: FormaColor,
    pub rounding: FormaRounding,
}
impl Default for FormaPopupConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaProgressConfig {
    pub forma_reserved: bool,
    pub min: FormaFloat,
    pub max: FormaFloat,
    pub value: FormaFloat,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub fill_color: FormaColor,
    pub track_height: FormaMetric,
    pub rounding: FormaRounding,
    pub name: FormaString,
}
impl Default for FormaProgressConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaRecyclerBindFn = Option<unsafe extern "C" fn(*mut FormaWidget, u64, *mut std::ffi::c_void)>;

pub type FormaRecyclerUnbindFn = Option<unsafe extern "C" fn(*mut FormaWidget, u64, *mut std::ffi::c_void)>;

pub type FormaRecyclerCreateFn = Option<unsafe extern "C" fn(u32, *mut std::ffi::c_void) -> *mut FormaWidget>;

pub type FormaRecyclerFillFn = Option<unsafe extern "C" fn(*mut FormaWidget, u32, *mut std::ffi::c_void)>;

pub type FormaRecyclerTemplateFn = Option<unsafe extern "C" fn(u64, *mut std::ffi::c_void) -> u32>;

pub type FormaRecyclerHeightFn = Option<unsafe extern "C" fn(u64, *mut std::ffi::c_void) -> f32>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaRecyclerTemplate {
    pub template_id: u32,
    pub create: FormaRecyclerCreateFn,
    pub bind: FormaRecyclerBindFn,
    pub unbind: FormaRecyclerUnbindFn,
    pub userdata: *mut std::ffi::c_void,
    pub fill: FormaRecyclerFillFn,
}
impl Default for FormaRecyclerTemplate {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaRecyclerConfig {
    pub forma_reserved: bool,
    pub name: FormaString,
    pub direction: FormaDirection,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub spacing: FormaSpacing,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub justify: FormaJustify,
    pub default_item_height: FormaMetric,
    pub height_fn: FormaRecyclerHeightFn,
    pub height_userdata: *mut std::ffi::c_void,
    pub template_fn: FormaRecyclerTemplateFn,
    pub template_userdata: *mut std::ffi::c_void,
    pub max_instances: FormaCount,
    pub overscan: FormaMetric,
}
impl Default for FormaRecyclerConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaSeparatorOrientation = ::std::os::raw::c_int;
pub const FORMA_SEPARATOR_ORIENTATION_UNSET: FormaSeparatorOrientation = 0;
pub const FORMA_SEPARATOR_HORIZONTAL: FormaSeparatorOrientation = 1;
pub const FORMA_SEPARATOR_VERTICAL: FormaSeparatorOrientation = 2;

#[allow(non_upper_case_globals)]
pub type FormaSeparatorStyle = ::std::os::raw::c_int;
pub const FORMA_SEPARATOR_STYLE_UNSET: FormaSeparatorStyle = 0;
pub const FORMA_SEPARATOR_STYLE_SOLID: FormaSeparatorStyle = 1;
pub const FORMA_SEPARATOR_STYLE_DASHED: FormaSeparatorStyle = 2;
pub const FORMA_SEPARATOR_STYLE_DOTTED: FormaSeparatorStyle = 3;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSeparatorConfig {
    pub forma_reserved: bool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub color: FormaColor,
    pub thickness: FormaMetric,
    pub dash_length: FormaMetric,
    pub gap_length: FormaMetric,
    pub style: FormaSeparatorStyle,
    pub orientation: FormaSeparatorOrientation,
    pub name: FormaString,
}
impl Default for FormaSeparatorConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaSliderChangeFn = Option<unsafe extern "C" fn(*mut FormaWidget, f32, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSliderConfig {
    pub forma_reserved: bool,
    pub min: FormaFloat,
    pub max: FormaFloat,
    pub value: FormaFloat,
    pub step: FormaFloat,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub fill_color: FormaColor,
    pub fill_hover_color: FormaColor,
    pub fill_active_color: FormaColor,
    pub thumb_color: FormaColor,
    pub thumb_hover_color: FormaColor,
    pub thumb_active_color: FormaColor,
    pub thumb_border: FormaBorder,
    pub track_height: FormaMetric,
    pub rounding: FormaRounding,
    pub thumb_width: FormaMetric,
    pub thumb_height: FormaMetric,
    pub thumb_rounding: FormaRounding,
    pub disabled: FormaBool,
    pub on_change: FormaSliderChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaSliderConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaSpinnerSelectFn = Option<unsafe extern "C" fn(*mut FormaWidget, usize, *const std::os::raw::c_char, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSpinnerValues {
    pub items: *const *const std::os::raw::c_char,
    pub count: usize,
    pub set: bool,
}
impl Default for FormaSpinnerValues {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSpinnerSelection {
    pub index: usize,
    pub set: bool,
}
impl Default for FormaSpinnerSelection {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSpinnerConfig {
    pub forma_reserved: bool,
    pub values: FormaSpinnerValues,
    pub selected: FormaSpinnerSelection,
    pub placeholder: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub open_background: FormaColor,
    pub text_color: FormaColor,
    pub placeholder_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub disabled: FormaBool,
    pub indicator_color: FormaColor,
    pub indicator_size: FormaMetric,
    pub indicator_spacing: FormaMetric,
    pub popup_background: FormaColor,
    pub popup_border: FormaBorder,
    pub popup_padding: FormaPadding,
    pub popup_offset: FormaMetric,
    pub popup_rounding: FormaRounding,
    pub item_background: FormaColor,
    pub item_hover_background: FormaColor,
    pub item_active_background: FormaColor,
    pub selected_item_background: FormaColor,
    pub item_text_color: FormaColor,
    pub item_hover_text_color: FormaColor,
    pub selected_item_text_color: FormaColor,
    pub item_height: FormaMetric,
    pub item_padding: FormaPadding,
    pub item_spacing: FormaMetric,
    pub item_rounding: FormaRounding,
    pub max_visible_items: FormaCount,
    pub on_select: FormaSpinnerSelectFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaSpinnerConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaSwitchChangeFn = Option<unsafe extern "C" fn(*mut FormaWidget, bool, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSwitchConfig {
    pub forma_reserved: bool,
    pub checked: FormaBool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub checked_background: FormaColor,
    pub thumb_color: FormaColor,
    pub rounding: FormaRounding,
    pub thumb_padding: FormaPadding,
    pub disabled: FormaBool,
    pub on_change: FormaSwitchChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
}
impl Default for FormaSwitchConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaUserFolder = ::std::os::raw::c_int;
pub const FORMA_USER_FOLDER_HOME: FormaUserFolder = 0;
pub const FORMA_USER_FOLDER_DESKTOP: FormaUserFolder = 1;
pub const FORMA_USER_FOLDER_DOCUMENTS: FormaUserFolder = 2;
pub const FORMA_USER_FOLDER_DOWNLOADS: FormaUserFolder = 3;
pub const FORMA_USER_FOLDER_MUSIC: FormaUserFolder = 4;
pub const FORMA_USER_FOLDER_PICTURES: FormaUserFolder = 5;
pub const FORMA_USER_FOLDER_PUBLIC_SHARE: FormaUserFolder = 6;
pub const FORMA_USER_FOLDER_SCREENSHOTS: FormaUserFolder = 7;
pub const FORMA_USER_FOLDER_TEMPLATES: FormaUserFolder = 8;
pub const FORMA_USER_FOLDER_VIDEOS: FormaUserFolder = 9;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaTooltipStyle {
    pub forma_reserved: bool,
    pub background: FormaColor,
    pub text_color: FormaColor,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub max_width: FormaMetric,
    pub delay: FormaDuration,
}
impl Default for FormaTooltipStyle {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaTrayEntryType = ::std::os::raw::c_int;
pub const FORMA_TRAY_BUTTON: FormaTrayEntryType = 0;
pub const FORMA_TRAY_CHECKBOX: FormaTrayEntryType = 1;
pub const FORMA_TRAY_SEPARATOR: FormaTrayEntryType = 2;

pub type FormaTrayEntryCallbackFn = Option<unsafe extern "C" fn(*mut FormaTray, u32, bool, *mut std::ffi::c_void)>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaTrayEntryConfig {
    pub type_: FormaTrayEntryType,
    pub label: FormaString,
    pub checked: FormaBool,
    pub disabled: FormaBool,
    pub callback: FormaTrayEntryCallbackFn,
    pub userdata: *mut std::ffi::c_void,
}
impl Default for FormaTrayEntryConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaTrayConfig {
    pub forma_reserved: bool,
    pub icon_path: FormaString,
    pub tooltip: FormaString,
    pub entries: *const FormaTrayEntryConfig,
    pub entry_count: usize,
}
impl Default for FormaTrayConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaObjectId = u64;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaBool {
    pub value: bool,
    pub set: bool,
}
impl Default for FormaBool {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFloat {
    pub value: f32,
    pub set: bool,
}
impl Default for FormaFloat {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaMetric {
    pub value: f32,
    pub set: bool,
}
impl Default for FormaMetric {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaString {
    pub value: *const std::os::raw::c_char,
    pub set: bool,
}
impl Default for FormaString {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaRounding {
    pub value: f32,
    pub set: bool,
}
impl Default for FormaRounding {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaCount {
    pub value: usize,
    pub set: bool,
}
impl Default for FormaCount {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaDuration {
    pub seconds: f64,
    pub set: bool,
}
impl Default for FormaDuration {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaPadding {
    pub top: f32,
    pub right: f32,
    pub bottom: f32,
    pub left: f32,
    pub set: bool,
}
impl Default for FormaPadding {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSpacing {
    pub value: f32,
    pub set: bool,
}
impl Default for FormaSpacing {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaTextOverflow = ::std::os::raw::c_int;
pub const FORMA_TEXT_OVERFLOW_UNSET: FormaTextOverflow = 0;
pub const FORMA_TEXT_OVERFLOW_CLIP: FormaTextOverflow = 1;
pub const FORMA_TEXT_OVERFLOW_ELLIPSIS: FormaTextOverflow = 2;
pub const FORMA_TEXT_OVERFLOW_WRAP: FormaTextOverflow = 3;
pub const FORMA_TEXT_OVERFLOW_VISIBLE: FormaTextOverflow = 4;

#[allow(non_upper_case_globals)]
pub type FormaSizeMode = ::std::os::raw::c_int;
pub const FORMA_SIZE_AUTO: FormaSizeMode = 0;
pub const FORMA_SIZE_FILL: FormaSizeMode = 1;
pub const FORMA_SIZE_FIXED: FormaSizeMode = 2;
pub const FORMA_SIZE_PERCENT: FormaSizeMode = 3;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaSize {
    pub mode: FormaSizeMode,
    pub value: f32,
    pub set: bool,
}
impl Default for FormaSize {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaDimensions {
    pub width: FormaSize,
    pub height: FormaSize,
}
impl Default for FormaDimensions {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaDirection = ::std::os::raw::c_int;
pub const FORMA_DIRECTION_UNSET: FormaDirection = 0;
pub const FORMA_DIRECTION_VERTICAL: FormaDirection = 1;
pub const FORMA_DIRECTION_HORIZONTAL: FormaDirection = 2;

#[allow(non_upper_case_globals)]
pub type FormaJustify = ::std::os::raw::c_int;
pub const FORMA_JUSTIFY_UNSET: FormaJustify = 0;
pub const FORMA_JUSTIFY_START: FormaJustify = 1;
pub const FORMA_JUSTIFY_CENTER: FormaJustify = 2;
pub const FORMA_JUSTIFY_END: FormaJustify = 3;
pub const FORMA_JUSTIFY_SPACE_BETWEEN: FormaJustify = 4;
pub const FORMA_JUSTIFY_SPACE_EVENLY: FormaJustify = 5;

#[allow(non_upper_case_globals)]
pub type FormaHorizontalAlign = ::std::os::raw::c_int;
pub const FORMA_HORIZONTAL_ALIGN_UNSET: FormaHorizontalAlign = 0;
pub const FORMA_HORIZONTAL_ALIGN_LEFT: FormaHorizontalAlign = 1;
pub const FORMA_HORIZONTAL_ALIGN_CENTER: FormaHorizontalAlign = 2;
pub const FORMA_HORIZONTAL_ALIGN_RIGHT: FormaHorizontalAlign = 3;

#[allow(non_upper_case_globals)]
pub type FormaVerticalAlign = ::std::os::raw::c_int;
pub const FORMA_VERTICAL_ALIGN_UNSET: FormaVerticalAlign = 0;
pub const FORMA_VERTICAL_ALIGN_TOP: FormaVerticalAlign = 1;
pub const FORMA_VERTICAL_ALIGN_CENTER: FormaVerticalAlign = 2;
pub const FORMA_VERTICAL_ALIGN_BOTTOM: FormaVerticalAlign = 3;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaBorder {
    pub color: FormaColor,
    pub width: FormaMetric,
}
impl Default for FormaBorder {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaConstraints {
    pub forma_reserved: bool,
    pub min_width: FormaMetric,
    pub max_width: FormaMetric,
    pub min_height: FormaMetric,
    pub max_height: FormaMetric,
}
impl Default for FormaConstraints {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaPosMode = ::std::os::raw::c_int;
pub const FORMA_POS_PX: FormaPosMode = 0;
pub const FORMA_POS_PERCENT: FormaPosMode = 1;
pub const FORMA_POS_CENTER: FormaPosMode = 2;
pub const FORMA_POS_END: FormaPosMode = 3;
pub const FORMA_POS_OUTSET: FormaPosMode = 4;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaPos {
    pub mode: FormaPosMode,
    pub value: f32,
    pub set: bool,
}
impl Default for FormaPos {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaRect {
    pub x: f32,
    pub y: f32,
    pub width: f32,
    pub height: f32,
}
impl Default for FormaRect {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaUIKind = ::std::os::raw::c_int;
pub const FORMA_UI_NONE: FormaUIKind = 0;
pub const FORMA_UI_BOX: FormaUIKind = 1;
pub const FORMA_UI_FLOAT: FormaUIKind = 2;
pub const FORMA_UI_LABEL: FormaUIKind = 3;
pub const FORMA_UI_BUTTON: FormaUIKind = 4;
pub const FORMA_UI_INPUT: FormaUIKind = 5;
pub const FORMA_UI_CHECKBOX: FormaUIKind = 6;
pub const FORMA_UI_SWITCH: FormaUIKind = 7;
pub const FORMA_UI_SLIDER: FormaUIKind = 8;
pub const FORMA_UI_SPINNER: FormaUIKind = 9;
pub const FORMA_UI_PROGRESS: FormaUIKind = 10;
pub const FORMA_UI_IMAGE: FormaUIKind = 11;
pub const FORMA_UI_SEPARATOR: FormaUIKind = 12;
pub const FORMA_UI_RECYCLER: FormaUIKind = 13;
pub const FORMA_UI_COMPONENT: FormaUIKind = 14;

#[allow(non_upper_case_globals)]
pub type FormaUIError = ::std::os::raw::c_int;
pub const FORMA_UI_OK: FormaUIError = 0;
pub const FORMA_UI_ERR_NULL: FormaUIError = 1;
pub const FORMA_UI_ERR_KIND: FormaUIError = 2;
pub const FORMA_UI_ERR_CONFIG_MISSING: FormaUIError = 3;
pub const FORMA_UI_ERR_PROPERTY: FormaUIError = 4;
pub const FORMA_UI_ERR_CREATE: FormaUIError = 5;
pub const FORMA_UI_ERR_ADD: FormaUIError = 6;
pub const FORMA_UI_ERR_EVENT: FormaUIError = 7;
pub const FORMA_UI_ERR_DEPTH: FormaUIError = 8;
pub const FORMA_UI_ERR_ROOT_KIND: FormaUIError = 9;
pub const FORMA_UI_ERR_ROOT_INSTALL: FormaUIError = 10;
pub const FORMA_UI_ERR_COMPONENT: FormaUIError = 11;
pub const FORMA_UI_ERR_THREAD: FormaUIError = 12;
pub const FORMA_UI_ERR_META: FormaUIError = 13;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIResult {
    pub error: FormaUIError,
    pub kind: FormaUIKind,
    pub depth: u32,
    pub child_index: u32,
    pub root: *mut FormaWidget,
}
impl Default for FormaUIResult {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaUIComponentFn = Option<unsafe extern "C" fn(*mut FormaWidget, *mut std::ffi::c_void) -> FormaUIResult>;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIComponent {
    pub build: FormaUIComponentFn,
    pub userdata: *mut std::ffi::c_void,
}
impl Default for FormaUIComponent {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIEvents {
    pub forma_reserved: bool,
    pub on_move: FormaEventCallbackFn,
    pub on_down: FormaEventCallbackFn,
    pub on_up: FormaEventCallbackFn,
    pub on_double_click: FormaEventCallbackFn,
    pub on_wheel: FormaEventCallbackFn,
    pub on_enter: FormaEventCallbackFn,
    pub on_leave: FormaEventCallbackFn,
    pub on_drag_start: FormaEventCallbackFn,
    pub on_drag_move: FormaEventCallbackFn,
    pub on_drag_end: FormaEventCallbackFn,
    pub userdata: *mut std::ffi::c_void,
}
impl Default for FormaUIEvents {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIBoxNode {
    pub forma_reserved: bool,
    pub direction: FormaDirection,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub spacing: FormaSpacing,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub name: FormaString,
    pub justify: FormaJustify,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIBoxNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIFloatNode {
    pub forma_reserved: bool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIFloatNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUILabelNode {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub text_color: FormaColor,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub vertical_alignment: FormaVerticalAlign,
    pub overflow: FormaTextOverflow,
    pub effects: FormaEffects,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUILabelNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIButtonNode {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub text_color: FormaColor,
    pub hover_text_color: FormaColor,
    pub active_text_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub overflow: FormaTextOverflow,
    pub disabled: FormaBool,
    pub effects: FormaEffects,
    pub on_click: FormaButtonClickFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIButtonNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIInputNode {
    pub forma_reserved: bool,
    pub text: FormaString,
    pub placeholder: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub focus_background: FormaColor,
    pub text_color: FormaColor,
    pub placeholder_color: FormaColor,
    pub cursor_color: FormaColor,
    pub selection_color: FormaColor,
    pub selected_text_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub cursor_width: FormaMetric,
    pub caret: FormaInputCaret,
    pub rounding: FormaRounding,
    pub max_length: FormaCount,
    pub read_only: FormaBool,
    pub select_all_on_focus: FormaBool,
    pub multiline: FormaBool,
    pub filter: FormaInputFilter,
    pub on_change: FormaInputChangeFn,
    pub on_submit: FormaInputSubmitFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIInputNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUICheckboxNode {
    pub forma_reserved: bool,
    pub checked: FormaBool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub checked_background: FormaColor,
    pub mark_color: FormaColor,
    pub indicator_size: FormaMetric,
    pub mark_inset: FormaMetric,
    pub rounding: FormaRounding,
    pub disabled: FormaBool,
    pub on_change: FormaCheckboxChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUICheckboxNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUISwitchNode {
    pub forma_reserved: bool,
    pub checked: FormaBool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub checked_background: FormaColor,
    pub thumb_color: FormaColor,
    pub rounding: FormaRounding,
    pub thumb_padding: FormaPadding,
    pub disabled: FormaBool,
    pub on_change: FormaSwitchChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUISwitchNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUISliderNode {
    pub forma_reserved: bool,
    pub min: FormaFloat,
    pub max: FormaFloat,
    pub value: FormaFloat,
    pub step: FormaFloat,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub fill_color: FormaColor,
    pub fill_hover_color: FormaColor,
    pub fill_active_color: FormaColor,
    pub thumb_color: FormaColor,
    pub thumb_hover_color: FormaColor,
    pub thumb_active_color: FormaColor,
    pub thumb_border: FormaBorder,
    pub track_height: FormaMetric,
    pub rounding: FormaRounding,
    pub thumb_width: FormaMetric,
    pub thumb_height: FormaMetric,
    pub thumb_rounding: FormaRounding,
    pub disabled: FormaBool,
    pub on_change: FormaSliderChangeFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUISliderNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUISpinnerNode {
    pub forma_reserved: bool,
    pub values: FormaSpinnerValues,
    pub selected: FormaSpinnerSelection,
    pub placeholder: FormaString,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub hover_background: FormaColor,
    pub active_background: FormaColor,
    pub open_background: FormaColor,
    pub text_color: FormaColor,
    pub placeholder_color: FormaColor,
    pub border: FormaBorder,
    pub padding: FormaPadding,
    pub rounding: FormaRounding,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub disabled: FormaBool,
    pub indicator_color: FormaColor,
    pub indicator_size: FormaMetric,
    pub indicator_spacing: FormaMetric,
    pub popup_background: FormaColor,
    pub popup_border: FormaBorder,
    pub popup_padding: FormaPadding,
    pub popup_offset: FormaMetric,
    pub popup_rounding: FormaRounding,
    pub item_background: FormaColor,
    pub item_hover_background: FormaColor,
    pub item_active_background: FormaColor,
    pub selected_item_background: FormaColor,
    pub item_text_color: FormaColor,
    pub item_hover_text_color: FormaColor,
    pub selected_item_text_color: FormaColor,
    pub item_height: FormaMetric,
    pub item_padding: FormaPadding,
    pub item_spacing: FormaMetric,
    pub item_rounding: FormaRounding,
    pub max_visible_items: FormaCount,
    pub on_select: FormaSpinnerSelectFn,
    pub userdata: *mut std::ffi::c_void,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUISpinnerNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIProgressNode {
    pub forma_reserved: bool,
    pub min: FormaFloat,
    pub max: FormaFloat,
    pub value: FormaFloat,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub background: FormaColor,
    pub fill_color: FormaColor,
    pub track_height: FormaMetric,
    pub rounding: FormaRounding,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIProgressNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIImageNode {
    pub forma_reserved: bool,
    pub source: *mut FormaImage,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub fit: FormaImageFit,
    pub horizontal_alignment: FormaHorizontalAlign,
    pub vertical_alignment: FormaVerticalAlign,
    pub region: FormaImageRegion,
    pub tint: FormaColor,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIImageNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUISeparatorNode {
    pub forma_reserved: bool,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub color: FormaColor,
    pub thickness: FormaMetric,
    pub dash_length: FormaMetric,
    pub gap_length: FormaMetric,
    pub style: FormaSeparatorStyle,
    pub orientation: FormaSeparatorOrientation,
    pub name: FormaString,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUISeparatorNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIRecyclerNode {
    pub forma_reserved: bool,
    pub name: FormaString,
    pub direction: FormaDirection,
    pub size: FormaDimensions,
    pub constraints: FormaConstraints,
    pub padding: FormaPadding,
    pub spacing: FormaSpacing,
    pub background: FormaColor,
    pub rounding: FormaRounding,
    pub scrollable: FormaBool,
    pub clip: FormaBool,
    pub effects: FormaEffects,
    pub justify: FormaJustify,
    pub default_item_height: FormaMetric,
    pub height_fn: FormaRecyclerHeightFn,
    pub height_userdata: *mut std::ffi::c_void,
    pub template_fn: FormaRecyclerTemplateFn,
    pub template_userdata: *mut std::ffi::c_void,
    pub max_instances: FormaCount,
    pub overscan: FormaMetric,
    pub children: *const FormaUIChildren,
    pub events: *const FormaUIEvents,
    pub out: *mut *mut FormaWidget,
    pub pos_x: FormaPos,
    pub pos_y: FormaPos,
    pub weight: FormaFloat,
    pub font: FormaFontRef,
    pub font_size: FormaMetric,
    pub tooltip: FormaString,
    pub draggable: FormaBool,
    pub meta_titlebar_self: FormaBool,
}
impl Default for FormaUIRecyclerNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIComponentNode {
    pub component: *const FormaUIComponent,
}
impl Default for FormaUIComponentNode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUINode {
    pub kind: FormaUIKind,
    pub anon: FormaUINode_anon,
}
impl Default for FormaUINode {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaUIChildren {
    pub items: *const *const FormaUINode,
    pub count: usize,
}
impl Default for FormaUIChildren {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[allow(non_upper_case_globals)]
pub type FormaWidgetReorder = ::std::os::raw::c_int;
pub const FORMA_WIDGET_REORDER_TO_FRONT: FormaWidgetReorder = 0;
pub const FORMA_WIDGET_REORDER_TO_BACK: FormaWidgetReorder = 1;
pub const FORMA_WIDGET_REORDER_FORWARD: FormaWidgetReorder = 2;
pub const FORMA_WIDGET_REORDER_BACKWARD: FormaWidgetReorder = 3;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaWindowConfig {
    pub forma_reserved: bool,
    pub title: FormaString,
    pub width: std::os::raw::c_int,
    pub height: std::os::raw::c_int,
    pub min_width: std::os::raw::c_int,
    pub min_height: std::os::raw::c_int,
    pub max_width: std::os::raw::c_int,
    pub max_height: std::os::raw::c_int,
    pub resizable: FormaBool,
    pub root_color: FormaColor,
    pub transparent: FormaBool,
    pub rounding: FormaRounding,
}
impl Default for FormaWindowConfig {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

pub type FormaWindowTaskFn = Option<unsafe extern "C" fn(*mut FormaWindow, *mut std::ffi::c_void)>;

pub type FormaWindowTaskDtorFn = Option<unsafe extern "C" fn(*mut std::ffi::c_void)>;

#[allow(non_upper_case_globals)]
pub type FormaProgressState = ::std::os::raw::c_int;
pub const FORMA_PROGRESS_NONE: FormaProgressState = 0;
pub const FORMA_PROGRESS_INDETERMINATE: FormaProgressState = 1;
pub const FORMA_PROGRESS_NORMAL: FormaProgressState = 2;
pub const FORMA_PROGRESS_PAUSED: FormaProgressState = 3;
pub const FORMA_PROGRESS_ERROR: FormaProgressState = 4;

#[allow(non_upper_case_globals)]
pub type FormaFlashOperation = ::std::os::raw::c_int;
pub const FORMA_FLASH_CANCEL: FormaFlashOperation = 0;
pub const FORMA_FLASH_BRIEFLY: FormaFlashOperation = 1;
pub const FORMA_FLASH_UNTIL_FOCUSED: FormaFlashOperation = 2;

#[allow(non_upper_case_globals)]
pub type FormaWindowState = ::std::os::raw::c_int;
pub const FORMA_WINDOW_STATE_NORMAL: FormaWindowState = 0;
pub const FORMA_WINDOW_STATE_MINIMIZED: FormaWindowState = 1;
pub const FORMA_WINDOW_STATE_MAXIMIZED: FormaWindowState = 2;

#[repr(C)]
#[derive(Clone, Copy)]
pub union FormaEffect_value {
    pub gauss_backdrop: FormaEffect_value_gauss_backdrop,
}
impl Default for FormaEffect_value {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub union FormaEvent_as {
    pub mouse_move: FormaEvent_as_mouse_move,
    pub mouse_button: FormaEvent_as_mouse_button,
    pub wheel: FormaEvent_as_wheel,
    pub key: FormaEvent_as_key,
    pub window_focus: FormaEvent_as_window_focus,
    pub text_input: FormaEvent_as_text_input,
    pub window_resized: FormaEvent_as_window_resized,
    pub drag: FormaEvent_as_drag,
    pub drop: FormaEvent_as_drop,
}
impl Default for FormaEvent_as {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub union FormaUINode_anon {
    pub box_: *const FormaUIBoxNode,
    pub fbox: *const FormaUIFloatNode,
    pub label: *const FormaUILabelNode,
    pub button: *const FormaUIButtonNode,
    pub input: *const FormaUIInputNode,
    pub checkbox: *const FormaUICheckboxNode,
    pub switch_cfg: *const FormaUISwitchNode,
    pub slider: *const FormaUISliderNode,
    pub spinner: *const FormaUISpinnerNode,
    pub progress: *const FormaUIProgressNode,
    pub image: *const FormaUIImageNode,
    pub separator: *const FormaUISeparatorNode,
    pub recycler: *const FormaUIRecyclerNode,
    pub component: *const FormaUIComponentNode,
}
impl Default for FormaUINode_anon {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEffect_value_gauss_backdrop {
    pub radius: FormaMetric,
}
impl Default for FormaEffect_value_gauss_backdrop {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_mouse_move {
    pub x: f32,
    pub y: f32,
}
impl Default for FormaEvent_as_mouse_move {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_mouse_button {
    pub button: std::os::raw::c_int,
    pub x: f32,
    pub y: f32,
    pub clicks: u32,
}
impl Default for FormaEvent_as_mouse_button {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_wheel {
    pub x: f32,
    pub y: f32,
    pub flipped: bool,
}
impl Default for FormaEvent_as_wheel {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_key {
    pub keycode: u32,
    pub scancode: i32,
    pub mods: u32,
    pub down: bool,
    pub repeat: bool,
}
impl Default for FormaEvent_as_key {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_window_focus {
    pub gained: bool,
}
impl Default for FormaEvent_as_window_focus {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_text_input {
    pub text: *const std::os::raw::c_char,
    pub length: u32,
}
impl Default for FormaEvent_as_text_input {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_window_resized {
    pub width: f32,
    pub height: f32,
}
impl Default for FormaEvent_as_window_resized {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_drag {
    pub button: std::os::raw::c_int,
    pub x: f32,
    pub y: f32,
    pub start_x: f32,
    pub start_y: f32,
    pub dx: f32,
    pub dy: f32,
    pub last_dx: f32,
    pub last_dy: f32,
}
impl Default for FormaEvent_as_drag {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaEvent_as_drop {
    pub data: *const std::os::raw::c_char,
    pub x: f32,
    pub y: f32,
}
impl Default for FormaEvent_as_drop {
    fn default() -> Self {
        // SAFETY: поля — scalars/указатели/Option<fn>; нуль валиден для всех.
        unsafe { ::core::mem::zeroed() }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaFont {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaImage {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaPopup {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaScreenManager {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaTray {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaWidget {
    _opaque: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct FormaWindow {
    _opaque: [u8; 0],
}

#[allow(dead_code, non_snake_case, clippy::missing_safety_doc)]
extern "C" {

pub fn forma_box_create(window: *mut FormaWindow, config: *const FormaBoxConfig) -> *mut FormaWidget;

pub fn forma_box_set(widget: *mut FormaWidget, config: *const FormaBoxConfig) -> bool;

pub fn forma_box_get(widget: *const FormaWidget, config: *mut FormaBoxConfig) -> bool;

pub fn forma_button_create(window: *mut FormaWindow, config: *const FormaButtonConfig) -> *mut FormaWidget;

pub fn forma_button_set(widget: *mut FormaWidget, config: *const FormaButtonConfig) -> bool;

pub fn forma_button_get(widget: *const FormaWidget, config: *mut FormaButtonConfig) -> bool;

pub fn forma_button_clear_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_button_clear_hover_background(widget: *mut FormaWidget) -> bool;

pub fn forma_button_clear_active_background(widget: *mut FormaWidget) -> bool;

pub fn forma_button_clear_hover_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_button_clear_active_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_button_set_on_click(widget: *mut FormaWidget, on_click: FormaButtonClickFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_checkbox_create(window: *mut FormaWindow, config: *const FormaCheckboxConfig) -> *mut FormaWidget;

pub fn forma_checkbox_set(widget: *mut FormaWidget, config: *const FormaCheckboxConfig) -> bool;

pub fn forma_checkbox_get(widget: *const FormaWidget, config: *mut FormaCheckboxConfig) -> bool;

pub fn forma_checkbox_set_on_change(widget: *mut FormaWidget, callback: FormaCheckboxChangeFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_clipboard_set_text(text: *const std::os::raw::c_char) -> bool;

pub fn forma_clipboard_get_text() -> *mut std::os::raw::c_char;

pub fn forma_clipboard_has_text() -> bool;

pub fn forma_clipboard_set_data(callback: FormaClipboardDataFn, cleanup: FormaClipboardCleanupFn, userdata: *mut std::ffi::c_void, mime_types: *const *const std::os::raw::c_char, mime_type_count: usize) -> bool;

pub fn forma_clipboard_clear_data() -> bool;

pub fn forma_clipboard_get_data(mime_type: *const std::os::raw::c_char, size: *mut usize) -> *mut std::ffi::c_void;

pub fn forma_clipboard_has_data(mime_type: *const std::os::raw::c_char) -> bool;

pub fn forma_clipboard_get_mime_types(count: *mut usize) -> *mut *mut std::os::raw::c_char;

pub fn forma_color_linear_rgb(r: f32, g: f32, b: f32) -> FormaColor;

pub fn forma_color_linear_rgba(r: f32, g: f32, b: f32, a: f32) -> FormaColor;

pub fn forma_color_rgb(r: u8, g: u8, b: u8) -> FormaColor;

pub fn forma_color_rgba(r: u8, g: u8, b: u8, a: u8) -> FormaColor;

pub fn forma_color_rgbf(r: f32, g: f32, b: f32) -> FormaColor;

pub fn forma_color_rgbaf(r: f32, g: f32, b: f32, a: f32) -> FormaColor;

pub fn forma_color_hex(hex: *const std::os::raw::c_char) -> FormaColor;

pub fn forma_color_format_hex(color: FormaColor, out: *mut std::os::raw::c_char, capacity: usize) -> bool;

pub fn forma_color_hsl(h_deg: f32, s: f32, l: f32) -> FormaColor;

pub fn forma_color_hsla(h_deg: f32, s: f32, l: f32, a: f32) -> FormaColor;

pub fn forma_color_hsv(h_deg: f32, s: f32, v: f32) -> FormaColor;

pub fn forma_color_hsva(h_deg: f32, s: f32, v: f32, a: f32) -> FormaColor;

pub fn forma_color_hwb(h_deg: f32, w: f32, b: f32) -> FormaColor;

pub fn forma_color_hwba(h_deg: f32, w: f32, b: f32, a: f32) -> FormaColor;

pub fn forma_color_xyz(x: f32, y: f32, z: f32, a: f32) -> FormaColor;

pub fn forma_color_lab(l: f32, a: f32, b: f32, alpha: f32) -> FormaColor;

pub fn forma_color_lch(l: f32, c: f32, h_deg: f32, a: f32) -> FormaColor;

pub fn forma_color_oklab(l: f32, a: f32, b: f32, alpha: f32) -> FormaColor;

pub fn forma_color_oklch(l: f32, c: f32, h_deg: f32, a: f32) -> FormaColor;

pub fn forma_color_display_p3(r: f32, g: f32, b: f32) -> FormaColor;

pub fn forma_color_display_p3a(r: f32, g: f32, b: f32, a: f32) -> FormaColor;

pub fn forma_color_to_linear(color: FormaColor) -> FormaLinearRGB;

pub fn forma_color_to_xyz(color: FormaColor) -> FormaXYZ;

pub fn forma_color_to_lab(color: FormaColor) -> FormaLab;

pub fn forma_color_to_lch(color: FormaColor) -> FormaLCh;

pub fn forma_color_to_oklab(color: FormaColor) -> FormaOKLab;

pub fn forma_color_to_oklch(color: FormaColor) -> FormaOKLCh;

pub fn forma_color_to_hsl(color: FormaColor) -> FormaHSL;

pub fn forma_color_to_hsv(color: FormaColor) -> FormaHSV;

pub fn forma_color_to_hwb(color: FormaColor) -> FormaHWB;

pub fn forma_color_to_display_p3(color: FormaColor) -> FormaDisplayP3;

pub fn forma_color_mix(a: FormaColor, b: FormaColor, t: f32, space: FormaColorMix) -> FormaColor;

pub fn forma_color_lighten(color: FormaColor, amount: f32) -> FormaColor;

pub fn forma_color_darken(color: FormaColor, amount: f32) -> FormaColor;

pub fn forma_color_saturate(color: FormaColor, amount: f32) -> FormaColor;

pub fn forma_color_hue_rotate(color: FormaColor, amount_deg: f32) -> FormaColor;

pub fn forma_color_invert(color: FormaColor) -> FormaColor;

pub fn forma_color_grayscale(color: FormaColor) -> FormaColor;

pub fn forma_color_complementary(color: FormaColor) -> FormaColor;

pub fn forma_color_over(src: FormaColor, dst: FormaColor) -> FormaColor;

pub fn forma_color_luminance(color: FormaColor) -> f32;

pub fn forma_color_contrast(a: FormaColor, b: FormaColor) -> f32;

pub fn forma_color_distance(a: FormaColor, b: FormaColor) -> f32;

pub fn forma_color_delta_e2000(a: FormaColor, b: FormaColor) -> f32;

pub fn forma_color_close(a: FormaColor, b: FormaColor, tol_deok: f32) -> bool;

pub fn forma_color_in_srgb(color: FormaColor) -> bool;

pub fn forma_color_clip_srgb(color: FormaColor) -> FormaColor;

pub fn forma_diag_set_level(level: FormaDiagLevel);

pub fn forma_diag_get_level() -> FormaDiagLevel;

pub fn forma_diag_error_last(out: *mut FormaDiagError) -> bool;

pub fn forma_diag_error_clear();

pub fn forma_diag_error_describe(buffer: *mut std::os::raw::c_char, capacity: usize) -> usize;

pub fn forma_diag_journal_snapshot(buffer: *mut FormaDiagRecord, capacity: usize) -> usize;

pub fn forma_diag_journal_capacity() -> u32;

pub fn forma_diag_journal_set_capacity(capacity: u32) -> bool;

pub fn forma_diag_op_report(op_id: u64, buffer: *mut std::os::raw::c_char, capacity: usize) -> usize;

pub fn forma_diag_print(stream: *mut std::ffi::c_void);

pub fn forma_window_show_file_dialog(window: *mut FormaWindow, config: *const FormaFileDialogConfig) -> bool;

pub fn forma_widget_on(widget: *mut FormaWidget, type_: FormaEventType, callback: FormaEventCallbackFn, userdata: *mut std::ffi::c_void) -> FormaSubscription;

pub fn forma_widget_off(widget: *mut FormaWidget, subscription: FormaSubscription) -> bool;

pub fn forma_float_create(window: *mut FormaWindow, config: *const FormaFloatConfig) -> *mut FormaWidget;

pub fn forma_float_set(widget: *mut FormaWidget, config: *const FormaFloatConfig) -> bool;

pub fn forma_float_get(widget: *const FormaWidget, config: *mut FormaFloatConfig) -> bool;

pub fn forma_floatwin_create(owner: *mut FormaWindow, config: *const FormaFloatWinConfig) -> *mut FormaWindow;

pub fn forma_floatwin_get_owner(window: *const FormaWindow) -> *mut FormaWindow;

pub fn forma_floatwin_set_position(floatwin: *mut FormaWindow, x: FormaPos, y: FormaPos) -> bool;

pub fn forma_floatwin_set_size(floatwin: *mut FormaWindow, width: std::os::raw::c_int, height: std::os::raw::c_int) -> bool;

pub fn forma_floatwin_set_anchor(floatwin: *mut FormaWindow, anchor: *const FormaWidget, x: FormaPos, y: FormaPos) -> bool;

pub fn forma_font_load(window: *mut FormaWindow, path: *const std::os::raw::c_char, size: f32) -> *mut FormaFont;

pub fn forma_font_load_glyphs(window: *mut FormaWindow, path: *const std::os::raw::c_char, size: f32, glyphs: FormaFontGlyphs) -> *mut FormaFont;

pub fn forma_font_load_ranges(window: *mut FormaWindow, path: *const std::os::raw::c_char, size: f32, ranges: FormaFontRangeMask) -> *mut FormaFont;

pub fn forma_font_load_spans(window: *mut FormaWindow, path: *const std::os::raw::c_char, size: f32, spans: *const FormaFontRangeSpan, count: usize) -> *mut FormaFont;

pub fn forma_font_destroy(font: *mut FormaFont) -> bool;

pub fn forma_font_set_size(font: *mut FormaFont, size: f32) -> bool;

pub fn forma_font_set_ranges(font: *mut FormaFont, ranges: FormaFontRangeMask) -> bool;

pub fn forma_font_set_spans(font: *mut FormaFont, spans: *const FormaFontRangeSpan, count: usize) -> bool;

pub fn forma_font_load_many(window: *mut FormaWindow, descs: *const FormaFontDesc, count: usize, out_fonts: *mut *mut FormaFont) -> bool;

pub fn forma_image_load(window: *mut FormaWindow, path: *const std::os::raw::c_char) -> *mut FormaImage;

pub fn forma_image_destroy(image: *mut FormaImage) -> bool;

pub fn forma_image_get_width(image: *const FormaImage) -> std::os::raw::c_int;

pub fn forma_image_get_height(image: *const FormaImage) -> std::os::raw::c_int;

pub fn forma_image_create(window: *mut FormaWindow, config: *const FormaImageConfig) -> *mut FormaWidget;

pub fn forma_image_set(widget: *mut FormaWidget, config: *const FormaImageConfig) -> bool;

pub fn forma_image_get(widget: *const FormaWidget, config: *mut FormaImageConfig) -> bool;

pub fn forma_image_clear_source(widget: *mut FormaWidget) -> bool;

pub fn forma_input_create(window: *mut FormaWindow, config: *const FormaInputConfig) -> *mut FormaWidget;

pub fn forma_input_set(widget: *mut FormaWidget, config: *const FormaInputConfig) -> bool;

pub fn forma_input_get(widget: *const FormaWidget, config: *mut FormaInputConfig) -> bool;

pub fn forma_input_set_on_change(widget: *mut FormaWidget, callback: FormaInputChangeFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_input_set_on_submit(widget: *mut FormaWidget, callback: FormaInputSubmitFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_label_create(window: *mut FormaWindow, config: *const FormaLabelConfig) -> *mut FormaWidget;

pub fn forma_label_set(widget: *mut FormaWidget, config: *const FormaLabelConfig) -> bool;

pub fn forma_label_get(widget: *const FormaWidget, config: *mut FormaLabelConfig) -> bool;

pub fn forma_label_clear_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_popup_create(window: *mut FormaWindow, config: *const FormaPopupConfig) -> *mut FormaPopup;

pub fn forma_popup_get_content(popup: *const FormaPopup) -> *mut FormaWidget;

pub fn forma_popup_set_bounds(popup: *mut FormaPopup, x: f32, y: f32, width: f32, height: f32) -> bool;

pub fn forma_popup_set_anchor(popup: *mut FormaPopup, anchor: *const FormaWidget) -> bool;

pub fn forma_popup_clear_anchor(popup: *mut FormaPopup) -> bool;

pub fn forma_popup_set_placement_area(popup: *mut FormaPopup, area: *const FormaWidget) -> bool;

pub fn forma_popup_open(popup: *mut FormaPopup) -> bool;

pub fn forma_popup_open_at(popup: *mut FormaPopup, x: f32, y: f32) -> bool;

pub fn forma_popup_close(popup: *mut FormaPopup) -> bool;

pub fn forma_popup_is_open(popup: *const FormaPopup) -> bool;

pub fn forma_popup_set_close_on_outside_click(popup: *mut FormaPopup, value: bool) -> bool;

pub fn forma_popup_set_close_on_escape(popup: *mut FormaPopup, value: bool) -> bool;

pub fn forma_popup_destroy(popup: *mut FormaPopup) -> bool;

pub fn forma_popup_get_id(popup: *const FormaPopup) -> FormaObjectId;

pub fn forma_popup_resolve(window: *mut FormaWindow, id: FormaObjectId) -> *mut FormaPopup;

pub fn forma_progress_create(window: *mut FormaWindow, config: *const FormaProgressConfig) -> *mut FormaWidget;

pub fn forma_progress_set(widget: *mut FormaWidget, config: *const FormaProgressConfig) -> bool;

pub fn forma_progress_get(widget: *const FormaWidget, config: *mut FormaProgressConfig) -> bool;

pub fn forma_recycler_create(window: *mut FormaWindow, config: *const FormaRecyclerConfig) -> *mut FormaWidget;

pub fn forma_recycler_set(recycler: *mut FormaWidget, config: *const FormaRecyclerConfig) -> bool;

pub fn forma_recycler_add_template(recycler: *mut FormaWidget, template_: *const FormaRecyclerTemplate) -> bool;

pub fn forma_recycler_set_count(recycler: *mut FormaWidget, count: u64) -> bool;

pub fn forma_recycler_get_count(recycler: *const FormaWidget) -> u64;

pub fn forma_recycler_notify_inserted(recycler: *mut FormaWidget, index: u64, count: u64) -> bool;

pub fn forma_recycler_notify_removed(recycler: *mut FormaWidget, index: u64, count: u64) -> bool;

pub fn forma_recycler_notify_changed(recycler: *mut FormaWidget, index: u64, count: u64) -> bool;

pub fn forma_recycler_refresh(recycler: *mut FormaWidget) -> bool;

pub fn forma_recycler_scroll_to(recycler: *mut FormaWidget, index: u64) -> bool;

pub fn forma_recycler_destroy(recycler: *mut FormaWidget) -> bool;

pub fn forma_recycler_item_set_height(item: *mut FormaWidget, height: FormaMetric) -> bool;

pub fn forma_recycler_item_get_height(item: *const FormaWidget, out_height: *mut f32) -> bool;

pub fn forma_screen_manager_create(window: *mut FormaWindow) -> *mut FormaScreenManager;

pub fn forma_screen_manager_destroy(manager: *mut FormaScreenManager) -> bool;

pub fn forma_screen_manager_register(manager: *mut FormaScreenManager, name: *const std::os::raw::c_char, layout_root: *mut FormaWidget) -> bool;

pub fn forma_screen_manager_unregister(manager: *mut FormaScreenManager, name: *const std::os::raw::c_char) -> bool;

pub fn forma_screen_manager_switch(manager: *mut FormaScreenManager, name: *const std::os::raw::c_char) -> bool;

pub fn forma_screen_manager_get_active(manager: *const FormaScreenManager) -> *const std::os::raw::c_char;

pub fn forma_separator_create(window: *mut FormaWindow, config: *const FormaSeparatorConfig) -> *mut FormaWidget;

pub fn forma_separator_set(widget: *mut FormaWidget, config: *const FormaSeparatorConfig) -> bool;

pub fn forma_separator_get(widget: *const FormaWidget, config: *mut FormaSeparatorConfig) -> bool;

pub fn forma_slider_create(window: *mut FormaWindow, config: *const FormaSliderConfig) -> *mut FormaWidget;

pub fn forma_slider_set(widget: *mut FormaWidget, config: *const FormaSliderConfig) -> bool;

pub fn forma_slider_get(widget: *const FormaWidget, config: *mut FormaSliderConfig) -> bool;

pub fn forma_slider_set_on_change(widget: *mut FormaWidget, callback: FormaSliderChangeFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_spinner_create(window: *mut FormaWindow, config: *const FormaSpinnerConfig) -> *mut FormaWidget;

pub fn forma_spinner_set(widget: *mut FormaWidget, config: *const FormaSpinnerConfig) -> bool;

pub fn forma_spinner_get(widget: *const FormaWidget, config: *mut FormaSpinnerConfig) -> bool;

pub fn forma_spinner_clear_placeholder_color(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_hover_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_active_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_open_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_popup_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_item_hover_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_item_active_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_selected_item_background(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_item_hover_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_clear_selected_item_text_color(widget: *mut FormaWidget) -> bool;

pub fn forma_spinner_set_on_select(widget: *mut FormaWidget, on_select: FormaSpinnerSelectFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_switch_create(window: *mut FormaWindow, config: *const FormaSwitchConfig) -> *mut FormaWidget;

pub fn forma_switch_set(widget: *mut FormaWidget, config: *const FormaSwitchConfig) -> bool;

pub fn forma_switch_get(widget: *const FormaWidget, config: *mut FormaSwitchConfig) -> bool;

pub fn forma_switch_set_on_change(widget: *mut FormaWidget, callback: FormaSwitchChangeFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_app_dir() -> *const std::os::raw::c_char;

pub fn forma_pref_dir(org: *const std::os::raw::c_char, app: *const std::os::raw::c_char) -> *mut std::os::raw::c_char;

pub fn forma_user_dir(folder: FormaUserFolder) -> *const std::os::raw::c_char;

pub fn forma_open_url(url: *const std::os::raw::c_char) -> bool;

pub fn forma_free(memory: *mut std::ffi::c_void);

pub fn forma_window_set_tooltip_style(window: *mut FormaWindow, style: *const FormaTooltipStyle) -> bool;

pub fn forma_window_get_tooltip_style(window: *const FormaWindow, style: *mut FormaTooltipStyle) -> bool;

pub fn forma_window_tray_create(window: *mut FormaWindow, config: *const FormaTrayConfig) -> *mut FormaTray;

pub fn forma_tray_destroy(tray: *mut FormaTray);

pub fn forma_tray_entry_set_checked(tray: *mut FormaTray, entry_id: u32, checked: bool) -> bool;

pub fn forma_tray_entry_set_enabled(tray: *mut FormaTray, entry_id: u32, enabled: bool) -> bool;

pub fn forma_ui_build(window: *mut FormaWindow, root: *const FormaUINode) -> FormaUIResult;

pub fn forma_ui_add(parent: *mut FormaWidget, node: *const FormaUINode) -> FormaUIResult;

pub fn forma_ui_popup(window: *mut FormaWindow, config: *const FormaPopupConfig, content: *const FormaUINode, out_error: *mut FormaUIResult) -> *mut FormaPopup;

pub fn forma_ui_floatwin(owner: *mut FormaWindow, config: *const FormaFloatWinConfig, content: *const FormaUINode, out_error: *mut FormaUIResult) -> *mut FormaWindow;

pub fn forma_ui_error_name(error: FormaUIError) -> *const std::os::raw::c_char;

pub fn forma_version() -> u32;

pub fn forma_version_string() -> *const std::os::raw::c_char;

pub fn forma_widget_get_id(widget: *const FormaWidget) -> FormaObjectId;

pub fn forma_widget_resolve(window: *mut FormaWindow, id: FormaObjectId) -> *mut FormaWidget;

pub fn forma_widget_name_valid(name: *const std::os::raw::c_char) -> bool;

pub fn forma_widget_add(parent: *mut FormaWidget, child: *mut FormaWidget) -> bool;

pub fn forma_widget_reparent(widget: *mut FormaWidget, new_parent: *mut FormaWidget) -> bool;

pub fn forma_widget_detach(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_attach(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_is_detached(widget: *const FormaWidget) -> bool;

pub fn forma_widget_delete(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_destroy(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_set_dimensions(widget: *mut FormaWidget, dimensions: FormaDimensions) -> bool;

pub fn forma_widget_get_dimensions(widget: *const FormaWidget) -> FormaDimensions;

pub fn forma_widget_set_position(widget: *mut FormaWidget, x: FormaPos, y: FormaPos) -> bool;

pub fn forma_widget_get_position(widget: *const FormaWidget, x: *mut FormaPos, y: *mut FormaPos) -> bool;

pub fn forma_widget_get_bounds(widget: *const FormaWidget, out_bounds: *mut FormaRect) -> bool;

pub fn forma_widget_set_constraints(widget: *mut FormaWidget, constraints: *const FormaConstraints) -> bool;

pub fn forma_widget_get_constraints(widget: *const FormaWidget, constraints: *mut FormaConstraints) -> bool;

pub fn forma_widget_clear_constraints(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_set_background(widget: *mut FormaWidget, color: FormaColor) -> bool;

pub fn forma_widget_clear_background(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_set_rounding(widget: *mut FormaWidget, rounding: f32) -> bool;

pub fn forma_widget_get_rounding(widget: *const FormaWidget) -> f32;

pub fn forma_widget_set_font(widget: *mut FormaWidget, font: *mut FormaFont) -> bool;

pub fn forma_widget_get_font(widget: *const FormaWidget) -> *mut FormaFont;

pub fn forma_widget_set_font_size(widget: *mut FormaWidget, size: f32) -> bool;

pub fn forma_widget_get_font_size(widget: *const FormaWidget) -> f32;

pub fn forma_widget_set_tooltip(widget: *mut FormaWidget, text: *const std::os::raw::c_char) -> bool;

pub fn forma_widget_get_tooltip(widget: *const FormaWidget) -> *const std::os::raw::c_char;

pub fn forma_widget_set_draggable(widget: *mut FormaWidget, draggable: bool) -> bool;

pub fn forma_widget_is_draggable(widget: *const FormaWidget) -> bool;

pub fn forma_widget_set_name(widget: *mut FormaWidget, name: *const std::os::raw::c_char) -> bool;

pub fn forma_widget_get_name(widget: *const FormaWidget) -> *const std::os::raw::c_char;

pub fn forma_widget_set_focus(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_clear_focus(widget: *mut FormaWidget) -> bool;

pub fn forma_widget_is_focused(widget: *const FormaWidget) -> bool;

pub fn forma_widget_set_weight(widget: *mut FormaWidget, weight: f32) -> bool;

pub fn forma_widget_get_weight(widget: *const FormaWidget) -> f32;

pub fn forma_widget_set_pivot(widget: *mut FormaWidget, x: f32, y: f32) -> bool;

pub fn forma_widget_get_pivot(widget: *const FormaWidget, x: *mut f32, y: *mut f32) -> bool;

pub fn forma_widget_reorder(widget: *mut FormaWidget, order: FormaWidgetReorder) -> bool;

pub fn forma_window_create(config: *const FormaWindowConfig) -> *mut FormaWindow;

pub fn forma_window_destroy(window: *mut FormaWindow);

pub fn forma_window_is_open(window: *const FormaWindow) -> bool;

pub fn forma_window_render(window: *mut FormaWindow);

pub fn forma_window_get_id(window: *const FormaWindow) -> FormaObjectId;

pub fn forma_window_resolve(id: FormaObjectId) -> *mut FormaWindow;

pub fn forma_window_invalidate(window: *mut FormaWindow);

pub fn forma_window_wait_event(window: *mut FormaWindow, timeout_ms: u32) -> bool;

pub fn forma_window_post(window: *mut FormaWindow, task: FormaWindowTaskFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_window_post_with_dtor(window: *mut FormaWindow, task: FormaWindowTaskFn, dtor: FormaWindowTaskDtorFn, userdata: *mut std::ffi::c_void) -> bool;

pub fn forma_window_set_root(window: *mut FormaWindow, root: *mut FormaWidget) -> bool;

pub fn forma_window_get_root(window: *const FormaWindow) -> *mut FormaWidget;

pub fn forma_window_find_widget(window: *mut FormaWindow, name: *const std::os::raw::c_char) -> *mut FormaWidget;

pub fn forma_window_set_font(window: *mut FormaWindow, font: *mut FormaFont) -> bool;

pub fn forma_window_get_font(window: *const FormaWindow) -> *mut FormaFont;

pub fn forma_window_set_custom_titlebar(window: *mut FormaWindow, widget: *mut FormaWidget) -> bool;

pub fn forma_window_get_custom_titlebar(window: *const FormaWindow) -> *mut FormaWidget;

pub fn forma_window_set_title(window: *mut FormaWindow, title: *const std::os::raw::c_char) -> bool;

pub fn forma_window_set_progress_state(window: *mut FormaWindow, state: FormaProgressState) -> bool;

pub fn forma_window_set_progress_value(window: *mut FormaWindow, value: f32) -> bool;

pub fn forma_window_set_icon(window: *mut FormaWindow, path: *const std::os::raw::c_char) -> bool;

pub fn forma_window_flash(window: *mut FormaWindow, operation: FormaFlashOperation) -> bool;

pub fn forma_window_hide(window: *mut FormaWindow);

pub fn forma_window_show(window: *mut FormaWindow);

pub fn forma_window_is_hidden(window: *const FormaWindow) -> bool;

pub fn forma_window_minimize(window: *mut FormaWindow) -> bool;

pub fn forma_window_maximize(window: *mut FormaWindow) -> bool;

pub fn forma_window_restore(window: *mut FormaWindow) -> bool;

pub fn forma_window_get_state(window: *const FormaWindow) -> FormaWindowState;

pub fn forma_window_request_close(window: *mut FormaWindow);

pub fn forma_window_on(window: *mut FormaWindow, type_: FormaEventType, callback: FormaEventCallbackFn, userdata: *mut std::ffi::c_void) -> FormaSubscription;

pub fn forma_window_off(window: *mut FormaWindow, id: FormaSubscription) -> bool;

pub fn forma_window_get_focused(window: *mut FormaWindow) -> *mut FormaWidget;

}

pub const FORMA_DIAG_FLAG_WORKER: u32 = 1;
pub const FORMA_DIAG_FLAG_FIRST_OF_OP: u32 = 2;
pub const FORMA_DIAG_FLAG_LATCHED: u32 = 4;
pub const FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT: u32 = 4096;
pub const FORMA_GAUSS_BACKDROP_MAX_RADIUS: f32 = 64.0;
pub const FORMA_EVENT_MOUSE_BUTTON_LEFT: i32 = 1;
pub const FORMA_EVENT_MOUSE_BUTTON_MIDDLE: i32 = 2;
pub const FORMA_EVENT_MOUSE_BUTTON_RIGHT: i32 = 3;
pub const FORMA_EVENT_MOUSE_BUTTON_X1: i32 = 4;
pub const FORMA_EVENT_MOUSE_BUTTON_X2: i32 = 5;
pub const FORMA_EVENT_DRAG_THRESHOLD: f32 = 4.0;
pub const FORMA_SPINNER_NO_SELECTION: u64 = 18446744073709551615;
pub const FORMA_UI_MAX_DEPTH: i32 = 64;
pub const FORMA_VERSION_MAJOR: i32 = 2;
pub const FORMA_VERSION_MINOR: i32 = 0;
pub const FORMA_VERSION_PATCH: i32 = 0;
pub const FORMA_VERSION_STRING: &str = "2.0.0";
pub const FORMA_VERSION: u32 = 131072;
pub const FORMA_HEADER_VERSION: u32 = 131072;
pub const FORMA_WINDOW_WAIT_FOREVER: u32 = 4294967295;
