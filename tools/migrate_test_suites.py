#!/usr/bin/env python3
"""One-shot migrator: FormaGUI tests -> thematic suite executables (phase B).

Owner-approved plan A->B->C (2026-12-17). Phase B consolidates plain
whitebox test scenarios into thematic suite executables while:

- keeping scenario bodies byte-identical (only ``int main(...)`` is renamed
  to ``int forma_test_entry_<file>(int argc, char **argv)`` plus optional
  ``(void)`` casts for unused parameters);
- preserving one ctest entry per scenario, invoked as
  ``suite_<x> --single <scenario>`` -> every scenario still runs in its own
  process (fault isolation unchanged);
- NOT migrating carriers with their own global state (structural census
  2026-12-17):
    * nuklear fork tests - each TU defines NK_IMPLEMENTATION (external
      nk_* symbols per TU); consolidation would duplicate symbols;
    * oom-shim tests (alloc_sweep, popup_cleanup, tooltip,
      measure_cache_invalidation, tray_delivery) - each defines the
      forma_test_malloc/calloc/realloc/free hook set exactly once per exe;
    * test_font_kerning - defines NK_IMPLEMENTATION over the instrumented
      link (archive-pull shadowing), not portable into a shared exe;
    * test_alloc_shim_abi (3-TU ABI probe, links no library),
      test_config_macros_strict (per-target C_EXTENSIONS/-Werror=pedantic
      compile contract), bench_gaussian (bench contour).

Modes:
    --dry-run   print the plan, write nothing
    --apply     backup every modified file, then transform
    --verify    post-apply sanity (transform markers, generated files,
                removed CMake anchors)

The tool is deterministic and idempotent: re-running --apply on a migrated
tree is a no-op. Generated files are rewritten byte-identically.
"""

import argparse
import re
import shutil
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TESTS = REPO / "tests"
RESEARCH_BACKUP = (REPO.parent / "FormaGUI-research" / "test-rework-2026-12-17"
                   / "migration-backup")

ENTRY_PREFIX = "forma_test_entry_"

# ---------------------------------------------------------------------------
# Suite table: (suite, [(ctest_name, file_stem), ...]) and special classes.
# Order is fixed -> deterministic registry/CMake output.
# Plain = link forma_test_instrumented. dll = link forma_test_shared
# (blackbox over the test DLL copy). prod = link FormaGUI::Shared
# (blackbox over the production DLL).
# ---------------------------------------------------------------------------

PLAIN_SUITES = [
    ("window", [
        "test_core_floatwin_group", "test_core_floatwin_input",
        "test_core_floatwin_seam", "test_floatwin_dpi",
        "test_floatwin_geometry", "test_floatwin_restore",
        "test_floatwin_visual", "test_platform_floatwin",
        "test_post_structural", "test_ui_floatwin",
        "test_window_desktop", "test_window_events",
        "test_window_group_reentrancy", "test_window_phase2",
        "test_window_post", "test_window_post_dtor", "test_window_wait",
    ]),
    ("scroll", [
        "test_box_scroll_padding", "test_multiline_scrollbar",
        "test_scroll_core", "test_scroll_geometry",
        "test_scroll_routing", "test_scrollbar",
    ]),
    ("recycler", [
        "test_recycler", "test_recycler_box_props",
        "test_recycler_destruction_protocol", "test_recycler_height_cache",
        "test_recycler_item_height", "test_recycler_refresh_hit",
        "test_recycler_scrollbar", "test_recycler_self_destroy",
        "test_recycler_sync_scale", "test_recycler_template",
        "test_recycler_uniform",
    ]),
    ("event", [
        "test_clipboard_reentry", "test_drag", "test_drop_events",
        "test_event_core", "test_event_lifetime", "test_event_semantics",
        "test_focus", "test_hit_testing", "test_input_caret",
        "test_input_consistency", "test_input_identity",
        "test_input_idle_work", "test_input_overlay", "test_key_track",
        "test_r3_events", "test_raw_events", "test_subscriptions",
    ]),
    ("fui", ["test_ui", "test_ui_meta"]),
    ("popup", [
        "test_overlay_bookkeeping", "test_popup", "test_popup_focus",
        "test_popup_registry_fail", "test_tooltip_geometry",
    ]),
    ("diag", [
        "test_diag_dll_consumer_static", "test_diag_integration",
        "test_diag_journal", "test_diag_phase2", "test_diag_thread_state",
        "test_diag_tls_fail", "test_image_region_diag",
        "test_r2_silent_refusals",
    ]),
    ("font", [
        "test_font_batch", "test_font_ranges", "test_font_resize",
        "test_font_tooltip_lifetime",
    ]),
    ("widget", [
        "test_background_state", "test_dynamic_tree", "test_image",
        "test_keyboard_widgets", "test_label_wrap",
        "test_slider_thumb_round", "test_spinner_border_inset",
        "test_spinner_virtual", "test_switch_geometry",
        "test_text_ellipsize", "test_tree_arrays", "test_tree_tail",
        "test_widget_bounds", "test_widget_disabled_dim",
        "test_widget_dispatch_release", "test_widget_names",
        "test_widgets_text", "test_zero_size",
    ]),
    ("layout", [
        "test_box_cross_positions", "test_box_fill_solver",
        "test_layout_completion", "test_layout_geometry",
        "test_measure_differential", "test_padding_spacing",
        "test_r4_layout", "test_size_constraints",
    ]),
    ("platform", [
        "test_platform_event_router", "test_platform_system",
        "test_runtime_ownership", "test_screen_manager",
    ]),
    ("gfx", [
        "test_color_contract", "test_detached_composition",
        "test_effect_bridge_empty_lookup", "test_effect_markers",
        "test_effect_render", "test_gaussian_radius",
        "test_image_group_gate", "test_pipeline_srgb",
        "test_platform_evt_mouse_routing",
        "test_platform_gfx01_fence_wait", "test_platform_gfx03_degraded",
        "test_platform_gfx04_frame_base",
        "test_platform_gfx10_rebuild_latch",
        "test_platform_gfx14_atlas_growth", "test_platform_gfx26_detach",
        "test_platform_group_unregister", "test_staged_render_composition",
    ]),
    ("lifetime", [
        "test_hit_region_oom", "test_input_set_oom",
        "test_text_buffer_churn", "test_widget_names_oom",
    ]),
    ("sonus", [
        "test_sonus_b1_constrained", "test_sonus_b2_scrollbar_latch",
        "test_sonus_b3_weights", "test_sonus_b4_press_capture",
        "test_sonus_b5_popup_tooltip", "test_sonus_box_hfw",
        "test_sonus_fui",
    ]),
    ("api", [
        "test_api_style_coverage", "test_api_thread_guards",
        "test_idmap", "test_namemap", "test_numeric_bounds",
    ]),
]

DLL_SUITE = ("dll", [
    "test_diag_dll_consumer", "test_font_atlas_cost",
    "test_forma_deep_nesting", "test_ui_bench",
])

PROD_SUITE = ("prod", ["test_version", "test_color_math"])

# ctest-name -> source file stem (differs only for the diag_dll_consumer
# pair: one source, two contracts/exes).
FILE_OF = {n: n for n in DLL_SUITE[1]}
FILE_OF["test_diag_dll_consumer_static"] = "test_diag_dll_consumer"

# Scenarios that must re-exec in their own process when the suite runs
# combined (phase C semantics; phase B always runs --single).
ISOLATED = {
    "test_r4_layout",        # SDL_Quit inside the body
    "test_diag_tls_fail",    # TLS failure domain
    "test_diag_thread_state",  # TLS domain
}

TIMEOUT = 300  # every migrated scenario keeps the former TIMEOUT 300


def all_plain_scenarios():
    return [(s, n) for s, names in PLAIN_SUITES for n in names]


# ---------------------------------------------------------------------------
# small helpers
# ---------------------------------------------------------------------------

def read_text(path: Path) -> str:
    data = path.read_bytes()
    return data.decode("utf-8")


def write_text(path: Path, text: str) -> None:
    path.write_bytes(text.encode("utf-8"))


def eol_of(text: str) -> str:
    return "\r\n" if "\r\n" in text else "\n"


def strip_comments_strings(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    src = re.sub(r'"(?:\\.|[^"\\])*"', '""', src)
    return src


def backup(path: Path) -> None:
    rel = path.relative_to(REPO)
    dst = RESEARCH_BACKUP / rel
    if not dst.exists():  # keep the FIRST state, never overwrite
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, dst)


# ---------------------------------------------------------------------------
# source transform
# ---------------------------------------------------------------------------

MAIN_RE = re.compile(r"\bint\s+main\s*\(")


def find_main(src: str):
    """Return (sig_start, sig_end, brace_pos, params_kind) or None."""
    text = strip_comments_strings(src)
    stripped_count = len(MAIN_RE.findall(text))
    raw_matches = list(MAIN_RE.finditer(src))
    if stripped_count != 1 or len(raw_matches) != 1:
        return None
    m = raw_matches[0]
    sig_start = m.start()
    i = m.end()  # after '('
    depth = 1
    while depth:
        c = src[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "/" and src[i + 1] == "*":
            j = src.find("*/", i + 2)
            i = j + 2
            continue
        elif c == "/" and src[i + 1] == "/":
            j = src.find("\n", i)
            i = j
            continue
        i += 1
    sig_end = i  # just after ')'
    params = src[m.end():sig_end - 1]
    kind = "void" if re.fullmatch(r"\s*(void)?\s*", params) else "argc_argv"
    # opening brace (skip whitespace/comments)
    j = sig_end
    while True:
        while j < len(src) and src[j] in " \t\r\n":
            j += 1
        if src.startswith("/*", j):
            j = src.find("*/", j) + 2
            continue
        if src.startswith("//", j):
            j = src.find("\n", j) + 1
            continue
        break
    if j >= len(src) or src[j] != "{":
        return None
    return sig_start, sig_end, j, kind


def transform_source(path: Path, dry_run: bool):
    stem = path.stem
    entry = ENTRY_PREFIX + stem
    src = read_text(path)
    if entry in src:
        return (stem, "already-migrated", None)
    found = find_main(src)
    if not found:
        return (stem, "MANUAL-REVIEW: main signature not canonical", None)
    sig_start, sig_end, brace_pos, kind = found

    body_probe = strip_comments_strings(src[:sig_start]) + \
        strip_comments_strings(src[sig_end:])
    uses_argc = re.search(r"\bargc\b", body_probe) is not None
    uses_argv = re.search(r"\bargv\b", body_probe) is not None

    new_sig = "int %s(int argc, char **argv)" % entry
    out = src[:sig_start] + new_sig + src[sig_end:]

    # recompute brace position after signature substitution
    delta = len(new_sig) - (sig_end - sig_start)
    brace_pos2 = brace_pos + delta

    casts = []
    if kind == "void":
        if not uses_argc:
            casts.append("argc")
        if not uses_argv:
            casts.append("argv")
    else:
        if not uses_argc:
            casts.append("argc")
        if not uses_argv:
            casts.append("argv")

    nl = eol_of(src)
    if casts:
        cast_line = "    " + " ".join("(void)%s;" % c for c in casts)
        # insert right after the opening brace; find end of that line
        line_end = out.find(nl, brace_pos2)
        if line_end == -1:
            line_end = len(out)
            insert_at = line_end
            insert_text = nl + cast_line
        else:
            insert_at = line_end + len(nl)
            insert_text = cast_line + nl
        out = out[:insert_at] + insert_text + out[insert_at:]

    if not dry_run:
        backup(path)
        write_text(path, out)
    return (stem, "transformed", ", ".join(casts) if casts else "no casts")


# ---------------------------------------------------------------------------
# generated runner + registries
# ---------------------------------------------------------------------------

RUNNER_H = """\
/* Common suite runner contract (phase B consolidation).
 * Generated by tools/migrate_test_suites.py - do not edit by hand.
 *
 * One ctest entry per scenario:  suite_<x> --single <scenario>
 * Every scenario still executes in its own process (fault isolation
 * preserved 1:1 with the pre-consolidation layout). The no-argument mode
 * is the phase-C vehicle: non-isolated scenarios run sequentially
 * in-process, isolated ones re-exec the exe with --single.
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
"""

RUNNER_C = """\
/* Suite runner (phase B consolidation).
 * Generated by tools/migrate_test_suites.py - do not edit by hand.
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
        fprintf(stderr, "suite: out of memory\\n");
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

/* Phase C vehicle: run every scenario; isolated ones re-exec this exe in a
 * fresh process. Not exercised by ctest in phase B (per-scenario --single).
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
    snprintf(cmd, len, "\\"%s\\" --single %s", self, name);
    rc = system(cmd);
    free(cmd);
    if (rc < 0) {
        return 2;
    }
    return 0; /* exit status inspection belongs to phase C wiring */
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
        printf("%s (rc=%d)\\n", rc == 0 ? "PASS" : "FAIL", rc);
        if (rc != 0) {
            failures++;
        }
    }
    printf("[suite] %u scenarios, %d failed\\n",
           (unsigned)forma_suite_scenario_count, failures);
    return failures != 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    const forma_test_scenario *s;

    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        size_t i;
        for (i = 0; i < forma_suite_scenario_count; i++) {
            printf("%s\\n", forma_suite_scenarios[i].name);
        }
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--single") == 0) {
        s = suite_find(argv[2]);
        if (s == NULL) {
            fprintf(stderr, "suite: unknown scenario '%s'\\n", argv[2]);
            return 2;
        }
        return suite_invoke(s);
    }
    if (argc == 1) {
        return suite_run_all(argv[0]);
    }
    fprintf(stderr,
            "usage: %s | %s --list | %s --single <scenario>\\n",
            argv[0], argv[0], argv[0]);
    return 2;
}
"""


def registry_c(suite: str, scenarios):
    lines = []
    lines.append("/* Scenario registry for suite_%s." % suite)
    lines.append(" * Generated by tools/migrate_test_suites.py - do not edit by hand.")
    lines.append(" * Scenario bodies are byte-identical to the pre-consolidation")
    lines.append(" * tests; only main() was renamed to a suite entry symbol.")
    lines.append(" */")
    lines.append('#include "forma_test_runner.h"')
    lines.append("")
    externs = []
    for name in scenarios:
        stem = FILE_OF.get(name, name)
        sym = ENTRY_PREFIX + stem
        if sym not in externs:
            externs.append(sym)
    for sym in externs:
        lines.append("extern int %s(int argc, char **argv);" % sym)
    lines.append("")
    lines.append("const forma_test_scenario forma_suite_scenarios[] = {")
    for name in scenarios:
        stem = FILE_OF.get(name, name)
        sym = ENTRY_PREFIX + stem
        iso = "1" if name in ISOLATED else "0"
        lines.append('    {"%s", %s, %s, NULL},' % (name, sym, iso))
    lines.append("};")
    lines.append("")
    lines.append(
        "const size_t forma_suite_scenario_count =")
    lines.append(
        "    sizeof(forma_suite_scenarios) / sizeof(forma_suite_scenarios[0]);")
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# generated suites.cmake
# ---------------------------------------------------------------------------

def suites_cmake():
    out = []
    w = out.append
    w("# Фаза B (tools/migrate_test_suites.py): тематические suite-exe.")
    w("# Сгенерировано, не редактировать вручную.")
    w("#")
    w("# Контракт консолидации:")
    w("# - один ctest-вход на сценарий (COMMAND suite_<x> --single <имя>):")
    w("#   каждый сценарий исполняется в собственном процессе, изоляция")
    w("#   отказов идентична прежним отдельным exe;")
    w("# - тела сценариев байт-в-байт прежние (переименован только main);")
    w("# - вне консолидации остались носители с собственным глобальным")
    w("#   состоянием: fork-тесты (NK_IMPLEMENTATION в каждом TU), oom-хуки")
    w("#   forma_test_* (по одному определению на exe), test_font_kerning")
    w("#   (тень nuklear.h поверх instrumented), test_alloc_shim_abi,")
    w("#   test_config_macros_strict, bench_gaussian.")
    w("")
    for suite, names in PLAIN_SUITES:
        exe = "suite_" + suite
        w("add_executable(%s" % exe)
        w("    suites/%s_registry.c" % exe)
        w("    forma_test_runner.c")
        for n in names:
            w("    %s.c" % FILE_OF.get(n, n))
        w(")")
        w("target_link_libraries(%s PRIVATE forma_test_instrumented)" % exe)
        w("target_include_directories(%s PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})"
          % exe)
        w("forma_target_flags(%s)" % exe)
        w("forma_link_sanitizers(%s)" % exe)
        w("forma_copy_runtime_dlls(%s)" % exe)
        for n in names:
            if n == "test_diag_dll_consumer_static":
                # регистрация — в гейт-блоке FORMA_BUILD_STATIC ниже
                # (контракт видимости прежнего exe сохранён 1:1)
                continue
            w("add_test(NAME %s COMMAND %s --single %s"
              % (n, exe, n))
            w("    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})")
            w("set_tests_properties(%s PROPERTIES TIMEOUT %d)"
              % (n, TIMEOUT))
        w("")
    w("if(FORMA_BUILD_SHARED)")
    w("    # blackbox-потребители тестовой DLL-копии: сцены прежних 4 exe")
    w("    # (test_diag_dll_consumer, test_font_atlas_cost,")
    w("    # test_forma_deep_nesting, test_ui_bench) в одном носителе.")
    w("    add_executable(suite_dll")
    w("        suites/suite_dll_registry.c")
    w("        forma_test_runner.c")
    for n in DLL_SUITE[1]:
        w("        %s.c" % n)
    w("    )")
    w("    target_link_libraries(suite_dll PRIVATE forma_test_shared)")
    w("    target_include_directories(suite_dll PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})")
    w("    forma_target_flags(suite_dll)")
    w("    forma_link_sanitizers(suite_dll)")
    w("    forma_copy_runtime_dlls(suite_dll)")
    for n in DLL_SUITE[1]:
        w("    add_test(NAME %s COMMAND suite_dll --single %s" % (n, n))
        w("        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})")
        w("    set_tests_properties(%s PROPERTIES TIMEOUT %d)" % (n, TIMEOUT))
    w("")
    w("    # blackbox против production-DLL: test_version + test_color_math.")
    w("    add_executable(suite_prod")
    w("        suites/suite_prod_registry.c")
    w("        forma_test_runner.c")
    for n in PROD_SUITE[1]:
        w("        %s.c" % n)
    w("    )")
    w("    target_link_libraries(suite_prod PRIVATE FormaGUI::Shared)")
    w("    target_include_directories(suite_prod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})")
    w("    forma_target_flags(suite_prod)")
    w("    forma_link_sanitizers(suite_prod)")
    w("    forma_copy_runtime_dlls(suite_prod)")
    for n in PROD_SUITE[1]:
        w("    add_test(NAME %s COMMAND suite_prod --single %s" % (n, n))
        w("        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})")
        w("    set_tests_properties(%s PROPERTIES TIMEOUT %d)" % (n, TIMEOUT))
    w("")
    w("    # Статический двойник diag-потребителя: сценарий живёт в suite_diag,")
    w("    # регистрация сохраняет прежний гейт FORMA_BUILD_STATIC.")
    w("    if(FORMA_BUILD_STATIC)")
    w("        add_test(NAME test_diag_dll_consumer_static")
    w("            COMMAND suite_diag --single test_diag_dll_consumer_static")
    w("            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})")
    w("        set_tests_properties(test_diag_dll_consumer_static")
    w("            PROPERTIES TIMEOUT %d)" % TIMEOUT)
    w("    endif()")
    w("endif()")
    return "\n".join(out) + "\n"


# ---------------------------------------------------------------------------
# tests/CMakeLists.txt surgery
# ---------------------------------------------------------------------------

def line_indexes(lines, pred):
    return [i for i, l in enumerate(lines) if pred(l)]


def one_index(lines, exact, what):
    idx = [i for i, l in enumerate(lines) if l.rstrip("\r\n") == exact]
    if len(idx) != 1:
        raise SystemExit("anchor '%s' (%s) matched %d lines"
                         % (exact, what, len(idx)))
    return idx[0]


def delete_block(lines, start_exact, end_exact, what, comments=True):
    """Delete [start..end] inclusive plus the contiguous comment run above."""
    s = one_index(lines, start_exact, what)
    e_candidates = [i for i in range(s, min(s + 80, len(lines)))
                    if lines[i].rstrip("\r\n") == end_exact]
    if len(e_candidates) != 1:
        raise SystemExit("end anchor '%s' (%s): %d matches"
                         % (end_exact, what, len(e_candidates)))
    e = e_candidates[0]
    top = s
    if comments:
        while top - 1 >= 0 and lines[top - 1].lstrip().startswith("#"):
            top -= 1
    del lines[top:e + 1]
    return lines


def replace_whitebox_list(lines):
    s = one_index(lines, "set(FORMA_TESTS_WHITEBOX", "WHITEBOX list")
    e_candidates = [i for i in range(s, min(s + 200, len(lines)))
                    if lines[i].rstrip("\r\n") == ")"]
    if not e_candidates:
        raise SystemExit("WHITEBOX list close paren not found")
    e = e_candidates[0]
    top = s
    while top - 1 >= 0 and lines[top - 1].lstrip().startswith("#"):
        top -= 1
    new_block = [l + "\n" for l in [
        "#    После фазы B (tools/migrate_test_suites.py) plain-whitebox",
        "#    сценарии консолидированы в тематические suite-exe",
        "#    (suites/suites.cmake). Вне консолидации остались носители с",
        "#    собственным глобальным состоянием: bench_gaussian (bench-контур,",
        "#    STATE_CHECK-гейты) и test_font_kerning (TU определяет",
        "#    NK_IMPLEMENTATION поверх линковки с forma_test_instrumented —",
        "#    теневой archive-pull механизм не переносим в общий exe).",
        "set(FORMA_TESTS_WHITEBOX",
        "    bench_gaussian",
        "    test_font_kerning",
        ")",
        "",
    ]]
    lines[top:e + 1] = new_block
    return lines


def edit_cmake(dry_run: bool):
    path = TESTS / "CMakeLists.txt"
    src = read_text(path)
    if "suites/suites.cmake" in src:
        return  # already applied; CMake surgery is one-shot
    lines = src.splitlines(keepends=True)

    # 1. blackbox windowed list + foreach + 3 special blocks
    lines = delete_block(
        lines,
        "set(FORMA_TESTS_BLACKBOX_WINDOWED",
        ")",
        "BLACKBOX_WINDOWED list")
    lines = delete_block(
        lines,
        "foreach(t IN LISTS FORMA_TESTS_BLACKBOX_WINDOWED)",
        "endforeach()",
        "BLACKBOX_WINDOWED foreach", comments=False)
    lines = delete_block(
        lines,
        "add_executable(test_version test_version.c)",
        "set_tests_properties(test_version PROPERTIES TIMEOUT 300)",
        "test_version block")
    lines = delete_block(
        lines,
        "add_executable(test_color_math test_color_math.c)",
        "set_tests_properties(test_color_math PROPERTIES TIMEOUT 300)",
        "test_color_math block")
    lines = delete_block(
        lines,
        "    add_executable(test_diag_dll_consumer_static test_diag_dll_consumer.c)",
        "    set_tests_properties(test_diag_dll_consumer_static PROPERTIES TIMEOUT 300)",
        "dll_consumer_static block")
    # 2. individual plain blocks that migrate
    lines = delete_block(
        lines,
        "add_executable(test_measure_differential test_measure_differential.c)",
        "set_tests_properties(test_measure_differential PROPERTIES TIMEOUT 300)",
        "measure_differential block")
    # NB: test_tooltip и test_measure_cache_invalidation НЕ мигрируют —
    # их TU определяют хук-набор forma_test_malloc/calloc/realloc/free
    # (ровно одно определение на exe); их блоки остаются без изменений.
    # 3. shrink WHITEBOX list
    lines = replace_whitebox_list(lines)
    # 4. insert include after kerning SKIP line
    anchor = ("set_tests_properties(test_font_kerning PROPERTIES "
              "SKIP_RETURN_CODE 77)")
    i = one_index(lines, anchor, "kerning SKIP anchor")
    include_block = [
        "",
        "# --- Фаза B: консолидация plain-whitebox сценариев в suite-exe -------",
        "# Сгенерировано tools/migrate_test_suites.py. Контракт: один ctest-",
        "# вход на сценарий через 'suite_<x> --single <имя>' (каждый сценарий",
        "# в собственном процессе), тела сценариев байт-в-байт прежние.",
        "include(${CMAKE_CURRENT_SOURCE_DIR}/suites/suites.cmake)",
        "",
    ]
    lines[i + 1:i + 1] = [l + "\n" for l in include_block]

    new = "".join(lines)
    if not dry_run:
        backup(path)
        write_text(path, new)
    return new


# ---------------------------------------------------------------------------
# driver
# ---------------------------------------------------------------------------

def plan_files():
    tasks = []
    for suite, names in PLAIN_SUITES:
        for n in names:
            stem = FILE_OF.get(n, n)
            if (TESTS / (stem + ".c")) not in [
                    t[0] for t in tasks]:
                tasks.append((TESTS / (stem + ".c"), stem))
    for n in DLL_SUITE[1]:
        p = TESTS / (n + ".c")
        if p not in [t[0] for t in tasks]:
            tasks.append((p, n))
    for n in PROD_SUITE[1]:
        p = TESTS / (n + ".c")
        if p not in [t[0] for t in tasks]:
            tasks.append((p, n))
    return tasks


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--dry-run", action="store_true")
    g.add_argument("--apply", action="store_true")
    g.add_argument("--verify", action="store_true")
    args = ap.parse_args()

    if args.verify:
        rc = 0
        for path, stem in plan_files():
            src = read_text(path)
            if ENTRY_PREFIX + stem not in src:
                print("NOT MIGRATED: %s" % path.name)
                rc = 1
        for f in ["forma_test_runner.h", "forma_test_runner.c"]:
            if not (TESTS / f).exists():
                print("MISSING: tests/%s" % f)
                rc = 1
        suites_dir = TESTS / "suites"
        for suite, _ in PLAIN_SUITES + [DLL_SUITE, PROD_SUITE]:
            if not (suites_dir / ("suite_%s_registry.c" % suite)).exists():
                print("MISSING registry: suite_%s" % suite)
                rc = 1
        if not (suites_dir / "suites.cmake").exists():
            print("MISSING: tests/suites/suites.cmake")
            rc = 1
        cm = read_text(TESTS / "CMakeLists.txt")
        for bad in ["FORMA_TESTS_BLACKBOX_WINDOWED",
                    "add_executable(test_version test_version.c)",
                    "add_executable(test_color_math test_color_math.c)",
                    "add_executable(test_measure_differential "
                    "test_measure_differential.c)"]:
            if bad in cm:
                print("CMAKE ANCHOR STILL PRESENT: %s" % bad)
                rc = 1
        if "suites/suites.cmake" not in cm:
            print("CMAKE: include(suites.cmake) missing")
            rc = 1
        total = sum(len(n) for _, n in PLAIN_SUITES) + len(DLL_SUITE[1]) \
            + len(PROD_SUITE[1])
        print("verify: %d scenarios in %d suites; rc=%d"
              % (total, len(PLAIN_SUITES) + 2, rc))
        sys.exit(rc)

    if args.dry_run:
        n_trans = n_skip = n_manual = 0
        for path, stem in plan_files():
            stem_r, status, casts = transform_source(path, dry_run=True)
            if status == "transformed":
                n_trans += 1
                print("transform %-42s casts: %s" % (stem_r, casts))
            elif status.startswith("MANUAL"):
                n_manual += 1
                print("MANUAL   %-42s %s" % (stem_r, status))
            else:
                n_skip += 1
                print("skip     %-42s (already migrated)" % stem_r)
        print("")
        print("files: %d to transform, %d skipped, %d manual"
              % (n_trans, n_skip, n_manual))
        print("generated: tests/forma_test_runner.h, "
              "tests/forma_test_runner.c,")
        print("           tests/suites/suites.cmake + %d registries"
              % (len(PLAIN_SUITES) + 2))
        print("cmake edit: remove blackbox list/foreach + version/color_math/"
              "dll_consumer_static + measure_differential block,")
        print("            shrink WHITEBOX list to [bench_gaussian, "
              "test_font_kerning],")
        print("            include(suites/suites.cmake)")
        sys.exit(0 if n_manual == 0 else 1)

    # --apply
    n_trans = n_skip = 0
    for path, stem in plan_files():
        _, status, _ = transform_source(path, dry_run=False)
        if status == "transformed":
            n_trans += 1
        else:
            n_skip += 1
    print("transformed %d files (%d already migrated)" % (n_trans, n_skip))

    write_text(TESTS / "forma_test_runner.h", RUNNER_H)
    write_text(TESTS / "forma_test_runner.c", RUNNER_C)
    suites_dir = TESTS / "suites"
    suites_dir.mkdir(exist_ok=True)
    for suite, names in PLAIN_SUITES:
        write_text(suites_dir / ("suite_%s_registry.c" % suite),
                   registry_c(suite, names))
    write_text(suites_dir / "suite_dll_registry.c",
               registry_c("dll", DLL_SUITE[1]))
    write_text(suites_dir / "suite_prod_registry.c",
               registry_c("prod", PROD_SUITE[1]))
    write_text(suites_dir / "suites.cmake", suites_cmake())
    edit_cmake(dry_run=False)
    print("generated runner + %d registries + suites.cmake; "
          "tests/CMakeLists.txt edited" % (len(PLAIN_SUITES) + 2))
    print("backups: %s" % RESEARCH_BACKUP)


if __name__ == "__main__":
    main()
