# Форма защиты от регрессий размера (исследование binary-size-2026-12-17,
# директива владельца 11). Контролируются размеры КОНЕЧНЫХ эталонных
# приложений и библиотек, а не только архивов SDK.
#
# Регистрация: tests/CMakeLists.txt (форма `forma_size_guard`), где известны
# CMAKE_STRIP, идентификатор компилятора и конфигурация. Вручную:
#   cmake -DBUILD_DIR=<дерево> -DMANIFEST=<файл> -DSTRIP_TOOL=<strip>
#         -DPLATFORM=<windows|linux> -DCOMPILER=<id> -DCONFIG=<config> -DINSTR=<plain|san>
#         [-DMAX_GROWTH_PCT=<целое %>] [-DUPDATE=ON]
#         -P cmake/forma_size_guard.cmake
#
# В режиме `-P` нет ни кэша, ни CMAKE_BINARY_DIR: всё нужное приходит
# аргументами, временный каталог создаётся внутри дерева сборки.
#
# -DUPDATE=ON переснимает в манифесте строки СВОЕЙ оси
# (platform/compiler/config) и выходит успешно — это обновление эталона,
# а не проверка. Строки других осей сохраняются, поэтому один файл покрывает
# Windows-GCC, Windows-Clang, Linux-GCC и Linux-Clang в Debug и Release.
#
# Формат манифеста — одна строка на артефакт в состоянии:
#   <платформа>/<компилятор>/<конфигурация>/<состояние>/<артефакт> = <байт>
# Состояния: `disk` (файл как есть) и `stripped` (копия после strip;
# исходный артефакт не трогается). Архивы (.a) идут только в `disk`:
# удаление символов из архива почти ничего не снимает (-1 774 Б из
# 1 584 250) и меняет контракт поставки.

foreach(v IN ITEMS BUILD_DIR MANIFEST)
    if(NOT DEFINED ${v} OR NOT ${v})
        message(FATAL_ERROR "forma_size_guard: не задан -D${v}")
    endif()
endforeach()

if(NOT PLATFORM)
    if(WIN32)
        set(PLATFORM "windows")
    else()
        set(PLATFORM "linux")
    endif()
endif()
if(NOT COMPILER)
    set(COMPILER "unknown")
endif()
if(NOT CONFIG)
    set(CONFIG "none")
endif()
string(TOLOWER "${CONFIG}" CONFIG)
if(NOT INSTR)
    set(INSTR "plain")
endif()
string(TOLOWER "${INSTR}" INSTR)

# Допуск роста — целое число процентов (CMP0121 не мешает: сюда приходит
# строка, а дробные проценты целочисленной арифметике не нужны).
if(NOT DEFINED MAX_GROWTH_PCT OR MAX_GROWTH_PCT STREQUAL "")
    set(MAX_GROWTH_PCT 2)
endif()
if(NOT MAX_GROWTH_PCT MATCHES "^[0-9]+$")
    message(FATAL_ERROR
        "forma_size_guard: MAX_GROWTH_PCT должен быть целым числом процентов, "
        "получено «${MAX_GROWTH_PCT}»")
endif()

if(PLATFORM STREQUAL "windows")
    set(FSG_ITEMS
        "forma_static_a|libFormaGUIStatic.a|no"
        "forma_sdl_a|vendor/SDL/libSDL3.a|no"
        "forma_dll|FormaGUI.dll|yes"
        "forma_import_lib|libFormaGUI.dll.a|no"
        "app_sdk_consumer_static|tests/sdk_consumer_static.exe|yes"
        "app_demo_basic|bin/forma_demo_basic.exe|yes"
        "app_demo_declarative|bin/forma_demo_declarative.exe|yes"
        "app_demo_drag_studio|bin/forma_demo_drag_studio.exe|yes"
        "app_demo_floatwin|bin/forma_demo_floatwin.exe|yes"
        "app_demo_showcase|bin/forma_demo_showcase.exe|yes"
        "app_demo_studio|bin/forma_demo_studio.exe|yes"
    )
else()
    set(FSG_ITEMS
        "forma_static_a|libFormaGUIStatic.a|no"
        "forma_sdl_a|vendor/SDL/libSDL3.a|no"
        "forma_shared_so|libFormaGUI.so|yes"
        "app_sdk_consumer_static|tests/sdk_consumer_static|yes"
        "app_demo_basic|bin/forma_demo_basic|yes"
        "app_demo_declarative|bin/forma_demo_declarative|yes"
        "app_demo_drag_studio|bin/forma_demo_drag_studio|yes"
        "app_demo_floatwin|bin/forma_demo_floatwin|yes"
        "app_demo_showcase|bin/forma_demo_showcase|yes"
        "app_demo_studio|bin/forma_demo_studio|yes"
    )
endif()

set(FSG_PREFIX "${PLATFORM}/${COMPILER}/${CONFIG}/${INSTR}/")
set(FSG_TMP "${BUILD_DIR}/_forma-size-guard-tmp")
file(MAKE_DIRECTORY "${FSG_TMP}")

set(FSG_ROWS "")
set(FSG_MISSING "")
foreach(entry IN LISTS FSG_ITEMS)
    string(REPLACE "|" ";" e "${entry}")
    list(GET e 0 name)
    list(GET e 1 rel)
    list(GET e 2 strippable)
    set(path "${BUILD_DIR}/${rel}")
    if(NOT EXISTS "${path}")
        list(APPEND FSG_MISSING "${name} (${rel})")
        continue()
    endif()
    file(SIZE "${path}" bytes)
    list(APPEND FSG_ROWS "${FSG_PREFIX}disk/${name} = ${bytes}")
    if(strippable STREQUAL "yes" AND STRIP_TOOL AND EXISTS "${STRIP_TOOL}")
        set(copy "${FSG_TMP}/${name}.bin")
        configure_file("${path}" "${copy}" COPYONLY)
        execute_process(COMMAND "${STRIP_TOOL}" --strip-all "${copy}"
                        RESULT_VARIABLE fsg_res OUTPUT_QUIET ERROR_QUIET)
        if(fsg_res EQUAL 0 AND EXISTS "${copy}")
            file(SIZE "${copy}" sbytes)
            list(APPEND FSG_ROWS "${FSG_PREFIX}stripped/${name} = ${sbytes}")
        else()
            message(STATUS
                "forma_size_guard: strip не применился к ${rel} — состояние stripped пропущено")
        endif()
        file(REMOVE "${copy}")
    endif()
endforeach()

file(REMOVE_RECURSE "${FSG_TMP}")

if(FSG_MISSING)
    message(STATUS
        "forma_size_guard: артефакты отсутствуют (эта конфигурация их не создаёт): ${FSG_MISSING}")
endif()
if(NOT FSG_ROWS)
    message(FATAL_ERROR "forma_size_guard: в ${BUILD_DIR} нет ни одного наблюдаемого артефакта")
endif()


if(UPDATE)
    set(body "")
    if(EXISTS "${MANIFEST}")
        file(READ "${MANIFEST}" old)
        string(REPLACE "\n" ";" old_lines "${old}")
        set(kept "")
        foreach(l IN LISTS old_lines)
            string(FIND "${l}" "${FSG_PREFIX}" pos)
            if(NOT pos EQUAL 0)
                list(APPEND kept "${l}")
            endif()
        endforeach()
        list(JOIN kept "\n" body)
    endif()
    string(JOIN "\n" new_body ${FSG_ROWS})
    if(body)
        file(WRITE "${MANIFEST}" "${body}\n${new_body}\n")
    else()
        file(WRITE "${MANIFEST}" "${new_body}\n")
    endif()
    list(LENGTH FSG_ROWS n)
    # Строки печатаются и в UPDATE: лог CI на незнакомой оси становится
    # готовым материалом для засева манифеста (копируется без пересборки).
    string(JOIN "\n" fsg_update_text ${FSG_ROWS})
    message(STATUS "forma_size_guard: обновлено ${n} строк оси ${FSG_PREFIX} в ${MANIFEST}\n${fsg_update_text}")
    return()
endif()

if(NOT EXISTS "${MANIFEST}")
    message(FATAL_ERROR
        "forma_size_guard: эталон ${MANIFEST} отсутствует. Переснять: "
        "cmake -DBUILD_DIR=... -DMANIFEST=... -DUPDATE=ON -P cmake/forma_size_guard.cmake")
endif()

file(READ "${MANIFEST}" manifest)
string(REPLACE "\n" ";" manifest_lines "${manifest}")

set(FSG_BAD "")
set(FSG_NEW "")
set(FSG_REPORT "")
set(FSG_CHECKED 0)
foreach(row IN LISTS FSG_ROWS)
    string(REGEX REPLACE "^(.*) = [0-9]+$" "\\1" key "${row}")
    string(REGEX REPLACE "^.* = ([0-9]+)$" "\\1" actual "${row}")
    string(FIND "${key}" "${FSG_PREFIX}" pos)
    if(NOT pos EQUAL 0)
        continue()
    endif()
    set(base "")
    foreach(l IN LISTS manifest_lines)
        # Выход MATCH — обязательный именованный слот: string(REGEX MATCH
        # <regex> <out-var> <input>). Пустой out-var съедал следующий аргумент,
        # регулярка применялась к имени переменной, и проверка молча сверяла
        # 0 строк (зелёный всегда).
        string(REGEX MATCH "^([A-Za-z0-9_./-]+) = ([0-9]+)$" fsg_lm "${l}")
        if(fsg_lm AND CMAKE_MATCH_1 STREQUAL key)
            set(base "${CMAKE_MATCH_2}")
            break()
        endif()
    endforeach()
    if(base STREQUAL "")
        list(APPEND FSG_NEW "${key} (новое: ${actual} Б)")
        continue()
    endif()
    math(EXPR checked "${FSG_CHECKED} + 1")
    set(FSG_CHECKED "${checked}")
    math(EXPR limit "${base} * (100 + ${MAX_GROWTH_PCT}) / 100")
    math(EXPR delta "${actual} - ${base}")
    list(APPEND FSG_REPORT "  ${key}: эталон ${base} Б, факт ${actual} Б (${delta})")
    if(actual GREATER limit)
        list(APPEND FSG_BAD "${key}: ${base} -> ${actual} Б (+${delta} Б, допуск ${MAX_GROWTH_PCT} %)")
    endif()
endforeach()

string(JOIN "\n" report_text ${FSG_REPORT})
message(STATUS "forma_size_guard: ось ${FSG_PREFIX}, сверено ${FSG_CHECKED} строк, допуск роста ${MAX_GROWTH_PCT} %")
if(FSG_CHECKED EQUAL 0)
    message(FATAL_ERROR
        "forma_size_guard: в манифесте нет ни одной строки оси ${FSG_PREFIX}. "
        "Новая платформа/компилятор/конфигурация требуют пересъёмки эталона (-DUPDATE=ON); "
        "без строк проверка была бы молча зелёной.")
endif()
if(report_text)
    message(STATUS "forma_size_guard:\n${report_text}")
endif()
if(FSG_NEW)
    message(STATUS "forma_size_guard: без эталона (в манифест не внесены): ${FSG_NEW}")
endif()
if(FSG_BAD)
    string(JOIN "\n  " bad_text ${FSG_BAD})
    message(FATAL_ERROR
        "forma_size_guard: РЕГРЕССИЯ РАЗМЕРА (допуск роста ${MAX_GROWTH_PCT} %):\n  ${bad_text}\n"
        "Если изменение намеренное — переснять эталон: -DUPDATE=ON")
endif()
message(STATUS "forma_size_guard OK: регрессий размера нет")
