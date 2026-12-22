# B01: матрица упаковки SDK — configure → build → install → find_package →
# run для поддерживаемых комбинаций вариантов FormaGUI и линковки SDL3,
# плюс проверка configure-отказа для единственной неподдерживаемой
# комбинации (guard в корневом CMakeLists.txt).
#
# Каждый вызов работает в собственном чистом дереве сборки и собственном
# install-префиксе — эквивалент чистой машины. Комбинации регистрируются
# в tests/CMakeLists.txt (forma_sdk_matrix_*):
#
#   guard         SHARED=ON  STATIC=OFF SDL=динамическая → configure падает:
#                 shared-only FormaGUI обязана нести SDL3 внутри себя
#   dynamic_sdl   SHARED=ON  STATIC=ON  SDL=динамическая → SDL_INSTALL=ON:
#                 SDL3.dll и пакет SDL3 устанавливаются рядом с FormaGUI,
#                 FormaGUIConfig транслирует SDL3::SDL3-shared Static-потребителю
#   shared_only   SHARED=ON  STATIC=OFF SDL=статическая   → SDL вообще не
#                 устанавливается, FormaGUIConfig без find_dependency(SDL3)
#   static_only   SHARED=OFF STATIC=ON  SDL=динамическая → единственный
#                 потребитель Static получает SDL3.dll из bin/ SDK
#
# Аргументы: SOURCE_DIR, BINARY_DIR, PREFIX, CONSUMER_DIR, CONSUMER_BINARY_DIR,
# GENERATOR, MAKE_PROGRAM, C_COMPILER, OPT_SHARED, OPT_STATIC, OPT_SDL_STATIC,
# EXPECT_CONFIG_FAIL (опционально: комбинация должна быть отклонена на
# configure), EXPECT_CONSUMERS (опционально: сколько consumer-exe должно
# собраться из установленного пакета), SDL_PACKAGE_DIR + SDL_SEED_BINARY_DIR
# (опционально, вместе: импорт готового SDL3-пакета из seed-префикса вместо
# вендор-сборки; seed ставится в PREFIX рядом с FormaGUI — контракт
# «SDL3 рядом с SDK» FormaGUIConfig сохраняется), CXX_COMPILER (опционально —
# тот же тулчейн, что у родительской сборки), C_COMPILER_TARGET /
# CXX_COMPILER_TARGET (опционально — target компилятора, как в родительской
# сборке: clang на Windows без target берёт MSVC-flavor с lld-link и требует
# Windows SDK; GNU/MinGW target обязан наследоваться и родителем матрицы, и
# потребителем), TOOLCHAIN_FILE (опционально — пробрасывается в оба configure:
# без файла cross-тулчейн теряет target/sysroot/flags).

foreach(v IN ITEMS SOURCE_DIR BINARY_DIR PREFIX CONSUMER_DIR CONSUMER_BINARY_DIR
        GENERATOR MAKE_PROGRAM C_COMPILER OPT_SHARED OPT_STATIC OPT_SDL_STATIC)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "forma_sdk_matrix: не задан -D${v}")
    endif()
endforeach()

set(forma_mx_cxx "")
if(CXX_COMPILER)
    list(APPEND forma_mx_cxx -DCMAKE_CXX_COMPILER=${CXX_COMPILER})
endif()
if(CXX_COMPILER_TARGET)
    list(APPEND forma_mx_cxx -DCMAKE_CXX_COMPILER_TARGET=${CXX_COMPILER_TARGET})
endif()
set(forma_mx_ctarget "")
if(C_COMPILER_TARGET)
    list(APPEND forma_mx_ctarget -DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET})
endif()
set(forma_mx_toolchain "")
if(TOOLCHAIN_FILE)
    list(APPEND forma_mx_toolchain -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE})
endif()

# Деревья одноразовые: устаревший CMakeCache из прежнего запуска (с другим
# тулчейном) не перепроверяет компилятор и маскирует переданные флаги.
file(REMOVE_RECURSE "${BINARY_DIR}" "${CONSUMER_BINARY_DIR}" "${PREFIX}")

set(forma_mx_combo "SHARED=${OPT_SHARED} STATIC=${OPT_STATIC} SDL_STATIC=${OPT_SDL_STATIC}")

set(forma_mx_sdl_import "")
if(SDL_PACKAGE_DIR OR SDL_SEED_BINARY_DIR)
    if(NOT SDL_PACKAGE_DIR OR NOT SDL_SEED_BINARY_DIR)
        message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: SDL_PACKAGE_DIR и SDL_SEED_BINARY_DIR передаются вместе")
    endif()
    if(NOT EXISTS "${SDL_PACKAGE_DIR}/lib/cmake/SDL3/SDL3Config.cmake")
        message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: ${SDL_PACKAGE_DIR} не содержит SDL3-пакет (сначала forma_sdk_sdl_seed)")
    endif()
    list(APPEND forma_mx_sdl_import -DFORMA_SDL_PACKAGE_DIR=${SDL_PACKAGE_DIR})
endif()

# -O0 (Debug): матрица проверяет упаковку, а не скорость; компиляция быстрее.
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${SOURCE_DIR}"
        -B "${BINARY_DIR}"
        -G "${GENERATOR}"
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        ${forma_mx_ctarget}
        ${forma_mx_cxx}
        ${forma_mx_toolchain}
        -DCMAKE_BUILD_TYPE=Debug
        -DFORMA_BUILD_SHARED=${OPT_SHARED}
        -DFORMA_BUILD_STATIC=${OPT_STATIC}
        -DFORMA_SDL_STATIC=${OPT_SDL_STATIC}
        -DFORMA_BUILD_DEMOS=OFF
        -DBUILD_TESTING=OFF
        ${forma_mx_sdl_import}
    RESULT_VARIABLE forma_mx_res
    OUTPUT_VARIABLE forma_mx_out
    ERROR_VARIABLE forma_mx_err)

if(EXPECT_CONFIG_FAIL)
    if(forma_mx_res EQUAL 0)
        message(FATAL_ERROR
            "forma_sdk_matrix [${forma_mx_combo}]: ожидался configure-отказ, "
            "но конфигурация прошла")
    endif()
    # CMake переносит длинные сообщения: сверяем в одну строку.
    string(REGEX REPLACE "[\r\n\t ]+" " " forma_mx_err_flat "${forma_mx_err}")
    if(NOT forma_mx_err_flat MATCHES "requires FORMA_SDL_STATIC=ON")
        message(FATAL_ERROR
            "forma_sdk_matrix [${forma_mx_combo}]: configure отклонён, но "
            "не с ожидаемым сообщением:\n${forma_mx_err}")
    endif()
    message(STATUS "forma_sdk_matrix OK [${forma_mx_combo}]: configure отклонён с ожидаемым сообщением")
    return()
endif()

if(forma_mx_res)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: configure FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${BINARY_DIR}"
    RESULT_VARIABLE forma_mx_res
    OUTPUT_VARIABLE forma_mx_out
    ERROR_VARIABLE forma_mx_err)
if(forma_mx_res)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: build FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}" --prefix "${PREFIX}"
    RESULT_VARIABLE forma_mx_res
    OUTPUT_VARIABLE forma_mx_out
    ERROR_VARIABLE forma_mx_err)
if(forma_mx_res)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: install FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
endif()

# Импортный путь: seed-SDL3 ставится в тот же PREFIX (SDL3 рядом с FormaGUI —
# FormaGUIConfig ищет пакет строго по соседству, NO_DEFAULT_PATH). Рантайм
# SDL3.dll попадает в PREFIX/bin и уходит в deploy потребителя штатным гло́бом.
if(SDL_SEED_BINARY_DIR)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --install "${SDL_SEED_BINARY_DIR}" --prefix "${PREFIX}"
        RESULT_VARIABLE forma_mx_res
        OUTPUT_VARIABLE forma_mx_out
        ERROR_VARIABLE forma_mx_err)
    if(forma_mx_res)
        message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: seed SDL3 install FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
    endif()
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${CONSUMER_DIR}"
        -B "${CONSUMER_BINARY_DIR}"
        -G "${GENERATOR}"
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        ${forma_mx_ctarget}
        ${forma_mx_cxx}
        ${forma_mx_toolchain}
        -DCMAKE_PREFIX_PATH=${PREFIX}
        -DCMAKE_BUILD_TYPE=Debug
    RESULT_VARIABLE forma_mx_res
    OUTPUT_VARIABLE forma_mx_out
    ERROR_VARIABLE forma_mx_err)
if(forma_mx_res)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: consumer configure FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${CONSUMER_BINARY_DIR}"
    RESULT_VARIABLE forma_mx_res
    OUTPUT_VARIABLE forma_mx_out
    ERROR_VARIABLE forma_mx_err)
if(forma_mx_res)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: consumer build FAILED (${forma_mx_res}):\n${forma_mx_out}\n${forma_mx_err}")
endif()

if(WIN32)
    # Развёртывание как у реального потребителя: runtime-DLL из bin/ SDK
    # кладутся рядом с exe (FormaGUI.dll и — при динамической SDL3 — SDL3.dll).
    file(GLOB forma_mx_dlls "${PREFIX}/bin/*.dll")
    if(forma_mx_dlls)
        file(COPY ${forma_mx_dlls} DESTINATION "${CONSUMER_BINARY_DIR}")
    endif()
    file(GLOB forma_mx_exes "${CONSUMER_BINARY_DIR}/consumer_*.exe")
else()
    file(GLOB forma_mx_exes "${CONSUMER_BINARY_DIR}/consumer_*")
endif()

if(NOT forma_mx_exes)
    message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: потребитель ничего не собрал")
endif()
list(LENGTH forma_mx_exes forma_mx_exe_count)
if(DEFINED EXPECT_CONSUMERS AND NOT forma_mx_exe_count EQUAL EXPECT_CONSUMERS)
    message(FATAL_ERROR
        "forma_sdk_matrix [${forma_mx_combo}]: из установленного пакета "
        "собралось ${forma_mx_exe_count} consumer-exe, ожидалось ${EXPECT_CONSUMERS}")
endif()

foreach(forma_mx_exe IN LISTS forma_mx_exes)
    if(NOT WIN32)
        set(ENV{LD_LIBRARY_PATH} "${PREFIX}/lib")
    endif()
    execute_process(
        COMMAND "${forma_mx_exe}"
        RESULT_VARIABLE forma_mx_res
        TIMEOUT 60)
    if(NOT forma_mx_res EQUAL 0)
        message(FATAL_ERROR "forma_sdk_matrix [${forma_mx_combo}]: ${forma_mx_exe} завершился с кодом ${forma_mx_res}")
    endif()
endforeach()

message(STATUS "forma_sdk_matrix OK [${forma_mx_combo}]: install → find_package → ${forma_mx_exe_count} consumer(ов) собрано и запущено")
