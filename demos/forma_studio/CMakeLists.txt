# Демо forma_demo_studio — FORMA STUDIO: флагманское приложение-витрина
# FormaGUI 1.0.0 на публичном API. Собственные ассеты: assets/hero_nebula.png,
# общий шрифт fonts/sharetech.otf копируется рядом с exe.

set(FORMA_DEMO_STUDIO_LINK "SHARED" CACHE STRING
    "Link forma_demo_studio against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_STUDIO_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_STUDIO_TARGET forma_demo_studio FORMA_DEMO_STUDIO_LINK)

add_executable(forma_demo_studio
    main.c
    app.c
    theme.c
    kit.c
    data.c
    shell.c
    screens/overview.c
    screens/workspace.c
    screens/components.c
    screens/appearance.c
    screens/activity.c
    screens/about.c)
target_include_directories(forma_demo_studio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(forma_demo_studio PRIVATE ${FORMA_DEMO_STUDIO_TARGET})
forma_target_flags(forma_demo_studio)
forma_link_sanitizers(forma_demo_studio)

forma_demo_runtime_support(forma_demo_studio ${FORMA_DEMO_STUDIO_TARGET})
add_custom_command(TARGET forma_demo_studio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${PROJECT_SOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:forma_demo_studio>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:forma_demo_studio>/forma_studio/assets")
set_target_properties(forma_demo_studio PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_studio>")
