//! Цена проверенных дескрипторов (модель V3).
//!
//! Безопасный слой не отдаёт указатели наружу, поэтому каждое обращение к виджету
//! проходит `resolve()`: `forma_widget_resolve(окно, FormaObjectId)` — карта
//! индексов дерева (`forma_tree.c:890` → `forma_idmap_get`), а не обход по имени,
//! как в прежнем `forma_window_find_widget`. Платой за это является лишняя работа
//! на каждый вызов, и её надо измерить, а не принять на веру. Сравниваются
//! три вещи:
//!
//!  1. **обращение**: `h.get_bounds()` (проверенный путь) против
//!     `forma_widget_get_bounds` по кэшированному указателю (путь unchecked-ручки
//!     — ровно то, от чего публичный API не зависит);
//!  2. **выдача**: стоимость `bind` (снимок идентификатора с виджета, без записи
//!     в слой — это и проверяется отдельной разностью аллокаций);
//!  3. **память**: живые байты, которые слой добавляет к одному узлу, — по
//!     счётчику аллокатора.
//!
//! Метод времени — `std::time::Instant` вокруг блока из `R` операций; это тот же
//! подход, что в `tests/bench_measure_cache.c:63` (`SDL_GetPerformanceCounter`),
//! только без зависимости от SDL: из Rust-стенда SDL-экспорты ядра недоступны
//! (`forma_test_shared.dll` их не публикует), а `Instant` переносим.
//! Окно не поднимается: кадры считаются и на скрытом окне, гейт — явный `hide()`
//! (`forma_window.c:1035`), поэтому замеры идут без перехвата фокуса.
//!
//! Пороги в `assert` — страховка от порядка величины, а не приёмочные числа:
//! фактические значения печатаются и попадают в отчёт.

use forma::handle_count;
use forma::prelude::*;
use forma_sys as f;
use std::alloc::{GlobalAlloc, Layout, System};
use std::sync::atomic::{AtomicIsize, Ordering};
use std::time::Instant;

static LIVE: AtomicIsize = AtomicIsize::new(0);
static LIVE_BYTES: AtomicIsize = AtomicIsize::new(0);

struct Counting;

unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 {
        let p = unsafe { System.alloc(l) };
        if !p.is_null() {
            LIVE.fetch_add(1, Ordering::Relaxed);
            LIVE_BYTES.fetch_add(l.size() as isize, Ordering::Relaxed);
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

const FRAMES: usize = 4;

/// Дерево из `n` подписанных меток внутри контейнера: имена нужны, чтобы путь
/// `w.find_widget(name)` оставался проверяемым; живость дескриптора от имени больше
/// не зависит.
fn tree(n: usize) -> Tree {
    let mut root = FuiBox::new().name("bench_root").direction(FormaDirection::Vertical);
    for i in 0..n {
        root = root.add(FuiLabel::new().name(format!("bench_item_{i}")).text("row"));
    }
    Tree::new(root)
}

/// Окно с собранным деревом и несколькими кадрами (геометрия обязана существовать,
/// иначе `bounds()` будет возвращать нулевой прямоугольник и замер времени
/// перестанет соответствовать боевому пути).
fn window_with(n: usize) -> FormaWindow {
    let mut w = FormaWindowConfig {
        title: "forma-handle-cost".into(),
        width: 900,
        height: 700,
        ..Default::default()
    }
    .create()
    .expect("forma_window_create");
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let font = FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0).expect("font");
    assert!(w.set_font(&font).is_ok(), "forma_window_set_font");
    w.ui_build(tree(n)).expect("forma_ui_build");
    for _ in 0..FRAMES {
        w.invalidate();
        w.render();
        let _ = w.wait_event(1);
    }
    w
}

fn ns_per<B, F: FnMut() -> B>(iters: usize, mut body: F) -> f64 {
    // Прогрев: первая итерация платит за рост слойных таблиц и i-cache.
    for _ in 0..(iters / 10).max(3) {
        std::hint::black_box(body());
    }
    let t = Instant::now();
    for _ in 0..iters {
        std::hint::black_box(body());
    }
    t.elapsed().as_nanos() as f64 / iters as f64
}

/// Пункт 1: обращение к виджету — проверенный путь против unchecked-указателя.
#[test]
fn checked_access_costs_one_kernel_lookup() {
    const N: usize = 64;
    const R: usize = 40_000;
    let w = window_with(N);
    let hs = w.widgets();
    assert_eq!(hs.len(), N + 1, "ожидалось {N} меток + корень");

    // Проверяем, что дерево действительно в дереве: живость через ядро.
    for h in &hs {
        assert!(h.is_alive());
    }

    let checked = ns_per(R, || hs[R % hs.len()].get_bounds());
    // Тот же виджет, но указатель кэширован заранее — путь «сырой ручки».
    let raw = forma::raw::widget(&hs[R % hs.len()]).expect("resolve");
    let unchecked = ns_per(R, || unsafe {
        let mut r = f::FormaRect::default();
        f::forma_widget_get_bounds(raw as *const _, &mut r);
        r
    });
    println!(
        "[hcost] bounds(): проверенный путь {checked:.1} нс/вызов, unchecked-указатель {unchecked:.1} нс/вызов, отношение {:.1}x (N={N}, R={R})",
        checked / unchecked
    );
    assert!(checked > 0.0 && unchecked > 0.0, "таймер не разрешён");
    // Страховка от порядка величины: resolve — это чтение карты индексов дерева
    // плюс вход/выход из `FORMA_THREAD_REJECT`, поэтому он не может стоить меньше
    // самого вызова ядра, но и не обязан быть дороже 200x.
    assert!(checked / unchecked < 200.0, "проверка дескриптора деградировала: {:.0}x", checked / unchecked);
    println!("[hcost] абсолютная цена безопасности: {:.2} мкс на обращение", (checked - unchecked) / 1000.0);
}

/// Пункт 1b: зависит ли цена от размера дерева. `resolve()` — поиск по карте
/// индексов (`forma_idmap_get`), а не обход по имени, поэтому кривая обязана
/// быть плоской: рост дерева не должен менять цену обращения.
#[test]
fn checked_access_scales_with_tree_size() {
    const R: usize = 20_000;
    let mut first = 0.0;
    let mut prev = 0.0;
    let mut curve = Vec::new();
    for n in [1usize, 16, 64, 256] {
        let w = window_with(n);
        let hs = w.widgets();
        let last = hs.last().expect("дескриптор");
        let t = ns_per(R, || last.get_bounds());
        curve.push((n, t));
        println!("[hcost] N={n}: проверенный bounds() = {t:.1} нс (слойных записей {})", handle_count());
        assert!(t > 0.0);
        // Не строго монотонно (кэш, порядок обхода), поэтому только потолок роста.
        assert!(t < prev * 8.0 + 1000.0, "резкий скачок цены на N={n}: {t} против {prev}");
        if first == 0.0 {
            first = t;
        }
        prev = t;
        drop(w);
    }
    let (n0, t0) = curve[0];
    let (n1, t1) = curve[curve.len() - 1];
    println!(
        "[hcost] кривая живости: N={n0} -> {t0:.1} нс, N={n1} -> {t1:.1} нс (в {n1} раз больше узлов), отношение {:.2}x",
        t1 / t0
    );
    // Плоскость: 256-кратный рост дерева не должен дать и 3-кратного роста цены.
    assert!(t1 < t0 * 3.0 + 1000.0, "цена проверенного обращения растёт с размером дерева: {t0:.1} -> {t1:.1} нс");
}

/// Пункт 2+3: выдача дескриптора — время и память. В модели V3 выдача не пишет в
/// слой: проверка того, что 20 000 запросов оставляют нулевой прирост живых
/// аллокаций и нулевой прирост слойных записей.
#[test]
fn bind_cost_and_registry_memory() {
    const N: usize = 256;
    let w = window_with(N);
    let hs = w.widgets();
    let sample = hs[N / 2];
    let name = sample.get_name().expect("имя");
    let _ = forma::raw::widget(&sample).expect("resolve");
    drop(hs);

    let c0 = LIVE.load(Ordering::Relaxed);
    let b0 = LIVE_BYTES.load(Ordering::Relaxed);
    let h0 = handle_count();
    let t = ns_per(20_000, || {
        // Тот же путь, что у `root()`: имя -> виджет -> снимок идентификатора.
        let h = w.find_widget(name.to_str().unwrap()).expect("дескриптор");
        std::hint::black_box(h.get_id());
        h
    });
    let dc = LIVE.load(Ordering::Relaxed) - c0;
    let db = LIVE_BYTES.load(Ordering::Relaxed) - b0;
    let dh = handle_count() - h0;
    println!(
        "[hcost] выдача дескриптора = {t:.1} нс; записей слоя после 20k запросов: {dh} (аллокаций {dc:+}, байт {db:+})"
    );
    // Выдача больше не создаёт ничего: ни записи, ни живых аллокаций.
    assert_eq!(dh, 0, "выдача дескриптора заводит слойную запись: {dh}");
    assert_eq!(dc, 0, "выдача дескриптора оставила живые аллокации: {dc:+}");
    assert_eq!(db, 0, "выдача дескриптора оставила живые байты: {db:+}");

    // Память слоя на узел изолируется предельной величиной: состояние после
    // дерева из 129 узлов вычитается из состояния после дерева из 513 (одинаковая
    // форма, окна последовательно — одно корневое окно на процесс,
    // `forma.c:61-65`). Постоянные издержки окна в разность не входят.
    // Разложение по стадиям: отдельно конструктор описания (`tree(n)` без сборки)
    // и полная сборка (конструктор + материализация + выдача дескрипторов).
    drop(w);
    let snap_built = |n: usize| -> (isize, isize) {
        let t = tree(n);
        let s = (LIVE.load(Ordering::Relaxed), LIVE_BYTES.load(Ordering::Relaxed));
        drop(t);
        s
    };
    let (ca, ba) = snap_built(128);
    let (cb, bb) = snap_built(512);
    let dn = 384.0f64;
    let (builder_alloc, builder_bytes) = ((cb - ca) as f64 / dn, (bb - ba) as f64 / dn);

    let snap_live = |n: usize| -> (isize, isize, usize) {
        let w = window_with(n);
        let s = (LIVE.load(Ordering::Relaxed), LIVE_BYTES.load(Ordering::Relaxed), handle_count());
        drop(w);
        // После уничтожения окна слой пуст: `unreg_window` снимает все записи.
        assert_eq!(handle_count(), 0, "уничтожение окна оставило дескрипторы");
        s
    };
    let (c_a, b_a, h_a) = snap_live(128);
    let (c_b, b_b, h_b) = snap_live(512);
    assert_eq!((h_a, h_b), (0, 0), "слой записывает виджет без поведения: {h_a} -> {h_b}");
    let (full_alloc, full_bytes) = ((c_b - c_a) as f64 / dn, (b_b - b_a) as f64 / dn);
    println!(
        "[hcost] на узел: конструктор {builder_alloc:.2} аллокаций / {builder_bytes:.0} байт; полная сборка {full_alloc:.2} / {full_bytes:.0}; слой сверху {:+.2} / {:+.0}",
        full_alloc - builder_alloc,
        full_bytes - builder_bytes
    );
    // Страховки от смены порядка величины; фактические числа — в логе прогона.
    assert!(full_alloc <= 8.0, "слой стал тяжелее 8 аллокаций на узел: {full_alloc}");
    assert!(full_bytes <= 1024.0, "слой стал тяжелее 1 КиБ на узел: {full_bytes}");
    // Надбавка сборки над конструктором описания — это арена transient-данных и
    // временные строки имён; запись на каждый узел в неё больше не входит.
    assert!(
        full_alloc - builder_alloc <= 4.0,
        "сборка добавляет больше 4 аллокаций на узел: {:+.2}",
        full_alloc - builder_alloc
    );
    assert!(
        full_bytes - builder_bytes <= 512.0,
        "сборка добавляет больше 512 байт на узел: {:+.0}",
        full_bytes - builder_bytes
    );
}

/// Пункт 4: платит ли кадр за живые слойные записи.
///
/// Дерево в обеих ветках одно и то же (512 узлов) — отличается только
/// sparse-таблица слоя: во второй ветке на каждом виджете закреплён payload
/// подписки. Сравнивать деревья разного размера нельзя: там разница — работа
/// ядра по layout и отрисовке лишних узлов, а не цена слоя.
#[test]
fn frame_time_unaffected_by_layer_records() {
    const R: usize = 300;
    const N: usize = 512;
    let mut rows = Vec::new();
    let base = handle_count();
    for pin in [false, true] {
        let mut w = window_with(N);
        let mut subs = 0;
        if pin {
            // Запись в слое создаётся при подписке, а не при выдаче дескриптора.
            for h in w.widgets() {
                let id = h.on(FormaEventType::MouseDown, |_| {}).expect("forma_widget_on отказал");
                assert_ne!(id, 0, "forma_widget_on вернул нулевой идентификатор");
                subs += 1;
            }
        }
        let records = handle_count() - base;
        let t = Instant::now();
        for _ in 0..R {
            // Кадр без обращения к дескрипторам: traversal/отрисовка/swap идут
            // через тот же `render()`, что и в боевом цикле.
            w.render();
        }
        let per = t.elapsed().as_nanos() as f64 / R as f64;
        rows.push((records, per, subs));
        drop(w);
    }
    for (records, per, _) in &rows {
        println!("[hcost] кадр при {records} слойных записях (дерево {N}): {per:.0} нс");
    }
    let (a, b) = (rows[0].1, rows[1].1);
    let subs = rows[1].2;
    assert!(a > 0.0 && b > 0.0);
    assert_eq!(rows[0].0, 0, "без подписок слойных записей быть не должно");
    assert_eq!(rows[1].0, subs, "подписки не заполнили слой: {}/{}", rows[1].0, subs);
    // Страховка от смены порядка величины, а не приёмочный порог: payload'ы в
    // headless-кадрах не вызываются, поэтому на кадр они не влияют.
    assert!(b < a * 3.0 + 200_000.0,
        "кадр деградирует от слойных записей: {a:.0} -> {b:.0} нс");
    println!("VERDICT frame_time_unaffected_by_layer_records: PASS ({a:.0} → {b:.0} нс при \
              {subs} записях вместо 0)");
}
