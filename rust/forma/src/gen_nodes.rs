//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Билдеры узлов. Имена типов = имена C-макросов `Fui*` (forma_ui.h);
//! имена свойств = имена полей `FormaUI*Node` (для вложенных агрегатов —
//! путь участника: `size.width` -> `width`, `constraints.min_width` ->
//! `min_width`, `border.color` -> `border_color`).
//! Каждый сеттер помечает C-поле `set = true`, т.е. передаёт ядру ровно
//! ту же пару (значение, флаг), что и designated-initializer в C.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::handle::Widget;
use crate::gen_enums::*;
use crate::value::{FormaColor, FormaDimensions, FormaPadding, FormaPos, FormaSize, FormaSpacing, FormaText};

#[derive(Default, Clone)]
pub struct BoxProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_box(p: &BoxProps, d: &mut f::FormaUIBoxNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiBox` (forma_ui.h) <=> дескриптор `FormaUIBoxNode`.
#[derive(Default)]
pub struct FuiBox { pub(crate) p: BoxProps, pub(crate) base: crate::node::Base }
impl FuiBox {
    pub fn new() -> Self { Self::default() }
    pub fn direction(mut self, v: FormaDirection) -> Self { self.p.direction = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn spacing(mut self, v: impl Into<FormaSpacing>) -> Self { self.p.spacing = Some(v.into()); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn scrollable(mut self, v: bool) -> Self { self.p.scrollable = Some(v); self }
    pub fn clip(mut self, v: bool) -> Self { self.p.clip = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn justify(mut self, v: FormaJustify) -> Self { self.p.justify = Some(v); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIBoxNode::default();
        fill_box(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUIBoxNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_BOX, anon: f::FormaUINode_anon { box_: dp } }
    }
}
impl crate::node::Node for FuiBox {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_BOX }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiBox::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct FloatProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_float(p: &FloatProps, d: &mut f::FormaUIFloatNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiFloat` (forma_ui.h) <=> дескриптор `FormaUIFloatNode`.
#[derive(Default)]
pub struct FuiFloat { pub(crate) p: FloatProps, pub(crate) base: crate::node::Base }
impl FuiFloat {
    pub fn new() -> Self { Self::default() }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn scrollable(mut self, v: bool) -> Self { self.p.scrollable = Some(v); self }
    pub fn clip(mut self, v: bool) -> Self { self.p.clip = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIFloatNode::default();
        fill_float(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUIFloatNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_FLOAT, anon: f::FormaUINode_anon { fbox: dp } }
    }
}
impl crate::node::Node for FuiFloat {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_FLOAT }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiFloat::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct LabelProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_label(p: &LabelProps, d: &mut f::FormaUILabelNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiLabel` (forma_ui.h) <=> дескриптор `FormaUILabelNode`.
#[derive(Default)]
pub struct FuiLabel { pub(crate) p: LabelProps, pub(crate) base: crate::node::Base }
impl FuiLabel {
    pub fn new() -> Self { Self::default() }
    pub fn text(mut self, v: impl Into<FormaText>) -> Self { self.p.text = Some(v.into()); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.text_color = Some(v.into()); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn horizontal_alignment(mut self, v: FormaHorizontalAlign) -> Self { self.p.horizontal_alignment = Some(v); self }
    pub fn vertical_alignment(mut self, v: FormaVerticalAlign) -> Self { self.p.vertical_alignment = Some(v); self }
    pub fn overflow(mut self, v: FormaTextOverflow) -> Self { self.p.overflow = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUILabelNode::default();
        fill_label(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUILabelNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_LABEL, anon: f::FormaUINode_anon { label: dp } }
    }
}
impl crate::node::Node for FuiLabel {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_LABEL }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiLabel::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct ButtonProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_button(p: &ButtonProps, d: &mut f::FormaUIButtonNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiButton` (forma_ui.h) <=> дескриптор `FormaUIButtonNode`.
#[derive(Default)]
pub struct FuiButton { pub(crate) p: ButtonProps, pub(crate) base: crate::node::Base }
impl FuiButton {
    pub fn new() -> Self { Self::default() }
    pub fn text(mut self, v: impl Into<FormaText>) -> Self { self.p.text = Some(v.into()); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_background = Some(v.into()); self }
    pub fn text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.text_color = Some(v.into()); self }
    pub fn hover_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_text_color = Some(v.into()); self }
    pub fn active_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_text_color = Some(v.into()); self }
    pub fn border_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.border_color = Some(v.into()); self }
    pub fn border_width(mut self, v: f32) -> Self { self.p.border_width = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn horizontal_alignment(mut self, v: FormaHorizontalAlign) -> Self { self.p.horizontal_alignment = Some(v); self }
    pub fn overflow(mut self, v: FormaTextOverflow) -> Self { self.p.overflow = Some(v); self }
    pub fn disabled(mut self, v: bool) -> Self { self.p.disabled = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_click` с C-`userdata` = `d.userdata`.
    pub fn on_click<F: FnMut(Widget) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_w(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIButtonNode::default();
        fill_button(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_click = Some(crate::handler::tr_w); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUIButtonNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_BUTTON, anon: f::FormaUINode_anon { button: dp } }
    }
}
impl crate::node::Node for FuiButton {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_BUTTON }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiButton::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct InputProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_input(p: &InputProps, d: &mut f::FormaUIInputNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiInput` (forma_ui.h) <=> дескриптор `FormaUIInputNode`.
#[derive(Default)]
pub struct FuiInput { pub(crate) p: InputProps, pub(crate) base: crate::node::Base }
impl FuiInput {
    pub fn new() -> Self { Self::default() }
    pub fn text(mut self, v: impl Into<FormaText>) -> Self { self.p.text = Some(v.into()); self }
    pub fn placeholder(mut self, v: impl Into<FormaText>) -> Self { self.p.placeholder = Some(v.into()); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn focus_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.focus_background = Some(v.into()); self }
    pub fn text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.text_color = Some(v.into()); self }
    pub fn placeholder_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.placeholder_color = Some(v.into()); self }
    pub fn cursor_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.cursor_color = Some(v.into()); self }
    pub fn selection_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.selection_color = Some(v.into()); self }
    pub fn selected_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.selected_text_color = Some(v.into()); self }
    pub fn border_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.border_color = Some(v.into()); self }
    pub fn border_width(mut self, v: f32) -> Self { self.p.border_width = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn cursor_width(mut self, v: f32) -> Self { self.p.cursor_width = Some(v); self }
    pub fn caret(mut self, v: FormaInputCaret) -> Self { self.p.caret = Some(v); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn max_length(mut self, v: usize) -> Self { self.p.max_length = Some(v); self }
    pub fn read_only(mut self, v: bool) -> Self { self.p.read_only = Some(v); self }
    pub fn select_all_on_focus(mut self, v: bool) -> Self { self.p.select_all_on_focus = Some(v); self }
    pub fn multiline(mut self, v: bool) -> Self { self.p.multiline = Some(v); self }
    pub fn filter(mut self, v: FormaInputFilter) -> Self { self.p.filter = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_change` с C-`userdata` = `d.userdata`.
    pub fn on_change<F: FnMut(Widget) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_w(f)));
        self
    }
    /// Обработчик `d.on_submit` с C-`userdata` = `d.userdata`.
    pub fn on_submit<F: FnMut(Widget) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((1, crate::handler::pack_tr_w(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIInputNode::default();
        fill_input(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_change = Some(crate::handler::tr_w); d.userdata = hb.ptr(); }
        }
        for (i, hb) in self.base.h.iter() {
            if *i == 1 { d.on_submit = Some(crate::handler::tr_w); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUIInputNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_INPUT, anon: f::FormaUINode_anon { input: dp } }
    }
}
impl crate::node::Node for FuiInput {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_INPUT }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiInput::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct CheckboxProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_checkbox(p: &CheckboxProps, d: &mut f::FormaUICheckboxNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiCheckbox` (forma_ui.h) <=> дескриптор `FormaUICheckboxNode`.
#[derive(Default)]
pub struct FuiCheckbox { pub(crate) p: CheckboxProps, pub(crate) base: crate::node::Base }
impl FuiCheckbox {
    pub fn new() -> Self { Self::default() }
    pub fn checked(mut self, v: bool) -> Self { self.p.checked = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_background = Some(v.into()); self }
    pub fn checked_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.checked_background = Some(v.into()); self }
    pub fn mark_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.mark_color = Some(v.into()); self }
    pub fn indicator_size(mut self, v: f32) -> Self { self.p.indicator_size = Some(v); self }
    pub fn mark_inset(mut self, v: f32) -> Self { self.p.mark_inset = Some(v); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn disabled(mut self, v: bool) -> Self { self.p.disabled = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_change` с C-`userdata` = `d.userdata`.
    pub fn on_change<F: FnMut(Widget, bool) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_wb(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUICheckboxNode::default();
        fill_checkbox(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_change = Some(crate::handler::tr_wb); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUICheckboxNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_CHECKBOX, anon: f::FormaUINode_anon { checkbox: dp } }
    }
}
impl crate::node::Node for FuiCheckbox {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_CHECKBOX }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiCheckbox::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct SwitchProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_switch(p: &SwitchProps, d: &mut f::FormaUISwitchNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiSwitch` (forma_ui.h) <=> дескриптор `FormaUISwitchNode`.
#[derive(Default)]
pub struct FuiSwitch { pub(crate) p: SwitchProps, pub(crate) base: crate::node::Base }
impl FuiSwitch {
    pub fn new() -> Self { Self::default() }
    pub fn checked(mut self, v: bool) -> Self { self.p.checked = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_background = Some(v.into()); self }
    pub fn checked_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.checked_background = Some(v.into()); self }
    pub fn thumb_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.thumb_color = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn thumb_padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.thumb_padding = Some(v.into()); self }
    pub fn disabled(mut self, v: bool) -> Self { self.p.disabled = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_change` с C-`userdata` = `d.userdata`.
    pub fn on_change<F: FnMut(Widget, bool) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_wb(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUISwitchNode::default();
        fill_switch(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_change = Some(crate::handler::tr_wb); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUISwitchNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_SWITCH, anon: f::FormaUINode_anon { switch_cfg: dp } }
    }
}
impl crate::node::Node for FuiSwitch {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_SWITCH }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiSwitch::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct SliderProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_slider(p: &SliderProps, d: &mut f::FormaUISliderNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiSlider` (forma_ui.h) <=> дескриптор `FormaUISliderNode`.
#[derive(Default)]
pub struct FuiSlider { pub(crate) p: SliderProps, pub(crate) base: crate::node::Base }
impl FuiSlider {
    pub fn new() -> Self { Self::default() }
    pub fn min(mut self, v: f32) -> Self { self.p.min = Some(v); self }
    pub fn max(mut self, v: f32) -> Self { self.p.max = Some(v); self }
    pub fn value(mut self, v: f32) -> Self { self.p.value = Some(v); self }
    pub fn step(mut self, v: f32) -> Self { self.p.step = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_background = Some(v.into()); self }
    pub fn fill_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.fill_color = Some(v.into()); self }
    pub fn fill_hover_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.fill_hover_color = Some(v.into()); self }
    pub fn fill_active_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.fill_active_color = Some(v.into()); self }
    pub fn thumb_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.thumb_color = Some(v.into()); self }
    pub fn thumb_hover_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.thumb_hover_color = Some(v.into()); self }
    pub fn thumb_active_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.thumb_active_color = Some(v.into()); self }
    pub fn thumb_border_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.thumb_border_color = Some(v.into()); self }
    pub fn thumb_border_width(mut self, v: f32) -> Self { self.p.thumb_border_width = Some(v); self }
    pub fn track_height(mut self, v: f32) -> Self { self.p.track_height = Some(v); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn thumb_width(mut self, v: f32) -> Self { self.p.thumb_width = Some(v); self }
    pub fn thumb_height(mut self, v: f32) -> Self { self.p.thumb_height = Some(v); self }
    pub fn thumb_rounding(mut self, v: f32) -> Self { self.p.thumb_rounding = Some(v); self }
    pub fn disabled(mut self, v: bool) -> Self { self.p.disabled = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_change` с C-`userdata` = `d.userdata`.
    pub fn on_change<F: FnMut(Widget, f32) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_wf(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUISliderNode::default();
        fill_slider(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_change = Some(crate::handler::tr_wf); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUISliderNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_SLIDER, anon: f::FormaUINode_anon { slider: dp } }
    }
}
impl crate::node::Node for FuiSlider {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_SLIDER }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiSlider::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct SpinnerProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_spinner(p: &SpinnerProps, d: &mut f::FormaUISpinnerNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiSpinner` (forma_ui.h) <=> дескриптор `FormaUISpinnerNode`.
#[derive(Default)]
pub struct FuiSpinner { pub(crate) p: SpinnerProps, pub(crate) base: crate::node::Base }
impl FuiSpinner {
    pub fn new() -> Self { Self::default() }
    pub fn index(mut self, v: usize) -> Self { self.p.index = Some(v); self }
    pub fn placeholder(mut self, v: impl Into<FormaText>) -> Self { self.p.placeholder = Some(v.into()); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.hover_background = Some(v.into()); self }
    pub fn active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.active_background = Some(v.into()); self }
    pub fn open_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.open_background = Some(v.into()); self }
    pub fn text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.text_color = Some(v.into()); self }
    pub fn placeholder_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.placeholder_color = Some(v.into()); self }
    pub fn border_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.border_color = Some(v.into()); self }
    pub fn border_width(mut self, v: f32) -> Self { self.p.border_width = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn horizontal_alignment(mut self, v: FormaHorizontalAlign) -> Self { self.p.horizontal_alignment = Some(v); self }
    pub fn disabled(mut self, v: bool) -> Self { self.p.disabled = Some(v); self }
    pub fn indicator_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.indicator_color = Some(v.into()); self }
    pub fn indicator_size(mut self, v: f32) -> Self { self.p.indicator_size = Some(v); self }
    pub fn indicator_spacing(mut self, v: f32) -> Self { self.p.indicator_spacing = Some(v); self }
    pub fn popup_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.popup_background = Some(v.into()); self }
    pub fn popup_border_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.popup_border_color = Some(v.into()); self }
    pub fn popup_border_width(mut self, v: f32) -> Self { self.p.popup_border_width = Some(v); self }
    pub fn popup_padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.popup_padding = Some(v.into()); self }
    pub fn popup_offset(mut self, v: f32) -> Self { self.p.popup_offset = Some(v); self }
    pub fn popup_rounding(mut self, v: f32) -> Self { self.p.popup_rounding = Some(v); self }
    pub fn item_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.item_background = Some(v.into()); self }
    pub fn item_hover_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.item_hover_background = Some(v.into()); self }
    pub fn item_active_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.item_active_background = Some(v.into()); self }
    pub fn selected_item_background(mut self, v: impl Into<FormaColor>) -> Self { self.p.selected_item_background = Some(v.into()); self }
    pub fn item_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.item_text_color = Some(v.into()); self }
    pub fn item_hover_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.item_hover_text_color = Some(v.into()); self }
    pub fn selected_item_text_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.selected_item_text_color = Some(v.into()); self }
    pub fn item_height(mut self, v: f32) -> Self { self.p.item_height = Some(v); self }
    pub fn item_padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.item_padding = Some(v.into()); self }
    pub fn item_spacing(mut self, v: f32) -> Self { self.p.item_spacing = Some(v); self }
    pub fn item_rounding(mut self, v: f32) -> Self { self.p.item_rounding = Some(v); self }
    pub fn max_visible_items(mut self, v: usize) -> Self { self.p.max_visible_items = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    /// Обработчик `d.on_select` с C-`userdata` = `d.userdata`.
    pub fn on_select<F: FnMut(Widget, usize, &std::ffi::CStr) + 'static>(mut self, f: F) -> Self {
        self.base.h.push((0, crate::handler::pack_tr_wuc(f)));
        self
    }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUISpinnerNode::default();
        fill_spinner(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        for (i, hb) in self.base.h.iter() {
            if *i == 0 { d.on_select = Some(crate::handler::tr_wuc); d.userdata = hb.ptr(); }
        }
        let dp: *const f::FormaUISpinnerNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_SPINNER, anon: f::FormaUINode_anon { spinner: dp } }
    }
}
impl crate::node::Node for FuiSpinner {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_SPINNER }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiSpinner::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct ProgressProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_progress(p: &ProgressProps, d: &mut f::FormaUIProgressNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiProgress` (forma_ui.h) <=> дескриптор `FormaUIProgressNode`.
#[derive(Default)]
pub struct FuiProgress { pub(crate) p: ProgressProps, pub(crate) base: crate::node::Base }
impl FuiProgress {
    pub fn new() -> Self { Self::default() }
    pub fn min(mut self, v: f32) -> Self { self.p.min = Some(v); self }
    pub fn max(mut self, v: f32) -> Self { self.p.max = Some(v); self }
    pub fn value(mut self, v: f32) -> Self { self.p.value = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn fill_color(mut self, v: impl Into<FormaColor>) -> Self { self.p.fill_color = Some(v.into()); self }
    pub fn track_height(mut self, v: f32) -> Self { self.p.track_height = Some(v); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIProgressNode::default();
        fill_progress(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUIProgressNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_PROGRESS, anon: f::FormaUINode_anon { progress: dp } }
    }
}
impl crate::node::Node for FuiProgress {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_PROGRESS }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiProgress::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct ImageProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_image(p: &ImageProps, d: &mut f::FormaUIImageNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiImage` (forma_ui.h) <=> дескриптор `FormaUIImageNode`.
#[derive(Default)]
pub struct FuiImage { pub(crate) p: ImageProps, pub(crate) base: crate::node::Base }
impl FuiImage {
    pub fn new() -> Self { Self::default() }
    pub fn source(mut self, v: &crate::image::FormaImage) -> Self { self.p.source = Some(v.clone()); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn fit(mut self, v: FormaImageFit) -> Self { self.p.fit = Some(v); self }
    pub fn horizontal_alignment(mut self, v: FormaHorizontalAlign) -> Self { self.p.horizontal_alignment = Some(v); self }
    pub fn vertical_alignment(mut self, v: FormaVerticalAlign) -> Self { self.p.vertical_alignment = Some(v); self }
    pub fn region_x(mut self, v: f32) -> Self { self.p.region_x = Some(v); self }
    pub fn region_y(mut self, v: f32) -> Self { self.p.region_y = Some(v); self }
    pub fn region_width(mut self, v: f32) -> Self { self.p.region_width = Some(v); self }
    pub fn region_height(mut self, v: f32) -> Self { self.p.region_height = Some(v); self }
    pub fn tint(mut self, v: impl Into<FormaColor>) -> Self { self.p.tint = Some(v.into()); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIImageNode::default();
        fill_image(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUIImageNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_IMAGE, anon: f::FormaUINode_anon { image: dp } }
    }
}
impl crate::node::Node for FuiImage {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_IMAGE }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiImage::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct SeparatorProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_separator(p: &SeparatorProps, d: &mut f::FormaUISeparatorNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiSeparator` (forma_ui.h) <=> дескриптор `FormaUISeparatorNode`.
#[derive(Default)]
pub struct FuiSeparator { pub(crate) p: SeparatorProps, pub(crate) base: crate::node::Base }
impl FuiSeparator {
    pub fn new() -> Self { Self::default() }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn color(mut self, v: impl Into<FormaColor>) -> Self { self.p.color = Some(v.into()); self }
    pub fn thickness(mut self, v: f32) -> Self { self.p.thickness = Some(v); self }
    pub fn dash_length(mut self, v: f32) -> Self { self.p.dash_length = Some(v); self }
    pub fn gap_length(mut self, v: f32) -> Self { self.p.gap_length = Some(v); self }
    pub fn style(mut self, v: FormaSeparatorStyle) -> Self { self.p.style = Some(v); self }
    pub fn orientation(mut self, v: FormaSeparatorOrientation) -> Self { self.p.orientation = Some(v); self }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUISeparatorNode::default();
        fill_separator(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUISeparatorNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_SEPARATOR, anon: f::FormaUINode_anon { separator: dp } }
    }
}
impl crate::node::Node for FuiSeparator {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_SEPARATOR }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiSeparator::materialize(self, st)
    }
}

#[derive(Default, Clone)]
pub struct RecyclerProps {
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
    pub pos_x: Option<FormaPos>,
    pub pos_y: Option<FormaPos>,
    pub weight: Option<f32>,
    pub font: Option<crate::font::FormaFont>,
    pub font_size: Option<f32>,
    pub tooltip: Option<FormaText>,
    pub draggable: Option<bool>,
    pub meta_titlebar_self: Option<bool>,
}

pub(crate) fn fill_recycler(p: &RecyclerProps, d: &mut f::FormaUIRecyclerNode, st: &mut crate::node::Store) {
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
    if let Some(v) = p.pos_x { d.pos_x = v.to_sys(); }
    if let Some(v) = p.pos_y { d.pos_y = v.to_sys(); }
    if let Some(v) = p.weight { d.weight = f::FormaFloat { value: v, set: true }; }
    if let Some(v) = &p.font { d.font = f::FormaFontRef { value: v.as_raw(), set: true }; }
    if let Some(v) = p.font_size { d.font_size = f::FormaMetric { value: v, set: true }; }
    if let Some(v) = &p.tooltip { d.tooltip = st.text(v); }
    if let Some(v) = p.draggable { d.draggable = f::FormaBool { value: v, set: true }; }
    if let Some(v) = p.meta_titlebar_self { d.meta_titlebar_self = f::FormaBool { value: v, set: true }; }
}

/// Узел `FuiRecycler` (forma_ui.h) <=> дескриптор `FormaUIRecyclerNode`.
#[derive(Default)]
pub struct FuiRecycler { pub(crate) p: RecyclerProps, pub(crate) base: crate::node::Base }
impl FuiRecycler {
    pub fn new() -> Self { Self::default() }
    pub fn name(mut self, v: impl Into<FormaText>) -> Self { self.p.name = Some(v.into()); self }
    pub fn direction(mut self, v: FormaDirection) -> Self { self.p.direction = Some(v); self }
    pub fn width(mut self, v: impl Into<FormaSize>) -> Self { self.p.width = Some(v.into()); self }
    pub fn height(mut self, v: impl Into<FormaSize>) -> Self { self.p.height = Some(v.into()); self }
    pub fn min_width(mut self, v: f32) -> Self { self.p.min_width = Some(v); self }
    pub fn max_width(mut self, v: f32) -> Self { self.p.max_width = Some(v); self }
    pub fn min_height(mut self, v: f32) -> Self { self.p.min_height = Some(v); self }
    pub fn max_height(mut self, v: f32) -> Self { self.p.max_height = Some(v); self }
    pub fn padding(mut self, v: impl Into<FormaPadding>) -> Self { self.p.padding = Some(v.into()); self }
    pub fn spacing(mut self, v: impl Into<FormaSpacing>) -> Self { self.p.spacing = Some(v.into()); self }
    pub fn background(mut self, v: impl Into<FormaColor>) -> Self { self.p.background = Some(v.into()); self }
    pub fn rounding(mut self, v: f32) -> Self { self.p.rounding = Some(v); self }
    pub fn scrollable(mut self, v: bool) -> Self { self.p.scrollable = Some(v); self }
    pub fn clip(mut self, v: bool) -> Self { self.p.clip = Some(v); self }
    pub fn justify(mut self, v: FormaJustify) -> Self { self.p.justify = Some(v); self }
    pub fn default_item_height(mut self, v: f32) -> Self { self.p.default_item_height = Some(v); self }
    pub fn max_instances(mut self, v: usize) -> Self { self.p.max_instances = Some(v); self }
    pub fn overscan(mut self, v: f32) -> Self { self.p.overscan = Some(v); self }
    pub fn pos_x(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_x = Some(v.into()); self }
    pub fn pos_y(mut self, v: impl Into<FormaPos>) -> Self { self.p.pos_y = Some(v.into()); self }
    pub fn weight(mut self, v: f32) -> Self { self.p.weight = Some(v); self }
    pub fn font(mut self, v: &crate::font::FormaFont) -> Self { self.p.font = Some(v.clone()); self }
    pub fn font_size(mut self, v: f32) -> Self { self.p.font_size = Some(v); self }
    pub fn tooltip(mut self, v: impl Into<FormaText>) -> Self { self.p.tooltip = Some(v.into()); self }
    pub fn draggable(mut self, v: bool) -> Self { self.p.draggable = Some(v); self }
    pub fn meta_titlebar_self(mut self, v: bool) -> Self { self.p.meta_titlebar_self = Some(v); self }
    pub(crate) fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        let mut d = f::FormaUIRecyclerNode::default();
        fill_recycler(&self.p, &mut d, st);
        let nm = self.p.name.as_ref();
        let (named, cell) = st.slot(nm);
        d.name = named;
        d.events = self.base.events(st);
        d.children = self.base.children(st);
        d.out = cell;
        let dp: *const f::FormaUIRecyclerNode = st.put(d);
        f::FormaUINode { kind: f::FORMA_UI_RECYCLER, anon: f::FormaUINode_anon { recycler: dp } }
    }
}
impl crate::node::Node for FuiRecycler {
    fn base(&mut self) -> &mut crate::node::Base { &mut self.base }
    fn kind(&self) -> f::FormaUIKind { f::FORMA_UI_RECYCLER }
    fn materialize(&self, st: &mut crate::node::Store) -> f::FormaUINode {
        FuiRecycler::materialize(self, st)
    }
}
