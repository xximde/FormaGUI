# Демо forma_demo_floatwin — FloatingWindow: императивный спутник с OUTSET-
# позиционированием, декларативный спутник с anchor-привязкой, detach/attach
# жизненного цикла anchor, forma_floatwin_set_size (demos/floatwin/main.c,
# только <forma/forma.h>). Ассеты: fonts/ и demos/assets/ копируются рядом
# с exe.

set(FORMA_DEMO_FLOATWIN_LINK "SHARED" CACHE STRING
    "Link forma_demo_floatwin against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_FLOATWIN_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_FLOATWIN_TARGET forma_demo_floatwin FORMA_DEMO_FLOATWIN_LINK)

add_executable(forma_demo_floatwin main.c)
target_link_libraries(forma_demo_floatwin PRIVATE ${FORMA_DEMO_FLOATWIN_TARGET})
forma_target_flags(forma_demo_floatwin)
forma_link_sanitizers(forma_demo_floatwin)

forma_demo_runtime_support(forma_demo_floatwin ${FORMA_DEMO_FLOATWIN_TARGET})
add_custom_command(TARGET forma_demo_floatwin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:forma_demo_floatwin>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/demos/assets" "$<TARGET_FILE_DIR:forma_demo_floatwin>/demos/assets")
set_target_properties(forma_demo_floatwin PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_floatwin>")
