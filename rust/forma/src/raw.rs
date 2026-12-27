//! Явный доступ к ABI ядра.
//!
//! Модуль компилится только под `--features internals`; в сборке по умолчанию
//! его нет, поэтому публичная поверхность безопасного слоя не отдаёт наружу ни
//! одного `*mut`/`*const` — это измеряет гейт `tools/pub_surface_scan.py`.
//!
//! Назначение — стенды, а не приложения: интеграционные тесты, которые сверяют
//! контракты ядра напрямую через `forma_sys` (`imperative`, `naming`,
//! `probe_detached`, `handle_cost`), и отладочная печать. Живучесть полученного
//! указателя совпадает с живучестью объекта, чей внутренний мост здесь
//! раскрывается, и ядром не отслеживается: держать его дольше `Drop` обёртки —
//! ответственность вызывающей стороны.

use forma_sys as f;

use crate::component::Host;
use crate::font::FormaFont;
use crate::handle::{Popup, Widget};
use crate::image::FormaImage;
use crate::screen::FormaScreenManager;
use crate::tray::FormaTray;
use crate::window::FormaWindow;

/// `FormaWindow*` окна (живёт до `Drop` обёртки либо `forma_window_destroy`).
pub fn window(w: &FormaWindow) -> *mut f::FormaWindow {
    w.raw()
}

/// `FormaFont*` ресурса шрифта.
pub fn font(x: &FormaFont) -> *mut f::FormaFont {
    x.as_raw()
}

/// `FormaImage*` ресурса изображения (C-поле `FormaImageConfig.source` — mut).
pub fn image(x: &FormaImage) -> *mut f::FormaImage {
    x.as_raw_mut()
}

/// Живой ли дескриптор виджет сейчас и какой у него адрес ядра; `None` — виджет
/// уничтожен, пересобран или снят с родителя (`Widget::is_alive`).
pub fn widget(w: &Widget) -> Option<*mut f::FormaWidget> {
    w.resolve()
}

/// `FormaPopup*` панели; `None` — панель уничтожена.
pub fn popup(p: &Popup) -> Option<*mut f::FormaPopup> {
    p.raw()
}

/// Окно, к которому привязан менеджер экранов.
pub fn screen_window(m: &FormaScreenManager) -> *mut f::FormaWindow {
    m.window_raw()
}

/// Окно-владелец трея.
pub fn tray_window(t: &FormaTray) -> *mut f::FormaWindow {
    t.window_raw()
}

/// Окно текущей сборки внутри компонента (`FuiComponent::build`).
pub fn host_window(h: &Host) -> *mut f::FormaWindow {
    h.window()
}

/// Число записей sparse-таблицы слоя: payload'ы виджетов плюс слойные записи
/// панелей (детектор накопления). Виджетов в этом числе нет: без
/// поведения у виджета в слое не записано ничего.
pub fn handle_count() -> usize {
    crate::handle::handle_count()
}

/// Номер живого окна в таблице окон слоя; `None` — окно уничтожено.
pub fn window_seq(w: &FormaWindow) -> Option<u64> {
    crate::handle::win_seq_of(crate::window::FormaWindow::raw(w))
}

/// (наполнение, освобождение) `Store` в наносекундах с момента последнего снятия —
/// метрика «стоимость уничтожения». Копится на путях `set_ui`; попапы и
/// отказные ветки сборки в счёт не входят.
pub fn store_cycle() -> (u64, u64) {
    crate::node::cycle::take()
}
