# Проверка полного цикла SDK: configure + build минимального потребителя
# установленного пакета через find_package(FormaGUI). Требует, чтобы
# forma_sdk_install уже установил пакет в PREFIX (ctest DEPENDS).
#
# Аргументы: SOURCE_DIR, BINARY_DIR, PREFIX, GENERATOR, MAKE_PROGRAM, C_COMPILER,
# CXX_COMPILER (опционально — тот же тулчейн, что у родительской сборки),
# C_COMPILER_TARGET / CXX_COMPILER_TARGET (опционально — target компилятора,
# как в родительской сборке: clang на Windows без target берёт MSVC-flavor
# с lld-link и требует Windows SDK; GNU/MinGW target обязан наследоваться),
# TOOLCHAIN_FILE (опционально — пробрасывается в consumer configure: без файла
# cross-тулчейн теряет target/sysroot/flags).

set(forma_fp_cxx "")
if(CXX_COMPILER)
    list(APPEND forma_fp_cxx -DCMAKE_CXX_COMPILER=${CXX_COMPILER})
endif()
if(CXX_COMPILER_TARGET)
    list(APPEND forma_fp_cxx -DCMAKE_CXX_COMPILER_TARGET=${CXX_COMPILER_TARGET})
endif()
set(forma_fp_ctarget "")
if(C_COMPILER_TARGET)
    list(APPEND forma_fp_ctarget -DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET})
endif()
set(forma_fp_toolchain "")
if(TOOLCHAIN_FILE)
    list(APPEND forma_fp_toolchain -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE})
endif()

# Дерево сборки потребителя — одноразовое: устаревший CMakeCache из прежнего
# запуска (с другим тулчейном) не перепроверяет компилятор и маскирует
# переданные флаги. Повторный запуск обязан стартовать с чистого дерева.
file(REMOVE_RECURSE "${BINARY_DIR}")

# ВАЖНО: в execute_process кавычки вокруг ${VAR} не снимаются — они вошли бы
# в значение аргумента. Путь передаётся без обрамляющих кавычек.
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S ${SOURCE_DIR}
        -B ${BINARY_DIR}
        -G ${GENERATOR}
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
        ${forma_fp_ctarget}
        ${forma_fp_cxx}
        ${forma_fp_toolchain}
        -DCMAKE_PREFIX_PATH=${PREFIX}
        -DCMAKE_BUILD_TYPE=Debug
    RESULT_VARIABLE forma_fp_res
    ERROR_VARIABLE forma_fp_err)
if(forma_fp_res)
    message(FATAL_ERROR "find_package consumer configure FAILED (${forma_fp_res}):\n${forma_fp_err}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${BINARY_DIR}"
    RESULT_VARIABLE forma_fp_res
    OUTPUT_VARIABLE forma_fp_out
    ERROR_VARIABLE forma_fp_err)
if(forma_fp_res)
    message(FATAL_ERROR "find_package consumer build FAILED (${forma_fp_res}):\n${forma_fp_out}\n${forma_fp_err}")
endif()

message(STATUS "find_package consumer OK: ${BINARY_DIR}")
