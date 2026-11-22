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

set(FORMA_TESTS_BLACKBOX
    test_diag_dll_consumer
    test_font_atlas_cost
    test_forma_deep_nesting
    test_ui_bench
)

if(FORMA_BUILD_SHARED)
foreach(t IN LISTS FORMA_TESTS_BLACKBOX)
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} PRIVATE FormaGUI::Shared)
    forma_target_flags(${t})
    forma_link_sanitizers(${t})
    forma_copy_runtime_dlls(${t})
    add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(${t} PROPERTIES TIMEOUT 300)
endforeach()

# Статический двойник потребителя diag: та же линковка через SDK-таргет
# FormaGUI::Static (FORMA_STATIC приходит через INTERFACE-определения).
if(FORMA_BUILD_STATIC)
    add_executable(test_diag_dll_consumer_static test_diag_dll_consumer.c)
    target_link_libraries(test_diag_dll_consumer_static PRIVATE FormaGUI::Static)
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
target_compile_definitions(forma_test_instrumented PUBLIC FORMA_BUILD)
target_link_libraries(forma_test_instrumented PUBLIC
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>)
forma_target_flags(forma_test_instrumented)
# Инструментирование копии production-кода должно совпадать с FormaGUI,
# иначе бело-ящичные тесты линкуют инструментированные TU вперемешку
# с неинструментированными.
forma_link_sanitizers(forma_test_instrumented)

#    Проверено эмпирически по #include: остальные 21 тест используют
#    внутренние заголовки src/ (типы/хуки аллокатора) и/или <SDL3/SDL.h>
#    для инжекции событий, поэтому чёрно-ящичными быть не могут.

set(FORMA_TESTS_WHITEBOX
    test_api_thread_guards
    test_background_state
    bench_gaussian
    test_box_cross_positions
    test_box_fill_solver
    test_box_scroll_padding
    test_diag_integration
    test_diag_journal
    test_diag_phase2
    test_diag_thread_state
    test_diag_tls_fail
    test_detached_composition
    test_staged_render_composition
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
    test_font_ranges
    test_font_resize
    test_gaussian_radius
    test_hit_region_oom
    test_hit_testing
    test_idmap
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
    test_measure_cache_invalidation
    test_multiline_scrollbar
    test_namemap
    test_numeric_bounds
    test_overlay_bookkeeping
    test_padding_spacing
    test_platform_system
    test_popup
    test_popup_focus
    test_popup_registry_fail
    test_post_structural
    test_raw_events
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
    test_tooltip
    test_tooltip_geometry
    test_ui
    test_ui_meta
    test_widget_bounds
    test_widget_names
    test_widget_names_oom
    test_widgets_text
    test_window_desktop
    test_window_events
    test_window_post
    test_window_wait
    test_zero_size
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

# Tooltip ownership: жизненный цикл панели/observers/content-поддерева при
# destroy владельца и окна — тот же протокол wrap-аллокатора, что у
# test_popup_cleanup (живой счётчик аллокаций процесса).
# Wrap-интерпозиция malloc несовместима с ASan-интерцептором (рекурсия в
# pre-main → stack overflow), в санитайзерных конфигурациях отключается:
# там детекцию утечек ведёт сам ASan. Санитайзеры включаются двумя путями —
# опции FORMA_SANITIZE_* (presets, CI) или напрямую через CMAKE_C_FLAGS
# (ручные конфигурации) — гард обязан закрывать оба.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC
        AND NOT FORMA_SANITIZE_FLAGS AND NOT CMAKE_C_FLAGS MATCHES "-fsanitize")
    target_link_options(test_tooltip PRIVATE
        "-Wl,--wrap=malloc" "-Wl,--wrap=calloc"
        "-Wl,--wrap=realloc" "-Wl,--wrap=free")
endif()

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
# Тест линкуется с -Wl,--wrap=malloc/calloc/realloc/free (GNU ld/lld: MinGW,
# Linux) и отказывает библиотеке в N-й аллокации каждого сценария. Механика
# неприменима к MSVC-фронтенду (clang-cl) — там тест не регистрируется.

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    add_executable(test_alloc_sweep test_alloc_sweep.c)
    target_link_libraries(test_alloc_sweep PRIVATE forma_test_instrumented)
    forma_target_flags(test_alloc_sweep)
    forma_link_sanitizers(test_alloc_sweep)
    target_link_options(test_alloc_sweep PRIVATE
        "-Wl,--wrap=malloc" "-Wl,--wrap=calloc"
        "-Wl,--wrap=realloc" "-Wl,--wrap=free")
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
endif()

# --- Popup ownership: баланс аллокаций цикла окна ---------------------------
# Живой счётчик аллокаций процесса через -Wl,--wrap (та же переносимая
# механика, что у test_alloc_sweep; MSVC-фронтенд не поддерживается).
# Сценарии popup-жизненного цикла обязаны возвращать счётчик к значению
# до цикла create/destroy - без sanitizer-сборки это контроль утечек
# popup-реестра, content-поддеревьев и overlay-записей.

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    add_executable(test_popup_cleanup test_popup_cleanup.c)
    target_link_libraries(test_popup_cleanup PRIVATE forma_test_instrumented)
    forma_target_flags(test_popup_cleanup)
    forma_link_sanitizers(test_popup_cleanup)
    target_link_options(test_popup_cleanup PRIVATE
        "-Wl,--wrap=malloc" "-Wl,--wrap=calloc"
        "-Wl,--wrap=realloc" "-Wl,--wrap=free")
    forma_copy_runtime_dlls(test_popup_cleanup)
    add_test(NAME test_popup_cleanup
        COMMAND test_popup_cleanup
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_popup_cleanup PROPERTIES TIMEOUT 300)
endif()

# --- D07: tray-доставка как владеющая задача очереди Window ------------------
# Тот же протокол wrap-аллокатора, что у test_popup_cleanup: отмена доставки
# (drop очереди при destroy, остаток flush с destroy_pending) обязана
# освобождать FormaTrayDelivery и task-ref tray через dtor задачи.

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    add_executable(test_tray_delivery test_tray_delivery.c)
    target_link_libraries(test_tray_delivery PRIVATE forma_test_instrumented)
    forma_target_flags(test_tray_delivery)
    forma_link_sanitizers(test_tray_delivery)
    target_link_options(test_tray_delivery PRIVATE
        "-Wl,--wrap=malloc" "-Wl,--wrap=calloc"
        "-Wl,--wrap=realloc" "-Wl,--wrap=free")
    forma_copy_runtime_dlls(test_tray_delivery)
    add_test(NAME test_tray_delivery
        COMMAND test_tray_delivery
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(test_tray_delivery PROPERTIES TIMEOUT 300)
endif()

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
target_link_libraries(bench_forma PRIVATE forma_test_instrumented)
forma_target_flags(bench_forma)
forma_link_sanitizers(bench_forma)
target_compile_definitions(bench_forma PRIVATE
    BENCH_BUILD_TYPE="${CMAKE_BUILD_TYPE}" BENCH_COMPILER="${CMAKE_C_COMPILER_ID}")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    target_link_options(bench_forma PRIVATE
        "-Wl,--wrap=malloc" "-Wl,--wrap=calloc"
        "-Wl,--wrap=realloc" "-Wl,--wrap=free")
endif()
forma_copy_runtime_dlls(bench_forma)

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

# --- Автономные Nuklear-тесты: только заголовок форка, без API FormaGUI ---

foreach(t test_font_atlas_overflow test_style_stack_stress test_nuklear_short_domain test_buffer_used_bytes test_nuklear_text_pixel_round
    test_nuklear_a01_userdata_relocation test_nuklear_a02_build_before_begin
    test_nuklear_a03_utf_boundary test_nuklear_a08_input_spill
    test_nuklear_a09_keyed_edit_gc test_nuklear_a10_rect_radius
    test_nuklear_a12_no_input_movable
    test_nuklear_a13_text_clamp test_nuklear_b01_clamp_linear test_nuklear_b03_vertex_fast
    test_nuklear_b05_add_clip
    test_nuklear_b04_add_text_batch
    test_nuklear_opt01_add_text_cull
    test_nuklear_b08_atlas_alpha8
    test_nuklear_b09_locate_coord
    test_nuklear_convert_alloc_failures)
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
set_tests_properties(test_font_atlas_overflow test_style_stack_stress_static
    test_style_stack_stress_scroll test_nuklear_short_domain test_buffer_used_bytes
    test_nuklear_text_pixel_round test_nuklear_a01_userdata_relocation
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
    test_nuklear_convert_alloc_failures PROPERTIES TIMEOUT 300)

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
    # Харнесссы обоих раннеров используют guard pages + VEH + owner registry
    # и MinGW-специфичные флагы линкера — это Windows-only механика (этап E4).
    # На других платформах тесты не регистрируются вовсе: неподдерживаемый
    # тест не объявляется ни пройденным, ни пропущенным; сами раннеры при
    # ручном запуске вне Windows завершаются с ненулевым кодом.
    if(WIN32)
        add_test(NAME nuklear_audit
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_nuklear_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(nuklear_audit PROPERTIES TIMEOUT 1800)
        add_test(NAME oom_hardening
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/run_oom_tests.py"
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(oom_hardening PROPERTIES TIMEOUT 3600)
    else()
        message(STATUS "Non-Windows platform: nuklear_audit and oom_hardening are not registered (VEH/guard-page harnesses are Windows-only)")
    endif()
else()
    message(STATUS "Python3 not found: nuklear_audit and oom_hardening CTest entries are skipped")
endif()

# --- Интеграционный smoke-тест STATIC-варианта -----------------------------
# Полный цикл публичного API со статической библиотекой: без FormaGUI.dll,
# зависимости SDL3 приходят транзитивно через INTERFACE FormaGUIStatic.

if(FORMA_BUILD_STATIC)
    add_executable(static_smoke static_smoke.c)
    target_link_libraries(static_smoke PRIVATE FormaGUI::Static)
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
