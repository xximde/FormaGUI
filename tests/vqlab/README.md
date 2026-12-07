# Visual Quality Lab (production)

Лаборатория визуальных регрессионных проверок FormaGUI (P0 §5/§6). Каждая
сцена исполняется против **реального production-кода** — статической копии
`FORMA_LIBRARY_SOURCES_ABS` (`forma_test_instrumented`, см.
tests/CMakeLists.txt); экспериментальные реализации из research-дерева
не используются.

## Запуск

```sh
cmake --preset windows-debug && cmake --build --preset windows-debug
# все конфигурации собирают tests/forma_vqlab
# сцена (артефакт = BMP-захват / CSV / манифест):
build/windows-debug/tests/vqlab/forma_vqlab.exe --scene raw_rects --out out.bmp --font-dir fonts
# окружение растеризации (пинится в MANIFEST.json, см. ниже):
build/windows-debug/tests/vqlab/forma_vqlab.exe --scene info --out out.bmp --font-dir fonts
# регресс-сьют:
python tests/vqlab/tools/regress.py run   static --exe ... --env-tag ...
python tests/vqlab/tools/regress.py init  static --exe ... --env-tag <gpu-driver-scale>   # только явный rebaseline
python tests/vqlab/tools/regress.py selftest    # детектор: флип одного пикселя
python tests/vqlab/tools/regress.py selfcheck   # кодек+шлюз: 47 проверок, GL не нужен
```

`init` (он же `--force`) — единственная операция, записывающая эталоны; `run`
пишет исключительно в `results/`. Per-suite команды зарегистрированы в CTest
(включая `vqlab_golden_codec` = `selfcheck`).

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
| metrics | raw_metrics | CSV (метрики глифов 0x20–0x7E, 0x400–0x45F) | побайтово |
| geometry | layout_probe | PROBE-строки (границы виджетов, float) | atol 1e-3 |
| temporal | dyn_popups/dyn_recycler/dyn_states/dyn_font/dyn_tree/dyn_resize/dyn_move/dyn_overlap/dyn_screen | манифест FRAME-hash | хэш-последовательность |
| prof | prof_small … prof_rebuild | манифест CPU/RAM/VRAM/alloc | ручной A/B (в CTest не участвует) |

`widgets_hover` — живая мышь (Windows warp); в CTest-вызов сьюта не
входит, годен только для ручных локальных прогонов.

## Уровни инвариантов (§6)

1. **GPU-специфичные побитовые эталоны** (static, metrics, temporal) —
   привязаны к env-tag (GPU/драйвер/масштаб), золотые артефакты
   `tests/vqlab/golden/<env-tag>/<suite>/`. Хост без эталонов получает
   NO-GOLDEN → ctest SKIP (код 2), а не FAIL.
2. **Портируемые числовые/геометрические инварианты** (geometry =
   CPU-side layout math, metrics = CPU-side glyph metrics) — работают на
   любом рендере, включая llvmpipe CI.
3. **Временные инварианты** (temporal) — самосогласованность
   последовательности хэшей кадров (init-прогон = запись + повтор).

Локальные наборы (win-*) в git не попадают (`tests/vqlab/golden/*` в
.gitignore). Исключение — закоммиченный сет `ci-llvmpipe` (Xvfb + llvmpipe
контейнера CI): он делает уровень 1 исполняемым в релизном пайплайне
(`FORMA_VQLAB_REQUIRE_GOLDENS=1` в `.woodpecker/release.yml` — отсутствие или
неполнота сета = падение, а не тихий SKIP).

## Хранение эталонов: gzip + MANIFEST.json

BMP-эталоны лежат в `<scene>.golden` как **детерминированный gzip**
(`gzip.compress(..., compresslevel=9, mtime=0)`, без FNAME): те же пиксели →
те же байты, никакой зависимости от времени генерации и имени файла.
52,4 МБ сырых static-захватов → ~350 КБ. Прочие виды артефактов (props,
metrics, geometry, temporal-манифесты) — без сжатия. Legacy-набор без
`MANIFEST.json` читается как раньше (raw-байты), кодер определяется по
magic `1f 8b`.

`MANIFEST.json` (schema 1) на каждый env-tag хранит:
- `env` — **замеренное** окружение растеризации (`--scene info`: gl_vendor,
  gl_renderer, gl_version, glsl_version, video_driver, content_scale,
  ui_scale, capture-формат + machine/os из Python), а не заявленное;
- `suites.<suite>.scenes.<scene>` — `file`, `encoding`, `raw_bytes`,
  `raw_sha256` (семантика: пиксели), `file_bytes`, `file_sha256` (перенос:
  хранимые байты). Временные метки в манифесте отсутствуют намеренно.

Правила проверки (`regress.py run`):

| Ситуация | Обычный прогон | Под `FORMA_VQLAB_REQUIRE_GOLDENS=1` |
|---|---|---|
| файл из манифеста отсутствует / обрезан / байты не совпали / декод не совпал / посторонний `.golden` | exit 1 + `ERROR golden set` | exit 1 |
| нет `MANIFEST.json` | сравнение как раньше (legacy) | exit 1 |
| окружение расходится с записанным | **SKIP, exit 2** (не сравнение) | exit 1 |
| эталонов нет вовсе | NO-GOLDEN → SKIP, exit 2 | exit 1 |
| `run` что-то записал в `golden/` | exit 1 (сверка хэшей до/после) | exit 1 |

Расхождение окружения никогда не трактуется как «пиксели не совпали» и никогда
не сравнивается вслепую: набор проверяется только внутри того окружения, в
котором снят. Пересъёмка = явный `init --force` (или джоб `vqlab_rebaseline`),
плюс ручной просмотр diff'а.

Для `ci-llvmpipe` окружение = `debian:trixie` + версия Mesa/LLVM (попадают в
манифест через `gl_version`/`gl_renderer`/`os_release`/`machine`). Обновление
образа или Mesa меняет программную растеризацию: обычные джобы получают SKIP,
релизный — ошибку, и набор нужно переснять джобом. Это ожидаемая процедура, а
не тихий дрейф.

## Перенос CI-набора без секретов

CI-агенты не имеют publish-credentials, поэтому `vqlab_rebaseline` печатает
сет в собственный лог детерминированным `tar.gz`-архивом, base64-блоком
(`tools/golden_import.py pack --emit`): digest объявлен трижды, у каждого
чанка свой sha256, порядок и полнота чанков сверяются. Мейнтейнер:

```sh
python tests/vqlab/tools/golden_import.py import --log job.log --tag ci-llvmpipe \
    --expect-sha256 <SHA из лога>
```

Распаковка отказывается писать наружу цели (абсолютные пути, `..`, драйв-буквы,
симлинки, hardlinks, device-ноды), ограничивает размеры и не перезаписывает
существующий набор без `--force`; после распаковки каждый файл сверяется с
манифестом.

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
- Битовая точность статических эталонов валидна только внутри одного
  окружения растеризации; сравнение между env-tag'ами не выполняется
  (расхождение окружения = SKIP/ошибка, а не FAIL). Набор `ci-llvmpipe`
  годен только для контейнера CI (Xvfb + llvmpipe), локальные наборы —
  только для своей GPU.
