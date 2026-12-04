# AUD-03 / TEST-01 (аудит 2026-12-03): защита от прогона устаревших бинарей.
# Грабля 2026-12-02: тесты запускались против непересобранного .exe и дали
# ложный PASS (P12-регрессия stage 3 была скрыта 4 дня). Скрипт сравнивает
# mtime самого свежего входного файла сборки (src/**, tests/*.c, тестовые
# CMake-файлы) с mtime библиотечного артефакта; source новее артефакта —
# сборка устарела, ctest-прогон недоверен.
#
# Вызов (CTest case build_freshness):
#   cmake -DROOT=<repo> -DARTIFACT=<lib file> [-DARTIFACT2=<exe>] -P этот-скрипт
# -DSTRICT=0 разрешает пропуск, если артефакт не найден (используется в
# конфигурациях без собранного дерева); по умолчанию артефакт обязателен.

if(NOT DEFINED ROOT OR NOT EXISTS "${ROOT}")
    message(FATAL_ERROR "build_freshness: -DROOT=<repo root> is required")
endif()

set(_newest_src "")
set(_newest_ts 0)
file(GLOB_RECURSE _srcs
    "${ROOT}/src/*.c" "${ROOT}/src/*.h")
file(GLOB _tests "${ROOT}/tests/*.c" "${ROOT}/tests/*.h")
list(APPEND _srcs ${_tests} "${ROOT}/CMakeLists.txt" "${ROOT}/tests/CMakeLists.txt")

foreach(f IN LISTS _srcs)
    if(EXISTS "${f}")
        file(TIMESTAMP "${f}" "%s" _ts UTC)
        if(_ts GREATER _newest_ts)
            set(_newest_ts ${_ts})
            set(_newest_src "${f}")
        endif()
    endif()
endforeach()

set(_failed FALSE)
foreach(artifact IN LISTS ARTIFACT ARTIFACT2)
    if(NOT artifact)
        continue()
    endif()
    if(NOT EXISTS "${artifact}")
        if(DEFINED STRICT AND STRICT EQUAL 0)
            continue()
        endif()
        message(FATAL_ERROR
            "build_freshness: artifact '${artifact}' does not exist - "
            "the build is stale/absent, run the build target first")
    endif()
    file(TIMESTAMP "${artifact}" "%s" _ats UTC)
    if(_newest_ts GREATER _ats)
        set(_failed TRUE)
        message(SEND_ERROR
            "build_freshness: ${artifact} (mtime ${_ats}) is OLDER than newest source "
            "${_newest_src} (mtime ${_newest_ts}). Rebuild before trusting test results "
            "(ninja all / cmake --build <dir>).")
    endif()
endforeach()

if(_failed)
    message(FATAL_ERROR "build_freshness: FAIL - see warnings above")
endif()
message(STATUS "build_freshness: OK - newest source mtime ${_newest_ts} <= artifact mtime(s)")
