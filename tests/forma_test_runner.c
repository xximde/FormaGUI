/* Suite runner (phase B consolidation; phase D: hybrid is the primary mode,
 * one ctest entry per suite).
 */
#include "forma_test_runner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const forma_test_scenario *suite_find(const char *name)
{
    size_t i;
    for (i = 0; i < forma_suite_scenario_count; i++) {
        if (strcmp(forma_suite_scenarios[i].name, name) == 0) {
            return &forma_suite_scenarios[i];
        }
    }
    return NULL;
}

static int suite_count_args(const forma_test_scenario *s)
{
    int n = 1;
    if (s->args != NULL) {
        while (s->args[n - 1] != NULL) {
            n++;
        }
    }
    return n;
}

static int suite_invoke(const forma_test_scenario *s)
{
    int n = suite_count_args(s);
    char **av = (char **)malloc((size_t)(n + 1) * sizeof(char *));
    int i;
    int rc;
    if (av == NULL) {
        fprintf(stderr, "suite: out of memory\n");
        return 2;
    }
    av[0] = (char *)s->name;
    for (i = 1; i < n; i++) {
        av[i] = (char *)s->args[i - 1];
    }
    av[n] = NULL;
    rc = s->entry(n, av);
    free(av);
    return rc;
}

/* Phase D primary mode: run every scenario; isolated ones re-exec this exe
 * in a fresh process. The child's pass/fail is propagated: system() returns
 * 0 on success on every platform (POSIX wait-status and Windows exit status
 * agree on zero == success), any nonzero outcome maps to failure.
 */
static int suite_spawn_single(const char *self, const char *name)
{
    char *cmd;
    size_t len = strlen(self) + strlen(name) + 32;
    int rc;
    cmd = (char *)malloc(len);
    if (cmd == NULL) {
        return 2;
    }
    snprintf(cmd, len, "\"%s\" --single %s", self, name);
    rc = system(cmd);
    free(cmd);
    if (rc < 0) {
        return 2;
    }
    return rc != 0 ? 1 : 0;
}

static int suite_run_all(const char *self)
{
    size_t i;
    int failures = 0;
    for (i = 0; i < forma_suite_scenario_count; i++) {
        const forma_test_scenario *s = &forma_suite_scenarios[i];
        int rc;
        printf("[suite] %s ... ", s->name);
        fflush(stdout);
        if (s->isolated) {
            rc = suite_spawn_single(self, s->name);
        } else {
            rc = suite_invoke(s);
        }
        printf("%s (rc=%d)\n", rc == 0 ? "PASS" : "FAIL", rc);
        if (rc != 0) {
            failures++;
        }
    }
    printf("[suite] %u scenarios, %d failed\n",
           (unsigned)forma_suite_scenario_count, failures);
    return failures != 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    const forma_test_scenario *s;

    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        size_t i;
        for (i = 0; i < forma_suite_scenario_count; i++) {
            printf("%s\n", forma_suite_scenarios[i].name);
        }
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--single") == 0) {
        s = suite_find(argv[2]);
        if (s == NULL) {
            fprintf(stderr, "suite: unknown scenario '%s'\n", argv[2]);
            return 2;
        }
        return suite_invoke(s);
    }
    if (argc == 1) {
        return suite_run_all(argv[0]);
    }
    fprintf(stderr,
            "usage: %s | %s --list | %s --single <scenario>\n",
            argv[0], argv[0], argv[0]);
    return 2;
}
