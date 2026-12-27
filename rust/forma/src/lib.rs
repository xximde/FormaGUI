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

pub use component::{FuiComponent, Host};
/// Единственный декларатный макрос SDK.
pub use forma_macros::ui;
pub use error::{BuildFailure, FormaError, FormaResult};
pub use events::{Event, Events, FormaEventType, KeyInfo, Pointer};
pub use font::{Desc as FormaFontDesc, FormaFont, FormaFontSpan};
pub use gen_cfg::*;
pub use gen_enums::*;
pub use gen_nodes::*;
pub use handle::{handle_count, Popup, Widget};
pub use image::FormaImage;
pub use node::{take_panic, Node, NodeExt, Store, Tree};
pub use popup::{FormaFloatWin, FormaFloatWinConfig, FormaPopup, FormaPopupConfig};
pub use value::{
    FormaColor, FormaConstraints, FormaDimensions, FormaPadding, FormaPos, FormaSize, FormaSpacing,
    FormaText,
};
pub use widget::FormaWidgetReorder;
pub use window::{FormaWindow, FormaWindowConfig, WindowRef};

/// Всё, что нужно типовому приложению: имена совпадают с C.
pub mod prelude {
    pub use crate::{
        component::{FuiComponent, Host},
        events::{Events, FormaEventType},
        font::{FormaFont, FormaFontSpan},
        gen_cfg::*,
        gen_enums::*,
        gen_nodes::*,
        handle::Widget,
        image::FormaImage,
        node::{Node, NodeExt, Tree},
        imperative::{FormaFileFilter, FormaFilePick, FormaTemplate, FormaUiContext},
        popup::{FormaFloatWin, FormaFloatWinConfig, FormaPopup, FormaPopupConfig},
        value::{
            FormaColor, FormaConstraints, FormaDimensions, FormaPadding, FormaPos, FormaSize,
            FormaSpacing, FormaText,
        },
        widget::FormaWidgetReorder,
        window::{FormaWindow, FormaWindowConfig, WindowRef},
        BuildFailure, FormaError, FormaResult, ui,
    };
}

/// Версия ядра (`forma_version_string`) — удобно для логов и проверки, что
/// собранное SDK смотрит на ожидаемую библиотеку.
pub fn version() -> String {
    unsafe {
        let p = forma_sys::forma_version_string();
        if p.is_null() {
            return String::new();
        }
        std::ffi::CStr::from_ptr(p).to_string_lossy().into_owned()
    }
}
