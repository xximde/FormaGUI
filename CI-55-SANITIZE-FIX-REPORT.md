# CI run #55 (clang-asan-ubsan) — диагноз и фиксы

12 падений из 202, все воспроизведены в классах, фикс-сет применён и верифицирован локально.

## Класс A — прямые утечки SDL_GetWindows в тестах (6 тестов)

`SDL_GetWindows` возвращает malloc-массив, который обязан освобождать вызывающий
(vendor/SDL, SDL_video.c:2261). Тесты держали указатель без `SDL_free`.

| тест | места | фикс |
|---|---|---|
| test_core_floatwin_seam | main 154, 160 | SDL_free в обоих блоках |
| test_core_floatwin_group | helper sat_win_id (127), helper native_windows (183) | SDL_free внутри helper'ов — закрывает все 13 direct-утечек (12 вызовов native_windows + 1 sat_win_id) |
| test_core_floatwin_input | main 269, 349, 449, 488 | SDL_free после извлечения windowID |
| test_floatwin_visual | helper find_sdl_window (130) | SDL_free внутри helper'а — закрывает все 4 direct-утечки |
| test_platform_floatwin | main 235 | SDL_free после извлечения ida/idb |
| test_window_group_reentrancy | helper native_windows (94) | SDL_free внутри helper'а |

Ранние `return wins[i]`/обходы переписаны в found+break+free. Места
`(void)SDL_GetWindows(...)` тогда не тронуты. Их описание в этой правке было
неверным: `SDL_video.c:2261` выполняет `SDL_malloc((num_windows + 1) *
sizeof(*windows))` безусловно, до любых выходов, поэтому при нуле окон
возвращается **выделенный** массив из одного NULL-слота (8 байт), а NULL —
только при неинициализированном видео (`:2249`) или отказе аллокации (`:2262`).
LSan эти блоки не репортил не из-за отсутствия аллокации, а из-за
недетерминированной классификации (указатель оставался достижимым). Снято
заменой ниже.

## Класс B — indirect-утечки атласа спутников при отказном teardown (5 тестов)

`nk_sdl3_device_release_heap` (путь, когда make_current недоступен при destroy)
освобождал контекст/буферы/группу, но не heap-половину приватных атласных слотов
спутника: глифы (10752/41472), stb-фонт (368), конфиг (144), шрифт-структуру (88),
ttf-копии (41208 дефолт / 26376 sharetech). На CI (X11+llvmpipe) make_current на
destroy падает — слоты жили до конца процесса и репортились как indirect
(указатели удерживаются из nk_font).

Фикс: в `nk_sdl3_device_release_heap` перед `nk_free` —
`nk_font_atlas_clear(&dev->private_fonts[i])` для обоих слотов (только heap,
без GL-вызовов) + сброс `private_active_slot`/`private_staging_slot`. Тот же
инвариант, что уже реализован в `nk_sdl3_share_group_release_heap` (1084–1095).
GL-имена текстур умирают вместе с контекстом — как и для группового пути.

Закрывает: test_ui_floatwin (sat2), test_platform_group_unregister, test_platform_gfx03_degraded
(2 сета), test_platform_gfx26_detach, test_core_floatwin_group (сцена sQ).
Разброс «с ttf / без ttf» в отчётах — артефакт того, какая часть bake-цепочки
успела дожить; на фикс не влияет (atlas_clear освобождает всё).

## Класс C — test_nuklear_lay15_gate

Два `nk_init_default` без `nk_free`: пулы (2×9616 window-pool + 2×4096 буферы)
жили до конца процесса. Фикс: `nk_free` на всех shutdown-путях (замена
`nk_clear`); перед вторым проходом первого контекста сохранён `nk_clear` —
контекст переиспользуется без реинициализации (nk_free там сломал бы nk_begin).

## Класс D — vqlab_static_regression: skip в gcc-джобе vs fail в sanitize

> **Снят с действия (2026-12-07).** VQLab выведен из CI/CD целиком (локальный
> инструмент разработчика, `FORMA_BUILD_VQLAB=OFF` по умолчанию): в серверных
> джобах лаборатория не собирается и не запускается, поэтому само расхождение
> gcc/sanitize по этому сьюту больше не может возникнуть. SDL_free-фикс сцены
> `widgets_hover` остаётся в силе (локальные прогоны).

Сьют: 17 сцен, «0/17 PASS (16 NO-GOLDEN)» → 1 сцена RUN-FAIL (ненулевой exit
forma_vqlab; FAIL невозможен — golden-ов ci-llvmpipe в репо нет). RUN-FAIL —
сцена `widgets_hover`: `SDL_GetWindows` без `SDL_free` в scene_forma.c:841.
Под `ASAN_OPTIONS=detect_leaks=1` (унаследован forma_vqlab от джоба) LSan на
выходе даёт exit 23. В gcc-джобе санитайзеров нет — все 17 сцен NO-GOLDEN →
exit 2 → SKIP. Расхождение #54/#54 объяснено полностью, не флейк.

Флаг `FORMA_VQLAB_REQUIRE_GOLDENS` не задействован (в build.yml и
tests/CMakeLists.txt её нет; регресс-раннер флаг читает, CI не ставит).

Фикс: SDL_free в widgets_hover. Локальный прогон сцены: rc=0, BMP записан,
warp на кнопку отработал ([hover-debug] sdl mouse=(124.0,48.0)).

## Верификация (Windows Debug, MinGW, из корня репо)

11 затронутых тестов rc=0: test_nuklear_lay15_gate, test_platform_group_unregister,
test_platform_gfx03_degraded, test_platform_gfx26_detach, test_core_floatwin_seam,
test_core_floatwin_group, test_core_floatwin_input, test_floatwin_visual,
test_platform_floatwin, test_window_group_reentrancy, test_ui_floatwin.
forma_vqlab widgets_hover rc=0 (BMP 2979254 байт). Полные батареи не запускались.
Linux/CI-путь не верифицировался локально (нет X11/LLSan) — приёмка по прогону CI.

## Смежные дефекты (не чинил — вне объёма)

1. tests/vqlab/src/scene_dyn.c:36 `dyn_sdl_window` — ранний `return wins[i]`
   внутри цикла теряет массив. Поражает temporal-сьют под LSan; он исключён из
   sanitize-джоба (`--exclude-regex vqlab_temporal_regression`), CI не задевает.
2. tests/vqlab/src/capture.c:25 (vqlab_show_lab_windows) и :156 (vqlab_park_cursor,
   не-Win32 ветка) — утечка массива в VISIBLE-режиме (локальные прогоны только).
3. Тестовые свалки `(void)SDL_GetWindows(&count)` (seam 181/200, input 515,
   visual 217/369/630/674) — тогда названы «безопасными при count==0»; это
   неверно (см. исправление в классе A): массив при нуле окон тоже выделен,
   то есть это утечки по 8 байт. Хрупки и в другом смысле: если порядок
   teardown изменится, вырастают до полноразмерных.

> **Закрыто 2026-12-07 (CI run #62).** Пункты 1–3 устранены отдельно: все 32
> места `SDL_GetWindows` в 18 файлах тестов и лаборатории проинвентаризованы,
> массив освобождается на всех путях выхода (ранние `return`/`CHECK`), свалки
> `(void)` получают `SDL_free`; исходный комментарий «при нуле окон SDL
> возвращает NULL» ошибочен — аллокация происходит безусловно
> (`SDL_video.c:2261`). Инвариант «осталось 0 окон» уже проверялся соседним
> `CHECK(count == 0)`, так что новых требований не добавлено. CI-зависимость от
> VQLab снята (см. RELEASE-ACCEPTANCE-2.0.0), поэтому правки
> `tests/vqlab/src/*` живут только в локальной сборке. LSan на этом хосте не
> воспроизводится — приёмка по sanitize-джобе.

## Коммит (выполняет владелец; push не выполнялся)

```bash
git add src/includes/nuklear/nuklear_sdl3_gl3.h \
  tests/test_core_floatwin_seam.c tests/test_core_floatwin_group.c \
  tests/test_core_floatwin_input.c tests/test_floatwin_visual.c \
  tests/test_platform_floatwin.c tests/test_window_group_reentrancy.c \
  tests/test_nuklear_lay15_gate.c tests/vqlab/src/scene_forma.c
git commit -m "$(cat <<'EOF'
fix(sanitize): release_heap clears satellite atlas slots; free SDL_GetWindows arrays

Run #55 clang-asan-ubsan, 12 failures in 4 classes:
- nk_sdl3_device_release_heap: heap-only nk_font_atlas_clear of private
  satellite slots (same invariant as share_group_release_heap) closes
  indirect atlas leaks in group/ui_floatwin/group_unregister/gfx03/gfx26
- tests: SDL_free after SDL_GetWindows (seam/group/input/visual/
  platform_floatwin/reentrancy)
- test_nuklear_lay15_gate: nk_free on shutdown paths
- vqlab widgets_hover: SDL_free — the single RUN-FAIL scene of the static
  suite under detect_leaks=1 (explains gcc-skip vs sanitize-fail)
EOF
)"
```
