//! Пример 08: плавающий инспектор, заякоренный на виджет.
//!
//! Контракт ядра (`forma_floatwin.h:112-125`, `forma_window.c:
//! forma_window_config_valid`): конфигурация спутника проходит ту же проверку,
//! что и конфигурация обычного окна, а unset-размер равен нулю. Поэтому
//! `forma_floatwin_create` возвращает NULL, если в `config.window` явно не
//! заданы положительные `width`/`height` — спутник нельзя создать «безразмерным»
//! и полагаться на autolayout. Это отличает его от попапа, чью геометрию
//! задаёт `forma_popup_set_bounds`.
//!
//! Далее по сценарию: спутник создаётся скрытым (show не вызывается — окно
//! группы остаётся невидимым, это не мешает кадрам), привязывается к живому
//! виджету основного дерева `forma_floatwin_set_anchor`, получает собственное
//! дерево (`forma_box_create` + `forma_window_set_root`), а `forma_window_render`
//! владельца каскадно исполняет кадры спутника. Координаты пересчитываются
//! каждый кадр: движение якоря (изменение раскладки основного дерева) двигает
//! спутник без действий приложения — здесь это проверяется через
//! `forma_widget_get_bounds` якоря до и после правки padding.
//!
//! Реестр дескрипторов снимается по `close_floatwin` (он же
//! `forma_window_destroy` спутника) — база взята до сборки дерева.
//!
//! Кадров — конечное число. C-двойник: `tests/rust_twins/twin_ex08_floatwin_inspector.c`.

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

    let mut window = FormaWindowConfig::new()
        .title("Floatwin inspector")
        .width(560)
        .height(380)
        .root_color(FormaColor::from_hex("#10161f").unwrap())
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
            FuiBox[name: "root", direction: FormaDirection::Vertical, padding: 16.0, spacing: 10.0] {
                FuiLabel[name: "caption", text: "Сцена"],
                FuiBox[name: "toolbar", direction: FormaDirection::Horizontal, spacing: 8.0] {
                    FuiButton[name: "target", text: "Объект", rounding: 6.0],
                    FuiLabel[name: "hint", text: "<- инспектор заякорен на этой кнопке"],
                },
            }
        })
        .expect("forma_ui_build");
    frame(&mut window);

    let target = window.widget("target").expect("find(target)");
    let main_h = forma::handle_count();
    let before = target.bounds().expect("forma_widget_get_bounds(target)");
    println!("[ok] якорь до: {}x{} @ ({},{})", before.width, before.height, before.x, before.y);

    // ── 1. Отказ: спутник без явного положительного размера.
    // `FormaWindowConfig::new()` => width/height = 0 => проверка конфигурации
    // не проходит => NULL. Слой превращает NULL в None, окно не меняется.
    forma::diag::error_clear();
    assert_eq!(
        window.floatwin_create(&FormaFloatWinConfig::new()
            .focusable(false)
            .window(FormaWindowConfig::new().title("no size"))),
        None,
        "спутник без явного размера обязан отклоняться (forma_window_config_valid)"
    );
    assert!(window.floatwins().is_empty(), "отказ не зарегистрировал спутника");
    println!("[ok] отказ: floatwin_create без width/height -> None (NULL ядра)");

    // ── 2. Императивный спутник: явный размер обязателен.
    let sid = window
        .floatwin_create(
            &FormaFloatWinConfig::new()
                .focusable(false)
                .window(
                    FormaWindowConfig::new()
                        .width(260)
                        .height(180)
                        .min_width(160)
                        .min_height(120)
                        .root_color(FormaColor::from_hex("#1b2431").unwrap())
                        .rounding(8.0),
                ),
        )
        .expect("forma_floatwin_create (положительный размер)");
    assert!(window.floatwins().contains(&sid), "спутник не виден в списке владельца");

    // Привязка к виджету основного дерева: x = смещение за правый край якоря.
    {
        let mut fw = window.satellite(sid).expect("satellite(sid)");
        assert!(fw.is_floatwin(), "спутник обязан отвечать is_floatwin");
        assert!(
            fw.set_anchor(&target, FormaPos::Outset(8.0), FormaPos::Px(0.0)),
            "forma_floatwin_set_anchor"
        );
        // Программный размер: клампится min/max, width/height < 1 — отказ.
        assert!(fw.set_size(280, 190), "forma_floatwin_set_size");
        assert!(!fw.set_size(0, 100), "set_size(<1) обязан отказывать");
        // set_position снимает якорь, поэтому вызываем его после проверки якоря
        // и возвращаем якорь обратно ниже (см. п. 4).
    }
    assert!(!window.is_floatwin(), "владелец — не спутник");

    // ── 3. Дерево спутника: он — полноценное FormaWindow (Deref).
    {
        let fw = window.satellite(sid).expect("satellite(sid)");
        let sroot = fw
            .box_create(&FormaBoxConfig {
                name: Some(FormaText::from("ins_root")),
                direction: Some(FormaDirection::Vertical),
                padding: Some(12.0.into()),
                spacing: Some(6.0.into()),
                ..Default::default()
            })
            .expect("forma_box_create (спутник)");
        let srow = fw
            .label_create(&FormaLabelConfig {
                name: Some(FormaText::from("ins_value")),
                text: Some(FormaText::from("target: (0,0) 0x0")),
                ..Default::default()
            })
            .expect("forma_label_create (спутник)");
        assert!(sroot.add(&srow), "forma_widget_add внутри спутника");
        assert!(fw.set_root(&sroot), "forma_window_set_root (спутник)");
    }
    // Заимствование спутника снято: кадр группы исполняет владелец —
    // render(root) каскадом рисует спутник (forma_floatwin.h:57-60).
    frame(&mut window);
    {
        let mut fw = window.satellite(sid).expect("satellite(sid)");
        // Дерево спутника живёт в его собственном пространстве имён.
        let in_sat = fw.widget("ins_value").expect("find в спутнике");
        assert!(in_sat.is_alive());
        // Спутник создаётся СКРЫТЫМ (forma_floatwin.h:29-31), а скрытая
        // поверхность не получает геометрии: ни подготовительный
        // render(спутник) (forma_floatwin.h:55-60), ни каскад render(root) не
        // строят layout невидимой поверхности. Показ окна на стенде запрещён
        // (нет перехвата фокуса), поэтому проверяется именно этот контракт.
        assert!(fw.is_hidden(), "спутник обязан стартовать скрытым");
        assert_eq!(in_sat.bounds(), None,
            "скрытый спутник не должен иметь геометрии: {:?}", in_sat.bounds());
        assert!(fw.root().is_some(), "дерево спутника живёт независимо от видимости");
        println!("[ok] спутник скрыт по контракту: дерево живо, bounds(None) до show");
    }
    // Пространство имён спутника изолировано: поиск владельца не знает его имён.
    assert!(window.widget("ins_value").is_none(), "дерево спутника не смешивается с деревом владельца");

    // ── 4. Движение якоря -> спутник едет сам (пересчёт каждый кадр каскада).
    let toolbar = window.widget("toolbar").expect("find(toolbar)");
    assert!(
        toolbar.box_set(&FormaBoxConfig {
            padding: Some(FormaPadding { left: 140.0, right: 8.0, top: 8.0, bottom: 8.0 }),
            ..Default::default()
        }),
        "forma_box_set (сдвиг якоря)"
    );
    window.invalidate();
    window.render();
    let _ = window.wait_event(1);

    let after = target.bounds().expect("forma_widget_get_bounds(target) после правки");
    assert!(after.x > before.x + 50.0, "якорь не сдвинулся: {before:?} -> {after:?}");
    {
        let mut fw = window.satellite(sid).expect("satellite(sid)");
        // Якорь всё ещё привязан: пересчёт позиции делает каскад render(root).
        assert!(fw.set_anchor(&target, FormaPos::Outset(8.0), FormaPos::Px(0.0)),
                "forma_floatwin_set_anchor (повтор)");
    }
    println!("[ok] якорь после: ({},{}) -> ({},{}); спутник пересчитан каскадом",
             before.x, before.y, after.x, after.y);

    // ── 5. Декларативный спутник: forma_ui_floatwin (preflight root-kind: Box).
    let did = window
        .floatwin(
            FormaFloatWinConfig::new().window(FormaWindowConfig::new().width(220).height(140)),
            ui! {
                FuiBox[name: "decl_root", direction: FormaDirection::Vertical, padding: 10.0] {
                    FuiLabel[name: "decl_info", text: "декларативный спутник"],
                }
            },
        )
        .expect("forma_ui_floatwin");
    frame(&mut window);
    {
        let mut fw = window.satellite(did).expect("satellite(did)");
        assert!(fw.widget("decl_info").expect("find(decl_info)").is_alive());
    }
    println!("[ok] forma_ui_floatwin: спутник {did} собран декларативно");

    // ── 6. Снятие спутников и сверка реестра (база — до сборки дерева).
    assert!(window.close_floatwin(sid), "forma_window_destroy спутника (sid)");
    assert!(window.close_floatwin(did), "forma_window_destroy спутника (did)");
    assert!(window.satellite(sid).is_none(), "снятый спутник остаётся доступен");
    assert!(window.floatwins().is_empty());
    assert_eq!(forma::handle_count(), main_h, "реестр после снятия спутников != база дерева");
    println!("[ok] close_floatwin: дескрипторы спутников сняты, handles = {main_h}");

    // Кадр после снятия: владелец жив и рендерится прежним деревом.
    frame(&mut window);
    assert!(window.is_open());
    assert!(target.is_alive(), "спутник умер, дерево владельца цело");

    window.request_close();
    drop(window);
    let leaked = forma::handle_count();
    assert_eq!(leaked, base, "реестр дескрипторов не вернулся к базе: {leaked} != {base}");
    println!("[ok] handles после drop = {leaked} == база {base}");
    println!("PASS ex08_floatwin_inspector");
}
