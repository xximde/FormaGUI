# Демо forma_demo_drag_studio — интерактивный редактор на публичном API.
# Собственные ассеты: шрифт fonts/sharetech.otf и demos/assets/studio_image.png
# (пути в drag_studio.c относительные, копируются рядом с exe).

set(FORMA_DEMO_DRAG_STUDIO_LINK "SHARED" CACHE STRING
    "Link forma_demo_drag_studio against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_DRAG_STUDIO_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_DRAG_STUDIO_TARGET forma_demo_drag_studio FORMA_DEMO_DRAG_STUDIO_LINK)

add_executable(forma_demo_drag_studio drag_studio.c)
target_link_libraries(forma_demo_drag_studio PRIVATE ${FORMA_DEMO_DRAG_STUDIO_TARGET})
forma_target_flags(forma_demo_drag_studio)
forma_link_sanitizers(forma_demo_drag_studio)

forma_demo_runtime_support(forma_demo_drag_studio ${FORMA_DEMO_DRAG_STUDIO_TARGET})
add_custom_command(TARGET forma_demo_drag_studio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:forma_demo_drag_studio>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/demos/assets" "$<TARGET_FILE_DIR:forma_demo_drag_studio>/demos/assets")
set_target_properties(forma_demo_drag_studio PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_drag_studio>")
