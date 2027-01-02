//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Императивный слой поверх проверенных дескрипторов: каждый метод
//! = одна публичная C-функция, имя = имя функции без `forma_widget_`
//! (общие операции) или без `forma_` (операции вида). Перед вызовом
//! дескриптор резолвится ядром, поэтому метод не может работать с уже
//! уничтоженным виджетом. Payload обработчика крепится к записи
//! реестра и снимается вместе с ней.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::handle::Widget;
use crate::error::{FormaError, FormaResult};
use crate::node::Store;
use crate::value::{FormaBool, FormaBorder, FormaColor, FormaConstraints, FormaCount, FormaDimensions,
                FormaDuration, FormaEffect, FormaFloat, FormaImageRegion, FormaMetric, FormaPos,
                FormaRounding, FormaSpinnerSelection};
use crate::gen_cfg::*;
use crate::events::FormaEventType;
use std::ffi::CString;

impl Widget {
    /// `forma_box_set`.
    pub fn box_set(&self, config: &FormaBoxConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaBoxConfig::default();
        fill_cfg_forma_box_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_box_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_set`.
    pub fn button_set(&self, config: &FormaButtonConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaButtonConfig::default();
        fill_cfg_forma_button_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_button_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_clear_text_color`.
    pub fn button_clear_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_button_clear_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_clear_hover_background`.
    pub fn button_clear_hover_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_button_clear_hover_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_clear_active_background`.
    pub fn button_clear_active_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_button_clear_active_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_clear_hover_text_color`.
    pub fn button_clear_hover_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_button_clear_hover_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_clear_active_text_color`.
    pub fn button_clear_active_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_button_clear_active_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_button_set_on_click`.
    pub fn button_set_on_click(&self, on_click: Option<impl FnMut(Widget) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = on_click.map(crate::handler::pack_tr_w);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_button_set_on_click(w, if __h.is_some() { Some(crate::handler::tr_w) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_CLICK, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_CLICK); } }
        Ok(())
    }

    /// `forma_checkbox_set`.
    pub fn checkbox_set(&self, config: &FormaCheckboxConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaCheckboxConfig::default();
        fill_cfg_forma_checkbox_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_checkbox_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_checkbox_set_on_change`.
    pub fn checkbox_set_on_change(&self, callback: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = callback.map(crate::handler::pack_tr_wb);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_checkbox_set_on_change(w, if __h.is_some() { Some(crate::handler::tr_wb) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_CHANGE, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_CHANGE); } }
        Ok(())
    }

    /// `forma_widget_off`.
    pub fn off(&self, subscription: u64) -> bool {
        let Some(w) = self.resolve() else { return false };
        let __r = unsafe { f::forma_widget_off(w, subscription) };
        if __r { crate::handle::unpin(self.id, subscription); }
        __r
    }

    /// `forma_float_set`.
    pub fn float_set(&self, config: &FormaFloatConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaFloatConfig::default();
        fill_cfg_forma_float_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_float_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_image_set`.
    pub fn image_set(&self, config: &FormaImageConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaImageConfig::default();
        fill_cfg_forma_image_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_image_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_image_clear_source`.
    pub fn image_clear_source(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_image_clear_source(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_input_set`.
    pub fn input_set(&self, config: &FormaInputConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaInputConfig::default();
        fill_cfg_forma_input_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_input_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_input_set_on_change`.
    pub fn input_set_on_change(&self, callback: Option<impl FnMut(Widget) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = callback.map(crate::handler::pack_tr_w);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_input_set_on_change(w, if __h.is_some() { Some(crate::handler::tr_w) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_CHANGE, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_CHANGE); } }
        Ok(())
    }

    /// `forma_input_set_on_submit`.
    pub fn input_set_on_submit(&self, callback: Option<impl FnMut(Widget) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = callback.map(crate::handler::pack_tr_w);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_input_set_on_submit(w, if __h.is_some() { Some(crate::handler::tr_w) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_SUBMIT, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_SUBMIT); } }
        Ok(())
    }

    /// `forma_label_set`.
    pub fn label_set(&self, config: &FormaLabelConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaLabelConfig::default();
        fill_cfg_forma_label_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_label_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_label_clear_text_color`.
    pub fn label_clear_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_label_clear_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_progress_set`.
    pub fn progress_set(&self, config: &FormaProgressConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaProgressConfig::default();
        fill_cfg_forma_progress_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_progress_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_set`.
    pub fn recycler_set(&self, config: &FormaRecyclerConfig, height_fn: Option<impl FnMut(u64) -> f32 + 'static>, template_fn: Option<impl FnMut(u64) -> u32 + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaRecyclerConfig::default();
        fill_cfg_forma_recycler_config(config, &mut __cfg, &mut __st);
        let __h_height_fn = height_fn.map(crate::handler::pack_tr_h);
        __cfg.height_fn = if __h_height_fn.is_some() { Some(crate::handler::tr_h) } else { None };
        if let Some(h) = &__h_height_fn { __cfg.height_userdata = crate::handler::Handler::ptr(h); }
        let __h_template_fn = template_fn.map(crate::handler::pack_tr_t);
        __cfg.template_fn = if __h_template_fn.is_some() { Some(crate::handler::tr_t) } else { None };
        if let Some(h) = &__h_template_fn { __cfg.template_userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_recycler_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h_height_fn { crate::handle::pin_slot(self.id, SLOT_HEIGHT_FN, h); } }
        if __r { if let Some(h) = __h_template_fn { crate::handle::pin_slot(self.id, SLOT_TEMPLATE_FN, h); } }
        Ok(())
    }

    /// `forma_recycler_set_count`.
    pub fn recycler_set_count(&self, count: u64) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_set_count(w, count) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_get_count`.
    pub fn recycler_get_count(&self) -> u64 {
        let Some(w) = self.resolve() else { return 0 };
        unsafe { f::forma_recycler_get_count(w) }
    }

    /// `forma_recycler_notify_inserted`.
    pub fn recycler_notify_inserted(&self, index: u64, count: u64) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_notify_inserted(w, index, count) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_notify_removed`.
    pub fn recycler_notify_removed(&self, index: u64, count: u64) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_notify_removed(w, index, count) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_notify_changed`.
    pub fn recycler_notify_changed(&self, index: u64, count: u64) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_notify_changed(w, index, count) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_refresh`.
    pub fn recycler_refresh(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_refresh(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_scroll_to`.
    pub fn recycler_scroll_to(&self, index: u64) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_scroll_to(w, index) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_recycler_destroy`.
    pub fn recycler_destroy(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_destroy(w) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { crate::handle::forget_widget(self.id); }
        Ok(())
    }

    /// `forma_recycler_item_set_height`.
    pub fn recycler_item_set_height(&self, height: impl Into<FormaMetric>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_recycler_item_set_height(w, height.into().to_sys()) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_separator_set`.
    pub fn separator_set(&self, config: &FormaSeparatorConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaSeparatorConfig::default();
        fill_cfg_forma_separator_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_separator_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_slider_set`.
    pub fn slider_set(&self, config: &FormaSliderConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaSliderConfig::default();
        fill_cfg_forma_slider_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_slider_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_slider_set_on_change`.
    pub fn slider_set_on_change(&self, callback: Option<impl FnMut(Widget, f32) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = callback.map(crate::handler::pack_tr_wf);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_slider_set_on_change(w, if __h.is_some() { Some(crate::handler::tr_wf) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_CHANGE, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_CHANGE); } }
        Ok(())
    }

    /// `forma_spinner_set`.
    pub fn spinner_set(&self, config: &FormaSpinnerConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaSpinnerConfig::default();
        fill_cfg_forma_spinner_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_spinner_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_placeholder_color`.
    pub fn spinner_clear_placeholder_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_placeholder_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_hover_background`.
    pub fn spinner_clear_hover_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_hover_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_active_background`.
    pub fn spinner_clear_active_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_active_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_open_background`.
    pub fn spinner_clear_open_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_open_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_popup_background`.
    pub fn spinner_clear_popup_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_popup_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_item_hover_background`.
    pub fn spinner_clear_item_hover_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_item_hover_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_item_active_background`.
    pub fn spinner_clear_item_active_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_item_active_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_selected_item_background`.
    pub fn spinner_clear_selected_item_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_selected_item_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_item_hover_text_color`.
    pub fn spinner_clear_item_hover_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_item_hover_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_clear_selected_item_text_color`.
    pub fn spinner_clear_selected_item_text_color(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_spinner_clear_selected_item_text_color(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_spinner_set_on_select`.
    pub fn spinner_set_on_select(&self, on_select: Option<impl FnMut(Widget, usize, &std::ffi::CStr) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = on_select.map(crate::handler::pack_tr_wuc);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_spinner_set_on_select(w, if __h.is_some() { Some(crate::handler::tr_wuc) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_SELECT, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_SELECT); } }
        Ok(())
    }

    /// `forma_switch_set`.
    pub fn switch_set(&self, config: &FormaSwitchConfig) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let mut __st = Store::default();
        let mut __cfg = f::FormaSwitchConfig::default();
        fill_cfg_forma_switch_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_switch_set(w, &__cfg) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_switch_set_on_change`.
    pub fn switch_set_on_change(&self, callback: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __h = callback.map(crate::handler::pack_tr_wb);
        let __ud = __h.as_ref().map_or(std::ptr::null_mut(), crate::handler::Handler::ptr);
        let __r = unsafe { f::forma_switch_set_on_change(w, if __h.is_some() { Some(crate::handler::tr_wb) } else { None }, __ud) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { if let Some(h) = __h { crate::handle::pin_slot(self.id, SLOT_ON_CHANGE, h); } else { crate::handle::unpin_slot(self.id, SLOT_ON_CHANGE); } }
        Ok(())
    }

    /// `forma_widget_add`.
    pub fn add(&self, child: &Widget) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let Some(child) = child.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_add(w, child) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_reparent`.
    pub fn reparent(&self, new_parent: &Widget) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let Some(new_parent) = new_parent.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_reparent(w, new_parent) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_destroy`.
    pub fn destroy(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_destroy(w) };
        if !__r { return Err(FormaError::Rejected); }
        if __r { crate::handle::forget_widget(self.id); }
        Ok(())
    }

    /// `forma_widget_set_dimensions`.
    pub fn set_dimensions(&self, dimensions: FormaDimensions) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_dimensions(w, dimensions.to_sys()) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_set_position`.
    pub fn set_position(&self, x: impl Into<FormaPos>, y: impl Into<FormaPos>) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_position(w, x.into().to_sys(), y.into().to_sys()) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_clear_constraints`.
    pub fn clear_constraints(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_clear_constraints(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_clear_background`.
    pub fn clear_background(&self) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_clear_background(w) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_set_rounding`.
    pub fn set_rounding(&self, rounding: f32) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_rounding(w, rounding) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_get_rounding`.
    pub fn get_rounding(&self) -> f32 {
        let Some(w) = self.resolve() else { return 0.0 };
        unsafe { f::forma_widget_get_rounding(w) }
    }

    /// `forma_widget_set_font_size`.
    pub fn set_font_size(&self, size: f32) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_font_size(w, size) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_get_font_size`.
    pub fn get_font_size(&self) -> f32 {
        let Some(w) = self.resolve() else { return 0.0 };
        unsafe { f::forma_widget_get_font_size(w) }
    }

    /// `forma_widget_get_tooltip`.
    pub fn get_tooltip(&self) -> Option<String> {
        let Some(w) = self.resolve() else { return None };
        let __r = unsafe { f::forma_widget_get_tooltip(w) };
        if __r.is_null() { return None; }
        Some(unsafe { std::ffi::CStr::from_ptr(__r) }.to_string_lossy().into_owned())
    }

    /// `forma_widget_set_draggable`.
    pub fn set_draggable(&self, draggable: bool) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_draggable(w, draggable) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_is_draggable`.
    pub fn is_draggable(&self) -> bool {
        let Some(w) = self.resolve() else { return false };
        let __r = unsafe { f::forma_widget_is_draggable(w) };
        __r
    }

    /// `forma_widget_clear_focus`.
    pub fn clear_focus(&self) -> bool {
        let Some(w) = self.resolve() else { return false };
        let __r = unsafe { f::forma_widget_clear_focus(w) };
        __r
    }

    /// `forma_widget_set_weight`.
    pub fn set_weight(&self, weight: f32) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_weight(w, weight) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_get_weight`.
    pub fn get_weight(&self) -> f32 {
        let Some(w) = self.resolve() else { return 1.0 };
        unsafe { f::forma_widget_get_weight(w) }
    }

    /// `forma_widget_set_pivot`.
    pub fn set_pivot(&self, x: f32, y: f32) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_set_pivot(w, x, y) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

    /// `forma_widget_reorder`.
    pub fn reorder(&self, order: crate::widget::FormaWidgetReorder) -> FormaResult<()> {
        let Some(w) = self.resolve() else { return Err(FormaError::Stale) };
        let __r = unsafe { f::forma_widget_reorder(w, order.to_sys()) };
        if !__r { return Err(FormaError::Rejected); }
        Ok(())
    }

}

/// Теги слотов обработчиков: ядро хранит один fn+userdata на слот,
/// повторный set = замена; `pin_slot` снимает payload прежнего
/// обработчика того же слота (A7.1).
pub(crate) const SLOT_ON_CLICK: u32 = 1;
pub(crate) const SLOT_ON_CHANGE: u32 = 2;
pub(crate) const SLOT_ON_SUBMIT: u32 = 3;
pub(crate) const SLOT_HEIGHT_FN: u32 = 4;
pub(crate) const SLOT_TEMPLATE_FN: u32 = 5;
pub(crate) const SLOT_ON_SELECT: u32 = 6;
