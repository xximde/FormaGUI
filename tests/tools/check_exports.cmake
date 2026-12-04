# BUILD-04/BUILD-03 (аудит 2026-12-03): контракт экспорта FormaGUI.
# 1) Список публичных экспортов .dll/.so совпадает с закоммиченным
#    baseline (иначе — случайное добавление/исчезновение API);
# 2) внутренние префиксы (nk_, glad_, SDL_, stb_, forma_platform_,
#    forma_test_) в экспорт публичной библиотеки не попадают;
# 3) BUILD-03 parity: множество экспортов SHARED ⊆ глобальных символов
#    STATIC-архива — публичный surface не зависит от варианта линковки.
#
# Вызов:
#   cmake -DMODE=PE|ELF -DFILE=<shared> [-DSTATIC=<a file>]
#         -DBASELINE=<file> | -DOUT=<file> (режим генерации)
#         [-DSYMDUMP=<objdump>] -P этот-скрипт

if(NOT DEFINED MODE OR NOT DEFINED FILE)
    message(FATAL_ERROR "check_exports: -DMODE=PE|ELF and -DFILE=<library> required")
endif()
if(NOT EXISTS "${FILE}")
    message(FATAL_ERROR "check_exports: library not found: ${FILE}")
endif()
if(NOT SYMDUMP)
    set(SYMDUMP objdump)
endif()

if(MODE STREQUAL "PE")
    execute_process(COMMAND "${SYMDUMP}" -p "${FILE}"
        OUTPUT_VARIABLE _out ERROR_QUIET
        RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "check_exports: objdump -p failed on ${FILE}")
    endif()
    string(REGEX REPLACE "\r?\n" ";" _lines "${_out}")
    set(_exports "")
    set(_in_export FALSE)
    # Два печатателя PE-экспорта: GNU objdump («The Export Tables»,
    # строки «base[N] <addr> <name>») и llvm-objdump («Export Table:»,
    # таблица «<ordinal> <0xRVA> <name>» после заголовка «Ordinal RVA
    # Name»). clang-конфигурации фиксируют CMAKE_OBJDUMP=llvm-objdump.
    set(_export_dialect "")
    foreach(l IN LISTS _lines)
        if(l MATCHES "The Export Tables")
            set(_in_export TRUE)
            set(_export_dialect "gnu")
            continue()
        endif()
        if(l MATCHES "^Export Table:")
            set(_in_export TRUE)
            set(_export_dialect "llvm")
            continue()
        endif()
        if(_in_export AND _export_dialect STREQUAL "gnu"
           AND l MATCHES "base\[[ 0-9]+\][ ]+[0-9a-f]+[ ]+([A-Za-z_][A-Za-z0-9_]*)$")
            list(APPEND _exports "${CMAKE_MATCH_1}")
            continue()
        endif()
        if(_in_export AND _export_dialect STREQUAL "llvm"
           AND l MATCHES "^[ ]+[0-9]+ +0x[0-9a-fA-F]+ +([A-Za-z_][A-Za-z0-9_]*)$")
            list(APPEND _exports "${CMAKE_MATCH_1}")
            continue()
        endif()
        if(_in_export AND _export_dialect STREQUAL "llvm" AND l MATCHES "^[A-Za-z]")
            set(_in_export FALSE)
            set(_export_dialect "")
        elseif(_in_export AND _export_dialect STREQUAL "gnu" AND l MATCHES "^The ")
            set(_in_export FALSE)
            set(_export_dialect "")
        endif()
    endforeach()
else()
    execute_process(COMMAND "${SYMDUMP}" -T --defined-only "${FILE}"
        OUTPUT_VARIABLE _out ERROR_QUIET
        RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        execute_process(COMMAND readelf -W --dyn-syms "${FILE}"
            OUTPUT_VARIABLE _out ERROR_QUIET)
    endif()
    string(REGEX REPLACE "\r?\n" ";" _lines "${_out}")
    set(_exports "")
    foreach(l IN LISTS _lines)
        # objdump -T: "0000... g DF .text <size> <version> <name>"
        if(l MATCHES " g[ ]+[A-Z]+[ ]+\\.[a-z.]+[ ]+[0-9a-f]+[ ]+[A-Za-z][A-Za-z0-9._-]*[ ]+([A-Za-z_][A-Za-z0-9_]*)$")
            list(APPEND _exports "${CMAKE_MATCH_1}")
        # readelf: " Num: Value Size Type Bind Vis Ndx Name"
        elseif(l MATCHES "^[ ]+[0-9]+: [0-9a-f]+ [0-9]+ FUNC +GLOBAL +DEFAULT +[0-9]+ +([A-Za-z_][A-Za-z0-9_]*)$")
            list(APPEND _exports "${CMAKE_MATCH_1}")
        endif()
    endforeach()
endif()

set(_public "")
set(_leaked "")
set(_internal_prefixes "^(nk_|glad|SDL_|SDL3|stb_|forma_platform_|forma_test_)")
foreach(sym IN LISTS _exports)
    if(sym MATCHES "${_internal_prefixes}")
        list(APPEND _leaked "${sym}")
        continue()
    endif()
    if(sym MATCHES "^forma_")
        list(APPEND _public "${sym}")
    endif()
endforeach()
list(SORT _public)
list(REMOVE_DUPLICATES _public)
list(LENGTH _public _npub)

if(NOT BASELINE)
    if(NOT OUT)
        message(FATAL_ERROR "check_exports: генерация требует -DOUT=<file>")
    endif()
    string(REPLACE ";" "\n" _blob "${_public}")
    file(WRITE "${OUT}" "${_blob}\n")
    message(STATUS "check_exports: baseline written to ${OUT} (${_npub} symbols)")
    return()
endif()

set(_errors "")

if(_leaked)
    string(REPLACE ";" ", " _leaked_str "${_leaked}")
    string(APPEND _errors "internal symbols leaked into exports: ${_leaked_str}\n")
endif()

if(EXISTS "${BASELINE}")
    file(STRINGS "${BASELINE}" _baseline)
    list(SORT _baseline)
    list(REMOVE_DUPLICATES _baseline)
    set(_added "")
    set(_removed "")
    foreach(sym IN LISTS _public)
        if(NOT sym IN_LIST _baseline)
            list(APPEND _added "${sym}")
        endif()
    endforeach()
    foreach(sym IN LISTS _baseline)
        if(NOT sym IN_LIST _public)
            list(APPEND _removed "${sym}")
        endif()
    endforeach()
    if(_added OR _removed)
        string(REPLACE ";" ", " _added_str "${_added}")
        string(REPLACE ";" ", " _removed_str "${_removed}")
        string(APPEND _errors
            "export surface drifted from ${BASELINE}: added=[${_added_str}] removed=[${_removed_str}]\n")
    endif()
else()
    message(STATUS "check_exports: baseline ${BASELINE} absent (not seeded for this platform) - SKIP")
    return()
endif()

if(STATIC AND EXISTS "${STATIC}")
    execute_process(COMMAND "${SYMDUMP}" -t "${STATIC}"
        OUTPUT_VARIABLE _sout ERROR_QUIET RESULT_VARIABLE _src)
    if(_src EQUAL 0)
        string(REGEX REPLACE "\r?\n" ";" _slines "${_sout}")
        set(_sglobals "")
        foreach(l IN LISTS _slines)
            # objdump -t ELF: "addr g F .text <size> name"
            if(l MATCHES " g[ ]+[A-Z]+[ ]+\\.[a-zA-Z0-9._]+[ ]+[0-9a-f]+[ ]+([A-Za-z_][A-Za-z0-9_]*)$")
                list(APPEND _sglobals "${CMAKE_MATCH_1}")
            # objdump -t COFF (MinGW): "[ N](sec  S)(fl ..)(ty ..)(scl ..) (nx N) 0x.. name"
            # sec>=1 = символ определён в этом объекте archive (sec 0 = undefined).
            elseif(l MATCHES "\\(sec +[1-9][0-9]*\\).*0x[0-9a-f]+ +([A-Za-z_][A-Za-z0-9_]*)$")
                list(APPEND _sglobals "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        set(_missing "")
        foreach(sym IN LISTS _public)
            if(NOT sym IN_LIST _sglobals)
                list(APPEND _missing "${sym}")
            endif()
        endforeach()
        if(_missing)
            string(REPLACE ";" ", " _missing_str "${_missing}")
            string(APPEND _errors
                "SHARED exports absent from STATIC objects (variant drift, BUILD-03): ${_missing_str}\n")
        endif()
    else()
        message(STATUS "check_exports: cannot read STATIC archive ${STATIC} - parity skipped")
    endif()
endif()

if(_errors)
    message(FATAL_ERROR "check_exports: FAIL\n${_errors}")
endif()
message(STATUS "check_exports: OK (${_npub} public exports, no leaks)")
