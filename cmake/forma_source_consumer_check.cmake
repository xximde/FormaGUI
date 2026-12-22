# Подключение FormaGUI из исходников потребителем — без установленного SDK.
# Два способа (MODE):
#   subdir        — add_subdirectory(<корень репозитория FormaGUI>);
#   fetchcontent  — FetchContent_MakeAvailable из локального checkout:
#                   FETCHCONTENT_SOURCE_DIR_FORMAGUI указывает тест-скрипт
#                   на корень репозитория, FETCHCONTENT_FULLY_DISCONNECTED=ON
#                   запрещает сетевые обращения (GIT_REPOSITORY в
#                   FetchContent_Declare потребителя при этом не используется).
#
# Косвенно проверяется гейтинг PROJECT_IS_TOP_LEVEL в корневом
# CMakeLists.txt: демо и тесты FormaGUI в сборку потребителя не попадают.
#
# Аргументы: MODE, SOURCE_ROOT, CONSUMER_DIR, CONSUMER_BINARY_DIR,
# GENERATOR, MAKE_PROGRAM, C_COMPILER, EXPECT_CONSUMERS (опционально),
# SDL_PACKAGE_DIR (опционально — импорт готового SDL3-пакета: FormaGUI в
# подпроекте линкуется с seed-SDL3 вместо вендор-сборки),
# CXX_COMPILER (опционально — тот же тулчейн, что у родительской сборки),
# C_COMPILER_TARGET / CXX_COMPILER_TARGET (опционально — target компилятора,
# как в родительской сборке: clang на Windows без target берёт MSVC-flavor
# с lld-link), TOOLCHAIN_FILE (опционально — пробрасывается в consumer
# configure: без файла cross-тулчейн теряет target/sysroot/flags).

if(NOT DEFINED MODE OR NOT MODE MATCHES "^(subdir|fetchcontent)$")
    message(FATAL_ERROR "forma_source_consumer: MODE=${MODE} — ожидается subdir|fetchcontent")
endif()
foreach(v IN ITEMS SOURCE_ROOT CONSUMER_DIR CONSUMER_BINARY_DIR
        GENERATOR MAKE_PROGRAM C_COMPILER)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "forma_source_consumer: не задан -D${v}")
    endif()
endforeach()

set(forma_sc_cxx "")
if(CXX_COMPILER)
    list(APPEND forma_sc_cxx -DCMAKE_CXX_COMPILER=${CXX_COMPILER})
endif()
if(CXX_COMPILER_TARGET)
    list(APPEND forma_sc_cxx -DCMAKE_CXX_COMPILER_TARGET=${CXX_COMPILER_TARGET})
endif()
set(forma_sc_ctarget "")
if(C_COMPILER_TARGET)
    list(APPEND forma_sc_ctarget -DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET})
endif()
set(forma_sc_toolchain "")
if(TOOLCHAIN_FILE)
    list(APPEND forma_sc_toolchain -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE})
endif()
set(forma_sc_extra "")
if(MODE STREQUAL "fetchcontent")
    list(APPEND forma_sc_extra
        -DFETCHCONTENT_SOURCE_DIR_FORMAGUI=${SOURCE_ROOT}
        -DFETCHCONTENT_FULLY_DISCONNECTED=ON)
else()
    list(APPEND forma_sc_extra -DFORMA_SOURCE_ROOT=${SOURCE_ROOT})
endif()
if(SDL_PACKAGE_DIR)
    if(NOT EXISTS "${SDL_PACKAGE_DIR}/lib/cmake/SDL3/SDL3Config.cmake")
        message(FATAL_ERROR "forma_source_consumer [${MODE}]: ${SDL_PACKAGE_DIR} не содержит SDL3-пакет (сначала forma_sdk_sdl_seed)")
    endif()
    list(APPEND forma_sc_extra -DFORMA_SDL_PACKAGE_DIR=${SDL_PACKAGE_DIR})
endif()

# Дерево сборки потребителя — одноразовое: устаревший CMakeCache из прежнего
# запуска (с другим тулчейном) не перепроверяет компилятор и маскирует
# переданные флаги. Повторный запуск обязан стартовать с чистого дерева.
file(REMOVE_RECURSE "${CONSUMER_BINARY_DIR}")

# ВАЖНО: в execute_process кавычки вокруг ${VAR} не снимаются — путь
# передаётся без обрамляющих кавычек (см. forma_sdk_find_package_check.cmake).
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S "${CONSUMER_DIR}"
        -B "${CONSUMER_BINARY_DIR}"
        -G "${GENERATOR}"
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        ${forma_sc_ctarget}
        ${forma_sc_cxx}
        ${forma_sc_toolchain}
        -DCMAKE_BUILD_TYPE=Debug
        -DFORMA_INTEGRATION_MODE=${MODE}
        ${forma_sc_extra}
    RESULT_VARIABLE forma_sc_res
    OUTPUT_VARIABLE forma_sc_out
    ERROR_VARIABLE forma_sc_err)
if(forma_sc_res)
    message(FATAL_ERROR "forma_source_consumer [${MODE}]: configure FAILED (${forma_sc_res}):\n${forma_sc_out}\n${forma_sc_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${CONSUMER_BINARY_DIR}"
    RESULT_VARIABLE forma_sc_res
    OUTPUT_VARIABLE forma_sc_out
    ERROR_VARIABLE forma_sc_err)
if(forma_sc_res)
    message(FATAL_ERROR "forma_source_consumer [${MODE}]: build FAILED (${forma_sc_res}):\n${forma_sc_out}\n${forma_sc_err}")
endif()

file(GLOB forma_sc_exes "${CONSUMER_BINARY_DIR}/consumer_*")
if(NOT forma_sc_exes)
    message(FATAL_ERROR "forma_source_consumer [${MODE}]: потребитель ничего не собрал")
endif()
list(LENGTH forma_sc_exes forma_sc_count)
if(DEFINED EXPECT_CONSUMERS AND NOT forma_sc_count EQUAL EXPECT_CONSUMERS)
    message(FATAL_ERROR
        "forma_source_consumer [${MODE}]: собралось ${forma_sc_count} "
        "consumer-exe, ожидалось ${EXPECT_CONSUMERS}")
endif()

foreach(forma_sc_exe IN LISTS forma_sc_exes)
    if(NOT WIN32)
        # Build-rpath линкует libFormaGUI.so из дерева сборки FormaGUI; путь
        # продублирован в LD_LIBRARY_PATH для симуляции ручного запуска.
        set(ENV{LD_LIBRARY_PATH}
            "${CONSUMER_BINARY_DIR}/FormaGUI:${CONSUMER_BINARY_DIR}/_deps/formagui-build:$ENV{LD_LIBRARY_PATH}")
    endif()
    execute_process(
        COMMAND "${forma_sc_exe}"
        RESULT_VARIABLE forma_sc_res
        TIMEOUT 60)
    if(NOT forma_sc_res EQUAL 0)
        message(FATAL_ERROR "forma_source_consumer [${MODE}]: ${forma_sc_exe} завершился с кодом ${forma_sc_res}")
    endif()
endforeach()

message(STATUS "forma_source_consumer OK [${MODE}]: FormaGUI собрана как подпроект, ${forma_sc_count} consumer(ов) собрано и запущено")
