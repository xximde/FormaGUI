//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Безопасные зеркала конфигураций императивного слоя (`Forma*Config`).
//! Имя типа = имя C-структуры, имена полей = имена её полей; владение
//! строками остаётся на стороне Rust (Store живёт весь вызов), поэтому
//! в публичной сигнатуре нет сырых указателей.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::gen_enums::*;
use crate::value::{FormaColor, FormaDimensions, FormaPadding, FormaPos, FormaSize, FormaSpacing, FormaText};

#[derive(Default, Clone)]
pub struct FormaBoxConfig {
    pub direction: Option<FormaDirection>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub spacing: Option<FormaSpacing>,
    pub background: Option<FormaColor>,
    pub rounding: Option<f32>,
    pub scrollable: Option<bool>,
    pub clip: Option<bool>,
    pub name: Option<FormaText>,
    pub justify: Option<FormaJustify>,
}

pub(crate) fn fill_cfg_forma_box_config(p: &FormaBoxConfig, d: &mut f::FormaBoxConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.direction { d.direction = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.spacing { d.spacing = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.scrollable { d.scrollable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.clip { d.clip = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
    if let Some(v) = p.justify { d.justify = v.to_sys(); }
}

/// Readback `f::FormaBoxConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_box_config(s: &f::FormaBoxConfig) -> FormaBoxConfig {
    let mut out = FormaBoxConfig::default();
    out.direction = FormaDirection::from_sys(s.direction);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    out.spacing = FormaSpacing::from_sys(s.spacing);
    out.background = FormaColor::from_sys(s.background);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.scrollable.set { out.scrollable = Some(s.scrollable.value); }
    if s.clip.set { out.clip = Some(s.clip.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out.justify = FormaJustify::from_sys(s.justify);
    out
}

#[derive(Default, Clone)]
pub struct FormaButtonConfig {
    pub text: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub hover_text_color: Option<FormaColor>,
    pub active_text_color: Option<FormaColor>,
    pub border_color: Option<FormaColor>,
    pub border_width: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<f32>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub overflow: Option<FormaTextOverflow>,
    pub disabled: Option<bool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_button_config(p: &FormaButtonConfig, d: &mut f::FormaButtonConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.hover_text_color { d.hover_text_color = v.to_sys(); }
    if let Some(v) = p.active_text_color { d.active_text_color = v.to_sys(); }
    if let Some(v) = p.border_color { d.border.color = v.to_sys(); }
    if let Some(v) = p.border_width { d.border.width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.overflow { d.overflow = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaButtonConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_button_config(s: &f::FormaButtonConfig) -> FormaButtonConfig {
    let mut out = FormaButtonConfig::default();
    out.text = unsafe { crate::value::FormaText::from_sys(s.text) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.hover_text_color = FormaColor::from_sys(s.hover_text_color);
    out.active_text_color = FormaColor::from_sys(s.active_text_color);
    out.border_color = FormaColor::from_sys(s.border.color);
    if s.border.width.set { out.border_width = Some(s.border.width.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.overflow = FormaTextOverflow::from_sys(s.overflow);
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaCheckboxConfig {
    pub checked: Option<bool>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub checked_background: Option<FormaColor>,
    pub mark_color: Option<FormaColor>,
    pub indicator_size: Option<f32>,
    pub mark_inset: Option<f32>,
    pub rounding: Option<f32>,
    pub disabled: Option<bool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_checkbox_config(p: &FormaCheckboxConfig, d: &mut f::FormaCheckboxConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.checked { d.checked = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.checked_background { d.checked_background = v.to_sys(); }
    if let Some(v) = p.mark_color { d.mark_color = v.to_sys(); }
    if let Some(v) = p.indicator_size { d.indicator_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.mark_inset { d.mark_inset = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaCheckboxConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_checkbox_config(s: &f::FormaCheckboxConfig) -> FormaCheckboxConfig {
    let mut out = FormaCheckboxConfig::default();
    if s.checked.set { out.checked = Some(s.checked.value); }
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.checked_background = FormaColor::from_sys(s.checked_background);
    out.mark_color = FormaColor::from_sys(s.mark_color);
    if s.indicator_size.set { out.indicator_size = Some(s.indicator_size.value); }
    if s.mark_inset.set { out.mark_inset = Some(s.mark_inset.value); }
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaFileDialogConfig {
    pub kind: Option<FormaFileDialogKind>,
    pub title: Option<FormaText>,
    pub accept: Option<FormaText>,
    pub cancel: Option<FormaText>,
    pub location: Option<FormaText>,
    pub many: Option<bool>,
}

pub(crate) fn fill_cfg_forma_file_dialog_config(p: &FormaFileDialogConfig, d: &mut f::FormaFileDialogConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.kind { d.kind = v.to_sys(); }
    if let Some(v) = &p.title { d.title = st.text(v); }
    if let Some(v) = &p.accept { d.accept = st.text(v); }
    if let Some(v) = &p.cancel { d.cancel = st.text(v); }
    if let Some(v) = &p.location { d.location = st.text(v); }
    if let Some(v) = p.many { d.many = f::FormaBool { value: v, set: true }; }
}

/// Readback `f::FormaFileDialogConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_file_dialog_config(s: &f::FormaFileDialogConfig) -> FormaFileDialogConfig {
    let mut out = FormaFileDialogConfig::default();
    out.kind = FormaFileDialogKind::from_sys(s.kind);
    out.title = unsafe { crate::value::FormaText::from_sys(s.title) };
    out.accept = unsafe { crate::value::FormaText::from_sys(s.accept) };
    out.cancel = unsafe { crate::value::FormaText::from_sys(s.cancel) };
    out.location = unsafe { crate::value::FormaText::from_sys(s.location) };
    if s.many.set { out.many = Some(s.many.value); }
    out
}

#[derive(Default, Clone)]
pub struct FormaFloatConfig {
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub background: Option<FormaColor>,
    pub rounding: Option<f32>,
    pub scrollable: Option<bool>,
    pub clip: Option<bool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_float_config(p: &FormaFloatConfig, d: &mut f::FormaFloatConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.scrollable { d.scrollable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.clip { d.clip = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaFloatConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_float_config(s: &f::FormaFloatConfig) -> FormaFloatConfig {
    let mut out = FormaFloatConfig::default();
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    out.background = FormaColor::from_sys(s.background);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.scrollable.set { out.scrollable = Some(s.scrollable.value); }
    if s.clip.set { out.clip = Some(s.clip.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaFloatWinConfig {
    pub focusable: Option<bool>,
}

pub(crate) fn fill_cfg_forma_float_win_config(p: &FormaFloatWinConfig, d: &mut f::FormaFloatWinConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.focusable { d.focusable = f::FormaBool { value: v, set: true }; }
}

/// Readback `f::FormaFloatWinConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_float_win_config(s: &f::FormaFloatWinConfig) -> FormaFloatWinConfig {
    let mut out = FormaFloatWinConfig::default();
    if s.focusable.set { out.focusable = Some(s.focusable.value); }
    out
}

#[derive(Default, Clone)]
pub struct FormaImageConfig {
    pub source: Option<crate::image::FormaImage>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub fit: Option<FormaImageFit>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub vertical_alignment: Option<FormaVerticalAlign>,
    pub region_x: Option<f32>,
    pub region_y: Option<f32>,
    pub region_width: Option<f32>,
    pub region_height: Option<f32>,
    pub tint: Option<FormaColor>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_image_config(p: &FormaImageConfig, d: &mut f::FormaImageConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.source { d.source = v.as_raw_mut(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.fit { d.fit = v.to_sys(); }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.vertical_alignment { d.vertical_alignment = v.to_sys(); }
    if let Some(v) = p.region_x { d.region.x = v; }
    if let Some(v) = p.region_y { d.region.y = v; }
    if let Some(v) = p.region_width { d.region.width = v; }
    if let Some(v) = p.region_height { d.region.height = v; }
    if let Some(v) = p.tint { d.tint = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaImageConfig`: поля без флага `set` дают `None`.
/// Не восстанавливаются (указатели на ресурсы ядра): source.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_image_config(s: &f::FormaImageConfig) -> FormaImageConfig {
    let mut out = FormaImageConfig::default();
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.fit = FormaImageFit::from_sys(s.fit);
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.vertical_alignment = FormaVerticalAlign::from_sys(s.vertical_alignment);
    out.region_x = Some(s.region.x);
    out.region_y = Some(s.region.y);
    out.region_width = Some(s.region.width);
    out.region_height = Some(s.region.height);
    out.tint = FormaColor::from_sys(s.tint);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaInputConfig {
    pub text: Option<FormaText>,
    pub placeholder: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub focus_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub placeholder_color: Option<FormaColor>,
    pub cursor_color: Option<FormaColor>,
    pub selection_color: Option<FormaColor>,
    pub selected_text_color: Option<FormaColor>,
    pub border_color: Option<FormaColor>,
    pub border_width: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub cursor_width: Option<f32>,
    pub caret: Option<FormaInputCaret>,
    pub rounding: Option<f32>,
    pub max_length: Option<usize>,
    pub read_only: Option<bool>,
    pub select_all_on_focus: Option<bool>,
    pub multiline: Option<bool>,
    pub filter: Option<FormaInputFilter>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_input_config(p: &FormaInputConfig, d: &mut f::FormaInputConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = &p.placeholder { d.placeholder = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.focus_background { d.focus_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.placeholder_color { d.placeholder_color = v.to_sys(); }
    if let Some(v) = p.cursor_color { d.cursor_color = v.to_sys(); }
    if let Some(v) = p.selection_color { d.selection_color = v.to_sys(); }
    if let Some(v) = p.selected_text_color { d.selected_text_color = v.to_sys(); }
    if let Some(v) = p.border_color { d.border.color = v.to_sys(); }
    if let Some(v) = p.border_width { d.border.width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.cursor_width { d.cursor_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.caret { d.caret = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.max_length { d.max_length = f::FormaCount { value: v, set: true }; }
    if let Some(v) = p.read_only { d.read_only = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.select_all_on_focus { d.select_all_on_focus = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.multiline { d.multiline = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.filter { d.filter = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaInputConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_input_config(s: &f::FormaInputConfig) -> FormaInputConfig {
    let mut out = FormaInputConfig::default();
    out.text = unsafe { crate::value::FormaText::from_sys(s.text) };
    out.placeholder = unsafe { crate::value::FormaText::from_sys(s.placeholder) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.focus_background = FormaColor::from_sys(s.focus_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.placeholder_color = FormaColor::from_sys(s.placeholder_color);
    out.cursor_color = FormaColor::from_sys(s.cursor_color);
    out.selection_color = FormaColor::from_sys(s.selection_color);
    out.selected_text_color = FormaColor::from_sys(s.selected_text_color);
    out.border_color = FormaColor::from_sys(s.border.color);
    if s.border.width.set { out.border_width = Some(s.border.width.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    if s.cursor_width.set { out.cursor_width = Some(s.cursor_width.value); }
    out.caret = FormaInputCaret::from_sys(s.caret);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.max_length.set { out.max_length = Some(s.max_length.value); }
    if s.read_only.set { out.read_only = Some(s.read_only.value); }
    if s.select_all_on_focus.set { out.select_all_on_focus = Some(s.select_all_on_focus.value); }
    if s.multiline.set { out.multiline = Some(s.multiline.value); }
    out.filter = FormaInputFilter::from_sys(s.filter);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaLabelConfig {
    pub text: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<f32>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub vertical_alignment: Option<FormaVerticalAlign>,
    pub overflow: Option<FormaTextOverflow>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_label_config(p: &FormaLabelConfig, d: &mut f::FormaLabelConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.vertical_alignment { d.vertical_alignment = v.to_sys(); }
    if let Some(v) = p.overflow { d.overflow = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaLabelConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_label_config(s: &f::FormaLabelConfig) -> FormaLabelConfig {
    let mut out = FormaLabelConfig::default();
    out.text = unsafe { crate::value::FormaText::from_sys(s.text) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.padding = FormaPadding::from_sys(s.padding);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.vertical_alignment = FormaVerticalAlign::from_sys(s.vertical_alignment);
    out.overflow = FormaTextOverflow::from_sys(s.overflow);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaPopupConfig {
    pub modal: Option<bool>,
    pub close_on_outside_click: Option<bool>,
    pub close_on_escape: Option<bool>,
    pub background: Option<FormaColor>,
    pub rounding: Option<f32>,
}

pub(crate) fn fill_cfg_forma_popup_config(p: &FormaPopupConfig, d: &mut f::FormaPopupConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.modal { d.modal = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.close_on_outside_click { d.close_on_outside_click = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.close_on_escape { d.close_on_escape = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
}

/// Readback `f::FormaPopupConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_popup_config(s: &f::FormaPopupConfig) -> FormaPopupConfig {
    let mut out = FormaPopupConfig::default();
    if s.modal.set { out.modal = Some(s.modal.value); }
    if s.close_on_outside_click.set { out.close_on_outside_click = Some(s.close_on_outside_click.value); }
    if s.close_on_escape.set { out.close_on_escape = Some(s.close_on_escape.value); }
    out.background = FormaColor::from_sys(s.background);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out
}

#[derive(Default, Clone)]
pub struct FormaProgressConfig {
    pub min: Option<f32>,
    pub max: Option<f32>,
    pub value: Option<f32>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub fill_color: Option<FormaColor>,
    pub track_height: Option<f32>,
    pub rounding: Option<f32>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_progress_config(p: &FormaProgressConfig, d: &mut f::FormaProgressConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.min { d.min = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.max { d.max = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.value { d.value = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.fill_color { d.fill_color = v.to_sys(); }
    if let Some(v) = p.track_height { d.track_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaProgressConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_progress_config(s: &f::FormaProgressConfig) -> FormaProgressConfig {
    let mut out = FormaProgressConfig::default();
    if s.min.set { out.min = Some(s.min.value); }
    if s.max.set { out.max = Some(s.max.value); }
    if s.value.set { out.value = Some(s.value.value); }
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.fill_color = FormaColor::from_sys(s.fill_color);
    if s.track_height.set { out.track_height = Some(s.track_height.value); }
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaRecyclerConfig {
    pub name: Option<FormaText>,
    pub direction: Option<FormaDirection>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub spacing: Option<FormaSpacing>,
    pub background: Option<FormaColor>,
    pub rounding: Option<f32>,
    pub scrollable: Option<bool>,
    pub clip: Option<bool>,
    pub justify: Option<FormaJustify>,
    pub default_item_height: Option<f32>,
    pub max_instances: Option<usize>,
    pub overscan: Option<f32>,
}

pub(crate) fn fill_cfg_forma_recycler_config(p: &FormaRecyclerConfig, d: &mut f::FormaRecyclerConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.name { d.name = st.text(v); }
    if let Some(v) = p.direction { d.direction = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.spacing { d.spacing = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.scrollable { d.scrollable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.clip { d.clip = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.justify { d.justify = v.to_sys(); }
    if let Some(v) = p.default_item_height { d.default_item_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_instances { d.max_instances = f::FormaCount { value: v, set: true }; }
    if let Some(v) = p.overscan { d.overscan = f::FormaMetric { value: v, set: true }; }
}

/// Readback `f::FormaRecyclerConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_recycler_config(s: &f::FormaRecyclerConfig) -> FormaRecyclerConfig {
    let mut out = FormaRecyclerConfig::default();
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out.direction = FormaDirection::from_sys(s.direction);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    out.spacing = FormaSpacing::from_sys(s.spacing);
    out.background = FormaColor::from_sys(s.background);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.scrollable.set { out.scrollable = Some(s.scrollable.value); }
    if s.clip.set { out.clip = Some(s.clip.value); }
    out.justify = FormaJustify::from_sys(s.justify);
    if s.default_item_height.set { out.default_item_height = Some(s.default_item_height.value); }
    if s.max_instances.set { out.max_instances = Some(s.max_instances.value); }
    if s.overscan.set { out.overscan = Some(s.overscan.value); }
    out
}

#[derive(Default, Clone)]
pub struct FormaSeparatorConfig {
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub color: Option<FormaColor>,
    pub thickness: Option<f32>,
    pub dash_length: Option<f32>,
    pub gap_length: Option<f32>,
    pub style: Option<FormaSeparatorStyle>,
    pub orientation: Option<FormaSeparatorOrientation>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_separator_config(p: &FormaSeparatorConfig, d: &mut f::FormaSeparatorConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.color { d.color = v.to_sys(); }
    if let Some(v) = p.thickness { d.thickness = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.dash_length { d.dash_length = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.gap_length { d.gap_length = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.style { d.style = v.to_sys(); }
    if let Some(v) = p.orientation { d.orientation = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSeparatorConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_separator_config(s: &f::FormaSeparatorConfig) -> FormaSeparatorConfig {
    let mut out = FormaSeparatorConfig::default();
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.color = FormaColor::from_sys(s.color);
    if s.thickness.set { out.thickness = Some(s.thickness.value); }
    if s.dash_length.set { out.dash_length = Some(s.dash_length.value); }
    if s.gap_length.set { out.gap_length = Some(s.gap_length.value); }
    out.style = FormaSeparatorStyle::from_sys(s.style);
    out.orientation = FormaSeparatorOrientation::from_sys(s.orientation);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSliderConfig {
    pub min: Option<f32>,
    pub max: Option<f32>,
    pub value: Option<f32>,
    pub step: Option<f32>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub fill_color: Option<FormaColor>,
    pub fill_hover_color: Option<FormaColor>,
    pub fill_active_color: Option<FormaColor>,
    pub thumb_color: Option<FormaColor>,
    pub thumb_hover_color: Option<FormaColor>,
    pub thumb_active_color: Option<FormaColor>,
    pub thumb_border_color: Option<FormaColor>,
    pub thumb_border_width: Option<f32>,
    pub track_height: Option<f32>,
    pub rounding: Option<f32>,
    pub thumb_width: Option<f32>,
    pub thumb_height: Option<f32>,
    pub thumb_rounding: Option<f32>,
    pub disabled: Option<bool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_slider_config(p: &FormaSliderConfig, d: &mut f::FormaSliderConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.min { d.min = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.max { d.max = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.value { d.value = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.step { d.step = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.fill_color { d.fill_color = v.to_sys(); }
    if let Some(v) = p.fill_hover_color { d.fill_hover_color = v.to_sys(); }
    if let Some(v) = p.fill_active_color { d.fill_active_color = v.to_sys(); }
    if let Some(v) = p.thumb_color { d.thumb_color = v.to_sys(); }
    if let Some(v) = p.thumb_hover_color { d.thumb_hover_color = v.to_sys(); }
    if let Some(v) = p.thumb_active_color { d.thumb_active_color = v.to_sys(); }
    if let Some(v) = p.thumb_border_color { d.thumb_border.color = v.to_sys(); }
    if let Some(v) = p.thumb_border_width { d.thumb_border.width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.track_height { d.track_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.thumb_width { d.thumb_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.thumb_height { d.thumb_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.thumb_rounding { d.thumb_rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSliderConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_slider_config(s: &f::FormaSliderConfig) -> FormaSliderConfig {
    let mut out = FormaSliderConfig::default();
    if s.min.set { out.min = Some(s.min.value); }
    if s.max.set { out.max = Some(s.max.value); }
    if s.value.set { out.value = Some(s.value.value); }
    if s.step.set { out.step = Some(s.step.value); }
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.fill_color = FormaColor::from_sys(s.fill_color);
    out.fill_hover_color = FormaColor::from_sys(s.fill_hover_color);
    out.fill_active_color = FormaColor::from_sys(s.fill_active_color);
    out.thumb_color = FormaColor::from_sys(s.thumb_color);
    out.thumb_hover_color = FormaColor::from_sys(s.thumb_hover_color);
    out.thumb_active_color = FormaColor::from_sys(s.thumb_active_color);
    out.thumb_border_color = FormaColor::from_sys(s.thumb_border.color);
    if s.thumb_border.width.set { out.thumb_border_width = Some(s.thumb_border.width.value); }
    if s.track_height.set { out.track_height = Some(s.track_height.value); }
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.thumb_width.set { out.thumb_width = Some(s.thumb_width.value); }
    if s.thumb_height.set { out.thumb_height = Some(s.thumb_height.value); }
    if s.thumb_rounding.set { out.thumb_rounding = Some(s.thumb_rounding.value); }
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSpinnerConfig {
    pub index: Option<usize>,
    pub placeholder: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub open_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub placeholder_color: Option<FormaColor>,
    pub border_color: Option<FormaColor>,
    pub border_width: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<f32>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub disabled: Option<bool>,
    pub indicator_color: Option<FormaColor>,
    pub indicator_size: Option<f32>,
    pub indicator_spacing: Option<f32>,
    pub popup_background: Option<FormaColor>,
    pub popup_border_color: Option<FormaColor>,
    pub popup_border_width: Option<f32>,
    pub popup_padding: Option<FormaPadding>,
    pub popup_offset: Option<f32>,
    pub popup_rounding: Option<f32>,
    pub item_background: Option<FormaColor>,
    pub item_hover_background: Option<FormaColor>,
    pub item_active_background: Option<FormaColor>,
    pub selected_item_background: Option<FormaColor>,
    pub item_text_color: Option<FormaColor>,
    pub item_hover_text_color: Option<FormaColor>,
    pub selected_item_text_color: Option<FormaColor>,
    pub item_height: Option<f32>,
    pub item_padding: Option<FormaPadding>,
    pub item_spacing: Option<f32>,
    pub item_rounding: Option<f32>,
    pub max_visible_items: Option<usize>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_spinner_config(p: &FormaSpinnerConfig, d: &mut f::FormaSpinnerConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.index { d.selected.index = v; }
    if let Some(v) = &p.placeholder { d.placeholder = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.open_background { d.open_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.placeholder_color { d.placeholder_color = v.to_sys(); }
    if let Some(v) = p.border_color { d.border.color = v.to_sys(); }
    if let Some(v) = p.border_width { d.border.width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.indicator_color { d.indicator_color = v.to_sys(); }
    if let Some(v) = p.indicator_size { d.indicator_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.indicator_spacing { d.indicator_spacing = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.popup_background { d.popup_background = v.to_sys(); }
    if let Some(v) = p.popup_border_color { d.popup_border.color = v.to_sys(); }
    if let Some(v) = p.popup_border_width { d.popup_border.width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.popup_padding { d.popup_padding = v.to_sys(); }
    if let Some(v) = p.popup_offset { d.popup_offset = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.popup_rounding { d.popup_rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.item_background { d.item_background = v.to_sys(); }
    if let Some(v) = p.item_hover_background { d.item_hover_background = v.to_sys(); }
    if let Some(v) = p.item_active_background { d.item_active_background = v.to_sys(); }
    if let Some(v) = p.selected_item_background { d.selected_item_background = v.to_sys(); }
    if let Some(v) = p.item_text_color { d.item_text_color = v.to_sys(); }
    if let Some(v) = p.item_hover_text_color { d.item_hover_text_color = v.to_sys(); }
    if let Some(v) = p.selected_item_text_color { d.selected_item_text_color = v.to_sys(); }
    if let Some(v) = p.item_height { d.item_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.item_padding { d.item_padding = v.to_sys(); }
    if let Some(v) = p.item_spacing { d.item_spacing = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.item_rounding { d.item_rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.max_visible_items { d.max_visible_items = f::FormaCount { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSpinnerConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_spinner_config(s: &f::FormaSpinnerConfig) -> FormaSpinnerConfig {
    let mut out = FormaSpinnerConfig::default();
    out.index = Some(s.selected.index);
    out.placeholder = unsafe { crate::value::FormaText::from_sys(s.placeholder) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.open_background = FormaColor::from_sys(s.open_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.placeholder_color = FormaColor::from_sys(s.placeholder_color);
    out.border_color = FormaColor::from_sys(s.border.color);
    if s.border.width.set { out.border_width = Some(s.border.width.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out.indicator_color = FormaColor::from_sys(s.indicator_color);
    if s.indicator_size.set { out.indicator_size = Some(s.indicator_size.value); }
    if s.indicator_spacing.set { out.indicator_spacing = Some(s.indicator_spacing.value); }
    out.popup_background = FormaColor::from_sys(s.popup_background);
    out.popup_border_color = FormaColor::from_sys(s.popup_border.color);
    if s.popup_border.width.set { out.popup_border_width = Some(s.popup_border.width.value); }
    out.popup_padding = FormaPadding::from_sys(s.popup_padding);
    if s.popup_offset.set { out.popup_offset = Some(s.popup_offset.value); }
    if s.popup_rounding.set { out.popup_rounding = Some(s.popup_rounding.value); }
    out.item_background = FormaColor::from_sys(s.item_background);
    out.item_hover_background = FormaColor::from_sys(s.item_hover_background);
    out.item_active_background = FormaColor::from_sys(s.item_active_background);
    out.selected_item_background = FormaColor::from_sys(s.selected_item_background);
    out.item_text_color = FormaColor::from_sys(s.item_text_color);
    out.item_hover_text_color = FormaColor::from_sys(s.item_hover_text_color);
    out.selected_item_text_color = FormaColor::from_sys(s.selected_item_text_color);
    if s.item_height.set { out.item_height = Some(s.item_height.value); }
    out.item_padding = FormaPadding::from_sys(s.item_padding);
    if s.item_spacing.set { out.item_spacing = Some(s.item_spacing.value); }
    if s.item_rounding.set { out.item_rounding = Some(s.item_rounding.value); }
    if s.max_visible_items.set { out.max_visible_items = Some(s.max_visible_items.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSwitchConfig {
    pub checked: Option<bool>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<f32>,
    pub max_width: Option<f32>,
    pub min_height: Option<f32>,
    pub max_height: Option<f32>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub checked_background: Option<FormaColor>,
    pub thumb_color: Option<FormaColor>,
    pub rounding: Option<f32>,
    pub thumb_padding: Option<FormaPadding>,
    pub disabled: Option<bool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_switch_config(p: &FormaSwitchConfig, d: &mut f::FormaSwitchConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.checked { d.checked = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_width { d.constraints.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.min_height { d.constraints.min_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.max_height { d.constraints.max_height = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.checked_background { d.checked_background = v.to_sys(); }
    if let Some(v) = p.thumb_color { d.thumb_color = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.thumb_padding { d.thumb_padding = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSwitchConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_switch_config(s: &f::FormaSwitchConfig) -> FormaSwitchConfig {
    let mut out = FormaSwitchConfig::default();
    if s.checked.set { out.checked = Some(s.checked.value); }
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    if s.constraints.min_width.set { out.min_width = Some(s.constraints.min_width.value); }
    if s.constraints.max_width.set { out.max_width = Some(s.constraints.max_width.value); }
    if s.constraints.min_height.set { out.min_height = Some(s.constraints.min_height.value); }
    if s.constraints.max_height.set { out.max_height = Some(s.constraints.max_height.value); }
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.checked_background = FormaColor::from_sys(s.checked_background);
    out.thumb_color = FormaColor::from_sys(s.thumb_color);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out.thumb_padding = FormaPadding::from_sys(s.thumb_padding);
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaTooltipStyle {
    pub background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<f32>,
    pub max_width: Option<f32>,
    pub delay: Option<f64>,
}

pub(crate) fn fill_cfg_forma_tooltip_style(p: &FormaTooltipStyle, d: &mut f::FormaTooltipStyle, st: &mut crate::node::Store) {
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
    if let Some(v) = p.max_width { d.max_width = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = p.delay { d.delay = f::FormaDuration { seconds: v, set: true }; }
}

/// Readback `f::FormaTooltipStyle`: поля без флага `set` дают `None`.
/// Не восстанавливаются (указатели на ресурсы ядра): font.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_tooltip_style(s: &f::FormaTooltipStyle) -> FormaTooltipStyle {
    let mut out = FormaTooltipStyle::default();
    out.background = FormaColor::from_sys(s.background);
    out.text_color = FormaColor::from_sys(s.text_color);
    if s.font_size.set { out.font_size = Some(s.font_size.value); }
    out.padding = FormaPadding::from_sys(s.padding);
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    if s.max_width.set { out.max_width = Some(s.max_width.value); }
    if s.delay.set { out.delay = Some(s.delay.seconds); }
    out
}

#[derive(Default, Clone)]
pub struct FormaTrayConfig {
    pub icon_path: Option<FormaText>,
    pub tooltip: Option<FormaText>,
    pub entry_count: Option<usize>,
}

pub(crate) fn fill_cfg_forma_tray_config(p: &FormaTrayConfig, d: &mut f::FormaTrayConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.icon_path { d.icon_path = st.text(v); }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.entry_count { d.entry_count = v; }
}

/// Readback `f::FormaTrayConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_tray_config(s: &f::FormaTrayConfig) -> FormaTrayConfig {
    let mut out = FormaTrayConfig::default();
    out.icon_path = unsafe { crate::value::FormaText::from_sys(s.icon_path) };
    out.tooltip = unsafe { crate::value::FormaText::from_sys(s.tooltip) };
    out.entry_count = Some(s.entry_count);
    out
}

#[derive(Default, Clone)]
pub struct FormaTrayEntryConfig {
    pub type_: Option<FormaTrayEntryType>,
    pub label: Option<FormaText>,
    pub checked: Option<bool>,
    pub disabled: Option<bool>,
}

pub(crate) fn fill_cfg_forma_tray_entry_config(p: &FormaTrayEntryConfig, d: &mut f::FormaTrayEntryConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.type_ { d.type_ = v.to_sys(); }
    if let Some(v) = &p.label { d.label = st.text(v); }
    if let Some(v) = p.checked { d.checked = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.disabled { d.disabled = f::FormaBool { value: v, set: true }; }
}

/// Readback `f::FormaTrayEntryConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_tray_entry_config(s: &f::FormaTrayEntryConfig) -> FormaTrayEntryConfig {
    let mut out = FormaTrayEntryConfig::default();
    out.type_ = FormaTrayEntryType::from_sys(s.type_);
    out.label = unsafe { crate::value::FormaText::from_sys(s.label) };
    if s.checked.set { out.checked = Some(s.checked.value); }
    if s.disabled.set { out.disabled = Some(s.disabled.value); }
    out
}

#[derive(Default, Clone)]
pub struct FormaWindowConfig {
    pub title: Option<FormaText>,
    pub resizable: Option<bool>,
    pub root_color: Option<FormaColor>,
    pub transparent: Option<bool>,
    pub rounding: Option<f32>,
}

pub(crate) fn fill_cfg_forma_window_config(p: &FormaWindowConfig, d: &mut f::FormaWindowConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.title { d.title = st.text(v); }
    if let Some(v) = p.resizable { d.resizable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.root_color { d.root_color = v.to_sys(); }
    if let Some(v) = p.transparent { d.transparent = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.rounding { d.rounding = f::FormaRounding { value: v, set: true }; }
}

/// Readback `f::FormaWindowConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_window_config(s: &f::FormaWindowConfig) -> FormaWindowConfig {
    let mut out = FormaWindowConfig::default();
    out.title = unsafe { crate::value::FormaText::from_sys(s.title) };
    if s.resizable.set { out.resizable = Some(s.resizable.value); }
    out.root_color = FormaColor::from_sys(s.root_color);
    if s.transparent.set { out.transparent = Some(s.transparent.value); }
    if s.rounding.set { out.rounding = Some(s.rounding.value); }
    out
}
