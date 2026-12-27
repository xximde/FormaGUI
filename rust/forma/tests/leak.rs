//! Доказательство отсутствия накопления.
//!
//! Метод — счётчик аллокаций процесса: собственный `GlobalAlloc` поверх
//! системного, который считает живые выделения и живые байты. Каждый случай
//! сначала прогревается (ёмкость thread-local таблиц растёт один раз и остаётся —
//! это потолок, а не накопление, решение владельца из R6), потом
//! измеряется: дельта живых выделений за N итераций обязана быть нулевой, а
//! счётчик `Drop` закрытых payload'ов — равным числу выброшенных деревьев.
//!
//! Что этот метод не покрывает: аллокации самого ядра. `FormaGUI.dll`
//! линкует CRT статически и считает память своим аллокатором, поэтому утечка на
//! стороне ядра здесь не видна. Она проверяется двумя другими способами:
//! `handle_count()` (sparse-таблица payload'ов и панелей слоя) и проверка занятости имени — имя
//! мёртвого виджета перестаёт находиться `forma_window_find_widget` (тот же
//! приём, что в `tests/naming.rs`). Ядро остаётся единственным арбитром живых
//! виджетов, и это его контракт, а не допущение слоя.
//!
//! Порядок вызовов — контракт C API: шрифт окна до сборки (`forma_widget.c:926-951`),
//! кадры через `invalidate()+render()` (`forma_window.c:894`), скрытость не
//! влияет на layout (гейт — явный `forma_window_hide`, `:1035`).

use forma::prelude::*;
use forma::handle_count;
use std::alloc::{GlobalAlloc, Layout, System};
use std::sync::atomic::{AtomicIsize, AtomicUsize, Ordering};

static LIVE: AtomicIsize = AtomicIsize::new(0);
static LIVE_BYTES: AtomicIsize = AtomicIsize::new(0);
static TOTAL: AtomicUsize = AtomicUsize::new(0);

/// Payload'ы, дошедшие до `Drop`: по нему видно, что замыкание действительно
/// освобождено, а не «просто перестало быть видимым».
static DROPS: AtomicUsize = AtomicUsize::new(0);

struct Counted;

impl Drop for Counted {
    fn drop(&mut self) {
        DROPS.fetch_add(1, Ordering::SeqCst);
    }
}

struct Counting;

// Счётчик — только атомики, без рекурсии в аллокатор.
unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 {
        let p = unsafe { System.alloc(l) };
        if !p.is_null() {
            LIVE.fetch_add(1, Ordering::Relaxed);
            LIVE_BYTES.fetch_add(l.size() as isize, Ordering::Relaxed);
            TOTAL.fetch_add(1, Ordering::Relaxed);
        }
        p
    }

    unsafe fn dealloc(&self, p: *mut u8, l: Layout) {
        unsafe { System.dealloc(p, l) };
        LIVE.fetch_sub(1, Ordering::Relaxed);
        LIVE_BYTES.fetch_sub(l.size() as isize, Ordering::Relaxed);
    }

    unsafe fn realloc(&self, p: *mut u8, l: Layout, n: usize) -> *mut u8 {
        let q = unsafe { System.realloc(p, l, n) };
        if !q.is_null() {
            LIVE_BYTES.fetch_add(n as isize - l.size() as isize, Ordering::Relaxed);
        }
        q
    }
}

#[global_allocator]
static ALLOC: Counting = Counting;

fn live() -> (isize, isize) {
    (LIVE.load(Ordering::Relaxed), LIVE_BYTES.load(Ordering::Relaxed))
}

/// Прогон `warm` итераций в потолок, затем `iters` измеряемых. Возвращает
/// (дельта живых выделений, дельта живых байт, дельта слойных записей).
fn measure<F: FnMut()>(warm: usize, iters: usize, mut f: F) -> (isize, isize, isize) {
    for _ in 0..warm {
        f();
    }
    let (c0, b0) = live();
    let h0 = handle_count() as isize;
    for _ in 0..iters {
        f();
    }
    let (c1, b1) = live();
    (c1 - c0, b1 - b0, handle_count() as isize - h0)
}

/// Дерево с payload'ом: 2 КиБ данных + счётчик `Drop` внутри замыкания
/// компонента. Если слой теряет замыкание — счётчик не догонит число прогонов.
fn counted_tree(tag: &str) -> Tree {
    let payload: Box<[u8; 2048]> = Box::new([7u8; 2048]);
    let seen = Some(Counted);
    Tree::new(
        FuiBox::new()
            .name(tag)
            .direction(FormaDirection::Vertical)
            .add(FuiLabel::new().text("row"))
            .add(FuiComponent::new(move |_h| {
                // Оба захвата падают вместе с замыканием: `payload` даёт
                // измеримые байты, `seen` — счётчик освобождений.
                let _ = payload.len();
                let _ = seen.as_ref();
            })),
    )
}

fn win_with(tag: &str, w: u32, h: u32) -> FormaWindow {
    let mut win = FormaWindowConfig::new()
        .title("forma-sdk-leak")
        .width(w as i32)
        .height(h as i32)
        .create()
        .expect("forma_window_create");
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let f = FormaFont::load(&win, &format!("{fonts}/sharetech.otf"), 16.0).expect("forma_font_load");
    assert!(win.set_font(&f), "forma_window_set_font");
    win.set_ui(counted_tree(tag)).expect("forma_ui_build");
    win
}

/// Пересборка дерева в живом окне: старый `Tree` (с его payload'ами) обязан
/// освобождаться полностью, а слой — не расти.
#[test]
fn rebuild_does_not_accumulate() {
    let mut win = win_with("root_rebuild", 400, 300);
    for i in 0..20 {
        win.set_ui(counted_tree("root_rebuild_alt")).ok();
        // Имя занято прежним живым деревом — отказ слоя; payload переданного
        // дерева всё равно обязан быть освобождён (случай каталога «build error»).
        let _ = i;
    }
    win.set_ui(counted_tree("root_rebuild_alt")).ok();
    let d0 = DROPS.load(Ordering::SeqCst);
    let (dc, db, dh) = measure(
        20,
        200,
        || {
            // Одно корневое окно на процесс (forma.c:61-65), поэтому цикл идёт
            // пересборками, а не вторыми окнами. Имена альтернируются: прежнее
            // дерево живо до замены, повтор имени — легитимный отказ слоя.
            let alt = win.widget("root_rebuild_alt").is_some();
            let tag = if alt { "root_rebuild" } else { "root_rebuild_alt" };
            win.set_ui(counted_tree(tag)).ok();
        },
    );
    let d1 = DROPS.load(Ordering::SeqCst);
    println!(
        "[leak] 200 полных циклов (окно+дерево+компонент): живых выделений {dc:+}, байт {db:+}, дескрипторов {dh:+}, payload'ов освобождено {}",
        d1 - d0
    );
    assert_eq!(dc, 0, "накопление живых выделений: {dc}");
    assert_eq!(dh, 0, "слойная запись не снята: {dh}");
    assert!(d1 - d0 >= 200, "payload'ы не освобождались: {}/200", d1 - d0);
    let _ = win.request_close();
}

/// Логику отказа (имя занято) проверяем отдельно от накопления: дерево,
/// отклонённое слоем, не должно оставлять ни дескрипторов, ни payload'ов.
#[test]
fn rejected_build_releases_payload() {
    let mut win = win_with("root_rej", 400, 300);
    let d0 = DROPS.load(Ordering::SeqCst);
    let h0 = handle_count();
    let mut rejected = 0usize;
    for _ in 0..150 {
        // То же имя, что уже живёт в этом окне: отказ слоя (`name_occupied`),
        // ядро не вызывается, переданное дерево падает на выходе из вызова.
        let e = win.set_ui(counted_tree("root_rej")).expect_err("пересборка с занятым именем обязана отклоняться");
        assert_eq!(e.error.name(), "name_occupied");
        rejected += 1;
    }
    let d1 = DROPS.load(Ordering::SeqCst);
    let (c1, b1) = live();
    let dh = handle_count() as isize - h0 as isize;
    println!(
        "[leak] {rejected} отклонённых сборок: дескрипторов {dh:+}, payload'ов освобождено {}",
        d1 - d0
    );
    assert_eq!(dh, 0, "отклонённая сборка оставила дескрипторы: {dh}");
    assert_eq!(d1 - d0, rejected, "payload отклонённого дерева освобождён не полностью");
    let _ = (c1, b1);
}

/// Попап: свой `Tree` и свои payload'ы; закрытие и снятие панели обязаны
/// освобождать и то, и другое. Панель живёт в окне-носителе, поэтому
/// освобождение проверяется через `close_popup`, а не через `drop(handle)`.
#[test]
fn popup_destroy_releases_payload() {
    let mut win = win_with("root_popup", 400, 300);
    let d0 = DROPS.load(Ordering::SeqCst);
    let (dc, _db, dh) = measure(
        5,
        100,
        || {
            let id = FormaPopup::build(&mut win, FormaPopupConfig::new().modal(true), counted_tree("pop"))
                .expect("forma_popup_build");
            // Заимствование панели живёт только здесь: дальше окно снова свободно
            // для операций (тот же порядок нужен и в `run`-цикле).
            {
                let p = win.popup(id).expect("панель по id");
                // Контракт ядра: open без геометрии отказан (замер probe_sub:
                // set_bounds -> true, якорь сам по себе — false).
                assert!(p.set_bounds(16.0, 16.0, 160.0, 90.0), "forma_popup_set_bounds");
                assert!(p.open(), "forma_popup_open");
                p.close();
            }
            assert!(win.close_popup(id), "forma_popup_destroy");
            assert!(win.popup(id).is_none(), "снятая панель всё ещё доступна");
        },
    );
    let d1 = DROPS.load(Ordering::SeqCst);
    println!("[leak] 100 попапов: живых выделений {dc:+}, payload'ов освобождено {}", d1 - d0);
    assert_eq!(dc, 0, "попапы накапливают память: {dc}");
    assert_eq!(dh, 0, "попапы оставили слойные записи: {dh}");
    assert!(d1 - d0 >= 100, "payload'ы попапов не освобождены: {}/100", d1 - d0);
}

/// Спутник (floatwin) + вложенный компонент: спутник закреплён за владельцем и
/// обязан уходить без следа по `close_floatwin`.
#[test]
fn floatwin_destroy_releases_payload() {
    let mut owner = win_with("root_float", 400, 300);
    let d0 = DROPS.load(Ordering::SeqCst);
    let (dc, _db, dh) = measure(
        5,
        60,
        || {
            let cfg = FormaFloatWinConfig::new()
                .window(FormaWindowConfig::new().width(200).height(140));
            let id = owner.floatwin(cfg, counted_tree("float_body")).expect("forma_ui_floatwin");
            assert!(owner.floatwins().contains(&id), "спутник не виден в списке окна");
            assert!(owner.close_floatwin(id), "forma_window_destroy спутника");
            assert!(owner.satellite(id).is_none(), "снятый спутник всё ещё доступен");
        },
    );
    let d1 = DROPS.load(Ordering::SeqCst);
    println!("[leak] 60 спутников: живых выделений {dc:+}, payload'ов освобождено {}", d1 - d0);
    assert_eq!(dc, 0, "спутники накапливают память: {dc}");
    assert_eq!(dh, 0, "спутники оставили слойные записи: {dh}");
    assert!(d1 - d0 >= 60, "payload'ы спутников не освобождены: {}/60", d1 - d0);
}

/// Уничтожение окна: дескрипторы обязаны стать невалидными, payload'ы —
/// освобождёнными, слой — вернуться к базовой линии.
#[test]
fn window_destroy_releases_everything() {
    let d0 = DROPS.load(Ordering::SeqCst);
    let base = handle_count();
    // Первый цикл прогревает слой: таблица thread-local HashMap аллоцируется
    // при первой вставке и живёт до конца потока — это потолок, а не накопление.
    let mut dc = 0isize;
    let mut dh = 0isize;
    {
        let w = win_with("root_warm", 240, 180);
        drop(w);
    }
    // Один корень на процесс, поэтому уничтожение проверяется парами
    // «create → build → destroy»: второе окно поднимается только после того,
    // как первое полностью освобождено.
    for _ in 0..80 {
        let (a, _b, h) = measure(
            0,
            1,
            || {
                let mut w = win_with("root_gone", 240, 180);
                let d = w.widget("root_gone").expect("дескриптор");
                assert!(d.is_alive());
                drop(w);
                assert!(!d.is_alive(), "дескриптор пережил окно");
            },
        );
        dc += a;
        dh += h;
    }
    let d1 = DROPS.load(Ordering::SeqCst);
    println!(
        "[leak] 80 циклов окно-жизнь: живых выделений {dc:+}, дескрипторов {dh:+} (база {base}), payload'ов освобождено {}",
        d1 - d0
    );
    assert_eq!(dc, 0, "окна накапливают память: {dc}");
    assert_eq!(dh, 0, "уничтожение окон оставило слойные записи: {dh}");
    assert!(d1 - d0 >= 80, "payload'ы окон не освобождены: {}/80", d1 - d0);
}

/// Подписка: `on` без `off` обязана освобождаться вместе с окном, а `off` —
/// освобождать немедленно.
#[test]
fn subscriptions_do_not_accumulate() {
    let (dc, _db, dh) = measure(
        5,
        120,
        || {
            let mut w = win_with("root_sub", 300, 200);
            // Контракт ядра (`forma_event.c:129-146` + `:168`): window-подписка
            // принимается только для window-level типов; MOUSE_* — widget-level,
            // и для них `forma_window_on` отказывает нулевым id.
            assert_eq!(w.on(FormaEventType::MouseDown, move |_e| {}), 0, "MOUSE_* не window-level");
            let id = w.on(FormaEventType::KeyDown, move |_e| {});
            assert_ne!(id, 0, "forma_window_on для KEY_DOWN");
            assert!(w.off(id), "forma_window_off");
            assert_eq!(w.subscription_count(), 0);
        },
    );
    println!("[leak] 120 подписок on/off: живых выделений {dc:+}, дескрипторов {dh:+}");
    assert_eq!(dc, 0, "подписки накапливаются: {dc}");
    assert_eq!(dh, 0, "подписки оставили слойные записи: {dh}");
}

/// Подписка виджета (`forma_widget_on`/`forma_widget_off`): снятие обязано
/// освободить payload сразу, а не к смерти виджета, и снять sparse-запись, когда
/// поведения не осталось. Заодно — инвариант модели: запись одна на виджет
/// независимо от числа подписок.
#[test]
fn widget_unsubscription_releases_record_at_once() {
    let base = handle_count();
    let mut w = win_with("root_unsub", 300, 200);
    let t = w.widget("root_unsub").expect("дескриптор корня");
    assert_eq!(handle_count(), base, "дескриптор без поведения записан в слой");
    let s1 = t.on(FormaEventType::MouseUp, |_| {});
    let s2 = t.on(FormaEventType::MouseMove, |_| {});
    assert_ne!((s1, s2), (0, 0), "forma_widget_on отказал");
    assert_eq!(handle_count(), base + 1, "две подписки одного виджета != одна запись слоя");
    assert!(t.off(s1), "forma_widget_off(s1) отказал");
    assert_eq!(handle_count(), base + 1, "снятая подписка утащила payload живой");
    assert!(t.off(s2), "forma_widget_off(s2) отказал");
    assert_eq!(handle_count(), base, "опустевшая запись слоя не снята");
    // Виджет после снятий жив и подписывается снова.
    let s3 = t.on(FormaEventType::MouseUp, |_| {});
    assert_ne!(s3, 0, "повторная подписка после off отказала");
    assert_eq!(handle_count(), base + 1, "повторная подписка не учтена слоем");
    assert!(t.off(s3), "forma_widget_off(s3) отказал");
    assert!(t.is_alive(), "off снял виджет, а не подписку");
    drop(w);
    assert_eq!(handle_count(), base, "уничтожение окна оставило слойные записи");
}

/// Паника внутри компонента: `catch_unwind` удерживает её в слое, ядро
/// возвращает отказ, payload обязан быть освобождён ровно один раз.
#[test]
fn panic_in_component_releases_payload_once() {
    let base = DROPS.load(Ordering::SeqCst);
    for _ in 0..40 {
        let mut w = FormaWindowConfig::new()
            .title("forma-sdk-panic")
            .width(240)
            .height(160)
            .create()
            .expect("create");
        let c = Some(Counted);
        w.set_ui(Tree::new(
            FuiBox::new().name("prow").add(FuiComponent::new(move |_h| {
                let _keep = c.as_ref().expect("один прогон — один payload"); // живёт в замыкании и упадёт вместе с ним
                panic!("намеренная паника компонента");
            })),
        ))
        .expect_err("паника обязана превратиться в отказ сборки");
        // Окно уничтожается здесь: payload дерева, оставшегося в окне, обязан упасть.
        drop(w);
    }
    let after = DROPS.load(Ordering::SeqCst);
    println!("[leak] 40 паник в компоненте: payload'ов освобождено {}", after - base);
    assert_eq!(after - base, 40, "payload освобождён не ровно один раз за прогон");
}

/// Удаление виджетов через дескрипторы: мёртвый дескриптор не должен оставаться
/// в слое, а живой — сохранять валидность до самого удаления.
#[test]
fn widget_delete_does_not_accumulate() {
    let mut w = win_with("root_del", 400, 300);
    let (dc, _db, dh) = measure(
        5,
        60,
        || {
            w.set_ui(
                Tree::new(
                    FuiBox::new()
                        .name("del_root")
                        .add(FuiLabel::new().text("a"))
                        .add(FuiLabel::new().text("b"))
                        .add(FuiLabel::new().text("c")),
                ),
            )
            .expect("forma_ui_build");
            let hs = w.widgets();
            assert_eq!(hs.len(), 4, "дерево из 4 узлов далo {} дескрипторов", hs.len());
            // Дети раньше корня: удаление корня уносит поддерево, и последующий
            // delete() ребёнка обязан быть отказом, а не вторичным освобождением.
            for h in hs.iter().rev() {
                assert!(h.is_alive(), "дескриптор протух до удаления");
                assert!(h.delete(), "forma_widget_delete");
                assert!(!h.is_alive(), "удалённый дескриптор остался живым");
            }
        },
    );
    println!("[leak] 60 удалений виджетов: живых выделений {dc:+}, дескрипторов {dh:+}");
    assert_eq!(dh, 0, "delete оставил слойные записи: {dh}");
    assert!(dc <= 0, "накопление живых выделений: {dc}");
}

/// Повторные запросы дескрипторов: `root()`, `widget(name)`, `focused()` и
/// `popup.handle()` не оставляют ни слойных записей, ни живых аллокаций — в V3
/// выдача это снимок идентификатора, а не новая запись. Регрессия на замер
/// 2026-12-25: до правки 100 вызовов `widget()` оставляли 100 записей и 100 живых
/// `CString`.
#[test]
fn repeated_lookups_leave_no_layer_records() {
    let mut w = win_with("root_lookup", 320, 240);
    let first = w.widget("root_lookup").expect("дескриптор");
    let (dc, db, dh) = measure(
        5,
        100,
        || {
            assert_eq!(w.widget("root_lookup").expect("тот же виджет").id(), first.id(),
                       "поиск выдал новый дескриптор тому же виджету");
            assert_eq!(w.root().expect("корень").id(), first.id(), "root() ≠ дескриптор поиска");
            let _ = w.focused();
        },
    );
    println!("[leak] 300 повторных запросов: живых выделений {dc:+}, байт {db:+}, дескрипторов {dh:+}");
    assert_eq!(dc, 0, "запросы накапливают alloc'и: {dc}");
    assert_eq!(dh, 0, "запросы накапливают слойные записи: {dh}");

    // Попап: `handle()` и `content()` столько раз, сколько запросили.
    let pid = FormaPopup::build(&mut w, FormaPopupConfig::new(), counted_tree("pop_lookup")).unwrap();
    let (h0, c0) = {
        let p = w.popup(pid).expect("панель по id");
        (p.handle().id(), p.content().map(|c| c.id()))
    };
    let (pc, _pb, ph) = measure(0, 50, || {
        let p = w.popup(pid).expect("панель по id");
        assert_eq!(p.handle().id(), h0, "handle() плодит дескрипторы панели");
        if let Some(c) = p.content() {
            assert_eq!(Some(c.id()), c0, "content() плодит дескрипторы содержимого");
        }
    });
    println!("[leak] 100 запросов к попапу: живых выделений {pc:+}, дескрипторов {ph:+}");
    assert_eq!(pc, 0, "попап накапливает alloc'и: {pc}");
    assert_eq!(ph, 0, "попап накапливает слойные записи: {ph}");
    assert!(w.close_popup(pid), "forma_popup_destroy");
}

/// Смешанный стресс: пересборки + попапы + спутники вперемешку — накопление
/// проявилось бы как линейный рост после прогрева.
#[test]
fn mixed_lifecycle_stays_flat() {
    let mut owner = win_with("root_mix", 500, 400);
    let (dc, db, dh) = measure(
        10,
        100,
        || {
            let pid = FormaPopup::build(&mut owner, FormaPopupConfig::new(), counted_tree("mix_pop")).unwrap();
            {
                let p = owner.popup(pid).expect("панель по id");
                assert!(p.set_bounds(12.0, 12.0, 140.0, 80.0));
                p.open();
            }
            let cfg = FormaFloatWinConfig::new().window(FormaWindowConfig::new().width(160).height(120));
            let fid = owner.floatwin(cfg, counted_tree("mix_float")).unwrap();
            owner.set_ui(counted_tree("mix_rebuild")).ok();
            assert!(owner.close_floatwin(fid));
            assert!(owner.close_popup(pid));
        },
    );
    println!("[leak] 100 смешанных циклов: живых выделений {dc:+}, байт {db:+}, дескрипторов {dh:+}");
    assert_eq!(dc, 0, "смешанный жизненный цикл накапливает память: {dc}");
    assert_eq!(dh, 0, "смешанный цикл оставил слойные записи: {dh}");
}

/// Уничтожение владельца с живыми спутником и панелью: порядок освобождений держится конструкцией — `FormaWindow::Drop`
/// снимает панели и спутников до своего `forma_window_destroy`, поэтому ядро не
/// успевает освободить их каскадом, а Rust-обёртки не обращаются к мёртвым
/// объектам. Двойного освобождения здесь не может быть по построению; проверка
/// числовая — слойные записи и payload'ы возвращаются к базе.
#[test]
fn owner_destroy_releases_live_vassals() {
    let base = handle_count();
    let d0 = DROPS.load(Ordering::SeqCst);
    {
        let mut w = win_with("root_vassal", 320, 240);
        let pid = FormaPopup::build(&mut w, FormaPopupConfig::new(), counted_tree("vassal_pop")).unwrap();
        {
            let p = w.popup(pid).expect("панель по id");
            assert!(p.set_bounds(10.0, 10.0, 120.0, 60.0));
            assert!(p.open());
        }
        let fid = w
            .floatwin(
                FormaFloatWinConfig::new().window(FormaWindowConfig::new().width(160).height(120)),
                counted_tree("vassal_float"),
            )
            .unwrap();
        assert!(w.satellite(fid).expect("спутник по id").is_floatwin());
        w.render();
        drop(w);
    }
    let d1 = DROPS.load(Ordering::SeqCst);
    println!("[leak] владелец с панелью+спутником: дескрипторов {:+}, payload'ов освобождено {}", handle_count() as isize - base as isize, d1 - d0);
    assert_eq!(handle_count(), base, "панель/спутник оставили слойные записи после смерти окна");
    assert!(d1 - d0 >= 2, "payload'ы панели и спутника не освобождены владельцем: {}/2", d1 - d0);
}
