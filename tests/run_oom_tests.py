#!/usr/bin/env python3
"""OOM-hardening test driver for the Nuklear fork used by FormaGUI.

READ-ONLY with respect to the library: this script only compiles the two test
files in tests/ against src/includes/nuklear/nuklear.h and runs them.

Each case is a separate process. Every case is built twice:
  assert  - NK_ASSERT() active (the default CMake configuration)
  release - -DNDEBUG, the configuration FormaGUI ships in

Sanitizer availability is *probed*, not assumed; if the toolchain cannot link
libasan/libubsan/liblsan the report says so and the runs are NOT claimed to be
sanitizer-verified. The harnesses then rely on canary buffers, a bounded
quarantine of freed blocks and an owner-registry allocator (Q7, portable).
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(ROOT)
BUILD = os.path.join(ROOT, "build")
TIMEOUT_S = 240

TESTS = {
    "ctx": "test_oom_context.c",
    "atlas": "test_oom_font_atlas.c",
    "draw": "test_oom_drawlist.c",
    "state": "test_oom_font_state.c",
}

# A real CFF/OTF outline font: its glyph shapes come from the Type-2 charstring
# path, which the ProggyClean-based cases never enter.
FONT_FILE = os.path.join(PROJECT, "fonts", "sharetech.otf")


def make_workdir():
    """B02: disposable copy of the runner inputs.

    The runner writes every artifact (probe exes, results) only inside this
    copy; the source tree is only ever read. Returns the work root laid out
    as <work>/{tests,src/includes,fonts}. With prebuilt harnesses (этап 1, G)
    the compile inputs are not needed: only fonts are copied, everything else
    is produced at run time.
    """
    work = tempfile.mkdtemp(prefix="forma-oom-")
    tests_dst = os.path.join(work, "tests")
    os.makedirs(tests_dst)
    if not os.environ.get("FORMA_PREBUILT_AUDIT_DIR"):
        for name in os.listdir(ROOT):
            if name.endswith((".c", ".h")):
                shutil.copy2(os.path.join(ROOT, name), os.path.join(tests_dst, name))
        shutil.copytree(os.path.join(PROJECT, "src", "includes"),
                        os.path.join(work, "src", "includes"))
    fonts_dst = os.path.join(work, "fonts")
    os.makedirs(fonts_dst)
    shutil.copy2(os.path.join(PROJECT, "fonts", "sharetech.otf"),
                 os.path.join(fonts_dst, "sharetech.otf"))
    return work


def cases():
    """(key, argv, label) triples."""
    out = []
    # 1) scope open / close: carrier panel element failures. K1/WP3: the frame
    #    carrier is caller memory, so a fixed pool no longer spends one element on
    #    the window record - every capacity below is one element tighter than it was
    #    on the removed nk_begin path (see the usage block of test_oom_context.c).
    for n in (0, 1, 2):
        out.append(("ctx", ["begin", "sweep", str(n)], "begin/sweep N=%d" % n))
    for cap in (1, 2, 4):
        out.append(("ctx", ["begin", "pool", str(cap)], "begin/pool cap=%d" % cap))
    out.append(("ctx", ["begin", "pool", "3"], "begin/pool cap=3 [x]"))
    # 2) nk_group_scrolled_offset_begin (capacity 1 = the nested panel is refused)
    for n in (0, 1):
        out.append(("ctx", ["group", "sweep", str(n)], "group/sweep N=%d" % n))
    for cap in (1, 2, 4):
        out.append(("ctx", ["group", "pool", str(cap)], "group/pool cap=%d" % cap))
    out.append(("ctx", ["group", "pool", "3"], "group/pool cap=3 [x]"))
    # 2b) the popup / nonblock / combo / contextual / tooltip / menu families and
    #     the window lifecycle were OOM cases of the name-keyed window manager: the
    #     mechanisms are removed with K1/WP3, so their scenarios are removed with
    #     them (owner directive Б3/Б4). The surviving ctx cases below are the ones
    #     whose failure point belongs to a mechanism K1 left in place.
    # 4d) nested group panels (K5a successor of the D13 tree cases): a fixed pool
    #     that cannot give the next group level a page element must refuse the begin
    #     instead of dereferencing the missing panel. cap=2 and cap=3 run identical
    #     geometry and differ only in the pool size, so the pair proves the refusal
    #     came from exhaustion and not from clipping; the sibling group after the
    #     ends proves the released element is handed back.
    out.append(("ctx", ["nested", "sweep", "1"], "nested/sweep N=1"))
    for cap in (1, 2, 3):
        out.append(("ctx", ["nested", "pool", str(cap)], "nested/pool cap=%d" % cap))
    # 4c) zero column counts / spacing before a layout row (divide by zero)
    for n_ in (0, 1):
        out.append(("ctx", ["layout", "sweep", str(n_)], "layout/sweep N=%d" % n_))
    for cap in (1, 2):
        out.append(("ctx", ["layout", "pool", str(cap)], "layout/pool cap=%d" % cap))
    # context-level allocation failures
    for n in (0, 1):
        out.append(("ctx", ["initfail", "sweep", str(n)], "initfail N=%d" % n))
    out.append(("ctx", ["grow", "sweep", "0"], "grow/realloc-fail"))
    # 5) nk_font_atlas_add / bake / clear
    for sc in ("plain", "merge1", "merge2"):
        out.append(("atlas", [sc, "none", "0"], "%s baseline" % sc))
        for n in (1, 2, 3, 4):
            out.append(("atlas", [sc, "perm", str(n)], "%s/perm N=%d" % (sc, n)))
        out.append(("atlas", [sc, "temp", "1"], "%s/temp N=1" % sc))
    for n in range(1, 9):
        out.append(("atlas", ["bake", "temp", str(n)], "bake/temp N=%d" % n))
    for n in (1, 2, 3):
        out.append(("atlas", ["bake", "perm", str(n)],
                    "bake/perm N=%d (%s)" % (n, ("glyphs", "pixel", "img_rgba")[n - 1])))
    out.append(("atlas", ["bake", "none", "0"], "bake baseline"))
    # 6) font reload: second load/rebuild cycle on the same atlas object
    for n in (0, 1, 2, 3):
        out.append(("atlas", ["reload", "perm" if n else "none", str(n)], "reload/perm N=%d" % n))
    # 6) draw list: D8 (draw list without a publishable command), D9 (16-bit index
    #    ceiling) and D12 (polygon paths whose temporary normals cannot be allocated)
    for sc in ("empty", "convert", "convert-ok", "cap", "growth",
               "poly-stroke", "poly-fill", "poly-stroke-ok", "poly-fill-ok"):
        out.append(("draw", [sc, "0"], "draw/%s" % sc))
    # 7) font atlas state after refused or degenerate work
    for sc in ("decline", "empty-range", "fallback", "nullend", "otf-ok"):
        out.append(("state", [sc, "0", FONT_FILE], "state/%s" % sc))
    # 7b) every temporary allocation of a big-glyph bake, then of a CFF bake
    for n in range(1, 41):
        out.append(("state", ["bakesweep", str(n), FONT_FILE], "state/bake N=%d" % n))
    for n in range(1, 41):
        out.append(("state", ["otf", str(n), FONT_FILE], "state/otf N=%d" % n))
    return out


def find_compiler():
    for name in ("gcc", "cc", "clang"):
        p = shutil.which(name)
        if p and subprocess.run([p, "--version"], capture_output=True, text=True).returncode == 0:
            return p, subprocess.run([p, "--version"], capture_output=True, text=True).stdout.splitlines()[0]
    raise RuntimeError("no C compiler found")


def probe_sanitizers(compiler):
    os.makedirs(BUILD, exist_ok=True)
    src = os.path.join(BUILD, "oom_probe.c")
    exe = os.path.join(BUILD, "oom_probe.exe")
    with open(src, "w", encoding="utf-8") as f:
        f.write("int main(void){return 0;}\n")
    ok = []
    for flag in ("-fsanitize=address", "-fsanitize=undefined", "-fsanitize=leak"):
        r = subprocess.run([compiler, "-O0", "-g", flag, src, "-o", exe],
                           capture_output=True, text=True)
        if r.returncode == 0:
            ok.append(flag)
    return ok


def build(compiler, key, mode):
    suffix = ".exe" if sys.platform.startswith("win") else ""
    exe = os.path.join(BUILD, "%s.%s%s" % (key, mode, suffix))
    # G (этап 1): харнессы собираются CMake-целями audit_<key>_<mode> с теми
    # же флагами; раннер только копирует готовый exe в рабочую копию.
    # Отсутствие готового exe — ошибка сборки (rc=4), не тихая компиляция:
    # батарея обязана работать от актуального дерева сборки.
    pre = os.environ.get("FORMA_PREBUILT_AUDIT_DIR")
    if pre:
        src = os.path.join(pre, "%s.%s%s" % (key, mode, suffix))
        if os.path.isfile(src):
            shutil.copy2(src, exe)
            return exe, subprocess.CompletedProcess([], 0, "", ""), "prebuilt: %s" % src
        return exe, subprocess.CompletedProcess(
            [], 1, "", "prebuilt harness missing: %s (build the audit_<key>_%s targets)"
            % (src, mode)), "prebuilt: %s" % src
    cmd = [compiler, "-std=gnu17", "-O0", "-g", "-Wall", "-Wextra",
           "-Wno-unused-function", "-Wno-unused-parameter",
           "-I", os.path.join(PROJECT, "src", "includes"),
           "-I", os.path.join(PROJECT, "src", "includes", "nuklear"),
           os.path.join(ROOT, TESTS[key])]
    if mode == "release":
        cmd.append("-DNDEBUG")
    cmd += ["-o", exe, "-lm"]
    if sys.platform.startswith("win"):
        # PE-only: stable image base keeps addr2line translations valid across runs
        cmd += ["-Wl,--disable-dynamicbase", "-Wl,--disable-reloc-section",
                "-Wl,--image-base,0x140000000"]
    return exe, subprocess.run(cmd, capture_output=True, text=True), " ".join(cmd)


ADDR_RE = re.compile(r"addr2line: (0x[0-9a-fA-F]+)")
RESULT_RE = re.compile(r"\[OOM\]\[RESULT\] tag=(\S+) fail_at=(-?\d+) verdict=(\S+) "
                       r"checks_failed=(\d+) dbl=(\d+) foreign=(\d+) wrong=(\d+) live=(\d+) injected=(\d+)")
INJECT_RE = re.compile(r"\[OOM\]\[INJECT\] ([^\n]*)")
CHECKFAIL_RE = re.compile(r"\[OOM\]\[CHECK\]\[FAIL\] ([^\n]*)")
MARK_RE = re.compile(r"\[OOM\]\[MARK\] ([^\n]*)")


def resolve(exe, text, addr2line):
    hits = []
    if not addr2line:
        return hits
    for m in ADDR_RE.finditer(text):
        try:
            r = subprocess.run([addr2line, "-f", "-C", "-i", "-e", exe, m.group(1)],
                               capture_output=True, text=True, timeout=30)
        except Exception:
            continue
        lines = [l for l in r.stdout.splitlines() if l.strip()]
        if lines and lines[0] != "??":
            hits.append("%s -> %s @ %s" % (m.group(1), lines[0],
                            lines[1] if len(lines) > 1 else "?"))
    return hits


def fmt(code):
    if code is None:
        return "TIMEOUT"
    if code < 0:
        return "sig%d" % (-code)
    return "%d(0x%08X)" % (code, code & 0xFFFFFFFF)


def main():
    global ROOT, PROJECT, BUILD, FONT_FILE
    work = make_workdir()
    ROOT = os.path.join(work, "tests")
    PROJECT = work
    BUILD = os.path.join(ROOT, "build")
    FONT_FILE = os.path.join(PROJECT, "fonts", "sharetech.otf")
    if not os.path.isdir(BUILD):
        os.makedirs(BUILD)
    compiler, version = find_compiler()
    san = probe_sanitizers(compiler)
    addr2line = shutil.which("addr2line")

    print("=" * 100)
    print("Nuklear OOM-hardening test run (library sources are read-only in this session)")
    print("compiler   : %s" % version)
    print("sanitizers : %s" % (", ".join(san) if san else
          "NONE LINKABLE in this toolchain -> runs are NOT sanitizer-verified"))
    print("mechanism  : fail_at=N canary+quarantine allocator + owner registry (Q7)")
    print("library    : %s" % os.path.join(PROJECT, "src", "includes", "nuklear", "nuklear.h"))
    print("workdir    : %s" % work)
    print("=" * 100)

    build_log = []
    exes = {}
    for key in TESTS:
        for mode in ("assert", "release"):
            exe, res, cmd = build(compiler, key, mode)
            exes[(key, mode)] = exe
            warns = [l for l in (res.stdout + res.stderr).splitlines() if "error:" in l or "warning:" in l]
            build_log.append((key, mode, res.returncode, warns[:6], cmd))
            if res.returncode:
                print("BUILD FAILED %s/%s\n%s\n%s" % (key, mode, cmd, res.stdout + res.stderr))
    if any(rc for _, _, rc, _, _ in build_log):
        return 4

    print("\n--- compile summary ---")
    for key, mode, rc, warns, _ in build_log:
        print("%-6s %-8s rc=%d warnings=%d %s" % (key, mode, rc, len(warns),
              "; ".join(w.split("warning:")[-1].strip()[:60] for w in warns)))

    rows = []
    detail = []
    for mode in ("release", "assert"):
        for key, argv, label in cases():
            exe = exes[(key, mode)]
            try:
                # errors="replace" (как в run_nuklear_tests): diagnostic-строки
                # харнесса идут из C-процесса и могут содержать произвольные
                # байты; строгий UTF-8 декод ронял весь отчёт на первом же
                # таком кейсе, скрывая его вердикт.
                r = subprocess.run([exe] + argv, capture_output=True, text=True,
                                   errors="replace", timeout=TIMEOUT_S)
                code, text = r.returncode, (r.stdout or "") + (r.stderr or "")
            except subprocess.TimeoutExpired:
                code, text = None, ""
            m = RESULT_RE.search(text)
            if m:
                verdict, checks = m.group(3), int(m.group(4))
                injected = int(m.group(9))
                live = int(m.group(8))
            else:
                verdict = "CRASH" if code not in (0,) else "?"
                checks, injected, live = -1, 0, 0
            if code == 86:
                verdict = "FAULT"
            if "Assertion failed" in text or "abort" in text.lower() and code not in (0,):
                verdict += "+assert"
            inject = INJECT_RE.search(text)
            cf = CHECKFAIL_RE.findall(text)
            mk = MARK_RE.findall(text)
            # exit 0 with verdict PASS is the only accepted outcome: oom_finish()
            # returns 1 for a failed invariant and 2 for double/foreign/leak,
            # and 86 is reserved for sanitizer aborts on OOB/UAF READS (SAN
            # build) or a quarantine-audit die (canary UAF write).
            status = "PASS" if (code == 0 and verdict == "PASS") else "FAIL"
            rows.append((mode, label, fmt(code), verdict, status, injected, live, len(cf)))
            detail.append("### %s | %s | exit=%s verdict=%s\n%s" % (
                mode, label, fmt(code), verdict, text.rstrip()))
            if mk:
                detail[-1] += "\n[MARKS] %s" % "; ".join(mk)
            if inject:
                detail[-1] += "\n[INJECT] %s" % inject.group(1)
            for c in cf[:8]:
                detail[-1] += "\n[CHECK-FAIL] %s" % c
            for h in resolve(exe, text, addr2line)[:6]:
                detail[-1] += "\n[SYMBOL] %s" % h

    print("\n--- results table (release runs first) ---")
    print("%-8s %-26s %-12s %-16s %-6s %8s %6s %6s" %
          ("build", "case", "exit", "verdict", "status", "inject", "live", "nfail"))
    for mode, label, code, verdict, status, injected, live, ncf in rows:
        print("%-8s %-26s %-12s %-16s %-6s %8d %6d %6d" %
              (mode, label, code, verdict, status, injected, live, ncf))

    fails = [r for r in rows if r[4] == "FAIL"]
    print("\nTOTAL %d cases, PASS %d, FAIL %d" % (len(rows), len(rows) - len(fails), len(fails)))
    with open(os.path.join(ROOT, "oom_test_results.txt"), "w", encoding="utf-8") as f:
        f.write("sanitizers: %s\n" % (", ".join(san) if san else "none available"))
        f.write("compiler: %s\n\n" % version)
        for line in rows:
            f.write("ROW %s\n" % " | ".join(str(x) for x in line))
        f.write("\n\n")
        f.write("\n\n".join(detail) + "\n")
    print("full stdout of every case: %s" % os.path.join(ROOT, "oom_test_results.txt"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
