//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Безопасные зеркала конфигураций императивного слоя (`Forma*Config`).
//! Имя типа = имя C-структуры, имена полей = имена её полей; владение
//! строками остаётся на стороне Rust (Store живёт весь вызов), поэтому
//! в публичной сигнатуре нет сырых указателей.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::gen_enums::*;
use crate::value::{FormaBool, FormaBorder, FormaColor, FormaCount, FormaDimensions, FormaDuration,
                FormaEffect, FormaFloat, FormaFontRef, FormaImageRegion, FormaMetric, FormaPadding,
                FormaPos, FormaRounding, FormaSize, FormaSpinnerSelection, FormaSpacing, FormaText};

#[derive(Default, Clone)]
pub struct FormaBoxConfig {
    pub direction: Option<FormaDirection>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub padding: Option<FormaPadding>,
    pub spacing: Option<FormaSpacing>,
    pub background: Option<FormaColor>,
    pub rounding: Option<FormaRounding>,
    pub scrollable: Option<FormaBool>,
    pub clip: Option<FormaBool>,
    pub effects: Option<Vec<FormaEffect>>,
    pub name: Option<FormaText>,
    pub justify: Option<FormaJustify>,
}

pub(crate) fn fill_cfg_forma_box_config(p: &FormaBoxConfig, d: &mut f::FormaBoxConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.direction { d.direction = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.spacing { d.spacing = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.scrollable { d.scrollable = v.to_sys(); }
    if let Some(v) = p.clip { d.clip = v.to_sys(); }
    if let Some(v) = &p.effects { d.effects = st.effects(v); }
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
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.padding = FormaPadding::from_sys(s.padding);
    out.spacing = FormaSpacing::from_sys(s.spacing);
    out.background = FormaColor::from_sys(s.background);
    out.rounding = crate::value::rounding(s.rounding);
    out.scrollable = crate::value::bool(s.scrollable);
    out.clip = crate::value::bool(s.clip);
    out.effects = unsafe { crate::value::effects_from_sys(s.effects) };
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out.justify = FormaJustify::from_sys(s.justify);
    out
}

#[derive(Default, Clone)]
pub struct FormaButtonConfig {
    pub text: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub hover_text_color: Option<FormaColor>,
    pub active_text_color: Option<FormaColor>,
    pub border: Option<FormaBorder>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<FormaRounding>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub overflow: Option<FormaTextOverflow>,
    pub disabled: Option<FormaBool>,
    pub effects: Option<Vec<FormaEffect>>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_button_config(p: &FormaButtonConfig, d: &mut f::FormaButtonConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.hover_text_color { d.hover_text_color = v.to_sys(); }
    if let Some(v) = p.active_text_color { d.active_text_color = v.to_sys(); }
    if let Some(v) = p.border { d.border = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.overflow { d.overflow = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = v.to_sys(); }
    if let Some(v) = &p.effects { d.effects = st.effects(v); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaButtonConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_button_config(s: &f::FormaButtonConfig) -> FormaButtonConfig {
    let mut out = FormaButtonConfig::default();
    out.text = unsafe { crate::value::FormaText::from_sys(s.text) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.hover_text_color = FormaColor::from_sys(s.hover_text_color);
    out.active_text_color = FormaColor::from_sys(s.active_text_color);
    out.border = FormaBorder::from_sys(s.border);
    out.padding = FormaPadding::from_sys(s.padding);
    out.rounding = crate::value::rounding(s.rounding);
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.overflow = FormaTextOverflow::from_sys(s.overflow);
    out.disabled = crate::value::bool(s.disabled);
    out.effects = unsafe { crate::value::effects_from_sys(s.effects) };
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaCheckboxConfig {
    pub checked: Option<FormaBool>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub checked_background: Option<FormaColor>,
    pub mark_color: Option<FormaColor>,
    pub indicator_size: Option<FormaMetric>,
    pub mark_inset: Option<FormaMetric>,
    pub rounding: Option<FormaRounding>,
    pub disabled: Option<FormaBool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_checkbox_config(p: &FormaCheckboxConfig, d: &mut f::FormaCheckboxConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.checked { d.checked = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.checked_background { d.checked_background = v.to_sys(); }
    if let Some(v) = p.mark_color { d.mark_color = v.to_sys(); }
    if let Some(v) = p.indicator_size { d.indicator_size = v.to_sys(); }
    if let Some(v) = p.mark_inset { d.mark_inset = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaCheckboxConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_checkbox_config(s: &f::FormaCheckboxConfig) -> FormaCheckboxConfig {
    let mut out = FormaCheckboxConfig::default();
    out.checked = crate::value::bool(s.checked);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.checked_background = FormaColor::from_sys(s.checked_background);
    out.mark_color = FormaColor::from_sys(s.mark_color);
    out.indicator_size = crate::value::metric(s.indicator_size);
    out.mark_inset = crate::value::metric(s.mark_inset);
    out.rounding = crate::value::rounding(s.rounding);
    out.disabled = crate::value::bool(s.disabled);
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
    pub many: Option<FormaBool>,
}

pub(crate) fn fill_cfg_forma_file_dialog_config(p: &FormaFileDialogConfig, d: &mut f::FormaFileDialogConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.kind { d.kind = v.to_sys(); }
    if let Some(v) = &p.title { d.title = st.text(v); }
    if let Some(v) = &p.accept { d.accept = st.text(v); }
    if let Some(v) = &p.cancel { d.cancel = st.text(v); }
    if let Some(v) = &p.location { d.location = st.text(v); }
    if let Some(v) = p.many { d.many = v.to_sys(); }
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
    out.many = crate::value::bool(s.many);
    out
}

#[derive(Default, Clone)]
pub struct FormaFloatConfig {
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub padding: Option<FormaPadding>,
    pub background: Option<FormaColor>,
    pub rounding: Option<FormaRounding>,
    pub scrollable: Option<FormaBool>,
    pub clip: Option<FormaBool>,
    pub effects: Option<Vec<FormaEffect>>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_float_config(p: &FormaFloatConfig, d: &mut f::FormaFloatConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.scrollable { d.scrollable = v.to_sys(); }
    if let Some(v) = p.clip { d.clip = v.to_sys(); }
    if let Some(v) = &p.effects { d.effects = st.effects(v); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaFloatConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_float_config(s: &f::FormaFloatConfig) -> FormaFloatConfig {
    let mut out = FormaFloatConfig::default();
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.padding = FormaPadding::from_sys(s.padding);
    out.background = FormaColor::from_sys(s.background);
    out.rounding = crate::value::rounding(s.rounding);
    out.scrollable = crate::value::bool(s.scrollable);
    out.clip = crate::value::bool(s.clip);
    out.effects = unsafe { crate::value::effects_from_sys(s.effects) };
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaImageConfig {
    pub source: Option<crate::image::FormaImage>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub fit: Option<FormaImageFit>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub vertical_alignment: Option<FormaVerticalAlign>,
    pub region: Option<FormaImageRegion>,
    pub tint: Option<FormaColor>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_image_config(p: &FormaImageConfig, d: &mut f::FormaImageConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.source { d.source = v.as_raw_mut(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.fit { d.fit = v.to_sys(); }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.vertical_alignment { d.vertical_alignment = v.to_sys(); }
    if let Some(v) = p.region { d.region = v.to_sys(); }
    if let Some(v) = p.tint { d.tint = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaImageConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_image_config(s: &f::FormaImageConfig) -> FormaImageConfig {
    let mut out = FormaImageConfig::default();
    if !s.source.is_null() { out.source = crate::image::image_from_raw(s.source); }
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.fit = FormaImageFit::from_sys(s.fit);
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.vertical_alignment = FormaVerticalAlign::from_sys(s.vertical_alignment);
    out.region = FormaImageRegion::from_sys(s.region);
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
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub focus_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub placeholder_color: Option<FormaColor>,
    pub cursor_color: Option<FormaColor>,
    pub selection_color: Option<FormaColor>,
    pub selected_text_color: Option<FormaColor>,
    pub border: Option<FormaBorder>,
    pub padding: Option<FormaPadding>,
    pub cursor_width: Option<FormaMetric>,
    pub caret: Option<FormaInputCaret>,
    pub rounding: Option<FormaRounding>,
    pub max_length: Option<FormaCount>,
    pub read_only: Option<FormaBool>,
    pub select_all_on_focus: Option<FormaBool>,
    pub multiline: Option<FormaBool>,
    pub filter: Option<FormaInputFilter>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_input_config(p: &FormaInputConfig, d: &mut f::FormaInputConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = &p.placeholder { d.placeholder = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.focus_background { d.focus_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.placeholder_color { d.placeholder_color = v.to_sys(); }
    if let Some(v) = p.cursor_color { d.cursor_color = v.to_sys(); }
    if let Some(v) = p.selection_color { d.selection_color = v.to_sys(); }
    if let Some(v) = p.selected_text_color { d.selected_text_color = v.to_sys(); }
    if let Some(v) = p.border { d.border = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.cursor_width { d.cursor_width = v.to_sys(); }
    if let Some(v) = p.caret { d.caret = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.max_length { d.max_length = v.to_sys(); }
    if let Some(v) = p.read_only { d.read_only = v.to_sys(); }
    if let Some(v) = p.select_all_on_focus { d.select_all_on_focus = v.to_sys(); }
    if let Some(v) = p.multiline { d.multiline = v.to_sys(); }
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
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.focus_background = FormaColor::from_sys(s.focus_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.placeholder_color = FormaColor::from_sys(s.placeholder_color);
    out.cursor_color = FormaColor::from_sys(s.cursor_color);
    out.selection_color = FormaColor::from_sys(s.selection_color);
    out.selected_text_color = FormaColor::from_sys(s.selected_text_color);
    out.border = FormaBorder::from_sys(s.border);
    out.padding = FormaPadding::from_sys(s.padding);
    out.cursor_width = crate::value::metric(s.cursor_width);
    out.caret = FormaInputCaret::from_sys(s.caret);
    out.rounding = crate::value::rounding(s.rounding);
    out.max_length = crate::value::count(s.max_length);
    out.read_only = crate::value::bool(s.read_only);
    out.select_all_on_focus = crate::value::bool(s.select_all_on_focus);
    out.multiline = crate::value::bool(s.multiline);
    out.filter = FormaInputFilter::from_sys(s.filter);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaLabelConfig {
    pub text: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<FormaRounding>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub vertical_alignment: Option<FormaVerticalAlign>,
    pub overflow: Option<FormaTextOverflow>,
    pub effects: Option<Vec<FormaEffect>>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_label_config(p: &FormaLabelConfig, d: &mut f::FormaLabelConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.text { d.text = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.vertical_alignment { d.vertical_alignment = v.to_sys(); }
    if let Some(v) = p.overflow { d.overflow = v.to_sys(); }
    if let Some(v) = &p.effects { d.effects = st.effects(v); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaLabelConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_label_config(s: &f::FormaLabelConfig) -> FormaLabelConfig {
    let mut out = FormaLabelConfig::default();
    out.text = unsafe { crate::value::FormaText::from_sys(s.text) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.padding = FormaPadding::from_sys(s.padding);
    out.rounding = crate::value::rounding(s.rounding);
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.vertical_alignment = FormaVerticalAlign::from_sys(s.vertical_alignment);
    out.overflow = FormaTextOverflow::from_sys(s.overflow);
    out.effects = unsafe { crate::value::effects_from_sys(s.effects) };
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaProgressConfig {
    pub min: Option<FormaFloat>,
    pub max: Option<FormaFloat>,
    pub value: Option<FormaFloat>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub fill_color: Option<FormaColor>,
    pub track_height: Option<FormaMetric>,
    pub rounding: Option<FormaRounding>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_progress_config(p: &FormaProgressConfig, d: &mut f::FormaProgressConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.min { d.min = v.to_sys(); }
    if let Some(v) = p.max { d.max = v.to_sys(); }
    if let Some(v) = p.value { d.value = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.fill_color { d.fill_color = v.to_sys(); }
    if let Some(v) = p.track_height { d.track_height = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaProgressConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_progress_config(s: &f::FormaProgressConfig) -> FormaProgressConfig {
    let mut out = FormaProgressConfig::default();
    out.min = crate::value::float(s.min);
    out.max = crate::value::float(s.max);
    out.value = crate::value::float(s.value);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.fill_color = FormaColor::from_sys(s.fill_color);
    out.track_height = crate::value::metric(s.track_height);
    out.rounding = crate::value::rounding(s.rounding);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaRecyclerConfig {
    pub name: Option<FormaText>,
    pub direction: Option<FormaDirection>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub padding: Option<FormaPadding>,
    pub spacing: Option<FormaSpacing>,
    pub background: Option<FormaColor>,
    pub rounding: Option<FormaRounding>,
    pub scrollable: Option<FormaBool>,
    pub clip: Option<FormaBool>,
    pub effects: Option<Vec<FormaEffect>>,
    pub justify: Option<FormaJustify>,
    pub default_item_height: Option<FormaMetric>,
    pub max_instances: Option<FormaCount>,
    pub overscan: Option<FormaMetric>,
}

pub(crate) fn fill_cfg_forma_recycler_config(p: &FormaRecyclerConfig, d: &mut f::FormaRecyclerConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.name { d.name = st.text(v); }
    if let Some(v) = p.direction { d.direction = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.spacing { d.spacing = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.scrollable { d.scrollable = v.to_sys(); }
    if let Some(v) = p.clip { d.clip = v.to_sys(); }
    if let Some(v) = &p.effects { d.effects = st.effects(v); }
    if let Some(v) = p.justify { d.justify = v.to_sys(); }
    if let Some(v) = p.default_item_height { d.default_item_height = v.to_sys(); }
    if let Some(v) = p.max_instances { d.max_instances = v.to_sys(); }
    if let Some(v) = p.overscan { d.overscan = v.to_sys(); }
}

/// Readback `f::FormaRecyclerConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_recycler_config(s: &f::FormaRecyclerConfig) -> FormaRecyclerConfig {
    let mut out = FormaRecyclerConfig::default();
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out.direction = FormaDirection::from_sys(s.direction);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.padding = FormaPadding::from_sys(s.padding);
    out.spacing = FormaSpacing::from_sys(s.spacing);
    out.background = FormaColor::from_sys(s.background);
    out.rounding = crate::value::rounding(s.rounding);
    out.scrollable = crate::value::bool(s.scrollable);
    out.clip = crate::value::bool(s.clip);
    out.effects = unsafe { crate::value::effects_from_sys(s.effects) };
    out.justify = FormaJustify::from_sys(s.justify);
    out.default_item_height = crate::value::metric(s.default_item_height);
    out.max_instances = crate::value::count(s.max_instances);
    out.overscan = crate::value::metric(s.overscan);
    out
}

#[derive(Default, Clone)]
pub struct FormaSeparatorConfig {
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub color: Option<FormaColor>,
    pub thickness: Option<FormaMetric>,
    pub dash_length: Option<FormaMetric>,
    pub gap_length: Option<FormaMetric>,
    pub style: Option<FormaSeparatorStyle>,
    pub orientation: Option<FormaSeparatorOrientation>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_separator_config(p: &FormaSeparatorConfig, d: &mut f::FormaSeparatorConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.color { d.color = v.to_sys(); }
    if let Some(v) = p.thickness { d.thickness = v.to_sys(); }
    if let Some(v) = p.dash_length { d.dash_length = v.to_sys(); }
    if let Some(v) = p.gap_length { d.gap_length = v.to_sys(); }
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
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.color = FormaColor::from_sys(s.color);
    out.thickness = crate::value::metric(s.thickness);
    out.dash_length = crate::value::metric(s.dash_length);
    out.gap_length = crate::value::metric(s.gap_length);
    out.style = FormaSeparatorStyle::from_sys(s.style);
    out.orientation = FormaSeparatorOrientation::from_sys(s.orientation);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSliderConfig {
    pub min: Option<FormaFloat>,
    pub max: Option<FormaFloat>,
    pub value: Option<FormaFloat>,
    pub step: Option<FormaFloat>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub fill_color: Option<FormaColor>,
    pub fill_hover_color: Option<FormaColor>,
    pub fill_active_color: Option<FormaColor>,
    pub thumb_color: Option<FormaColor>,
    pub thumb_hover_color: Option<FormaColor>,
    pub thumb_active_color: Option<FormaColor>,
    pub thumb_border: Option<FormaBorder>,
    pub track_height: Option<FormaMetric>,
    pub rounding: Option<FormaRounding>,
    pub thumb_width: Option<FormaMetric>,
    pub thumb_height: Option<FormaMetric>,
    pub thumb_rounding: Option<FormaRounding>,
    pub disabled: Option<FormaBool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_slider_config(p: &FormaSliderConfig, d: &mut f::FormaSliderConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.min { d.min = v.to_sys(); }
    if let Some(v) = p.max { d.max = v.to_sys(); }
    if let Some(v) = p.value { d.value = v.to_sys(); }
    if let Some(v) = p.step { d.step = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.fill_color { d.fill_color = v.to_sys(); }
    if let Some(v) = p.fill_hover_color { d.fill_hover_color = v.to_sys(); }
    if let Some(v) = p.fill_active_color { d.fill_active_color = v.to_sys(); }
    if let Some(v) = p.thumb_color { d.thumb_color = v.to_sys(); }
    if let Some(v) = p.thumb_hover_color { d.thumb_hover_color = v.to_sys(); }
    if let Some(v) = p.thumb_active_color { d.thumb_active_color = v.to_sys(); }
    if let Some(v) = p.thumb_border { d.thumb_border = v.to_sys(); }
    if let Some(v) = p.track_height { d.track_height = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.thumb_width { d.thumb_width = v.to_sys(); }
    if let Some(v) = p.thumb_height { d.thumb_height = v.to_sys(); }
    if let Some(v) = p.thumb_rounding { d.thumb_rounding = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSliderConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_slider_config(s: &f::FormaSliderConfig) -> FormaSliderConfig {
    let mut out = FormaSliderConfig::default();
    out.min = crate::value::float(s.min);
    out.max = crate::value::float(s.max);
    out.value = crate::value::float(s.value);
    out.step = crate::value::float(s.step);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.fill_color = FormaColor::from_sys(s.fill_color);
    out.fill_hover_color = FormaColor::from_sys(s.fill_hover_color);
    out.fill_active_color = FormaColor::from_sys(s.fill_active_color);
    out.thumb_color = FormaColor::from_sys(s.thumb_color);
    out.thumb_hover_color = FormaColor::from_sys(s.thumb_hover_color);
    out.thumb_active_color = FormaColor::from_sys(s.thumb_active_color);
    out.thumb_border = FormaBorder::from_sys(s.thumb_border);
    out.track_height = crate::value::metric(s.track_height);
    out.rounding = crate::value::rounding(s.rounding);
    out.thumb_width = crate::value::metric(s.thumb_width);
    out.thumb_height = crate::value::metric(s.thumb_height);
    out.thumb_rounding = crate::value::rounding(s.thumb_rounding);
    out.disabled = crate::value::bool(s.disabled);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSpinnerConfig {
    pub values: Option<Vec<FormaText>>,
    pub selected: FormaSpinnerSelection,
    pub placeholder: Option<FormaText>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub open_background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub placeholder_color: Option<FormaColor>,
    pub border: Option<FormaBorder>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<FormaRounding>,
    pub horizontal_alignment: Option<FormaHorizontalAlign>,
    pub disabled: Option<FormaBool>,
    pub indicator_color: Option<FormaColor>,
    pub indicator_size: Option<FormaMetric>,
    pub indicator_spacing: Option<FormaMetric>,
    pub popup_background: Option<FormaColor>,
    pub popup_border: Option<FormaBorder>,
    pub popup_padding: Option<FormaPadding>,
    pub popup_offset: Option<FormaMetric>,
    pub popup_rounding: Option<FormaRounding>,
    pub item_background: Option<FormaColor>,
    pub item_hover_background: Option<FormaColor>,
    pub item_active_background: Option<FormaColor>,
    pub selected_item_background: Option<FormaColor>,
    pub item_text_color: Option<FormaColor>,
    pub item_hover_text_color: Option<FormaColor>,
    pub selected_item_text_color: Option<FormaColor>,
    pub item_height: Option<FormaMetric>,
    pub item_padding: Option<FormaPadding>,
    pub item_spacing: Option<FormaMetric>,
    pub item_rounding: Option<FormaRounding>,
    pub max_visible_items: Option<FormaCount>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_spinner_config(p: &FormaSpinnerConfig, d: &mut f::FormaSpinnerConfig, st: &mut crate::node::Store) {
    if let Some(v) = &p.values {
        let (__items, __count) = st.cstr_array(v);
        d.values = f::FormaSpinnerValues { items: __items, count: __count, set: true };
    }
    d.selected = p.selected.to_sys();
    if let Some(v) = &p.placeholder { d.placeholder = st.text(v); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.open_background { d.open_background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = p.placeholder_color { d.placeholder_color = v.to_sys(); }
    if let Some(v) = p.border { d.border = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.horizontal_alignment { d.horizontal_alignment = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = v.to_sys(); }
    if let Some(v) = p.indicator_color { d.indicator_color = v.to_sys(); }
    if let Some(v) = p.indicator_size { d.indicator_size = v.to_sys(); }
    if let Some(v) = p.indicator_spacing { d.indicator_spacing = v.to_sys(); }
    if let Some(v) = p.popup_background { d.popup_background = v.to_sys(); }
    if let Some(v) = p.popup_border { d.popup_border = v.to_sys(); }
    if let Some(v) = p.popup_padding { d.popup_padding = v.to_sys(); }
    if let Some(v) = p.popup_offset { d.popup_offset = v.to_sys(); }
    if let Some(v) = p.popup_rounding { d.popup_rounding = v.to_sys(); }
    if let Some(v) = p.item_background { d.item_background = v.to_sys(); }
    if let Some(v) = p.item_hover_background { d.item_hover_background = v.to_sys(); }
    if let Some(v) = p.item_active_background { d.item_active_background = v.to_sys(); }
    if let Some(v) = p.selected_item_background { d.selected_item_background = v.to_sys(); }
    if let Some(v) = p.item_text_color { d.item_text_color = v.to_sys(); }
    if let Some(v) = p.item_hover_text_color { d.item_hover_text_color = v.to_sys(); }
    if let Some(v) = p.selected_item_text_color { d.selected_item_text_color = v.to_sys(); }
    if let Some(v) = p.item_height { d.item_height = v.to_sys(); }
    if let Some(v) = p.item_padding { d.item_padding = v.to_sys(); }
    if let Some(v) = p.item_spacing { d.item_spacing = v.to_sys(); }
    if let Some(v) = p.item_rounding { d.item_rounding = v.to_sys(); }
    if let Some(v) = p.max_visible_items { d.max_visible_items = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSpinnerConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_spinner_config(s: &f::FormaSpinnerConfig) -> FormaSpinnerConfig {
    let mut out = FormaSpinnerConfig::default();
    out.values = unsafe { crate::value::values_from_sys(s.values) };
    out.selected = FormaSpinnerSelection::from_sys(s.selected);
    out.placeholder = unsafe { crate::value::FormaText::from_sys(s.placeholder) };
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.open_background = FormaColor::from_sys(s.open_background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.placeholder_color = FormaColor::from_sys(s.placeholder_color);
    out.border = FormaBorder::from_sys(s.border);
    out.padding = FormaPadding::from_sys(s.padding);
    out.rounding = crate::value::rounding(s.rounding);
    out.horizontal_alignment = FormaHorizontalAlign::from_sys(s.horizontal_alignment);
    out.disabled = crate::value::bool(s.disabled);
    out.indicator_color = FormaColor::from_sys(s.indicator_color);
    out.indicator_size = crate::value::metric(s.indicator_size);
    out.indicator_spacing = crate::value::metric(s.indicator_spacing);
    out.popup_background = FormaColor::from_sys(s.popup_background);
    out.popup_border = FormaBorder::from_sys(s.popup_border);
    out.popup_padding = FormaPadding::from_sys(s.popup_padding);
    out.popup_offset = crate::value::metric(s.popup_offset);
    out.popup_rounding = crate::value::rounding(s.popup_rounding);
    out.item_background = FormaColor::from_sys(s.item_background);
    out.item_hover_background = FormaColor::from_sys(s.item_hover_background);
    out.item_active_background = FormaColor::from_sys(s.item_active_background);
    out.selected_item_background = FormaColor::from_sys(s.selected_item_background);
    out.item_text_color = FormaColor::from_sys(s.item_text_color);
    out.item_hover_text_color = FormaColor::from_sys(s.item_hover_text_color);
    out.selected_item_text_color = FormaColor::from_sys(s.selected_item_text_color);
    out.item_height = crate::value::metric(s.item_height);
    out.item_padding = FormaPadding::from_sys(s.item_padding);
    out.item_spacing = crate::value::metric(s.item_spacing);
    out.item_rounding = crate::value::rounding(s.item_rounding);
    out.max_visible_items = crate::value::count(s.max_visible_items);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaSwitchConfig {
    pub checked: Option<FormaBool>,
    pub width: Option<FormaSize>,
    pub height: Option<FormaSize>,
    pub min_width: Option<FormaMetric>,
    pub max_width: Option<FormaMetric>,
    pub min_height: Option<FormaMetric>,
    pub max_height: Option<FormaMetric>,
    pub background: Option<FormaColor>,
    pub hover_background: Option<FormaColor>,
    pub active_background: Option<FormaColor>,
    pub checked_background: Option<FormaColor>,
    pub thumb_color: Option<FormaColor>,
    pub rounding: Option<FormaRounding>,
    pub thumb_padding: Option<FormaPadding>,
    pub disabled: Option<FormaBool>,
    pub name: Option<FormaText>,
}

pub(crate) fn fill_cfg_forma_switch_config(p: &FormaSwitchConfig, d: &mut f::FormaSwitchConfig, st: &mut crate::node::Store) {
    if let Some(v) = p.checked { d.checked = v.to_sys(); }
    if let Some(v) = p.width { d.size.width = v.to_sys(); }
    if let Some(v) = p.height { d.size.height = v.to_sys(); }
    if let Some(v) = p.min_width { d.constraints.min_width = v.to_sys(); }
    if let Some(v) = p.max_width { d.constraints.max_width = v.to_sys(); }
    if let Some(v) = p.min_height { d.constraints.min_height = v.to_sys(); }
    if let Some(v) = p.max_height { d.constraints.max_height = v.to_sys(); }
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.hover_background { d.hover_background = v.to_sys(); }
    if let Some(v) = p.active_background { d.active_background = v.to_sys(); }
    if let Some(v) = p.checked_background { d.checked_background = v.to_sys(); }
    if let Some(v) = p.thumb_color { d.thumb_color = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.thumb_padding { d.thumb_padding = v.to_sys(); }
    if let Some(v) = p.disabled { d.disabled = v.to_sys(); }
    if let Some(v) = &p.name { d.name = st.text(v); }
}

/// Readback `f::FormaSwitchConfig`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_switch_config(s: &f::FormaSwitchConfig) -> FormaSwitchConfig {
    let mut out = FormaSwitchConfig::default();
    out.checked = crate::value::bool(s.checked);
    out.width = FormaSize::from_sys(s.size.width);
    out.height = FormaSize::from_sys(s.size.height);
    out.min_width = crate::value::metric(s.constraints.min_width);
    out.max_width = crate::value::metric(s.constraints.max_width);
    out.min_height = crate::value::metric(s.constraints.min_height);
    out.max_height = crate::value::metric(s.constraints.max_height);
    out.background = FormaColor::from_sys(s.background);
    out.hover_background = FormaColor::from_sys(s.hover_background);
    out.active_background = FormaColor::from_sys(s.active_background);
    out.checked_background = FormaColor::from_sys(s.checked_background);
    out.thumb_color = FormaColor::from_sys(s.thumb_color);
    out.rounding = crate::value::rounding(s.rounding);
    out.thumb_padding = FormaPadding::from_sys(s.thumb_padding);
    out.disabled = crate::value::bool(s.disabled);
    out.name = unsafe { crate::value::FormaText::from_sys(s.name) };
    out
}

#[derive(Default, Clone)]
pub struct FormaTooltipStyle {
    pub background: Option<FormaColor>,
    pub text_color: Option<FormaColor>,
    pub font: Option<FormaFontRef>,
    pub font_size: Option<FormaMetric>,
    pub padding: Option<FormaPadding>,
    pub rounding: Option<FormaRounding>,
    pub max_width: Option<FormaMetric>,
    pub delay: Option<FormaDuration>,
}

pub(crate) fn fill_cfg_forma_tooltip_style(p: &FormaTooltipStyle, d: &mut f::FormaTooltipStyle, st: &mut crate::node::Store) {
    if let Some(v) = p.background { d.background = v.to_sys(); }
    if let Some(v) = p.text_color { d.text_color = v.to_sys(); }
    if let Some(v) = &p.font { d.font = v.clone().to_sys(); }
    if let Some(v) = p.font_size { d.font_size = v.to_sys(); }
    if let Some(v) = p.padding { d.padding = v.to_sys(); }
    if let Some(v) = p.rounding { d.rounding = v.to_sys(); }
    if let Some(v) = p.max_width { d.max_width = v.to_sys(); }
    if let Some(v) = p.delay { d.delay = v.to_sys(); }
}

/// Readback `f::FormaTooltipStyle`: поля без флага `set` дают `None`.
#[allow(unused_assignments, unused_variables)]
pub(crate) fn read_cfg_forma_tooltip_style(s: &f::FormaTooltipStyle) -> FormaTooltipStyle {
    let mut out = FormaTooltipStyle::default();
    out.background = FormaColor::from_sys(s.background);
    out.text_color = FormaColor::from_sys(s.text_color);
    out.font = crate::font::font_ref_from_sys(s.font);
    out.font_size = crate::value::metric(s.font_size);
    out.padding = FormaPadding::from_sys(s.padding);
    out.rounding = crate::value::rounding(s.rounding);
    out.max_width = crate::value::metric(s.max_width);
    out.delay = crate::value::duration(s.delay);
    out
}
