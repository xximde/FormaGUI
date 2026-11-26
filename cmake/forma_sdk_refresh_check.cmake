# Обновление SDK в отдельном префиксе — проверка рецепта «Обновление»
# из документации (getting-started, раздел "Обновление").
#
# Полный цикл «старый SDK → новый SDK»:
#   1. install в PREFIX_OLD; потребитель configure/build/run против него.
#   2. install той же сборки в PREFIX_NEW (свежий каталог — новая версия
#      приходит в собственный префикс); повторный install поверх PREFIX_NEW
#      должен проходить: обновление поверх того же префикса не ломает пакет.
#   3. Потребитель пересобирается против PREFIX_NEW и запускается.
# PREFIX_OLD после обновления остаётся нетронутым — это путь отката.
#
# Аргументы: SOURCE_DIR, BINARY_DIR, PREFIX_OLD, PREFIX_NEW, CONSUMER_DIR,
# CONSUMER_BINARY_DIR (база: рядом создаются <base>-old и <base>-new),
# GENERATOR, MAKE_PROGRAM, C_COMPILER, CXX_COMPILER (опционально — тот же
# тулчейн, что у родительской сборки), C_COMPILER_TARGET /
# CXX_COMPILER_TARGET (опционально — target компилятора, как в родительской
# сборке: clang на Windows без target берёт MSVC-flavor с lld-link),
# TOOLCHAIN_FILE (опционально — пробрасывается в consumer configure: без файла
# cross-тулчейн теряет target/sysroot/flags).

foreach(v IN ITEMS SOURCE_DIR BINARY_DIR PREFIX_OLD PREFIX_NEW CONSUMER_DIR
        CONSUMER_BINARY_DIR GENERATOR MAKE_PROGRAM C_COMPILER)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "forma_sdk_refresh: не задан -D${v}")
    endif()
endforeach()

set(forma_rf_cxx "")
if(CXX_COMPILER)
    list(APPEND forma_rf_cxx -DCMAKE_CXX_COMPILER=${CXX_COMPILER})
endif()
if(CXX_COMPILER_TARGET)
    list(APPEND forma_rf_cxx -DCMAKE_CXX_COMPILER_TARGET=${CXX_COMPILER_TARGET})
endif()
set(forma_rf_ctarget "")
if(C_COMPILER_TARGET)
    list(APPEND forma_rf_ctarget -DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET})
endif()
set(forma_rf_toolchain "")
if(TOOLCHAIN_FILE)
    list(APPEND forma_rf_toolchain -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE})
endif()

file(REMOVE_RECURSE "${PREFIX_OLD}" "${PREFIX_NEW}"
    "${CONSUMER_BINARY_DIR}-old" "${CONSUMER_BINARY_DIR}-new")

function(forma_refresh_install prefix)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}" --prefix "${prefix}"
        RESULT_VARIABLE forma_rf_res
        OUTPUT_VARIABLE forma_rf_out
        ERROR_VARIABLE forma_rf_err)
    if(forma_rf_res)
        message(FATAL_ERROR "forma_sdk_refresh: install в ${prefix} FAILED (${forma_rf_res}):\n${forma_rf_out}\n${forma_rf_err}")
    endif()
endfunction()

function(forma_refresh_consumer prefix bin_dir)
    # ВАЖНО: в execute_process кавычки вокруг ${VAR} не снимаются — путь
    # передаётся без обрамляющих кавычек (см. forma_sdk_find_package_check.cmake).
    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            -S "${CONSUMER_DIR}"
            -B "${bin_dir}"
            -G "${GENERATOR}"
            -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
            -DCMAKE_C_COMPILER=${C_COMPILER}
            ${forma_rf_ctarget}
            ${forma_rf_cxx}
            ${forma_rf_toolchain}
            -DCMAKE_PREFIX_PATH=${prefix}
            -DCMAKE_BUILD_TYPE=Debug
        RESULT_VARIABLE forma_rf_res
        OUTPUT_VARIABLE forma_rf_out
        ERROR_VARIABLE forma_rf_err)
    if(forma_rf_res)
        message(FATAL_ERROR "forma_sdk_refresh: consumer configure против ${prefix} FAILED (${forma_rf_res}):\n${forma_rf_out}\n${forma_rf_err}")
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" --build "${bin_dir}"
        RESULT_VARIABLE forma_rf_res
        OUTPUT_VARIABLE forma_rf_out
        ERROR_VARIABLE forma_rf_err)
    if(forma_rf_res)
        message(FATAL_ERROR "forma_sdk_refresh: consumer build против ${prefix} FAILED (${forma_rf_res}):\n${forma_rf_out}\n${forma_rf_err}")
    endif()

    # Развёртывание как у реального потребителя: FormaGUI.dll (и SDL3.dll при
    # динамической SDL3) из bin/ SDK — рядом с exe.
    if(WIN32)
        file(GLOB forma_rf_dlls "${prefix}/bin/*.dll")
        if(forma_rf_dlls)
            file(COPY ${forma_rf_dlls} DESTINATION "${bin_dir}")
        endif()
    endif()

    file(GLOB forma_rf_exes "${bin_dir}/consumer_*")
    if(NOT forma_rf_exes)
        message(FATAL_ERROR "forma_sdk_refresh: против ${prefix} потребитель ничего не собрал")
    endif()
    foreach(forma_rf_exe IN LISTS forma_rf_exes)
        if(NOT WIN32)
            set(ENV{LD_LIBRARY_PATH} "${prefix}/lib")
        endif()
        execute_process(
            COMMAND "${forma_rf_exe}"
            RESULT_VARIABLE forma_rf_res
            TIMEOUT 60)
        if(NOT forma_rf_res EQUAL 0)
            message(FATAL_ERROR "forma_sdk_refresh: ${forma_rf_exe} завершился с кодом ${forma_rf_res}")
        endif()
    endforeach()
endfunction()

# 1. Старый SDK: install в PREFIX_OLD, потребитель работает против него.
forma_refresh_install("${PREFIX_OLD}")
if(NOT EXISTS "${PREFIX_OLD}/include/forma/forma.h")
    message(FATAL_ERROR "forma_sdk_refresh: PREFIX_OLD не содержит заголовков FormaGUI")
endif()
forma_refresh_consumer("${PREFIX_OLD}" "${CONSUMER_BINARY_DIR}-old")

# 2. Новый SDK: install в свежий PREFIX_NEW, затем повторно поверх —
#    обновление по месту не должно ломать пакет.
forma_refresh_install("${PREFIX_NEW}")
if(NOT EXISTS "${PREFIX_NEW}/include/forma/forma.h")
    message(FATAL_ERROR "forma_sdk_refresh: PREFIX_NEW не содержит заголовков FormaGUI")
endif()
forma_refresh_install("${PREFIX_NEW}")

# 3. Потребитель переключается на новый префикс и пересобирается.
#    PREFIX_OLD остаётся нетронутым (путь отката).
forma_refresh_consumer("${PREFIX_NEW}" "${CONSUMER_BINARY_DIR}-new")

message(STATUS "forma_sdk_refresh OK: install в старый и новый префиксы (включая повтор поверх), потребитель пересобран и запущен против нового префикса")
