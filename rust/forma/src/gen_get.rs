//! Генерируется rust/tools/safegen.py — НЕ править руками.
//!
//! Обратная сторона императивного слоя: `forma_*_get` возвращает
//! текущую конфигурацию виджета. Ядро копирует значения в C-дескриптор,
//! слой разворачивает его в безопасное зеркало без указателей;
//! unset-поля остаются `None`, потому что unset в C — это «не задано»,
//! а не ноль (forma_widget.h:153-155, 216-221).
#![allow(unused_imports, unused_variables, dead_code)]

use forma_sys as f;
use crate::gen_cfg::*;
use crate::handle::Widget;
use crate::value::{FormaConstraints, FormaPos};

impl Widget {
    /// `forma_box_get`.
    pub fn box_get(&self) -> Option<FormaBoxConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaBoxConfig::default();
        if !unsafe { f::forma_box_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_box_config(&__c))
    }

    /// `forma_button_get`.
    pub fn button_get(&self) -> Option<FormaButtonConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaButtonConfig::default();
        if !unsafe { f::forma_button_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_button_config(&__c))
    }

    /// `forma_checkbox_get`.
    pub fn checkbox_get(&self) -> Option<FormaCheckboxConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaCheckboxConfig::default();
        if !unsafe { f::forma_checkbox_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_checkbox_config(&__c))
    }

    /// `forma_float_get`.
    pub fn float_get(&self) -> Option<FormaFloatConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaFloatConfig::default();
        if !unsafe { f::forma_float_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_float_config(&__c))
    }

    /// `forma_image_get`.
    pub fn image_get(&self) -> Option<FormaImageConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaImageConfig::default();
        if !unsafe { f::forma_image_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_image_config(&__c))
    }

    /// `forma_input_get`.
    pub fn input_get(&self) -> Option<FormaInputConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaInputConfig::default();
        if !unsafe { f::forma_input_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_input_config(&__c))
    }

    /// `forma_label_get`.
    pub fn label_get(&self) -> Option<FormaLabelConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaLabelConfig::default();
        if !unsafe { f::forma_label_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_label_config(&__c))
    }

    /// `forma_progress_get`.
    pub fn progress_get(&self) -> Option<FormaProgressConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaProgressConfig::default();
        if !unsafe { f::forma_progress_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_progress_config(&__c))
    }

    /// `forma_separator_get`.
    pub fn separator_get(&self) -> Option<FormaSeparatorConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaSeparatorConfig::default();
        if !unsafe { f::forma_separator_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_separator_config(&__c))
    }

    /// `forma_slider_get`.
    pub fn slider_get(&self) -> Option<FormaSliderConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaSliderConfig::default();
        if !unsafe { f::forma_slider_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_slider_config(&__c))
    }

    /// `forma_spinner_get`.
    pub fn spinner_get(&self) -> Option<FormaSpinnerConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaSpinnerConfig::default();
        if !unsafe { f::forma_spinner_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_spinner_config(&__c))
    }

    /// `forma_switch_get`.
    pub fn switch_get(&self) -> Option<FormaSwitchConfig> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaSwitchConfig::default();
        if !unsafe { f::forma_switch_get(w, &mut __c) } {
            return None;
        }
        Some(read_cfg_forma_switch_config(&__c))
    }

    /// `forma_widget_get_position`: каждая ось независимо задана/не задана.
    pub fn get_position(&self) -> Option<(Option<FormaPos>, Option<FormaPos>)> {
        let Some(w) = self.resolve() else { return None };
        let (mut __a, mut __b) = (f::FormaPos::default(), f::FormaPos::default());
        if !unsafe { f::forma_widget_get_position(w, &mut __a, &mut __b) } {
            return None;
        }
        Some((FormaPos::from_sys(__a), FormaPos::from_sys(__b)))
    }

    /// `forma_widget_get_constraints`.
    pub fn get_constraints(&self) -> Option<FormaConstraints> {
        let Some(w) = self.resolve() else { return None };
        let mut __c = f::FormaConstraints::default();
        if !unsafe { f::forma_widget_get_constraints(w, &mut __c) } {
            return None;
        }
        Some(FormaConstraints::from_sys(__c))
    }

    /// `forma_widget_get_pivot`.
    pub fn get_pivot(&self) -> Option<(f32, f32)> {
        let Some(w) = self.resolve() else { return None };
        let (mut __a, mut __b) = (0.0f32, 0.0f32);
        if !unsafe { f::forma_widget_get_pivot(w, &mut __a, &mut __b) } {
            return None;
        }
        Some((__a, __b))
    }

}
