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

# --- Black-box: тестирование DLL как реального потребителя ----------------
# Классификация эмпирическая: чёрно-ящичный тест не включает ни внутренних
# заголовков src/, ни SDL3/SDL.h — только <forma/forma.h> и libc.
# Требуют SHARED-вариант; без него эти тесты пропускаются.

#    Тесты с окнами; test_version не создаёт окон и остаётся на
#    FormaGUI::Shared — прямое покрытие production-DLL.
set(FORMA_TESTS_BLACKBOX_WINDOWED
    test_diag_dll_consumer
    test_font_atlas_cost
    test_forma_deep_nesting
    test_ui_bench
)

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

foreach(t IN LISTS FORMA_TESTS_BLACKBOX_WINDOWED)
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} PRIVATE forma_test_shared)
    forma_target_flags(${t})
    forma_link_sanitizers(${t})
    forma_copy_runtime_dlls(${t})
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(${t} PROPERTIES TIMEOUT 300)
endforeach()

add_executable(test_version test_version.c)
target_link_libraries(test_version PRIVATE FormaGUI::Shared)
forma_target_flags(test_version)
forma_link_sanitizers(test_version)
forma_copy_runtime_dlls(test_version)
add_test(NAME test_version COMMAND test_version
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_version PROPERTIES TIMEOUT 300)

# Статический двойник потребителя diag: линкуется с инструментированной
# статической сборкой (скрытые окна; FORMA_BUILD приходит через INTERFACE).
if(FORMA_BUILD_STATIC)
    add_executable(test_diag_dll_consumer_static test_diag_dll_consumer.c)
    target_link_libraries(test_diag_dll_consumer_static PRIVATE forma_test_instrumented)
    forma_target_flags(test_diag_dll_consumer_static)
    forma_link_sanitizers(test_diag_dll_consumer_static)
    forma_copy_runtime_dlls(test_diag_dll_consumer_static)
    add_test(NAME test_diag_dll_consumer_static
        COMMAND test_diag_dll_consumer_static
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_diag_dll_consumer_static PROPERTIES TIMEOUT 300)
endif()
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

set(FORMA_TESTS_WHITEBOX
    test_api_thread_guards
    test_api_style_coverage
    test_background_state
    bench_gaussian
    test_box_cross_positions
    test_box_fill_solver
    test_box_scroll_padding
    test_core_floatwin_seam
    test_core_floatwin_group
    test_core_floatwin_input
    test_floatwin_visual
    test_floatwin_restore
    test_floatwin_geometry
    test_floatwin_dpi
    test_diag_integration
    test_diag_journal
    test_diag_phase2
    test_diag_thread_state
    test_diag_tls_fail
    test_detached_composition
    test_staged_render_composition
    test_image_region_diag
    test_slider_thumb_round
    test_spinner_border_inset
    test_switch_geometry
    test_widget_disabled_dim
    test_drag
    test_drop_events
    test_dynamic_tree
    test_effect_markers
    test_effect_render
    test_effect_bridge_empty_lookup
    test_event_core
    test_event_lifetime
    test_event_semantics
    test_focus
    test_font_batch
    test_font_kerning
    test_font_ranges
    test_font_resize
    test_font_tooltip_lifetime
    test_gaussian_radius
    test_hit_region_oom
    test_hit_testing
    test_idmap
    test_image
    test_image_group_gate
    test_input_consistency
    test_input_caret
    test_input_identity
    test_input_idle_work
    test_input_overlay
    test_input_set_oom
    test_key_track
    test_keyboard_widgets
    test_label_wrap
    test_layout_geometry
    test_layout_completion
    test_clipboard_reentry
    test_multiline_scrollbar
    test_namemap
    test_numeric_bounds
    test_overlay_bookkeeping
    test_padding_spacing
    test_platform_event_router
    test_platform_floatwin
    test_platform_system
    test_popup
    test_popup_focus
    test_popup_registry_fail
    test_post_structural
    test_raw_events
    test_r2_silent_refusals
    test_r3_events
    test_r4_layout
    test_recycler
    test_recycler_box_props
    test_recycler_destruction_protocol
    test_recycler_height_cache
    test_recycler_item_height
    test_recycler_refresh_hit
    test_recycler_scrollbar
    test_recycler_self_destroy
    test_recycler_sync_scale
    test_recycler_template
    test_recycler_uniform
    test_runtime_ownership
    test_screen_manager
    test_scroll_core
    test_scroll_geometry
    test_scroll_routing
    test_scrollbar
    test_size_constraints
    test_sonus_b1_constrained
    test_sonus_b2_scrollbar_latch
    test_sonus_b3_weights
    test_sonus_b4_press_capture
    test_sonus_b5_popup_tooltip
    test_sonus_box_hfw
    test_sonus_fui
    test_spinner_virtual
    test_subscriptions
    test_tree_arrays
    test_tree_tail
    test_text_buffer_churn
    test_text_ellipsize
    test_tooltip_geometry
    test_ui
    test_ui_floatwin
    test_ui_meta
    test_widget_bounds
    test_widget_dispatch_release
    test_widget_names
    test_widget_names_oom
    test_widgets_text
    test_window_desktop
    test_window_group_reentrancy
    test_platform_group_unregister
    test_platform_gfx01_fence_wait
    test_platform_gfx03_degraded
    test_platform_gfx04_frame_base
    test_platform_gfx10_rebuild_latch
    test_platform_gfx14_atlas_growth
    test_platform_gfx26_detach
    test_platform_evt_mouse_routing
    test_window_events
    test_window_phase2
    test_window_post
    test_window_post_dtor
    test_window_wait    test_zero_size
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

# MC6: дифференциальный тест геометрии (кэш против эталона без кэша,
# бит-в-бит). Production-кэш един (persistent, MC5) — тест собирается один
# раз против forma_test_instrumented.
add_executable(test_measure_differential test_measure_differential.c)
target_link_libraries(test_measure_differential PRIVATE forma_test_instrumented)
forma_target_flags(test_measure_differential)
forma_link_sanitizers(test_measure_differential)
forma_copy_runtime_dlls(test_measure_differential)
add_test(NAME test_measure_differential COMMAND test_measure_differential WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_measure_differential PROPERTIES TIMEOUT 300)

# Tooltip ownership: жизненный цикл панели/observers/content-поддерева при
# destroy владельца и окна — протокол shim-хуков аллокатора, тот же, что у
# test_popup_cleanup (живой счётчик аллокаций библиотеки). Линкуется с
# forma_test_instrumented_oom: механика совместима с ASan-интерцептором,
# поэтому баланс проверяется и в sanitizer-сборках.
add_executable(test_tooltip test_tooltip.c)
target_link_libraries(test_tooltip PRIVATE forma_test_instrumented_oom)
forma_target_flags(test_tooltip)
forma_link_sanitizers(test_tooltip)
forma_copy_runtime_dlls(test_tooltip)
add_test(NAME test_tooltip COMMAND test_tooltip WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_tooltip PROPERTIES TIMEOUT 300)

# OPT-02 + B1: инвалидация и жизненный цикл measure-кэша. OOM-шим нужен
# для точечного отказа calloc роста таблицы: связка та же, что у test_tooltip.
add_executable(test_measure_cache_invalidation test_measure_cache_invalidation.c)
target_link_libraries(test_measure_cache_invalidation PRIVATE forma_test_instrumented_oom)
forma_target_flags(test_measure_cache_invalidation)
forma_link_sanitizers(test_measure_cache_invalidation)
forma_copy_runtime_dlls(test_measure_cache_invalidation)
add_test(NAME test_measure_cache_invalidation COMMAND test_measure_cache_invalidation WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_measure_cache_invalidation PROPERTIES TIMEOUT 300)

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

# --- P1 §6: внешний доказательный воспроизводитель SDL3+GL ------------------
# Бинарник линкует ТОЛЬКО SDL3 — ни одного TU FormaGUI. Жизненный цикл
# (окно + GL 3.3 контекст + destroy) воспроизводит Mesa-утечку libGLX_mesa
# без FormaGUI: под LSan процесс обязан завершиться ненулевым кодом (23),
# поэтому тест регистрируется с WILL_FAIL и остаётся «зелёным» ровно пока
# внешняя утечка воспроизводится. Если Mesa/SDL перестанут течь, тест
# начнёт падать и напомнит снять WILL_FAIL и пересмотреть suppression.
# Отказ жизненного цикла SDL тоже даёт ненулевой exit — его отличают по
# печати "repro: FAIL" в логе. Регистрируется только в sanitizer-сборках
# на Linux (Windows: нет Mesa/LSan; gcc-пресеты: без LSan). Родитель
# подтверждает Mesa-сигнатуру в дочернем процессе с LSAN_OPTIONS без
# suppressions — тест красный, если Mesa перестала течь (сигнал снять
# tests/sanitizers/lsan_mesa.supp) или жизненный цикл SDL деградировал.
if(NOT WIN32 AND FORMA_SANITIZE_ADDRESS)
    add_executable(test_sdl_gl_external_repro test_sdl_gl_external_repro.c)
    target_link_libraries(test_sdl_gl_external_repro PRIVATE ${FORMA_SDL_TARGET})
    forma_target_flags(test_sdl_gl_external_repro)
    forma_link_sanitizers(test_sdl_gl_external_repro)
    forma_copy_runtime_dlls(test_sdl_gl_external_repro)
    add_test(NAME test_sdl_gl_external_repro
        COMMAND test_sdl_gl_external_repro
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_sdl_gl_external_repro
        PROPERTIES TIMEOUT 120)
endif()

# Контроль detection при активном Mesa suppression: дочерние режимы того
# же бинарника порождают утечку приложения / heap-buffer-overflow /
# невыровненную загрузку, родитель требует сигнатуры в выводе. Зелёный
# тест доказывает, что lsan_mesa.supp не скрывает ошибки памяти
# приложения и LSan/ASan/UBSan живы.
if(NOT WIN32 AND FORMA_SANITIZE_ADDRESS)
    add_executable(test_lsan_control test_lsan_control.c)
    forma_target_flags(test_lsan_control)
    forma_link_sanitizers(test_lsan_control)
    add_test(NAME test_lsan_control
        COMMAND test_lsan_control
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_lsan_control PROPERTIES TIMEOUT 120)
endif()

# --- B02: переносимый свип отказов аллокатора ------------------------------
# Библиотека линкуется копией forma_test_instrumented_oom с shim-механикой
# fault injection (см. forma_alloc_shim.h) — переносима на любой фронтенд
# и совместима с ASan-интерцептором; в sanitizer-сборках свип выполняется
# на реальном ASan-аллокаторе.

add_executable(test_alloc_sweep test_alloc_sweep.c)
target_link_libraries(test_alloc_sweep PRIVATE forma_test_instrumented_oom)
forma_target_flags(test_alloc_sweep)
forma_link_sanitizers(test_alloc_sweep)
# Фиксированный образ: атрибуция [LEAK]-сайтов через addr2line
# требует статичных адресов (как в раннерах oom_hardening).
# Флаги PE-образа — только Windows; на Linux ELF ld их не знает.
if(WIN32)
    target_link_options(test_alloc_sweep PRIVATE
        "-Wl,--disable-dynamicbase" "-Wl,--image-base,0x140000000")
endif()
forma_copy_runtime_dlls(test_alloc_sweep)
add_test(NAME test_alloc_sweep
    COMMAND test_alloc_sweep
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_alloc_sweep PROPERTIES TIMEOUT 900)

# MC6: свип отказов measure cache идёт через основной test_alloc_sweep:
# forma_test_instrumented_oom компилирует production-кэш (persistent, MC5),
# включая его аллоцирующие пути (calloc таблицы в begin, рост по давлению).
# Отдельных вариантных свипов больше нет — экспериментальные варианты
# кэша удалены из дерева после выбора победителя.

# --- Popup ownership: баланс аллокаций цикла окна ---------------------------
# Живой счётчик аллокаций библиотеки через shim-хуки (та же механика, что у
# test_alloc_sweep). Сценарии popup-жизненного цикла обязаны возвращать
# счётчик к значению до цикла create/destroy - без sanitizer-сборки это
# контроль утечек popup-реестра, content-поддеревьев и overlay-записей.

add_executable(test_popup_cleanup test_popup_cleanup.c)
target_link_libraries(test_popup_cleanup PRIVATE forma_test_instrumented_oom)
forma_target_flags(test_popup_cleanup)
forma_link_sanitizers(test_popup_cleanup)
forma_copy_runtime_dlls(test_popup_cleanup)
add_test(NAME test_popup_cleanup
    COMMAND test_popup_cleanup
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_popup_cleanup PROPERTIES TIMEOUT 300)

# --- D07: tray-доставка как владеющая задача очереди Window ------------------
# Тот же протокол shim-хуков аллокатора, что у test_popup_cleanup: отмена
# доставки (drop очереди при destroy, остаток flush с destroy_pending)
# обязана освобождать FormaTrayDelivery и task-ref tray через dtor задачи.

add_executable(test_tray_delivery test_tray_delivery.c)
target_link_libraries(test_tray_delivery PRIVATE forma_test_instrumented_oom)
forma_target_flags(test_tray_delivery)
forma_link_sanitizers(test_tray_delivery)
forma_copy_runtime_dlls(test_tray_delivery)
add_test(NAME test_tray_delivery
    COMMAND test_tray_delivery
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(test_tray_delivery PROPERTIES TIMEOUT 300)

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

# --- B02: бенчмарк-харнес W01-W14 (вручную, не CTest) ------------------------
# Запускается в отдельном Release-каталоге сборки; в Debug-числах смысла нет.
# -Wl,--wrap даёт счётчики аллокаций на секцию измерения (для P-фаз). В CTest
# не регистрируется: времена зависят от машины.

add_executable(bench_forma bench_forma.c)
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
add_executable(bench_b3 bench_b3.c)
target_link_libraries(bench_b3 PRIVATE forma_test_instrumented_oom)
forma_target_flags(bench_b3)
forma_link_sanitizers(bench_b3)
forma_copy_runtime_dlls(bench_b3)

# --- Этап 2 (FloatWin): стоимость спутников. Ручной запуск из корня в
# Release; в CTest не регистрируется (времена зависят от машины). RSS -
# GetProcessMemoryInfo (psapi на Windows) / getrusage.
add_executable(bench_floatwin bench_floatwin.c)
target_link_libraries(bench_floatwin PRIVATE forma_test_instrumented
    $<$<PLATFORM_ID:Windows>:psapi>)
forma_target_flags(bench_floatwin)
forma_link_sanitizers(bench_floatwin)
forma_copy_runtime_dlls(bench_floatwin)

# --- FONT-04: замер стоимости покрытия Unicode-диапазонов. Ручной запуск
# из корня репозитория, в CTest не регистрируется: времена зависят от машины.
add_executable(bench_font_ranges bench_font_ranges.c)
target_link_libraries(bench_font_ranges PRIVATE forma_test_instrumented)
forma_target_flags(bench_font_ranges)
forma_link_sanitizers(bench_font_ranges)
forma_copy_runtime_dlls(bench_font_ranges)

# --- Phase 2: стоимость диагностики в горячих путях. Ручной запуск из корня
# репозитория в Release-сборке, в CTest не регистрируется.
add_executable(bench_diag_phase2 bench_diag_phase2.c)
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
    add_library(${lib} STATIC ${FORMA_LIBRARY_SOURCES_ABS})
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
    add_executable(${exe} bench_measure_cache.c)
    target_compile_definitions(${exe} PRIVATE FORMA_BENCH_CONFIG_NAME="${name}")
    target_link_libraries(${exe} PRIVATE ${lib})
    forma_target_flags(${exe})
    forma_link_sanitizers(${exe})
    forma_copy_runtime_dlls(${exe})
    add_executable(${exe}_matrix bench_measure_matrix.c)
    target_compile_definitions(${exe}_matrix PRIVATE FORMA_BENCH_CONFIG_NAME="${name}")
    target_link_libraries(${exe}_matrix PRIVATE ${lib})
    forma_target_flags(${exe}_matrix)
    forma_link_sanitizers(${exe}_matrix)
    forma_copy_runtime_dlls(${exe}_matrix)
endfunction()

forma_add_measure_cache_bench(measure)

# --- B2: end-to-end бенчмарк Gaussian backdrop-эффектов (K=1..32 панелей).
# Ручной запуск из Release-каталога, в CTest не регистрируется.
add_executable(bench_gaussian_effects bench_gaussian_effects.c)
target_link_libraries(bench_gaussian_effects PRIVATE forma_test_instrumented)
forma_target_flags(bench_gaussian_effects)
forma_link_sanitizers(bench_gaussian_effects)
forma_copy_runtime_dlls(bench_gaussian_effects)

# --- Автономные Nuklear-тесты: только заголовок форка, без API FormaGUI ---

foreach(t test_font_atlas_overflow test_style_stack_stress test_nuklear_short_domain test_buffer_used_bytes test_nuklear_text_pixel_round
    test_rect_pixel_snap
    test_nuklear_kern_paths
    test_nuklear_float_geometry
    test_nuklear_a01_userdata_relocation test_nuklear_a02_build_before_begin
    test_nuklear_a03_utf_boundary test_nuklear_a08_input_spill
    test_nuklear_lay15_gate
    test_nuklear_a09_keyed_edit_gc test_nuklear_a10_rect_radius
    test_nuklear_a12_no_input_movable
    test_nuklear_a13_text_clamp test_nuklear_b01_clamp_linear test_nuklear_b03_vertex_fast
    test_nuklear_b05_add_clip
    test_nuklear_b04_add_text_batch
    test_nuklear_opt01_add_text_cull
    test_nuklear_b08_atlas_alpha8
    test_nuklear_b09_locate_coord
    test_nuklear_convert_alloc_failures
    test_nuklear_p1_color_alpha)
    add_executable(${t} ${t}.c)
    target_include_directories(${t} PRIVATE
        "${PROJECT_SOURCE_DIR}/src/includes"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    forma_target_flags(${t})
    forma_link_sanitizers(${t})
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

# --- Специализированные питон-раннеры (не нужны для сборки библиотеки) ----
# run_oom_tests.py: 4 OOM-харнесса x 2 режима, ~380 argv-кейсов с
#   управляемыми отказами аллокатора (guard pages + VEH + owner registry).
# run_nuklear_tests.py: 6 Nuklear-аудит-тестов x 2 режима с классификацией
#   диагностики. Оба раннера сами компилируют свои харнессы компилятором
#   из PATH, поэтому запускаются как обычные CTest-тесты.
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
    # Харнесс oom_hardening использует guard pages + VEH + MinGW-специфичные
    # флагы линкера — это Windows-only механика (этап E4), на других
    # платформах раннер завершается с ненулевым кодом сам: тест не
    # регистрируется, чтобы непройденный неподдерживаемый харнесс не
    # объявлялся пройденным или пропущенным.
    # nuklear_audit (TEST-07, аудит 2026-12-03): раннер поддерживает POSIX
    # детекцию faults через signals (run_nuklear_tests.py, posix-ветка),
    # поэтому регистрируется и на Linux — в CI он должен исполняться, а не
    # молча исчезать из набора.
    if(WIN32)
        add_test(NAME nuklear_audit
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_nuklear_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(nuklear_audit PROPERTIES TIMEOUT 1800)
        add_test(NAME oom_hardening
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_oom_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(oom_hardening PROPERTIES TIMEOUT 3600)
    elseif(UNIX)
        add_test(NAME nuklear_audit
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_nuklear_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(nuklear_audit PROPERTIES TIMEOUT 1800)
        message(STATUS "Non-Windows platform: oom_hardening is not registered (VEH/guard-page harnesses are Windows-only)")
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
# (PE — clang_rt.asan_dynamic-x86_64.dll, ELF — libclang_rt.asan*.so).
# Это ожидаемая зависимость sanitize-сборки, а не посторонний импорт.
if(FORMA_SANITIZE_ADDRESS)
    if(WIN32)
        list(APPEND FORMA_SDK_DEPS_LIST "clang_rt.asan_dynamic*")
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

set(FORMA_SDK_MATRIX_COMMON
    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
    -DCONSUMER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/sdk_find_package_consumer
    -DGENERATOR=${CMAKE_GENERATOR}
    -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    -DC_COMPILER=${CMAKE_C_COMPILER}
    ${FORMA_CONSUMER_CXX}
    ${FORMA_CONSUMER_TOOLCHAIN}
    -P ${CMAKE_SOURCE_DIR}/cmake/forma_sdk_matrix.cmake)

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
set_tests_properties(forma_sdk_matrix_dynamic_sdl PROPERTIES TIMEOUT 1800)

add_test(NAME forma_sdk_matrix_shared_only
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-shared-only-consumer
        -DEXPECT_CONSUMERS=2
        -DOPT_SHARED=ON -DOPT_STATIC=OFF -DOPT_SDL_STATIC=ON
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_shared_only PROPERTIES TIMEOUT 1800)

add_test(NAME forma_sdk_matrix_static_only
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-static-only
        -DPREFIX=${CMAKE_BINARY_DIR}/sdk-matrix-static-only-prefix
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-matrix-static-only-consumer
        -DEXPECT_CONSUMERS=2
        -DOPT_SHARED=OFF -DOPT_STATIC=ON -DOPT_SDL_STATIC=OFF
        ${FORMA_SDK_MATRIX_COMMON})
set_tests_properties(forma_sdk_matrix_static_only PROPERTIES TIMEOUT 1800)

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
    ${FORMA_CONSUMER_CXX}
    ${FORMA_CONSUMER_TOOLCHAIN}
    -P ${CMAKE_SOURCE_DIR}/cmake/forma_source_consumer_check.cmake)

add_test(NAME forma_source_subdir
    COMMAND ${CMAKE_COMMAND}
        -DMODE=subdir
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-source-subdir
        -DEXPECT_CONSUMERS=2
        ${FORMA_SOURCE_CONSUMER_COMMON})
set_tests_properties(forma_source_subdir PROPERTIES TIMEOUT 1800)

add_test(NAME forma_source_fetchcontent
    COMMAND ${CMAKE_COMMAND}
        -DMODE=fetchcontent
        -DCONSUMER_BINARY_DIR=${CMAKE_BINARY_DIR}/sdk-source-fetchcontent
        -DEXPECT_CONSUMERS=2
        ${FORMA_SOURCE_CONSUMER_COMMON})
set_tests_properties(forma_source_fetchcontent PROPERTIES TIMEOUT 1800)

# ASan: OOM fault-injection тесты (test_diag_journal и OOM-варианты) намеренно
# запрашивают огромные аллокации, ожидая NULL; дефолтный аллокатор ASan на
# таких размерах делает abort вместо возврата NULL. Флаг сохраняет семантику
# теста под санитизатором (не влияет на несанитизированные прогоны).
# Блок стоит ПОСЛЕ всех add_test/add_subdirectory: он охватывает весь набор
# (vqlab-раннеры запускают forma_vqlab.exe подпроцессом — без этой опции
# они унаследовали бы внешние ASAN_OPTIONS, включая неподдерживаемый на
# Windows detect_leaks=1, и гибли на старте).

# --- Visual Quality Lab (P0 §5/§6): production-code visual regression ------
# Сцены в tests/vqlab/src, раннер tests/vqlab/tools/regress.py (чистый
# Python, без numpy/PIL). Эталоны (goldens) машинно-специфичны: ключ
# env-tag (GPU/драйвер/масштаб), сет сравнивается только внутри своего
# окружения. Золотые артефакты локальной машины в репозиторий не попадают
# (tests/vqlab/golden/* в .gitignore); исключение — закоммиченный сет
# ci-llvmpipe, единственный исполняемый пиксельный оракул в CI. На хосте
# без эталонов статические тесты дают SKIP, детерминизм-сьюты
# (metrics/geometry/temporal) выполняются всегда: init = запись эталонов
# (BMP хранятся gzip-ом детерминированно) и побайтовое сравнение второго
# прогона (воспроизводимость); init вызывается только джобом
# vqlab_rebaseline, обычный прогон — только run.
add_subdirectory(vqlab)

if(Python3_FOUND)
    # Кодеком/шлюз-самопроверка: gzip-кодек эталонов, манифест, детекция
    # отсутствующих/обрезанных/повреждённых/посторонних файлов, контроль
    # окружения, запрет записи в golden/ из run и перенос сета через лог CI.
    # Только stdlib, GL не нужен — работает на любом хосте.
    add_test(NAME vqlab_golden_codec
        COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_SOURCE_DIR}/vqlab/tools/regress.py" selfcheck)
    set_tests_properties(vqlab_golden_codec PROPERTIES TIMEOUT 300)
endif()

if(TARGET forma_vqlab AND Python3_FOUND)
    set(FORMA_VQLAB_PY "${CMAKE_CURRENT_SOURCE_DIR}/vqlab/tools/regress.py")
    set(FORMA_VQLAB_EXE "$<TARGET_FILE:forma_vqlab>")

    add_test(NAME vqlab_selftest
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} selftest
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_selftest PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 2)

    # TEST-05 (аудит 2026-12-03): без --scenes — весь STATIC_SCENES (17):
    # raw_thin_lines, raw_fractional_grid, raw_nested_clip, widgets_hover
    # раньше не входили ни в один кейс. props — аналитический (текстовый)
    # оракул, переносимый между GPU; регистрируется обязательным кейсом.
    add_test(NAME vqlab_static_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run static
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_static_regression PROPERTIES
        TIMEOUT 1200 SKIP_RETURN_CODE 2)

    add_test(NAME vqlab_props_regression
        COMMAND ${Python3_EXECUTABLE} ${FORMA_VQLAB_PY} run props
            --exe ${FORMA_VQLAB_EXE})
    set_tests_properties(vqlab_props_regression PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 2)

    # init-кейсы (тавтология «сравни текущий прогон с самим собой») —
    # только в одноразовом CI-джобе vqlab_rebaseline. Обычный прогон — run:
    # сравнение с закоммиченным сетом env-tag=ci-llvmpipe; при отсутствии
    # эталонов видимый SKIP (return 2), а с FORMA_VQLAB_REQUIRE_GOLDENS=1
    # (релизный шлюз) — падение «pixel layer unverified».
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
        TIMEOUT 2400 SKIP_RETURN_CODE 2)
endif()

# --- Standalone Nuklear tests (P0 §4) ---------------------------------------
# §4.1/§4.2/§4.3: core, backend и contract без include-путей FormaGUI;
# guard-тест (компиляция бэкенда с ограниченными include-путями) не даёт
# обратной зависимости вернуться. Регистрация — tests/standalone/.
add_subdirectory(standalone)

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
