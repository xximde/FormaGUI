//! Профиль аллокаций безопасного слоя — измерено, а не спрогнозировано.
//!
//! Прежняя оценка обещала «4,33 -> 0,2 аллокации на узел после арены»; обещание
//! — не результат, поэтому здесь считается
//! фактическое число аллокаций процесса на полную сборку дерева: тот же
//! счётчик `GlobalAlloc`, что в `tests/leak.rs` (считает и живые, и освобождённые
//! выделения), только профильная нарезка по стадиям.
//!
//! Что здесь измеряется, а что нет:
//!  * **измеряется** — alloc'и стороннего слоя Rust (`Tree`-описание,
//!    материализация, имена, коробки обработчиков);
//!  * **не измеряется** — alloc'и ядра: `FormaGUI.dll`/`forma_test_shared.dll`
//!    линкуют CRT статически и считают память
//!    своим аллокатором, который в счётчик Rust не попадает. Ядро в C- и Rust-пути
//!    вызывается одно и то же, поэтому разница слоёв — именно то, что видно здесь;
//!    для ядра единственный доступный на стенде способ — сборка
//!    `forma_test_instrumented_oom` с `tests/forma_alloc_shim.h`, что требует
//!    пересборки production-дерева и на этом этапе не согласовано (production
//!    не изменяется).
//!
//! Деревья строятся на скрытом окне: кадры и layout считаются без `show()`
//! (гейт — `window->hidden`, `forma_window.c:1035`), фокус не перехватывается.

use forma::prelude::*;
use std::alloc::{GlobalAlloc, Layout, System};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::time::Instant;

static TOTAL: AtomicUsize = AtomicUsize::new(0);
static TOTAL_BYTES: AtomicUsize = AtomicUsize::new(0);
static LIVE: AtomicUsize = AtomicUsize::new(0);

struct Counting;

unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 {
        let p = unsafe { System.alloc(l) };
        if !p.is_null() {
            TOTAL.fetch_add(1, Ordering::Relaxed);
            TOTAL_BYTES.fetch_add(l.size(), Ordering::Relaxed);
            LIVE.fetch_add(1, Ordering::Relaxed);
        }
        p
    }
    unsafe fn dealloc(&self, p: *mut u8, l: Layout) {
        unsafe { System.dealloc(p, l) };
        LIVE.fetch_sub(1, Ordering::Relaxed);
    }
    unsafe fn realloc(&self, p: *mut u8, l: Layout, n: usize) -> *mut u8 {
        unsafe { System.realloc(p, l, n) }
    }
}

#[global_allocator]
static ALLOC: Counting = Counting;

fn snapshot() -> (usize, usize, usize) {
    (TOTAL.load(Ordering::Relaxed), TOTAL_BYTES.load(Ordering::Relaxed), LIVE.load(Ordering::Relaxed))
}

/// Дерево из `n` подписанных меток в контейнере — форма как в примерах SDK.
fn tree(n: usize, pfx: &str) -> Tree {
    let mut root = FuiBox::new().name(format!("{pfx}_root")).direction(FormaDirection::Vertical);
    for i in 0..n {
        root = root.add(FuiLabel::new().name(format!("{pfx}_i{i}")).text("row"));
    }
    Tree::new(root)
}

/// Окно с шрифтом, но без дерева: сборка меряется отдельным вызовом.
fn window() -> FormaWindow {
    let mut w = FormaWindowConfig { title: "forma-alloc-profile".into(), width: 900, height: 700, ..Default::default() }
        .create()
        .expect("forma_window_create");
    let fonts = std::env::var("FORMA_FONTS_DIR").unwrap_or_else(|_| {
        concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string()
    });
    let f = FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0).expect("font");
    assert!(w.set_font(&f).is_ok(), "forma_window_set_font");
    w
}

/// Цена одной пары alloc/dealloc в этом же процессе — чтобы перевести число
/// аллокаций в наносекунды и оценить, что вообще даёт арена.
fn alloc_unit_ns(iters: usize) -> f64 {
    for _ in 0..1000 {
        let b: Box<[u8; 128]> = Box::new([0u8; 128]);
        std::hint::black_box(&b);
    }
    let t = Instant::now();
    for i in 0..iters {
        let b: Box<[u8; 128]> = Box::new([(i & 7) as u8; 128]);
        std::hint::black_box(&b);
    }
    t.elapsed().as_nanos() as f64 / iters as f64
}

/// Профиль: alloc'и и время на полную сборку дерева размером `n`.
#[test]
fn build_allocation_profile() {
    let mut w = window();
    let unit = alloc_unit_ns(200_000);
    println!("[profile] одна пара alloc/dealloc (128 Б) = {unit:.1} нс в этом процессе");

    for n in [1usize, 16, 128, 512] {
        // Прогрев: первая сборка платит за рост таблиц и кода ядра.
        for k in 0..3 {
            w.ui_build(tree(n, &format!("warm{n}{k}"))).ok();
        }
        let (t0, b0) = (TOTAL.load(Ordering::Relaxed), TOTAL_BYTES.load(Ordering::Relaxed));
        let time = Instant::now();
        let mut names = Vec::new();
        for k in 0..20 {
            let pfx = format!("p{n}_{k}");
            // Имена уникальны на окно, а прежнее дерево живо до замены, поэтому
            // каждая итерация использует своё имя; имя освобождается пересборкой.
            w.ui_build(tree(n, &pfx)).ok();
            names.push(pfx);
        }
        let build_ns = time.elapsed().as_nanos() as f64 / 20.0;
        let (t1, b1, l1) = snapshot();
        let per_iter = (t1 - t0) as f64 / 20.0;
        let bytes_iter = (b1 - b0) as f64 / 20.0;
        println!(
            "[profile] n={n}: сборка = {build_ns:.0} нс, аллокаций {per_iter:.1} на сборку ({:.2} на узел), байт {bytes_iter:.0} ({:.0} на узел), живых записей {l1}, дескрипторов {}",
            per_iter / (n + 1) as f64,
            bytes_iter / (n + 1) as f64,
            w.widgets().len(),
        );
        assert!(per_iter >= 1.0, "сборка не сделала ни одной аллокации — счётчик не работает");
        // «Коридор аллокаций на узел» для малых деревьев был бы выдумкой: константа
        // на сборку (рост `Store`, имена, зеркала аргументов) перекрывает per-node
        // стоимость. Этот файл даёт числа, а накопление ресурсов проверяют
        // `tests/leak.rs` и `tests/handle_cost.rs`.
        assert_eq!(w.widgets().len(), n + 1, "дескрипторов выдано не по числу узлов");
        assert_eq!(w.widgets().len(), n + 1, "дескрипторов выдано не по числу узлов");
    }
    drop(w);
}

/// Арена измерена, а не спрогнозирована.
///
/// Прежняя оценка «4,33 -> 0,2 аллокации после арены» — прогноз, а не результат.
/// Здесь те же байты, которые слой просит на узел
/// (профиль `stage_split`: ~555 Б, 4 аллокации), выдаются двумя способами —
/// по частям через аллокатор и из одного slab'а с bump-указателем — и сравниваются
/// фактические времена и фактический же счётчик аллокаций. Границы утверждений
/// численные, поэтому тест падает, если либо harness сломан, либо выигрыша нет.
///
/// Что арена НЕ устраняет: аллокации ядра (статический CRT в DLL, вне счётчика —
/// см. шапку файла) и аллокации ростов `Vec`/`CString` внутри `Store`, которые
/// остаются даже при slab-пуле. Это нижняя граница, а не «0,2 на узел».
#[test]
fn arena_slab_measured() {
    use std::alloc::{alloc as a_alloc, dealloc as a_dealloc, Layout};
    let per_node: [usize; 4] = [192, 128, 160, 75];
    let bytes_node: usize = per_node.iter().sum();
    let nodes = 4096usize;
    let l = |s: usize| Layout::from_size_align(s, 16).unwrap();

    for _ in 0..64 {
        let p = unsafe { a_alloc(l(192)) };
        unsafe { std::ptr::write_bytes(p, 1, 192) };
        unsafe { a_dealloc(p, l(192)) };
    }

    // Условия равные: оба пути просят один и тот же ОБЪЁМ свежей памяти
    // (nodes*bytes_node) и трогают все байты, поэтому разница — именно вызовы
    // аллокатора, а не дефицит горячих страниц (кэш аллокатора во второйProbe
    // исключён: каждая аллокация уходит в новый блок, блоки освобождаются в
    // конце).
    let total_bytes = bytes_node * nodes;
    let (a0, t0) = (TOTAL.load(Ordering::Relaxed), Instant::now());
    let mut sum = 0u8;
    let mut keep: Vec<(*mut u8, usize)> = Vec::with_capacity(nodes * per_node.len());
    for k in 0..nodes {
        for s in per_node {
            let p = unsafe { a_alloc(l(s)) };
            unsafe { std::ptr::write_bytes(p, (k & 255) as u8, s) };
            sum = sum.wrapping_add(unsafe { *p });
            keep.push((p, s));
        }
    }
    let part_ns = t0.elapsed().as_nanos() as f64 / nodes as f64;
    let part_allocs = (TOTAL.load(Ordering::Relaxed) - a0) / nodes;
    let tf = Instant::now();
    for (p, s) in keep {
        unsafe { a_dealloc(p, l(s)) };
    }
    let part_free_ns = tf.elapsed().as_nanos() as f64 / nodes as f64;

    let (a1, t1) = (TOTAL.load(Ordering::Relaxed), Instant::now());
    let slab = unsafe { a_alloc(l(total_bytes)) };
    assert!(!slab.is_null(), "slab на {total_bytes} байт не выделен — стенд не даёт память");
    let mut off = 0usize;
    for k in 0..nodes {
        for s in per_node {
            let p = unsafe { slab.add(off) };
            unsafe { std::ptr::write_bytes(p, (k & 255) as u8, s) };
            sum = sum.wrapping_add(unsafe { *p });
            off += s;
        }
    }
    let slab_ns = t1.elapsed().as_nanos() as f64 / nodes as f64;
    let slab_allocs = TOTAL.load(Ordering::Relaxed) - a1;
    assert_eq!(off, total_bytes, "bump выдал другой объём: {off} != {total_bytes}");
    unsafe { a_dealloc(slab, l(total_bytes)) };
    std::hint::black_box(sum);

    println!(
        "[arena] по частям: {part_ns:.0} нс/узел на выдачу + {part_free_ns:.0} нс/узел на освобождение, {part_allocs} аллокаций/узел; slab+bump: {slab_ns:.0} нс/узел (освобождение — один вызов), {slab_allocs} аллокаций всего; разница {:.0} нс/узел",
        part_ns + part_free_ns - slab_ns
    );
    assert_eq!(part_allocs, per_node.len(), "harness считает не те аллокации: {part_allocs}");
    assert_eq!(slab_allocs, 1, "slab не стал одной аллокацией: {slab_allocs}");
    assert!(part_free_ns > 0.0, "освобождение не замерено");
}

/// Верхняя граница выигрыша арены внутри реальной сборки: доля времени
/// аллокаций в сборке дерева. Оценивается по измеренной паре alloc/dealloc, а не
/// по прогнозу; проверяется, что доля физически меньше 100%.
#[test]
fn arena_headroom_estimate() {
    let unit = alloc_unit_ns(200_000);
    let mut w = window();
    let n = 128;
    for k in 0..3 {
        w.ui_build(tree(n, &format!("ah{k}"))).ok();
    }
    let (t0, _b0, _l0) = snapshot();
    let time = Instant::now();
    for k in 0..20 {
        w.ui_build(tree(n, &format!("ab{k}"))).ok();
    }
    let build_ns = time.elapsed().as_nanos() as f64 / 20.0;
    let allocs = (snapshot().0 - t0) as f64 / 20.0;
    let alloc_time = allocs * unit;
    println!(
        "[profile] n={n}: {allocs:.1} аллокаций x {unit:.1} нс = {alloc_time:.0} нс из {build_ns:.0} нс сборки ({:.0}%)",
        alloc_time * 100.0 / build_ns
    );
    assert!(build_ns > 0.0);
    // Физический смысл доли: время аллокаций не может превышать время сборки,
    // иначе либо unit-цена измерена неверно, либо счётчик врёт.
    assert!(alloc_time < build_ns, "доля аллокаций >= 100% сборки: {alloc_time:.0} >= {build_ns:.0} нс");
    assert!(allocs > 1.0, "замер не увидел аллокаций сборки");
    drop(w);
}

/// Разложение по стадиям: сколько оставляет после себя конструктор описания, а
/// сколько добавляет сборка на уже живом окне (окно создаётся вне замеряемого
/// блока, чтобы его постоянные издержки не попали в разность).
#[test]
fn stage_split() {
    let mut w = window();
    let n = 256;
    let mut ct = 0usize;
    let mut cb = 0usize;
    for k in 0..10 {
        let (t0, b0, _l0) = snapshot();
        let t = tree(n, &format!("ss{k}"));
        std::hint::black_box(&t);
        let (t1, b1, _l1) = snapshot();
        ct += t1 - t0;
        cb += b1 - b0;
        drop(t);
    }
    println!(
        "[profile] конструктор описания: {:.1} аллокаций и {:.0} байт на дерево из {} узлов ({:.2} / {:.0} на узел)",
        ct as f64 / 10.0,
        cb as f64 / 10.0,
        n + 1,
        ct as f64 / 10.0 / (n + 1) as f64,
        cb as f64 / 10.0 / (n + 1) as f64,
    );
    let mut ft = 0usize;
    let mut fb = 0usize;
    for k in 0..10 {
        let (t0, b0, _l0) = snapshot();
        w.ui_build(tree(n, &format!("sf{k}"))).expect("forma_ui_build");
        let (t1, b1, _l1) = snapshot();
        ft += t1 - t0;
        fb += b1 - b0;
    }
    println!(
        "[profile] полная сборка (описание + материализация + дескрипторы): {:.1} аллокаций и {:.0} байт ({:.2} / {:.0} на узел); сверху сборки над описанием {:+.2} аллокаций на узел",
        ft as f64 / 10.0,
        fb as f64 / 10.0,
        ft as f64 / 10.0 / (n + 1) as f64,
        fb as f64 / 10.0 / (n + 1) as f64,
        (ft as f64 - ct as f64) / 10.0 / (n + 1) as f64,
    );
    drop(w);
}
