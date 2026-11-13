# Демо forma_demo_showcase — интерактивная витрина 0.9.2/0.9.3 на публичном API.
# Ассеты: fonts/ и demos/assets/ копируются рядом с exe; при их отсутствии
# демка деградирует штатно (default font, текстовая заглушка вместо Image).

set(FORMA_DEMO_SHOWCASE_LINK "SHARED" CACHE STRING
    "Link forma_demo_showcase against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_SHOWCASE_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_SHOWCASE_TARGET forma_demo_showcase FORMA_DEMO_SHOWCASE_LINK)

add_executable(forma_demo_showcase showcase.c)
target_link_libraries(forma_demo_showcase PRIVATE ${FORMA_DEMO_SHOWCASE_TARGET})
forma_target_flags(forma_demo_showcase)
forma_link_sanitizers(forma_demo_showcase)

forma_demo_runtime_support(forma_demo_showcase ${FORMA_DEMO_SHOWCASE_TARGET})
add_custom_command(TARGET forma_demo_showcase POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:forma_demo_showcase>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/demos/assets" "$<TARGET_FILE_DIR:forma_demo_showcase>/demos/assets")
set_target_properties(forma_demo_showcase PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_showcase>")
