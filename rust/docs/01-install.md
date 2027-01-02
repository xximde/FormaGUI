# Установка и подключение

FormaGUI Rust SDK — это безопасный слой над C-ядром FormaGUI (retained-mode GUI
kernel на SDL3 + OpenGL Core, исходники ядра — в `src/`). SDK не публикуется в
реестре crates: во всех четырёх манифестах стоит `publish = false`
(`rust/forma/Cargo.toml:5`, `rust/forma-sys/Cargo.toml:5`,
`rust/forma-macros/Cargo.toml:5`, `rust/examples/Cargo.toml:5`), поэтому
потребитель подключает crate из дерева репозитория по относительному пути.

## Три crate и их роли

- `forma-sys` — ABI-зеркало публичных C-заголовков: `#[repr(C)]` структуры,
  enum'ы, объявления функций и числовые константы; обёрток и «удобных»
  псевдонимов здесь нет. `src/bindings.rs` генерируется `rust/tools/sysgen.py`
  из `src/includes/forma` и руками не правится
  (`rust/forma-sys/src/lib.rs:5-12`), зависимостей у crate нет
  (`rust/forma-sys/Cargo.toml:8`).
- `forma` — безопасный слой: предметные типы, ошибки, проверенные дескрипторы,
  билдеры узлов, окно, компоненты, ресурсы. Зеркальная часть
  (`gen_cfg`/`gen_create`/`gen_enums`/`gen_get`/`gen_nodes`/`gen_widgets`)
  генерируется `rust/tools/safegen.py` из того же разбора заголовков, поэтому
  имена типов и свойств берутся из C, а не из списка предположений
  (`rust/forma/src/lib.rs:1-13`).
- `forma-macros` — proc-macro с единственным экспортом `ui!`, написанный только
  на `std::proc_macro` без syn/quote
  (`rust/forma-macros/Cargo.toml:8-11`, `rust/forma-macros/src/lib.rs:3-4`).

`forma` зависит от двух других по пути и фиксирует версию
(`rust/forma/Cargo.toml:9-10`), так что потребителю достаточно одной строки в
`[dependencies]`.

## Подключение из проекта-потребителя

```toml
[dependencies]
forma = { path = "../FormaGUI/rust/forma" }
```

`forma-sys` и `forma-macros` подтягиваются транзитивно; отдельно их в
манифест потребителя добавлять не нужно (и `forma-sys` наружу слой не
реэкспортирует — `rust/forma/Cargo.toml:21-24`).

Все четыре crate объявлены с `edition = "2021"`
(`rust/forma/Cargo.toml:4`), поля `rust-version` в манифестах нет. Прогоны
гейтов фиксируют использованный стабильный инструмент: в
`build/rust-gates/TESTS-DEFAULT.log` в баннере прогона стоит
`rustc 1.100.1`.

Ключ зависимости обязан называться `forma`: макрос понижает `ui!` в
`forma::Tree::new(...)` от цепочки конструкторов вида `forma::FuiBox::new()`
(`rust/forma-macros/src/lib.rs:59-62`, `:493-519`), поэтому переименование
(`forma_sdk = { path = … }`) сломает разбор макроса.

## Как находится образ ядра при линковке

Единственный вход — переменная окружения `FORMA_KERNEL_DIR`: каталог сборки
ядра, где лежат `FormaGUI.dll`/`libFormaGUI.so` и (для MinGW) импортная
библиотека. Абсолютных путей в исходниках нет, поэтому один и тот же манифест
собирается на Windows и Linux (`rust/forma-sys/build.rs:1-12`,
`rust/.cargo/config.toml:2-4`).

Поведение `rust/forma-sys/build.rs`:

- `FORMA_KERNEL_DIR` не задан или это не каталог — линковка пропускается,
  печатается `cargo:warning` (`rust/forma-sys/build.rs:86-92`). Объявления
  `forma-sys` самодостаточны, так что `cargo check` проходит и без собранного
  ядра; обязана задать каталог именно линковка.
- Каталог добавляется в путь поиска (`rust/forma-sys/build.rs:93`), библиотека
  линкуется динамически (`rust/forma-sys/build.rs:108`).
- `FORMA_KERNEL_LIB` — имя библиотеки без префиксов и расширений, по умолчанию
  `FormaGUI` (`rust/forma-sys/build.rs:34-36`). Проверкам слоя, которым нужны
  скрытые окна (`FORMA_TEST_WINDOWS_HIDDEN`), ставят `forma_test_shared` — тот
  же артефакт, что у C-батареи репозитория (`rust/.cargo/config.toml:9-12`).
- `FORMA_KERNEL_INC` — каталог публичных заголовков; по умолчанию сначала
  пробуется `<kernel>/include/forma`, затем ближайший предок каталога ядра со
  схемой репозитория `…/src/includes/forma` (`rust/forma-sys/build.rs:43-57`).
  Версия из `forma_version.h` сообщается сборке (`rust/forma-sys/build.rs:62-78`,
  `95-99`).
- Вне Windows к тестам и примерам дописывается rpath на каталог ядра, поэтому
  их прогон не требует `LD_LIBRARY_PATH`; на Windows rpath нет — путь к DLL
  задаёт запускающий через `PATH` (`rust/forma-sys/build.rs:109-113`,
  `rust/.cargo/config.toml:17-19`).

Шрифты ищутся отдельно: примеры и тесты вшивают путь относительно корня
репозитория из `CARGO_MANIFEST_DIR` и дают `FORMA_FONTS_DIR` переопределить его
для нестандартного запуска (`rust/.cargo/config.toml:14-16`, живой пример —
`rust/examples/ex01_login.rs:28-31`).

## Сборка ядра до сборки SDK

Каталог ядра даёт вызывающая сторона: локально это `build/<preset>`, где preset
совпадает с именем пресета (`binaryDir = ${sourceDir}/build/${presetName}` в
базовом пресете `CMakePresets.json`).

```bash
cmake --preset windows-release        # Linux: linux-release
cmake --build --preset windows-release
```

После этого в `build/windows-release/` лежат `FormaGUI.dll` и
`libFormaGUI.dll.a` (импортная библиотека MinGW); целевое имя даёт
`OUTPUT_NAME FormaGUI` при снятом `lib`-префиксе на Windows
(`CMakeLists.txt:494`, `556`, `561`). Инструментированный контур
`forma_test_shared.dll` собирается вместе с тестами ядра — в
`build/windows-release/tests/` (`tests/CMakeLists.txt:39`, подключение
`add_subdirectory(tests)` под `BUILD_TESTING` — `CMakeLists.txt:678-683`).
C-двойники примеров SDK включаются опцией `FORMA_RUST_TWINS=ON`
(`CMakeLists.txt:45`).

Дальше — задать каталог и собрать слой:

```bash
export FORMA_KERNEL_DIR="$PWD/build/windows-release"
# Windows: тот же каталог нужен в PATH для запуска
PATH=$PWD/build/windows-release:$PATH cargo build --manifest-path rust/forma/Cargo.toml
```

Именно в такой форме команда записана в комментарии конфигурации
(`rust/.cargo/config.toml:17-19`); системное окружение не меняется.

## Запуск примера

Примеры — отдельный член workspace: crate `forma-examples` с 25 блоками
`[[example]]` (`rust/examples/Cargo.toml:11-109`), каждый со своей
`path = "exNN_*.rs"`. Скрипт-прогон вызывает cargo из каталога `rust/examples`
(`rust/tools/run_examples.py:110-114`):

```bash
cd rust/examples
cargo build --offline --example ex01_login   # бинарь в rust/target/debug/examples/
python ../tools/run_examples.py --only 01     # сборка + запуск + сверка вывода
```

Артефакт кладётся в `<target>/debug/examples/`, а не рядом с остальными
бинарями (`rust/tools/run_examples.py:101`). Скрипт сам добавляет каталог ядра
в `PATH` на Windows и задаёт `FORMA_KERNEL_DIR`/`FORMA_KERNEL_LIB`/
`FORMA_FONTS_DIR`, если вызывающая сторона их не задала
(`rust/tools/run_examples.py:68-79`); успех — только код возврата 0 при наличии
строки `PASS <имя>` и отсутствии `[skip]`/`panicked at`
(`rust/tools/run_examples.py:12-18`).

Алиас `cargo t` (`test --release -- --test-threads=1`) определён в
`rust/.cargo/config.toml:21-25` и работает из любого каталога внутри `rust/`:
ядро однопоточно, а libtest по умолчанию запускает тесты в рабочих потоках.
Батареи тестов прогоняет `python rust/tools/battery.py default|internals|both`
(`rust/tools/battery.py:24-28`).

## Фича `internals` — не для продуктового кода

`internals` включает модуль `forma::raw` — доступ к ABI ядра: инъекция
состояния и чтение живых структур в whitebox-тестах
(`rust/forma/Cargo.toml:12-18`, `rust/forma/src/lib.rs:36-39`). В сборке по
умолчанию модуля нет, поэтому публичные сигнатуры слоя не отдают ни одного
сырого указателя — это отдельный гейт `rust/tools/pub_surface_scan.py`
(`rust/forma/Cargo.toml:14-16`). Фича не меняет ни одного публичного имени.

Фичу не включает обычный потребитель: четыре тестовые цели
(`imperative`, `naming`, `handle_cost`, `vqlab_parity`) объявлены с
`required-features = ["internals"]` (`rust/forma/Cargo.toml:29-45`), то есть
фича нужна только стендам самого SDK.

## Что гарантирует `rust/tools/check_deps.py`

Гейт нулевых внешних Rust-зависимостей. Он не читает `cargo tree` (тот требует
сети), а разбирает `rust/Cargo.lock`: пакет считается внешним, если у него есть
поле `source` — у path-пакетов его нет (`rust/tools/check_deps.py:5-8`,
`84`). Отдельно манифесты проверяются на объявленные зависимости вне workspace
(`rust/tools/check_deps.py:53-72`), потому что lock-файл можно подделать руками,
а манифесты — источник намерения.

Лог пишется в `build/rust-gates/DEPS.log`, код возврата 0 — только при нулевом
внешнем множестве (`rust/tools/check_deps.py:13-16`, `95-100`). Актуальная
сводка: 4 пакета в lock (`forma`, `forma-examples`, `forma-macros`,
`forma-sys`), 0 пакетов с `source`, 0 зависимостей вне workspace,
`VERDICT: PASS` (`build/rust-gates/DEPS.log`). Полный конвейер гейтов —
`python rust/tools/gates.py` (`rust/tools/gates.py:13-16`).

## Проверка, что слой смотрит на ожидаемое ядро

`forma::sysinfo::version_string()` — обёртка над `forma_version_string`, пустая
строка если ядро вернуло NULL; `forma::sysinfo::version()` — числовой канал
(`forma_version`, unpacked `FormaVersion`); `rust/forma/src/sysinfo.rs`:

```rust
fn main() {
    println!("{} ({})", forma::sysinfo::version_string(), forma::sysinfo::version());
}
```

## Что дальше

Первое приложение — `rust/docs/02-first-interface.md`, декларативный `ui!` —
`rust/docs/03-declarative.md`, императивные операции над живым деревом —
`rust/docs/04-imperative.md`.
