//! Генерируется rust/tools/safegen.py — НЕ править руками.
//! Безопасные зеркала перечислений публичного C API, встречающихся в
//! дескрипторах узлов. Имена участников = C-константы без префикса.
//! C хранит их как `c_int` и допускает неизвестное значение, поэтому
//! `from_sys` возвращает `Option`: неизвестное число легально со стороны C,
//! поэтому оно отвергается значением типа, а не паникой.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaColorMix {
    Unset,
    Srgb,
    Linear,
    Oklab,
    Oklch,
}
impl FormaColorMix {
    pub(crate) fn to_sys(self) -> f::FormaColorMix {
        match self {
            Self::Unset => f::FORMA_COLOR_MIX_UNSET,
            Self::Srgb => f::FORMA_COLOR_MIX_SRGB,
            Self::Linear => f::FORMA_COLOR_MIX_LINEAR,
            Self::Oklab => f::FORMA_COLOR_MIX_OKLAB,
            Self::Oklch => f::FORMA_COLOR_MIX_OKLCH,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaColorMix) -> Option<Self> {
        match v {
            f::FORMA_COLOR_MIX_UNSET => Some(Self::Unset),
            f::FORMA_COLOR_MIX_SRGB => Some(Self::Srgb),
            f::FORMA_COLOR_MIX_LINEAR => Some(Self::Linear),
            f::FORMA_COLOR_MIX_OKLAB => Some(Self::Oklab),
            f::FORMA_COLOR_MIX_OKLCH => Some(Self::Oklch),
            _ => None,
        }
    }
}
impl Default for FormaColorMix { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaDiagLevel {
    Off,
    Errors,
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
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaDiagLevel) -> Option<Self> {
        match v {
            f::FORMA_DIAG_OFF => Some(Self::Off),
            f::FORMA_DIAG_ERRORS => Some(Self::Errors),
            f::FORMA_DIAG_FULL => Some(Self::Full),
            _ => None,
        }
    }
}
impl Default for FormaDiagLevel { fn default() -> Self { Self::Off } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaFontGlyphs {
    Text,
    Icons,
}
impl FormaFontGlyphs {
    pub(crate) fn to_sys(self) -> f::FormaFontGlyphs {
        match self {
            Self::Text => f::FORMA_FONT_GLYPHS_TEXT,
            Self::Icons => f::FORMA_FONT_GLYPHS_ICONS,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaFontGlyphs) -> Option<Self> {
        match v {
            f::FORMA_FONT_GLYPHS_TEXT => Some(Self::Text),
            f::FORMA_FONT_GLYPHS_ICONS => Some(Self::Icons),
            _ => None,
        }
    }
}
impl Default for FormaFontGlyphs { fn default() -> Self { Self::Text } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaUserFolder {
    Home,
    Desktop,
    Documents,
    Downloads,
    Music,
    Pictures,
    PublicShare,
    Screenshots,
    Templates,
    Videos,
}
impl FormaUserFolder {
    pub(crate) fn to_sys(self) -> f::FormaUserFolder {
        match self {
            Self::Home => f::FORMA_USER_FOLDER_HOME,
            Self::Desktop => f::FORMA_USER_FOLDER_DESKTOP,
            Self::Documents => f::FORMA_USER_FOLDER_DOCUMENTS,
            Self::Downloads => f::FORMA_USER_FOLDER_DOWNLOADS,
            Self::Music => f::FORMA_USER_FOLDER_MUSIC,
            Self::Pictures => f::FORMA_USER_FOLDER_PICTURES,
            Self::PublicShare => f::FORMA_USER_FOLDER_PUBLIC_SHARE,
            Self::Screenshots => f::FORMA_USER_FOLDER_SCREENSHOTS,
            Self::Templates => f::FORMA_USER_FOLDER_TEMPLATES,
            Self::Videos => f::FORMA_USER_FOLDER_VIDEOS,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaUserFolder) -> Option<Self> {
        match v {
            f::FORMA_USER_FOLDER_HOME => Some(Self::Home),
            f::FORMA_USER_FOLDER_DESKTOP => Some(Self::Desktop),
            f::FORMA_USER_FOLDER_DOCUMENTS => Some(Self::Documents),
            f::FORMA_USER_FOLDER_DOWNLOADS => Some(Self::Downloads),
            f::FORMA_USER_FOLDER_MUSIC => Some(Self::Music),
            f::FORMA_USER_FOLDER_PICTURES => Some(Self::Pictures),
            f::FORMA_USER_FOLDER_PUBLIC_SHARE => Some(Self::PublicShare),
            f::FORMA_USER_FOLDER_SCREENSHOTS => Some(Self::Screenshots),
            f::FORMA_USER_FOLDER_TEMPLATES => Some(Self::Templates),
            f::FORMA_USER_FOLDER_VIDEOS => Some(Self::Videos),
            _ => None,
        }
    }
}
impl Default for FormaUserFolder { fn default() -> Self { Self::Home } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaWidgetReorder {
    ToFront,
    ToBack,
    Forward,
    Backward,
}
impl FormaWidgetReorder {
    pub(crate) fn to_sys(self) -> f::FormaWidgetReorder {
        match self {
            Self::ToFront => f::FORMA_WIDGET_REORDER_TO_FRONT,
            Self::ToBack => f::FORMA_WIDGET_REORDER_TO_BACK,
            Self::Forward => f::FORMA_WIDGET_REORDER_FORWARD,
            Self::Backward => f::FORMA_WIDGET_REORDER_BACKWARD,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaWidgetReorder) -> Option<Self> {
        match v {
            f::FORMA_WIDGET_REORDER_TO_FRONT => Some(Self::ToFront),
            f::FORMA_WIDGET_REORDER_TO_BACK => Some(Self::ToBack),
            f::FORMA_WIDGET_REORDER_FORWARD => Some(Self::Forward),
            f::FORMA_WIDGET_REORDER_BACKWARD => Some(Self::Backward),
            _ => None,
        }
    }
}
impl Default for FormaWidgetReorder { fn default() -> Self { Self::ToFront } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaProgressState {
    None,
    Indeterminate,
    Normal,
    Paused,
    Error,
}
impl FormaProgressState {
    pub(crate) fn to_sys(self) -> f::FormaProgressState {
        match self {
            Self::None => f::FORMA_PROGRESS_NONE,
            Self::Indeterminate => f::FORMA_PROGRESS_INDETERMINATE,
            Self::Normal => f::FORMA_PROGRESS_NORMAL,
            Self::Paused => f::FORMA_PROGRESS_PAUSED,
            Self::Error => f::FORMA_PROGRESS_ERROR,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaProgressState) -> Option<Self> {
        match v {
            f::FORMA_PROGRESS_NONE => Some(Self::None),
            f::FORMA_PROGRESS_INDETERMINATE => Some(Self::Indeterminate),
            f::FORMA_PROGRESS_NORMAL => Some(Self::Normal),
            f::FORMA_PROGRESS_PAUSED => Some(Self::Paused),
            f::FORMA_PROGRESS_ERROR => Some(Self::Error),
            _ => None,
        }
    }
}
impl Default for FormaProgressState { fn default() -> Self { Self::None } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaFlashOperation {
    Cancel,
    Briefly,
    UntilFocused,
}
impl FormaFlashOperation {
    pub(crate) fn to_sys(self) -> f::FormaFlashOperation {
        match self {
            Self::Cancel => f::FORMA_FLASH_CANCEL,
            Self::Briefly => f::FORMA_FLASH_BRIEFLY,
            Self::UntilFocused => f::FORMA_FLASH_UNTIL_FOCUSED,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaFlashOperation) -> Option<Self> {
        match v {
            f::FORMA_FLASH_CANCEL => Some(Self::Cancel),
            f::FORMA_FLASH_BRIEFLY => Some(Self::Briefly),
            f::FORMA_FLASH_UNTIL_FOCUSED => Some(Self::UntilFocused),
            _ => None,
        }
    }
}
impl Default for FormaFlashOperation { fn default() -> Self { Self::Cancel } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaWindowState {
    Normal,
    Minimized,
    Maximized,
}
impl FormaWindowState {
    pub(crate) fn to_sys(self) -> f::FormaWindowState {
        match self {
            Self::Normal => f::FORMA_WINDOW_STATE_NORMAL,
            Self::Minimized => f::FORMA_WINDOW_STATE_MINIMIZED,
            Self::Maximized => f::FORMA_WINDOW_STATE_MAXIMIZED,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaWindowState) -> Option<Self> {
        match v {
            f::FORMA_WINDOW_STATE_NORMAL => Some(Self::Normal),
            f::FORMA_WINDOW_STATE_MINIMIZED => Some(Self::Minimized),
            f::FORMA_WINDOW_STATE_MAXIMIZED => Some(Self::Maximized),
            _ => None,
        }
    }
}
impl Default for FormaWindowState { fn default() -> Self { Self::Normal } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaDirection {
    Unset,
    Vertical,
    Horizontal,
}
impl FormaDirection {
    pub(crate) fn to_sys(self) -> f::FormaDirection {
        match self {
            Self::Unset => f::FORMA_DIRECTION_UNSET,
            Self::Vertical => f::FORMA_DIRECTION_VERTICAL,
            Self::Horizontal => f::FORMA_DIRECTION_HORIZONTAL,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaDirection) -> Option<Self> {
        match v {
            f::FORMA_DIRECTION_UNSET => Some(Self::Unset),
            f::FORMA_DIRECTION_VERTICAL => Some(Self::Vertical),
            f::FORMA_DIRECTION_HORIZONTAL => Some(Self::Horizontal),
            _ => None,
        }
    }
}
impl Default for FormaDirection { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaJustify {
    Unset,
    Start,
    Center,
    End,
    SpaceBetween,
    SpaceEvenly,
}
impl FormaJustify {
    pub(crate) fn to_sys(self) -> f::FormaJustify {
        match self {
            Self::Unset => f::FORMA_JUSTIFY_UNSET,
            Self::Start => f::FORMA_JUSTIFY_START,
            Self::Center => f::FORMA_JUSTIFY_CENTER,
            Self::End => f::FORMA_JUSTIFY_END,
            Self::SpaceBetween => f::FORMA_JUSTIFY_SPACE_BETWEEN,
            Self::SpaceEvenly => f::FORMA_JUSTIFY_SPACE_EVENLY,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaJustify) -> Option<Self> {
        match v {
            f::FORMA_JUSTIFY_UNSET => Some(Self::Unset),
            f::FORMA_JUSTIFY_START => Some(Self::Start),
            f::FORMA_JUSTIFY_CENTER => Some(Self::Center),
            f::FORMA_JUSTIFY_END => Some(Self::End),
            f::FORMA_JUSTIFY_SPACE_BETWEEN => Some(Self::SpaceBetween),
            f::FORMA_JUSTIFY_SPACE_EVENLY => Some(Self::SpaceEvenly),
            _ => None,
        }
    }
}
impl Default for FormaJustify { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaHorizontalAlign {
    Unset,
    Left,
    Center,
    Right,
}
impl FormaHorizontalAlign {
    pub(crate) fn to_sys(self) -> f::FormaHorizontalAlign {
        match self {
            Self::Unset => f::FORMA_HORIZONTAL_ALIGN_UNSET,
            Self::Left => f::FORMA_HORIZONTAL_ALIGN_LEFT,
            Self::Center => f::FORMA_HORIZONTAL_ALIGN_CENTER,
            Self::Right => f::FORMA_HORIZONTAL_ALIGN_RIGHT,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaHorizontalAlign) -> Option<Self> {
        match v {
            f::FORMA_HORIZONTAL_ALIGN_UNSET => Some(Self::Unset),
            f::FORMA_HORIZONTAL_ALIGN_LEFT => Some(Self::Left),
            f::FORMA_HORIZONTAL_ALIGN_CENTER => Some(Self::Center),
            f::FORMA_HORIZONTAL_ALIGN_RIGHT => Some(Self::Right),
            _ => None,
        }
    }
}
impl Default for FormaHorizontalAlign { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaVerticalAlign {
    Unset,
    Top,
    Center,
    Bottom,
}
impl FormaVerticalAlign {
    pub(crate) fn to_sys(self) -> f::FormaVerticalAlign {
        match self {
            Self::Unset => f::FORMA_VERTICAL_ALIGN_UNSET,
            Self::Top => f::FORMA_VERTICAL_ALIGN_TOP,
            Self::Center => f::FORMA_VERTICAL_ALIGN_CENTER,
            Self::Bottom => f::FORMA_VERTICAL_ALIGN_BOTTOM,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaVerticalAlign) -> Option<Self> {
        match v {
            f::FORMA_VERTICAL_ALIGN_UNSET => Some(Self::Unset),
            f::FORMA_VERTICAL_ALIGN_TOP => Some(Self::Top),
            f::FORMA_VERTICAL_ALIGN_CENTER => Some(Self::Center),
            f::FORMA_VERTICAL_ALIGN_BOTTOM => Some(Self::Bottom),
            _ => None,
        }
    }
}
impl Default for FormaVerticalAlign { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaTextOverflow {
    Unset,
    Clip,
    Ellipsis,
    Wrap,
    Visible,
}
impl FormaTextOverflow {
    pub(crate) fn to_sys(self) -> f::FormaTextOverflow {
        match self {
            Self::Unset => f::FORMA_TEXT_OVERFLOW_UNSET,
            Self::Clip => f::FORMA_TEXT_OVERFLOW_CLIP,
            Self::Ellipsis => f::FORMA_TEXT_OVERFLOW_ELLIPSIS,
            Self::Wrap => f::FORMA_TEXT_OVERFLOW_WRAP,
            Self::Visible => f::FORMA_TEXT_OVERFLOW_VISIBLE,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaTextOverflow) -> Option<Self> {
        match v {
            f::FORMA_TEXT_OVERFLOW_UNSET => Some(Self::Unset),
            f::FORMA_TEXT_OVERFLOW_CLIP => Some(Self::Clip),
            f::FORMA_TEXT_OVERFLOW_ELLIPSIS => Some(Self::Ellipsis),
            f::FORMA_TEXT_OVERFLOW_WRAP => Some(Self::Wrap),
            f::FORMA_TEXT_OVERFLOW_VISIBLE => Some(Self::Visible),
            _ => None,
        }
    }
}
impl Default for FormaTextOverflow { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaInputCaret {
    Unset,
    Line,
    Block,
}
impl FormaInputCaret {
    pub(crate) fn to_sys(self) -> f::FormaInputCaret {
        match self {
            Self::Unset => f::FORMA_INPUT_CARET_UNSET,
            Self::Line => f::FORMA_INPUT_CARET_LINE,
            Self::Block => f::FORMA_INPUT_CARET_BLOCK,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaInputCaret) -> Option<Self> {
        match v {
            f::FORMA_INPUT_CARET_UNSET => Some(Self::Unset),
            f::FORMA_INPUT_CARET_LINE => Some(Self::Line),
            f::FORMA_INPUT_CARET_BLOCK => Some(Self::Block),
            _ => None,
        }
    }
}
impl Default for FormaInputCaret { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaInputFilter {
    Unset,
    Text,
    Ascii,
    Integer,
    Decimal,
    Hexadecimal,
}
impl FormaInputFilter {
    pub(crate) fn to_sys(self) -> f::FormaInputFilter {
        match self {
            Self::Unset => f::FORMA_INPUT_FILTER_UNSET,
            Self::Text => f::FORMA_INPUT_FILTER_TEXT,
            Self::Ascii => f::FORMA_INPUT_FILTER_ASCII,
            Self::Integer => f::FORMA_INPUT_FILTER_INTEGER,
            Self::Decimal => f::FORMA_INPUT_FILTER_DECIMAL,
            Self::Hexadecimal => f::FORMA_INPUT_FILTER_HEXADECIMAL,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaInputFilter) -> Option<Self> {
        match v {
            f::FORMA_INPUT_FILTER_UNSET => Some(Self::Unset),
            f::FORMA_INPUT_FILTER_TEXT => Some(Self::Text),
            f::FORMA_INPUT_FILTER_ASCII => Some(Self::Ascii),
            f::FORMA_INPUT_FILTER_INTEGER => Some(Self::Integer),
            f::FORMA_INPUT_FILTER_DECIMAL => Some(Self::Decimal),
            f::FORMA_INPUT_FILTER_HEXADECIMAL => Some(Self::Hexadecimal),
            _ => None,
        }
    }
}
impl Default for FormaInputFilter { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaImageFit {
    Unset,
    Fill,
    Contain,
    Cover,
    None,
    ScaleDown,
}
impl FormaImageFit {
    pub(crate) fn to_sys(self) -> f::FormaImageFit {
        match self {
            Self::Unset => f::FORMA_IMAGE_FIT_UNSET,
            Self::Fill => f::FORMA_IMAGE_FIT_FILL,
            Self::Contain => f::FORMA_IMAGE_FIT_CONTAIN,
            Self::Cover => f::FORMA_IMAGE_FIT_COVER,
            Self::None => f::FORMA_IMAGE_FIT_NONE,
            Self::ScaleDown => f::FORMA_IMAGE_FIT_SCALE_DOWN,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaImageFit) -> Option<Self> {
        match v {
            f::FORMA_IMAGE_FIT_UNSET => Some(Self::Unset),
            f::FORMA_IMAGE_FIT_FILL => Some(Self::Fill),
            f::FORMA_IMAGE_FIT_CONTAIN => Some(Self::Contain),
            f::FORMA_IMAGE_FIT_COVER => Some(Self::Cover),
            f::FORMA_IMAGE_FIT_NONE => Some(Self::None),
            f::FORMA_IMAGE_FIT_SCALE_DOWN => Some(Self::ScaleDown),
            _ => None,
        }
    }
}
impl Default for FormaImageFit { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaSeparatorStyle {
    Unset,
    Solid,
    Dashed,
    Dotted,
}
impl FormaSeparatorStyle {
    pub(crate) fn to_sys(self) -> f::FormaSeparatorStyle {
        match self {
            Self::Unset => f::FORMA_SEPARATOR_STYLE_UNSET,
            Self::Solid => f::FORMA_SEPARATOR_STYLE_SOLID,
            Self::Dashed => f::FORMA_SEPARATOR_STYLE_DASHED,
            Self::Dotted => f::FORMA_SEPARATOR_STYLE_DOTTED,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaSeparatorStyle) -> Option<Self> {
        match v {
            f::FORMA_SEPARATOR_STYLE_UNSET => Some(Self::Unset),
            f::FORMA_SEPARATOR_STYLE_SOLID => Some(Self::Solid),
            f::FORMA_SEPARATOR_STYLE_DASHED => Some(Self::Dashed),
            f::FORMA_SEPARATOR_STYLE_DOTTED => Some(Self::Dotted),
            _ => None,
        }
    }
}
impl Default for FormaSeparatorStyle { fn default() -> Self { Self::Unset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaSeparatorOrientation {
    OrientationUnset,
    Horizontal,
    Vertical,
}
impl FormaSeparatorOrientation {
    pub(crate) fn to_sys(self) -> f::FormaSeparatorOrientation {
        match self {
            Self::OrientationUnset => f::FORMA_SEPARATOR_ORIENTATION_UNSET,
            Self::Horizontal => f::FORMA_SEPARATOR_HORIZONTAL,
            Self::Vertical => f::FORMA_SEPARATOR_VERTICAL,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaSeparatorOrientation) -> Option<Self> {
        match v {
            f::FORMA_SEPARATOR_ORIENTATION_UNSET => Some(Self::OrientationUnset),
            f::FORMA_SEPARATOR_HORIZONTAL => Some(Self::Horizontal),
            f::FORMA_SEPARATOR_VERTICAL => Some(Self::Vertical),
            _ => None,
        }
    }
}
impl Default for FormaSeparatorOrientation { fn default() -> Self { Self::OrientationUnset } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaEffectType {
    None,
    GaussBackdrop,
}
impl FormaEffectType {
    pub(crate) fn to_sys(self) -> f::FormaEffectType {
        match self {
            Self::None => f::FORMA_EFFECT_NONE,
            Self::GaussBackdrop => f::FORMA_EFFECT_GAUSS_BACKDROP,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaEffectType) -> Option<Self> {
        match v {
            f::FORMA_EFFECT_NONE => Some(Self::None),
            f::FORMA_EFFECT_GAUSS_BACKDROP => Some(Self::GaussBackdrop),
            _ => None,
        }
    }
}
impl Default for FormaEffectType { fn default() -> Self { Self::None } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaEventTargetKind {
    None,
    Blocked,
    Widget,
}
impl FormaEventTargetKind {
    pub(crate) fn to_sys(self) -> f::FormaEventTargetKind {
        match self {
            Self::None => f::FORMA_EVENT_TARGET_NONE,
            Self::Blocked => f::FORMA_EVENT_TARGET_BLOCKED,
            Self::Widget => f::FORMA_EVENT_TARGET_WIDGET,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaEventTargetKind) -> Option<Self> {
        match v {
            f::FORMA_EVENT_TARGET_NONE => Some(Self::None),
            f::FORMA_EVENT_TARGET_BLOCKED => Some(Self::Blocked),
            f::FORMA_EVENT_TARGET_WIDGET => Some(Self::Widget),
            _ => None,
        }
    }
}
impl Default for FormaEventTargetKind { fn default() -> Self { Self::None } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaFileDialogKind {
    Open,
    Save,
    OpenFolder,
}
impl FormaFileDialogKind {
    pub(crate) fn to_sys(self) -> f::FormaFileDialogKind {
        match self {
            Self::Open => f::FORMA_FILE_DIALOG_OPEN,
            Self::Save => f::FORMA_FILE_DIALOG_SAVE,
            Self::OpenFolder => f::FORMA_FILE_DIALOG_OPEN_FOLDER,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaFileDialogKind) -> Option<Self> {
        match v {
            f::FORMA_FILE_DIALOG_OPEN => Some(Self::Open),
            f::FORMA_FILE_DIALOG_SAVE => Some(Self::Save),
            f::FORMA_FILE_DIALOG_OPEN_FOLDER => Some(Self::OpenFolder),
            _ => None,
        }
    }
}
impl Default for FormaFileDialogKind { fn default() -> Self { Self::Open } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaPosMode {
    Px,
    Percent,
    Center,
    End,
    Outset,
}
impl FormaPosMode {
    pub(crate) fn to_sys(self) -> f::FormaPosMode {
        match self {
            Self::Px => f::FORMA_POS_PX,
            Self::Percent => f::FORMA_POS_PERCENT,
            Self::Center => f::FORMA_POS_CENTER,
            Self::End => f::FORMA_POS_END,
            Self::Outset => f::FORMA_POS_OUTSET,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaPosMode) -> Option<Self> {
        match v {
            f::FORMA_POS_PX => Some(Self::Px),
            f::FORMA_POS_PERCENT => Some(Self::Percent),
            f::FORMA_POS_CENTER => Some(Self::Center),
            f::FORMA_POS_END => Some(Self::End),
            f::FORMA_POS_OUTSET => Some(Self::Outset),
            _ => None,
        }
    }
}
impl Default for FormaPosMode { fn default() -> Self { Self::Px } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaSizeMode {
    Auto,
    Fill,
    Fixed,
    Percent,
}
impl FormaSizeMode {
    pub(crate) fn to_sys(self) -> f::FormaSizeMode {
        match self {
            Self::Auto => f::FORMA_SIZE_AUTO,
            Self::Fill => f::FORMA_SIZE_FILL,
            Self::Fixed => f::FORMA_SIZE_FIXED,
            Self::Percent => f::FORMA_SIZE_PERCENT,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaSizeMode) -> Option<Self> {
        match v {
            f::FORMA_SIZE_AUTO => Some(Self::Auto),
            f::FORMA_SIZE_FILL => Some(Self::Fill),
            f::FORMA_SIZE_FIXED => Some(Self::Fixed),
            f::FORMA_SIZE_PERCENT => Some(Self::Percent),
            _ => None,
        }
    }
}
impl Default for FormaSizeMode { fn default() -> Self { Self::Auto } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaTrayEntryType {
    Button,
    Checkbox,
    Separator,
}
impl FormaTrayEntryType {
    pub(crate) fn to_sys(self) -> f::FormaTrayEntryType {
        match self {
            Self::Button => f::FORMA_TRAY_BUTTON,
            Self::Checkbox => f::FORMA_TRAY_CHECKBOX,
            Self::Separator => f::FORMA_TRAY_SEPARATOR,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaTrayEntryType) -> Option<Self> {
        match v {
            f::FORMA_TRAY_BUTTON => Some(Self::Button),
            f::FORMA_TRAY_CHECKBOX => Some(Self::Checkbox),
            f::FORMA_TRAY_SEPARATOR => Some(Self::Separator),
            _ => None,
        }
    }
}
impl Default for FormaTrayEntryType { fn default() -> Self { Self::Button } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
pub enum FormaUIKind {
    None,
    Box,
    Float,
    Label,
    Button,
    Input,
    Checkbox,
    Switch,
    Slider,
    Spinner,
    Progress,
    Image,
    Separator,
    Recycler,
    Component,
}
impl FormaUIKind {
    pub(crate) fn to_sys(self) -> f::FormaUIKind {
        match self {
            Self::None => f::FORMA_UI_NONE,
            Self::Box => f::FORMA_UI_BOX,
            Self::Float => f::FORMA_UI_FLOAT,
            Self::Label => f::FORMA_UI_LABEL,
            Self::Button => f::FORMA_UI_BUTTON,
            Self::Input => f::FORMA_UI_INPUT,
            Self::Checkbox => f::FORMA_UI_CHECKBOX,
            Self::Switch => f::FORMA_UI_SWITCH,
            Self::Slider => f::FORMA_UI_SLIDER,
            Self::Spinner => f::FORMA_UI_SPINNER,
            Self::Progress => f::FORMA_UI_PROGRESS,
            Self::Image => f::FORMA_UI_IMAGE,
            Self::Separator => f::FORMA_UI_SEPARATOR,
            Self::Recycler => f::FORMA_UI_RECYCLER,
            Self::Component => f::FORMA_UI_COMPONENT,
        }
    }
    /// Неизвестное C-значение => None (C допускает произвольный int).
    pub fn from_sys(v: f::FormaUIKind) -> Option<Self> {
        match v {
            f::FORMA_UI_NONE => Some(Self::None),
            f::FORMA_UI_BOX => Some(Self::Box),
            f::FORMA_UI_FLOAT => Some(Self::Float),
            f::FORMA_UI_LABEL => Some(Self::Label),
            f::FORMA_UI_BUTTON => Some(Self::Button),
            f::FORMA_UI_INPUT => Some(Self::Input),
            f::FORMA_UI_CHECKBOX => Some(Self::Checkbox),
            f::FORMA_UI_SWITCH => Some(Self::Switch),
            f::FORMA_UI_SLIDER => Some(Self::Slider),
            f::FORMA_UI_SPINNER => Some(Self::Spinner),
            f::FORMA_UI_PROGRESS => Some(Self::Progress),
            f::FORMA_UI_IMAGE => Some(Self::Image),
            f::FORMA_UI_SEPARATOR => Some(Self::Separator),
            f::FORMA_UI_RECYCLER => Some(Self::Recycler),
            f::FORMA_UI_COMPONENT => Some(Self::Component),
            _ => None,
        }
    }
}
impl Default for FormaUIKind { fn default() -> Self { Self::None } }
