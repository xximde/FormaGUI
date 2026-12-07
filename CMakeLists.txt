cmake_minimum_required(VERSION 3.21)

project(FormaGUI
    VERSION 2.0.0
    DESCRIPTION "Immediate-mode C GUI framework with a retained widget tree (Nuklear fork + SDL3 + OpenGL 3.3)"
    LANGUAGES C)

# --- Опции конфигурации -------------------------------------------------
#
# Библиотека собирается в двух вариантах из одного канонического списка
# production-исходников:
#   FormaGUI::Shared  — FormaGUI.dll / libFormaGUI.so (SDL3 статически внутрь);
#   FormaGUI::Static  — libFormaGUI.a (зависимости транслируются потребителю).
# Оба варианта могут сосуществовать в одной конфигурации, каждый можно
# отключить. Демо независимо выбирают вариант линковки (по умолчанию SHARED).
# Использовать SHARED и STATIC одновременно ВНУТРИ ОДНОГО ПРОЦЕССА нельзя —
# это две копии глобального состояния фреймворка.

option(FORMA_BUILD_SHARED "Build the shared library FormaGUI::Shared (FormaGUI.dll / libFormaGUI.so)" ON)
option(FORMA_BUILD_STATIC "Build the static library FormaGUI::Static (libFormaGUI.a)" ON)
option(FORMA_SDL_STATIC "Link the vendored SDL3 statically into FormaGUI (OFF: SDL3::SDL3-shared)" ON)
option(FORMA_BUILD_DEMOS "Build demo applications from demos/" ON)
option(FORMA_SANITIZE_ADDRESS "Instrument FormaGUI and tests with AddressSanitizer (toolchain support is probed)" OFF)
option(FORMA_SANITIZE_UNDEFINED "Instrument FormaGUI and tests with UndefinedBehaviorSanitizer (toolchain support is probed)" OFF)
option(FORMA_SANITIZE_LEAK "Instrument FormaGUI and tests with LeakSanitizer (toolchain support is probed)" OFF)
option(FORMA_WERROR "Treat FormaGUI warnings as errors (CI gate; fork-header exemptions are narrow)" OFF)
option(FORMA_REQUIRE_SDK_DEPS_CHECK "Fail configuration if the runtime-deps check tool (objdump/readelf) is missing (CI gate)" OFF)
# Visual Quality Lab (tests/vqlab) — строго локальный инструмент разработчика:
# исследование, диагностика и визуальная верификация графики. Не часть CI/CD,
# релизного процесса или SDK. По умолчанию OFF: серверные пайплайны не собирают
# лабораторию и не регистрируют её тесты. Локально: -DFORMA_BUILD_VQLAB=ON
# (включена в configure-пресетах windows-*).
option(FORMA_BUILD_VQLAB "Build the local Visual Quality Lab (developer-only, never used in CI/CD)" OFF)

# Сборка и тестовая обвязка рассчитаны на одно-конфигурационные генераторы
# (Ninja, Makefiles): SDK-тесты и проверка выходов ищут артефакты в
# фиксированных местах build-дерева, а multi-config (VS, Xcode) раскладывает
# их по подкаталогам конфигурации. Поддерживается выбор конфигурации через
# CMAKE_BUILD_TYPE; для multi-config генератора сборка не конфигурируется.
get_property(FORMA_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(FORMA_MULTI_CONFIG)
    message(FATAL_ERROR
        "FormaGUI supports single-config generators only (Ninja, Makefiles). "
        "Use -G Ninja and select the configuration via CMAKE_BUILD_TYPE / presets.")
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# --- Единый список production translation units -------------------------
# Источник истины один: этот список. Не дублировать его в tests/ или demos/.

set(FORMA_LIBRARY_SOURCES
    src/core/forma.c
    src/core/diag/forma_diag.c
    src/core/forma_idmap.c
    src/core/forma_namemap.c
    src/core/forma_version.c
    src/core/system/forma_system.c
    src/core/object/forma_object.c
    src/core/tree/forma_tree.c
    src/core/window/forma_window.c
    src/core/window/forma_dialog.c
    src/core/window/forma_tray.c
    src/core/overlay/forma_overlay.c
    src/core/screen/forma_screen.c
    src/core/events/forma_event.c
    src/core/focus/forma_focus.c
    src/core/scroll/forma_scroll.c
    src/core/scroll/forma_scroll_route.c
    src/core/scroll/forma_scrollbar.c
    src/core/resources/forma_font.c
    src/core/layouts/forma_box.c
    src/core/layouts/forma_float.c
    src/core/widgets/forma_widget.c
    src/core/widgets/forma_widget_events.c
    src/core/widgets/forma_text.c
    src/core/widgets/button/forma_button.c
    src/core/widgets/label/forma_label.c
    src/core/widgets/checkbox/forma_checkbox.c
    src/core/widgets/switch/forma_switch.c
    src/core/widgets/slider/forma_slider.c
    src/core/widgets/progress/forma_progress.c
    src/core/widgets/spinner/forma_spinner.c
    src/core/widgets/input/forma_input.c
    src/core/widgets/image/forma_image.c
    src/core/widgets/separator/forma_separator.c
    src/core/components/recycler/forma_recycler.c
    src/core/components/popup/forma_popup.c
    src/core/components/tooltip/forma_tooltip.c
    src/core/ui/forma_ui.c
    src/rendering/forma_nuklear_effect_bridge.c
    src/shaders/forma_gaussian_gl.c
    src/shaders/forma_window_shape_gl.c
    src/platform/forma_stb_image.c
    src/platform/glad.c
    src/platform/nuklear.c
    src/platform/sdl3.c
)

# Абсолютные пути: список используется и в tests/ (инструментированная
# сборка), где относительные пути резолвились бы от tests/, а не от корня.
set(FORMA_LIBRARY_SOURCES_ABS "")
foreach(s IN LISTS FORMA_LIBRARY_SOURCES)
    list(APPEND FORMA_LIBRARY_SOURCES_ABS "${CMAKE_CURRENT_SOURCE_DIR}/${s}")
endforeach()

# --- Санитайзеры: probe toolchain, затем INTERFACE-цель с флагами --------
# Флаги идут и в компиляцию, и в линковку каждого потребителя, поэтому
# ASan/UBSan runtime попадает в итоговый образ, а FormaGUI SHARED
# инструментируется целиком.

set(FORMA_SANITIZE_FLAGS "")
if(FORMA_SANITIZE_ADDRESS)
    list(APPEND FORMA_SANITIZE_FLAGS "-fsanitize=address")
endif()
if(FORMA_SANITIZE_UNDEFINED)
    list(APPEND FORMA_SANITIZE_FLAGS "-fsanitize=undefined")
endif()
if(FORMA_SANITIZE_LEAK)
    list(APPEND FORMA_SANITIZE_FLAGS "-fsanitize=leak")
endif()

if(FORMA_SANITIZE_FLAGS)
    include(CheckCSourceCompiles)
    string(JOIN " " FORMA_SANITIZE_FLAGS_STR ${FORMA_SANITIZE_FLAGS})
    set(CMAKE_REQUIRED_FLAGS "${FORMA_SANITIZE_FLAGS_STR}")
    check_c_source_compiles("int main(void){return 0;}" FORMA_HAVE_SANITIZERS)
    unset(CMAKE_REQUIRED_FLAGS)
    if(NOT FORMA_HAVE_SANITIZERS)
        message(FATAL_ERROR
            "Sanitizer set [${FORMA_SANITIZE_FLAGS_STR}] is not supported by this toolchain "
            "(${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}). "
            "Known limitation: MinGW-w64 GCC ships no libasan/libubsan. "
            "Disable FORMA_SANITIZE_* or use a toolchain with sanitizer runtime support.")
    endif()
    add_library(forma_sanitizers INTERFACE)
    target_compile_options(forma_sanitizers INTERFACE ${FORMA_SANITIZE_FLAGS})
    target_link_options(forma_sanitizers INTERFACE ${FORMA_SANITIZE_FLAGS})
endif()

# --- SDL3: официальный CMake из vendor/SDL -------------------------------
# SDL_INSTALL и остальные install-правила SDL автоматически выключаются,
# когда SDL добавляется через add_subdirectory (SDL3_MAINPROJECT = false),
# поэтому `cmake --install` проекта не затрагивает SDL.

if(FORMA_SDL_STATIC)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
endif()
# SDL3_test FormaGUI не использует (проверено по ссылкам targets): не собираем
# и не устанавливаем. Install-правило SDL3_test у SDL находится внутри
# if(SDL_TEST_LIBRARY), а SDL3Config умеет жить без SDL3testTargets.cmake,
# поэтому отключение безопасно.
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
# STATIC-вариант транслирует SDL3-зависимость конечному приложению, поэтому
# SDL3 должен устанавливаться рядом с FormaGUI (наш Config вызывает
# find_dependency(SDL3)); в SHARED-only конфигурации потребителям SDL не нужен.
if(FORMA_BUILD_STATIC)
    set(SDL_INSTALL ON CACHE BOOL "" FORCE)
endif()
# EXCLUDE_FROM_ALL здесь нельзя: он вырезает install-правила SDL из общего
# скрипта установки, а FormaGUI::Static обязана ставить SDL3-пакет рядом
# с собой (его требует FormaGUIConfig через find_dependency). SDL всё равно
# всегда собирается как зависимость библиотеки.
# SDL3 подключается как Git submodule (vendor/SDL, тег release-3.4.20 — см.
# .gitmodules). Автоматическое скачивание при конфигурации не выполняется.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/SDL/CMakeLists.txt")
    message(FATAL_ERROR
        "SDL3 sources not found at vendor/SDL. FormaGUI links SDL3 as a Git submodule:\n"
        "    git submodule update --init --recursive\n"
        "or clone the repository with --recurse-submodules.")
endif()
add_subdirectory(vendor/SDL)
if(FORMA_SDL_STATIC)
    set(FORMA_SDL_TARGET SDL3::SDL3-static)
else()
    set(FORMA_SDL_TARGET SDL3::SDL3-shared)
endif()

# SHARED-only сборка с динамической SDL3 не поддерживается: FormaGUI.dll
# импортировала бы SDL3.dll, а install-правила SDL в этой комбинации
# выключены (SDL_INSTALL ставится только ради статического варианта), то
# есть установленный SDK не доставляет рантайм-зависимость. Тест
# forma_sdk_deps_dll запрещает SDL3.dll в импортах FormaGUI.dll по той же
# причине. Ошибка конфигурации вместо сломанного SDK после установки.
if(FORMA_BUILD_SHARED AND NOT FORMA_BUILD_STATIC AND NOT FORMA_SDL_STATIC)
    message(FATAL_ERROR
        "FORMA_BUILD_SHARED=ON with FORMA_BUILD_STATIC=OFF requires FORMA_SDL_STATIC=ON: "
        "a shared-only FormaGUI must link SDL3 statically, otherwise the installed SDK "
        "does not deliver the SDL3.dll / libSDL3.so runtime that FormaGUI imports.")
endif()

# SDL3-static собирается без PIC; на Linux её объекты не линкуются в
# FormaGUI.so без позиционно-независимого кода. Windows x86_64 требования
# не имеет (статика SDL уже живёт в FormaGUI.dll).
if(FORMA_SDL_STATIC AND FORMA_BUILD_SHARED AND NOT WIN32)
    set_target_properties(SDL3-static PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# --- Общие флаги предупреждений и Debug-профиля --------------------------

function(forma_target_flags target)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            "$<$<CONFIG:Debug>:-O0;-g3;-fno-omit-frame-pointer;-DFORMA_THREAD_DIAG>")
        # BUILD-06 (аудит 2026-12-03): warnings как ошибки — гейт CI для
        # production-библиотек (тестовые/демо TU предупреждения видят, но не
        # валят). прежние узкие ремиссии (c23-extensions для NK_ALIGNOF,
        # unused-but-set для total_range_count) сняты: обе починены в форке
        # (__alignof__-ветка NK_ALIGNOF; явный (void) сброс счётчика),
        # исключений более нет.
        if(FORMA_WERROR AND (target STREQUAL "FormaGUI" OR target STREQUAL "FormaGUIStatic"))
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

function(forma_link_sanitizers target)
    if(TARGET forma_sanitizers)
        # $<BUILD_INTERFACE>: внутренняя INTERFACE-цель не входит в export set.
        # У STATIC-библиотеки даже PRIVATE-зависимость попадает в интерфейс
        # ($<LINK_ONLY:forma_sanitizers>) — install(EXPORT FormaGUITargets)
        # без обёртки падает с "requires target forma_sanitizers that is not
        # in any export set". В сборке флаги транслируются как раньше
        # (библиотека инструментирована, тесты получают -fsanitize в линковку),
        # в установленный SDK зависимость не попадает.
        target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:forma_sanitizers>)
    endif()
endfunction()

# Копирует рядом с exe все runtime-DLL транзитивных динамических зависимостей
# (FormaGUI.dll и — при FORMA_SDL_STATIC=OFF — SDL3.dll). Для статических
# потребителей список пуст: $<IF:$<BOOL:...>> подменяет copy_if_different на
# no-op `true`, чтобы команда не упала на пустом списке.
function(forma_copy_runtime_dlls target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${target}>>,copy_if_different,true>
                $<TARGET_RUNTIME_DLLS:${target}>
                $<TARGET_FILE_DIR:${target}>
        COMMAND_EXPAND_LISTS)
endfunction()

# --- Библиотека FormaGUI: SHARED и STATIC из одного списка исходников ----
# Отдельная компиляция исходников для каждого варианта разрешена и нужна:
# SHARED определяет FORMA_BUILD (dllexport/visibility), STATIC — FORMA_STATIC
# (без экспортно-импортных декораций). OBJECT-библиотеки не используются.

if(FORMA_BUILD_SHARED)
    add_library(FormaGUI SHARED ${FORMA_LIBRARY_SOURCES_ABS})
    add_library(FormaGUI::Shared ALIAS FormaGUI)
    # Обратная совместимость со старыми потребителями.
    add_library(FormaGUI::FormaGUI ALIAS FormaGUI)

    target_include_directories(FormaGUI
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/includes>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            # Внутренние заголовки подключаются как "core/…/*.h" от корня src/.
            ${CMAKE_CURRENT_SOURCE_DIR}/src)

    target_compile_definitions(FormaGUI PRIVATE FORMA_BUILD)

    # SDL3 и GL прячутся внутрь DLL: потребителям ничего из этого не нужно.
    # На non-Windows добавляется libm: математика FormaGUI (round/floor/exp)
    # иначе даёт undefined reference, когда SDL3 линкуется динамически и её
    # интерфейс не тянет libm (тот же контракт, что у FormaGUIStatic ниже).
    target_link_libraries(FormaGUI
        PRIVATE
            ${FORMA_SDL_TARGET}
            $<$<PLATFORM_ID:Windows>:opengl32>
            $<$<NOT:$<PLATFORM_ID:Windows>>:GL;m>)

    forma_link_sanitizers(FormaGUI)
    forma_target_flags(FormaGUI)

    # ELF (clang на Linux): рантайм санитайзеров встраивается только в exe —
    # в -shared идёт лишь asan_static-клей, __asan_*/__ubsan_* остаются UND в
    # .so и разрешаются из инструментированного exe (--export-dynamic).
    # Не-инструментированный потребитель .so падает на линковке с undefined
    # reference to __asan_init, поэтому флаги экспортируются в интерфейс —
    # как у FormaGUIStatic. PE (Windows): рантайм целиком внутри
    # FormaGUI.dll, потребителю флаги не нужны (и вредны: линковка потянула
    # бы clangrt-dll, которой нет в deployment потребителя). Экспорт только
    # в sanitize-сборке: Release SDK не навязывает потребителю ничего.
    if(TARGET forma_sanitizers AND NOT WIN32)
        target_compile_options(FormaGUI INTERFACE ${FORMA_SANITIZE_FLAGS})
        target_link_options(FormaGUI INTERFACE ${FORMA_SANITIZE_FLAGS})
    endif()

    # GCC резолвит _Thread_local через emutls: без этого флага FormaGUI.dll
    # импортирует libgcc_s_seh-1.dll (единственный сторонний runtime), а .so
    # получает libgcc_s.so.1 в DT_NEEDED. Флаг PRIVATE: политика линковки
    # потребителя не затрагивается.
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_link_options(FormaGUI PRIVATE -static-libgcc)
    endif()

    # Windows: рантайм-артефакт называется FormaGUI.dll (MinGW по умолчанию
    # добавляет префикс "lib" даже к DLL). На non-Windows остаётся libFormaGUI.so.
    if(WIN32)
        set_target_properties(FormaGUI PROPERTIES PREFIX "")
    endif()

    set_target_properties(FormaGUI PROPERTIES
        C_VISIBILITY_PRESET hidden
        OUTPUT_NAME FormaGUI
        EXPORT_NAME Shared
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR})
endif()

if(FORMA_BUILD_STATIC)
    add_library(FormaGUIStatic STATIC ${FORMA_LIBRARY_SOURCES_ABS})
    add_library(FormaGUI::Static ALIAS FormaGUIStatic)

    target_include_directories(FormaGUIStatic
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/includes>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src)

    # FORMA_STATIC убирает dllexport/dllimport и у самой библиотеки, и у
    # статических потребителей, поэтому PUBLIC.
    target_compile_definitions(FormaGUIStatic PUBLIC FORMA_STATIC)

    # Статическая библиотека обязана транслировать зависимости конечному
    # приложению: SDL3 (статический), GL и системные библиотеки SDL. На
    # non-Windows добавляется libm: математика FormaGUI (exp в шейдере
    # гауссова блюра, round/floor в отрисовке) иначе даёт неустранимый
    # undefined reference to exp@GLIBC, когда SDL3 линкуется динамически и
    # её интерфейс не тянет libm ("DSO missing from command line"). На
    # Windows математические функции живут в msvcrt — отдельной библиотеки
    # нет.
    target_link_libraries(FormaGUIStatic
        PUBLIC
            ${FORMA_SDL_TARGET}
            $<$<PLATFORM_ID:Windows>:opengl32>
            $<$<NOT:$<PLATFORM_ID:Windows>>:GL;m>)

    forma_link_sanitizers(FormaGUIStatic)
    forma_target_flags(FormaGUIStatic)

    # Сами флаги (не ссылка на внутреннюю forma_sanitizers — таргет не входит
    # в export set) экспортируются потребителю SDK: потребитель сборки с
    # ASan/UBSan обязан инструментировать свой код и линковать рантайм, иначе
    # линковка падает с undefined __asan_*. Для Static это верно и на PE, и на
    # ELF (undefined __asan_* есть в .a в обоих случаях); для Shared флаги
    # экспортируются в его блоке выше и только на ELF.
    if(TARGET forma_sanitizers)
        target_compile_options(FormaGUIStatic INTERFACE ${FORMA_SANITIZE_FLAGS})
        target_link_options(FormaGUIStatic INTERFACE ${FORMA_SANITIZE_FLAGS})
    endif()

    # Windows: импорт-библиотека SHARED-варианта называется
    # libFormaGUI.dll.a; у статической .a собственное имя, чтобы ни при
    # каком генераторе имена не столкнулись. На non-Windows — libFormaGUI.a.
    set_target_properties(FormaGUIStatic PROPERTIES
        C_VISIBILITY_PRESET hidden
        EXPORT_NAME Static
        # PIC по умолчанию: статическую libFormaGUI.a потребитель вправе
        # линковать в свой shared-объект (Linux без -fPIC падает на линковке).
        # На PE флаг безвреден.
        POSITION_INDEPENDENT_CODE ON)
    if(WIN32)
        set_target_properties(FormaGUIStatic PROPERTIES OUTPUT_NAME FormaGUIStatic)
    endif()
endif()

# --- Демо и тесты ---------------------------------------------------------
# Только для верхнеуровневой сборки. Когда FormaGUI подключается как
# подпроект (add_subdirectory / FetchContent), PROJECT_IS_TOP_LEVEL=FALSE:
# демо и тесты в сборку потребителя не попадают, а include(CTest) не
# выполняется — BUILD_TESTING родительского проекта FormaGUI не задаёт и
# не меняет.

if(FORMA_BUILD_DEMOS AND PROJECT_IS_TOP_LEVEL)
    add_subdirectory(demos)
endif()

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()

# --- Install: публичный пакет FormaGUI ------------------------------------
# Публичный API — заголовки src/includes/forma; внутренних типов Nuklear,
# GLAD и SDL в публичных заголовках нет, поэтому потребителям достаточно
# include/forma. Экспорт содержит только включённые варианты (EXPORT_NAME
# задаёт имена FormaGUI::Shared / FormaGUI::Static).

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(FORMA_INSTALL_TARGETS "")
if(FORMA_BUILD_SHARED)
    list(APPEND FORMA_INSTALL_TARGETS FormaGUI)
endif()
if(FORMA_BUILD_STATIC)
    list(APPEND FORMA_INSTALL_TARGETS FormaGUIStatic)
endif()

install(TARGETS ${FORMA_INSTALL_TARGETS} EXPORT FormaGUITargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(DIRECTORY src/includes/forma/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/forma
    FILES_MATCHING PATTERN "*.h")

set(FORMA_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/FormaGUI")

install(EXPORT FormaGUITargets
    FILE FormaGUITargets.cmake
    NAMESPACE FormaGUI::
    DESTINATION ${FORMA_INSTALL_CMAKEDIR})

# Флаги подставляются в FormaGUIConfig: FORMA_CONFIG_HAS_STATIC включает
# find_dependency(SDL3) для потребителей FormaGUI::Static; FORMA_CONFIG_SDL_
# STATIC указывает, на какую импортированную цель SDL3 ссылается INTERFACE
# (SDL3::SDL3-static или SDL3::SDL3-shared) — конфиг проверяет наличие
# именно её и не переопределяет SDL3-цели, уже определённые потребителем.
if(FORMA_BUILD_STATIC)
    set(FORMA_CONFIG_HAS_STATIC TRUE)
    set(FORMA_CONFIG_SDL_STATIC "${FORMA_SDL_STATIC}")
endif()
# BUILD-15: consumer-конфигурация сопоставляется с единственной собранной.
set(FORMA_CONFIG_BUILD_TYPE "${CMAKE_BUILD_TYPE}")

configure_package_config_file(
    cmake/FormaGUIConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/FormaGUIConfig.cmake"
    INSTALL_DESTINATION ${FORMA_INSTALL_CMAKEDIR})

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/FormaGUIConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/FormaGUIConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/FormaGUIConfigVersion.cmake"
    DESTINATION ${FORMA_INSTALL_CMAKEDIR})

# --- CPack: дистрибутив SDK -----------------------------------------------
# `cpack` пакует ровно то, что ставит `cmake --install`: публичные заголовки,
# SHARED/STATIC, CMake-пакет (с SDL3 для статических потребителей) и
# runtime-DLL. Install-правил для исходников, тестов и демок не существует,
# поэтому в архив они попасть не могут.
# Файл: FormaGUI-<версия>-<система>-<архитектура>.zip / .tar.gz

if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()

string(TOLOWER "${CMAKE_SYSTEM_NAME}" FORMA_CPACK_SYSTEM)
set(CPACK_PACKAGE_NAME "FormaGUI")
set(CPACK_PACKAGE_VENDOR "FormaGUI project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "FormaGUI C17 SDK: immediate-mode GUI framework with a retained widget tree (Nuklear fork + SDL3 + OpenGL 3.3)")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_FILE_NAME
    "FormaGUI-${PROJECT_VERSION}-${FORMA_CPACK_SYSTEM}-${CMAKE_SYSTEM_PROCESSOR}")

# CPack — упаковка SDK FormaGUI: операция верхнеуровневой сборки. В роли
# подпроекта FormaGUI не создаёт package-цели в проекте потребителя.
if(PROJECT_IS_TOP_LEVEL)
    include(CPack)
endif()
