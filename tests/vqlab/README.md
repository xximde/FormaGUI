# Visual Quality Lab (локальный инструмент разработчика)

Лаборатория визуальных регрессионных проверок FormaGUI (P0 §5/§6). Каждая
сцена исполняется против **реального production-кода** — статической копии
`FORMA_LIBRARY_SOURCES_ABS` (`forma_test_instrumented`, см.
tests/CMakeLists.txt); экспериментальные реализации из research-дерева
не используются.

## Статус: только локальная машина разработки

VQLab собирается и запускается исключительно на компьютере разработки по
инициативе разработчика. Он **не является** частью CI/CD, релизного процесса,
SDK или обязательного набора автоматизированных проверок: ни один серверный
пайплайн о нём не знает и не зависит от его состояния — наличия эталонов,
результатов сравнений и работоспособности.

Технически это закреплено сборкой:

- `FORMA_BUILD_VQLAB` — `OFF` по умолчанию (`CMakeLists.txt`);
- включают её только локальные `windows-*` configure-пресеты
  (`CMakePresets.json`); в `linux-*` пресетах опция не задана, а
  пайплайны GitHub Actions (`.github/workflows/build.yml`) переопределяют
  её на `OFF` во всех Windows-конфигурациях — поэтому в CI лаборатория не
  конфигурируется, не собирается и не регистрирует тесты в CTest;
- golden-сеты в git не попадают (`tests/vqlab/golden/` в `.gitignore`),
  исключений нет;
- релизный шлюз и CI-переменные (`FORMA_VQLAB_REQUIRE_GOLDENS`,
  `FORMA_VQLAB_ENV_TAG`), джоб seeding/rebaseline и перенос эталонов через
  логи удалены: визуальная верификация — добровольная локальная процедура,
  сет выбирается флагом `--env-tag` или файлом `tests/vqlab/tools/env-tag.txt`.

Локальный прогон на Linux:
`cmake --preset linux-debug -DFORMA_BUILD_VQLAB=ON`.

## Запуск

```sh
cmake --preset windows-debug && cmake --build --preset windows-debug
# конфигурации windows-* собирают tests/vqlab/forma_vqlab
# сцена (артефакт = BMP-захват / CSV / манифест):
build/windows-debug/tests/vqlab/forma_vqlab.exe --scene raw_rects --out out.bmp --font-dir fonts
# регресс-сьют (инициализация эталонов + самопроверка детерминизма):
python tests/vqlab/tools/regress.py init static --exe build/windows-debug/tests/vqlab/forma_vqlab.exe --env-tag <gpu-driver-scale>
python tests/vqlab/tools/regress.py run   static --exe ... --env-tag ...
python tests/vqlab/tools/regress.py selftest    # детектор: флип одного пикселя
```

`init` — единственная операция, записывающая эталоны (она же пересъёмка);
`run` пишет исключительно в `results/`. Пересъёмка выполняется по явной
инициативе разработчика и не вызывается автоматически. Регистрация
сьютов в CTest (`ctest --preset windows-debug -R vqlab`) использует только
`run`: при отсутствии эталонов сьют даёт NO-GOLDEN → SKIP (код 2), а не
падение.

Python-раннер — чистый stdlib (без numpy/PIL).

## Скрытые окна

Тестовая сборка (`forma_test_instrumented`, `forma_test_instrumented_oom`,
`forma_test_shared`, measure-cache-библиотеки) компилируется с
`FORMA_TEST_WINDOWS_HIDDEN`: все окна — и лаборатории, и whitebox/blackbox
тестов, и бенчмарков — создаются сразу скрытыми (`SDL_WINDOW_HIDDEN` в
production-пути создания, макрос задаёт только тестовая сборка). Автоматические
прогоны не всплывают, не крадут фокус и не двигают курсор; рендер и GL-захват
скрытого окна бит-в-бит совпадают с видимым. Ручной видимый режим:
`VQLAB_VISIBLE=1` показывает окна после создания (`vqlab_show_lab_windows`);
скрытие после создания не используется никогда.

## Сцены

| Сьют | Сцены | Артефакт | Сравнение |
|---|---|---|---|
| static | raw_rects/raw_rounded/raw_circles/raw_curves/raw_text, widgets_grid/widgets_disabled/widgets_hover, text_sweep/text_fractional, effects_backdrop/effects_nested, scroll, images | BMP | побитово |
| props | box_props | PROPS-строки (аналитические инварианты рёбер/швов) | atol 0.5 |
| metrics | raw_metrics | CSV (метрики глифов 0x20–0x7E, 0x400–0x45F) | побайтово |
| geometry | layout_probe | PROBE-строки (границы виджетов, float) | atol 1e-3 |
| temporal | dyn_popups/dyn_recycler/dyn_states/dyn_font/dyn_tree/dyn_resize/dyn_move/dyn_overlap/dyn_screen | манифест FRAME-hash | хэш-последовательность |
| prof | prof_small … prof_rebuild | манифест CPU/RAM/VRAM/alloc | ручной A/B (в CTest не участвует) |

`widgets_hover` — живая мышь (Windows warp); в CTest-вызов сьюта не
входит, годен только для ручных локальных прогонов.

## Уровни инвариантов (§6)

1. **GPU-специфичные побитовые эталоны** (static, metrics, temporal) —
   привязаны к env-tag (GPU/драйвер/масштаб), золотые артефакты
   `tests/vqlab/golden/<env-tag>/<suite>/` (в git не попадают). Хост без
   эталонов получает NO-GOLDEN → ctest SKIP (код 2), а не FAIL.
2. **Портируемые числовые/геометрические инварианты** (geometry =
   CPU-side layout math, metrics = CPU-side glyph metrics) — работают на
   любом рендере, включая программный llvmpipe.
3. **Временные инварианты** (temporal) — самосогласованность
   последовательности хэшей кадров (init-прогон = запись + повтор).

Все три уровня исполняет только машина разработки. Серверные пайплайны не
выполняют ни одного из них: визуальная верификация вынесена из CI/CD и
релизного процесса целиком, и это задокументированное решение, а не скрытое
ограничение.

## Захват кадров

Только GL-readback (`capture.c`): pre-swap `glReadPixels` для raw-сцен,
post-swap readback контекста FormaGUI для forma/dyn-сцен. GL_READ_FRAMEBUFFER/
GL_READ_BUFFER сохраняются и восстанавливаются; GL_PACK_ALIGNMENT=1.
DWM/PrintWindow/композитор в тестировании не участвуют.

## Покрытие относительно research-лаборатории (25 сцен)

Перенесены 23 (P2 добавил raw_thin_lines/raw_fractional_grid/raw_nested_clip):
16 static + raw_metrics + layout_probe + 9 temporal
(dyn_popups/dyn_recycler/dyn_states/dyn_font/dyn_tree/dyn_resize/
dyn_move/dyn_overlap/dyn_screen) + 8 prof-сцен. Исключения (каждое — по
причине, §5): `exp_alpha` — требует lab-only `nk_sdl3_set_global_alpha`;
`exp_analytic`/`exp_analytic_snap` — экспериментальные алгоритмы,
запрещены в production (§11); `hidpi_*` — требуют lab-only
`nk_sdl3_render_fbo`. Тематическое покрытие тонких линий/дробных
координат усилено в P2 новыми raw-сценами (тонкие линии 1/1.5/2/3 px,
дробная сетка, вложенный scissor).

## Ограничения

- GPU-время и счётчики draw calls/вершин на кадр недоступны через
  production API (labfork-инструментация запрещена §1) — perf-сьют
  ограничен CPU-процентилями, RAM/VRAM и счётчиками аллокаций.
- Битовая точность статических эталонов валидна только на одной
  GPU-класс-машине; сравнение между env-tag'ами не выполняется.
