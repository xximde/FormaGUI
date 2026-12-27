# Обработка ошибок

## Три источника отказов

Отказ приходит из трёх мест, и у каждого своя форма:

1. проверка слоя до входа в ядро — зарезервированное/дублирующееся/занятое имя,
   мёртвый дескриптор, не разобранный цвет (`rust/forma/src/error.rs:23-43`);
2. код ядра `FormaUIError` (`src/includes/forma/forma_ui.h:96-120`),
   переведённый в `FormaError` 1:1 (`rust/forma/src/error.rs:47-64`);
3. запись в Diagnostic Journal — единственный источник, объясняющий причины
   отказов, у которых нет кода (возврат `bool`/`NULL`).

```rust
pub enum FormaError {
    Null, Kind, ConfigMissing, Property, Create, Add, Event, Depth,
    RootKind, RootInstall, Component, Thread, Meta, Unknown(i32),
    Stale, RootLost, Panicked(String), ReservedName(String),
    BadColor(String), DuplicateName(String), NameOccupied(String),
}
```

`Unknown(i32)` — страховка от рассинхрона версий: код, которого нет в зеркале,
сохраняется как число (`rust/forma/src/error.rs:62`) и тем же числом уходит
обратно в ядро при запросе имени (`rust/forma/src/error.rs:159-177`), поэтому
новое ядро не ломает старый слой.

Машиночитаемое имя варианта — `FormaError::name()`
(`rust/forma/src/error.rs:67-91`): имена ядра (`null`, `kind`, `property`, `create`,
`add`, `thread`, `meta` и т. д. плюс слоем заведённые `stale_handle`,
`root_lost`, `handler_panic`, `reserved_name`, `bad_color`, `duplicate_name`,
`name_occupied`, `unknown`. `Display` печатает по-русски и переносит данные
варианта (`rust/forma/src/error.rs:105-116`); `std::error::Error` реализован для
обоих типов (`rust/forma/src/error.rs:118`, `:194`).

## Формы возврата: `Result`, `Option`, `bool`, `0`

| Операция | Форма | Отказ |
| --- | --- | --- |
| `FormaWindowConfig::create`, `build`, `set_ui`, `floatwin`, `add_ui` | `Result<_, FormaError/BuildFailure>` | код + контекст |
| `FormaWindow::widget`, `root`, `popup`, `satellite`, `FormaFont::load` | `Option` | мёртвый/нет/отказ ядра |
| `Widget::bounds`, `name`, `dimensions`, `is_detached`, `item_height` | `Option` | дескриптор не резолвится |
| `Widget::set_*`, `detach`, `attach`, `set_focus`, `delete`, `reorder` | `bool` | `false` + журнал |
| `Widget::on`, `FormaWindow::on` | `u64` | `0` (`rust/forma/src/widget.rs:42-45`) |

Правило слоя: там, где у ядра один путь отказа, тип не разрастается до
`Result` — причина ложится в журнал, а не в возврат
(`rust/forma/src/handle.rs:500-569`). Поэтому `false` из `Widget::set_background`
читают вместе с `forma::diag::error_last()`.

## `BuildFailure`: где именно сломалось

```rust
pub struct BuildFailure {
    pub error: FormaError,
    pub kind: i32,
    pub depth: u32,
    pub child_index: u32,
    pub root_lost: bool,
    pub panic: Option<String>,
}
```

Первые четыре поля — это `FormaUIResult` ядра (`rust/forma/src/error.rs:125-178`):
узел, на котором сборка споткнулась, и глубина. `panic` — сообщение паники
пользовательского кода, перехваченной трамплином в том же вызове: ядро о панике
не знает (она для него `FORMA_UI_ERR_COMPONENT`), поэтому код остаётся
классификацией отказа, а причина лежит отдельным полем. `kernel_name()` спрашивает
имя кода у ядра через `forma_ui_error_name` (`rust/forma/src/error.rs:180-188`).
Отказы слоя оформляются тем же типом с пустым build-контекстом: наружу это делает
конверсия `From`, а `BuildFailure::layer` — внутренний конструктор слоя,
недоступный приложению (`rust/forma/src/error.rs:236-246`). Конверсии `From` в обе
стороны (`rust/forma/src/error.rs:242-246`) теряют `kind`/`depth`/`child_index` — для
вопроса «кто в дереве отказал» матчить надо сам `BuildFailure`.

Слой различает имена до вызова ядра: `reserved_name` (префикс `__fui_` или
грамматика вне `^[a-z0-9_]+$`), `duplicate_name` (два узла одного дерева),
`name_occupied` (имя держит живой виджет прежнего дерева) — отметки ставятся в
`Store::slot` (`rust/forma/src/node.rs:177-184`), читаются в
`window.rs:169-173`. Закреплено тестами
`rust/forma/tests/naming.rs:188, 215, 238`; отказ валидации имени у ядра даёт
`create` (`rust/forma/tests/naming.rs:259`).

## Неатомарность сборки и `RootLost`

`forma_ui_build` снимает прежний корень до сборки детей
(`src/includes/forma/forma_ui.h:820-839`), поэтому отказ после установки
оставляет окно без UI. `FormaError::root_lost()` перечисляет коды, после которых
это так (`rust/forma/src/error.rs:96-102`): `Property`, `Add`, `Event`, `Depth`,
`RootKind`, `Component`, `Meta`, `RootLost`. `BuildFailure.root_lost`
заполняется из него (`rust/forma/src/error.rs:144-153`). Единственное восстановление
— повторная сборка; если потерять UI неприемлемо, есть инкрементальный путь
`Widget::add_ui` (`rust/forma/src/widget.rs:96-121`). Отказ до установки
(некорректный config, мёртвый дескриптор) прежнее дерево не трогает
(`rust/forma/src/window.rs:169-173`).

## Паника пользовательского кода

Через C-стек паника не выпускается ни в одном трамплине: `handler::guard`
(`rust/forma/src/handler.rs:69-83`), декларативные слоты событий
(`rust/forma/src/events.rs:326-340`), задачи `post`
(`rust/forma/src/window.rs:552-558`), сборка компонента
(`rust/forma/src/component.rs:229-233` — паника становится
`FORMA_UI_ERR_COMPONENT`). Сообщение складывается в поток-локальную корзину
(`node::note_panic`, `rust/forma/src/node.rs:395-402`) и поднимается наружу на
границе вызова: `set_ui` (`rust/forma/src/window.rs:192-194`) и `add_ui`
(`rust/forma/src/widget.rs:117-119`) отдают `BuildFailure` с обоими фактами —
ядерным `error` и `panic`, `floatwin` — так же (`rust/forma/src/popup.rs:362`),
`run()` (`rust/forma/src/window.rs:264-281`) — `FormaError::Panicked`.

Снятие обязано быть полным: отказ, вернувший управление ядру, забирает всю
корзину (`node::first_panic`, `rust/forma/src/node.rs:405-419`), иначе паника
этого вызова была бы приписана следующему — тому, которое само по себе прошло бы
успешно. Регрессия — `panicking_component_build_is_reported_and_window_stays_usable`:
после отказа сборки с паникой окно пересобирается без ошибок
(`rust/forma/tests/reentrancy.rs:229-266`).

Освобождение payload'а при этом остаётся однократным —
`panic_in_component_releases_payload_once`: 40 намеренных паник дают ровно 40
освобождений (`rust/forma/tests/leak.rs:348-373`).

## Журнал диагностики

`forma::diag` — зеркало `forma_diag.h`: уровень
(`FormaDiagLevel::{Off, Errors, Full}`, `rust/forma/src/diag.rs:40-67`),
курсор последней ошибки потока (`error_last`/`error_clear`,
`rust/forma/src/diag.rs:378-400`), кольцо журнала
(`journal_snapshot`/`journal_capacity`/`journal_set_capacity`,
`rust/forma/src/diag.rs:438-461`), отчёт операции (`op_report`,
`:463`). Запись — копия 48-байтного POD
(`FormaDiagRecord`, `rust/forma/src/diag.rs:333-366`) с типизированными
`kind`/`category`/`reason`; реестр причин отражён целиком
(`FormaDiagReason`, `rust/forma/src/diag.rs:159-288`). `FormaDiagError` несёт
`detail_available` — жива ли ещё запись в кольце
(`rust/forma/src/diag.rs:371-375`); без кольца курсор остаётся читаемым, а
флаг падает (`rust/forma/tests/diag.rs:32-51`).

Строковые отчёты читаются двухфазно («запрос размера → запись»), с тремя
попытками на случай рассинхрона кольца (`read_report`,
`rust/forma/src/diag.rs:405-428`).

## Исключение `forma_diag_print(FILE *)`

Единственная функция заголовка, которую слой сознательно не зеркалит, —
`forma_diag_print(FILE *stream)` (`src/includes/forma/forma_diag.h:459-466`):
портативного эквивалента C `FILE*` у Rust без сырых указателей нет, а stdout
ядра лежит вне процесса потребителя. Замена — `forma::diag::journal_text()`,
owned `String` из того же `journal_snapshot` (`rust/forma/src/diag.rs:1-13`,
`:470-489`); тест сверяет содержимое дампа со снимком —
`journal_snapshot_monotonic_growth_and_cross_thread`
(`rust/forma/tests/diag.rs:96-98`).

## Практика разбора

```rust
use forma::prelude::*;

if let Err(err) = window.set_ui(tree) {
    if err.root_lost {
        // Окно осталось без корня: причина — в курсоре потока.
        if let Some(d) = forma::diag::error_last() {
            eprintln!("причина: {}", d.record.reason.name());
        }
    }
    match err.error {
        FormaError::NameOccupied(n) => eprintln!("имя `{n}` занято — нужны другие имена"),
        FormaError::Panicked(msg) => eprintln!("обработчик упал: {msg}"),
        other => eprintln!("отказ {}: {other}", other.name()),
    }
}
```

`forma::diag::set_level(FormaDiagLevel::Errors)` — дефолт: пишутся
`ERROR`/`CAUSE`/`SECONDARY`, `Full` добавляет шаги операций; уровень
процессный и работает до старта runtime
(`src/includes/forma/forma_diag.h:13-30`, `rust/forma/tests/diag.rs:16-24`).

## См. также

- `13-lifecycle.md` — мёртвый дескриптор как штатное состояние.
- `14-threads.md` — `FormaError::Thread` и `WRONG_THREAD`.
- `16-performance.md` — чем оплачены проверки.
