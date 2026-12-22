# Seed SDL3: чистая configure → build → install vendor/SDL как самостоятельного
# пакета в собственный префикс. Единственное clean-machine доказательство SDL3
# на конфигурацию (shared/static) в стандартном цикле; импортирующие SDK-циклы
# ссылаются на префикс через FORMA_SDL_PACKAGE_DIR (opt-in путь корневого
# CMakeLists.txt, эквивалентный потребителю с собственным SDL3).
#
# Инструментирование и конфигурация наследуются от родительской сборки
# (компилятор/target/toolchain_file): SAN-дерево получает инструментированный
# seed, Debug — обычный. Разные деревья не смешиваются.
#
# Аргументы: SOURCE_DIR (vendor/SDL), BINARY_DIR, PREFIX, OPT_SHARED, OPT_STATIC,
# GENERATOR, MAKE_PROGRAM, C_COMPILER, CXX_COMPILER (опционально),
# C_COMPILER_TARGET / CXX_COMPILER_TARGET (опционально), TOOLCHAIN_FILE
# (опционально).

foreach(v IN ITEMS SOURCE_DIR BINARY_DIR PREFIX OPT_SHARED OPT_STATIC
        GENERATOR MAKE_PROGRAM C_COMPILER)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "forma_sdk_sdl_seed: не задан -D${v}")
    endif()
endforeach()

set(forma_seed_cxx "")
if(CXX_COMPILER)
    list(APPEND forma_seed_cxx -DCMAKE_CXX_COMPILER=${CXX_COMPILER})
endif()
if(CXX_COMPILER_TARGET)
    list(APPEND forma_seed_cxx -DCMAKE_CXX_COMPILER_TARGET=${CXX_COMPILER_TARGET})
endif()
set(forma_seed_ctarget "")
if(C_COMPILER_TARGET)
    list(APPEND forma_seed_ctarget -DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET})
endif()
set(forma_seed_toolchain "")
if(TOOLCHAIN_FILE)
    list(APPEND forma_seed_toolchain -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE})
endif()

# Деревья одноразовые: устаревший CMakeCache (другой тулчейн) не перепроверяет
# компилятор и маскирует переданные флаги.
file(REMOVE_RECURSE "${BINARY_DIR}" "${PREFIX}")

# CMAKE_POSITION_INDEPENDENT_CODE=ON — эквивалент целевого свойства, которое
# корневой CMakeLists ставит на SDL3-static в вендор-пути для линковки в
# FormaGUI.so (Linux); на Windows избыточно, но безвредно. Остальные опции
# совпадают с вендор-путём: SDL_TEST_LIBRARY=OFF, остальное — дефолты SDL.
# Сборка Debug: SDK-циклы матрицы исторически конфигурируются в Debug
# (форма_sdk_matrix.cmake), seed повторяет эту конфигурацию.
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${SOURCE_DIR}"
        -B "${BINARY_DIR}"
        -G "${GENERATOR}"
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        ${forma_seed_ctarget}
        ${forma_seed_cxx}
        ${forma_seed_toolchain}
        -DCMAKE_BUILD_TYPE=Debug
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        -DSDL_SHARED=${OPT_SHARED}
        -DSDL_STATIC=${OPT_STATIC}
        -DSDL_TEST_LIBRARY=OFF
    RESULT_VARIABLE forma_seed_res
    OUTPUT_VARIABLE forma_seed_out
    ERROR_VARIABLE forma_seed_err)
if(forma_seed_res)
    message(FATAL_ERROR "forma_sdk_sdl_seed [SHARED=${OPT_SHARED} STATIC=${OPT_STATIC}]: configure FAILED (${forma_seed_res}):\n${forma_seed_out}\n${forma_seed_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${BINARY_DIR}"
    RESULT_VARIABLE forma_seed_res
    OUTPUT_VARIABLE forma_seed_out
    ERROR_VARIABLE forma_seed_err)
if(forma_seed_res)
    message(FATAL_ERROR "forma_sdk_sdl_seed [SHARED=${OPT_SHARED} STATIC=${OPT_STATIC}]: build FAILED (${forma_seed_res}):\n${forma_seed_out}\n${forma_seed_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}" --prefix "${PREFIX}"
    RESULT_VARIABLE forma_seed_res
    OUTPUT_VARIABLE forma_seed_out
    ERROR_VARIABLE forma_seed_err)
if(forma_seed_res)
    message(FATAL_ERROR "forma_sdk_sdl_seed [SHARED=${OPT_SHARED} STATIC=${OPT_STATIC}]: install FAILED (${forma_seed_res}):\n${forma_seed_out}\n${forma_seed_err}")
endif()

if(NOT EXISTS "${PREFIX}/lib/cmake/SDL3/SDL3Config.cmake")
    message(FATAL_ERROR
        "forma_sdk_sdl_seed [SHARED=${OPT_SHARED} STATIC=${OPT_STATIC}]: "
        "SDL3Config.cmake не найден в ${PREFIX}/lib/cmake/SDL3 — префикс не является SDL3-пакетом")
endif()

message(STATUS "forma_sdk_sdl_seed OK [SHARED=${OPT_SHARED} STATIC=${OPT_STATIC}]: SDL3 собран и установлен в ${PREFIX}")
