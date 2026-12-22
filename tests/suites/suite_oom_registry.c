/* Scenario registry for suite_oom (phase C, D2).
 * Пять oom-носителей фазы B, перенесённые в общий exe через
 * forma_test_fixture (vtable-диспетчер хуков аллокатора). Тела сценариев
 * сохраняют собственную семантику хуков 1:1; состояние хуков TU-локально.
 * Порядок = прежнему порядку блоков в tests/CMakeLists.txt.
 */
#include "forma_test_runner.h"

extern int forma_test_entry_test_tooltip(int argc, char **argv);
extern int forma_test_entry_test_measure_cache_invalidation(int argc, char **argv);
extern int forma_test_entry_test_alloc_sweep(int argc, char **argv);
extern int forma_test_entry_test_popup_cleanup(int argc, char **argv);
extern int forma_test_entry_test_tray_delivery(int argc, char **argv);

const forma_test_scenario forma_suite_scenarios[] = {
    {"test_tooltip", forma_test_entry_test_tooltip, 0, NULL},
    {"test_measure_cache_invalidation", forma_test_entry_test_measure_cache_invalidation, 0, NULL},
    {"test_alloc_sweep", forma_test_entry_test_alloc_sweep, 0, NULL},
    {"test_popup_cleanup", forma_test_entry_test_popup_cleanup, 0, NULL},
    {"test_tray_delivery", forma_test_entry_test_tray_delivery, 0, NULL},
};

const size_t forma_suite_scenario_count =
    sizeof(forma_suite_scenarios) / sizeof(forma_suite_scenarios[0]);
