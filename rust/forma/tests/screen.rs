//! Screen manager на живом окне: регистрация страниц, переключение,
//! активная страница, уничтожение через Drop. Страницы — дочерние Box'ы
//! (несут CAP_LAYOUT_ROOT, forma_box.c:834).

use forma::prelude::*;
use forma::screen::FormaScreenManager;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 360, height: 280, ..Default::default() }.create().expect("forma_window_create")
}

fn pages(tag: &str) -> (FormaWindow, Widget, Widget) {
    let mut w = win(tag);
    w.ui_build(Tree::new(
        FuiBox::new()
            .add(FuiBox::new().name("page_a").add(FuiLabel::new().text("A-a-a")))
            .add(FuiBox::new().name("page_b").add(FuiLabel::new().text("B-b-b"))),
    ))
    .expect("сборка двух страниц");
    let a = w.find_widget("page_a").expect("page_a");
    let b = w.find_widget("page_b").expect("page_b");
    (w, a, b)
}

#[test]
fn manager_register_switch_active_contracts() {
    let (mut w, a, b) = pages("screen-contract");
    let mut m = FormaScreenManager::create(&w).expect("forma_screen_manager_create");
    assert!(m.owner_is(&w));
    assert!(m.get_active().is_none(), "до регистрации активной нет");

    assert!(m.register("home", &a), "первая страница");
    assert!(!m.register("home", &b), "дубликат имени — false (forma_screen.c:171)");
    assert!(!m.register("", &b), "пустое имя — false слоем");
    assert!(!m.register("bad\0name", &b), "NUL в имени — false слоем");
    assert_eq!(m.get_active().as_deref(), Some("home"), "первая регистрация делает активной");

    assert!(m.register("details", &b), "вторая страница");
    assert_eq!(m.get_active().as_deref(), Some("home"), "вторая не перехватывает активную");

    assert!(!m.switch("ghost"), "нет такой страницы — false");
    assert!(m.switch("details"), "switch вне render — immediate true");
    assert_eq!(m.get_active().as_deref(), Some("details"));
    w.render();
    assert_eq!(m.get_active().as_deref(), Some("details"), "активна после кадра");

    // unregister активной — менеджер переключается на соседа (forma_screen.c:117-138).
    assert!(m.unregister("details"));
    assert_eq!(m.get_active().as_deref(), Some("home"), "сосед становится активным");
    assert!(!m.unregister("ghost"), "несуществующая — false");
    assert!(m.unregister("home"));
    assert!(m.get_active().is_none(), "последняя снята — none");

    // Mёртвым страница не стала: registry-дескрипторы живы после destroy нет,
    // но страницы проверяем ДО drop менеджера ниже.
    assert!(a.is_alive() && b.is_alive());
    drop(m);
    w.render();
    assert!(a.is_alive() && b.is_alive(), "страницы переживают destroy менеджера");
}

#[test]
fn manager_switch_survives_frames_and_repeated_use() {
    let (mut w, _a, _b) = pages("screen-frames");
    let a = w.find_widget("page_a").unwrap();
    let b = w.find_widget("page_b").unwrap();
    let mut m = FormaScreenManager::create(&w).unwrap();
    assert!(m.register("s1", &a));
    assert!(m.register("s2", &b));
    for i in 0..4 {
        let target = if i % 2 == 0 { "s2" } else { "s1" };
        assert!(m.switch(target), "switch #{i}");
        w.render();
        assert_eq!(m.get_active().as_deref(), Some(target));
    }
    // Повторный switch на активную — безотказно (true), состояние то же.
    let cur = m.get_active().unwrap();
    assert!(m.switch(&cur));
    assert_eq!(m.get_active().as_deref(), Some(cur.as_str()));
}

#[test]
fn manager_dropped_before_window_is_single_destroy() {
    // Порядок RAII: менеджер объявлен после окна -> снимается раньше.
    // Двойного destroy физически нет (move-only + Drop ровно один раз);
    // последующий shutdown окна (destroy_all) видит уже удалённый объект.
    {
        let mut w = win("screen-order");
        w.ui_build(Tree::new(
            FuiBox::new().add(FuiBox::new().name("only").add(FuiLabel::new().text("X"))),
        ))
        .expect("сборка");
        let only = w.find_widget("only").unwrap();
        let mut m = FormaScreenManager::create(&w).unwrap();
        assert!(m.register("p", &only));
        w.render();
        drop(m);
        w.render(); // менеджер мёртв — окно живёт дальше нормально
    }
    // Сценарий «окно раньше» не тестируем: это UB по контракту
    // (см. docs FormaScreenManager), enforced только порядком объявления.
}

#[test]
fn window_root_itself_is_not_registerable() {
    // forma_screen.c: страницей может быть layout-root cap, но не сам корень
    // окна (он не является страницей топологии).
    let mut w = win("screen-rootreject");
    w.ui_build(Tree::new(FuiBox::new().name("thebox").add(FuiLabel::new().text("R")))).expect("сборка");
    let root = w.get_root().expect("корень окна");
    let mut m = FormaScreenManager::create(&w).unwrap();
    assert!(!m.register("root", &root), "сам корень окна страницей не становится");
}
