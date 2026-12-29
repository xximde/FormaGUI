# --- Standalone Nuklear tests (P0 section 4) --------------------------------
# §4.1 core: nuklear.h без FormaGUI; include-путь ограничен каталогом форка,
# поэтому случайное включение forma/*.h невозможно даже синтаксически.
# §4.2 backend: SDL3/GL3-приложение без исходников/заголовков/библиотек и
# include-путей FormaGUI: NK-конфиг задаёт сам TU, GL-декларации — mini_gl.h.
# §4.3 contract: hooks-механизм бэкенда; цель регистрируется только когда
# заголовок бэкенда экспортирует nk_sdl3_set_hooks (до рефакторинга не
# компилируется). Там же — guard: компиляция probe-TU с ограниченными
# include-путями; появление обратной зависимости = ошибка компиляции =
# падение теста.

add_executable(nk_core_standalone core/nk_core_standalone.c)
target_include_directories(nk_core_standalone PRIVATE
    "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
# NK_INCLUDE_FONT_BAKING тянет stb_truetype (sqrt/pow/acos/fmod): на Linux
# libm отдельная, mingw тянет математику CRT неявно.
target_link_libraries(nk_core_standalone PRIVATE
    $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
add_test(NAME nk_core_standalone
    COMMAND nk_core_standalone fonts/cascadia.ttf
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(nk_core_standalone PROPERTIES TIMEOUT 120)

add_executable(nk_backend_standalone backend/nk_backend_standalone.c)
target_include_directories(nk_backend_standalone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/backend"
    "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
target_link_libraries(nk_backend_standalone PRIVATE
    ${FORMA_SDL_TARGET}
    $<$<PLATFORM_ID:Windows>:opengl32>
    $<$<NOT:$<PLATFORM_ID:Windows>>:GL>
    $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
add_test(NAME nk_backend_standalone
    COMMAND nk_backend_standalone fonts/cascadia.ttf
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(nk_backend_standalone PROPERTIES TIMEOUT 300)

# Гейт должен перевычисляться при изменении заголовка бэкенда: file(READ)
# сама по себе configure-зависимость не регистрирует.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/src/includes/nuklear/nuklear_sdl3_gl3.h")
file(READ "${PROJECT_SOURCE_DIR}/src/includes/nuklear/nuklear_sdl3_gl3.h"
    _nk_sdl3_guard_header)
string(FIND "${_nk_sdl3_guard_header}" "nk_sdl3_set_hooks" _nk_hooks_pos)
if(NOT _nk_hooks_pos EQUAL -1)
    add_executable(nk_contract_standalone contract/nk_contract_standalone.c)
    target_include_directories(nk_contract_standalone PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/backend"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    target_link_libraries(nk_contract_standalone PRIVATE
        ${FORMA_SDL_TARGET}
        $<$<PLATFORM_ID:Windows>:opengl32>
        $<$<NOT:$<PLATFORM_ID:Windows>>:GL>
        $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
    add_test(NAME nk_contract_standalone
        COMMAND nk_contract_standalone fonts/cascadia.ttf
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(nk_contract_standalone PROPERTIES TIMEOUT 300)

    # GFX-13: потолок роста буферов вывода, классификация отказа, восстановление.
    add_executable(nk_gfx13_standalone backend/test_nuklear_gfx13_buffers.c)
    target_include_directories(nk_gfx13_standalone PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/backend"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    target_link_libraries(nk_gfx13_standalone PRIVATE
        ${FORMA_SDL_TARGET}
        $<$<PLATFORM_ID:Windows>:opengl32>
        $<$<NOT:$<PLATFORM_ID:Windows>>:GL>
        $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
    add_test(NAME nk_gfx13_standalone
        COMMAND nk_gfx13_standalone fonts/cascadia.ttf
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(nk_gfx13_standalone PROPERTIES TIMEOUT 300)

    # Этап 1 §0.3: отказ аллокации изоляции не латчится (восстановление).
    add_executable(nk_iso_oom_standalone backend/test_nuklear_iso_oom.c)
    target_include_directories(nk_iso_oom_standalone PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/backend"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    target_link_libraries(nk_iso_oom_standalone PRIVATE
        ${FORMA_SDL_TARGET}
        $<$<PLATFORM_ID:Windows>:opengl32>
        $<$<NOT:$<PLATFORM_ID:Windows>>:GL>
        $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
    add_test(NAME nk_iso_oom_standalone
        COMMAND nk_iso_oom_standalone
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(nk_iso_oom_standalone PROPERTIES TIMEOUT 300)

    add_executable(standalone_backend_guard EXCLUDE_FROM_ALL
        backend/guard_probe.c)
    target_include_directories(standalone_backend_guard PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/backend"
        "${PROJECT_SOURCE_DIR}/src/includes/nuklear")
    target_link_libraries(standalone_backend_guard PRIVATE
        ${FORMA_SDL_TARGET}
        $<$<PLATFORM_ID:Windows>:opengl32>
        $<$<NOT:$<PLATFORM_ID:Windows>>:GL>
        $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
    add_test(NAME standalone_backend_guard
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
            --target standalone_backend_guard --config $<CONFIG>)
    set_tests_properties(standalone_backend_guard PROPERTIES TIMEOUT 900)
endif()
