# FormaGUI

Небольшой immediate-mode GUI-фреймворк на C с retained-деревом виджетов: layout-контейнеры (Box/Float), события `FormaEvent`, экраны, overlay и Gaussian Backdrop. Работает поверх Nuklear (скриптованный форк в `src/includes/nuklear`), SDL3 и OpenGL 3.3 Core. Целевые платформы — **Windows** (основная: полная проверка локально, Debug/Release/ASan-UBSan) и **Linux desktop** (полный тестовый набор исполняется в CI под X11 с программным OpenGL llvmpipe; Wayland-бэкенд SDL не проверялся и поддерживаемым не объявляется).

## Сборка

Нужны: CMake ≥ 3.21, Ninja, компилятор C17 (GCC или Clang). SDL3 подключается как **Git submodule** (официальный репозиторий `libsdl-org/SDL`, зафиксирован тег **release-3.4.20**): клонируйте репозиторий с `--recurse-submodules` — дополнительных шагов с SDL3 не требуется — либо в существующем клоне выполните `git submodule update --init --recursive`. CMake собирает SDL3 сам через `add_subdirectory(vendor/SDL)`; при её отсутствии конфигурация падает с этой инструкцией. Обновление версии SDL3 (переключение gitlink на новый тег) делайте вместе с прогоном полного CTest-набора.

Фреймворк собирается в **двух вариантах** из одного списка исходников: разделяемая `FormaGUI::Shared` (`FormaGUI.dll` / `libFormaGUI.so`, SDL3 линкуется в неё статически) и статическая `FormaGUI::Static` (`libFormaGUI.a`, зависимости SDL3 транслируются потребителю). Оба варианта живут в одной конфигурации, каждый можно отключить опцией. Приложения и демо — потребители `FormaGUI::Shared` или `FormaGUI::Static` с публичными заголовками `<forma/forma.h>`; использовать оба варианта внутри одного процесса нельзя (две копии глобального состояния).

### Windows (MinGW-w64 GCC)

```
cmake --preset windows-debug      # конфигурация (или windows-release)
cmake --build build/windows-debug # сборка
ctest --preset windows-debug      # тесты
```

Артефакты: `build/windows-debug/FormaGUI.dll`, `libFormaGUI.dll.a` (импорт-библиотека) и `libFormaGUIStatic.a` (статический вариант); демо — `build/windows-debug/bin/forma_demo_basic.exe`, `forma_demo_declarative.exe`, `forma_demo_showcase.exe`, `forma_demo_drag_studio.exe` и `forma_demo_studio.exe` (запускать из `bin/`: рядом лежат `FormaGUI.dll`, `fonts/`, `demos/assets/`, `forma_studio/assets/`).

### Linux (GCC/Clang)

```
cmake --preset linux-debug && cmake --build build/linux-debug
ctest --preset linux-debug
```

Пресет `linux-clang` собирает Clang-вариант без санитайзеров, `linux-clang-sanitize` — Debug + ASan/UBSan (LSan входит в ASan runtime). Локальные пути к тулчейнам задаются в `CMakeUserPresets.json` (добавлен в `.gitignore`).

### Опции

| Опция | По умолчанию | Значение |
|---|---|---|
| `FORMA_BUILD_SHARED` | `ON` | Разделяемая библиотека `FormaGUI::Shared` |
| `FORMA_BUILD_STATIC` | `ON` | Статическая библиотека `FormaGUI::Static` (SDL3 устанавливается рядом — статическому потребителю нужны её символы) |
| `FORMA_SDL_STATIC` | `ON` | Статическая SDL3 внутри `FormaGUI::Shared` (`OFF` — динамическая; недопустимо при `FORMA_BUILD_STATIC=OFF` — конфигурация падает с явной ошибкой, см. «Дистрибутив SDK») |
| `FORMA_BUILD_DEMOS` | `ON` | Демо-приложения из `demos/` |
| `FORMA_DEMO_BASIC_LINK` / `FORMA_DEMO_DRAG_STUDIO_LINK` / `FORMA_DEMO_STUDIO_LINK` | `SHARED` | Вариант линковки конкретной демки: `SHARED` или `STATIC` |
| `FORMA_SANITIZE_ADDRESS` / `_UNDEFINED` / `_LEAK` | `OFF` | ASan/UBSan/LSan для библиотек и тестов; поддержка пробуется при конфигурации и при отсутствии runtime (например, MinGW-w64) конфигурация падает с явной диагностикой |
| `BUILD_TESTING` | `ON` | CTest-набор (`include(CTest)`) |
| `FORMA_BUILD_VQLAB` | `OFF` | Локальная визуальная лаборатория `tests/vqlab` — инструмент разработчика: сборка и прогоны только на машине разработки (включают `windows-*` configure-пресеты; `linux-*` — нет). В CI/CD, релизном процессе и SDK не участвует, golden-сеты в репозиторий не попадают — см. `tests/vqlab/README.md` |

## Тесты

`ctest` из каталога сборки выполняет все ступени:

1. Библиотечные тесты (`tests/test_*.c`): layout/scroll/события/имена/ограничения размера. Чёрно-ящичные линкуются с `FormaGUI::Shared` (как реальные приложения); бело-ящичные — со статической инструментированной сборкой внутри `tests/` (внутренние заголовки, хуки аллокатора).
2. `static_smoke` — интеграционный тест `FormaGUI::Static`: полный цикл публичного API без зависимости от DLL/SO.
3. Автономные Nuklear-тесты: `test_font_atlas_overflow`, `test_style_stack_stress`, `test_nuklear_short_domain`.
4. `nuklear_audit` (`tests/run_nuklear_tests.py`) — Nuklear-аудит, assert/release-пары.
5. `oom_hardening` (`tests/run_oom_tests.py`) — guard pages + VEH + owner registry (~380 case), полный отчёт в `tests/oom_test_results.txt`.
6. SDK-упаковочные тесты (`forma_sdk_*`): install + find_package-потребители C17/C++20 × Shared/Static против реально установленного SDK, проверка сторонних DLL в импортах.

CI: `.woodpecker/build.yml` прогоняет сборку и тесты на Linux (gcc Debug/Release, Clang ASan+UBSan, headless GL через xvfb/llvmpipe, dbus-сессия; `libayatana-appindicator3-1` — runtime SDL tray).

## Установка и внешнее подключение

```
cmake --install build/windows-debug --prefix <префикс>
```

Сторонний проект подключает пакет без копирования исходников — либо динамически:

```cmake
find_package(FormaGUI CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE FormaGUI::Shared)
```

либо статически (SDL3 в том же префиксе, конфиг подключит его сам):

```cmake
find_package(FormaGUI CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE FormaGUI::Static)
```

Публичные заголовки самодостаточны: типов Nuklear/GLAD/SDL в них нет, поэтому устанавливается только `include/forma`. Работает и `add_subdirectory` с корнем репозитория (и `FetchContent`): при подключении как подпроекта демо и тесты FormaGUI в сборку потребителя не попадают. Если один из вариантов отключён (`FORMA_BUILD_SHARED=OFF` / `FORMA_BUILD_STATIC=OFF`), экспорт содержит только реально собранные targets. Обновление существующего проекта до новой версии — submodule, FetchContent, SDK и DLL — описано в разделе «Обновление» документации (https://docs.xximde.tech/forma/getting-started.html).

## Дистрибутив SDK

Готовый архив пакуется стандартным CPack из той же конфигурации, что и библиотека (ZIP на Windows, TGZ на Linux):

```
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release        # рекомендованная проверка перед упаковкой
cd build/windows-release
cpack                                 # -> FormaGUI-1.0.1-windows-AMD64.zip
```

В архив входит только то, что ставит `cmake --install`: заголовки `include/forma` и `include/SDL3`, `bin/FormaGUI.dll`, `lib/libFormaGUI.dll.a`; при сборке по умолчанию (`FORMA_BUILD_STATIC=ON`) рядом устанавливаются `lib/libFormaGUIStatic.a`, `lib/libSDL3.a`, CMake-пакеты `lib/cmake/FormaGUI` и `lib/cmake/SDL3`, `lib/pkgconfig/sdl3.pc` и лицензия SDL3 в `share/licenses` (а при `FORMA_SDL_STATIC=OFF` ещё и `bin/SDL3.dll`). Исходников, тестов и демок в архиве нет (`libSDL3_test.a` не собирается и не устанавливается).

Комбинация `FORMA_BUILD_STATIC=OFF` + `FORMA_SDL_STATIC=OFF` не поддерживается: разделяемая FormaGUI в этом случае обязана нести SDL3 внутри себя, иначе установленный SDK не доставляет рантайм-зависимость `FormaGUI.dll`. Конфигурация такой комбинации падает с явной ошибкой; контракт импортов проверяет тест `forma_sdk_deps_dll`.

Архив переносим: CMake-пакеты резолвят пути относительно себя, распаковывать можно в любую директорию. Исключение — `lib/pkgconfig/sdl3.pc`: префикс в нём фиксируется при установке (стандартное поведение pkg-config); CMake-потребителям и прямой линковке этот файл не нужен.

## Использование без CMake

Нужны только заголовки и библиотеки из архива — исходники FormaGUI, Nuklear, GLAD и SDL не требуются. Проверенные команды GCC (MinGW-w64):

SHARED (SDL3 вкомпонован в DLL; рядом с exe нужен `FormaGUI.dll` из `bin/`):

```
gcc -std=c17 -I<sdk>/include app.c -L<sdk>/lib -lFormaGUI -o app.exe
```

STATIC (SDL3 линкуется статически; системные библиотеки — транзитивные зависимости SDL3):

```
gcc -std=c17 -DFORMA_STATIC -I<sdk>/include app.c \
    <sdk>/lib/libFormaGUIStatic.a <sdk>/lib/libSDL3.a \
    -lopengl32 -lgdi32 -luser32 -lwinmm -limm32 -lole32 -loleaut32 \
    -lversion -ladvapi32 -lsetupapi -lshell32 -luuid -ldxguid -ldinput8 \
    -o app.exe
```

`-DFORMA_STATIC` для статического варианта обязателен: без него заголовок `forma_api.h` выбирает dllimport-подключение к FormaGUI.dll. Linux — те же схемы (`-lFormaGUI` либо `libFormaGUI.a libSDL3.a -lGL -lm -ldl -lpthread`): сам фреймворк и CMake-сборка на Linux проверяются полным CI-набором (X11 + llvmpipe), а ручные команды компиляции потребителя приведены как образец и на реальном Linux-десктопе не воспроизводились.

## Распространение готового приложения

- SHARED-приложение: рядом с exe кладётся `FormaGUI.dll` (из `bin/` SDK); если сборка шла с `FORMA_SDL_STATIC=OFF`, ещё и `SDL3.dll`. `FormaGUI.dll` самодостаточен: импортирует только системные библиотеки Windows и UCRT (`api-ms-win-crt-*`), MinGW-runtime в него не вкомпонован на этапе линковки DLL (`-static-libgcc` приватен для target'а) — `libgcc_s_seh-1.dll` и `libwinpthread-1.dll` из поставки DLL исключены.
- STATIC-приложение: политика линковки MinGW-runtime — решение потребителя; GCC по умолчанию может требовать `libgcc_s_seh-1.dll`/`libwinpthread-1.dll` (поставляется тулчейном, адресные `-static-libgcc`/`-static-libstdc++` решают точечно). Системные библиотеки Windows — операционной системой.

## Документация

Документация живёт в отдельном репозитории [DOCS-Web](https://git.xximde.tech/xximde/DOCS-Web) и публикуется на https://docs.xximde.tech — версии Development и 1.0.0 с собственными поисковыми индексами и снимками исходников. Репозиторий FormaGUI документацию не содержит; корректность страниц (покрытие API, сигнатуры, якоря enum, компиляция C-примеров, цитаты исходников) проверяется CI DOCS-Web против дерева источников, закреплённого за версией (commit/tag).

## Сторонние компоненты

| Компонент | Где | Лицензия |
|---|---|---|
| Nuklear (форк) | `src/includes/nuklear` | MIT/X11 (двойная, как у upstream; уведомления сохранены в `nuklear.h`) |
| SDL3 3.4.20 (Git submodule, тег `release-3.4.20`) | `vendor/SDL` (submodule, собирается CMake) | zlib |
| glad (gl.h) | `src/includes/glad` | (WTFPL OR CC0-1.0) AND Apache-2.0 — SPDX в шапке файла |
| stb_image | `src/includes/stb` | public domain |

Шрифты `fonts/`: `cascadia.ttf` — Cascadia Code (Microsoft, SIL OFL), `sharetech.otf` — Share Tech (SIL OFL, Google Fonts). Происхождение и лицензии `atom.ttf` и `text.ttf` перед публикацией нужно уточнить у владельца репозитория.
