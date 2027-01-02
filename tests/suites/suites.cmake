# Фаза B (tools/migrate_test_suites.py): тематические suite-exe.
# Сгенерировано, не редактировать вручную.
#
# Контракт консолидации (фаза D: hybrid — основной режим):
# - один ctest-вход на suite (COMMAND suite_<x>): не-isolated сценарии
#   исполняются в процессе, isolated ре-исполняются раннером через
#   --single в свежем процессе (изоляция изолированных сохранена);
#   --single остаётся CLI-инструментом диагностики;
# - тела сценариев байт-в-байт прежние (переименован только main);
# - вне консолидации остались носители с собственным глобальным
#   состоянием: fork-тесты (NK_IMPLEMENTATION в каждом TU), test_font_kerning
#   (тень nuklear.h поверх instrumented), test_alloc_shim_abi,
#   test_config_macros_strict, bench_gaussian; oom-носители forma_test_*
#   переехали в suite_oom в фазе C через forma_test_fixture (vtable).

add_executable(suite_window
    suites/suite_window_registry.c
    forma_test_runner.c
    test_core_floatwin_cascade.c
    test_core_floatwin_group.c
    test_core_floatwin_input.c
    test_core_floatwin_seam.c
    test_floatwin_dpi.c
    test_floatwin_geometry.c
    test_floatwin_restore.c
    test_floatwin_visual.c
    test_platform_floatwin.c
    test_post_structural.c
    test_ui_floatwin.c
    test_window_desktop.c
    test_window_events.c
    test_window_group_reentrancy.c
    test_window_identity.c
    test_window_phase2.c
    test_window_post.c
    test_window_post_dtor.c
    test_window_wait.c
)
target_link_libraries(suite_window PRIVATE forma_test_instrumented)
target_include_directories(suite_window PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_window)
forma_link_sanitizers(suite_window)
forma_copy_runtime_dlls(suite_window)
add_test(NAME suite_window COMMAND suite_window
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_window PROPERTIES TIMEOUT 300)

add_executable(suite_scroll
    suites/suite_scroll_registry.c
    forma_test_runner.c
    test_box_scroll_padding.c
    test_multiline_scrollbar.c
    test_scroll_core.c
    test_scroll_geometry.c
    test_scroll_routing.c
    test_scrollbar.c
)
target_link_libraries(suite_scroll PRIVATE forma_test_instrumented)
target_include_directories(suite_scroll PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_scroll)
forma_link_sanitizers(suite_scroll)
forma_copy_runtime_dlls(suite_scroll)
add_test(NAME suite_scroll COMMAND suite_scroll
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_scroll PROPERTIES TIMEOUT 300)

add_executable(suite_recycler
    suites/suite_recycler_registry.c
    forma_test_runner.c
    test_recycler.c
    test_recycler_box_props.c
    test_recycler_destruction_protocol.c
    test_recycler_height_cache.c
    test_recycler_item_height.c
    test_recycler_refresh_hit.c
    test_recycler_scrollbar.c
    test_recycler_self_destroy.c
    test_recycler_sync_scale.c
    test_recycler_template.c
    test_recycler_uniform.c
)
target_link_libraries(suite_recycler PRIVATE forma_test_instrumented)
target_include_directories(suite_recycler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_recycler)
forma_link_sanitizers(suite_recycler)
forma_copy_runtime_dlls(suite_recycler)
add_test(NAME suite_recycler COMMAND suite_recycler
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_recycler PROPERTIES TIMEOUT 300)

add_executable(suite_event
    suites/suite_event_registry.c
    forma_test_runner.c
    test_clipboard_reentry.c
    test_drag.c
    test_drop_events.c
    test_event_core.c
    test_event_lifetime.c
    test_event_semantics.c
    test_focus.c
    test_hit_testing.c
    test_input_caret.c
    test_input_consistency.c
    test_input_identity.c
    test_input_idle_work.c
    test_input_overlay.c
    test_key_track.c
    test_r3_events.c
    test_raw_events.c
    test_subscriptions.c
)
target_link_libraries(suite_event PRIVATE forma_test_instrumented)
target_include_directories(suite_event PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_event)
forma_link_sanitizers(suite_event)
forma_copy_runtime_dlls(suite_event)
add_test(NAME suite_event COMMAND suite_event
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_event PROPERTIES TIMEOUT 300)

add_executable(suite_fui
    suites/suite_fui_registry.c
    forma_test_runner.c
    test_ui.c
    test_ui_dispatch_ops.c
    test_ui_meta.c
)
target_link_libraries(suite_fui PRIVATE forma_test_instrumented)
target_include_directories(suite_fui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_fui)
forma_link_sanitizers(suite_fui)
forma_copy_runtime_dlls(suite_fui)
add_test(NAME suite_fui COMMAND suite_fui
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_fui PROPERTIES TIMEOUT 300)

add_executable(suite_popup
    suites/suite_popup_registry.c
    forma_test_runner.c
    test_overlay_bookkeeping.c
    test_popup.c
    test_popup_focus.c
    test_popup_registry_fail.c
    test_tooltip_geometry.c
)
target_link_libraries(suite_popup PRIVATE forma_test_instrumented)
target_include_directories(suite_popup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_popup)
forma_link_sanitizers(suite_popup)
forma_copy_runtime_dlls(suite_popup)
add_test(NAME suite_popup COMMAND suite_popup
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_popup PROPERTIES TIMEOUT 300)

add_executable(suite_diag
    suites/suite_diag_registry.c
    forma_test_runner.c
    test_diag_dll_consumer.c
    test_diag_integration.c
    test_diag_journal.c
    test_diag_phase2.c
    test_diag_thread_state.c
    test_diag_tls_fail.c
    test_image_region_diag.c
    test_r2_silent_refusals.c
)
target_link_libraries(suite_diag PRIVATE forma_test_instrumented)
target_include_directories(suite_diag PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_diag)
forma_link_sanitizers(suite_diag)
forma_copy_runtime_dlls(suite_diag)
add_test(NAME suite_diag COMMAND suite_diag
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_diag PROPERTIES TIMEOUT 300)
# Статический двойник diag-потребителя: прежний гейт FORMA_BUILD_STATIC,
# теперь в реестре через compile definition.
if(FORMA_BUILD_STATIC)
    target_compile_definitions(suite_diag PRIVATE FORMA_SUITE_STATIC_CONSUMER)
endif()

add_executable(suite_font
    suites/suite_font_registry.c
    forma_test_runner.c
    test_font_batch.c
    test_font_ranges.c
    test_font_resize.c
    test_font_tooltip_lifetime.c
)
target_link_libraries(suite_font PRIVATE forma_test_instrumented)
target_include_directories(suite_font PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_font)
forma_link_sanitizers(suite_font)
forma_copy_runtime_dlls(suite_font)
add_test(NAME suite_font COMMAND suite_font
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_font PROPERTIES TIMEOUT 300)

add_executable(suite_widget
    suites/suite_widget_registry.c
    forma_test_runner.c
    test_background_state.c
    test_dynamic_tree.c
    test_image.c
    test_keyboard_widgets.c
    test_label_wrap.c
    test_name_contract.c
    test_slider_thumb_round.c
    test_spinner_border_inset.c
    test_spinner_virtual.c
    test_switch_geometry.c
    test_text_ellipsize.c
    test_tree_arrays.c
    test_tree_tail.c
    test_widget_bounds.c
    test_widget_disabled_dim.c
    test_widget_dispatch_release.c
    test_widget_identity.c
    test_widget_names.c
    test_widgets_text.c
    test_zero_size.c
)
target_link_libraries(suite_widget PRIVATE forma_test_instrumented)
target_include_directories(suite_widget PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_widget)
forma_link_sanitizers(suite_widget)
forma_copy_runtime_dlls(suite_widget)
add_test(NAME suite_widget COMMAND suite_widget
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_widget PROPERTIES TIMEOUT 300)

add_executable(suite_layout
    suites/suite_layout_registry.c
    forma_test_runner.c
    test_box_clip_funnel.c
    test_box_cross_positions.c
    test_box_fill_solver.c
    test_layout_completion.c
    test_layout_geometry.c
    test_measure_differential.c
    test_padding_spacing.c
    test_r4_layout.c
    test_size_constraints.c
)
target_link_libraries(suite_layout PRIVATE forma_test_instrumented)
target_include_directories(suite_layout PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_layout)
forma_link_sanitizers(suite_layout)
forma_copy_runtime_dlls(suite_layout)
add_test(NAME suite_layout COMMAND suite_layout
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_layout PROPERTIES TIMEOUT 300)

add_executable(suite_platform
    suites/suite_platform_registry.c
    forma_test_runner.c
    test_platform_event_router.c
    test_platform_system.c
    test_runtime_ownership.c
    test_screen_manager.c
)
target_link_libraries(suite_platform PRIVATE forma_test_instrumented)
target_include_directories(suite_platform PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_platform)
forma_link_sanitizers(suite_platform)
forma_copy_runtime_dlls(suite_platform)
add_test(NAME suite_platform COMMAND suite_platform
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_platform PROPERTIES TIMEOUT 300)

add_executable(suite_gfx
    suites/suite_gfx_registry.c
    forma_test_runner.c
    test_clip_chain_walk.c
    test_color_contract.c
    test_detached_composition.c
    test_effect_bridge_empty_lookup.c
    test_effect_markers.c
    test_effect_render.c
    test_gaussian_radius.c
    test_gl_version_gate.c
    test_image_group_gate.c
    test_pipeline_srgb.c
    test_platform_evt_mouse_routing.c
    test_platform_gfx01_fence_wait.c
    test_platform_gfx03_degraded.c
    test_platform_gfx04_frame_base.c
    test_platform_gfx10_rebuild_latch.c
    test_platform_gfx14_atlas_growth.c
    test_platform_gfx26_detach.c
    test_platform_group_unregister.c
    test_staged_render_composition.c
)
target_link_libraries(suite_gfx PRIVATE forma_test_instrumented)
target_include_directories(suite_gfx PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_gfx)
forma_link_sanitizers(suite_gfx)
forma_copy_runtime_dlls(suite_gfx)
add_test(NAME suite_gfx COMMAND suite_gfx
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_gfx PROPERTIES TIMEOUT 300)

add_executable(suite_lifetime
    suites/suite_lifetime_registry.c
    forma_test_runner.c
    test_hit_region_oom.c
    test_input_set_oom.c
    test_text_buffer_churn.c
    test_widget_names_oom.c
)
target_link_libraries(suite_lifetime PRIVATE forma_test_instrumented)
target_include_directories(suite_lifetime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_lifetime)
forma_link_sanitizers(suite_lifetime)
forma_copy_runtime_dlls(suite_lifetime)
add_test(NAME suite_lifetime COMMAND suite_lifetime
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_lifetime PROPERTIES TIMEOUT 300)

add_executable(suite_sonus
    suites/suite_sonus_registry.c
    forma_test_runner.c
    test_sonus_b1_constrained.c
    test_sonus_b2_scrollbar_latch.c
    test_sonus_b3_weights.c
    test_sonus_b4_press_capture.c
    test_sonus_b5_popup_tooltip.c
    test_sonus_box_hfw.c
    test_sonus_fui.c
)
target_link_libraries(suite_sonus PRIVATE forma_test_instrumented)
target_include_directories(suite_sonus PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_sonus)
forma_link_sanitizers(suite_sonus)
forma_copy_runtime_dlls(suite_sonus)
add_test(NAME suite_sonus COMMAND suite_sonus
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_sonus PROPERTIES TIMEOUT 300)

add_executable(suite_api
    suites/suite_api_registry.c
    forma_test_runner.c
    test_api_style_coverage.c
    test_api_thread_guards.c
    test_idmap.c
    test_namemap.c
    test_numeric_bounds.c
)
target_link_libraries(suite_api PRIVATE forma_test_instrumented)
target_include_directories(suite_api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_api)
forma_link_sanitizers(suite_api)
forma_copy_runtime_dlls(suite_api)
add_test(NAME suite_api COMMAND suite_api
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_api PROPERTIES TIMEOUT 300)

if(FORMA_BUILD_SHARED)
    # blackbox-потребители тестовой DLL-копии: сцены прежних 4 exe
    # (test_diag_dll_consumer, test_font_atlas_cost,
    # test_forma_deep_nesting, test_ui_bench) в одном носителе.
    add_executable(suite_dll
        suites/suite_dll_registry.c
        forma_test_runner.c
        test_diag_dll_consumer.c
        test_font_atlas_cost.c
        test_forma_deep_nesting.c
        test_ui_bench.c
    )
    target_link_libraries(suite_dll PRIVATE forma_test_shared)
    target_include_directories(suite_dll PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    forma_target_flags(suite_dll)
    forma_link_sanitizers(suite_dll)
    forma_copy_runtime_dlls(suite_dll)
    add_test(NAME suite_dll COMMAND suite_dll
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(suite_dll PROPERTIES TIMEOUT 300)

    # blackbox против production-DLL: test_version + test_color_math.
    add_executable(suite_prod
        suites/suite_prod_registry.c
        forma_test_runner.c
        test_version.c
        test_color_math.c
    )
    target_link_libraries(suite_prod PRIVATE FormaGUI::Shared)
    target_include_directories(suite_prod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    forma_target_flags(suite_prod)
    forma_link_sanitizers(suite_prod)
    forma_copy_runtime_dlls(suite_prod)
    add_test(NAME suite_prod COMMAND suite_prod
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    set_tests_properties(suite_prod PROPERTIES TIMEOUT 300)

endif()

# --- Фаза C (D2): oom-носители в общем exe через forma_test_fixture --------
# Пять носителей фазы B, чьи TU определяли хуки forma_test_* (одно
# определение на exe), объединены: единственные внешние определения хуков
# теперь в forma_test_fixture.c, диспетчеризующие в vtable активного
# сценария. Состояние хуков осталось TU-локальным (static), атрибуция
# [LEAK]-сайтов сохранена (диспетчер передаёт __builtin_return_address(0)
# библиотечного вызова в хук). Свипу статичности образа прежний
# WIN32-вариант линк-флагов переносится на весь exe.
add_executable(suite_oom
    suites/suite_oom_registry.c
    forma_test_runner.c
    forma_test_fixture.c
    test_tooltip.c
    test_measure_cache_invalidation.c
    test_alloc_sweep.c
    test_popup_cleanup.c
    test_tray_delivery.c
)
target_link_libraries(suite_oom PRIVATE forma_test_instrumented_oom)
target_include_directories(suite_oom PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
forma_target_flags(suite_oom)
forma_link_sanitizers(suite_oom)
if(WIN32)
    target_link_options(suite_oom PRIVATE
        "-Wl,--disable-dynamicbase" "-Wl,--image-base,0x140000000")
endif()
forma_copy_runtime_dlls(suite_oom)
add_test(NAME suite_oom COMMAND suite_oom
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(suite_oom PROPERTIES TIMEOUT 900)
