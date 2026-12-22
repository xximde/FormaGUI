/* Common suite runner contract (phase B consolidation; phase D: hybrid is
 * the primary mode — one ctest entry per suite via the no-argument mode,
 * isolated scenarios re-exec with --single in a fresh process).
 */
#ifndef FORMA_TEST_RUNNER_H
#define FORMA_TEST_RUNNER_H

#include <stddef.h>

typedef struct forma_test_scenario {
    const char *name;                 /* ctest entry name */
    int (*entry)(int argc, char **argv);
    int isolated;                     /* phase C: re-exec in own process */
    const char *const *args;          /* NULL-terminated extra argv, or NULL */
} forma_test_scenario;

extern const forma_test_scenario forma_suite_scenarios[];
extern const size_t forma_suite_scenario_count;

#endif /* FORMA_TEST_RUNNER_H */
