# Соответствие C API

Соответствие измеряется механически, одной командой:

```bash
python rust/tools/gates.py          # → build/rust-gates/GATES.log
```

Порядок шагов фиксирован (`sysgen → abigen → safegen → safe-map → coverage → …`), потому
что `coverage.py` читает карту `SAFE-MAP.txt`, которую пишет предыдущий шаг; в обратном
порядке отчёт мерил бы прошлое состояние (`rust/tools/gates.py:115-125`).

## Что показывает прогон

Числа сняты на HEAD ядра `48b3299` с локальными изменениями идентичности (см. ниже),
gcc 16.2.0, rustc 1.100.1, Windows x64.

| Гейт | Артефакт | Значение | Что подтверждает |
|---|---|---|---|
| sysgen/abigen | `steps/sysgen.txt` | structs=147, fns=267, todo=0 | зеркало `forma-sys` построено из заголовков, заглушек не осталось |
| coverage | `COVERAGE.csv` | прототипов `FORMA_API` 267, уникальных имён 267, дубликатов 0, «нет в зеркале» 0, «лишних в зеркале» 0, safe_layer заполнен 266/267 | ни одна публичная функция C не потеряна и не выдумана |
| safe-map | `SAFE-MAP.txt` | 266 имён, 298 связей | какая Rust-функция какой C-вызов делает |
| abi-diff | `ABI-MATRIX.log` | типов 123, смещений 840, «только в C» 0, «только в Rust» 0, расхождений 0 | `repr(C)` совпадает с ABI ядра |
| pub-surface | `PUB-SURFACE.log` | 30 объявлений с ABI-следом, из них с сырым указателем 0, с FFI-скаляром 0; уникальных C-типов 26; 8 под фичей; 4 поля в непубличных struct | безопасный слой не отдаёт наружу указатели |
| check-deps | `DEPS.log` | пакетов с `source` 0, зависимостей вне workspace 0 | crate не тянет ничего из индекса |
| doc-refs | `steps/doc-refs.txt` | ссылок 767, битых 0 | каждая ссылочная строка документации ведёт к существующей непустой строке исходника |
| regen-clean | `steps/regen-clean.txt` | три-стейт | покождения совпадают с деревом; вне git и для неотслеживаемых файлов — «НЕТ ДАННЫХ», а не успех |

## Одно несоответствие — документированное

`forma_diag_print(FILE *)` (`src/includes/forma/forma_diag.h`) — единственная функция из
267, у которой нет пары в слое: `FILE *` не имеет корректного аналога в Rust, а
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
| `forma_ui_build` | `FormaWindow::set_ui` | `rust/forma/src/window.rs:162` |
| `forma_widget_get_id` | `Widget::of` (идентичность читается при выдаче дескриптора) → наружу `Widget::id` | `rust/forma/src/handle.rs:422`, `rust/forma/src/handle.rs:464` |
| `forma_widget_resolve` | `Widget::resolve` (`pub(crate)`: проверка живости перед каждым обращением) → наружу `Widget::is_alive` | `rust/forma/src/handle.rs:437`, `rust/forma/src/handle.rs:458` |
| `forma_widget_on` | `Widget::on` | `rust/forma/src/widget.rs:47` |
| `forma_button_set_on_click` | `Widget::button_set_on_click` | `rust/forma/src/gen_widgets.rs:76` |
| `forma_popup_create` | `FormaWindow::popup_create` | `rust/forma/src/popup.rs` |
| `forma_floatwin_create` | `FormaWindow::floatwin_create` | `rust/forma/src/popup.rs` |
| `forma_recycler_add_template` | `Widget::add_template` | `rust/forma/src/imperative.rs` |
| `forma_clipboard_set_data` | `FormaClipboardPublication::set_data` | `rust/forma/src/clipboard.rs` |
| `forma_window_post_with_dtor` | `FormaWindow::post` | `rust/forma/src/window.rs:321` |

Полная таблица 267 строк — `build/rust-gates/COVERAGE.csv` (колонка `safe_layer`); она
генерируется, поэтому не может устареть молча.

`to_sys`/`from_sys` — исключение из правила «только доменные имена»: это круговые
конвертеры перечислений, и в сигнатуре они называют тип из `forma-sys` осознанно
(25 в `rust/forma/src/gen_enums.rs`, плюс `FormaEventType`, `FormaWidgetReorder`,
`FormaColorMix`, `FormaDiagLevel`). Альтернатива — скрыть C-значение полностью — лишила
бы возможности корректно обработать неизвестный дискриминант, который C возвращает как есть.
Флаг-маски остаются числовыми (`ranges: u32` — значения `enum FormaFontRange`,
`src/includes/forma/forma_font.h:68-101`), потому что это набор бит, а не альтернатива.
Glyph-набор и span'ы — доменные типы: `FormaFontGlyphs`
(`rust/forma/src/gen_enums.rs:70-90`) и `FormaFontSpan`
(`rust/forma/src/font.rs:137-155`), чтобы приложение не зависит от `forma-sys` и не
строило POD через `zeroed()`.

## Контракты, сохранённые один в один

- коды отказа: `FormaUIError` → `FormaError` 1:1, имена спрашиваются у ядра через
  `forma_ui_error_name` (`rust/forma/src/error.rs:47-91`);
- контекст отказа сборки (`kind`/`depth`/`child_index`/`root_lost`) приходит из
  `FormaUIResult` без переводов (`rust/forma/src/error.rs:125-153`);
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
- `abi-diff` линкуется с ядром только при заданном `FORMA_KERNEL_DIR`; без него шаг
  печатает предупреждение и сравнивает зеркала по заголовкам (`rust/tools/abigen.py`),
  поэтому в CI каталог задаётся явно (`.github/workflows/build.yml:528`).
- `regen-clean` вне отслеженного git даёт пропуск, и сводка показывает «НЕТ ДАННЫХ» с
  числом пропусков — молча в успех он не превращается.

## См. также

- `05-types.md` — тип за типом; `15-errors.md` — таксономия отказов.
- `16-performance.md` — чем оплачены проверки; `18-limitations.md` — что осталось незакрытым.
