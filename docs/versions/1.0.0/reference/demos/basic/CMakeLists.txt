# Демо forma_demo_basic — минимальное приложение на публичном API.
# Ассетов и дополнительных зависимостей нет: только <forma/forma.h> и libc.

set(FORMA_DEMO_BASIC_LINK "SHARED" CACHE STRING
    "Link forma_demo_basic against FormaGUI::Shared or FormaGUI::Static")
set_property(CACHE FORMA_DEMO_BASIC_LINK PROPERTY STRINGS SHARED STATIC)

forma_demo_link_target(FORMA_DEMO_BASIC_TARGET forma_demo_basic FORMA_DEMO_BASIC_LINK)

add_executable(forma_demo_basic main.c)
target_link_libraries(forma_demo_basic PRIVATE ${FORMA_DEMO_BASIC_TARGET})
forma_target_flags(forma_demo_basic)
forma_link_sanitizers(forma_demo_basic)

forma_demo_runtime_support(forma_demo_basic ${FORMA_DEMO_BASIC_TARGET})
set_target_properties(forma_demo_basic PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:forma_demo_basic>")
