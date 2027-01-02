//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Императивное создание виджетов (`forma_<вид>_create`) поверх живого окна
//! (полное покрытие императивного API). Контракт ядра: `create` строит
//! виджет ВНЕ дерева (forma_box.c:860-886), в дерево его ставит
//! `forma_widget_add` или `forma_window_set_root`; unattached-виджет
//! уничтожается `forma_widget_destroy` (forma_widget.h:112-128).
//! Дескриптор выдаёт `crate::imperative::created`: имя виджету не нужно —
//! живость держится на ядреном `FormaObjectId`, который читается из самого
//! объекта (`forma_widget_get_id`), а не из поиска по имени.
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::gen_cfg::*;
use crate::error::FormaResult;
use crate::handle::Widget;
use crate::imperative::FormaUiContext;
use crate::node::Store;
use crate::window::FormaWindow;

impl FormaWindow {
    /// `forma_box_create`. `None` обработчика = явный сброс (C NULL).
    pub fn box_create(&self, config: &FormaBoxConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaBoxConfig::default();
        fill_cfg_forma_box_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_box_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_button_create`. `None` обработчика = явный сброс (C NULL).
    pub fn button_create(&self, config: &FormaButtonConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaButtonConfig::default();
        fill_cfg_forma_button_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_button_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_checkbox_create`. `None` обработчика = явный сброс (C NULL).
    pub fn checkbox_create(&self, config: &FormaCheckboxConfig, on_change: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaCheckboxConfig::default();
        fill_cfg_forma_checkbox_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wb);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wb) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_checkbox_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_float_create`. `None` обработчика = явный сброс (C NULL).
    pub fn float_create(&self, config: &FormaFloatConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaFloatConfig::default();
        fill_cfg_forma_float_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_float_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_image_create`. `None` обработчика = явный сброс (C NULL).
    pub fn image_create(&self, config: &FormaImageConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaImageConfig::default();
        fill_cfg_forma_image_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_image_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_input_create`. `None` обработчика = явный сброс (C NULL).
    pub fn input_create(&self, config: &FormaInputConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaInputConfig::default();
        fill_cfg_forma_input_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_input_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_label_create`. `None` обработчика = явный сброс (C NULL).
    pub fn label_create(&self, config: &FormaLabelConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaLabelConfig::default();
        fill_cfg_forma_label_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_label_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_progress_create`. `None` обработчика = явный сброс (C NULL).
    pub fn progress_create(&self, config: &FormaProgressConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaProgressConfig::default();
        fill_cfg_forma_progress_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_progress_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_recycler_create`. `None` обработчика = явный сброс (C NULL).
    pub fn recycler_create(&self, config: &FormaRecyclerConfig, height_fn: Option<impl FnMut(u64) -> f32 + 'static>, template_fn: Option<impl FnMut(u64) -> u32 + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaRecyclerConfig::default();
        fill_cfg_forma_recycler_config(config, &mut __cfg, &mut __st);
        let __h_height_fn = height_fn.map(crate::handler::pack_tr_h);
        __cfg.height_fn = if __h_height_fn.is_some() { Some(crate::handler::tr_h) } else { None };
        if let Some(h) = &__h_height_fn { __cfg.height_userdata = crate::handler::Handler::ptr(h); }
        let __h_template_fn = template_fn.map(crate::handler::pack_tr_t);
        __cfg.template_fn = if __h_template_fn.is_some() { Some(crate::handler::tr_t) } else { None };
        if let Some(h) = &__h_template_fn { __cfg.template_userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_recycler_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_height_fn { crate::handle::pin(__w.id, h); }
        if let Some(h) = __h_template_fn { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_separator_create`. `None` обработчика = явный сброс (C NULL).
    pub fn separator_create(&self, config: &FormaSeparatorConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSeparatorConfig::default();
        fill_cfg_forma_separator_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_separator_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_slider_create`. `None` обработчика = явный сброс (C NULL).
    pub fn slider_create(&self, config: &FormaSliderConfig, on_change: Option<impl FnMut(Widget, f32) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSliderConfig::default();
        fill_cfg_forma_slider_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wf);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wf) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_slider_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_spinner_create`. `None` обработчика = явный сброс (C NULL).
    pub fn spinner_create(&self, config: &FormaSpinnerConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSpinnerConfig::default();
        fill_cfg_forma_spinner_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_spinner_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_switch_create`. `None` обработчика = явный сброс (C NULL).
    pub fn switch_create(&self, config: &FormaSwitchConfig, on_change: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSwitchConfig::default();
        fill_cfg_forma_switch_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wb);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wb) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_switch_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

}

/// Те же фабрики для контекста построения: колбэки ядра
/// (`FormaTemplate::create`/`fill`) не могут получить `&FormaWindow`.
impl FormaUiContext<'_> {
    /// `forma_box_create`. `None` обработчика = явный сброс (C NULL).
    pub fn box_create(&self, config: &FormaBoxConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaBoxConfig::default();
        fill_cfg_forma_box_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_box_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_button_create`. `None` обработчика = явный сброс (C NULL).
    pub fn button_create(&self, config: &FormaButtonConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaButtonConfig::default();
        fill_cfg_forma_button_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_button_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_checkbox_create`. `None` обработчика = явный сброс (C NULL).
    pub fn checkbox_create(&self, config: &FormaCheckboxConfig, on_change: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaCheckboxConfig::default();
        fill_cfg_forma_checkbox_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wb);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wb) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_checkbox_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_float_create`. `None` обработчика = явный сброс (C NULL).
    pub fn float_create(&self, config: &FormaFloatConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaFloatConfig::default();
        fill_cfg_forma_float_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_float_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_image_create`. `None` обработчика = явный сброс (C NULL).
    pub fn image_create(&self, config: &FormaImageConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaImageConfig::default();
        fill_cfg_forma_image_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_image_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_input_create`. `None` обработчика = явный сброс (C NULL).
    pub fn input_create(&self, config: &FormaInputConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaInputConfig::default();
        fill_cfg_forma_input_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_input_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_label_create`. `None` обработчика = явный сброс (C NULL).
    pub fn label_create(&self, config: &FormaLabelConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaLabelConfig::default();
        fill_cfg_forma_label_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_label_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_progress_create`. `None` обработчика = явный сброс (C NULL).
    pub fn progress_create(&self, config: &FormaProgressConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaProgressConfig::default();
        fill_cfg_forma_progress_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_progress_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_recycler_create`. `None` обработчика = явный сброс (C NULL).
    pub fn recycler_create(&self, config: &FormaRecyclerConfig, height_fn: Option<impl FnMut(u64) -> f32 + 'static>, template_fn: Option<impl FnMut(u64) -> u32 + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaRecyclerConfig::default();
        fill_cfg_forma_recycler_config(config, &mut __cfg, &mut __st);
        let __h_height_fn = height_fn.map(crate::handler::pack_tr_h);
        __cfg.height_fn = if __h_height_fn.is_some() { Some(crate::handler::tr_h) } else { None };
        if let Some(h) = &__h_height_fn { __cfg.height_userdata = crate::handler::Handler::ptr(h); }
        let __h_template_fn = template_fn.map(crate::handler::pack_tr_t);
        __cfg.template_fn = if __h_template_fn.is_some() { Some(crate::handler::tr_t) } else { None };
        if let Some(h) = &__h_template_fn { __cfg.template_userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_recycler_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_height_fn { crate::handle::pin(__w.id, h); }
        if let Some(h) = __h_template_fn { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_separator_create`. `None` обработчика = явный сброс (C NULL).
    pub fn separator_create(&self, config: &FormaSeparatorConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSeparatorConfig::default();
        fill_cfg_forma_separator_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_separator_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_slider_create`. `None` обработчика = явный сброс (C NULL).
    pub fn slider_create(&self, config: &FormaSliderConfig, on_change: Option<impl FnMut(Widget, f32) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSliderConfig::default();
        fill_cfg_forma_slider_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wf);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wf) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_slider_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

    /// `forma_spinner_create`. `None` обработчика = явный сброс (C NULL).
    pub fn spinner_create(&self, config: &FormaSpinnerConfig) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSpinnerConfig::default();
        fill_cfg_forma_spinner_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_spinner_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        Ok(__w)
    }

    /// `forma_switch_create`. `None` обработчика = явный сброс (C NULL).
    pub fn switch_create(&self, config: &FormaSwitchConfig, on_change: Option<impl FnMut(Widget, bool) + 'static>) -> FormaResult<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSwitchConfig::default();
        fill_cfg_forma_switch_config(config, &mut __cfg, &mut __st);
        let __h_on_change = on_change.map(crate::handler::pack_tr_wb);
        __cfg.on_change = if __h_on_change.is_some() { Some(crate::handler::tr_wb) } else { None };
        if let Some(h) = &__h_on_change { __cfg.userdata = crate::handler::Handler::ptr(h); }
        let __r = unsafe { f::forma_switch_create(self.raw(), &__cfg) };
        if __r.is_null() { return Err(crate::error::FormaError::Create); }
        let __w = crate::imperative::created(self.raw(), __r)
            .ok_or(crate::error::FormaError::Create)?;
        if let Some(h) = __h_on_change { crate::handle::pin(__w.id, h); }
        Ok(__w)
    }

}
