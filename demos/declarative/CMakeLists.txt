# Демо forma_demo_declarative — декларативная сборка интерфейса одним
# forma_ui_build (demos/declarative/main.c, только <forma/forma.h>).
# Ассеты: fonts/ и demos/assets/ копируются рядом с exe.

set(FORMA_DEMO_DECLARATIVE_LINK "SHARED" CACHE STRING
    "Link forma_demo_declarative against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_DECLARATIVE_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_DECLARATIVE_TARGET forma_demo_declarative FORMA_DEMO_DECLARATIVE_LINK)

add_executable(forma_demo_declarative main.c)
target_link_libraries(forma_demo_declarative PRIVATE ${FORMA_DEMO_DECLARATIVE_TARGET})
forma_target_flags(forma_demo_declarative)
forma_link_sanitizers(forma_demo_declarative)

forma_demo_runtime_support(forma_demo_declarative ${FORMA_DEMO_DECLARATIVE_TARGET})
add_custom_command(TARGET forma_demo_declarative POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:forma_demo_declarative>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/demos/assets" "$<TARGET_FILE_DIR:forma_demo_declarative>/demos/assets")
set_target_properties(forma_demo_declarative PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_declarative>")
