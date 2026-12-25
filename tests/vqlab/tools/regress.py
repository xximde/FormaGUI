"""FormaGUI production Visual Quality Lab regression runner (P0 section 5).

Local developer tool only: VQLab is not part of CI/CD, the release process or
the SDK. Goldens live on the developer machine and are never committed.

Protocol:
  golden artifacts : golden/<env-tag>/<suite>/ — pinned to a machine class;
                     env-tag must change on GPU/driver/scale change.
  pixel compare    : BMP-vs-golden, changed-px / MAE / RMSE / max-diff,
                     tolerance class per suite (default: bitexact).
  analytic layer   : raw_metrics CSV byte-compare (CPU-side glyph metrics),
                     layout_probe PROBE float-compare from stdout
                     (CPU-side layout math), dyn_* manifests FRAME-hash
                     sequence compare (temporal stability signature).
  failure report   : report.json + regress_report.md + heatmap BMP per
                     failing BMP. Goldens are never auto-updated on failure.

Pure stdlib (no numpy/PIL): BMP parsing in this file, so the runner works
on any host with a bare Python 3.

Usage:
  python tools/regress.py init  <suite> --exe <forma_vqlab> [--env-tag T]
      capture fresh, copy artifacts to goldens, then re-run and compare —
      so init doubles as a run-to-run determinism check.
  python tools/regress.py run   <suite> --exe <forma_vqlab> [--env-tag T]
  python tools/regress.py selftest [--exe ...]      (detector sanity check)
"""
import argparse
import json
import os
import re
import struct
import subprocess
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))  # FormaGUI repo root
FONTS = os.path.join(ROOT, "fonts")
IMG = os.path.join(ROOT, "demos", "assets", "studio_image.png")

STATIC_SCENES = {
    "raw_rects": [],
    "raw_rounded": [],
    "raw_circles": [],
    "raw_coverage": [],
    "raw_curves": [],
    "raw_thin_lines": [],
    "raw_fractional_grid": [],
    "raw_nested_clip": [],
    "raw_text": [],
    "widgets_grid": ["--image", IMG],
    "widgets_disabled": ["--image", IMG],
    "text_sweep": [],
    "text_fractional": [],
    "effects_backdrop": [],
    "effects_nested": [],
    "scroll": [],
    "images": ["--image", IMG],
    # live-mouse scene: interactive, needs a real cursor warp
    "widgets_hover": [],
    # clipping scenes (2026-12-25 integration): rounded masks, roles,
    # D9 chain depth, scrollbar under mask, owner acceptance cases
    "clip_titlebar": [],
    "clip_rect_on": [],
    "clip_rect_off": [],
    "clip_nested_radii": [],
    "clip_chain_depth": [],
    "clip_bgless_group": [],
    "clip_translucent_base": [],
    "clip_scroll_overlay": [],
    "clip_pad_asym": [],
    "clip_win_rect_root": [],
    "clip_win_round_root": [],
    "clip_bitexact_edge": [],
    "clip_norm_band": [],
    "clip_ssw_on": [],
    "clip_ssw_off": [],
    "clip_halo_on": [],
    "clip_halo_off": [],
}

DYN_SCENES = {
    "dyn_popups": [], "dyn_recycler": [], "dyn_states": [],
    "dyn_font": [], "dyn_tree": [], "dyn_resize": [],
    "dyn_move": [], "dyn_overlap": [], "dyn_screen": [],
    # rounded-clip container across window resizes (clipping integration)
    "dyn_clip_resize": [],
}

PROF_SCENES = {
    "prof_small": [], "prof_medium": [], "prof_large": [],
    "prof_text": [], "prof_prims": [], "prof_scroll5k": [],
    "prof_recycler10k": [], "prof_rebuild": [],
}

SUITES = {
    "static": {
        "kind": "bmp",
        "tol": "bitexact",
        "scenes": dict(STATIC_SCENES),
    },
    "props": {
        # pixel-property invariants from the box_props scene (PROP lines):
        # fractional Box edges crisp, integer seams crisp, centered edges
        # symmetric, text soft-pixel counts per size. Golden = PROP lines
        # from init; compare = per-name float delta within atol. Properties
        # are regression signatures, not golden-trust: a re-introduced
        # unsnapped fractional edge shifts its PROP by +1 column.
        "kind": "props",
        "atol": 0.5,
        "scenes": {"box_props": []},
    },
    "metrics": {
        "kind": "csv",
        "scenes": {"raw_metrics": []},
    },
    "geometry": {
        "kind": "probe",
        "atol": 1e-3,
        "scenes": {"layout_probe": []},
    },
    "temporal": {
        "kind": "manifest-hash",
        "scenes": dict(DYN_SCENES),
    },
    "prof": {
        "kind": "manifest",
        "scenes": dict(PROF_SCENES),
    },
}

FRAME_RE = re.compile(r"^FRAME \d+ tag=(\S+) hash=([0-9a-f]+)")
PROBE_RE = re.compile(r"^PROBE (\S+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)")
PROP_RE = re.compile(r"^PROP (\S+) (-?[\d.]+)$")


def parse_props_text(text):
    props = {}
    for line in text.splitlines():
        m = PROP_RE.match(line)
        if m:
            props[m.group(1)] = float(m.group(2))
    return props


def run_scene(exe, scene, out_path, extra, require_out=True):
    cmd = [exe, "--scene", scene, "--out", out_path,
           "--font-dir", FONTS] + list(extra)
    try:
        p = subprocess.run(cmd, capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=600)
    except subprocess.TimeoutExpired:
        return False, "timeout 600s", ""
    ok = p.returncode == 0 and (not require_out or os.path.exists(out_path))
    tail = (p.stdout + p.stderr).strip().splitlines()[-3:]
    return ok, " | ".join(tail), p.stdout


def run_artifact_path(scene, kind, run_dir):
    # dyn scenes write their manifest as <dir>/dyn_<scene>.txt
    if kind == "manifest-hash":
        return os.path.join(run_dir, f"dyn_{scene}.txt")
    return os.path.join(run_dir, f"{scene}.out")


def bmp_read(path):
    """Returns (w, h, pixels as bytearray of top-down BGRA) or None."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 54 or data[:2] != b"BM":
        return None
    offset = struct.unpack_from("<I", data, 10)[0]
    ih_size = struct.unpack_from("<I", data, 14)[0]
    if ih_size < 40:
        return None
    w = struct.unpack_from("<i", data, 18)[0]
    raw_h = struct.unpack_from("<i", data, 22)[0]
    bpp = struct.unpack_from("<H", data, 28)[0]
    compression = struct.unpack_from("<I", data, 30)[0]
    if w <= 0 or bpp != 32 or compression != 0:
        return None
    h = abs(raw_h)
    row_bytes = w * 4
    if len(data) - offset < row_bytes * h:
        return None
    top_down = raw_h < 0
    pix = bytearray(row_bytes * h)
    for y in range(h):
        src = offset + (y * row_bytes if top_down
                        else (h - 1 - y) * row_bytes)
        pix[y * row_bytes:(y + 1) * row_bytes] = data[src:src + row_bytes]
    return w, h, pix


def bmp_metrics(a_path, b_path):
    a = bmp_read(a_path)
    b = bmp_read(b_path)
    if a is None or b is None:
        return {"error": "unreadable BMP"}
    aw, ah, ap = a
    bw, bh, bp = b
    if (aw, ah) != (bw, bh):
        return {"error": f"size mismatch {aw}x{ah} vs {bw}x{bh}"}
    n = aw * ah * 4
    changed = 0
    diff_sum = 0
    diff_sq_sum = 0
    max_d = 0
    for i in range(0, n, 4):
        d0 = abs(ap[i] - bp[i])
        d1 = abs(ap[i + 1] - bp[i + 1])
        d2 = abs(ap[i + 2] - bp[i + 2])
        s = d0 + d1 + d2
        if s:
            changed += 1
            diff_sum += s
            diff_sq_sum += s * s
        if s > max_d:
            max_d = s
    total = aw * ah
    return {
        "changed_px": changed,
        "changed_pct": 100.0 * changed / total,
        "mae": diff_sum / (3.0 * total),
        "rmse": (diff_sq_sum / (3.0 * total)) ** 0.5,
        "max": max_d,
    }


def heatmap(a_path, b_path, out_path):
    a = bmp_read(a_path)
    b = bmp_read(b_path)
    if a is None or b is None or a[:2] != b[:2]:
        return
    w, h, ap = a
    _, _, bp = b
    row_bytes = w * 4
    pix = bytearray(row_bytes * h)
    for i in range(0, row_bytes * h, 4):
        d = (abs(ap[i] - bp[i]) + abs(ap[i + 1] - bp[i + 1]) +
             abs(ap[i + 2] - bp[i + 2]))
        pix[i] = min(d, 255) if d else 0      # B channel unused
        pix[i + 1] = min(d // 2, 255) if d else 0  # G
        pix[i + 2] = 0
        pix[i + 3] = 255
    with open(out_path, "wb") as f:
        f.write(b"BM")
        f.write(struct.pack("<IHHI", 54 + len(pix), 0, 0, 54))
        f.write(struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0,
                            len(pix), 0, 0, 0, 0))
        f.write(pix)


def parse_manifest(path):
    seq = []
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = FRAME_RE.match(line)
            if m:
                seq.append((m.group(1), m.group(2)))
    return seq


def parse_probes_text(text):
    probes = {}
    for line in text.splitlines():
        m = PROBE_RE.match(line)
        if m:
            probes[m.group(1)] = [float(m.group(i)) for i in range(2, 6)]
    return probes


def compare_scene(exe, scene, extra, kind, cfg, g_path, run_dir, entry):
    run_path = run_artifact_path(scene, kind, run_dir)
    require_out = kind in ("bmp", "csv", "manifest", "props")
    ok, note, stdout = run_scene(exe, scene, run_path, extra, require_out)
    entry["ran"] = ok
    if not ok:
        entry["verdict"] = "RUN-FAIL"
        entry["note"] = note
        return
    if not os.path.exists(g_path):
        entry["verdict"] = "NO-GOLDEN"
        entry["run_artifact"] = run_path
        return

    if kind == "bmp":
        m = bmp_metrics(g_path, run_path)
        entry["metrics"] = m
        if "error" in m:
            entry["verdict"] = "FAIL"
        elif cfg["tol"] == "bitexact" and m["changed_px"] == 0:
            entry["verdict"] = "PASS"
        else:
            entry["verdict"] = "FAIL"
            if m.get("changed_px", 0) > 0:
                entry["heatmap"] = os.path.join(run_dir,
                                                f"{scene}_heatmap.bmp")
                heatmap(g_path, run_path, entry["heatmap"])
    elif kind == "csv":
        with open(g_path, "rb") as f:
            g = f.read()
        with open(run_path, "rb") as f:
            r = f.read()
        entry["verdict"] = "PASS" if g == r else "FAIL"
        if g != r:
            entry["note"] = f"csv bytes differ ({len(g)} vs {len(r)})"
    elif kind == "manifest-hash":
        gs, rs = parse_manifest(g_path), parse_manifest(run_path)
        entry["frames_golden"] = len(gs)
        entry["frames_run"] = len(rs)
        diffs = [(i, ga, ra) for i, (ga, ra) in enumerate(zip(gs, rs))
                 if ga != ra]
        entry["verdict"] = ("PASS" if len(gs) == len(rs) and not diffs
                            else "FAIL")
        if diffs:
            entry["note"] = (f"first mismatch at frame {diffs[0][0]}: "
                             f"{diffs[0][1]} vs {diffs[0][2]}")
    elif kind == "probe":
        gp = parse_probes_text(open(g_path, encoding="utf-8").read())
        rp = parse_probes_text(stdout)
        atol = cfg.get("atol", 1e-3)
        bad = {}
        for name in sorted(set(gp) | set(rp)):
            if name not in gp or name not in rp:
                bad[name] = "missing probe line"
                continue
            d = max(abs(x - y) for x, y in zip(gp[name], rp[name]))
            if d > atol:
                bad[name] = f"max delta {d:.4f}"
        entry["probes"] = len(gp)
        entry["verdict"] = "PASS" if not bad else "FAIL"
        if bad:
            entry["note"] = "; ".join(f"{k}: {v}" for k, v in
                                      list(bad.items())[:5])
    elif kind == "props":
        gp = parse_props_text(open(g_path, encoding="utf-8").read())
        rp = parse_props_text(stdout)
        atol = cfg.get("atol", 0.5)
        bad = {}
        for name in sorted(set(gp) | set(rp)):
            if name not in gp or name not in rp:
                bad[name] = "missing PROP line"
                continue
            d = abs(gp[name] - rp[name])
            if d > atol:
                bad[name] = f"golden {gp[name]:.1f} vs run {rp[name]:.1f}"
        entry["props"] = len(gp)
        entry["verdict"] = "PASS" if not bad else "FAIL"
        if bad:
            entry["note"] = "; ".join(f"{k}: {v}" for k, v in
                                      list(bad.items())[:5])
    elif kind == "manifest":
        entry["verdict"] = "PASS"


def suite_exe(args, suite):
    return args.exe


def compare_suite(args, suite, golden_dir, run_dir, report, scenes=None):
    cfg = SUITES[suite]
    kind = cfg["kind"]
    exe = suite_exe(args, suite)
    entries = []
    for scene, extra in (scenes if scenes is not None else cfg["scenes"]).items():
        entry = {"scene": scene, "kind": kind}
        compare_scene(exe, scene, extra, kind, cfg,
                      os.path.join(golden_dir, scene + ".golden"),
                      run_dir, entry)
        entries.append(entry)
    report["suites"][suite] = entries


def env_tag(args):
    # Локальный выбор golden-сета: явный флаг --env-tag > env-tag.txt
    # машинно-локального набора > "default". Набор всегда принадлежит
    # машине разработки: VQLab живёт только локально, CI/CD его не вызывает.
    if args.env_tag:
        return args.env_tag
    tagfile = os.path.join(HERE, "env-tag.txt")
    if os.path.exists(tagfile):
        with open(tagfile) as f:
            return f.read().strip()
    return "default"


def do_init(args, suite, golden_dir, run_dir, tag, scenes):
    """Capture fresh, promote artifacts to goldens, then re-run and compare:
    second run passing = run-to-run determinism proof."""
    cfg = SUITES[suite]
    kind = cfg["kind"]
    exe = suite_exe(args, suite)
    stdouts = {}
    for scene, extra in scenes.items():
        _, _, stdout = run_scene(exe, scene,
                                 run_artifact_path(scene, kind, run_dir),
                                 extra, require_out=(kind in ("bmp", "csv", "manifest")))
        stdouts[scene] = stdout
    for scene in scenes:
        if kind == "probe":
            # golden for probe scenes = PROBE lines from the first run stdout
            data = "\n".join(l for l in stdouts[scene].splitlines()
                             if l.startswith("PROBE")).encode()
            if data:
                with open(os.path.join(golden_dir, scene + ".golden"),
                          "wb") as f:
                    f.write(data)
            continue
        if kind == "props":
            # golden for props scenes = PROP lines from the first run stdout
            data = "\n".join(l for l in stdouts[scene].splitlines()
                             if l.startswith("PROP")).encode()
            if data:
                with open(os.path.join(golden_dir, scene + ".golden"),
                          "wb") as f:
                    f.write(data)
            continue
        src = run_artifact_path(scene, kind, run_dir)
        if os.path.exists(src):
            with open(src, "rb") as f:
                data = f.read()
            with open(os.path.join(golden_dir, scene + ".golden"), "wb") as f:
                f.write(data)
    report = {"action": "init", "suite": suite, "env_tag": tag,
              "exe": args.exe, "suites": {}}
    compare_suite(args, suite, golden_dir, run_dir, report, scenes)
    return report


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=["init", "run", "selftest"])
    ap.add_argument("suite", nargs="?", default="static",
                    choices=list(SUITES))
    ap.add_argument("--exe", required=True)
    ap.add_argument("--env-tag")
    ap.add_argument("--scenes", help="comma subset")
    args = ap.parse_args()

    scenes = SUITES[args.suite]["scenes"]
    if args.scenes:
        keep = set(args.scenes.split(","))
        scenes = {k: v for k, v in scenes.items() if k in keep}

    if args.action == "selftest":
        selftest(args)
        return

    tag = env_tag(args)
    suite = args.suite
    golden_dir = os.path.join(HERE, "..", "golden", tag, suite)
    run_dir = os.path.join(HERE, "..", "results", "regress", tag, suite)
    golden_dir = os.path.normpath(golden_dir)
    run_dir = os.path.normpath(run_dir)
    os.makedirs(golden_dir, exist_ok=True)
    os.makedirs(run_dir, exist_ok=True)

    t0 = time.time()
    if args.action == "init":
        report = do_init(args, suite, golden_dir, run_dir, tag, scenes)
    else:
        report = {"action": "run", "suite": suite, "env_tag": tag,
                  "exe": args.exe, "suites": {}}
        compare_suite(args, suite, golden_dir, run_dir, report, scenes)
    report["elapsed_s"] = round(time.time() - t0, 1)

    entries = report["suites"][suite]
    n_pass = sum(1 for e in entries if e["verdict"] == "PASS")
    n_skip = sum(1 for e in entries if e["verdict"] == "NO-GOLDEN")
    n_all = len(entries)
    report["summary"] = f"{n_pass}/{n_all} PASS"
    if n_skip:
        report["summary"] += f" ({n_skip} NO-GOLDEN)"
    with open(os.path.join(run_dir, "report.json"), "w") as f:
        json.dump(report, f, indent=1)
    with open(os.path.join(run_dir, "regress_report.md"), "w") as f:
        f.write(f"# regression {suite} [{tag}] — {n_pass}/{n_all} PASS "
                f"({report['action']})\n\n| scene | verdict | detail |\n"
                f"|---|---|---|\n")
        for e in entries:
            det = e.get("note", "")
            if e["verdict"] == "FAIL" and "metrics" in e:
                det = json.dumps(e["metrics"])
            f.write(f"| {e['scene']} | {e['verdict']} | {det} |\n")
    print(f"[regress] {suite} [{tag}] {report['summary']} "
          f"({report['elapsed_s']}s) -> {run_dir}")

    # exit code: 1 if any real FAIL / RUN-FAIL; 2 if nothing was enforced
    # (every entry NO-GOLDEN — host without goldens, ctest SKIP); 0 otherwise.
    # Отсутствие эталонов — пропуск, а не падение: лаборатория не является
    # шлюзом сборки или релиза, её состояние не влияет на CI/CD.
    bad = sum(1 for e in entries
              if e["verdict"] in ("FAIL", "RUN-FAIL"))
    enforced = sum(1 for e in entries if e["verdict"] != "NO-GOLDEN")
    if bad:
        raise SystemExit(1)
    if enforced == 0:
        raise SystemExit(2)
    raise SystemExit(0)


def selftest(args):
    """Detector sanity: flip one pixel of a golden copy, expect changed_px=1."""
    tag = env_tag(args)
    g_dir = os.path.normpath(os.path.join(HERE, "..", "golden", tag, "static"))
    scenes = sorted(f for f in os.listdir(g_dir) if f.endswith(".golden")) \
        if os.path.isdir(g_dir) else []
    if not scenes:
        print("[selftest] no goldens present — run init first")
        raise SystemExit(2)
    scene = scenes[0][:-7]
    run_dir = os.path.normpath(os.path.join(HERE, "..", "results", "regress",
                                            tag, "_selftest"))
    os.makedirs(run_dir, exist_ok=True)
    run_path = os.path.join(run_dir, f"{scene}.out")
    with open(os.path.join(g_dir, scene + ".golden"), "rb") as f:
        data = bytearray(f.read())
    pos = 54 + (len(data) - 54) // 2
    data[pos] ^= 0x40
    with open(run_path, "wb") as f:
        f.write(data)
    m = bmp_metrics(os.path.join(g_dir, scene + ".golden"), run_path)
    ok = m.get("changed_px", 0) == 1 and m.get("max") == 64
    print(f"[selftest] {'PASS' if ok else 'FAIL'} detector: {m}")
    raise SystemExit(0 if ok else 1)


if __name__ == "__main__":
    main()
