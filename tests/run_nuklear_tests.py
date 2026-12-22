#!/usr/bin/env python3
"""Build and run the six Nuklear audit verification tests as separate processes.

Nothing in this script modifies the library; it only compiles tests/*.c against
src/includes/nuklear/nuklear.h and records what happens.

Each test is built twice:
  *debug*   - asserts enabled (the default CMake configuration)
  *release* - -DNDEBUG, i.e. the configuration in which NK_ASSERT() guards are
              compiled out (this is where the "used before the NULL check"
              findings actually bite)

Diagnostics come from the harness in tests/nk_test_common.h because this
MinGW-w64 toolchain has no libasan / libubsan: every test allocation ends flush
against a PAGE_NOACCESS guard page and a vectored exception handler attributes
the fault to the owning block. Faulting addresses are resolved with addr2line.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(ROOT)
TESTS = ROOT
BUILD = os.path.join(ROOT, "build")
RESULTS = os.path.join(ROOT, "nuklear_test_results.txt")
TIMEOUT_S = 180

SOURCE = {
    "test_polygon_negative_count": "test_polygon_negative_count.c",
    "test_combo_invalid_selected": "test_combo_invalid_selected.c",
    "test_font_atlas_wrong_allocator": "test_font_atlas_wrong_allocator.c",
    "test_font_atlas_clear_leak": "test_font_atlas_clear_leak.c",
    "test_utf8_truncated_read": "test_utf8_truncated_read.c",
    "test_font_pool_allocation_failure": "test_font_pool_allocation_failure.c",
}

# (test key, argv list, human label)
RUNS = [
    ("test_polygon_negative_count", [], "assert"),
    ("test_polygon_negative_count", [], "release"),
    ("test_combo_invalid_selected", [], "assert"),
    ("test_combo_invalid_selected", [], "release"),
    ("test_font_atlas_wrong_allocator", [], "assert"),
    ("test_font_atlas_wrong_allocator", [], "release"),
    ("test_font_atlas_clear_leak", [], "assert"),
    ("test_font_atlas_clear_leak", [], "release"),
    ("test_utf8_truncated_read", [], "assert"),
    ("test_utf8_truncated_read", [], "release"),
    ("test_font_pool_allocation_failure", ["cfg"], "assert"),
    ("test_font_pool_allocation_failure", ["cfg"], "release"),
    ("test_font_pool_allocation_failure", ["font"], "assert"),
    ("test_font_pool_allocation_failure", ["font"], "release"),
    ("test_font_pool_allocation_failure", ["blob"], "assert"),
    ("test_font_pool_allocation_failure", ["blob"], "release"),
    ("test_font_pool_allocation_failure", ["pool"], "assert"),
    ("test_font_pool_allocation_failure", ["pool"], "release"),
]

ADDR2LINE_RE = re.compile(r"addr2line -f -C -i -e <this \.exe> (0x[0-9a-fA-F]+)")
STACK_RE = re.compile(r"stack \(addr2line-ready\): ((?:0x[0-9a-fA-F]+ )+)")


def find_compiler():
    for name in ("gcc", "cc", "clang"):
        path = shutil.which(name)
        if path:
            probe = subprocess.run([path, "--version"], capture_output=True, text=True)
            if probe.returncode == 0:
                return path, probe.stdout.splitlines()[0]
    raise RuntimeError("no C compiler found (looked for gcc, cc, clang)")


def sanitizer_flags(compiler):
    """Return extra flags for whichever sanitizers this toolchain really has."""
    src = os.path.join(BUILD, "probe.c")
    out = os.path.join(BUILD, "probe.exe")
    with open(src, "w", encoding="utf-8") as f:
        f.write("int main(void){return 0;}\n")
    available = []
    for flag in ("-fsanitize=address", "-fsanitize=undefined", "-fsanitize=leak"):
        res = subprocess.run([compiler, "-O0", "-g", flag, src, "-o", out],
                             capture_output=True, text=True)
        if res.returncode == 0:
            available.append(flag)
    return available


def build(compiler, key, mode):
    suffix = ".exe" if sys.platform.startswith("win") else ""
    exe = os.path.join(BUILD, "%s.%s%s" % (key, mode, suffix))
    # G (этап 1): харнессы собираются CMake-целями audit_<key>_<mode> с теми
    # же флагами; раннер только копирует готовый exe в рабочую копию.
    # Отсутствие готового exe фиксируется как BUILD FAILED в отчёте.
    pre = os.environ.get("FORMA_PREBUILT_AUDIT_DIR")
    if pre:
        src = os.path.join(pre, "%s.%s%s" % (key, mode, suffix))
        if os.path.isfile(src):
            shutil.copy2(src, exe)
            return exe, subprocess.CompletedProcess([], 0, "", ""), "prebuilt: %s" % src
        return exe, subprocess.CompletedProcess(
            [], 1, "", "prebuilt harness missing: %s" % src), "prebuilt: %s" % src
    cmd = [compiler, "-std=gnu17", "-O0", "-g", "-Wall", "-Wextra",
           "-Wno-unused-function", "-Wno-unused-parameter",
           "-I", os.path.join(PROJECT, "src", "includes"),
           "-I", os.path.join(PROJECT, "src", "includes", "nuklear"),
           os.path.join(TESTS, SOURCE[key])]
    if mode == "release":
        cmd.append("-DNDEBUG")
    cmd += ["-o", exe, "-lm"]
    if sys.platform.startswith("win"):
        # PE: fixed image base keeps faulting IPs stable for addr2line.
        cmd += ["-Wl,--disable-dynamicbase", "-Wl,--disable-reloc-section",
                "-Wl,--image-base,0x140000000"]
    res = subprocess.run(cmd, capture_output=True, text=True)
    return exe, res, " ".join(cmd)


def _addr2line(exe, addr, addr2line):
    try:
        r = subprocess.run([addr2line, "-f", "-C", "-i", "-e", exe, addr],
                           capture_output=True, text=True, timeout=30)
    except Exception:
        return ""
    lines = [l for l in r.stdout.splitlines() if l.strip()]
    if not lines or lines[0] == "??":
        return ""
    return "%s | %s" % (lines[0], " ".join(lines[1:2]))


def resolve_addresses(stderr_text, exe):
    """Turn the harness' addr2line hints into function:line evidence."""
    addr2line = shutil.which("addr2line")
    if not addr2line:
        return []
    found = []
    for m in ADDR2LINE_RE.finditer(stderr_text):
        s = _addr2line(exe, m.group(1), addr2line)
        if s:
            found.append("fault IP %s -> %s" % (m.group(1), s))
    for m in STACK_RE.finditer(stderr_text):
        addrs = [a for a in m.group(1).split() if a.startswith("0x14")]
        chain = []
        for a in addrs[:8]:
            s = _addr2line(exe, a, addr2line)
            if s:
                chain.append("%s=%s" % (a, s))
        if chain:
            found.append("call chain: %s" % " <= ".join(chain))
    return found


def classify(stdout_text, stderr_text, code):
    """Evidence-based verdict. A non-zero exit code alone never counts."""
    diag = []
    hard = False        # memory-safety violation observed directly
    soft = False        # instrumented state/leak evidence

    for m in re.finditer(r"\[NKTC\]\[GUARD-FAULT\] (\w+) violation at address (\S+)", stderr_text):
        diag.append("guard-page %s violation at %s" % (m.group(1), m.group(2)))
        hard = True
    for m in re.finditer(r"\[NKTC\]\[GUARD-FAULT\] attribution: (.*)", stderr_text):
        diag.append("attribution: %s" % m.group(1).strip()[:60])
    if "[NKTC][VIOLATION] WRONG-ALLOCATOR FREE" in stderr_text:
        n = stderr_text.count("[NKTC][VIOLATION] WRONG-ALLOCATOR FREE")
        diag.append("wrong-allocator free x%d" % n)
        hard = True
    for m in re.finditer(r"\[NKTC\]\[VIOLATION\] owner '([^']+)'  ?", stderr_text):
        diag.append("foreign free (%s)" % m.group(1))
        hard = True
    for m in re.finditer(r"\[EVIDENCE\][^\n]*", stdout_text):
        diag.append(m.group(0).strip()[:60])
        soft = True
    for m in re.finditer(r"LEAK:[^\n]*", stdout_text):
        diag.append(m.group(0).strip()[:60])
        soft = True
    if "Assertion failed" in stderr_text:
        diag.append("NK_ASSERT abort")
        soft = True
    for m in re.finditer(r"\[ALLOC-FAIL\][^\n]*", stderr_text):
        diag.append(m.group(0).strip()[:60])
    if not diag:
        diag.append("no diagnostic")
    verified = "yes" if (hard or soft) else "no"
    return ", ".join(diag), verified


def fmt_code(code):
    if code is None:
        return "TIMEOUT"
    if code < 0:
        return "sig%d" % (-code)
    return "%d (0x%08X)" % (code, code & 0xFFFFFFFF)


def make_workdir():
    """B02: disposable copy of the runner inputs.

    The runner writes every artifact (probe exes, results) only inside this
    copy; the source tree is only ever read. Returns the work root laid out
    as <work>/{tests,src/includes,fonts}. With prebuilt harnesses (этап 1, G)
    the compile inputs are not needed: only fonts are copied.
    """
    work = tempfile.mkdtemp(prefix="forma-nk-audit-")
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


def main():
    if sys.platform.startswith("win"):
        mechanism = "canary+quarantine + owner-registry allocators (Q7, portable)"
    elif sys.platform.startswith(("linux", "darwin")) or "posix" in sys.platform:
        mechanism = "canary+quarantine + owner-registry allocators (Q7, portable)"
    else:
        print("nuklear_audit: unsupported platform %r - no C compiler harness; "
              "NOT counted as passed" % sys.platform)
        return 2
    global ROOT, PROJECT, TESTS, BUILD, RESULTS
    work = make_workdir()
    ROOT = os.path.join(work, "tests")
    PROJECT = work
    TESTS = ROOT
    BUILD = os.path.join(ROOT, "build")
    RESULTS = os.path.join(ROOT, "nuklear_test_results.txt")
    if not os.path.isdir(BUILD):
        os.makedirs(BUILD)
    compiler, version = find_compiler()
    log = []
    line = "=" * 78
    log.append(line)
    log.append("Nuklear audit verification - experimental run")
    log.append("compiler      : %s" % compiler)
    log.append("version       : %s" % version)
    log.append("sanitizers    : %s" % (", ".join(sanitizer_flags(compiler)) or
                "none available in this toolchain (no libasan/libubsan)"))
    log.append("mechanism     : %s" % mechanism)
    log.append("library under test: %s" %
               os.path.join(PROJECT, "src", "includes", "nuklear", "nuklear.h"))
    log.append("workdir     : %s" % work)
    log.append(line)

    results = []
    for key, args, mode in RUNS:
        name = "%s.%s" % (key, mode)
        exe, bres, cmd_str = build(compiler, key, mode)
        compiled = (bres.returncode == 0 and os.path.exists(exe))
        record = {"name": name, "key": key, "mode": mode, "args": args,
                  "compiled": compiled, "build_stderr": bres.stderr,
                  "cmd": cmd_str}
        if not compiled:
            record.update(stdout="", stderr="", code=None, diag="BUILD FAILED",
                          verified="n/a", resolved=[])
            results.append(record)
            continue
        try:
            r = subprocess.run([exe] + args, capture_output=True, text=True,
                               errors="replace", timeout=TIMEOUT_S, cwd=PROJECT)
            out, err, code = r.stdout, r.stderr, r.returncode
        except subprocess.TimeoutExpired as exc:
            out = (exc.stdout or b"").decode("utf-8", "replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
            err = (exc.stderr or b"").decode("utf-8", "replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
            code, out = None, out + "\n[runner] TIMEOUT after %ds" % TIMEOUT_S
        diag, verified = classify(out, err, code)
        record.update(stdout=out, stderr=err, code=code, diag=diag,
                      verified=verified, resolved=resolve_addresses(err, exe))
        results.append(record)
        print("[run] %-46s exit=%-8s %s" % (name + (" %s" % " ".join(args) if args else ""),
                                             fmt_code(code), diag))
        sys.stdout.flush()

    log.append("")
    log.append("PER-RUN DETAIL")
    log.append(line)
    for rec in results:
        log.append("")
        log.append("### %s   argv=%s" % (rec["name"], rec["args"] or "-"))
        log.append("compile: %s (%s)" % (rec["cmd"], "OK" if rec["compiled"] else "FAILED"))
        if not rec["compiled"]:
            log.append("build stderr:\n%s" % rec["build_stderr"])
            continue
        log.append("exit code: %s" % fmt_code(rec["code"]))
        log.append("diagnostic : %s" % rec["diag"])
        for res in rec["resolved"]:
            log.append("resolved   : %s" % res)
        log.append("--- stdout ---")
        log.append(rec["stdout"].rstrip("\n"))
        log.append("--- stderr ---")
        log.append(rec["stderr"].rstrip("\n"))

    log.append("")
    log.append("FAULT ATTRIBUTION (harness hint resolved with addr2line)")
    log.append(line)
    for rec in results:
        if not rec["resolved"]:
            continue
        log.append("%s%s:" % (rec["name"], (" argv=" + " ".join(rec["args"])) if rec["args"] else ""))
        for res in rec["resolved"]:
            log.append("    %s" % res)

    log.append("")
    log.append("SUMMARY TABLE")
    log.append(line)
    hdr = "%-52s %-9s %-12s %-58s %s" % ("TEST", "COMPILED", "EXIT CODE", "DIAGNOSTIC", "VERIFIED")
    log.append(hdr)
    log.append("-" * len(hdr))
    for rec in results:
        diag = rec["diag"]
        if len(diag) > 58:
            diag = diag[:55] + "..."
        key = rec["key"]
        label = "%s[%s].%s" % (key, "+".join(rec["args"]), rec["mode"]) if rec["args"] \
            else "%s.%s" % (key, rec["mode"])
        log.append("%-52s %-9s %-12s %-58s %s" % (
            label, "yes" if rec["compiled"] else "NO", fmt_code(rec["code"]),
            diag, rec["verified"]))
    log.append(line)
    log.append("Legend: exit 86 = canary/quarantine violation (Q7) or sanitizer abort;")
    log.append("        exit 3/134/sig6 = assert abort; 0 = ran to completion.")
    log.append("A 'no diagnostic' row is NOT a refutation: in plain builds OOB/UAF")
    log.append("READS are silent; the SAN build's ASan covers them.")

    text = "\n".join(log) + "\n"
    with open(RESULTS, "w", encoding="utf-8") as f:
        f.write(text)
    print(text)
    print("[saved] %s" % RESULTS)
    return 0


if __name__ == "__main__":
    sys.exit(main())
