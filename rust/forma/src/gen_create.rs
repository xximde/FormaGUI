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
use crate::handle::Widget;
use crate::imperative::FormaUiContext;
use crate::node::Store;
use crate::window::FormaWindow;

impl FormaWindow {
    /// `forma_box_create`.
    pub fn box_create(&self, config: &FormaBoxConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaBoxConfig::default();
        fill_cfg_forma_box_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_box_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_button_create`.
    pub fn button_create(&self, config: &FormaButtonConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaButtonConfig::default();
        fill_cfg_forma_button_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_button_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_checkbox_create`.
    pub fn checkbox_create(&self, config: &FormaCheckboxConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaCheckboxConfig::default();
        fill_cfg_forma_checkbox_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_checkbox_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_float_create`.
    pub fn float_create(&self, config: &FormaFloatConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaFloatConfig::default();
        fill_cfg_forma_float_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_float_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_image_create`.
    pub fn image_create(&self, config: &FormaImageConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaImageConfig::default();
        fill_cfg_forma_image_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_image_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_input_create`.
    pub fn input_create(&self, config: &FormaInputConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaInputConfig::default();
        fill_cfg_forma_input_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_input_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_label_create`.
    pub fn label_create(&self, config: &FormaLabelConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaLabelConfig::default();
        fill_cfg_forma_label_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_label_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_progress_create`.
    pub fn progress_create(&self, config: &FormaProgressConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaProgressConfig::default();
        fill_cfg_forma_progress_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_progress_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_recycler_create`.
    pub fn recycler_create(&self, config: &FormaRecyclerConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaRecyclerConfig::default();
        fill_cfg_forma_recycler_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_recycler_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_separator_create`.
    pub fn separator_create(&self, config: &FormaSeparatorConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSeparatorConfig::default();
        fill_cfg_forma_separator_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_separator_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_slider_create`.
    pub fn slider_create(&self, config: &FormaSliderConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSliderConfig::default();
        fill_cfg_forma_slider_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_slider_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_spinner_create`.
    pub fn spinner_create(&self, config: &FormaSpinnerConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSpinnerConfig::default();
        fill_cfg_forma_spinner_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_spinner_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_switch_create`.
    pub fn switch_create(&self, config: &FormaSwitchConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSwitchConfig::default();
        fill_cfg_forma_switch_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_switch_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

}

/// Те же фабрики для контекста построения: колбэки ядра
/// (`FormaTemplate::create`/`fill`) не могут получить `&FormaWindow`.
impl FormaUiContext<'_> {
    /// `forma_box_create`.
    pub fn box_create(&self, config: &FormaBoxConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaBoxConfig::default();
        fill_cfg_forma_box_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_box_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_button_create`.
    pub fn button_create(&self, config: &FormaButtonConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaButtonConfig::default();
        fill_cfg_forma_button_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_button_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_checkbox_create`.
    pub fn checkbox_create(&self, config: &FormaCheckboxConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaCheckboxConfig::default();
        fill_cfg_forma_checkbox_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_checkbox_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_float_create`.
    pub fn float_create(&self, config: &FormaFloatConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaFloatConfig::default();
        fill_cfg_forma_float_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_float_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_image_create`.
    pub fn image_create(&self, config: &FormaImageConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaImageConfig::default();
        fill_cfg_forma_image_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_image_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_input_create`.
    pub fn input_create(&self, config: &FormaInputConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaInputConfig::default();
        fill_cfg_forma_input_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_input_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_label_create`.
    pub fn label_create(&self, config: &FormaLabelConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaLabelConfig::default();
        fill_cfg_forma_label_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_label_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_progress_create`.
    pub fn progress_create(&self, config: &FormaProgressConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaProgressConfig::default();
        fill_cfg_forma_progress_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_progress_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_recycler_create`.
    pub fn recycler_create(&self, config: &FormaRecyclerConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaRecyclerConfig::default();
        fill_cfg_forma_recycler_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_recycler_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_separator_create`.
    pub fn separator_create(&self, config: &FormaSeparatorConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSeparatorConfig::default();
        fill_cfg_forma_separator_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_separator_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_slider_create`.
    pub fn slider_create(&self, config: &FormaSliderConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSliderConfig::default();
        fill_cfg_forma_slider_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_slider_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_spinner_create`.
    pub fn spinner_create(&self, config: &FormaSpinnerConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSpinnerConfig::default();
        fill_cfg_forma_spinner_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_spinner_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

    /// `forma_switch_create`.
    pub fn switch_create(&self, config: &FormaSwitchConfig) -> Option<Widget> {
        let mut __st = Store::default();
        let mut __cfg = f::FormaSwitchConfig::default();
        fill_cfg_forma_switch_config(config, &mut __cfg, &mut __st);
        let __r = unsafe { f::forma_switch_create(self.raw(), &__cfg) };
        crate::imperative::created(self.raw(), __r)
    }

}
