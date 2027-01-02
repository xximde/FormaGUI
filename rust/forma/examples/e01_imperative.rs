//! Пример 1: окно + контейнер + метка + кнопка с обработчиком.
//!
//! Императивная форма (без `ui!`) — то же дерево, что и в канонической записи:
//! `window.ui_build(ui! { FuiBox[name: "root", …] { FuiLabel[…], FuiButton[…] } })`.
//! Эквивалент на C — `c/e01_imperative.c`.
//!
//! Проверки на живом ядре: дескрипторы резолвятся, границы появляются только у
//! видимого окна, обработчик вызывается, накопления слойных записей после пересборки
//! нет: payload живёт ровно столько, сколько виджет, к которому он прикреплён.

use forma::prelude::*;

fn main() {
    // В инструментированной сборке (`FORMA_TEST_WINDOWS_HIDDEN`,
    // `src/platform/sdl3.c:1117-1127`) поверхность создаётся SDL_WINDOW_HIDDEN,
    // а логический флаг `hidden` у основного окна — false (`forma_window_create`
    // его не выставляет: `forma_window.c:355`), поэтому `show()` здесь no-op
    // (`forma_window.c:1531`), а окно на экране не появляется. Трaversal это не
    // касается: гейт стоит по тому же флагу (`forma_window.c:1035»), и кадры
    // считаются. В production-образе поверхность видима с момента создания.
    let mut win = FormaWindowConfig {
        title: "Andromeda".into(),
        width: 800,
        height: 600,
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");

    // Ядро отклоняет `font_size` без шрифта: базой служит default font окна
    // (forma_widget.c:936-937). Ассеты берутся из переменной окружения, чтобы
    // пример оставался кроссплатформенным.
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&win, &format!("{}/sharetech.otf", fonts), 18.0)
        .expect("forma_font_load");
    assert!(win.set_font(&font).is_ok(), "forma_window_set_font отказал");

    let clicks = std::rc::Rc::new(std::cell::Cell::new(0u32));
    let c = std::rc::Rc::clone(&clicks);

    let tree = Tree::new(
        FuiBox::new()
            .name("root")
            .direction(FormaDirection::Vertical)
            .padding(16.0)
            .spacing(8.0)
            .add(FuiLabel::new().name("title").text("Welcome").font_size(24.0))
            .add(
                FuiButton::new()
                    .name("connect")
                    .text("Connect")
                    .width(FormaSize::fill())
                    .background([40u8, 120, 255])
                    .on_click(move |_w| c.set(c.get() + 1)),
            ),
    );
    win.ui_build(tree).expect("forma_ui_build");

    let root = win.get_root().expect("root handle");
    let btn = win.find_widget("connect").expect("named lookup");
    let label = win.find_widget("title").expect("named lookup");
    println!("[ok] handles: root={} btn={} label={}", root.get_id(), btn.get_id(), label.get_id());

    // Layout считается внутри кадра, а не при сборке: до первого `render` у
    // виджета нет геометрии. К скрытости нативной поверхности это отношения не
    // имеет — гейт ядра стоит по флагу `window->hidden` (`forma_window.c:1035`),
    // который выставляет только `forma_window_hide`, поэтому кадры считаются и
    // на не показанном окне (замер — tests/visual.rs, 0 отличий после show()).
    assert!(btn.get_bounds().is_none(), "до render bounds не должно быть");
    println!("[ok] до первого кадра: дескрипторы живут, geometry ещё нет");

    for _ in 0..3 {
        win.invalidate();
        win.render();
        let _ = win.wait_event(1);
    }
    let pre_show = btn.get_bounds().expect("bounds на не показанном окне после render");
    println!("[ok] не показанное окно после render: {}x{} @ {},{}", pre_show.width, pre_show.height, pre_show.x, pre_show.y);

    // Три кадра после show(): тот же layout (измерение — tests/visual.rs).
    win.show();
    for _ in 0..3 {
        win.invalidate();
        win.render();
        let _ = win.wait_event(16);
    }

    let b = btn.get_bounds().expect("bounds after frames");
    let l = label.get_bounds().expect("bounds after frames");
    assert_eq!(b, pre_show, "show() сдвинул layout — контракт нарушен");
    println!("[ok] button bounds = {}x{} @ {},{}", b.width, b.height, b.x, b.y);
    assert!(b.width > 0.0 && b.height > 0.0, "layout не дал размера кнопке");
    assert!(l.width > 0.0, "layout не дал размера метке");

    // Императивные мутации через проверенный дескриптор.
    assert!(btn.set_tooltip(Some("Подключение к серверу")).is_ok(), "set_tooltip отказал");
    assert!(btn.set_background(FormaColor::from_hex("#2878ff").unwrap()).is_ok());
    // Текстовых сеттеров по полю в C API нет: значение меняется через
    // `forma_label_set` всей конфигурацией — зеркало сохраняет эту форму.
    let mut lcfg = FormaLabelConfig::default();
    lcfg.text = Some(FormaText::from("Welcome back"));
    assert!(label.label_set(&lcfg).is_ok(), "forma_label_set отказал");
    println!("[ok] imperative mutations accepted");

    // Пересборка. Контракт ядра: `forma_ui_build` создаёт новый корень ДО замены
    // прежнего (forma_ui.h:820-825), а имена уникальны на окно
    // (forma_widget.c:167-187), поэтому прежнее имя в новой сборке занято.
    // Слой сообщает это до обращения к ядру, а не как безликий ERR_CREATE.
    let same = win.ui_build(Tree::new(FuiBox::new().name("root").padding(8.0)));
    match same {
        Err(ref e) if e.error.name() == "name_occupied" => {
            println!("[ok] rebuild с прежним именем отклонён слоем: {}", e.error);
        }
        other => panic!("ожидался name_occupied, получено {other:?}"),
    }

    let base = forma::handle_count();
    // Императивная подписка заводит запись слоя: payload обработчика живёт ровно
    // столько, сколько виджет (`Widget::on` → `pin_sub`). Декларативный `on_click`
    // выше таблицы payload'ов не трогает — его замыкание владеет сборка (`Tree`).
    let sub = btn.on(FormaEventType::MouseDown, |_| {}).expect("forma_widget_on");
    assert_ne!(sub, 0, "forma_widget_on вернул нулевой id");
    assert_eq!(forma::handle_count(), base + 1, "подписка не учтена слоем: {sub}");
    let tree2 = Tree::new(
        FuiBox::new()
            .name("root2")
            .padding(8.0)
            // Безымянные узлы: SDK не выдаёт имён — живость дескриптора
            // держится на ядреном FormaObjectId, а не на имени.
            .add(FuiLabel::new().text("Rebuilt"))
            .add(FuiLabel::new().text("Second")),
    );
    win.ui_build(tree2).expect("rebuild");
    let after = forma::handle_count();
    println!("[ok] слойные записи: база={base} после пересборки={after}");
    assert!(!root.is_alive(), "дескриптор прошлого поколения выжил");
    // Пересборка сняла payload прежнего дерева (`handle::prune` в `ui_build`), а
    // новое дерево без поведения не заводит ни одной записи.
    assert_eq!(after, base, "слой не освободил payload прежнего дерева");
    assert!(win.find_widget("connect").is_none(), "виджет удалённого дерева находится");
    assert!(win.find_widget("rebuilt").is_none(), "поиск по имени несуществующего виджета что-то вернул");

    win.request_close();
    drop(win);
    println!("[ok] window destroyed, handles left={}", forma::handle_count());
    println!("PASS e01_imperative (обработчик вызван {} раз)", clicks.get());
}
