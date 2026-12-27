# Тесты FormaGUI. Два класса потребителей — по архитектурному дополнению:
#
# 1. Black-box: линкуются с FormaGUI::FormaGUI и в рантайме грузят
#    FormaGUI.dll как обычное приложение. Используют только публичные
#    заголовки <forma/forma.h>.
#    (Проверено эмпирически: компиляция -Isrc/includes + nm -u против
#    111-символьного списка экспорта DLL не даёт внутренних символов.)
#
# 2. White-box (единственное допустимое исключение): линкуются со
#    статической инструментированной копией library-исходников
#    (forma_test_instrumented), собранной здесь же, в tests/, с FORMA_BUILD,
#    внутренними заголовками src/ и внутренними хуками аллокатора.
#    DLL внутренних символов не экспортирует, поэтому такие проверки
#    возможны только через инструментированную сборку. Копия production-
#    кода существует ТОЛЬКО внутри tests/ и никогда не попадает ни в
#    библиотеку, ни в демо, ни в install.

# Оси F/G (FORMA_SIZE_FN_SECTIONS / _NOUNWIND): COMPILE_OPTIONS на TU Nuklear
# задаётся в корневом CMakeLists, но source-свойства действуют только в своей
# директории. Тестовые копии библиотечных источников (forma_test_shared,
# forma_test_instrumented, …) компилируют тот же файл отсюда, поэтому обязаны
# получить те же флаги — иначе батарея верифицирует codegen, которого нет в
# релизном архиве. Пустая переменная = оси выключены, поведение не меняется.
if(FORMA_SIZE_FN_COMPILE_OPTIONS)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/platform/nuklear.c"
        PROPERTIES COMPILE_OPTIONS "${FORMA_SIZE_FN_COMPILE_OPTIONS}")
endif()

# --- Black-box: тестирование DLL как реального потребителя ----------------
# Классификация эмпирическая: чёрно-ящичный тест не включает ни внутренних
# заголовков src/, ни SDL3/SDL.h — только <forma/forma.h> и libc.
# Требуют SHARED-вариант; без него эти тесты пропускаются.


if(FORMA_BUILD_SHARED)
#    Тестовая SHARED-копия библиотеки (те же источники) собирается с
#    FORMA_TEST_WINDOWS_HIDDEN, поэтому окна тестов создаются скрытыми.
#    Production-DLL (FormaGUI.dll) остаётся без тестовых определений.
add_library(forma_test_shared SHARED ${FORMA_LIBRARY_SOURCES_ABS})
target_include_directories(forma_test_shared
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src/includes>
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(forma_test_shared PRIVATE
    FORMA_BUILD FORMA_TEST_WINDOWS_HIDDEN)
target_link_libraries(forma_test_shared PRIVATE
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
forma_target_flags(forma_test_shared)
forma_link_sanitizers(forma_test_shared)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_link_options(forma_test_shared PRIVATE -static-libgcc)
endif()
if(WIN32)
    set_target_properties(forma_test_shared PROPERTIES PREFIX "")
endif()
set_target_properties(forma_test_shared PROPERTIES C_VISIBILITY_PRESET hidden)
endif()

# --- White-box: инструментированная статическая сборка (исключение) -------

add_library(forma_test_instrumented STATIC ${FORMA_LIBRARY_SOURCES_ABS})
target_include_directories(forma_test_instrumented PUBLIC
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src")
# FORMA_BUILD нужен и тестовым TU: публичный API тогда вызывается напрямую,
# а не через dllimport-транспортиры, которых у статической сборки нет.
# FORMA_TEST_WINDOWS_HIDDEN: окна тестов создаются сразу скрытыми
# (SDL_WINDOW_HIDDEN в forma_platform_window_create) — без вспышки и
# перехвата фокуса; production-сборки макрос никогда не задают.
target_compile_definitions(forma_test_instrumented PUBLIC
    FORMA_BUILD FORMA_TEST_WINDOWS_HIDDEN)
target_link_libraries(forma_test_instrumented PUBLIC
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
forma_target_flags(forma_test_instrumented)
# Инструментирование копии production-кода должно совпадать с FormaGUI,
# иначе бело-ящичные тесты линкуют инструментированные TU вперемешку
# с неинструментированными.
forma_link_sanitizers(forma_test_instrumented)

#    Копия библиотеки с shim-механикой fault injection (FORMA_TEST_ALLOC_SHIM
#    + force-include forma_alloc_shim.h): все malloc/calloc/realloc/free
#    библиотеки перенаправлены в хуки теста. Заменяет линкерную -Wl,--wrap:
#    совместима с ASan-интерцептором, переносима на любой фронтенд и не
#    учитывает аллокации SDL (SDL собирается без шима) — регионы отказов
#    и live-балансы детерминированы. Существующие потребители
#    forma_test_instrumented продолжают линковаться без шима.
add_library(forma_test_instrumented_oom STATIC ${FORMA_LIBRARY_SOURCES_ABS})
target_include_directories(forma_test_instrumented_oom PUBLIC
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(forma_test_instrumented_oom PUBLIC
    FORMA_BUILD FORMA_TEST_ALLOC_SHIM FORMA_TEST_WINDOWS_HIDDEN)
target_compile_options(forma_test_instrumented_oom PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/forma_alloc_shim.h>
    $<$<C_COMPILER_ID:MSVC>:/FI${CMAKE_CURRENT_SOURCE_DIR}/forma_alloc_shim.h>)
target_link_libraries(forma_test_instrumented_oom PUBLIC
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
forma_target_flags(forma_test_instrumented_oom)
forma_link_sanitizers(forma_test_instrumented_oom)

#    Проверено эмпирически по #include: остальные 21 тест используют
#    внутренние заголовки src/ (типы/хуки аллокатора) и/или <SDL3/SDL.h>
#    для инжекции событий, поэтому чёрно-ящичными быть не могут.

#    После фазы B (tools/migrate_test_suites.py) plain-whitebox
#    сценарии консолидированы в тематические suite-exe
#    (suites/suites.cmake). Вне консолидации остались носители с
#    собственным глобальным состоянием: bench_gaussian (bench-контур,
#    STATE_CHECK-гейты) и test_font_kerning (TU определяет
#    NK_IMPLEMENTATION поверх линковки с forma_test_instrumented —
#    теневой archive-pull механизм не переносим в общий exe).
set(FORMA_TESTS_WHITEBOX
    bench_gaussian
    test_font_kerning
)
foreach(t IN LISTS FORMA_TESTS_WHITEBOX)
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} PRIVATE forma_test_instrumented)
    forma_target_flags(${t})
    forma_link_sanitizers(${t})
    # SDL3.dll при FORMA_SDL_STATIC=OFF приходит через PUBLIC-зависимость
    # forma_test_instrumented; при статической SDL список пуст (no-op).
    forma_copy_runtime_dlls(${t})
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(${t} PROPERTIES TIMEOUT 300)
endforeach()

# Кернинг-тесты на проприетарных фикстурах (fonts/atom.ttf, fonts/text.ttf —
# не в git): отсутствие файла даёт exit 77 = SKIP, реальные отказы — FAIL.
set_tests_properties(test_font_kerning PROPERTIES SKIP_RETURN_CODE 77)

# --- Фаза B: консолидация plain-whitebox сценариев в suite-exe -------
# Сгенерировано tools/migrate_test_suites.py. Контракт: один ctest-
# вход на сценарий через 'suite_<x> --single <имя>' (каждый сценарий
# в собственном процессе), тела сценариев байт-в-байт прежние.
include(${CMAKE_CURRENT_SOURCE_DIR}/suites/suites.cmake)

# Санайтайзер-контур платит за стену suite-* прогоном, а не кодом (CI 26.12,
# run 140399119876). Windows-ASAN к windows-RELEASE по тому же коду: suite_widget
# 179.22/53.31, suite_layout 198.22/57.70, suite_scroll 259.47/82.32, suite_gfx
# 70.18/21.69, suite_oom 337.01/105.90 - множитель 3.0-3.5. Тот же ASAN-контур на
# windows-раннере (Mesa llvmpipe) к linux-раннеру: suite_widget 179.22/26.37,
# suite_scroll 259.47/33.15, suite_popup 135.04/16.21 - множитель 6.8-8.3. Отсюда
# линейная оценка по фактически пройденным подсценам: suite_window 7 из 17 за
# 300 с (~729 с), suite_event 9 из 17 за 300 с (~567 с). Обе подсцены финишировали
# с PASS - потолок отсекает прогон по времени, а не по зависанию, и те же suite
# целиком проходят в windows-release (suite_window 207.84, suite_event 145.62).
# 1200 с = ~1.6x над наихудшей экстраполяцией; значение уже используется в
# репозитории для forma_sdk_sdl_seed_*/forma_sdk_matrix_dynamic_sdl. Потолок
# поднимается только для инструментированного контура: зависание по-прежнему
# падает, просто на 1200 с, а не на 300.
if(FORMA_SANITIZE_ADDRESS OR FORMA_SANITIZE_UNDEFINED)
    get_property(FORMA_SUITE_TIMEOUT_TESTS DIRECTORY PROPERTY TESTS)
    foreach(_forma_timeout_test ${FORMA_SUITE_TIMEOUT_TESTS})
        if(_forma_timeout_test MATCHES "^suite_")
            set_tests_properties(${_forma_timeout_test} PROPERTIES TIMEOUT 1200)
        endif()
    endforeach()
endif()





#    Аудит ABI шима (закрытие задачи проверки force-include): probe-TU,
#    собранный с FORMA_TEST_ALLOC_SHIM и force-include forma_alloc_shim.h
#    ровно тем же механизмом, что у forma_test_instrumented_oom, вычисляет
#    решётку sizeof/offsetof ключевых структур (nk_allocator, nk_context,
#    FormaWindow, FormaWidget, ...) и сравнивается в рантайме с тем же
#    вычислением в TU без шима. Расхождение = макросы malloc/calloc/realloc/
#    free создают различия layout/ABI между TU библиотеки. SDL для probe
#    не нужен: заголовочное замыкание не тянет SDL3/SDL.h.
add_library(forma_test_abi_shim_probe OBJECT test_alloc_shim_abi_shim.c)
target_include_directories(forma_test_abi_shim_probe PRIVATE
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(forma_test_abi_shim_probe PRIVATE FORMA_BUILD FORMA_TEST_ALLOC_SHIM)
target_compile_options(forma_test_abi_shim_probe PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/forma_alloc_shim.h>
    $<$<C_COMPILER_ID:MSVC>:/FI${CMAKE_CURRENT_SOURCE_DIR}/forma_alloc_shim.h>)
forma_target_flags(forma_test_abi_shim_probe)
forma_link_sanitizers(forma_test_abi_shim_probe)

add_executable(test_alloc_shim_abi
    test_alloc_shim_abi.c
    test_alloc_shim_abi_plain.c
    $<TARGET_OBJECTS:forma_test_abi_shim_probe>)
target_include_directories(test_alloc_shim_abi PRIVATE
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(test_alloc_shim_abi PRIVATE FORMA_BUILD)
forma_target_flags(test_alloc_shim_abi)
forma_link_sanitizers(test_alloc_shim_abi)
add_test(NAME test_alloc_shim_abi COMMAND test_alloc_shim_abi WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_alloc_shim_abi PROPERTIES TIMEOUT 300)

# Tooltip ownership (suite_oom) и measure-кэш (suite_oom): oom-носители
# консолидированы в фазе C через forma_test_fixture — см. suites.cmake.

# --- Контроль detection санитайзеров в джобе --------------------------------
# Дочерние режимы того же бинарника порождают утечку приложения /
# heap-buffer-overflow / невыровненную загрузку, родитель требует сигнатуру
# в выводе. Зелёный тест доказывает, что в окружении джобы LSan/ASan/UBSan
# реально работают (обнаружение не отключено молча) — страж «зелёной, но
# слепой» sanitizer-джобы. Регистрируется только в Linux sanitizer-сборках
# (Windows: нет LSan; gcc-пресеты: без LSan).
#
# Прежняя связка (P1 §6): внешний reproduce-канарейка test_sdl_gl_external_repro
# + tests/sanitizers/lsan_mesa.supp подавляли известную Mesa-утечку
# libGLX_mesa. На ubuntu-24.04 (прогон 26.12) утечка
# не воспроизводится — канарейка по собственному контракту потребовала снять
# подавление; Mesa-suppression удалено целиком. Единственное оставшееся
# подавление — tests/sanitizers/lsan_sdl_gtk.supp (решение владельца 26.12,
# прогон 140298082292): ровно один внешний кадр atk_bridge_adaptor_init under
# SDL_CreateTray→InitGtk (designed-on-exit в at-spi2, 56 Б/процесс). Wiring —
# LSAN_OPTIONS в Linux-джобе CI. Утечки собственного кода (forma_*, nk_*,
# SDL-логика выше GTK-init) по-прежнему красят батарею; факт работы LSan
# подтверждает этот же test_lsan_control.
if(NOT WIN32 AND FORMA_SANITIZE_ADDRESS)
    add_executable(test_lsan_control test_lsan_control.c)
    forma_target_flags(test_lsan_control)
    forma_link_sanitizers(test_lsan_control)
    add_test(NAME test_lsan_control
        COMMAND test_lsan_control
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_lsan_control PROPERTIES TIMEOUT 120)
endif()

# --- B02: переносимый свип отказов аллокатора — сценарий в suite_oom -------
# (фаза C: exe консолидирован через forma_test_fixture, см. suites.cmake;
# WIN32-флаги статичного образа для addr2line-атрибуции переехали на
# suite_oom.)

# MC6: свип отказов measure cache идёт через основной test_alloc_sweep:
# forma_test_instrumented_oom компилирует production-кэш (persistent, MC5),
# включая его аллоцирующие пути (calloc таблицы в begin, рост по давлению).
# Отдельных вариантных свипов больше нет — экспериментальные варианты
# кэша удалены из дерева после выбора победителя.

# Popup ownership и tray-доставка — сценарии в suite_oom (фаза C).

# --- D13 (SONUS): строгий C17 для пустых config-макросов ---------------------
# Отдельная цель с C_EXTENSIONS OFF (-std=c17, без GNU-расширений) и
# -Werror=pedantic: forma_popup_config()/forma_tray_config() без аргументов
# обязаны компилироваться (пустые {} недопустимы до C23; фикс - ведущий
# designated-член forma_reserved). Проверка выполняется компиляцией цели;
# рантайм подтверждает нулевой дефолт раскрытия.

add_executable(test_config_macros_strict test_config_macros_strict.c)
target_link_libraries(test_config_macros_strict PRIVATE forma_test_instrumented)
forma_target_flags(test_config_macros_strict)
forma_link_sanitizers(test_config_macros_strict)
set_target_properties(test_config_macros_strict PROPERTIES C_EXTENSIONS OFF)
target_compile_options(test_config_macros_strict PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Werror=pedantic>)
forma_copy_runtime_dlls(test_config_macros_strict)
add_test(NAME test_config_macros_strict
    COMMAND test_config_macros_strict
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_config_macros_strict PROPERTIES TIMEOUT 60)

# --- B02: бенчмарк-харнес W01-W14 (вручную, вне стандартной сборки) ---------
# D5 (2026-12-17): исследовательские бенчмарки выведены из default ALL —
# цель собирается явно: cmake --build --target bench_forma. Времена зависят
# от машины; в CTest не регистрируется.
add_executable(bench_forma EXCLUDE_FROM_ALL bench_forma.c)
target_link_libraries(bench_forma PRIVATE forma_test_instrumented_oom)
forma_target_flags(bench_forma)
forma_link_sanitizers(bench_forma)
target_compile_definitions(bench_forma PRIVATE
    BENCH_BUILD_TYPE="${CMAKE_BUILD_TYPE}" BENCH_COMPILER="${CMAKE_C_COMPILER_ID}")
forma_copy_runtime_dlls(bench_forma)

# B3: bench_forma на pre-B1 конфигурации measure cache удалён вместе со
# STATIC/dm4096 веткой кэша (MC5: production — persistent; baseline-числа
# зафиксированы в отчётах аудита B1/B3). W01-W14 workloads живут в
# bench_forma.c и работают против production-конфигурации.

# B3: idle CPU (GetProcessTimes), аллокации steady-state кадра (shim-хуки),
# стоимость lifecycle шрифтов/атласа. Ручной запуск из корня в Release.
# D5: вне default ALL (см. bench_forma).
add_executable(bench_b3 EXCLUDE_FROM_ALL bench_b3.c)
target_link_libraries(bench_b3 PRIVATE forma_test_instrumented_oom)
forma_target_flags(bench_b3)
forma_link_sanitizers(bench_b3)
forma_copy_runtime_dlls(bench_b3)

# --- Этап 2 (FloatWin): стоимость спутников. Ручной запуск из корня в
# Release; в CTest не регистрируется (времена зависят от машины). RSS -
# GetProcessMemoryInfo (psapi на Windows) / getrusage.
add_executable(bench_floatwin EXCLUDE_FROM_ALL bench_floatwin.c)
target_link_libraries(bench_floatwin PRIVATE forma_test_instrumented
    $<$<PLATFORM_ID:Windows>:psapi>)
forma_target_flags(bench_floatwin)
forma_link_sanitizers(bench_floatwin)
forma_copy_runtime_dlls(bench_floatwin)

# --- FONT-04: замер стоимости покрытия Unicode-диапазонов. Ручной запуск
# из корня репозитория, в CTest не регистрируется: времена зависят от машины.
add_executable(bench_font_ranges EXCLUDE_FROM_ALL bench_font_ranges.c)
target_link_libraries(bench_font_ranges PRIVATE forma_test_instrumented)
forma_target_flags(bench_font_ranges)
forma_link_sanitizers(bench_font_ranges)
forma_copy_runtime_dlls(bench_font_ranges)

# --- Phase 2: стоимость диагностики в горячих путях. Ручной запуск из корня
# репозитория в Release-сборке, в CTest не регистрируется.
add_executable(bench_diag_phase2 EXCLUDE_FROM_ALL bench_diag_phase2.c)
target_link_libraries(bench_diag_phase2 PRIVATE forma_test_instrumented)
forma_target_flags(bench_diag_phase2)
forma_link_sanitizers(bench_diag_phase2)
forma_copy_runtime_dlls(bench_diag_phase2)

# --- B1: бенчмарк measure-кэша против production-конфигурации (persistent,
# MC5). Кэш компил-таймовый, но production-вариант один — библиотека
# собирается с дефолтными определениями. Ручной запуск из Release-каталога:
#   bench_measure_cache_measure [N...]
#   bench_measure_cache_measure_matrix [N...] [--scenarios 0-17]
# В CTest не регистрируется: времена зависят от машины.
function(forma_add_measure_cache_bench name)
    set(lib forma_measure_cache_lib_${name})
    set(exe bench_measure_cache_${name})
    # D5: бенчмарк measure-кэша = полная 43-TU копия библиотеки; из default
    # ALL (цель собирается явно). Единственная копия вне миграции (§9).
    add_library(${lib} EXCLUDE_FROM_ALL STATIC ${FORMA_LIBRARY_SOURCES_ABS})
    target_include_directories(${lib} PUBLIC
        "${PROJECT_SOURCE_DIR}/src/includes"
        "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(${lib} PUBLIC
        FORMA_BUILD FORMA_TEST_WINDOWS_HIDDEN ${ARGN})
    target_link_libraries(${lib} PUBLIC
        ${FORMA_SDL_TARGET}
        $<$<PLATFORM_ID:Windows>:opengl32>
        $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
    forma_target_flags(${lib})
    forma_link_sanitizers(${lib})
    add_executable(${exe} EXCLUDE_FROM_ALL bench_measure_cache.c)
    target_compile_definitions(${exe} PRIVATE FORMA_BENCH_CONFIG_NAME="${name}")
    target_link_libraries(${exe} PRIVATE ${lib})
    forma_target_flags(${exe})
    forma_link_sanitizers(${exe})
    forma_copy_runtime_dlls(${exe})
    add_executable(${exe}_matrix EXCLUDE_FROM_ALL bench_measure_matrix.c)
    target_compile_definitions(${exe}_matrix PRIVATE FORMA_BENCH_CONFIG_NAME="${name}")
    target_link_libraries(${exe}_matrix PRIVATE ${lib})
    forma_target_flags(${exe}_matrix)
    forma_link_sanitizers(${exe}_matrix)
    forma_copy_runtime_dlls(${exe}_matrix)
endfunction()

forma_add_measure_cache_bench(measure)

# --- B2: end-to-end бенчмарк Gaussian backdrop-эффектов (K=1..32 панелей).
# Ручной запуск из Release-каталога. D5: вне default ALL.
add_executable(bench_gaussian_effects EXCLUDE_FROM_ALL bench_gaussian_effects.c)
target_link_libraries(bench_gaussian_effects PRIVATE forma_test_instrumented)
forma_target_flags(bench_gaussian_effects)
forma_link_sanitizers(bench_gaussian_effects)
forma_copy_runtime_dlls(bench_gaussian_effects)

# --- Автономные Nuklear-тесты: только заголовок форка, без API FormaGUI ---
# D7 (перепроектирование fork-класса, 2026-12-17): конфигурации всех 26
# тестов идентичны (общий nuklear_config.h, без по-тестовых NK_*-переопределений),
# но 11 тестов вызывают NK_INTERN-функции форка (static-видимость) и обязаны
# держать имплементацию в своём TU. Остальные 15 берут её из общего TU.
set(TEST_FORK_SHARED_IMPL
    test_font_atlas_overflow test_style_stack_stress test_nuklear_short_domain
    test_buffer_used_bytes test_nuklear_text_pixel_round
    test_nuklear_a01_userdata_relocation test_nuklear_a02_build_before_begin
    test_nuklear_a03_utf_boundary test_nuklear_a08_input_spill
    test_nuklear_a09_keyed_edit_gc test_nuklear_a10_rect_radius
    test_nuklear_a12_no_input_movable test_nuklear_a13_text_clamp
    test_nuklear_convert_alloc_failures)
set(TEST_FORK_OWN_IMPL
    test_rect_pixel_snap test_nuklear_kern_paths test_nuklear_lay15_gate
    test_nuklear_float_geometry
    test_nuklear_b01_clamp_linear test_nuklear_b03_vertex_fast
    test_nuklear_b05_add_clip test_nuklear_b04_add_text_batch
    test_nuklear_opt01_add_text_cull test_nuklear_b08_atlas_alpha8
    test_nuklear_b09_locate_coord test_nuklear_p1_color_alpha)

add_library(nuklear_fork_impl OBJECT nuklear_fork_impl.c)
target_include_directories(nuklear_fork_impl PRIVATE
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
forma_target_flags(nuklear_fork_impl)
forma_link_sanitizers(nuklear_fork_impl)

foreach(t ${TEST_FORK_SHARED_IMPL} ${TEST_FORK_OWN_IMPL})
    add_executable(${t} ${t}.c)
    target_include_directories(${t} PRIVATE
        "${PROJECT_SOURCE_DIR}/src/includes"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    forma_target_flags(${t})
    forma_link_sanitizers(${t})
    if(t IN_LIST TEST_FORK_SHARED_IMPL)
        target_link_libraries(${t} PRIVATE nuklear_fork_impl)
    endif()
    if(NOT WIN32)
        target_link_libraries(${t} PRIVATE m)
    endif()
endforeach()

add_test(NAME test_font_atlas_overflow
    COMMAND test_font_atlas_overflow
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_style_stack_stress_static
    COMMAND test_style_stack_stress new-static 2
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_style_stack_stress_scroll
    COMMAND test_style_stack_stress new-scroll 2 300
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_short_domain
    COMMAND test_nuklear_short_domain
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_buffer_used_bytes
    COMMAND test_buffer_used_bytes
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_text_pixel_round
    COMMAND test_nuklear_text_pixel_round
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_rect_pixel_snap
    COMMAND test_rect_pixel_snap
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_float_geometry
    COMMAND test_nuklear_float_geometry
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a01_userdata_relocation
    COMMAND test_nuklear_a01_userdata_relocation
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a02_build_before_begin
    COMMAND test_nuklear_a02_build_before_begin
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a03_utf_boundary
    COMMAND test_nuklear_a03_utf_boundary
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a08_input_spill
    COMMAND test_nuklear_a08_input_spill
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_lay15_gate
    COMMAND test_nuklear_lay15_gate
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a09_keyed_edit_gc
    COMMAND test_nuklear_a09_keyed_edit_gc
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a10_rect_radius
    COMMAND test_nuklear_a10_rect_radius
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a12_no_input_movable
    COMMAND test_nuklear_a12_no_input_movable
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_a13_text_clamp
    COMMAND test_nuklear_a13_text_clamp
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_b01_clamp_linear
    COMMAND test_nuklear_b01_clamp_linear
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_kern_paths
    COMMAND test_nuklear_kern_paths
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_nuklear_kern_paths PROPERTIES SKIP_RETURN_CODE 77)
add_test(NAME test_nuklear_b03_vertex_fast
    COMMAND test_nuklear_b03_vertex_fast
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_b05_add_clip
    COMMAND test_nuklear_b05_add_clip
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_b04_add_text_batch
    COMMAND test_nuklear_b04_add_text_batch
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_opt01_add_text_cull
    COMMAND test_nuklear_opt01_add_text_cull
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_b08_atlas_alpha8
    COMMAND test_nuklear_b08_atlas_alpha8
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_b09_locate_coord
    COMMAND test_nuklear_b09_locate_coord
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_convert_alloc_failures
    COMMAND test_nuklear_convert_alloc_failures
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
add_test(NAME test_nuklear_p1_color_alpha
    COMMAND test_nuklear_p1_color_alpha
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_font_atlas_overflow test_style_stack_stress_static
    test_style_stack_stress_scroll test_nuklear_short_domain test_buffer_used_bytes
    test_nuklear_text_pixel_round test_rect_pixel_snap test_nuklear_float_geometry test_nuklear_a01_userdata_relocation
    test_nuklear_a02_build_before_begin test_nuklear_a03_utf_boundary
    test_nuklear_a08_input_spill test_nuklear_a09_keyed_edit_gc
    test_nuklear_a10_rect_radius test_nuklear_a12_no_input_movable test_nuklear_a13_text_clamp
    test_nuklear_b01_clamp_linear
    test_nuklear_b03_vertex_fast
    test_nuklear_b05_add_clip
    test_nuklear_b04_add_text_batch
    test_nuklear_opt01_add_text_cull
    test_nuklear_b08_atlas_alpha8
    test_nuklear_b09_locate_coord
    test_nuklear_convert_alloc_failures
    test_nuklear_p1_color_alpha PROPERTIES TIMEOUT 300)

# --- A07: бэкенд-тест владельцев логических ключей (SDL3) -------------------
# TU сам определяет GLAD_GL_IMPLEMENTATION (ровно один на программу) и
# заглушки моста эффектов. SDL_KeyboardEvent собирается вручную и скармливается
# nk_sdl3_handle_event: key-путь SDL-функций не вызывает, поэтому SDL/GL не
# инициализируются, окно не нужно.
add_executable(test_nuklear_sdl3_key_owners test_nuklear_sdl3_key_owners.c)
target_include_directories(test_nuklear_sdl3_key_owners PRIVATE
    "${PROJECT_SOURCE_DIR}/src/includes"
    "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
target_link_libraries(test_nuklear_sdl3_key_owners PRIVATE
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
forma_target_flags(test_nuklear_sdl3_key_owners)
forma_link_sanitizers(test_nuklear_sdl3_key_owners)
# SDL3.dll при FORMA_SDL_STATIC=OFF приходит через INTERFACE SDL3::SDL3-static.
forma_copy_runtime_dlls(test_nuklear_sdl3_key_owners)
add_test(NAME test_nuklear_sdl3_key_owners
    COMMAND test_nuklear_sdl3_key_owners
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_nuklear_sdl3_key_owners PROPERTIES TIMEOUT 300)

# --- Предсборка харнессов python-аудитов (этап 1, G) ------------------------
# run_oom_tests.py и run_nuklear_tests.py раньше компилировали харнессы в
# прогоне (gcc из PATH): 8 + 12 сборок TU с 33.8k-LOC заголовком форка на
# каждую батарею. Теперь компиляция — обычные CMake-цели с теми же флагами
# (-std=gnu17, -O0 -g, NDEBUG для release-режима, фиксированный PE image-base
# для addr2line-атрибуции), раннер только исполняет готовые exe из каталога
# FORMA_PREBUILT_AUDIT_DIR. Контракт 1:1: те же исходники, те же два режима
# компиляции; поведение и rc-семантика раннеров не изменены. Флаги заданы
# явно: бинарники одинаковы во всех конфигурациях дерева — в SAN-сборке
# харнессы, как и раньше, собираются без санитайзеров.
function(forma_add_audit_harness key src out_name)
    foreach(mode IN ITEMS assert release)
        set(t audit_${key}_${mode})
        add_executable(${t} ${src})
        set_target_properties(${t} PROPERTIES
            C_STANDARD 17 C_EXTENSIONS ON
            OUTPUT_NAME "${out_name}.${mode}")
        target_include_directories(${t} PRIVATE
            "${PROJECT_SOURCE_DIR}/src/includes"
            "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
        if(mode STREQUAL "release")
            target_compile_definitions(${t} PRIVATE NDEBUG)
        endif()
        if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${t} PRIVATE -O0 -g -Wall -Wextra
                -Wno-unused-function -Wno-unused-parameter)
        endif()
        if(NOT WIN32)
            target_link_libraries(${t} PRIVATE m)
        else()
            # PE: стабильный image-base держит адреса отказов пригодными
            # для addr2line (тот же контракт, что у прежней сборки раннера).
            target_link_options(${t} PRIVATE
                "-Wl,--disable-dynamicbase" "-Wl,--disable-reloc-section"
                "-Wl,--image-base,0x140000000")
        endif()
    endforeach()
endfunction()

forma_add_audit_harness(polygon_negative_count test_polygon_negative_count.c
    test_polygon_negative_count)
forma_add_audit_harness(combo_invalid_selected test_combo_invalid_selected.c
    test_combo_invalid_selected)
forma_add_audit_harness(font_atlas_wrong_allocator test_font_atlas_wrong_allocator.c
    test_font_atlas_wrong_allocator)
forma_add_audit_harness(font_atlas_clear_leak test_font_atlas_clear_leak.c
    test_font_atlas_clear_leak)
forma_add_audit_harness(utf8_truncated_read test_utf8_truncated_read.c
    test_utf8_truncated_read)
forma_add_audit_harness(font_pool_allocation_failure test_font_pool_allocation_failure.c
    test_font_pool_allocation_failure)
forma_add_audit_harness(oom_ctx test_oom_context.c ctx)
forma_add_audit_harness(oom_atlas test_oom_font_atlas.c atlas)
forma_add_audit_harness(oom_draw test_oom_drawlist.c draw)
forma_add_audit_harness(oom_state test_oom_font_state.c state)

# --- Специализированные питон-раннеры (не нужны для сборки библиотеки) ----
# run_oom_tests.py: 4 OOM-харнесса x 2 режима, ~380 argv-кейсов с
#   управляемыми отказами аллокатора (canary + quarantine + owner registry,
#   Q7 — переносимо, guard pages/VEH удалены).
# run_nuklear_tests.py: 6 Nuklear-аудит-тестов x 2 режима с классификацией
#   диагностики. Оба раннера используют предсобранные харнессы
#   (FORMA_PREBUILT_AUDIT_DIR, цели audit_*), при отсутствии — компилируют
#   свои харнессы компилятором из PATH, поэтому запускаются как обычные
#   CTest-тесты.
# Опции санитайзеров CMake на них не влияют: это независимые инструментированные
# харнесс-сборки, а не потребители FormaGUI::FormaGUI.

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    # TEST-02: инвентаризация thread-guard'ов публичной API (статический scan,
    # platform-independent). Регресс: снятие FORMA_THREAD_REJECT или
    # расхождение whitelist без пересборки библиотеки.
    add_test(NAME thread_guard_sync
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_thread_guards.py" "${PROJECT_SOURCE_DIR}"
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(thread_guard_sync PROPERTIES TIMEOUT 120)
    # D6 (факт 2026-12-13, Debug): nuklear_audit 40.4 c — из них компиляция
    # 12 харнессов; после предсборки (G) остаётся исполнение 19 запусков
    # (~2–5 c Debug). Таймаут 1800→600: запас >20× от нового факта, покрывает
    # SAN-замедление и медленные CI-машины. Раннер получает каталог с
    # готовыми exe через FORMA_PREBUILT_AUDIT_DIR.
    set(FORMA_AUDIT_PREBUILT_ENV
        "FORMA_PREBUILT_AUDIT_DIR=$<TARGET_FILE_DIR:audit_polygon_negative_count_assert>")
    # Q7: the OOM harness is portable (canary + quarantine + owner registry
    # instead of guard pages + VEH); the runner works on any host with a
    # C compiler.
    # D6 (факт 2026-12-13, Debug): oom_hardening 23.7 c — из них компиляция
    # 8 харнессов; после G остаётся ~380 argv-запусков (~10–20 c Debug,
    # SAN-оценка ×4 ≈ 60–90 c). Таймаут 3600→900: запас ~10×.
    if(WIN32)
        add_test(NAME nuklear_audit
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_nuklear_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(nuklear_audit PROPERTIES TIMEOUT 600
            ENVIRONMENT "${FORMA_AUDIT_PREBUILT_ENV}")
        add_test(NAME oom_hardening
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_oom_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(oom_hardening PROPERTIES TIMEOUT 900
            ENVIRONMENT "${FORMA_AUDIT_PREBUILT_ENV}")
    elseif(UNIX)
        add_test(NAME nuklear_audit
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_nuklear_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(nuklear_audit PROPERTIES TIMEOUT 600
            ENVIRONMENT "${FORMA_AUDIT_PREBUILT_ENV}")
        # Q7: oom_hardening is no longer Windows-only; register on POSIX too.
        add_test(NAME oom_hardening
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_oom_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(oom_hardening PROPERTIES TIMEOUT 900
            ENVIRONMENT "${FORMA_AUDIT_PREBUILT_ENV}")
    endif()
else()
    message(STATUS "Python3 not found: nuklear_audit and oom_hardening CTest entries are skipped")
endif()

# --- AUD-03/TEST-01: гейт свежести сборки -----------------------------------
# Прогон ctest против непересобранного дерева даёт ложные результаты
# (грабля 2026-12-02: ложный PASS скрыл P12-регрессию на 4 дня). Самый
# свежий исходник src/ или tests/ не должен быть новее библиотечного
# артефакта; иначе — FAIL с подсказкой пересобрать.
if(TARGET FormaGUIStatic)
    set(FORMA_FRESHNESS_ARTIFACT $<TARGET_FILE:FormaGUIStatic>)
elseif(TARGET FormaGUI)
    set(FORMA_FRESHNESS_ARTIFACT $<TARGET_FILE:FormaGUI>)
endif()
if(FORMA_FRESHNESS_ARTIFACT)
    add_test(NAME build_freshness
        COMMAND ${CMAKE_COMMAND}
            -DROOT=${PROJECT_SOURCE_DIR}
            -DARTIFACT=${FORMA_FRESHNESS_ARTIFACT}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_build_freshness.cmake)
endif()

# --- BUILD-04/BUILD-03: контракт экспорта публичной библиотеки ---------------
# 1) surface .dll/.so совпадает с закоммиченным baseline (tests/exports/);
# 2) внутренние префиксы (nk_/glad_/SDL_/stb_/forma_platform_/forma_test_)
#    в экспорте отсутствуют; 3) множество экспортов SHARED ⊆ STATIC.
# Linux-baseline (formagui.exports.linux.txt) ещё не засеян — скрипт в этом
# режиме печатает SKIP и возвращает 0; после seeding из CI-прогона проверка
# включится без правки CMakeLists.
if(TARGET FormaGUI AND CMAKE_OBJDUMP)
    if(WIN32)
        set(FORMA_EXPORTS_MODE PE)
        set(FORMA_EXPORTS_BASELINE ${CMAKE_CURRENT_SOURCE_DIR}/exports/formagui.exports.windows.txt)
    else()
        set(FORMA_EXPORTS_MODE ELF)
        set(FORMA_EXPORTS_BASELINE ${CMAKE_CURRENT_SOURCE_DIR}/exports/formagui.exports.linux.txt)
    endif()
    add_test(NAME forma_exports_parity
        COMMAND ${CMAKE_COMMAND}
            -DMODE=${FORMA_EXPORTS_MODE}
            -DSYMDUMP=${CMAKE_OBJDUMP}
            -DFILE=$<TARGET_FILE:FormaGUI>
            -DBASELINE=${FORMA_EXPORTS_BASELINE}
            $<$<TARGET_EXISTS:FormaGUIStatic>:-DSTATIC=$<TARGET_FILE:FormaGUIStatic>>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_exports.cmake)
endif()

# --- Контракт размеров поставки (research binary-size-2026-12-17) -----------
# Регрессия размера в этом проекте приходит извне: подсистемы SDL возвращаются
# при правке пресетов, dynapi — при откате сабмодуля на чистый апстрим,
# случайные TU — при расширении списка компилируемых целей. Поэтому
# контролируются размеры КОНЕЧНЫХ эталонных приложений и библиотек, а не только
# архивов SDK, и отдельно по четырём осям: платформа, компилятор, конфигурация,
# инструментирование (plain/san) плюс два состояния файла (disk/stripped).
# Эталон — одна строка на артефакт; порог сравнивает только РОСТ с допуском
# MAX_GROWTH_PCT, поэтому улучшение размеров эталон не валит. Пересъёмка оси:
#   cmake -DBUILD_DIR=build/windows-release -DMANIFEST=tests/size/... \
#         -DSTRIP_TOOL=<strip> -DCOMPILER=gnu -DCONFIG=release -DINSTR=plain \
#         -DUPDATE=ON -P cmake/forma_size_guard.cmake
if(FORMA_SIZE_GUARD)
    string(TOLOWER "${CMAKE_C_COMPILER_ID}" FORMA_SIZE_GUARD_COMPILER)
    if(FORMA_SANITIZE_FLAGS)
        set(FORMA_SIZE_GUARD_INSTR "san")
    else()
        set(FORMA_SIZE_GUARD_INSTR "plain")
    endif()
    add_test(NAME forma_size_guard
        COMMAND ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DMANIFEST=${CMAKE_CURRENT_SOURCE_DIR}/size/formagui.size.manifest.txt
            -DSTRIP_TOOL=${CMAKE_STRIP}
            -DCOMPILER=${FORMA_SIZE_GUARD_COMPILER}
            -DCONFIG=${CMAKE_BUILD_TYPE}
            -DINSTR=${FORMA_SIZE_GUARD_INSTR}
            -DMAX_GROWTH_PCT=${FORMA_SIZE_GUARD_MAX_GROWTH_PCT}
            -P ${PROJECT_SOURCE_DIR}/cmake/forma_size_guard.cmake)
    set_tests_properties(forma_size_guard PROPERTIES TIMEOUT 300)
endif()

# --- Интеграционный smoke-тест STATIC-варианта -----------------------------
# Полный цикл публичного API со статической библиотекой: без FormaGUI.dll,
# зависимости SDL3 приходят транзитивно через INTERFACE-библиотеку. Линкуется
# с инструментированной копией (FORMA_TEST_WINDOWS_HIDDEN): static_smoke
# создаёт окно, и оно должно быть скрытым. Потребительский паттерн
# FormaGUI::Static (FORMA_STATIC через INTERFACE) покрывает sdk_consumer_static.

if(FORMA_BUILD_STATIC)
    add_executable(static_smoke static_smoke.c)
    target_link_libraries(static_smoke PRIVATE forma_test_instrumented)
    forma_target_flags(static_smoke)
    forma_link_sanitizers(static_smoke)
    add_test(NAME static_smoke
        COMMAND static_smoke
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(static_smoke PROPERTIES TIMEOUT 300)
endif()

# --- Контракт runtime-зависимостей SDK (самодостаточность) ------------------
# Shared: FormaGUI.dll/.so и SDK-потребители импортируют только системные
# библиотеки целевой платформы; любая сторонняя (libgcc_s_seh-1.dll,
# SDL3.dll, libwinpthread-1.dll, libstdc++-6.dll и прочие) — ошибка теста.
# Static: потребитель FormaGUI::Static не получает сторонних shared-
# зависимостей через SDK. Проверка по фактическим PE imports / ELF DT_NEEDED
# построенного образа, а не по декларациям CMake.

if(WIN32)
    set(FORMA_SDK_DEPS_MODE PE)
    set(FORMA_SDK_DEPS_LIST
        kernel32.dll user32.dll gdi32.dll shell32.dll advapi32.dll
        ole32.dll oleaut32.dll imm32.dll version.dll winmm.dll
        setupapi.dll opengl32.dll "api-ms-win-crt-*")
    # SDK-потребитель импортирует саму FormaGUI.dll.
    set(FORMA_SDK_DEPS_SELF "formagui.dll")
    if(CMAKE_OBJDUMP)
        set(FORMA_SDK_DEPS_TOOL "${CMAKE_OBJDUMP}")
    else()
        find_program(FORMA_SDK_DEPS_TOOL objdump)
    endif()
    set(FORMA_SDK_DEPS_TOOL_OPT "-DOBJDUMP=${FORMA_SDK_DEPS_TOOL}")
else()
    set(FORMA_SDK_DEPS_MODE ELF)
    set(FORMA_SDK_DEPS_LIST
        "ld-linux-*" "libc.so*" "libm.so*" "libdl.so*" "libpthread.so*"
        "librt.so*" "libGL.so*" "libEGL.so*")
    # SDK-потребитель получает DT_NEEDED libFormaGUI.so.1 — это сама
    # библиотека, а не посторонняя зависимость.
    set(FORMA_SDK_DEPS_SELF "libformagui.so*")
    if(CMAKE_READELF)
        set(FORMA_SDK_DEPS_TOOL "${CMAKE_READELF}")
    else()
        find_program(FORMA_SDK_DEPS_TOOL readelf)
    endif()
    set(FORMA_SDK_DEPS_TOOL_OPT "-DREADELF=${FORMA_SDK_DEPS_TOOL}")
endif()

# SDK, собранный с ASan: FormaGUI.dll/.so импортируют clangrt-рантайм
# (PE — libclang_rt.asan_dynamic-x86_64.dll, ELF — libclang_rt.asan*.so).
# Это ожидаемая зависимость sanitize-сборки, а не посторонний импорт.
if(FORMA_SANITIZE_ADDRESS)
    if(WIN32)
        # Префикс lib обязателен для CI: MSYS2 clang64 кладёт в импорт
        # libclang_rt.asan_dynamic-x86_64.dll (CI 26.12: "Forbidden shared
        # dependencies: libclang_rt.asan_dynamic-x86_64.dll"), локальный
        # LLVM-дистрибутив — clang_rt.asan_dynamic-x86_64.dll без lib.
        # Паттерн со звёздочкой сопоставляется только как префикс с начала
        # имени, поэтому нужны обе формы.
        list(APPEND FORMA_SDK_DEPS_LIST "libclang_rt.asan_dynamic*" "clang_rt.asan_dynamic*")
    else()
        list(APPEND FORMA_SDK_DEPS_LIST "libclang_rt.asan*")
        # ELF: полный clangrt-рантайм линкуется в исполняемый SDK-потребитель
        # статически и тянет в его DT_NEEDED раскрутчик стека (libgcc_s.so.1)
        # и resolver ASan-интерцепторов (libresolv.so.2). libformagui.so.1
        # остаётся чистой: forma_sdk_deps_dll зелёный в том же прогоне
        # sanitize-CI. Release-сборка в этот список не попадает.
        list(APPEND FORMA_SDK_DEPS_LIST "libgcc_s.so.1" "libresolv.so.2")
    endif()
endif()

if(FORMA_BUILD_SHARED AND FORMA_SDK_DEPS_TOOL)
    add_test(NAME forma_sdk_deps_dll
        COMMAND ${CMAKE_COMMAND}
            -DMODE=${FORMA_SDK_DEPS_MODE}
            ${FORMA_SDK_DEPS_TOOL_OPT}
            -DFILE=$<TARGET_FILE:FormaGUI>
            "-DALLOWED=${FORMA_SDK_DEPS_LIST}"
            -P ${CMAKE_SOURCE_DIR}/cmake/forma_check_runtime_deps.cmake)
    set_tests_properties(forma_sdk_deps_dll PROPERTIES TIMEOUT 120)

    # Минимальный SDK-потребитель SHARED: реальная линковка FormaGUI::Shared.
    add_executable(sdk_consumer_shared sdk_consumer.c)
    target_link_libraries(sdk_consumer_shared PRIVATE FormaGUI::Shared)
    forma_target_flags(sdk_consumer_shared)
    forma_copy_runtime_dlls(sdk_consumer_shared)

    add_test(NAME forma_sdk_deps_consumer_shared
        COMMAND ${CMAKE_COMMAND}
            -DMODE=${FORMA_SDK_DEPS_MODE}
            ${FORMA_SDK_DEPS_TOOL_OPT}
            -DFILE=$<TARGET_FILE:sdk_consumer_shared>
            "-DALLOWED=${FORMA_SDK_DEPS_LIST};${FORMA_SDK_DEPS_SELF}"
            -P ${CMAKE_SOURCE_DIR}/cmake/forma_check_runtime_deps.cmake)
    set_tests_properties(forma_sdk_deps_consumer_shared PROPERTIES TIMEOUT 120)
elseif(FORMA_BUILD_SHARED)
    # BUILD-10 (аудит 2026-12-03): отсутствие objdump/readelf раньше молча
    # снимало регистрацию — «зелёный CI» без проверки deps. Теперь тест
    # виден как SKIPPED, а в CI (FORMA_REQUIRE_SDK_DEPS_CHECK=ON) отсутствие
    # инструмента — ошибка конфигурации.
    if(FORMA_REQUIRE_SDK_DEPS_CHECK)
        message(FATAL_ERROR
            "FORMA_REQUIRE_SDK_DEPS_CHECK=ON but no objdump/readelf found - "
            "install binutils (CI dependency list) instead of letting the deps check vanish.")
    endif()
    add_test(NAME forma_sdk_deps_dll
        COMMAND ${CMAKE_COMMAND} -E echo
            "SKIP: forma_sdk_deps_dll needs objdump/readelf (not found in this toolchain)")
    set_tests_properties(forma_sdk_deps_dll PROPERTIES
        SKIP_REGULAR_EXPRESSION "SKIP: forma_sdk_deps_dll")
endif()

# Потребители SDK и исходников собираются тем же C/C++ тулчейном, что и
# родитель: без CXX-компилятора main.cpp-потребители получают системный g++,
# несовместимый с clang-флагами SDL-подпроекта, а в sanitize-сборках у него
# нет asan-рантайма. Тулчейн передаётся целиком: один путь компилятора не
# несёт target/sysroot/flags — consumer configure у cross-тулчейна падает
# ещё на проверке компилятора (clang по умолчанию берёт MSVC-flavor).
# D14 (SONUS): инициализация обязана быть вне if(FORMA_BUILD_STATIC) -
# forma_sdk_matrix_* и forma_source_* раскрывают эти переменные без
# условия, и в SHARED-only сборке иначе теряют CXX/toolchain. Блок стоит
# выше первого add_test, который эти переменные раскрывает.
if(CMAKE_CXX_COMPILER)
    set(FORMA_CONSUMER_CXX "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}")
else()
    set(FORMA_CONSUMER_CXX "")
endif()
# Target компилятора наследуется явно: clang на Windows без target берёт
# MSVC-flavor (lld-link), которому нужен Windows SDK, отсутствующий в
# поддерживаемом MinGW-окружении. Родительская сборка задаёт
# CMAKE_<LANG>_COMPILER_TARGET (presets/CMakeCache) — потребитель и
# родитель матрицы обязаны получить тот же target.
if(CMAKE_C_COMPILER_TARGET)
    list(APPEND FORMA_CONSUMER_CXX "-DC_COMPILER_TARGET=${CMAKE_C_COMPILER_TARGET}")
endif()
if(CMAKE_CXX_COMPILER_TARGET)
    list(APPEND FORMA_CONSUMER_CXX "-DCXX_COMPILER_TARGET=${CMAKE_CXX_COMPILER_TARGET}")
endif()
if(CMAKE_TOOLCHAIN_FILE)
    set(FORMA_CONSUMER_TOOLCHAIN "-DTOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
else()
    set(FORMA_CONSUMER_TOOLCHAIN "")
endif()

if(FORMA_BUILD_STATIC)
    if(FORMA_SDK_DEPS_TOOL)
        # Потребитель STATIC: сторонних DLL быть не должно вовсе — FormaGUI.dll
        # в списке разрешённых отсутствует намеренно.
        add_executable(sdk_consumer_static sdk_consumer.c)
        target_link_libraries(sdk_consumer_static PRIVATE FormaGUI::Static)
        forma_target_flags(sdk_consumer_static)

        add_test(NAME forma_sdk_deps_consumer_static
            COMMAND ${CMAKE_COMMAND}
                -DMODE=${FORMA_SDK_DEPS_MODE}
                ${FORMA_SDK_DEPS_TOOL_OPT}
                -DFILE=$<TARGET_FILE:sdk_consumer_static>
                "-DALLOWED=${FORMA_SDK_DEPS_LIST}"
                -P ${CMAKE_SOURCE_DIR}/cmake/forma_check_runtime_deps.cmake)
        set_tests_properties(forma_sdk_deps_consumer_static PROPERTIES TIMEOUT 120)
    endif()

    # Install + find_package roundtrip: полный цикл SDK (install →
    # find_package(FormaGUI) → линковка Shared и Static потребителем).
    add_test(NAME forma_sdk_install
        COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR}
            --prefix ${CMAKE_BINARY_DIR}/sdk-stage)
    set_tests_properties(forma_sdk_install PROPERTIES TIMEOUT 600)

    add_test(NAME forma_sdk_find_package
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/sdk_find_package_consumer
            -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-find-package-consumer
            -DPREFIX=${CMAKE_BINARY_DIR}/sdk-stage
            -DGENERATOR=${CMAKE_GENERATOR}
            -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
            -DC_COMPILER=${CMAKE_C_COMPILER}
            ${FORMA_CONSUMER_CXX}
            ${FORMA_CONSUMER_TOOLCHAIN}
            -P ${CMAKE_SOURCE_DIR}/cmake/forma_sdk_find_package_check.cmake)
    set_tests_properties(forma_sdk_find_package PROPERTIES
        DEPENDS forma_sdk_install
        TIMEOUT 600)
endif()

# --- B01: матрица упаковки SDK ---------------------------------------------
# Полный цикл configure → build → install → find_package → run для каждой
# поддерживаемой комбинации вариантов FormaGUI и линковки SDL3, плюс
# configure-отказ для единственной неподдерживаемой (guard в корневом
# CMakeLists.txt). Каждый тест — отдельное чистое дерево сборки и
# install-префикс, эквивалент чистой машины; комбинации описаны в
# cmake/forma_sdk_matrix.cmake.
# Топология reuse (этап 2, 2026-12-17): full clean-machine SDL3 доказательство
# живёт в seeds (forma_sdk_sdl_seed_*) и dynamic_sdl (полный вендор-цикл
# SDL-shared с контрактной поставкой пакета рядом с SDK); static_only,
# shared_only и source-входы импортируют seed через FORMA_SDL_PACKAGE_DIR
# (opt-in корневого CMakeLists), повторный cold-configure SDL3 не выполняется.

set(FORMA_SDK_MATRIX_COMMON
    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
    -DCONSUMER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/sdk_find_package_consumer
    -DGENERATOR=${CMAKE_GENERATOR}
    -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DC_COMPILER=${CMAKE_C_COMPILER}
    ${FORMA_CONSUMER_CXX}
    ${FORMA_CONSUMER_TOOLCHAIN}
    -P ${CMAKE_SOURCE_DIR}/cmake/forma_sdk_matrix.cmake)

# --- Seed SDL3: одна clean-machine сборка SDL3 на конфигурацию ----------------
# Стандартный цикл сохраняет полное clean-machine доказательство SDL3 (каждый
# seed — чистая configure→build→install vendor/SDL), а импортирующие входы
# матрицы/source переиспользуют seed-префикс через FORMA_SDL_PACKAGE_DIR —
# opt-in путь корневого CMakeLists, эквивалентный потребителю с собственным
# SDL3. Инструментирование наследуется (SAN-дерево получает SAN-seed).
set(FORMA_SDK_SEED_COMMON
    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}/vendor/SDL
    -DGENERATOR=${CMAKE_GENERATOR}
    -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DC_COMPILER=${CMAKE_C_COMPILER}
    ${FORMA_CONSUMER_CXX}
    ${FORMA_CONSUMER_TOOLCHAIN}
    -P ${CMAKE_SOURCE_DIR}/cmake/forma_sdk_sdl_seed.cmake)

add_test(NAME forma_sdk_sdl_seed_shared
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-shared
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-sdl-seed-shared-prefix
        -DOPT_SHARED=ON -DOPT_STATIC=OFF
        ${FORMA_SDK_SEED_COMMON})
set_tests_properties(forma_sdk_sdl_seed_shared PROPERTIES TIMEOUT 1200)

add_test(NAME forma_sdk_sdl_seed_static
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-static
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-sdl-seed-static-prefix
        -DOPT_SHARED=OFF -DOPT_STATIC=ON
        ${FORMA_SDK_SEED_COMMON})
set_tests_properties(forma_sdk_sdl_seed_static PROPERTIES TIMEOUT 1200)

# D6 (факты 2026-12-13, Debug): matrix_dynamic 211.1 c, static_only 194.8,
# shared_only 192.3, guard 157.4, source_subdir 197.9, fetchcontent 201.5,
# refresh 26.2, install 11.0, find_package 8.9. SAN-оценка ×1.5–2
# (~300–420 c для полных циклов) — таймауты 1200/600/900 дают запас ~3×,
# прежние 1800 не защищали от зависаний (аудит §3.3: R-S8).
# Этап 2 (2026-12-17): guard 157.4→~2 c (валидация до любого SDL-configure);
# топология reuse: dynamic_sdl = полный вендор-цикл SDL-shared (контракт
# поставки пакета), static_only/shared_only/source_* = импорт seed
# (configure SDL3 не повторяется). Факты после замеров — см. D6-правки ниже.
add_test(NAME forma_sdk_matrix_guard
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-guard
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-guard-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-guard-consumer
        -DEXPECT_CONFIG_FAIL=1
        -DOPT_SHARED=ON -DOPT_STATIC=OFF -DOPT_SDL_STATIC=OFF
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_guard PROPERTIES TIMEOUT 600)

add_test(NAME forma_sdk_matrix_dynamic_sdl
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-dynamic
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-dynamic-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-dynamic-consumer
        -DEXPECT_CONSUMERS=4
        -DOPT_SHARED=ON -DOPT_STATIC=ON -DOPT_SDL_STATIC=OFF
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_dynamic_sdl PROPERTIES TIMEOUT 1200)

add_test(NAME forma_sdk_matrix_shared_only
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only-consumer
        -DEXPECT_CONSUMERS=2
        -DOPT_SHARED=ON -DOPT_STATIC=OFF -DOPT_SDL_STATIC=ON
        -DSDL_PACKAGE_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-static-prefix
        -DSDL_SEED_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-static
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_shared_only PROPERTIES
    TIMEOUT 600
    DEPENDS forma_sdk_sdl_seed_static)

add_test(NAME forma_sdk_matrix_static_only
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-static-only
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-static-only-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-static-only-consumer
        -DEXPECT_CONSUMERS=2
        -DOPT_SHARED=OFF -DOPT_STATIC=ON -DOPT_SDL_STATIC=OFF
        -DSDL_PACKAGE_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-shared-prefix
        -DSDL_SEED_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-shared
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_static_only PROPERTIES
    TIMEOUT 600
    DEPENDS forma_sdk_sdl_seed_shared)

# --- Обновление SDK в отдельном префиксе -------------------------------------
# Рецепт «Обновление» из документации: потребитель переключается со старого
# префикса на новый, повторный install поверх того же префикса не ломает
# пакет, старый префикс остаётся нетронутым (путь отката). Цикл:
# install(PREFIX_OLD) → consumer → install(PREFIX_NEW) → install(PREFIX_NEW)
# повторно → consumer из PREFIX_NEW.

if(FORMA_BUILD_STATIC)
    add_test(NAME forma_sdk_refresh
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DBINARY_DIR=${CMAKE_BINARY_DIR}
            -DPREFIX_OLD=${CMAKE_BINARY_DIR}/sdk-refresh-old
            -DPREFIX_NEW=${CMAKE_BINARY_DIR}/sdk-refresh-new
            -DCONSUMER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/sdk_find_package_consumer
            -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-refresh-consumer
            -DGENERATOR=${CMAKE_GENERATOR}
            -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
            -DC_COMPILER=${CMAKE_C_COMPILER}
            ${FORMA_CONSUMER_CXX}
            ${FORMA_CONSUMER_TOOLCHAIN}
            -P ${CMAKE_SOURCE_DIR}/cmake/forma_sdk_refresh_check.cmake)
    set_tests_properties(forma_sdk_refresh PROPERTIES TIMEOUT 900)
endif()

# --- Подключение из исходников: add_subdirectory и FetchContent --------------
# FormaGUI как подпроект потребителя, без установленного SDK; демо и тесты
# при этом в сборку потребителя не попадают (гейтинг PROJECT_IS_TOP_LEVEL
# в корневом CMakeLists.txt). FetchContent работает из локального checkout
# без обращения к сети: FETCHCONTENT_SOURCE_DIR_FORMAGUI указывает на корень
# репозитория, FETCHCONTENT_FULLY_DISCONNECTED=ON запрещает загрузку.

set(FORMA_SOURCE_CONSUMER_COMMON
    -DSOURCE_ROOT=${CMAKE_SOURCE_DIR}
    -DCONSUMER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/source_integration_consumer
    -DGENERATOR=${CMAKE_GENERATOR}
    -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DC_COMPILER=${CMAKE_C_COMPILER}
    -DSDL_PACKAGE_DIR=${CMAKE_BINARY_DIR}/sdk-sdl-seed-static-prefix
    ${FORMA_CONSUMER_CXX}
    ${FORMA_CONSUMER_TOOLCHAIN}
    -P ${CMAKE_SOURCE_DIR}/cmake/forma_source_consumer_check.cmake)

add_test(NAME forma_source_subdir
    COMMAND ${CMAKE_COMMAND}
        -DMODE=subdir
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-source-subdir
        -DEXPECT_CONSUMERS=2
        ${FORMA_SOURCE_CONSUMER_COMMON})
set_tests_properties(forma_source_subdir PROPERTIES
    TIMEOUT 600
    DEPENDS forma_sdk_sdl_seed_static)

add_test(NAME forma_source_fetchcontent
    COMMAND ${CMAKE_COMMAND}
        -DMODE=fetchcontent
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-source-fetchcontent
        -DEXPECT_CONSUMERS=2
        ${FORMA_SOURCE_CONSUMER_COMMON})
set_tests_properties(forma_source_fetchcontent PROPERTIES
    TIMEOUT 600
    DEPENDS forma_sdk_sdl_seed_static)

# ASan: OOM fault-injection тесты (test_diag_journal и OOM-варианты) намеренно
# запрашивают огромные аллокации, ожидая NULL; дефолтный аллокатор ASan на
# таких размерах делает abort вместо возврата NULL. Флаг сохраняет семантику
# теста под санитизатором (не влияет на несанитизированные прогоны).
# Блок стоит ПОСЛЕ всех add_test/add_subdirectory: он охватывает весь набор
# (vqlab-раннеры запускают forma_vqlab.exe подпроцессом — без этой опции
# они унаследовали бы внешние ASAN_OPTIONS, включая неподдерживаемый на
# Windows detect_leaks=1, и гибли на старте).

# --- Visual Quality Lab (локальный инструмент разработчика) -----------------
# СТРОГО локальная лаборатория: сборка и запуск только на машине разработки по
# инициативе разработчика. В CI/CD, релизном процессе и SDK не участвует —
# опция FORMA_BUILD_VQLAB по умолчанию OFF, поэтому серверные пайплайны
# лабораторию не конфигурируют, не собирают и не регистрируют её тесты в CTest.
# Сцены в tests/vqlab/src, раннер tests/vqlab/tools/regress.py (чистый
# Python, без numpy/PIL). Эталоны (goldens) машинно-специфичны: ключ
# env-tag (GPU/драйвер/масштаб). Золотые артефакты в репозиторий не
# попадают (tests/vqlab/golden в .gitignore); на хосте без эталонов
# статические тесты дают SKIP, детерминизм-сьюты (metrics/geometry/
# temporal) выполняются всегда: init = запись эталонов первого прогона и
# побайтовое сравнение второго прогона (воспроизводимость).
if(FORMA_BUILD_VQLAB)
    add_subdirectory(vqlab)
endif()

if(TARGET forma_vqlab AND Python3_FOUND)
    set(FORMA_VQLAB_PY "${CMAKE_CURRENT_SOURCE_DIR}/vqlab/tools/regress.py")
    set(FORMA_VQLAB_EXE "$<TARGET_FILE:forma_vqlab>")

    add_test(NAME vqlab_selftest
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} selftest
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_selftest PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 2)

    # Без --scenes — весь STATIC_SCENES (17): raw_thin_lines,
    # raw_fractional_grid, raw_nested_clip, widgets_hover раньше не входили ни
    # в один кейс. props — аналитический (текстовый) оракул, переносимый между
    # GPU; регистрируется обязательным кейсом.
    # Регрессии идут в производственной конфигурации (shape_analytic=1 —
    # путь «как поставляется», решено владельцем 2026-12-17): golden-сет
    # 13:19 снят на аналитическом пути, бит-идентичность проверена.
    # Тесс-развёртка (RD-12/13) остаётся доступной лабораторной A/B-ручкой
    # FORMA_TEST_SHAPE_ANALYTIC=0 для diff-протоколов, стандартные проверки
    # её не используют (в продакшне форсируется analytic).
    # metrics/geometry — текстовые оракулы, режим форм не зависит.
    # D6 (факт 2026-12-13, Debug): static 12.9 c, temporal 21.7 c; SAN-оценка
    # x2 — таймауты 600/900 дают запас >20x, прежние 1200/2400 не защищали
    # от зависаний (аудит §3.3).
    add_test(NAME vqlab_static_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run static
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_static_regression PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 2)

    add_test(NAME vqlab_props_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run props
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_props_regression PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 2)

    # Пересъёмка эталонов — явная локальная команда `regress.py init`
    # (инициатива разработчика), в CTest она не регистрируется: обычный прогон
    # = run и сравнение с сетом выбранного env-tag. Нет эталонов — видимый
    # SKIP (return 2), а не падение: лаборатория не является шлюзом сборки.
    add_test(NAME vqlab_metrics_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run metrics
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_metrics_regression PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 2)

    add_test(NAME vqlab_geometry_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run geometry
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_geometry_regression PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 2)

    add_test(NAME vqlab_temporal_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run temporal
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_temporal_regression PROPERTIES
        TIMEOUT 900 SKIP_RETURN_CODE 2)
endif()

# --- Standalone Nuklear tests (P0 §4) ---------------------------------------
# §4.1/§4.2/§4.3: core, backend и contract без include-путей FormaGUI;
# guard-тест (компиляция бэкенда с ограниченными include-путями) не даёт
# обратной зависимости вернуться. Регистрация — tests/standalone/.
add_subdirectory(standalone)

# --- C-двойники Rust-примеров SDK -------------------------------------------
# Приёмка эквивалентности C↔Rust: twin_*.c повторяет последовательность вызовов
# одноимённого rust/examples/*.rs. Контур — forma_test_shared (окна скрыты).
# Регистрация по опции FORMA_RUST_TWINS (OFF): это контур SDK, а не регрессия
# ядра. Стоит ДО блока ENVIRONMENT_MODIFICATION ниже — его тесты тоже должны
# наследовать тестовые настройки окружения.
if(FORMA_RUST_TWINS)
    add_subdirectory(rust_twins)
endif()

# ASan: OOM fault-injection тесты (test_diag_journal и OOM-варианты) намеренно
# запрашивают огромные аллокации, ожидая NULL; дефолтный аллокатор ASan на
# таких размерах делает abort вместо возврата NULL. Флаг сохраняет семантику
# теста под санитизатором (не влияет на несанитизированные прогоны).
# Блок стоит ПОСЛЕ всех add_test/add_subdirectory: он охватывает весь набор
# (vqlab-раннеры запускают forma_vqlab.exe подпроцессом — без этой опции
# они унаследовали бы внешние ASAN_OPTIONS, включая неподдерживаемый на
# Windows detect_leaks=1, и гибли на старте).
get_property(_forma_all_tests DIRECTORY PROPERTY TESTS)
set_tests_properties(${_forma_all_tests} PROPERTIES ENVIRONMENT_MODIFICATION
    "ASAN_OPTIONS=set:allocator_may_return_null=1")
