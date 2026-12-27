//! Пример 07: всплывающая панель — декларативная и императивная.
//!
//! Контракт ядра (`forma_popup.h:80-96,116-127`): панель открывается только
//! после первого успешного `forma_popup_set_bounds` — ядро не выбирает геометрию
//! само; `forma_popup_open_at` — sugar для контекстного меню, но тоже требует
//! предварительного set_bounds. Контент-хост (`forma_popup_get_content`) —
//! отдельный корень дерева окна, создаётся ядром БЕЗЫМЯННЫМ и главным traversal
//! не обходится; безопасный слой выдаёт ему имя из резерва, поэтому наполнение
//! панели идёт через `w.popup(id).add(...)` = `forma_widget_add(хост, w)`.
//!
//! Порядок жизненного цикла, который проверяет пример: build/create -> set_bounds
//! -> open -> close -> destroy, с обязательной сверкой записей слоя
//! (`forma::handle_count`) с базой, снятой ДО сборки дерева: закрытие панели
//! (`close_popup` = `forma_popup_destroy`) снимает и дескриптор панели, и её
//! ветку, и безымянный хост (пересъёмка живости), не оставляя мусора.
//!
//! Имена контента живут в одном пространстве имён с окном (панель — поддерев
//! того же окна), поэтому поиск `forma_window_find_widget` находит виджеты
//! открытой панели по имени, а после destroy имя освобождается.
//!
//! Кадров — конечное число, окно не показывается. C-двойник:
//! `tests/rust_twins/twin_ex07_popup_panel.c`.

use forma::prelude::*;

fn frame(w: &mut FormaWindow) {
    w.invalidate();
    w.render();
    let _ = w.wait_event(1);
}

fn main() {
    // База снимается ДО создания окна: дескрипторы окна (само окно,
    // root и его хост) уходят вместе с `drop(window)`, и финальная сверка
    // обязана вернуть именно холодное значение, а не «окно минус дерево».
    let base = forma::handle_count();
    // База — ДО сборки дерева, как требует план: к ней вернётся слой после
    // уничтожения панелей и окна.

    let mut window = FormaWindowConfig::new()
        .title("Popup panel")
        .width(520)
        .height(360)
        .root_color(FormaColor::from_hex("#141a22").unwrap())
        .create()
        .expect("forma_window_create");

    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    if let Some(f) = FormaFont::load(&window, &format!("{fonts}/sharetech.otf"), 15.0) {
        assert!(window.set_font(&f), "forma_window_set_font");
    }

    window
        .set_ui(ui! {
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 14.0, spacing: 8.0] {
                FuiLabel[name: "caption", text: "Основное дерево"],
                FuiButton[name: "anchor_btn", text: "Открыть панель", rounding: 6.0],
            }
        })
        .expect("forma_ui_build");
    frame(&mut window);

    let anchor = window.widget("anchor_btn").expect("find(anchor_btn)");
    let main_h = forma::handle_count();
    println!("[ok] окно с деревом: handles = {main_h} (база {base})");

    // ── 1. Декларативная панель: FormaPopup::build -> forma_ui_popup.
    // Ядро создаёт панель, материализует единственный корень под её контент-хост
    // и НЕ открывает её.
    let pid1 = ui! {
        FormaPopup[window: window, close_on_escape: true, background: [28u8, 40, 58], rounding: 8.0] {
            FuiBox[name: "pop1_root", direction: FormaDirection::Vertical, padding: 10.0, spacing: 6.0] {
                FuiLabel[name: "pop1_title", text: "Меню"],
                FuiButton[name: "pop1_ok", text: "ОК"],
            }
        }
    }
    .expect("forma_ui_popup");
    assert!(window.popups().contains(&pid1), "панель не перечислена у окна");
    // Прирост слоя — одна запись: сама панель (идентичность `FormaPopup` слойная,
    // у неё нет `FormaObjectId`). Узлы содержимого и хост записей не имеют.
    assert_eq!(forma::handle_count(), main_h + 1, "forma_ui_popup: учёт панелей");

    // Контракт: open без bounds отказан (forma_popup.c:350-353).
    {
        let p = window.popup(pid1).expect("popup(pid1)");
        assert!(!p.open(), "open без предварительного set_bounds обязан отказывать");
        assert!(!p.is_open(), "отказанный open не открыл панель");
        if let Some(e) = forma::diag::error_last() {
            println!("[ok] отказ open наблюдаем в диагностике: {} ({})",
                     e.record.reason.name(), e.record.category.name());
        }
        forma::diag::error_clear();
        // Порядок: сначала геометрия, затем якорь (x/y из set_bounds становятся
        // смещениями от bounds якоря), потом открытие.
        assert!(p.set_bounds(0.0, 4.0, 220.0, 120.0), "forma_popup_set_bounds");
        assert!(p.set_anchor(&anchor), "forma_popup_set_anchor");
        assert!(p.open(), "open после set_bounds");
        assert!(p.is_open());
        assert_eq!(p.handles().len(), 3, "дескрипторы декларативного содержимого");
        assert!(p.content().is_some(), "контент-хост обязан резолвиться");
        println!("[ok] forma_ui_popup: панель открыта с bounds/anchor, handles() = {}",
                 p.handles().len());
    }
    frame(&mut window);

    // Имена панели разделяют пространство имён окна: живой поиск находит
    // содержимое открытой панели.
    let ok_btn = window.widget("pop1_ok").expect("find(pop1_ok)");
    assert!(ok_btn.is_alive());
    let b = ok_btn.bounds().expect("bounds контента панели после кадра");
    assert!(b.width > 1.0 && b.height > 1.0, "контент не получил геометрию: {b:?}");
    println!("[ok] pop1_ok: геометрия из кадра = {}x{}", b.width, b.height);

    // Поведение внутри панели — вторая запись: payload подписки узла контента.
    // Запись обязана исчезнуть вместе с уничтожением панели, а не пережить её.
    assert_ne!(ok_btn.on(FormaEventType::MouseUp, |_| {}), 0, "forma_widget_on в панели отказал");
    assert_eq!(forma::handle_count(), main_h + 2, "подписка контента панели не учтена слоем");

    // close -> is_open == false; повторный open с последними bounds законен.
    {
        let p = window.popup(pid1).expect("popup(pid1)");
        assert!(p.close(), "forma_popup_close");
        assert!(!p.is_open());
        assert!(p.open(), "повторный open после close");
        assert!(p.close(), "forma_popup_close (второй)");
    }

    // ── 2. Императивная панель: popup_create + add к контент-хосту.
    let pid2 = window
        .popup_create(&FormaPopupConfig::new().close_on_outside_click(true).rounding(6.0))
        .expect("forma_popup_create");
    // Панель пуста: хост — отдельный корень, наполнение только через add.
    let row = window
        .box_create(&FormaBoxConfig {
            name: Some(FormaText::from("pop2_row")),
            direction: Some(FormaDirection::Horizontal),
            spacing: Some(6.0.into()),
            ..Default::default()
        })
        .expect("forma_box_create");
    let msg = window
        .label_create(&FormaLabelConfig {
            name: Some(FormaText::from("pop2_msg")),
            text: Some(FormaText::from("императивное содержимое")),
            ..Default::default()
        })
        .expect("forma_label_create");
    // `forma_widget_is_detached` читает СОБСТВЕННЫЙ флаг скрытия пристыкованного
    // виджета и для widget вне дерева возвращает false (forma_widget.h:88-97,
    // forma_widget.c:568-575). «Ещё не добавлен» различается отсутствием
    // геометрии, а не detached-флагом.
    assert_eq!(row.is_detached(), Some(false), "вне дерева is_detached=false по контракту");
    assert_eq!(row.bounds(), None, "непристыкованный виджет не имеет геометрии");
    {
        let p = window.popup(pid2).expect("popup(pid2)");
        let host = p.content().expect("forma_popup_get_content");
        assert!(host.is_alive(), "хост — живой отдельный корень");
        // forma_widget_add(хост, row): переводит дескриптор row в ветку панели.
        assert!(p.add(&row), "forma_widget_add к контент-хосту отказал");
        assert!(row.is_alive());
        // Ребёнок уже пристегнутого ряда — обычный add по живой цепочке.
        assert!(row.add(&msg), "forma_widget_add(row, msg)");
        assert!(p.set_bounds(120.0, 150.0, 280.0, 80.0), "forma_popup_set_bounds (2)");
        // open_at — sugar контекстного меню; тоже требует предварительный bounds.
        assert!(p.open_at(140.0, 170.0), "forma_popup_open_at");
        assert!(p.is_open());
    }
    frame(&mut window);
    let live_msg = window.widget("pop2_msg").expect("find(pop2_msg)");
    assert!(live_msg.bounds().is_some(), "императивный контент обязан layout'иться в кадре");

    // Настоящий detached-флаг — скрытие пристыкованного виджета со всем
    // subtree (forma_widget.h:58-71); читается он и после commit'а кадра.
    assert!(live_msg.detach(), "forma_widget_detach отказал");
    frame(&mut window);
    assert_eq!(live_msg.is_detached(), Some(true), "detach не отметился в кадре");
    assert!(live_msg.attach(), "forma_widget_attach отказал");
    frame(&mut window);
    assert_eq!(live_msg.is_detached(), Some(false), "attach не вернул ветку в layout");
    println!("[ok] detach/attach: флаг скрытия пристыкованного виджета round-trip");

    // ── 3. Уничтожение панелей и сверка слоя.
    // close_popup = снятие обёртки: Drop -> forma_popup_destroy +
    // forget_popup + пересъёмка живости (снимает и хост, и непомеченных детей).
    assert!(window.close_popup(pid1), "forma_popup_destroy (1)");
    assert!(window.close_popup(pid2), "forma_popup_destroy (2)");
    assert!(window.popup(pid1).is_none(), "снятая панель осталась доступна");
    assert!(window.widget("pop1_ok").is_none(), "контент уничтоженной панели находится");
    assert!(window.widget("pop2_msg").is_none(), "имя императивного контента не освобождено");
    assert_eq!(forma::handle_count(), main_h,
        "после destroy панели обязаны вернуться к базе дерева: и её запись, и payload контента");
    println!("[ok] destroy: дескрипторы панелей сняты, handles = {} == база дерева",
             forma::handle_count());

    // Кадр после снятий: окно живёт прежним деревом.
    frame(&mut window);
    assert!(window.is_open());
    assert!(anchor.is_alive(), "прежнее дерево не пострадало от destroy панелей");

    window.request_close();
    drop(window);
    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "слойные записи не вернулись к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex07_popup_panel");
}
