# Проверка полного цикла SDK: configure + build минимального потребителя
# установленного пакета через find_package(FormaGUI). Требует, чтобы
# forma_sdk_install уже установил пакет в PREFIX (ctest DEPENDS).
#
# Аргументы: SOURCE_DIR, BINARY_DIR, PREFIX, GENERATOR, MAKE_PROGRAM, C_COMPILER

# ВАЖНО: в execute_process кавычки вокруг ${VAR} не снимаются — они вошли бы
# в значение аргумента. Путь передаётся без обрамляющих кавычек.
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        -S ${SOURCE_DIR}
        -B ${BINARY_DIR}
        -G ${GENERATOR}
        -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}
        -DCMAKE_C_COMPILER=${C_COMPILER}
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
