//! FormaGUI Rust SDK.
//!
//! Слои: `forma-sys` — точное ABI-зеркало публичных заголовков ядра (генератор
//! `rust/tools/sysgen.py`, гейты `rust/tools/abigen.py` и `rust/tools/abi_diff.py`);
//! этот crate — безопасный слой, построенный тем же разбором заголовков
//! (`rust/tools/safegen.py`), поэтому имена типов, имена свойств и покрытие
//! функций берутся из C, а не из списка предположений.
//!
//! Ручные модули: доменные значения (`value`), ошибки (`error`), проверенные
//! дескрипторы (`handle`), мост замыканий (`handler`), materialize-цепочка и
//! pin-корзина (`node`), события (`events`), компоненты (`component`), ресурсы
//! (`font`, `image`), попапы и спутники (`popup`), императивные операции,
//! которых нет в механическом слое (`imperative`), окно (`window`).
//!
//! Документация по темам — `rust/docs` (указатель: `rust/docs/README.md`).

pub mod color;
pub mod clipboard;
mod component;
pub mod diag;
mod error;
mod events;
mod font;
mod gen_cfg;
mod gen_create;
mod gen_enums;
mod gen_get;
mod gen_nodes;
mod gen_widgets;
mod handle;
mod handler;
pub mod imperative;
mod image;
mod node;
mod popup;
/// Доступ к ABI ядра для стендов и отладки: в сборке по умолчанию модуля нет,
/// поэтому публичные сигнатуры слоя не отдают сырых указателей.
#[cfg(feature = "internals")]
pub mod raw;
pub mod screen;
pub mod sysinfo;
pub mod tray;
mod value;
mod widget;
pub mod window;

pub use component::{FormaUIComponent, FuiComponent};
/// Единственный декларатный макрос SDK.
pub use forma_macros::ui;
/// Маски стандартных диапазонов Unicode (`forma_font.h`) — сырые константы
/// ядра для несейф-сценариев; доменный тип — [`FormaFontRange`] из
/// [`font`] (решение A10: полный доменный тип, а не «константы + маска»).
pub use forma_sys::{
    FORMA_FONT_RANGE_ARABIC, FORMA_FONT_RANGE_CJK, FORMA_FONT_RANGE_CYRILLIC,
    FORMA_FONT_RANGE_CYRILLIC_EXTENDED, FORMA_FONT_RANGE_EUROPEAN, FORMA_FONT_RANGE_GREEK,
    FORMA_FONT_RANGE_HEBREW, FORMA_FONT_RANGE_ICONS, FORMA_FONT_RANGE_ICONS_FULL,
    FORMA_FONT_RANGE_LATIN, FORMA_FONT_RANGE_LATIN_EXTENDED, FORMA_FONT_RANGE_MULTILINGUAL,
    FORMA_FONT_RANGE_PUNCTUATION, FORMA_FONT_RANGE_SYMBOLS, FORMA_FONT_RANGE_TEXT,
};
pub use error::{BuildFailure, FormaError, FormaResult};
pub use events::{DragInfo, Event, Events, FormaEventTargetKind, FormaEventType, KeyInfo, Pointer, Wheel};
pub use font::{Desc as FormaFontDesc, FormaFont, FormaFontRange, FormaFontSpan};
pub use gen_cfg::*;
pub use gen_enums::*;
pub use gen_nodes::*;
/// Свободные функции слоя — имена C (Р-6): `forma_version`, буфер обмена,
/// диагностика, папки, валидация имени виджета.
pub use clipboard::{
    forma_clipboard_clear_data, forma_clipboard_get_data, forma_clipboard_get_mime_types,
    forma_clipboard_get_text, forma_clipboard_has_data, forma_clipboard_has_text,
    forma_clipboard_set_data, forma_clipboard_set_text,
};
pub use diag::{
    forma_diag_error_clear, forma_diag_error_describe, forma_diag_error_last, forma_diag_get_level,
    forma_diag_journal_capacity, forma_diag_journal_set_capacity, forma_diag_journal_snapshot,
    forma_diag_journal_text, forma_diag_op_report, forma_diag_set_level,
};
pub use imperative::forma_widget_name_valid;
pub use sysinfo::{
    forma_app_dir, forma_open_url, forma_pref_dir, forma_user_dir, forma_version, forma_version_string,
};
pub use handle::{handle_count, Widget};
pub use image::FormaImage;
pub use node::{take_panic, Node, NodeExt, Store, Tree};
pub use popup::{FormaFloatWinConfig, FormaPopup, FormaPopupConfig};
pub use value::{
    forma_bool, forma_border, forma_color_linear_rgb, forma_color_linear_rgba, forma_count,
    forma_effect_gauss_backdrop, forma_float, forma_image_region, forma_metric, forma_padding,
    forma_rounding, forma_spacing, forma_string, FormaBool, FormaBorder, FormaColor,
    FormaConstraints, FormaCount, FormaDimensions, FormaDuration, FormaEffect, FormaFloat,
    FormaFontRef, FormaImageRegion, FormaPadding, FormaPos, FormaRounding, FormaSize,
    FormaSpinnerSelection, FormaSpacing, FormaText,
};
pub use widget::FormaWidgetReorder;
pub use window::{FormaWindow, FormaWindowConfig, WindowRef, resolve_window};

/// Всё, что нужно типовому приложению: имена совпадают с C.
pub mod prelude {
    pub use crate::{
        component::{FormaUIComponent, FuiComponent},
        events::{Events, FormaEventType, FormaEventTargetKind},
        font::{FormaFont, FormaFontRange, FormaFontSpan},
        gen_cfg::*,
        gen_enums::*,
        gen_nodes::*,
        handle::Widget,
        image::FormaImage,
        node::{Node, NodeExt, Tree},
        imperative::{FormaFileFilter, FormaFilePick, FormaTemplate, FormaUiContext},
        popup::{FormaFloatWinConfig, FormaPopup, FormaPopupConfig},
        tray::{FormaTray, FormaTrayConfig, FormaTrayEntryConfig, FormaTrayEntryId},
        value::{
            forma_bool, forma_border, forma_color_linear_rgb, forma_color_linear_rgba, forma_count,
            forma_effect_gauss_backdrop, forma_float, forma_image_region, forma_metric, forma_padding,
            forma_rounding, forma_spacing, forma_string, FormaBool, FormaBorder, FormaColor,
            FormaConstraints, FormaCount, FormaDimensions, FormaDuration, FormaEffect, FormaFloat,
            FormaFontRef, FormaImageRegion, FormaMetric, FormaPadding, FormaPos, FormaRounding,
            FormaSize, FormaSpinnerSelection, FormaSpacing, FormaText,
        },
        widget::FormaWidgetReorder,
        window::{FormaWindow, FormaWindowConfig, WindowRef, resolve_window},
        BuildFailure, FormaError, FormaResult, ui,
    };
}
