# Проверка runtime-зависимостей SDK: контракт самодостаточности FormaGUI.
#
# Использование:
#   cmake -DMODE=PE -DOBJDUMP=<objdump> -DFILE=<binary> -DALLOWED="a;b" -P forma_check_runtime_deps.cmake
#   cmake -DMODE=ELF -DREADELF=<readelf> -DFILE=<binary> -DALLOWED="a;b" -P forma_check_runtime_deps.cmake
#
# PE: имена зависимостей берутся из `objdump -p` ("DLL Name:"), сравнение
#     регистронезависимое; элемент ALLOWED с '*' трактуется как префикс.
# ELF: имена берутся из `readelf -d` (DT_NEEDED), сравнение также
#     регистронезависимое (паттерны и имена приводятся к нижнему регистру).
# Нарушение — фатальная ошибка скрипта (ctest-тест падает), не предупреждение.

if(NOT MODE OR NOT FILE)
    message(FATAL_ERROR
        "Usage: cmake -DMODE=PE|ELF -DFILE=<binary> -DALLOWED=\"list\" -P forma_check_runtime_deps.cmake")
endif()

set(FORMA_DEPS "")
if(MODE STREQUAL "PE")
    if(NOT OBJDUMP)
        message(FATAL_ERROR "PE mode requires -DOBJDUMP=<path to objdump>")
    endif()
    execute_process(COMMAND "${OBJDUMP}" -p "${FILE}"
        OUTPUT_VARIABLE forma_deps_raw
        RESULT_VARIABLE forma_deps_res
        ERROR_VARIABLE forma_deps_err)
    if(forma_deps_res)
        message(FATAL_ERROR "objdump -p ${FILE} failed (${forma_deps_res}): ${forma_deps_err}")
    endif()
    string(REGEX MATCHALL "DLL Name:[ ]*[^\r\n]*" forma_deps_lines "${forma_deps_raw}")
    foreach(_l ${forma_deps_lines})
        string(REGEX REPLACE "DLL Name:[ ]*" "" _n "${_l}")
        string(STRIP "${_n}" _n)
        string(TOLOWER "${_n}" _n)
        list(APPEND FORMA_DEPS "${_n}")
    endforeach()
elseif(MODE STREQUAL "ELF")
    if(NOT READELF)
        message(FATAL_ERROR "ELF mode requires -DREADELF=<path to readelf>")
    endif()
    execute_process(COMMAND "${READELF}" -d "${FILE}"
        OUTPUT_VARIABLE forma_deps_raw
        RESULT_VARIABLE forma_deps_res
        ERROR_VARIABLE forma_deps_err)
    if(forma_deps_res)
        message(FATAL_ERROR "readelf -d ${FILE} failed (${forma_deps_res}): ${forma_deps_err}")
    endif()
    string(REGEX MATCHALL "\\(NEEDED\\)[^\r\n]*" forma_deps_lines "${forma_deps_raw}")
    foreach(_l ${forma_deps_lines})
        string(REGEX REPLACE ".*\\[(.*)\\].*" "\\1" _n "${_l}")
        string(TOLOWER "${_n}" _n)
        list(APPEND FORMA_DEPS "${_n}")
    endforeach()
else()
    message(FATAL_ERROR "Unknown MODE '${MODE}' (expected PE or ELF)")
endif()

set(FORMA_DEPS_VIOLATIONS "")
foreach(_dep ${FORMA_DEPS})
    set(_ok FALSE)
    foreach(_pattern ${ALLOWED})
        string(TOLOWER "${_pattern}" _pattern)
        if(_pattern MATCHES "\\*")
            string(REPLACE "*" "" _prefix "${_pattern}")
            string(FIND "${_dep}" "${_prefix}" _pos)
            if(_pos EQUAL 0)
                set(_ok TRUE)
                break()
            endif()
        elseif(_dep STREQUAL _pattern)
            set(_ok TRUE)
            break()
        endif()
    endforeach()
    if(NOT _ok)
        list(APPEND FORMA_DEPS_VIOLATIONS "${_dep}")
    endif()
endforeach()

if(FORMA_DEPS_VIOLATIONS)
    message(FATAL_ERROR
        "SDK runtime dependency check FAILED for ${FILE}\n"
        "Forbidden shared dependencies: ${FORMA_DEPS_VIOLATIONS}\n"
        "Allowed: ${ALLOWED}\n"
        "Full dependency list: ${FORMA_DEPS}")
endif()

message(STATUS "SDK runtime dependency check OK for ${FILE}: ${FORMA_DEPS}")
