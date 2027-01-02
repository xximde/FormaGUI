# Соответствие C API

Соответствие измеряется механически, одной командой:

```bash
python rust/tools/gates.py          # → build/rust-gates/GATES.log
```

Порядок шагов фиксирован (`sysgen → abigen → safegen → cfgmatrix → safe-map → coverage →
pub-surface → check-deps → doc-refs → abi-probe → abi-dump → abi-diff → conform →
regen-*`): `cfgmatrix` строит план матрицы свойств по `gen_cfg.rs`, `coverage.py` читает
карту `SAFE-MAP.txt`, `conform.py` — оба дампа значений; в обратном порядке отчёт мерил бы
прошлое состояние (`rust/tools/gates.py:248-256`).

## Что показывает прогон

Числа сняты на HEAD ядра `1cc44ee` с незакоммиченными изменениями блоков A–C (см. ниже),
gcc 16.2.0, rustc 1.100.1, Windows x64.

| Гейт | Артефакт | Значение | Что подтверждает |
|---|---|---|---|
| sysgen/abigen | `steps/sysgen.txt` | structs=147, fns=271, defs=96, types=123, enums=32, todo=0 | зеркало `forma-sys` построено из заголовков, заглушек и невырасивых мест не осталось |
| coverage | `COVERAGE.csv` | прототипов `FORMA_API` 271, уникальных имён 271, дубликатов 0, «нет в зеркале» 0, «лишних в зеркале» 0, safe_layer заполнен 270/271 | ни одна публичная функция C не потеряна и не выдумана |
| safe-map | `SAFE-MAP.txt` | 270 имён, 314 связей | какая Rust-функция какой C-вызов делает |
| abi-diff | `ABI-MATRIX.log` | типов 123, смещений 840, «только в C» 0, «только в Rust» 0, расхождений 0 | `repr(C)` совпадает с ABI ядра |
| pub-surface | `PUB-SURFACE.log` | 30 объявлений с ABI-следом, из них с сырым указателем 0, с FFI-скаляром 0; уникальных C-типов 26; 8 под фичей; 4 поля в непубличных struct | безопасный слой не отдаёт наружу указатели |
| check-deps | `DEPS.log` | пакетов с `source` 0, зависимостей вне workspace 0 | crate не тянет ничего из индекса |
| cfgmatrix | `CFG-MATRIX.log` | 15 структур в плане, 316 leaf-полей: 242 сверяются round-trip, 74 отложены по классам (`skip.fnptr`, `skip.no-readback`, `skip.reserved`, `skip.userdata`, `skip.caller-array`); 5 конфигурационных структур живут в ручном слое и вне матрицы | значение свойства доходит до ядра и читается обратно — «поле есть в Rust-типе» само по себе ничего не доказывает |
| doc-refs | `steps/doc-refs.txt` | ссылок 788, битых 0 | каждая ссылочная строка документации ведёт к существующей непустой строке исходника |
| conform | `CONFORM.log` | functions (271, 271, 270, 1), fields (353, 8, 20), node_builders (14, 14), deferrals (63, 0, 0), потерь без объяснения 0 | замкнутость цепочки заголовок → зеркало → слой → реестр: ни одной потери без записи в `LEDGER.tsv` |
| gate-selftest | `../rust-gates-selftest/GATE-SELFTEST.log` | 11 из 11 кейсов быстрого tier уронили свой гейт с маркером (`--behavioral` добавляет ещё 2 поведенческих — 13/13); рабочее дерево не сдвинуто | проверки умеют падать: «нет потерь» на битом входе не принимается за успех |
| regen-clean | `steps/regen-clean.txt` | 10 файлов совпали | покождения совпадают с деревом; сравнение — по снимку до прогона, поэтому незакоммиченная работа не выглядит регрессией |

## Как устроена замкнутость

Единый источник — `build/rust-gates/API-MODEL.json`: его пишет `sysgen.py` из заголовков, и
все остальные шаги сверяются с ним, а не друг с другом. Отдельных таблиц «что должно быть»
нет: ручные метаданные есть только там, где генератор в принципе не может решить задачу, —
и каждая такая запись живёт в одном файле, `rust/tools/LEDGER.tsv`, с колонками
`id / класс / символ C / место в заголовке / ссылка на Rust / обоснование`.

`conform.py` читает реестр и не принимает его на веру:

- **f1** — ссылка реестра обязана вести в человеческий код и на существующую строку:
  ссылка на `bindings.rs:44` или на несуществующую строку не считается объяснением
  (номер строки в поколении умирает при первой же перегенерации);
- **f2/f3/f4/f5/f6/f7** — функции, константы, notes, перечисления, поля конфиг-структур
  и декларативные узлы: у каждой потери должна быть строка реестра подходящего класса,
  при этом поле сначала проверяется на присутствие в самом зеркале (`field-not-mirrored`),
  иначе «текст присваивания где-то есть» маскирует исчезнувший член структуры;
- **f8** — строка реестра, которая ничего не объясняет, устарела и валит гейт;
- **f9** — множество отказов `SAFE-DEFERRED.tsv` сверяется с отслеживаемым эталоном
  `rust/tools/SAFE-DEFERRED.BASELINE.tsv`. Классифицировать отказ — честно для прогона,
  но тихо для истории: генератор сам подберёт класс новому отказу, и
  «потерь без объяснения: 0» останется нулём. Эталон меняется только явным
  `python rust/tools/conform.py --record-defer`, поэтому и новый отказ, и отказ, который
  исчез, требуют осознанного действия;
- **страж пустоты** — пустой инвентарь модели (`headers`/`types`/`functions` = 0) это
  провал, а не «совпадений нет»: нули на пустом множестве случаев ничего не утверждают.

Самоконтроль этих проверок — `rust/tools/gate_selftest.py` (блок C, §9): он копирует нужные
фрагменты дерева в `build/rust-gates-selftest/sandbox`, требует, чтобы чистая песочница
прошла весь конвейер, затем на каждую проверку надевает одно управляемое расхождение
(удалённая обёртка, удалённое поле зеркал, подмена `f32`→`f64`, расширенный typedef
колбэка, мёртвая строка реестра, ссылка реестра, переведённая в генерируемый файл, испорченное
поколение, обнулённая модель, внешний crate, публичная `fn` с сырым указателем, ссылочная
строка вне диапазона) и засчитывает кейс только если гейт упал и назвал именно
испорченный символ. `--behavioral` добавляет поведенческие кейсы: safe-слой теряет явный
`0` (матрица свойств падает) и выбранка `prop-matrix` без единого кейса (пустое множество
случаев не считается успехом). Рабочее дерево после прогона сверяется по хешам.

## Как устроена матрица свойств

`cfgmatrix.py` собирает на каждую конфигурационную структуру две таблицы и один общий
раннер. Строка таблицы — это поле: идентификатор, режим (`defnone`, `defzero`, `defdist`,
`enum`, `rejectz`, `border`, `name`, `selected`), присваивание sentinel-значения,
опциональное явное нулевое значение, переопределение для прохода «всё сразу» и ожидание от
baseline-считывания. Сравнение двух конфигов делает одна функция `diff_<tag>()` (по строке
на поле), а проходы `probe`/`zero_pass`/`set_all` написаны один раз в общем рантайме —
объём файла линеен по числу полей, а не квадратичен по числу проверок. Неизвестный режим
валит тест, а не молча пропускает нулевой проход; для `defnone`/`defdist` дополнительно
требуется, чтобы от baseline отличалось ровно одно поле и именно оно.

## Одно несоответствие — документированное

`forma_diag_print(FILE *)` (`src/includes/forma/forma_diag.h`) — единственная функция из
271, у которой нет пары в слое: `FILE *` не имеет корректного аналога в Rust, а
передача `std::fs::File` требовала бы `unsafe`-моста через CRT, что противоречит правилу
«обычное использование не требует `unsafe`». Остальные девять функций `forma_diag.h`
отзеркалены (`rust/forma/src/diag.rs`). Нужен именно C-поток — `forma_sys::forma_diag_print`
напрямую; слой при этом полностью покрывает чтение диагностики
(`rust/docs/05-types.md`, `FormaDiagLevel`/`FormaDiagRecord`).

## Правила именования

Имя Rust повторяет имя C, а не вымышленное «удобное»: `forma_<объект>_<глагол>`
превращается в метод того же глагола на дескрипторе или билдере.

| C | Safe-слой | Модуль |
|---|---|---|
| `forma_window_create` | `FormaWindowConfig::create` | `rust/forma/src/window.rs` |
| `forma_window_get_id` | `FormaWindow::id` (живое окно; мёртвая обёртка — `0`) | `rust/forma/src/window.rs` |
| `forma_window_resolve` | `forma::resolve_window` (не владеющая ручка `WindowRef`) | `rust/forma/src/window.rs` |
| `forma_popup_get_id` | `FormaPopup::id` (идентичность хранится в обёртке) | `rust/forma/src/popup.rs` |
| `forma_popup_resolve` | `WindowRef::popup_alive` + живость обёртки `FormaPopup` | `rust/forma/src/popup.rs`, `rust/forma/src/handle.rs` |
| `forma_ui_build` | `FormaWindow::ui_build` | `rust/forma/src/window.rs:140` |
| `forma_widget_get_id` | `Widget::of` (идентичность читается при выдаче дескриптора) → наружу `Widget::get_id` | `rust/forma/src/handle.rs:507`, `rust/forma/src/handle.rs:550` |
| `forma_widget_resolve` | `Widget::resolve` (`pub(crate)`: проверка живости перед каждым обращением) → наружу `Widget::is_alive` | `rust/forma/src/handle.rs:573`, `rust/forma/src/handle.rs:594` |
| `forma_widget_on` | `Widget::on` | `rust/forma/src/widget.rs:47` |
| `forma_button_set_on_click` | `Widget::button_set_on_click` | `rust/forma/src/gen_widgets.rs:86` |
| `forma_popup_create` | `FormaWindow::popup_create` | `rust/forma/src/popup.rs` |
| `forma_floatwin_create` | `FormaWindow::floatwin_create` | `rust/forma/src/popup.rs` |
| `forma_recycler_add_template` | `Widget::add_template` | `rust/forma/src/imperative.rs` |
| `forma_clipboard_set_data` | `forma::clipboard::set_data` | `rust/forma/src/clipboard.rs:281` |
| `forma_window_post_with_dtor` | `FormaWindow::post` | `rust/forma/src/window.rs:362` |

Полная таблица 271 строки — `build/rust-gates/COVERAGE.csv` (колонка `safe_layer`); она
генерируется, поэтому не может устареть молча.

`to_sys`/`from_sys` — исключение из правила «только доменные имена»: это круговые
конвертеры перечислений, и в сигнатуре они называют тип из `forma-sys` осознанно
(25 в `rust/forma/src/gen_enums.rs`, плюс `FormaEventType`, `FormaWidgetReorder`,
`FormaColorMix`, `FormaDiagLevel`). Альтернатива — скрыть C-значение полностью — лишила
бы возможности корректно обработать неизвестный дискриминант, который C возвращает как есть.
Флаг-маски остаются числовыми (`ranges: FormaFontRange` — прозрачный `c_uint`-алиас,
значения `enum FormaFontRange`,
`src/includes/forma/forma_font.h:68-101`), потому что это набор бит, а не альтернатива.
Glyph-набор и span'ы — доменные типы: `FormaFontGlyphs`
(`rust/forma/src/gen_enums.rs:70-90`) и `FormaFontSpan`
(`rust/forma/src/font.rs:270-278`), чтобы приложение не зависит от `forma-sys` и не
строило POD через `zeroed()`.

## Контракты, сохранённые один в один

- коды отказа: `FormaUIError` → `FormaError` 1:1, имена спрашиваются у ядра через
  `forma_ui_error_name` (`rust/forma/src/error.rs:70-87`);
- контекст отказа сборки (`kind`/`depth`/`child_index`/`root_lost`) приходит из
  `FormaUIResult` без переводов (`rust/forma/src/error.rs:140-164`);
- `bool`-возврат ядра остаётся `bool`, «указатель или NULL» — `Option`, «id или 0» —
  `u64` с нулём как отказом (`rust/forma/src/widget.rs:47-63`);
- отказ по потоку (`FORMA_UI_ERR_THREAD`) не подменяется слоем: проверка владельца
  остаётся ядерной (`14-threads.md`);
- транзакционный контракт пакетной загрузки шрифтов (`src/core/resources/forma_font.c:419-442`) воспроизведён
  типом результата `Option<Vec<Option<FormaFont>>>` (`rust/examples/ex15_fonts_unicode.rs:78-92`).

## Что добавлено в C API ради SDK

Идентичность: `forma_widget_get_id` и `forma_widget_resolve`
(`src/includes/forma/forma_widget.h:25`, `:44`), счёт экспортов
`tests/exports/formagui.exports.windows.txt` — 265 → 267. Обе функции полезны нативному
C-потребителю (стабильный id переживает перестановку дерева, резолв не требует указателя),
не завязаны на Rust и не меняют архитектуру ядра: они читают существующую карту индекса
(`src/core/tree/forma_tree.c:889-894`). Регрессии — `tests/test_widget_identity.c` и
контракт имён `tests/test_name_contract.c`; поведение сверяют двойники
`tests/rust_twins/`.

Идентичность окон и панелей (Р-4): `forma_window_get_id`,
`forma_window_resolve`, `forma_popup_get_id`, `forma_popup_resolve`
(`src/includes/forma/forma_window.h`, `src/includes/forma/forma_popup.h`),
экспорты 267 → 271. `FormaWindow` и `FormaPopup` получили член
`FormaObject`; окна регистрируются в процессном реестре
(`forma_window.c`), панели разрешаются в реестре окна (`popups_head`).
Полезны нативному C-потребителю
(держатель id переживает уничтожение панели и не подменяется новой панелью
по тому же адресу), не завязаны на Rust. Регрессии —
`tests/test_window_identity.c`; слойная сторона — `rust/forma/tests/identity.rs`.

## Поведенческая сверка с C

`tests/rust_twins/` — 26 C-программ, только `<forma/forma.h>`: 25 двойников примеров
(`twin_exNN_*.c` ↔ `rust/examples/exNN_*.rs`) и `twin_color.c`. Двойники печатают те же
строки сравнения, поэтому расхождение видно по разнице вывода, а не по правке ожидаемых
значений (`tests/rust_twins/CMakeLists.txt:1-13`). Сборка — `-DFORMA_RUST_TWINS=ON`,
контур `forma_test_shared` (окна скрыты, фокус не перехватывается). Прогон пары:

```bash
python rust/tools/run_examples.py --twins     # → build/rust-gates/EXAMPLES-RUN.log
```

Пример засчитан пройденным, если rc=0 **и** в выводе есть `PASS <имя>` **и** нет
`FAIL`/`[skip]` **и** в stderr нет `panicked at` — последнее условие появилось после
примера 16, где перехваченная трамплином паника давала зелёный статус при потерянных
вызовах (`rust/tools/run_examples.py:10-16`). Текущая сводка: 52 из 52 записей (26
двойников и 26 примеров SDK, включая слойные `e01_imperative`/`e02_ui_macro`).

## Что гейты не доказывают

- Числа выше — про существование и форму соответствия, а не про семантику: семантику
  проверяют 26 двойников, батареи `rust/forma/tests` и приёмка `13-lifecycle.md`.
- `abi-diff` линкуется с ядром только при заданном `FORMA_KERNEL_DIR`; в CI каталог
  задаётся явно (`.github/workflows/build.yml:584`). Раньше отсутствие каталога было
  предупреждением: сборка оставалась зелёной, а тесты падали позже на загрузчике DLL.
  Теперь `rust/forma-sys/build.rs` паникует, если `FORMA_KERNEL_DIR` не задан или в нём
  нет образа библиотеки; для `cargo check`/`cargo doc` (линковка не нужна) предусмотрен
  явный отказ `FORMA_SYS_NO_KERNEL=1` (`rust/forma-sys/build.rs:111-144`).
- Арность и типы колбэка — не проверка типов. Если в заголовке расширить typedef
  (`FormaButtonClickFn(+int probe)`), зеркало и трамплины пересгенерируются согласованно,
  `cargo check` остаётся зелёным, а связь просто выпадает из слоя — это подтверждено самоконтролем, а не
  предположением. Ловит это f9 (дрейф множества отказов) и поведенческие
  двойники, а не система типов Rust.
- `regen-clean` вне отслеженного git даёт пропуск, и сводка показывает «НЕТ ДАННЫХ» с
  числом пропусков — молча в успех он не превращается.

## См. также

- `05-types.md` — тип за типом; `15-errors.md` — таксономия отказов.
- `16-performance.md` — чем оплачены проверки; `18-limitations.md` — что осталось незакрытым.
