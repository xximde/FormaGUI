cmake_minimum_required(VERSION 3.21)
project(forma_source_consumer C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Способ подключения задаёт тест-скрипт cmake/forma_source_consumer_check.cmake
# через -DFORMA_INTEGRATION_MODE:
#   subdir       — FormaGUI как подпроект из корня репозитория;
#   fetchcontent — FetchContent из локального checkout: FETCHCONTENT_SOURCE_
#                  DIR_FORMAGUI указывает скрипт на корень репозитория,
#                  FETCHCONTENT_FULLY_DISCONNECTED запрещает сеть; объявленный
#                  GIT_REPOSITORY при этом никогда не используется.
if(NOT DEFINED FORMA_INTEGRATION_MODE)
    message(FATAL_ERROR "FORMA_INTEGRATION_MODE не задан (subdir|fetchcontent)")
endif()

if(FORMA_INTEGRATION_MODE STREQUAL "fetchcontent")
    include(FetchContent)
    FetchContent_Declare(FormaGUI
        GIT_REPOSITORY https://formagui.invalid/FormaGUI.git)
    FetchContent_MakeAvailable(FormaGUI)
else()
    add_subdirectory(${FORMA_SOURCE_ROOT} ${CMAKE_BINARY_DIR}/FormaGUI)
endif()

# Потребители из того же источника, что и SDK-тесты (tests/sdk_consumer.c):
# линковка SHARED и STATIC против сборки из исходников, без find_package.
add_executable(consumer_source_shared ${CMAKE_CURRENT_LIST_DIR}/../sdk_consumer.c)
target_link_libraries(consumer_source_shared PRIVATE FormaGUI::Shared)

add_executable(consumer_source_static ${CMAKE_CURRENT_LIST_DIR}/../sdk_consumer.c)
target_link_libraries(consumer_source_static PRIVATE FormaGUI::Static)

# Развёртывание runtime-DLL рядом с exe — тот же сниппет, что в документации
# («Распространение готового приложения»): FormaGUI.dll и SDL3.dll при
# динамической SDL3 переносятся рядом с потребителем автоматически; для
# статического списка зависимостей команда вырождается в no-op.
add_custom_command(TARGET consumer_source_shared POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:consumer_source_shared>>,copy_if_different,true>
            $<TARGET_RUNTIME_DLLS:consumer_source_shared>
            $<TARGET_FILE_DIR:consumer_source_shared>
    COMMAND_EXPAND_LISTS)
