//! Императивный слой, который нельзя вывести механически.
//!
//! Механическая часть группы — `forma_<вид>_create` (`src/gen_create.rs`) и
//! `forma_<вид>_get` (`src/gen_get.rs`) — генерируется из заголовков. Здесь
//! остаётся то, где у C-сигнатуры нет безопасного прообраза: выдача дескриптора
//! созданному виджету, корень и titlebar (NULL значим), шрифт как ресурс ядра,
//! стиль tooltip, попапы, спутники, шаблоны Recycler и нативный диалог.
//!
//! Правила, общие для модуля:
//!  * наружу не уходит ни один указатель — только проверенные дескрипторы и
//!    значения-копии;
//!  * payload'ы замыканий крепятся к владельцу (запись реестра или окно) и
//!    освобождаются вместе с ним;
//!  * паника пользовательского кода через C-стек не раскручивается (`handler::guard`).

use crate::error::{FormaError, FormaResult};
use crate::gen_cfg::{FormaFileDialogConfig, FormaTooltipStyle};
use crate::handle::{self, Widget};
use crate::value::FormaFontRef;
use crate::window::FormaWindow;
use forma_sys as f;
use std::ffi::CString;

// --- выдача дескриптора созданному виджету ----------------------------------

/// Дескриптор виджета, созданного `forma_<вид>_create`.
///
/// Такой виджет строится вне дерева, но его ядреный id присваивается при
/// создании, поэтому дескриптор возможен и без имени: имя живости больше не ключ.
/// Прежде слой назначал безымянному виджету имя из резерва
/// `__fui_*` и проверял живость поиском по имени — аллокация, переименование и
/// обход дерева на каждый созданный виджет.
///
/// `None` — нулевой указатель (отказ ядра) либо виджет без id (диапазон
/// идентификаторов исчерпан: `forma.c:159-171`).
pub(crate) fn created(win: *mut f::FormaWindow, w: *mut f::FormaWidget) -> Option<Widget> {
    Widget::of(win, w)
}

/// `forma_widget_name_valid`: проходит ли имя ядерную грамматику.
/// Слой резервов не добавляет: авто-имён у SDK больше нет, каждое имя
/// принадлежит пользователю и проверяется ядром как есть.
pub fn forma_widget_name_valid(name: &str) -> bool {
    match CString::new(name) {
        Ok(c) => unsafe { f::forma_widget_name_valid(c.as_ptr()) },
        Err(_) => false,
    }
}

// --- контекст построения для колбэков ядра ----------------------------------

/// Невладеющее представление окна для колбэков, которые живут дольше кадра.
///
/// Нужен потому, что колбэк реестра (`create`/`fill` шаблона Recycler)
/// регистрируется как `'static`: передать ему `&FormaWindow` нельзя — ссылка
/// обязана пережить окно, а `FormaWindow` владеет окном и уничтожает его в
/// `Drop`. Кладь в замыкание сырой указатель — он станет висячим после
/// `window.destroy()`, а слой либо лишит шаблоны доступа к дереву, либо нарушит
/// живость дескриптора обязано подтверждать ядро. `FormaUiContext` — третий путь:
/// а не окна, поэтому замыкание получает полную способность строить виджеты,
/// но не может ни пережить окно, ни уничтожить его, ни снять попап.
///
/// Живёт только внутри вызова ядра: наружу (в `Widget`, в поле структуры) его
/// не вынести — ссылки на него возвращаемые значения не содержат.
pub struct FormaUiContext<'a> {
    win: *mut f::FormaWindow,
    /// Время жизни вызова + привязка к UI-потоку (как у дескрипторов).
    _m: std::marker::PhantomData<(*mut (), &'a ())>,
}

impl<'a> FormaUiContext<'a> {
    pub(crate) fn new(win: *mut f::FormaWindow) -> Self {
        Self { win, _m: std::marker::PhantomData }
    }

    pub(crate) fn raw(&self) -> *mut f::FormaWindow {
        self.win
    }

    /// `forma_window_find_widget`: виджет окна по имени (тот же путь
    /// подтвержденния живости, что и у дескрипторов).
    pub fn find_widget(&self, name: &str) -> Option<Widget> {
        let n = CString::new(name).ok()?;
        let w = unsafe { f::forma_window_find_widget(self.win, n.as_ptr()) };
        Widget::of(self.win, w)
    }
}

// --- корень, titlebar, шрифт окна -------------------------------------------

impl FormaWindow {
    /// `forma_window_set_root`: сделать императивное дерево корнем окна.
    ///
    /// Ядро уничтожает прежнее дерево внутри вызова; новый корень создан до
    /// замены, поэтому его виджеты живы и сохраняют дескрипторы. Сборщик снимает
    /// ровно payload'ы умерших виджетов — поколения деревьев больше нет.
    /// `None` — NULL ядра: корень сброшен, окно без дерева
    /// (`forma_window.c:1349`: NULL без прежнего корня — no-op `true`).
    ///
    /// Коды ошибок: `Err(Stale)` — дескриптор корня мёртв (прежняя версия
    /// молча превращала его в NULL, то есть в сброс корня — скрытая порча
    /// состояния вместо отказа); `Err(Rejected)` — отказ ядра, причины
    /// перечислены в `forma_window_set_root_refused` (кадр/уничтожение,
    /// чужое окно, виджет без capability корня, активная topology, OOM —
    /// forma_window.c:1330-1395, каждая причина пишет запись diag).
    pub fn set_root<'a>(&self, root: impl Into<Option<&'a Widget>>) -> FormaResult<()> {
        let r = match root.into() {
            None => std::ptr::null_mut(),
            Some(w) => w.resolve().ok_or(FormaError::Stale)?,
        };
        if !unsafe { f::forma_window_set_root(self.raw(), r) } {
            return Err(FormaError::Rejected);
        }
        handle::prune();
        Ok(())
    }

    /// `forma_window_get_custom_titlebar` как проверенный дескриптор.
    pub fn get_custom_titlebar(&self) -> Option<Widget> {
        let w = unsafe { f::forma_window_get_custom_titlebar(self.raw() as *const _) };
        Widget::of(self.raw(), w)
    }

    /// `forma_window_set_custom_titlebar`: `None` снимает titlebar и возвращает
    /// нативные украшения (NULL в C значим).
    /// Коды ошибок: `Err(Stale)` — дескриптор мёртв; `Err(Rejected)` — отказ
    /// ядра (кадр/уничтожение/роль спутника — forma_window.c:1416).
    pub fn set_custom_titlebar(&self, widget: Option<&Widget>) -> FormaResult<()> {
        let p = match widget {
            Some(w) => w.resolve().ok_or(FormaError::Stale)?,
            None => std::ptr::null_mut(),
        };
        let ok = unsafe { f::forma_window_set_custom_titlebar(self.raw(), p) };
        if ok {
            if widget.is_some() {
                handle::prune();
            }
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }

    /// `forma_window_set_tooltip_style`: `None` — стиль по умолчанию (NULL).
    ///
    /// Переданный шрифт обязан жить вместе с окном: ядро хранит указатель, а не
    /// копию ресурса, поэтому клон закрепляется за окном.
    /// `Err(Rejected)` — отказ ядра (forma_window.c).
    pub fn set_tooltip_style(&self, style: Option<&FormaTooltipStyle>) -> FormaResult<()> {
        let mut st = crate::node::Store::default();
        let mut sys = f::FormaTooltipStyle::default();
        if let Some(s) = style {
            crate::gen_cfg::fill_cfg_forma_tooltip_style(s, &mut sys, &mut st);
        }
        let ok = unsafe { f::forma_window_set_tooltip_style(self.raw(), if style.is_some() { &sys } else { std::ptr::null() }) };
        if ok {
            // C хранит указатель шрифта, а не копию ресурса: клон закрепляется
            // за окном (FormaFontRef::Default = set+NULL, закреплять нечего).
            if let Some(FormaFontRef::Font(font)) = style.and_then(|s| s.font.clone()) {
                self.pin_font(&font);
            }
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }

    /// `forma_window_get_tooltip_style`: текущий стиль, включая unset-поля.
    pub fn get_tooltip_style(&self) -> Option<FormaTooltipStyle> {
        let mut sys = f::FormaTooltipStyle::default();
        if !unsafe { f::forma_window_get_tooltip_style(self.raw() as *const _, &mut sys) } {
            return None;
        }
        Some(crate::gen_cfg::read_cfg_forma_tooltip_style(&sys))
    }

    /// Есть ли у окна собственный шрифт (`forma_window_get_font != NULL`).
    ///
    /// Указатель на ресурс ядра наружу не отдаётся: пережить окно он не может, а
    /// второго способа подтвердить его живость в C API нет.
    pub fn has_own_font(&self) -> bool {
        !unsafe { f::forma_window_get_font(self.raw() as *const _) }.is_null()
    }

    /// Тот ли это шрифт, что был передан окну (`forma_window_get_font`).
    /// Сравнение по идентичности ресурса, а не по указателю изhand'а.
    pub fn font_is(&self, font: &crate::font::FormaFont) -> bool {
        let p = unsafe { f::forma_window_get_font(self.raw() as *const _) };
        !p.is_null() && p == font.as_raw()
    }
}

impl Widget {
    /// Есть ли у виджета собственный шрифт (`forma_widget_get_font != NULL`);
    /// `false` означает наследование default-шрифта окна (forma_widget.h:277-283).
    pub fn has_own_font(&self) -> bool {
        let Some(w) = self.resolve() else { return false };
        !unsafe { f::forma_widget_get_font(w as *const _) }.is_null()
    }

    /// Текущий шрифт виджета (`forma_widget_get_font`): дескриптор живого
    /// ресурса из реестра; `None` = наследование шрифта окна.
    pub fn font(&self) -> Option<crate::font::FormaFont> {
        let Some(w) = self.resolve() else { return None };
        let p = unsafe { f::forma_widget_get_font(w as *const _) };
        crate::font::FormaFont::from_raw(p)
    }

    /// Совпадает ли шрифт виджета с переданным (`forma_widget_get_font`).
    pub fn font_is(&self, font: &crate::font::FormaFont) -> bool {
        let Some(w) = self.resolve() else { return false };
        let p = unsafe { f::forma_widget_get_font(w as *const _) };
        !p.is_null() && p == font.as_raw()
    }
}

// --- ограничения виджета ----------------------------------------------------

impl Widget {
    /// `forma_widget_set_constraints`: ядро копирует значения, поэтому
    /// transient-копия на время вызова достаточна (forma_widget.h).
    /// `Err(Stale)` — виджет мёртв; `Err(Rejected)` — отказ ядра.
    pub fn set_constraints(&self, c: &crate::value::FormaConstraints) -> FormaResult<()> {
        match self.resolve() {
            Some(w) => unsafe { f::forma_widget_set_constraints(w, &c.to_sys()) }
                .then_some(()).ok_or(FormaError::Rejected),
            None => Err(FormaError::Stale),
        }
    }
}

// --- спутник как предикат (forma_floatwin_get_owner) ------------------------

impl FormaWindow {
    /// Спутник ли это (`forma_floatwin_get_owner != NULL`).
    ///
    /// Указатель владельца наружу не отдаётся: у ядра нет tombstone-реестров
    /// (forma_floatwin.h:123-126), а спутник и так закреплён за владельцем —
    /// владеющая обёртка спутника возвращается `floatwin_create`/`ui_floatwin`.
    /// Мёртвая обёртка — `false`.
    pub fn is_floatwin(&self) -> bool {
        match self.live() {
            Some(w) => !unsafe { f::forma_floatwin_get_owner(w as *const _) }.is_null(),
            None => false,
        }
    }
}

// --- шаблоны Recycler -------------------------------------------------------

/// Шаблон экземпляра строки (`FormaRecyclerTemplate`, forma_recycler.h:133-141).
///
/// `create` обязателен и возвращает корень поддерева, созданный императивными
/// `*_create` того же окна (NULL = отказ, запись пропускается); `bind` обязателен;
/// `unbind`/`fill` опциональны. Ядро копирует структуру при регистрации
/// (`forma_recycler.c:1520`), а payload остаётся за записью реестра списка,
/// поэтому замыкания умирают вместе с виджетом.
///
/// Фабрика и достройка получают `FormaUiContext`, а не `&FormaWindow`: колбэк
/// регистрируется как `'static`, а настоящего окна у него быть не должно.
pub struct FormaTemplate {
    id: u32,
    create: Box<dyn for<'x> FnMut(&'x FormaUiContext<'x>) -> Option<Widget> + 'static>,
    bind: Box<dyn FnMut(Widget, u64) + 'static>,
    unbind: Option<Box<dyn FnMut(Widget, u64) + 'static>>,
    fill: Option<Box<dyn for<'x> FnMut(&'x FormaUiContext<'x>, Widget, u32) + 'static>>,
}

impl FormaTemplate {
    /// `create` — фабрика корня экземпляра, `bind` — заполнение по индексу.
    pub fn new<C, B>(id: u32, create: C, bind: B) -> Self
    where
        C: for<'x> FnMut(&'x FormaUiContext<'x>) -> Option<Widget> + 'static,
        B: FnMut(Widget, u64) + 'static,
    {
        Self { id, create: Box::new(create), bind: Box::new(bind), unbind: None, fill: None }
    }

    /// Вызывается до переиспользования/пула/удаления и НЕ вызывается при
    /// уничтожении списка (forma_recycler.h:52-57).
    pub fn unbind(mut self, f: impl FnMut(Widget, u64) + 'static) -> Self {
        self.unbind = Some(Box::new(f));
        self
    }

    /// Двухстадийная достройка композитной строки после attach корня; внутри
    /// разрешён `Widget::add` (forma_recycler.h:59-86).
    pub fn fill<F>(mut self, f: F) -> Self
    where
        F: for<'x> FnMut(&'x FormaUiContext<'x>, Widget, u32) + 'static,
    {
        self.fill = Some(Box::new(f));
        self
    }
}

impl Widget {
    /// `forma_recycler_add_template`. Payload при отказе не закрепляется —
    /// утечки нет. Коды ошибок: `Err(Stale)` — виджет мёртв;
    /// `Err(Rejected)` — отказ ядра (`template_id == 0`, дубликат,
    /// активная мутация списка, отсутствие create/bind).
    pub fn add_template(&self, t: FormaTemplate) -> FormaResult<()> {
        let (Some(w), Some(win)) = (self.resolve(), self.window()) else { return Err(FormaError::Stale) };
        let has_unbind = t.unbind.is_some();
        let has_fill = t.fill.is_some();
        let payload = Box::new(crate::handler::RecTpl {
            win,
            create: t.create,
            bind: t.bind,
            unbind: t.unbind,
            fill: t.fill,
        });
        let ud = std::ptr::from_ref::<crate::handler::RecTpl>(&*payload).cast_mut().cast();
        let sys = f::FormaRecyclerTemplate {
            template_id: t.id,
            create: Some(crate::handler::tr_rec_create),
            bind: Some(crate::handler::tr_rec_bind),
            unbind: if has_unbind { Some(crate::handler::tr_rec_unbind) } else { None },
            userdata: ud,
            fill: if has_fill { Some(crate::handler::tr_rec_fill) } else { None },
        };
        let ok = unsafe { f::forma_recycler_add_template(w, &sys) };
        if ok {
            handle::pin_res(self.id, payload);
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }
}

// --- нативный диалог выбора файла -------------------------------------------

/// Результат диалога — три состояния, описанные контрактом (forma_dialog.h:41-46):
/// `files == NULL` ошибка, `files[0] == NULL` отмена, иначе список путей.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum FormaFilePick {
    Error,
    Cancel,
    Files(Vec<std::path::PathBuf>),
}

/// Фильтр типов файлов (`FormaFileDialogFilter`): `pattern` — список
/// расширений через `;` («png;jpg»), для выбора каталога игнорируется.
#[derive(Debug, Clone)]
pub struct FormaFileFilter {
    pub name: crate::value::FormaText,
    pub pattern: crate::value::FormaText,
}

impl FormaFileFilter {
    pub fn new(name: impl Into<crate::value::FormaText>, pattern: impl Into<crate::value::FormaText>) -> Self {
        Self { name: name.into(), pattern: pattern.into() }
    }
}

/// Массив C-строк -> список путей.
///
/// `CStr: AsRef<Path>` реализован только на unix (проверено сборкой на
/// windows-gnu), поэтому путь читается как UTF-8 — это и есть контракт ядра
/// (forma_dialog.h: «выбранные пути (UTF-8, NULL-терминированный массив)»):
/// нулевой указатель = ошибка, `files[0] == NULL` = отмена, иначе чтение до
/// терминирующего NULL.
pub(crate) fn pick_from_sys(files: *const *const std::os::raw::c_char) -> FormaFilePick {
    if files.is_null() {
        return FormaFilePick::Error;
    }
    if unsafe { *files }.is_null() {
        return FormaFilePick::Cancel;
    }
    let mut out = Vec::new();
    let mut i = 0usize;
    loop {
        let p = unsafe { *files.add(i) };
        if p.is_null() {
            break;
        }
        let s = unsafe { std::ffi::CStr::from_ptr(p) };
        out.push(match std::str::from_utf8(s.to_bytes()) {
            // Контракт нарушен (не UTF-8): запись не теряется и не молчит —
            // путь отдаётся lossy-представлением.
            Ok(v) => std::path::PathBuf::from(v),
            Err(_) => std::path::PathBuf::from(s.to_string_lossy().into_owned()),
        });
        i += 1;
    }
    FormaFilePick::Files(out)
}

/// Сборка `FormaFileDialogConfig`: только marshal'инг, без обращения к ОС.
///
/// Вынесено потому, что `forma_window_show_file_dialog` поднимает нативный
/// модальный проводник: в автоматической батарее его вызывать нельзя (окно
/// закрывается под открытым диалогом), а проверка соответствия среза и
/// массива с счётчиком — можно (`tests/imperative.rs` проверяет её на
/// живом ядре только по явному согласию пользователя).
pub(crate) fn fill_file_dialog(cfg: &FormaFileDialogConfig, filters: &[FormaFileFilter],
                               st: &mut crate::node::Store, out: &mut f::FormaFileDialogConfig) {
    crate::gen_cfg::fill_cfg_forma_file_dialog_config(cfg, out, st);
    if filters.is_empty() {
        return;
    }
    let arr: Vec<f::FormaFileDialogFilter> = filters
        .iter()
        .map(|x| f::FormaFileDialogFilter {
            name: st.text(&x.name).value,
            pattern: st.text(&x.pattern).value,
        })
        .collect();
    out.filters = st.put_vec(arr);
    out.filter_count = filters.len();
}

impl FormaWindow {
    /// `forma_window_show_file_dialog`: асинхронный диалог, колбэк приходит
    /// ровно один раз в UI-потоке на следующем кадре (forma_dialog.h:41-47).
    ///
    /// `filters` — отдельный аргумент, потому что в C это поле-указатель на
    /// массив (`filter_count` в механическое зеркало не входит: длину знает
    /// срез). Строки копируются ядром на время вызова; payload закрепляется за
    /// окном, поэтому освобождается и после колбэка (`take`), и при уничтожении
    /// окна без колбэка — накопления нет.
    ///
    /// Вызов поднимает нативный модальный диалог системы: он требует ввода
    /// человека и потому не автоматизируется (см. `fill_file_dialog`).
    /// Сам запуск — операция: `Err(Rejected)` — ядро не запустило диалог
    /// (платформа снята, окно уничтожается — forma_window.c:1592); в этом
    /// случае колбэк не придёт никогда, поэтому отказ обязан быть виден.
    /// Результат диалога остаётся предметным типом `FormaFilePick` (A9.4).
    pub fn show_file_dialog<F>(&self, cfg: &FormaFileDialogConfig, filters: &[FormaFileFilter], cb: F) -> FormaResult<()>
    where
        F: FnOnce(FormaFilePick) + 'static,
    {
        let mut st = crate::node::Store::default();
        let mut sys = f::FormaFileDialogConfig::default();
        fill_file_dialog(cfg, filters, &mut st, &mut sys);
        let payload: Box<crate::handler::PickFn> = Box::new(Some(Box::new(cb)));
        let ud = std::ptr::from_ref::<crate::handler::PickFn>(&*payload).cast_mut().cast();
        sys.callback = Some(crate::handler::tr_pick);
        sys.userdata = ud;
        let ok = unsafe { f::forma_window_show_file_dialog(self.raw(), &sys) };
        if ok {
            self.pin(payload);
            Ok(())
        } else {
            Err(FormaError::Rejected)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CStr;
    use std::os::raw::c_char;

    /// Три состояния результата диалога читаются по контракту forma_dialog.h:41-46,
    /// а не по эвристикам; массив терминируется NULL, поэтому лишнего не добирается.
    #[test]
    fn pick_from_sys_maps_the_contract_states() {
        assert_eq!(pick_from_sys(std::ptr::null()), FormaFilePick::Error);
        let cancel = [std::ptr::null::<c_char>()];
        assert_eq!(pick_from_sys(cancel.as_ptr()), FormaFilePick::Cancel);
        let a = CStr::from_bytes_with_nul(b"C:\\tmp\\a.txt\0").unwrap();
        let b = CStr::from_bytes_with_nul(b"/tmp/b.txt\0").unwrap();
        let arr = [a.as_ptr(), b.as_ptr(), std::ptr::null()];
        match pick_from_sys(arr.as_ptr()) {
            FormaFilePick::Files(v) => {
                assert_eq!(v.len(), 2);
                // Сравнение точное, а не по суффиксу: `PathBuf::ends_with` берёт
                // КОМПОНЕНТЫ пути, а разделитель у них платформенный. Для
                // `C:\tmp\a.txt` на Unix компонент один (весь путь), и суффикс
                // «a.txt» не находится — на Windows тест проходил именно поэтому
                // (CI 27.12, run 52145001517: провал на linux-оси).
                assert_eq!(v[0].as_os_str(), std::ffi::OsStr::new("C:\\tmp\\a.txt"),
                           "первый путь искажён: {v:?}");
                assert_eq!(v[1].as_os_str(), std::ffi::OsStr::new("/tmp/b.txt"),
                           "второй путь искажён: {v:?}");
            }
            other => panic!("ожидались файлы, получено {other:?}"),
        }
        // Не-UTF-8 по контракту невозможен, но и он не должен молча терять запись.
        let bad = CStr::from_bytes_with_nul(b"/tmp/\xff.txt\0").unwrap();
        let arr = [bad.as_ptr(), std::ptr::null()];
        match pick_from_sys(arr.as_ptr()) {
            FormaFilePick::Files(v) => {
                assert_eq!(v.len(), 1, "битая запись потеряна");
                assert_eq!(v[0].as_os_str(), std::ffi::OsStr::new("/tmp/\u{FFFD}.txt"),
                           "lossy-представление не записано: {v:?}");
            }
            other => panic!("ожидался список, получено {other:?}"),
        }
    }

    /// Срез фильтров превращается в пару `filters`/`filter_count` без рассинхрона:
    /// счётчик берётся из длины среза, массив живёт в `Store` вызова. Marshaling
    /// проверяется здесь, потому что сам `show_file_dialog` поднимает нативный
    /// модальный проводник и в автоматической батарее не вызывается.
    #[test]
    fn file_dialog_filters_marshal_with_matching_count() {
        let mut st = crate::node::Store::default();
        let mut sys = f::FormaFileDialogConfig::default();
        let filters = [
            FormaFileFilter::new("Изображения", "png;jpg"),
            FormaFileFilter::new("Все файлы", "*"),
        ];
        fill_file_dialog(&FormaFileDialogConfig::default(), &filters, &mut st, &mut sys);
        assert_eq!(sys.filter_count, 2, "счётчик не равен длине среза");
        assert!(!sys.filters.is_null(), "массив фильтров не передан");
        let arr = unsafe { std::slice::from_raw_parts(sys.filters, sys.filter_count) };
        let name = unsafe { CStr::from_ptr(arr[0].name) }.to_string_lossy().into_owned();
        let pat = unsafe { CStr::from_ptr(arr[1].pattern) }.to_string_lossy().into_owned();
        assert_eq!(name, "Изображения", "имя фильтра исказилось: {name}");
        assert_eq!(pat, "*", "маска фильтра исказилась: {pat}");

        // Пустой срез = ноль фильтров: указатель остаётся NULL, счётчик — 0.
        let mut empty = f::FormaFileDialogConfig::default();
        fill_file_dialog(&FormaFileDialogConfig::default(), &[], &mut st, &mut empty);
        assert_eq!(empty.filter_count, 0);
        assert!(empty.filters.is_null(), "пустой срез превратился в висячий массив");
    }
}
