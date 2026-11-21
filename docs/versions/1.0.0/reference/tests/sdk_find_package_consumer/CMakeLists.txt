cmake_minimum_required(VERSION 3.21)
project(sdk_find_package_consumer C CXX)

find_package(FormaGUI CONFIG REQUIRED)

# Матрица B01: установленный пакет может содержать оба варианта или один
# (см. cmake/forma_sdk_matrix.cmake) — targets условны по наличию
# импортированной цели. C-потребители проверяют линковку ABI, C++20 —
# компилируемость макро-поверхности (forma_*_config, forma_effects, FUI_*).

if(TARGET FormaGUI::Shared)
    add_executable(consumer_shared main.c)
    target_link_libraries(consumer_shared PRIVATE FormaGUI::Shared)

    add_executable(consumer_shared_cpp main.cpp)
    target_link_libraries(consumer_shared_cpp PRIVATE FormaGUI::Shared)
    set_target_properties(consumer_shared_cpp PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
endif()

if(TARGET FormaGUI::Static)
    add_executable(consumer_static main.c)
    target_link_libraries(consumer_static PRIVATE FormaGUI::Static)

    add_executable(consumer_static_cpp main.cpp)
    target_link_libraries(consumer_static_cpp PRIVATE FormaGUI::Static)
    set_target_properties(consumer_static_cpp PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
endif()
