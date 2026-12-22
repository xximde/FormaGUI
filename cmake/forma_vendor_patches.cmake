# Автономная подготовка vendor/SDL на этапе configure.
#
# Директива 2 волны 2 (binary-size-2026-12-17): локальный клон, SDK-сборка, CI и
# release обязаны получать ОДИН И ТОТ ЖЕ вендор. Раньше правку dynapi вносил шаг
# CI, поэтому обычный клон давал неоптимизированную SDL3 и размер, не
# воспроизводящийся size-guard'ом.
#
# Почему вообще нужна правка файла: апстрим SDL3 не имеет опции SDL_DYNAMIC_API
# в CMake и явно валит любую командную попытку —
# vendor/SDL/src/dynapi/SDL_dynapi.h:38-40 (`#error Nope, you have to edit this
# file to force this off.`). Ни define, ни forced-include снаружи не работают.
#
# Реализация — чистый CMake (без git, без shell, без платформенных веток), чтобы
# механизм действовал и в дереве исходников, и в SDK-архиве без .git:
#   1. файл читается целиком;
#   2. маркер уже найден → ничего не делается (идемпотентность: повторный
#      configure, параллельные деревья, пересъёмка кэша);
#   3. якорь апстрима ищется ПОСЛОВНО (string(FIND), не регулярка), CRLF
#      восстанавливается перед сравнением, если файл в CRLF;
#   4. замена пишется во временный файл и переименовывается поверх, затем
#      содержимое читается обратно и проверяется — молчаливо незаписанная
#      правка невозможна;
#   5. якорь не найден → вендор не той ревизии: FATAL_ERROR при
#      FORMA_REQUIRE_VENDOR_PATCHES (CI, release) и предупреждение + сборка без
#      рычага B иначе.
#
# Побочный эффект, который нужно знать: после применения сабмодуль становится
# грязным намеренно (`git -C vendor/SDL status` показывает SDL_dynapi.h).
# Откат: `git -C vendor/SDL checkout -- src/dynapi/SDL_dynapi.h`.

function(forma_apply_vendor_patches sdl_src_dir)
    if(FORMA_SDL_PACKAGE_DIR)
        # Внешний pre-built пакет: его подсистемы и dynapi решает сборщик пакета.
        return()
    endif()

    if(NOT IS_DIRECTORY "${sdl_src_dir}")
        # Отсутствие вендора разбирает вызывающий код (там же FATAL_ERROR с
        # инструкцией по submodule update) — здесь только выход без шума.
        return()
    endif()

    set(_fvp_required FALSE)
    if(FORMA_REQUIRE_VENDOR_PATCHES)
        set(_fvp_required TRUE)
    endif()

    foreach(_fvp_name IN LISTS FORMA_VENDOR_PATCH_NAMES)
        set(_fvp_rel "${FORMA_VENDOR_PATCH_FILE_${_fvp_name}}")
        set(_fvp_path "${sdl_src_dir}/${_fvp_rel}")
        set(_fvp_anchor "${FORMA_VENDOR_PATCH_ANCHOR_${_fvp_name}}")
        set(_fvp_new "${FORMA_VENDOR_PATCH_REPLACEMENT_${_fvp_name}}")
        set(_fvp_marker "${FORMA_VENDOR_PATCH_MARKER_${_fvp_name}}")

        if(NOT EXISTS "${_fvp_path}")
            set(_fvp_msg
                "FormaGUI: правка «${_fvp_name}» не применена — нет файла ${_fvp_rel}. "
                "vendor/SDL не инициализирован или не той ревизии.")
            if(_fvp_required)
                message(FATAL_ERROR "${_fvp_msg}")
            else()
                message(WARNING "${_fvp_msg}")
            endif()
            continue()
        endif()

        file(READ "${_fvp_path}" _fvp_content)
        if(_fvp_content MATCHES "${_fvp_marker}")
            message(STATUS "FormaGUI: правка vendor/SDL «${_fvp_name}» уже применена")
            continue()
        endif()

        # Якоря описаны в LF; если файл на диске в CRLF — приводим якорь и
        # замену к фактическим переводам строк файла.
        if(_fvp_content MATCHES "\r\n")
            string(REPLACE "\n" "\r\n" _fvp_anchor "${_fvp_anchor}")
            string(REPLACE "\n" "\r\n" _fvp_new "${_fvp_new}")
        endif()

        string(FIND "${_fvp_content}" "${_fvp_anchor}" _fvp_pos)
        if(_fvp_pos EQUAL -1)
            set(_fvp_msg
                "FormaGUI: правка «${_fvp_name}» не применена — якорь апстрима не найден "
                "в ${_fvp_rel}. Вендор отличается от ожидаемой ревизии (SDL 3.4.20), "
                "поэтому рычаг B выключен вместо тихой подмены. Обновите якорь в "
                "cmake/forma_vendor_patches.cmake вместе с vendor/SDL.")
            if(_fvp_required)
                message(FATAL_ERROR "${_fvp_msg}")
            else()
                message(WARNING "${_fvp_msg}")
            endif()
            continue()
        endif()

        string(REPLACE "${_fvp_anchor}" "${_fvp_new}" _fvp_patched "${_fvp_content}")
        set(_fvp_tmp "${_fvp_path}.forma-patch.tmp")
        file(WRITE "${_fvp_tmp}" "${_fvp_patched}")
        file(RENAME "${_fvp_tmp}" "${_fvp_path}")

        file(READ "${_fvp_path}" _fvp_after)
        if(NOT _fvp_after MATCHES "${_fvp_marker}")
            message(FATAL_ERROR
                "FormaGUI: правка «${_fvp_name}» записана, но маркер не читается обратно "
                "в ${_fvp_rel} — файл доступен только для чтения или результат перезаписан.")
        endif()
        message(STATUS "FormaGUI: правка vendor/SDL «${_fvp_name}» применена (${_fvp_rel})")
    endforeach()
endfunction()

# --- Описание правок -------------------------------------------------------
#
# Точный состав совпадает с vendor/sdl-patches/0001-dynapi-optout.patch, который
# остаётся человекочитаемым протоколом той же правки.

set(FORMA_VENDOR_PATCH_NAMES "dynapi-optout")

set(FORMA_VENDOR_PATCH_FILE_dynapi-optout "src/dynapi/SDL_dynapi.h")
set(FORMA_VENDOR_PATCH_MARKER_dynapi-optout "SDL_FORMA_NO_DYNAPI")
set(FORMA_VENDOR_PATCH_ANCHOR_dynapi-optout
[[// everyone else. This is where we turn on the API if nothing forced it off.
#ifndef SDL_DYNAMIC_API
#define SDL_DYNAMIC_API 1
#endif]])
set(FORMA_VENDOR_PATCH_REPLACEMENT_dynapi-optout
[[// everyone else. This is where we turn on the API if nothing forced it off.
#ifndef SDL_DYNAMIC_API
#if defined(SDL_FORMA_NO_DYNAPI)
#define SDL_DYNAMIC_API 0 // FormaGUI: статический SDK без jump-table (research binary-size-2026-12-17)
#else
#define SDL_DYNAMIC_API 1
#endif
#endif]])
