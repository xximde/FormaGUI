"""FormaGUI production Visual Quality Lab regression runner (P0 section 5).

Protocol:
  golden artifacts : golden/<env-tag>/<suite>/ — pinned to a machine class;
                     env-tag must change on GPU/driver/scale change.
  golden storage   : BMP goldens are stored gzip-compressed (lossless, about
                     166x smaller: 52 MB -> 0.3 MB for the 17-scene static
                     suite) so a CI golden set can live in git and travel out
                     of the rebaseline job through the job log. Legacy
                     uncompressed sets are still read (codec sniffed from the
                     gzip magic, never assumed).
  golden manifest  : golden/<env-tag>/MANIFEST.json — written by `init`, holds
                     per-scene content hashes, the encoding, and the measured
                     rasterization environment. `run` verifies the set against
                     it before comparing anything.
  pixel compare    : BMP-vs-golden, changed-px / MAE / RMSE / max-diff,
                     tolerance class per suite (default: bitexact).
  analytic layer   : raw_metrics CSV byte-compare (CPU-side glyph metrics),
                     layout_probe PROBE float-compare from stdout
                     (CPU-side layout math), dyn_* manifests FRAME-hash
                     sequence compare (temporal stability signature).
  failure report   : report.json + regress_report.md + heatmap BMP per
                     failing BMP. Goldens are never auto-updated on failure,
                     and `run` proves it by re-hashing the set afterwards.

Exit codes:
  0 all enforced scenes passed
  1 real regression (FAIL / RUN-FAIL), a damaged or incomplete manifested set,
    or — with FORMA_VQLAB_REQUIRE_GOLDENS=1 — absent goldens, an unmanifested
    set, or an environment that does not match the recorded one
  2 nothing enforced: host without goldens, or environment mismatch when the
    release gate is off (visible skip, never a silent comparison)
  3 `init` refused: the set already exists and --force was not given
    (rebaseline is always an explicit operation)

Pure stdlib (no numpy/PIL): BMP parsing in this file, so the runner works
on any host with a bare Python 3 (Windows CI + Linux CI included).

Usage:
  python tools/regress.py init  <suite> --exe <forma_vqlab> [--env-tag T]
      [--force] — capture fresh, store goldens, then re-run and compare, so
      init doubles as a run-to-run determinism check. Rebaseline entry point.
  python tools/regress.py run   <suite> --exe <forma_vqlab> [--env-tag T]
  python tools/regress.py selftest [--exe ...]      (detector sanity check)
  python tools/regress.py selfcheck            (golden codec + gate checks,
                                                no GPU and no exe needed)
"""
import argparse
import gzip
import hashlib
import io
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))  # FormaGUI repo root
FONTS = os.path.join(ROOT, "fonts")
IMG = os.path.join(ROOT, "demos", "assets", "studio_image.png")

STATIC_SCENES = {
    "raw_rects": [],
    "raw_rounded": [],
    "raw_circles": [],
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
    # live-mouse scene: local runs only, excluded from CI suites
    "widgets_hover": [],
}

DYN_SCENES = {
    "dyn_popups": [], "dyn_recycler": [], "dyn_states": [],
    "dyn_font": [], "dyn_tree": [], "dyn_resize": [],
    "dyn_move": [], "dyn_overlap": [], "dyn_screen": [],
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
VQENV_RE = re.compile(r"^VQENV (\S+) (.*)$")

GOLDEN_ROOT = os.path.normpath(os.path.join(HERE, "..", "golden"))
MANIFEST_NAME = "MANIFEST.json"
MANIFEST_SCHEMA = 1
GZIP_MAGIC = b"\x1f\x8b"
# Only the environment that can move pixels is pinned; a change here means the
# set belongs to a different tag, not that the code regressed.
ENV_KEYS = ("os", "machine", "os_release", "video_driver", "gl_vendor",
            "gl_renderer", "gl_version", "glsl_version", "content_scale",
            "ui_scale", "capture")


class GoldenError(Exception):
    """A golden file exists but cannot be trusted (damaged, truncated,
    wrong encoding) — distinct from "no golden at all"."""


def sha256_hex(data):
    return hashlib.sha256(data).hexdigest()


def golden_encode(data, compress):
    """Deterministic storage form: mtime fixed to 0 and no FNAME/FCOMMENT, so
    identical pixels always produce identical bytes."""
    return gzip.compress(data, compresslevel=9, mtime=0) if compress else data


def golden_decode_blob(blob, name):
    if not blob.startswith(GZIP_MAGIC):
        return blob
    try:
        return gzip.decompress(blob)
    except (OSError, EOFError, zlib.error, ValueError) as exc:
        raise GoldenError(f"{name}: gzip stream damaged "
                          f"({exc.__class__.__name__}: {exc})")


def golden_read(path):
    with open(path, "rb") as f:
        return golden_decode_blob(f.read(), os.path.basename(path))


def golden_is_gzip(path):
    with open(path, "rb") as f:
        return f.read(2) == GZIP_MAGIC


def golden_write(path, data, compress):
    blob = golden_encode(data, compress)
    tmp = path + ".part"
    with open(tmp, "wb") as f:
        f.write(blob)
    os.replace(tmp, path)
    return blob


def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


def manifest_path(tag):
    return os.path.join(GOLDEN_ROOT, tag, MANIFEST_NAME)


def manifest_load(tag):
    path = manifest_path(tag)
    if not os.path.exists(path):
        return None
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except (ValueError, OSError) as exc:
        raise GoldenError(f"{MANIFEST_NAME}: unreadable ({exc.__class__.__name__}: {exc})")
    if not isinstance(data, dict) or data.get("schema") != MANIFEST_SCHEMA:
        raise GoldenError(f"{MANIFEST_NAME}: unsupported schema "
                          f"{data.get('schema') if isinstance(data, dict) else '?'!r}")
    return data


def manifest_empty(data):
    return not (data or {}).get("suites")


def manifest_new(tag):
    return {"schema": MANIFEST_SCHEMA, "env_tag": tag, "env": {},
            "codec": {"bmp": "gzip(deflate, mtime=0, no FNAME)"}, "suites": {}}


def manifest_record(man, tag_dir, suite, kind, scene, path, data):
    """Store one golden and record both the semantic (uncompressed) and the
    transfer (stored bytes) digest of it."""
    compress = kind == "bmp"
    blob = golden_write(path, data, compress)
    rel = os.path.relpath(path, tag_dir).replace(os.sep, "/")
    man.setdefault("suites", {}).setdefault(suite, {"kind": kind, "scenes": {}})
    man["suites"][suite]["scenes"][scene] = {
        "file": rel,
        "encoding": "gzip-bmp" if compress else "raw",
        "raw_bytes": len(data),
        "raw_sha256": sha256_hex(data),
        "file_bytes": len(blob),
        "file_sha256": sha256_hex(blob),
    }


def manifest_save(tag, man):
    os.makedirs(os.path.join(GOLDEN_ROOT, tag), exist_ok=True)
    ordered = {"schema": MANIFEST_SCHEMA, "env_tag": tag,
               "codec": man.get("codec", {}), "env": man.get("env", {}),
               "suites": man.get("suites", {})}
    body = json.dumps(ordered, indent=1, sort_keys=True)
    with open(manifest_path(tag), "w", encoding="utf-8", newline="\n") as f:
        f.write(body + "\n")


def manifest_check(man, tag_dir):
    """Every recorded file must be present, byte-identical, decodable and
    decodable to the recorded content. Returns a list of problems."""
    problems = []
    for suite in sorted(man.get("suites", {})):
        entry = man["suites"][suite]
        for scene in sorted(entry.get("scenes", {})):
            rec = entry["scenes"][scene]
            path = os.path.join(tag_dir, *rec["file"].split("/"))
            if not os.path.exists(path):
                problems.append(f"{rec['file']}: MISSING (listed in manifest, "
                                f"absent on disk)")
                continue
            blob = read_bytes(path)
            if len(blob) != rec["file_bytes"]:
                problems.append(f"{rec['file']}: INCOMPLETE "
                                f"({len(blob)} bytes stored, {rec['file_bytes']} expected)")
                continue
            if sha256_hex(blob) != rec["file_sha256"]:
                problems.append(f"{rec['file']}: CORRUPT (stored bytes differ "
                                f"from manifest)")
                continue
            if rec["encoding"] == "gzip-bmp" and not blob.startswith(GZIP_MAGIC):
                problems.append(f"{rec['file']}: CORRUPT (manifest says gzip, "
                                f"file is not a gzip stream)")
                continue
            try:
                data = golden_decode_blob(blob, rec["file"])
            except GoldenError as exc:
                problems.append(str(exc))
                continue
            if sha256_hex(data) != rec["raw_sha256"]:
                problems.append(f"{rec['file']}: CORRUPT (decoded content "
                                f"differs from manifest)")
                continue
            if entry["kind"] == "bmp" and bmp_parse(data) is None:
                problems.append(f"{rec['file']}: CORRUPT (decoded bytes are "
                                f"not a parsable 32bpp BMP)")
    return problems


def manifest_strays(man, tag_dir):
    """Golden files on disk that the manifest never recorded: a half-deleted or
    hand-edited set must not pass as complete."""
    listed = {rec["file"] for suite in man.get("suites", {})
              for rec in man["suites"][suite].get("scenes", {}).values()}
    found = []
    for suite in os.listdir(tag_dir) if os.path.isdir(tag_dir) else []:
        sdir = os.path.join(tag_dir, suite)
        if not os.path.isdir(sdir):
            continue
        for name in sorted(os.listdir(sdir)):
            if not name.endswith(".golden"):
                continue
            rel = f"{suite}/{name}"
            if rel not in listed:
                found.append(rel)
    return found


def env_fingerprint(exe):
    fp = {}
    try:
        p = subprocess.run([exe, "--scene", "info", "--font-dir", FONTS],
                           capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=300)
    except (OSError, subprocess.TimeoutExpired) as exc:
        return None, f"environment probe failed: {exc.__class__.__name__}: {exc}"
    for line in (p.stdout or "").splitlines():
        m = VQENV_RE.match(line)
        if m:
            fp[m.group(1)] = m.group(2).strip()
    if p.returncode != 0 or not fp:
        return None, (f"environment probe produced no VQENV lines "
                      f"(exit {p.returncode})")
    fp["machine"] = platform.machine()
    osr = "/etc/os-release"
    if os.path.exists(osr):
        with open(osr, encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("PRETTY_NAME="):
                    fp["os_release"] = line.split("=", 1)[1].strip().strip('"')
                    break
    return {k: fp[k] for k in ENV_KEYS if k in fp}, ""


def env_compare(recorded, current):
    """Only keys measurable on both sides are compared: a probe that cannot
    report a key says nothing about drift."""
    if not recorded:
        return ["no environment recorded in the manifest"]
    if not current:
        return ["environment not measurable in this run"]
    diffs = [f"{k}: golden {recorded[k]!r} vs run {current[k]!r}"
             for k in sorted(recorded)
             if k in current and recorded[k] != current[k]]
    silent = [f"{k} not measurable at run time" for k in sorted(recorded)
              if k not in current]
    return diffs + silent


def set_digests(tag_dir):
    out = {}
    for root, _dirs, files in os.walk(tag_dir):
        for name in files:
            path = os.path.join(root, name)
            out[os.path.relpath(path, tag_dir).replace(os.sep, "/")] = \
                sha256_hex(read_bytes(path))
    return out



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


def bmp_parse(data):
    """Returns (w, h, pixels as bytearray of top-down BGRA) or None."""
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


def bmp_read(path):
    return bmp_parse(read_bytes(path))


def bmp_metrics(a_bytes, b_bytes):
    a = bmp_parse(a_bytes)
    b = bmp_parse(b_bytes)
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


def heatmap(a_bytes, b_bytes, out_path):
    a = bmp_parse(a_bytes)
    b = bmp_parse(b_bytes)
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


def parse_manifest_text(text):
    seq = []
    for line in text.splitlines():
        m = FRAME_RE.match(line)
        if m:
            seq.append((m.group(1), m.group(2)))
    return seq


def parse_manifest(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return parse_manifest_text(f.read())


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
    try:
        gold = golden_read(g_path)
    except GoldenError as exc:
        entry["verdict"] = "CORRUPT"
        entry["note"] = str(exc)
        return
    entry["golden_encoding"] = "gzip" if golden_is_gzip(g_path) else "raw"

    if kind == "bmp":
        m = bmp_metrics(gold, read_bytes(run_path))
        entry["metrics"] = m
        if "error" in m:
            entry["verdict"] = "FAIL"
            entry["note"] = m["error"]
        elif cfg["tol"] == "bitexact" and m["changed_px"] == 0:
            entry["verdict"] = "PASS"
        else:
            entry["verdict"] = "FAIL"
            if m.get("changed_px", 0) > 0:
                entry["heatmap"] = os.path.join(run_dir,
                                                f"{scene}_heatmap.bmp")
                heatmap(gold, read_bytes(run_path), entry["heatmap"])
    elif kind == "csv":
        r = read_bytes(run_path)
        entry["verdict"] = "PASS" if gold == r else "FAIL"
        if gold != r:
            entry["note"] = f"csv bytes differ ({len(gold)} vs {len(r)})"
    elif kind == "manifest-hash":
        gs = parse_manifest_text(gold.decode("utf-8", errors="replace"))
        rs = parse_manifest(run_path)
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
        gp = parse_probes_text(gold.decode("utf-8", errors="replace"))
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
        gp = parse_props_text(gold.decode("utf-8", errors="replace"))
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


def gold_bytes_are_gzip(path):
    with open(path, "rb") as f:
        return f.read(2) == GZIP_MAGIC



def gold_bytes_are_gzip(path):
    return golden_is_gzip(path)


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
    # TEST-05 (аудит 2026-12-03): CI выбирает golden-сет явной переменной
    # (ci-llvmpipe), не трогая машинно-локальный env-tag.txt.
    if args.env_tag:
        return args.env_tag
    from_env = os.environ.get("FORMA_VQLAB_ENV_TAG")
    if from_env:
        return from_env.strip()
    tagfile = os.path.join(HERE, "env-tag.txt")
    if os.path.exists(tagfile):
        with open(tagfile) as f:
            return f.read().strip()
    return "default"


def init_refused(tag, suite, force):
    """Rebaseline is explicit: an existing set is never replaced silently."""
    if force:
        return None
    tag_dir = os.path.join(GOLDEN_ROOT, tag)
    sdir = os.path.join(tag_dir, suite)
    have = [f for f in sorted(os.listdir(sdir)) if f.endswith(".golden")] \
        if os.path.isdir(sdir) else []
    if have:
        return (f"{len(have)} golden file(s) already exist for suite={suite} "
                f"in {sdir}; pass --force to replace them")
    try:
        man = manifest_load(tag) or {}
    except GoldenError:
        return None
    if suite in man.get("suites", {}):
        return (f"suite={suite} is recorded in {MANIFEST_NAME}; "
                f"pass --force to re-record it")
    return None


def do_init(args, suite, golden_dir, run_dir, tag, scenes, man, fp):
    """Capture fresh, promote artifacts to goldens, then re-run and compare:
    second run passing = run-to-run determinism proof."""
    cfg = SUITES[suite]
    kind = cfg["kind"]
    exe = suite_exe(args, suite)
    tag_dir = os.path.dirname(golden_dir)
    stdouts = {}
    for scene, extra in scenes.items():
        _, _, stdout = run_scene(exe, scene,
                                 run_artifact_path(scene, kind, run_dir),
                                 extra, require_out=(kind in ("bmp", "csv", "manifest")))
        stdouts[scene] = stdout
    man["suites"].pop(suite, None)
    written, skipped = 0, []
    for scene in scenes:
        g_path = os.path.join(golden_dir, scene + ".golden")
        if kind in ("probe", "props"):
            prefix = "PROBE" if kind == "probe" else "PROP"
            data = "\n".join(l for l in stdouts[scene].splitlines()
                             if l.startswith(prefix)).encode()
        else:
            src = run_artifact_path(scene, kind, run_dir)
            data = read_bytes(src) if os.path.exists(src) else b""
        if not data:
            skipped.append(scene)
            continue
        manifest_record(man, tag_dir, suite, kind, scene, g_path, data)
        written += 1
    man["env"] = fp
    manifest_save(tag, man)
    if skipped:
        print(f"[regress] WARNING init {suite}: {len(skipped)} scene(s) produced "
              f"no artifact, golden set incomplete: "
              f"{', '.join(sorted(skipped))}", flush=True)
    print(f"[regress] init {suite}: {written} golden(s) recorded "
          f"(bmp storage: gzip, deterministic)", flush=True)
    report = {"action": "init", "suite": suite, "env_tag": tag,
              "exe": args.exe, "suites": {}}
    compare_suite(args, suite, golden_dir, run_dir, report, scenes)
    return report



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=["init", "run", "selftest", "selfcheck"])
    ap.add_argument("suite", nargs="?", default="static",
                    choices=list(SUITES))
    ap.add_argument("--exe")
    ap.add_argument("--env-tag")
    ap.add_argument("--scenes", help="comma subset")
    ap.add_argument("--force", action="store_true",
                    help="init only: replace an already recorded golden set")
    args = ap.parse_args()

    if args.action == "selfcheck":
        selfcheck()
        return
    if not args.exe:
        ap.error("--exe is required for init/run/selftest")
    if args.action == "selftest":
        selftest(args)
        return

    tag = env_tag(args)
    suite = args.suite
    scenes = SUITES[suite]["scenes"]
    if args.scenes:
        keep = set(args.scenes.split(","))
        scenes = {k: v for k, v in scenes.items() if k in keep}
    tag_dir = os.path.join(GOLDEN_ROOT, tag)
    golden_dir = os.path.normpath(os.path.join(tag_dir, suite))
    run_dir = os.path.normpath(os.path.join(HERE, "..", "results", "regress",
                                            tag, suite))
    os.makedirs(run_dir, exist_ok=True)
    require = os.environ.get("FORMA_VQLAB_REQUIRE_GOLDENS") == "1"

    try:
        man = manifest_load(tag)
    except GoldenError as exc:
        print(f"[regress] ERROR: {exc}", flush=True)
        raise SystemExit(1)

    fp, probe_err = env_fingerprint(args.exe)
    if args.action == "init":
        refusal = init_refused(tag, suite, args.force)
        if refusal:
            print(f"[regress] REFUSED init {suite} [{tag}]: {refusal}", flush=True)
            raise SystemExit(3)
        if fp is None:
            print(f"[regress] ERROR init {suite} [{tag}]: {probe_err} -- a set "
                  f"without a measured environment cannot be gated later",
                  flush=True)
            raise SystemExit(1)
        os.makedirs(golden_dir, exist_ok=True)
    else:
        if man is None:
            # Legacy machine-local sets (win-*) carry no manifest and stay
            # readable; the release gate refuses them because neither set
            # integrity nor environment is provable.
            if require:
                print(f"[regress] ERROR: tag={tag} carries no {MANIFEST_NAME}: "
                      f"set integrity and environment unverifiable, "
                      f"FORMA_VQLAB_REQUIRE_GOLDENS=1", flush=True)
                raise SystemExit(1)
        else:
            problems = manifest_check(man, tag_dir)
            problems += [f"{s}: STRAY (not listed in {MANIFEST_NAME})"
                         for s in manifest_strays(man, tag_dir)]
            if problems:
                for p in problems:
                    print(f"[regress] ERROR golden set: {p}", flush=True)
                print(f"[regress] ERROR: the {tag} set is damaged or "
                      f"incomplete -- restore it from the seeded commit; "
                      f"re-init from a suspect build is never a fix", flush=True)
                raise SystemExit(1)
            drift = env_compare(man.get("env") or {}, fp)
            if probe_err or drift:
                for d in ([probe_err] if probe_err else []) + drift:
                    print(f"[regress] env: {d}", flush=True)
                detail = probe_err if probe_err else \
                    f"{len(drift)} environment key(s) differ"
                if require:
                    print(f"[regress] ERROR: environment drift for tag={tag} "
                          f"({detail}) -- the golden set belongs to another "
                          f"rasterizer, FORMA_VQLAB_REQUIRE_GOLDENS=1", flush=True)
                    raise SystemExit(1)
                print(f"[regress] SKIP {suite} [{tag}]: {detail} -- pixels are "
                      f"not comparable outside the captured environment",
                      flush=True)
                raise SystemExit(2)

    # `run` must be proven read-only against the golden set.
    before = set_digests(tag_dir) if args.action == "run" and os.path.isdir(tag_dir) else None

    t0 = time.time()
    if args.action == "init":
        report = do_init(args, suite, golden_dir, run_dir, tag, scenes,
                         man or manifest_new(tag), fp)
    else:
        report = {"action": "run", "suite": suite, "env_tag": tag,
                  "exe": args.exe, "suites": {}}
        compare_suite(args, suite, golden_dir, run_dir, report, scenes)
    report["elapsed_s"] = round(time.time() - t0, 1)

    entries = report["suites"][suite]
    n_pass = sum(1 for e in entries if e["verdict"] == "PASS")
    n_skip = sum(1 for e in entries if e["verdict"] == "NO-GOLDEN")
    n_corrupt = sum(1 for e in entries if e["verdict"] == "CORRUPT")
    n_all = len(entries)
    report["summary"] = f"{n_pass}/{n_all} PASS"
    if n_skip:
        report["summary"] += f" ({n_skip} NO-GOLDEN)"
    if n_corrupt:
        report["summary"] += f" ({n_corrupt} CORRUPT)"
    report["manifest"] = bool(man)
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

    if before is not None:
        after = set_digests(tag_dir)
        touched = sorted(k for k in set(before) | set(after)
                         if before.get(k) != after.get(k))
        if touched:
            print(f"[regress] ERROR: run wrote into the golden set: "
                  f"{', '.join(touched)}", flush=True)
            raise SystemExit(1)

    # exit code: 1 if any real FAIL / RUN-FAIL / CORRUPT; 2 if nothing was
    # enforced (every entry NO-GOLDEN — host without goldens); 0 otherwise.
    # TEST-05 (аудит 2026-12-03): в CI (FORMA_VQLAB_REQUIRE_GOLDENS=1)
    # отсутствие эталонов — не «skipped», а падение: пиксельный слой без
    # золотых сетов не верифицирован, и «зелёный» прогон с enforced==0
    # маскирует нулевое визуальное покрытие. Частичный NO-GOLDEN под этим
    # флагом тоже ошибка — сет обязан быть полным.
    bad = sum(1 for e in entries
              if e["verdict"] in ("FAIL", "RUN-FAIL", "CORRUPT"))
    enforced = sum(1 for e in entries if e["verdict"] != "NO-GOLDEN")
    if bad:
        for e in entries:
            if e["verdict"] == "CORRUPT":
                print(f"[regress] CORRUPT {suite}/{e['scene']}: {e['note']}",
                      flush=True)
        raise SystemExit(1)
    if require and args.action == "run" and (enforced == 0 or n_skip):
        print(f"[regress] ERROR: goldens absent/incomplete for suite={suite} "
              f"tag={tag} ({n_skip}/{n_all} NO-GOLDEN) - pixel layer unverified, "
              f"FORMA_VQLAB_REQUIRE_GOLDENS=1", flush=True)
        raise SystemExit(1)
    if enforced == 0:
        raise SystemExit(2)
    raise SystemExit(0)


def selftest(args):
    """Detector sanity: flip one pixel of a golden copy, expect changed_px=1."""
    tag = env_tag(args)
    g_dir = os.path.normpath(os.path.join(GOLDEN_ROOT, tag, "static"))
    scenes = sorted(f for f in os.listdir(g_dir) if f.endswith(".golden")) \
        if os.path.isdir(g_dir) else []
    if not scenes:
        print("[selftest] no goldens present — run init first")
        raise SystemExit(2)
    scene = scenes[0][:-7]
    g_path = os.path.join(g_dir, scene + ".golden")
    run_dir = os.path.normpath(os.path.join(HERE, "..", "results", "regress",
                                            tag, "_selftest"))
    os.makedirs(run_dir, exist_ok=True)
    try:
        gold = golden_read(g_path)
    except GoldenError as exc:
        print(f"[selftest] FAIL: {exc}")
        raise SystemExit(1)
    data = bytearray(gold)
    pos = 54 + (len(data) - 54) // 2
    data[pos] ^= 0x40
    run_path = os.path.join(run_dir, f"{scene}.out")
    with open(run_path, "wb") as f:
        f.write(data)
    m = bmp_metrics(gold, bytes(data))
    ok = m.get("changed_px", 0) == 1 and m.get("max") == 64
    enc = "gzip" if golden_is_gzip(g_path) else "raw"
    print(f"[selftest] {'PASS' if ok else 'FAIL'} detector "
          f"[{scene}.golden, encoding={enc}]: {m}")
    raise SystemExit(0 if ok else 1)



def _test_bmp(w, h, seed=0):
    """32bpp bottom-up BMP in the exact layout capture.c writes."""
    row = w * 4
    pix = bytearray(row * h)
    for y in range(h):
        for x in range(w):
            i = y * row + x * 4
            pix[i] = (x * 7 + y * 13 + seed) & 0xFF
            pix[i + 1] = (x * 3 + y * 5 + seed * 2) & 0xFF
            pix[i + 2] = (x + y * 11 + seed * 3) & 0xFF
            pix[i + 3] = 255
    body = struct.pack("<IHHI", 54 + len(pix), 0, 0, 54)
    body += struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0, len(pix), 0, 0, 0, 0)
    return b"BM" + body + pix


def selfcheck():
    """Golden codec, manifest and gate self-verification: no GPU, no exe.

    Registered as a CTest case so a damaged codec, a silent env gate or a
    hostile archive can never pass unnoticed in CI."""
    results = []

    def check(name, ok, detail=""):
        results.append((name, bool(ok), detail))

    sys.path.insert(0, HERE)
    import golden_import as gi
    original_root = globals()["GOLDEN_ROOT"]
    tmp = tempfile.mkdtemp(prefix="vqlab-selfcheck-")
    try:
        globals()["GOLDEN_ROOT"] = os.path.join(tmp, "golden")
        tag = "selfcheck-tag"
        tag_dir = os.path.join(GOLDEN_ROOT, tag)
        sdir = os.path.join(tag_dir, "static")
        os.makedirs(sdir)
        bmp = _test_bmp(6, 4)
        g_path = os.path.join(sdir, "t_golden.golden")

        blob = golden_encode(bmp, True)
        check("gzip round-trip is lossless",
              golden_decode_blob(blob, "x") == bmp)
        check("gzip output is byte-deterministic", blob == golden_encode(bmp, True))
        check("gzip header pins mtime to 0", blob[4:8] == b"\x00\x00\x00\x00",
              f"mtime field {blob[4:8]!r}")
        check("gzip header carries no name/comment/extra",
              blob[3] & 0x38 == 0, f"FLG={blob[3]:#04x}")
        check("compressed golden is smaller than the BMP",
              len(blob) < len(bmp), f"{len(blob)} vs {len(bmp)}")
        check("legacy uncompressed golden passes through",
              golden_decode_blob(bmp, "x") == bmp)

        try:
            golden_decode_blob(blob[:len(blob) // 2], "cut.golden")
            damaged = False
            detail = "no error raised"
        except GoldenError as exc:
            damaged = True
            detail = str(exc)[:60]
        check("truncated gzip stream reported as damaged", damaged, detail)

        m = manifest_new(tag)
        m["env"] = {"gl_renderer": "llvmpipe (LLVM 19.1.6, 256 bits)",
                    "gl_version": "4.5 (Core Profile) Mesa 25.0.7-2+deb13u1"}
        manifest_record(m, tag_dir, "static", "bmp", "t_golden", g_path, bmp)
        manifest_save(tag, m)
        reloaded = manifest_load(tag)
        check("manifest survives save/load", reloaded == m)
        check("manifest records gzip encoding",
              reloaded["suites"]["static"]["scenes"]["t_golden"]["encoding"]
              == "gzip-bmp")
        check("stored golden is a gzip stream", golden_is_gzip(g_path))
        check("intact set reports no problems", manifest_check(reloaded, tag_dir) == [],
              "; ".join(manifest_check(reloaded, tag_dir)))
        check("metrics identical through the gzip codec",
              bmp_metrics(golden_read(g_path), bmp) == bmp_metrics(bmp, bmp))
        flipped = bytearray(bmp)
        flipped[54 + 8] ^= 0x40
        mm = bmp_metrics(golden_read(g_path), bytes(flipped))
        check("one flipped pixel reads as changed_px=1",
              mm.get("changed_px") == 1 and mm.get("max") == 64, str(mm))

        keep = read_bytes(g_path)
        os.remove(g_path)
        p = manifest_check(reloaded, tag_dir)
        check("absent recorded file reported as MISSING",
              any("MISSING" in x for x in p), "; ".join(p))
        with open(g_path, "wb") as f:
            f.write(keep[:len(keep) // 2])
        p = manifest_check(reloaded, tag_dir)
        check("short file reported as INCOMPLETE",
              any("INCOMPLETE" in x for x in p), "; ".join(p))
        rec_len = reloaded["suites"]["static"]["scenes"]["t_golden"]["file_bytes"]
        rot = bytearray(keep)
        rot[len(rot) // 2] ^= 0x01
        with open(g_path, "wb") as f:
            f.write(bytes(rot))
        p = manifest_check(reloaded, tag_dir)
        check("same-length altered file reported as CORRUPT",
              any("CORRUPT" in x for x in p), "; ".join(p))
        plain = b"p" * rec_len
        with open(g_path, "wb") as f:
            f.write(plain)
        man3 = json.loads(json.dumps(reloaded))
        r3 = man3["suites"]["static"]["scenes"]["t_golden"]
        r3.update({"file_bytes": len(plain), "file_sha256": sha256_hex(plain)})
        p = manifest_check(man3, tag_dir)
        check("non-gzip file under a gzip manifest reported",
              any("not a gzip stream" in x for x in p), "; ".join(p))
        manifest_record(reloaded, tag_dir, "static", "bmp", "t_golden", g_path, bmp)
        manifest_save(tag, reloaded)
        fresh = manifest_load(tag)
        with open(os.path.join(sdir, "t_notbmp.golden"), "wb") as f:
            f.write(golden_encode(b"junkjunkjunkjunk", True))
        rec_notbmp = {"file": "static/t_notbmp.golden", "encoding": "gzip-bmp",
                      "raw_bytes": 16, "raw_sha256": sha256_hex(b"junk" * 4),
                      "file_bytes": os.path.getsize(os.path.join(sdir, "t_notbmp.golden")),
                      "file_sha256": sha256_hex(read_bytes(os.path.join(sdir, "t_notbmp.golden")))}
        fresh["suites"]["static"]["scenes"]["t_notbmp"] = rec_notbmp
        p = manifest_check(fresh, tag_dir)
        check("non-BMP payload rejected by the manifest",
              any("parsable" in x for x in p), "; ".join(p))
        os.remove(os.path.join(sdir, "t_notbmp.golden"))
        fresh = manifest_load(tag)
        with open(os.path.join(sdir, "t_extra.golden"), "wb") as f:
            f.write(b"x")
        check("unlisted golden file reported as STRAY",
              "static/t_extra.golden" in manifest_strays(fresh, tag_dir),
              str(manifest_strays(fresh, tag_dir)))
        os.remove(os.path.join(sdir, "t_extra.golden"))
        # raw-vs-decoded digest split: a re-compressed file with different
        # bytes but the same pixels must not read as corrupt
        manifest_record(fresh, tag_dir, "static", "bmp", "t_golden", g_path, bmp)
        with open(g_path, "wb") as f:
            f.write(gzip.compress(bmp, compresslevel=1, mtime=0))
        man2 = manifest_load(tag)
        rec = man2["suites"]["static"]["scenes"]["t_golden"]
        blob_alt = read_bytes(g_path)
        rec.update({"file_bytes": len(blob_alt),
                    "file_sha256": sha256_hex(blob_alt)})
        check("re-compressed identical pixels still pass the manifest",
              manifest_check(man2, tag_dir) == [],
              "; ".join(manifest_check(man2, tag_dir)))
        rec["raw_sha256"] = "0" * 64
        p = manifest_check(man2, tag_dir)
        check("decoded content hash mismatch reported",
              any("decoded content" in x for x in p), "; ".join(p))

        env = {"gl_renderer": "llvmpipe A", "gl_version": "4.5 Mesa 25.0.7"}
        check("identical environment reports no drift",
              env_compare(env, dict(env)) == [])
        drift = env_compare(env, {**env, "gl_renderer": "llvmpipe B"})
        check("rasterizer change detected as drift",
              len(drift) == 1 and "gl_renderer" in drift[0], str(drift))
        check("unmeasurable key reported, not ignored",
              any("not measurable" in x for x in env_compare(env, {"gl_version":
                  env["gl_version"]})), str(env_compare(env, {"gl_version": "4.5 Mesa 25.0.7"})))
        check("missing recorded environment reported",
              bool(env_compare({}, env)))
        check("missing current environment reported",
              bool(env_compare(env, {})))

        before = set_digests(tag_dir)
        with open(os.path.join(sdir, "t_golden.golden"), "ab") as f:
            f.write(b"\x00")
        changed = [k for k, v in set_digests(tag_dir).items()
                   if before.get(k) != v]
        check("write into the set is detectable",
              changed == ["static/t_golden.golden"], str(changed))
        with open(os.path.join(sdir, "t_golden.golden"), "wb") as f:
            f.write(keep)

        check("init refuses to replace an existing set",
              init_refused(tag, "static", False) is not None)
        check("init proceeds when told to force",
              init_refused(tag, "static", True) is None)
        check("init proceeds on an empty suite",
              init_refused(tag, "temporal", False) is None)

        src = os.path.join(tmp, "set")
        os.makedirs(os.path.join(src, "static"))
        with open(os.path.join(src, "static", "a.golden"), "wb") as f:
            f.write(blob)
        with open(os.path.join(src, "MANIFEST.json"), "w") as f:
            f.write("{}\n")
        arc = gi.pack_bytes(src)
        check("archive pack is deterministic", arc == gi.pack_bytes(src))
        out = io.StringIO()
        gi.emit_block(arc, out=out, part_bytes=64)
        log = "job noise\n" + out.getvalue() + "trailing noise\n"
        got, meta = gi.decode_log(log)
        check("log round-trip rebuilds the archive byte-for-byte", got == arc,
              f"{meta['parts']} parts")
        lines = log.splitlines()
        idx = [i for i, l in enumerate(lines) if l.startswith("VQGPART")]
        check("block is emitted in several parts", len(idx) >= 3,
              f"{len(idx)} parts")
        # Регресс 2026-12-07 (найден на реальном сете, а не на синтетике):
        # base64-данные могут начинаться с "VQ" — строка не должна
        # отбрасываться как служебный маркер.
        probe = b"\x55\x00" + b"golden payload filler" * 400
        pbuf = io.StringIO()
        gi.emit_block(probe, out=pbuf, part_bytes=gi.B64_LINE)
        pblob, pmeta = gi.decode_log(pbuf.getvalue())
        check("base64 data line starting with VQ survives the round trip",
              pblob == probe and pmeta["parts"] > 1, f"{pmeta['parts']} parts")
        truncated = "\n".join(lines[:idx[1] + 1])
        try:
            gi.decode_log(truncated)
            check("truncated transfer rejected", False, "no error raised")
        except gi.ImportError_ as exc:
            check("truncated transfer rejected", True, str(exc)[:70])
        lost = "\n".join(lines[:idx[1]] + lines[idx[2]:])
        try:
            gi.decode_log(lost)
            check("lost middle part rejected", False, "no error raised")
        except gi.ImportError_ as exc:
            check("lost middle part rejected", True, str(exc)[:70])
        part1 = "\n".join(lines[idx[0]:idx[1]])
        dup = log.replace("===== END VQLAB-GOLDEN-ARCHIVE =====",
                          part1 + "\n===== END VQLAB-GOLDEN-ARCHIVE =====")
        try:
            gi.decode_log(dup)
            check("duplicated part rejected", False, "no error raised")
        except gi.ImportError_ as exc:
            check("duplicated part rejected", True, str(exc)[:60])
        tampered = log.replace("VQLAB-GOLDEN-END " + meta["sha256"],
                               "VQLAB-GOLDEN-END " + "0" * 64)
        try:
            gi.decode_log(tampered)
            check("disagreeing digest lines rejected", False, "no error raised")
        except gi.ImportError_ as exc:
            check("disagreeing digest lines rejected", True, str(exc)[:60])
        two_blocks = log + log
        try:
            gi.decode_log(two_blocks)
            check("ambiguous multi-archive log rejected", False, "no error raised")
        except gi.ImportError_ as exc:
            check("ambiguous multi-archive log rejected", True, str(exc)[:60])

        dest = os.path.join(tmp, "out")
        names = gi.extract(arc, dest)
        check("extract writes the recorded files",
              os.path.exists(os.path.join(dest, "static", "a.golden")) and
              len(names) == 2, str(names))

        def hostile(name, kind=tarfile.REGTYPE, size=4, link=""):
            tf = io.BytesIO()
            with tarfile.open(fileobj=tf, mode="w", format=tarfile.GNU_FORMAT) as a:
                info = tarfile.TarInfo(name)
                info.size = size if kind == tarfile.REGTYPE else 0
                info.mode = 0o644
                info.type = kind
                if link:
                    info.linkname = link
                a.addfile(info, io.BytesIO(b"x" * size)
                          if kind == tarfile.REGTYPE else None)
            return gzip.compress(tf.getvalue(), mtime=0)

        for label, member, kind, link in (
                ("path traversal", "../evil.golden", tarfile.REGTYPE, ""),
                ("absolute path", "/etc/evil.golden", tarfile.REGTYPE, ""),
                ("drive-qualified", "C:/evil.golden", tarfile.REGTYPE, ""),
                ("symlink member", "static/link", tarfile.SYMTYPE, "/etc/passwd"),
                ("hardlink member", "static/hard", tarfile.LNKTYPE, "static/a.golden")):
            blob_h = hostile(member, kind, 4, link)
            try:
                gi.list_members(blob_h)
                check(f"{label} rejected", False, "member accepted")
            except gi.ImportError_ as exc:
                check(f"{label} rejected", True, str(exc)[:60])
        cap = gi.MAX_MEMBER_BYTES
        gi.MAX_MEMBER_BYTES = 8
        try:
            try:
                gi.list_members(hostile("static/big.golden", tarfile.REGTYPE, 12))
                check("oversized member rejected", False, "member accepted")
            except gi.ImportError_ as exc:
                check("oversized member rejected", True, str(exc)[:60])
        finally:
            gi.MAX_MEMBER_BYTES = cap
        try:
            gi.extract(arc, dest)
            check("existing set is not overwritten silently", False,
                  "extract proceeded")
        except gi.ImportError_ as exc:
            check("existing set is not overwritten silently", True,
                  str(exc)[:60])
    finally:
        globals()["GOLDEN_ROOT"] = original_root
        shutil.rmtree(tmp, ignore_errors=True)

    failed = [r for r in results if not r[1]]
    for name, ok, detail in results:
        print(f"[selfcheck] {'PASS' if ok else 'FAIL'} {name}"
              + (f" -- {detail}" if not ok and detail else ""))
    print(f"[selfcheck] {len(results) - len(failed)}/{len(results)} checks pass")
    raise SystemExit(1 if failed else 0)


if __name__ == "__main__":
    main()
