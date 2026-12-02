# --- Visual Quality Lab (P0 section 5) --------------------------------------
# Лаборатория проверяет реальный production-код: линкуется со статической
# копией production-источников forma_test_instrumented (те же
# FORMA_LIBRARY_SOURCES_ABS, см. tests/CMakeLists.txt). DLL внутренних
# символов (nk_*) не экспортирует, поэтому raw-сцены возможны только через
# статическую линковку. Копия живёт только внутри tests/ и не попадает
# ни в библиотеку, ни в install.

if(NOT TARGET forma_test_instrumented)
    return()
endif()

# scene_prof.c переопределяет malloc/calloc/realloc/free (счётчики аллокаций).
# Под ASan/UBSan такой override конфликтует с перехватчиком рантайма, а
# prof-сцены в CTest не участвуют (ручные прогоны на локальной машине) —
# под санитайзерами цель собирается без них; main.c получает
# FORMA_VQLAB_NO_PROF и сообщает об отсутствии prof-сцен.
set(FORMA_VQLAB_PROF_SOURCES src/scene_prof.c)
set(FORMA_VQLAB_PROF_DISABLED OFF)
if(FORMA_SANITIZE_ADDRESS OR FORMA_SANITIZE_UNDEFINED)
    set(FORMA_VQLAB_PROF_SOURCES "")
    set(FORMA_VQLAB_PROF_DISABLED ON)
endif()

add_executable(forma_vqlab
    src/main.c
    src/capture.c
    src/scene_forma.c
    src/scene_raw.c
    src/scene_dyn.c
    ${FORMA_VQLAB_PROF_SOURCES}
)
if(FORMA_VQLAB_PROF_DISABLED)
    target_compile_definitions(forma_vqlab PRIVATE FORMA_VQLAB_NO_PROF)
endif()
target_include_directories(forma_vqlab PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/includes
    ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(forma_vqlab PRIVATE forma_test_instrumented
    $<$<PLATFORM_ID:Windows>:psapi>)
forma_target_flags(forma_vqlab)
forma_link_sanitizers(forma_vqlab)
