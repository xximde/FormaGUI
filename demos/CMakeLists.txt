# Демо-приложения FormaGUI.
#
# Каждая демка живёт в собственном каталоге со своим CMakeLists.txt и сама
# определяет исходники, ассеты и вариант линковки. Этот файл только
# подключает демки и задаёт общие минимальные настройки (единый bin-каталог
# и хелпер доставки рантайма). Никакого общего механизма выбора SHARED/STATIC
# нет — у каждой демки собственная cache-опция.

# Все демо собираются в один каталог build/bin: рядом лежат FormaGUI.dll
# (для SHARED-потребителей) и ассеты, поэтому exe запускается из build/bin
# без ручного копирования.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Доставка рантайм-DLL рядом с exe: FormaGUI.dll и все транзитивные
# динамические зависимости (например SDL3.dll при FORMA_SDL_STATIC=OFF).
# Статические потребители не тянут ни одной DLL — хелпер ничего не делает.
function(forma_demo_runtime_support demo link_target)
    if(TARGET ${link_target})
        forma_copy_runtime_dlls(${demo})
    endif()
endfunction()

# Каждая демка обязана выбрать ровно один включённый вариант библиотеки.
function(forma_demo_link_target out demo option_value)
    string(TOUPPER "${${option_value}}" choice)
    if(choice STREQUAL "SHARED")
        if(NOT FORMA_BUILD_SHARED)
            message(FATAL_ERROR
                "${demo}: ${option_value}=SHARED, but FORMA_BUILD_SHARED=OFF. "
                "Enable FORMA_BUILD_SHARED or link this demo statically.")
        endif()
        set(${out} FormaGUI::Shared PARENT_SCOPE)
    elseif(choice STREQUAL "STATIC")
        if(NOT FORMA_BUILD_STATIC)
            message(FATAL_ERROR
                "${demo}: ${option_value}=STATIC, but FORMA_BUILD_STATIC=OFF. "
                "Enable FORMA_BUILD_STATIC or link this demo dynamically.")
        endif()
        set(${out} FormaGUI::Static PARENT_SCOPE)
    else()
        message(FATAL_ERROR
            "${demo}: ${option_value} must be SHARED or STATIC, got '${${option_value}}'")
    endif()
endfunction()

# PLAT-28: общие ассеты (fonts/ и demos/assets/) копирует единственный
# владелец — цель forma_demo_assets в общий bin/. Ранее каждую копию
# выполнял POST_BUILD своей демки: параллельные copy_directory в один
# каталог гонялись на чистой сборке (ninja выполняет link+copy одной
# командой; пересечение шагов давало спорадическое "Error copying
# directory ... No such file or directory") и требовали искусственной
# цепочки сериализации. Демки запускаются из любого каталога: пути к
# ассетам резолвятся относительно исполняемого файла (forma_app_dir).
add_custom_target(forma_demo_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "${CMAKE_BINARY_DIR}/bin/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/demos/assets" "${CMAKE_BINARY_DIR}/bin/demos/assets"
    VERBATIM)

add_subdirectory(basic)
add_subdirectory(drag_studio)
add_subdirectory(showcase)

add_subdirectory(declarative)
add_subdirectory(forma_studio)
add_subdirectory(floatwin)

foreach(forma_demo IN ITEMS
        forma_demo_declarative forma_demo_drag_studio forma_demo_floatwin
        forma_demo_studio forma_demo_showcase)
    add_dependencies(${forma_demo} forma_demo_assets)
endforeach()
