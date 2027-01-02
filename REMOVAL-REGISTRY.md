# REMOVAL-REGISTRY — обязательный реестр переходных механизмов

Назначение: ни один переходный символ, введённый волной K1, не должен случайно остаться в
FormaGUI по завершении демонтажа Nuklear (и, соответственно, в 3.0). Документ — контракт
на снятие: строка реестра закрывается только физическим удалением или переводом в
постоянную форму с проверкой потребителей.

Правила ведения:

1. Каждый этап, добавляющий переходный символ или переходный канал данных, обязан дописать
   строку сюда же (имя, файл:строка, назначение, этап снятия). Переходный код без строки в
   реестре — незакрытая задача этапа.
2. Снятая строка не удаляется: она помечается `снято <дата> <коммит>` и переносится в §10
   «Контроль возвращения». Реестр растёт до завершения демонтажа Nuklear и только после
   него сокращается.
3. Проверка — §11 (grep-гейты). Пустой результат обязательной части = реестр закрыт.
4. Номера строк `src/includes/nuklear/nuklear.h` — по дереву после удаления мёртвой таблицы
   `nk_color_names` (22133 строки; для номеров ≥ 15226 это −5 от нумерации финального дерева
   K1). После коммита они проверяются `_work/stage3-k1/cites_check.py`.

## 0. Договорённость ведения (уточнения владельца 2027-01-02)

1. Демонтаж Nuklear и релиз FormaGUI 3.0 — **разные рубежи**. Пустой вывод §11 означает
   завершение демонтажа; требования к 3.0 формулируются отдельно и позже. Бывшие формулировки
   «в 3.0 …» заменены на «по завершении демонтажа …» и означают именно этот рубеж.
2. Колонка «этап снятия» нормализована: значение `K5→K6` (9 строк) заменено на `K5`,
   потому что K6 закрыт и больше не является будущим шагом снятия.
3. Объём K5 принят **полным**: носитель скоупа, группы и панельная геометрия, словарь
   флагов, зеркало подавления ввода, семейства таблиц значений и `nk_tree_*`, мост оверлеев
   (§1–§4, §6–§8).
4. CPU-половина K9 (платформенный readopt-каскад `src/platform/sdl3.c:998`) включается в K5
   при подтверждении архитектурной целесообразности; решение фиксируется в плане K5, а не
   принимается молча.
5. Снятие не допускается механическим переносом кода форка под другими именами: каждая
   переносимая подсистема получает собственную архитектуру FormaGUI без постоянных переходных
   адаптеров и без дублирования состояния. Строка реестра, закрытая переименованием,
   остаётся открытой.

## 1. Контракт форка — `nk_scope_*` (6 функций)

Временная форма кадрового контракта форка: Forma владеет носителем (`struct nk_window *`,
`calloc` на стороне Forma), форк больше не решает lifecycle. Снимается вместе со смертью
носителя и панельного механизма.

| Имя | Объявление / определение | Назначение | Этап снятия |
|---|---|---|---|
| `nk_scope_open` | `nuklear.h:1604` / `:17062` | Открывает скоуп на предоставленной записи; первый вызов инициализирует командный буфер, повтор в кадре отвергается | K5 |
| `nk_scope_close` | `:1610` / `:17105` | Парное закрытие: завершает панель, освобождает её, снимает `ctx->current` | K5 |
| `nk_scope_publish` | `:1618` / `:17124` | Переставляет запись в конец кадрового списка (порядок обхода = порядок отрисовки) | K5 |
| `nk_scope_unlink` | `:1619` / `:17168` | Снимает запись с кадрового списка и зеркало `ctx->active` | K5 |
| `nk_scope_set_read_only` | `:1626` / `:17151` | Механическая запись ROM-бита носителя по решению Forma | K5 |
| `nk_scope_set_active` | `:1627` / `:17162` | Механическое зеркало активной записи для шапки и нативных полос | K5 |

## 2. Слой скоупа — переходные функции `src/core/scope/forma_scope.c`

Заголовок файла (строки 12-16) объявляет слой переходным: «снимается в K3/K5 вместе с формой
записи». Публичного API (`FORMA_API`) среди них нет.

| Имя | Файл:строка | Назначение | Этап снятия |
|---|---|---|---|
| `forma_scope_nk_flags` (static) | `forma_scope.c:19-30` | Единственная точка перевода `FORMA_SCOPE_*` → `NK_WINDOW_*` | K5 (§3) |
| `forma_scope_zero_inset` (static) | `:38` | Признак обнуления нативных инсетов форка (`CHROME_SELF`) | K5 |
| `forma_scope_open` | `:45` | Канон кадра: `calloc` носителя → publish → ROM → active → `nk_scope_open` | K5 |
| `forma_scope_close` | `:115` | Парный `nk_scope_close`, снимает `window->scope_current`, рисует подложку | K5 |
| `forma_scope_dispose` | `:129` | Освобождение носителя: отказ для открытого скоупа, `nk_scope_unlink` + `free` | K5 |
| `forma_scope_carrier` (static) | `:143` | Носитель текущего скоупа окна | K3/K5 |
| `forma_scope_current` (static) | `:148` | «Кто сейчас открыт» из `window->scope_current` (замена `ctx->current`) | K5 |
| `forma_scope_canvas` | `:157` | Командный буфер скоупа (замена `nk_window_get_canvas`) | K2/K5 |
| `forma_scope_layout` | `:162` | Панель носителя для механики раскладки | K5 |
| `forma_scope_edit` | `:167` | Слот `nk_edit_state` носителя | K3 |
| `forma_scope_content_region` | `:172` | Видимый регион скоупа (замена четырёх `nk_window_get_content_region*`) | K5 |
| `forma_scope_region_is_bounds` | `:186` | Предикат «регион == bounds» | K5 |
| `forma_scope_draw_background` | `:194` | Подложка тела при `CHROME_SELF` вместо emit `nk_panel_begin` | K5 |
| `forma_scope_set_scroll` | `:228` | Запись нативных смещений (замена `nk_window_set_scroll`) | K5 |
| `forma_scope_scroll_y` | `:235` | Чтение смещения по Y | K5 |
| `forma_scope_set_input_enabled` | `:251` | Владелец значения + переходный канал зеркала (§4) | K5 |
| `forma_scope_set_editor_override` | `:263` | Временный ROM-оверрайд вокруг нативного `nk_edit_*` | K3 |
| `forma_scope_editor_override` | `:281` | Предикат активного оверрайда | K3 |

Постоянные по роли, переходные по типу (снимаются не удалением, а сменой носителя значения):
`forma_scope_is_open` (`:153`), `forma_scope_scrollable` (`:240`), `forma_scope_widgets_disabled`
(`:246`, `forma_scope.h:167`). Каждая обязана остаться в API Forma с той же семантикой; по завершении
dемонтажа они читают состояние Forma, а не поля форка.

## 3. Словарь флагов `FORMA_SCOPE_*`

- Объявление: `src/core/scope/forma_scope.h` (`FORMA_SCOPE_*`-enum);
- единственная точка конвертации: `forma_scope_nk_flags` (`forma_scope.c:19-30`);
- потребители флага `NK_WINDOW_ROM` на стороне форка: `nuklear.h:17151` (запись) и чтения
  ветки read-only.

Этап снятия: K5 — вместе с флаг-пространством форка. По завершении демонтажа не остаётся ни одного
`NK_WINDOW_*`-значения в production-коде вне `src/includes/`.

## 4. Переходное зеркало подавления ввода

| Звено | Адрес | Роль |
|---|---|---|
| поле носителя | `nuklear.h:4455` (`nk_bool widgets_disabled` в `struct nk_window`) | хранит решение |
| запись форком | `nuklear.h:17076`, `:18219`, `:18282` | сброс/установка при открытии и disable-парах |
| чтение гейтом ввода | `nuklear.h:21888`, `:21961` | `ctx->current->widgets_disabled ? 0 : &ctx->input` |
| канал Forma | `forma_scope.c:104`, `:260` | `carrier->widgets_disabled = scope->input_suppressed` |
| предикат Forma | `forma_scope.h:167` → потребитель `forma_widget.c:1808` | читает состояние скоупа, не поле |

Внешних обращений к полю нет: единственное совпадение имени — сцена VQLab
`scene_widgets_disabled` (`tests/vqlab/src/scene_forma.c:149`), это название пробы, поле
форка она не читает.

Этап снятия: K5 — канал `carrier->widgets_disabled`, решение остаётся на стороне Forma
(перехват клика по полосе уже работает через подавление активного скоупа).

## 5. ROM-оверрайд редактора

- `forma_scope_set_editor_override` (`forma_scope.c:263`) и `forma_scope_editor_override`
  (`:281`) — время жизни оверрайда = один вызов `nk_edit_*`;
- условие применения: `src/core/widgets/input/forma_input.c:260`
  (`focused || editor_mouse_visible`), запись бита — `nk_scope_set_read_only`
  (`nuklear.h:17151`);
- зафиксировано в `CHANGELOG.md` (секция K1) как исключение из кадрного ROM.

Этап снятия: K3 (пакет edit/ввода) вместе с отказом от нативного `nk_edit_*`-пути.

## 6. Семейство таблиц без механизма освобождения (K5, п.3 директивы)

Создатели живы, удалители сняты в K1 — асимметрия зафиксирована владельцем как предмет
отдельного исследования в K5.

| Элемент | Адрес | Статус |
|---|---|---|
| `struct nk_table` | `nuklear.h:4568`–`:4574` (член `union nk_page_data` — `:4577`) | тип жив |
| поле `win->tables` | `nuklear.h:4457` | присваивается на `:16368`, `:16379`, не обнуляется нигде |
| `nk_create_table` | `nuklear.h:4916` / `:16356` | вызывается только из `nk_add_value` (`:16390`) |
| `nk_push_table` | `nuklear.h:4917` / `:16365` | единственный вызов — из `nk_add_value` (`:16392`) |
| `nk_add_value` | `nuklear.h:4918` / `:16384` | потребители: `:17719`, `:17886` (обе — внутри `nk_tree_*`) и `:18044`, `:18045`, `:18052` (внутри `nk_group_begin_titled`) |
| `nk_find_value` | `nuklear.h:4919` / `:16400` | потребители: `:17717`, `:17884` (обе — внутри `nk_tree_*`) и `:18042`, `:18051` (внутри `nk_group_begin_titled`) |
| `nk_free_table` / `nk_remove_table` | сняты в K1 | освобождения на пер-носитель нет |
| освобождение памяти | `nk_pool_free` (`:16031`, внутри `nk_free`) | только контекстное, страницей пула |

Production-потребителей вне заголовка нет: `src/core/tree/forma_tree.c` не вызывает ни
`nk_tree_*`, ни `nk_add_value`/`nk_find_value` (0 вхождений), `src/` — 0 обращений к
`->tables`; Forma берёт смещения сама через `nk_group_scrolled_offset_begin`
(`src/core/widgets/forma_nuklear_internal.h:176`), а этот путь (`:17910`–`:17961`) к
значениям не обращается. Внешних контакта два:
`tests/test_oom_context.c:126-131,451,476` (обход и ручной релиз списков носителя в
OOM-харнесе) и `tests/test_style_stack_stress.c:77` — тот вызывает
`nk_group_begin_titled`, то есть держит живым и семейство значений.

Что именно снял K1 (база `8ab40c5`, номера HEAD): `nk_free_table` и `nk_remove_table`
обслуживали две точки — кадловую выдержку устаревших таблиц внутри `nk_clear`
(`nuklear.h:16515`, блок `:16558`–`:16567` по условию `it->seq != ctx->seq`) и полное
снятие списка внутри `nk_free_window` (`:17622`, цикл `:17633`–`:17639`). Вместе с ними
снять сам `win->tables` было нельзя: поле читают `:16367`, `:16375`, `:16376`,
`:16389`, `:16394`–`:16397`, `:16402`. Итог — создатели остались, сброса нет, и каждая
таблица живёт в `ctx->pool` до `nk_free`. Для production-пути Forma это безопасно
(носителей значений в production нет), для тестовых конфигураций — вопрос K5.

Приоритет по директиве владельца: **физическое удаление семейства** (типы + создатели +
обоих потребителя вместе с §7), а не восстановление legacy-механизма освобождения.
Проверить в K5: production-, standalone- и тестовые конфигурации, включая сборки с
`NK_`-дефайлами и OOM-харнессами.

## 7. Осиротевшее семейство `nk_tree_*` (K5)

| Элемент | Адрес |
|---|---|
| макросы | `nuklear.h:2269` (`nk_tree_push`), `:2288` (`nk_tree_push_id`), `:2381`/`:2382` (`nk_tree_element_push`/`_id`) |
| `nk_tree_push_hashed` | `:2310` / `:17748` |
| `nk_tree_pop` | `:2366` / `:17753` |
| `nk_tree_state_pop` | `:2379` / `:17729` |
| `nk_tree_element_push_hashed` | `:2383` / `:17895` |
| `nk_tree_element_pop` | `:2384` / `:17900` |

Единственный потребитель вне заголовка — `tests/test_oom_context.c:455,460,467,472`.
Прямой `add_test` для него не заведён, но это не выводит его из корпуса: тот же файл
собран как `audit_oom_ctx_{assert,release}` (`tests/CMakeLists.txt:582`,
`forma_add_audit_harness`) и запускается CTest-записью `oom_hardening`
(`tests/CMakeLists.txt:627`, `run_oom_tests.py`, 4 харнесса × 2 режима) — это и есть
строка «OOM ctx 48/48» в приёмке. Дерево Forma живёт в
`src/core/tree/forma_tree.c` и не использует форковый путь. Снятие этого семейства уносит
последних потребителей §6, кроме `nk_group_begin_titled` (правится в том же прогоне:
`tests/test_style_stack_stress.c:77` → `nk_group_scrolled_offset_begin` со
смещениями вызывающей стороны — тот же путь, что у production). Этап: K5 (совместно с
§6), вместе с состоянием `nk_tree_state_push`/`nk_tree_state_image_push`, снятыми в
стадии 2.

## 8. Мост оверлеев к контексту

`forma_overlay_nuklear` (static, `src/core/overlay/forma_overlay.c:35`) — нужен только чтобы
снять носитель с кадрового обхода при dispose. Этап снятия: K5 (вместе с `nk_scope_unlink`).

## 9. Изменённые формы при той же роли

Пятнадцать изменённых сигнатур (`_work/stage3-k1/K1-FUNCTION-REGISTRY.md` §6) держат тип
носителя (`struct nk_window *`, `struct nk_context *`) в местах, где после снятия слоя тип
становится Forma-сторонним. Список переснимается на этапе, который меняет носитель; по завершении
демонтажа ни одна публичная сигнатура не должна содержать `struct nk_*`, кроме случаев, где Nuklear
остаётся явным плагином.

## 10. Контроль возвращения (уже снято — не должно появиться снова)

- `nk_scope_activate` — промежуточная форма activation-примитива WP2d, роль приняли
  `nk_scope_set_active` + `nk_scope_set_read_only`;
- `forma_scope_canvas_compat` — переходный мост для 21 leaf-site виджета и четырёх харнесов
  на голом `nk_context`, снят вместе с `nk_begin`-путём;
- lifecycle-реестр и его сборщик мусора в `nk_clear`: `nk_begin`, `nk_begin_titled`, `nk_end`,
  `nk_popup_begin`, `nk_nonblock_begin`, `nk_combo_begin`, `nk_contextual_begin`,
  `nk_tooltip_begin`, `nk_menu_begin`, `nk_window_find`, `nk_window_get_panel`,
  `nk_window_set_scroll`, `nk_window_get_canvas`, `nk_window_get_content_region*`,
  `nk_window_is_hovered`, `nk_window_close`, `nk_free_table`, `nk_remove_table`,
  `nk_init_fixed`, `nk_layout_row_begin`/`_push`/`_end`, `nk_layout_row_template_*`,
  `nk_group_begin`, `nk_group_scrolled_begin`, `nk_tree_state_push`,
  `nk_tree_state_image_push`;
- константа `1e+30` как вендорное место UBSan-обращения (`nk_ifloorf`, `nuklear.h:5165`) —
  предсуществующая, вне контура K1 (`_work/stage3-k1/UBSAN-PREEXISTING.md`).

## 11. Механическая проверка (гейт закрытия демонтажа Nuklear)

Обязательная часть — пустой вывод по `src/`, `tests/`, `demos/`, `examples/`, `rust/`:

```
grep -rn "nk_scope_\(open\|close\|publish\|unlink\|set_read_only\|set_active\)" src tests demos examples rust
grep -rn "forma_scope_" src/core src/rendering src/platform tests demos examples rust
grep -rn "FORMA_SCOPE_\|NK_WINDOW_" src --include=*.c --include=*.h | grep -v src/includes
grep -rn "widgets_disabled" src tests | grep -v src/includes
grep -rn "nk_\(create_table\|push_table\|add_value\|find_value\|tree_\)" src tests demos examples rust | grep -v src/includes
grep -rn "nk_begin\|nk_end\|nk_window_get_canvas\|nk_window_find" src tests demos examples rust | grep -v src/includes
```

Исключения из гейта (обоснование указывать в комментарии у строки): доки форка внутри
`src/includes/nuklear/`, VQLab-харнесс `scene_widgets_disabled`
(`tests/vqlab/src/scene_forma.c:149`), эталонные слепки истории в `_work/`.

Порядок закрытия: §7+§6 одним шагом (K5), §1–§4, §8 — K5, §5 — K3, §9 — этап смены
носителя. Реестр считается закрытым, когда обязательная часть §11 пуста, §10 не нарушен, и
каждая строка §1–§8 помечена `снято`.
