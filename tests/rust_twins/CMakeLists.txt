# Двойники Rust-примеров SDK на чистом C.
#
# Каждый twin_exNN_*.c повторяет последовательность вызовов одноимённого
# rust/examples/exNN_*.rs и печатает те же строки сравнения: расхождение
# поведения безопасного слоя против C API видно по разнице вывода, а не по
# правке ожидаемых значений. Двойники — обычные потребители публичного C API
# (только <forma/forma.h>), Rust в этой сборке не участвует.
#
# Включение: -DFORMA_RUST_TWINS=ON. По умолчанию выключено: это приёмка
# эквивалентности SDK, а не регрессия ядра, и её место в Rust-контуре
# (rust/tools/run_examples.py --twins); отдельный C-контур нужен, чтобы двойники
# собирались тем же компилятором и в той же сборке, что и батарея.
#
# Контур — forma_test_shared (FORMA_TEST_WINDOWS_HIDDEN, tests/CMakeLists.txt:39):
# окна создаются скрытыми, прогоны не открывают окон и не перехватывают фокус —
# то же требование, что у C-батареи. Исполняемые файлы лежат рядом с DLL,
# поэтому PATH настраивать не нужно. Рабочий каталог теста — корень репозитория:
# шрифты берутся относительным путём `fonts`, как в остальных тестах.

set(FORMA_RUST_TWIN_SOURCES
    twin_color.c
    twin_ex01_login.c
    twin_ex02_recycler.c
    twin_ex03_toolbar_menu.c
    twin_ex04_settings.c
    twin_ex05_progress_tasks.c
    twin_ex06_rebuild_tabs.c
    twin_ex07_popup_panel.c
    twin_ex08_floatwin_inspector.c
    twin_ex09_dynamic_children.c
    twin_ex10_drop_files.c
    twin_ex11_input_formats.c
    twin_ex12_tooltips.c
    twin_ex13_theming.c
    twin_ex14_images.c
    twin_ex15_fonts_unicode.c
    twin_ex16_table_multi.c
    twin_ex17_constraints.c
    twin_ex18_scrolling.c
    twin_ex19_clipping.c
    twin_ex20_keyboard_focus.c
    twin_ex21_tray_sysinfo.c
    twin_ex22_window_lifecycle.c
    twin_ex23_multi_window.c
    twin_ex24_manual_loop.c
    twin_ex25_components_reuse.c
)

foreach(src ${FORMA_RUST_TWIN_SOURCES})
    get_filename_component(nm ${src} NAME_WE)
    add_executable(${nm} ${src})
    target_link_libraries(${nm} PRIVATE forma_test_shared)
    forma_target_flags(${nm})
    forma_link_sanitizers(${nm})
    # forma_test_shared.dll лежит в tests/, а цель из подкаталога по умолчанию
    # печатается в tests/rust_twins/ — запуск падал бы с 0xc0000135
    # (STATUS_DLL_NOT_FOUND). Вывод рядом с DLL убирает настройку PATH.
    set_target_properties(${nm} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
    add_test(NAME ${nm} COMMAND ${nm} WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endforeach()
