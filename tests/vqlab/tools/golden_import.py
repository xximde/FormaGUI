"""Recover a VQLab golden set from a CI job log (TEST-05 seeding, 2026-12-07).

The rebaseline job runs in a container with no publish credentials, so it
emits the golden set into its own log: a deterministic tar.gz (BMP goldens are
already gzip-stored, so the whole five-suite set is a few hundred KB), printed
base64-chunked with the archive digest repeated in three independent places.

This tool rebuilds the archive from the log, proves the transfer was complete
and unmodified, and unpacks it into tests/vqlab/golden/<tag> without ever
following a path, a link or a device node out of the target directory.

Usage:
  python tools/golden_import.py pack <dir> [--out FILE] [--emit]
      deterministic tar.gz of <dir>; --emit writes the log block to stdout
  python tools/golden_import.py verify --archive FILE [--expect-sha256 H]
  python tools/golden_import.py import --log FILE [--tag T] [--dest DIR]
      [--expect-sha256 H] [--force]
Pure stdlib; no third-party dependency.
"""
import argparse
import base64
import gzip
import hashlib
import io
import json
import os
import re
import sys
import tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
GOLDEN_ROOT = os.path.normpath(os.path.join(HERE, "..", "golden"))

MARK_BEGIN = "BEGIN VQLAB-GOLDEN-ARCHIVE"
MARK_END = "END VQLAB-GOLDEN-ARCHIVE"
META_RE = re.compile(r"^VQGMETA sha256=([0-9a-f]{64}) bytes=(\d+) parts=(\d+) "
                     r"algo=sha256 encoding=base64/tar\.gz$")
PART_RE = re.compile(r"^VQGPART (\d+)/(\d+) sha256=([0-9a-f]{64})$")
SHA_RE = re.compile(r"^VQLAB-GOLDEN-SHA256 ([0-9a-f]{64})$")
BYTES_RE = re.compile(r"^VQLAB-GOLDEN-BYTES (\d+)$")
PARTS_RE = re.compile(r"^VQLAB-GOLDEN-PARTS (\d+)$")
END_RE = re.compile(r"^VQLAB-GOLDEN-END ([0-9a-f]{64}) (\d+) (\d+)$")

MAX_ARCHIVE_BYTES = 64 << 20
MAX_MEMBER_BYTES = 32 << 20
MAX_TOTAL_BYTES = 64 << 20
B64_LINE = 100
PART_LINES = 700


class ImportError_(Exception):
    """Transfer or archive problem: incomplete log, wrong digest, hostile or
    oversized member. Never partially applies."""


def sha256_hex(data):
    return hashlib.sha256(data).hexdigest()


def _tar_info(name, size, mode, kind):
    info = tarfile.TarInfo(name)
    info.size = size
    info.mode = mode
    info.mtime = 0
    info.uid = 0
    info.gid = 0
    info.uname = ""
    info.gname = ""
    info.type = kind
    return info


def pack_bytes(src_dir):
    """Deterministic tar.gz of src_dir with members relative to it: sorted,
    zeroed metadata, gzip mtime 0. Same tree in, same bytes out, so the printed
    digest is reproducible and the placement is decided by the importer."""
    files, dirs = [], []
    for cur, names, fnames in os.walk(src_dir):
        rel_dir = os.path.relpath(cur, src_dir).replace(os.sep, "/")
        for name in sorted(fnames):
            rel = name if rel_dir == "." else f"{rel_dir}/{name}"
            files.append((rel, os.path.join(cur, name)))
        for name in sorted(names):
            rel = name if rel_dir == "." else f"{rel_dir}/{name}"
            dirs.append(rel)
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w", format=tarfile.GNU_FORMAT) as tf:
        for rel in sorted(dirs):
            tf.addfile(_tar_info(rel, 0, 0o755, tarfile.DIRTYPE))
        for rel, path in sorted(files):
            with open(path, "rb") as f:
                data = f.read()
            tf.addfile(_tar_info(rel, len(data), 0o644, tarfile.REGTYPE),
                       io.BytesIO(data))
    return gzip.compress(buf.getvalue(), compresslevel=9, mtime=0)


def emit_block(blob, out=None, part_bytes=PART_LINES * B64_LINE):
    """Print the archive as an ordered, per-part-hashed base64 block. The
    digest appears three times (before, in VQGMETA, after) so a log that lost
    lines or got re-encoded cannot be mistaken for a complete transfer."""
    out = out or sys.stdout
    total = len(blob)
    sha = sha256_hex(blob)
    b64 = base64.b64encode(blob).decode("ascii")
    chunks = [b64[i:i + part_bytes] for i in range(0, len(b64), part_bytes)] or [""]
    say = out.write
    say(f"VQLAB-GOLDEN-SHA256 {sha}\n")
    say(f"VQLAB-GOLDEN-BYTES {total}\n")
    say(f"VQLAB-GOLDEN-PARTS {len(chunks)}\n")
    say(f"===== {MARK_BEGIN} =====\n")
    say(f"VQGMETA sha256={sha} bytes={total} parts={len(chunks)} "
        f"algo=sha256 encoding=base64/tar.gz\n")
    for i, chunk in enumerate(chunks, 1):
        raw = base64.b64decode(chunk)
        say(f"VQGPART {i}/{len(chunks)} sha256={sha256_hex(raw)}\n")
        for j in range(0, len(chunk), B64_LINE):
            say(chunk[j:j + B64_LINE] + "\n")
    say(f"===== {MARK_END} =====\n")
    say(f"VQLAB-GOLDEN-END {sha} {total} {len(chunks)}\n")
    out.flush()


def _member_name(name):
    if name.startswith(("/", "\\")) or re.match(r"^[A-Za-z]:", name):
        raise ImportError_(f"archive member has an absolute path: {name!r}")
    parts = [p for p in name.replace("\\", "/").split("/") if p not in ("", ".")]
    if not parts or ".." in parts:
        raise ImportError_(f"archive member escapes the target: {name!r}")
    return parts


def _safe_join(dest, parts):
    path = os.path.abspath(os.path.join(dest, *parts))
    root = os.path.abspath(dest)
    if os.path.commonpath([path, root]) != root or path == root:
        raise ImportError_(f"archive member resolves outside {dest}: {parts}")
    return path


def _assert_no_symlink_components(dest, parts):
    cur = os.path.abspath(dest)
    for part in parts[:-1]:
        cur = os.path.join(cur, part)
        if os.path.islink(cur):
            raise ImportError_(f"refusing to write through a symlink: {cur}")


def list_members(blob):
    try:
        tar_bytes = gzip.decompress(blob)
    except (OSError, EOFError, ValueError) as exc:
        raise ImportError_(f"archive is not a valid gzip stream: "
                           f"{exc.__class__.__name__}: {exc}")
    out = []
    with tarfile.open(fileobj=io.BytesIO(tar_bytes), mode="r:") as tf:
        for m in tf.getmembers():
            parts = _member_name(m.name)
            if not (m.isfile() or m.isdir()):
                raise ImportError_(f"archive member is not a regular file or "
                                   f"directory: {m.name!r} "
                                   f"(type {m.type!r})")
            if m.size > MAX_MEMBER_BYTES:
                raise ImportError_(f"archive member too large: {m.name!r} "
                                   f"({m.size} bytes)")
            out.append((m, parts))
    total = sum(m.size for m, _ in out)
    if total > MAX_TOTAL_BYTES:
        raise ImportError_(f"archive unpacks to {total} bytes, above the "
                           f"{MAX_TOTAL_BYTES} byte cap")
    return out


def extract(blob, dest, force=False):
    """Unpack into dest. Regular files and directories only, no symlink or
    device traversal, capped sizes; existing files need --force."""
    members = list_members(blob)
    if not force:
        for m, parts in members:
            if m.isfile() and os.path.exists(_safe_join(dest, parts)):
                raise ImportError_(f"{_safe_join(dest, parts)} already exists "
                                   f"-- pass --force to replace the set")
    written = []
    with tarfile.open(fileobj=io.BytesIO(gzip.decompress(blob)), mode="r:") as tf:
        for m, parts in members:
            path = _safe_join(dest, parts)
            _assert_no_symlink_components(dest, parts)
            if m.isdir():
                os.makedirs(path, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(path), exist_ok=True)
            src = tf.extractfile(m)
            data = src.read() if src else b""
            if len(data) != m.size:
                raise ImportError_(f"short read for {m.name!r}: {len(data)} of "
                                   f"{m.size} bytes")
            tmp = path + ".part"
            with open(tmp, "wb") as f:
                f.write(data)
            os.replace(tmp, path)
            os.chmod(path, 0o644)
            written.append(m.name)
    return written


def decode_log(text):
    """Rebuild the archive from a job log and prove it arrived whole."""
    lines = text.splitlines()
    begins = [i for i, l in enumerate(lines) if MARK_BEGIN in l and "=====" in l]
    ends = [i for i, l in enumerate(lines) if MARK_END in l and "=====" in l]
    if not begins or not ends:
        raise ImportError_("no golden archive block in the log: the rebaseline "
                           "job did not finish emitting it")
    if len(begins) != 1 or len(ends) != 1:
        raise ImportError_(f"{len(begins)} begin / {len(ends)} end markers: "
                           f"the log holds more than one archive")
    block = lines[begins[0] + 1:ends[0]]
    if not block:
        raise ImportError_("empty archive block")
    meta = [META_RE.match(l) for l in block if META_RE.match(l)]
    if len(meta) != 1:
        raise ImportError_(f"expected exactly one VQGMETA line, got {len(meta)}")
    sha, declared_bytes, declared_parts = meta[0].group(1), int(meta[0].group(2)), \
        int(meta[0].group(3))

    def standalone(pattern):
        vals = []
        for i, l in enumerate(lines):
            if begins[0] < i < ends[0]:
                continue
            m = pattern.match(l.strip())
            if m:
                vals.append(m.group(1))
        return vals

    pre_sha = standalone(SHA_RE)
    pre_bytes = standalone(BYTES_RE)
    pre_parts = standalone(PARTS_RE)
    end_lines = [END_RE.match(l.strip()) for l in lines[ends[0] + 1:]
                 if END_RE.match(l.strip())]
    if len(pre_sha) != 1 or len(pre_bytes) != 1 or len(pre_parts) != 1:
        raise ImportError_("the standalone digest/size/part lines are missing or "
                           "duplicated -- the log is truncated")
    if len(end_lines) != 1:
        raise ImportError_("VQLAB-GOLDEN-END line missing -- the job did not "
                           "finish the transfer")
    end = end_lines[0]
    declared = {sha, pre_sha[0], end.group(1)}
    if len(declared) != 1:
        raise ImportError_(f"archive digest disagrees across log lines: "
                           f"{sorted(declared)}")
    if len({int(pre_bytes[0]), int(end.group(2))}) != 1:
        raise ImportError_("archive byte count disagrees across log lines")
    if len({int(pre_parts[0]), declared_parts, int(end.group(3))}) != 1:
        raise ImportError_("part count disagrees across log lines")
    if int(pre_bytes[0]) > MAX_ARCHIVE_BYTES:
        raise ImportError_(f"declared archive size {pre_bytes[0]} exceeds the "
                           f"{MAX_ARCHIVE_BYTES} byte cap")

    chunks, expected = {}, {}
    order, index = [], 0
    for line in block:
        m = PART_RE.match(line)
        if m:
            index += 1
            order.append(int(m.group(1)))
            expected[index] = (int(m.group(1)), int(m.group(2)), m.group(3))
            chunks[index] = []
            continue
        stripped = line.strip()
        if not stripped:
            continue
        if index == 0:
            # До первой VQGPART идут только служебные строки (VQGMETA).
            if stripped.startswith("VQGMETA "):
                continue
            raise ImportError_("base64 data before the first VQGPART marker")
        # Внутри чанка каждая строка — данные: base64-алфавит включает "VQ",
        # поэтому здесь ничего не «пропускается по префиксу», иначе потерянные
        # байты сошли бы за маркер.
        if len(stripped) > B64_LINE:
            raise ImportError_(f"part {index} line is {len(stripped)} chars, "
                               f"above the emitted {B64_LINE} - newlines merged")
        chunks[index].append(stripped)

    n_parts = declared_parts
    if order != list(range(1, n_parts + 1)):
        raise ImportError_(f"parts are out of order or duplicated: {order} "
                           f"(expected 1..{n_parts})")
    blob = b""
    for i in range(1, n_parts + 1):
        _, _, part_sha = expected[i]
        joined = "".join(chunks[i])
        try:
            raw = base64.b64decode(joined, validate=True)
        except Exception as exc:
            raise ImportError_(f"part {i}/{n_parts} is not valid base64: {exc}")
        if sha256_hex(raw) != part_sha:
            raise ImportError_(f"part {i}/{n_parts} failed its own sha256 -- "
                               f"log lines were lost or altered")
        blob += raw
    if len(blob) != int(pre_bytes[0]):
        raise ImportError_(f"decoded {len(blob)} bytes, log declares "
                           f"{pre_bytes[0]} -- transfer incomplete")
    if sha256_hex(blob) != sha:
        raise ImportError_(f"archive sha256 {sha256_hex(blob)} != declared {sha}")
    return blob, {"sha256": sha, "bytes": len(blob), "parts": n_parts}


def load_manifest(dest):
    path = os.path.join(dest, "MANIFEST.json")
    if not os.path.exists(path):
        raise ImportError_(f"{path} is missing: the archive carries no golden "
                           f"manifest, so the set cannot be gated")
    with open(path, encoding="utf-8") as f:
        man = json.load(f)
    if not isinstance(man, dict) or man.get("schema") != 1:
        raise ImportError_(f"{path}: unsupported manifest schema "
                           f"{man.get('schema') if isinstance(man, dict) else '?'!r}")
    return man


def verify_extracted(dest):
    """Post-extraction cross-check: every recorded file matches its digest,
    and no recorded file is absent."""
    man = load_manifest(dest)
    problems = []
    for suite in sorted(man.get("suites", {})):
        for scene in sorted(man["suites"][suite].get("scenes", {})):
            rec = man["suites"][suite]["scenes"][scene]
            path = os.path.join(dest, *rec["file"].split("/"))
            if not os.path.exists(path):
                problems.append(f"{rec['file']}: MISSING after extraction")
                continue
            blob = open(path, "rb").read()
            if sha256_hex(blob) != rec["file_sha256"]:
                problems.append(f"{rec['file']}: digest differs from manifest")
    return problems


def cmd_pack(args):
    src = os.path.abspath(args.dir)
    if not os.path.isdir(src):
        raise SystemExit(f"not a directory: {src}")
    blob = pack_bytes(src)
    sha = sha256_hex(blob)
    if args.out:
        with open(args.out, "wb") as f:
            f.write(blob)
        print(f"packed {src} -> {args.out} ({len(blob)} bytes, sha256 {sha})")
    if args.emit:
        emit_block(blob)
    elif not args.out:
        emit_block(blob)
    return 0


def cmd_verify(args):
    with open(args.archive, "rb") as f:
        blob = f.read()
    sha = sha256_hex(blob)
    if args.expect_sha256 and sha != args.expect_sha256:
        raise SystemExit(f"digest mismatch: {sha} != expected {args.expect_sha256}")
    members = list_members(blob)
    print(f"archive ok: {len(blob)} bytes, sha256 {sha}, "
          f"{sum(1 for m, _ in members if m.isfile())} file(s)")
    return 0


def cmd_import(args):
    with open(args.log, encoding="utf-8", errors="replace") as f:
        text = f.read()
    blob, meta = decode_log(text)
    if args.expect_sha256 and meta["sha256"] != args.expect_sha256:
        raise SystemExit(f"log archive digest {meta['sha256']} != expected "
                         f"{args.expect_sha256}")
    dest = args.dest or os.path.join(GOLDEN_ROOT, args.tag)
    if os.path.exists(dest) and os.listdir(dest) and not args.force:
        raise SystemExit(f"{dest} is not empty -- pass --force to replace it")
    written = extract(blob, dest, force=args.force)
    problems = verify_extracted(dest)
    if problems:
        for p in problems:
            print(f"ERROR: {p}", file=sys.stderr)
        raise SystemExit(f"extracted set does not match its manifest: {dest}")
    files = [w for w in written if not w.endswith("/")]
    print(f"imported {len(files)} file(s) -> {dest}")
    print(f"archive sha256 {meta['sha256']} ({meta['bytes']} bytes, "
          f"{meta['parts']} part(s))")
    man = load_manifest(dest)
    env = man.get("env", {})
    print("recorded environment:")
    for k in sorted(env):
        print(f"  {k} = {env[k]}")
    print(f"next: git add {dest} && commit, then re-run the release job")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pack", help="build the deterministic archive")
    p.add_argument("dir")
    p.add_argument("--out")
    p.add_argument("--emit", action="store_true", help="print the log block")
    p.set_defaults(func=cmd_pack)
    v = sub.add_parser("verify", help="check an archive file")
    v.add_argument("--archive", required=True)
    v.add_argument("--expect-sha256")
    v.set_defaults(func=cmd_verify)
    i = sub.add_parser("import", help="decode a job log into golden/<tag>")
    i.add_argument("--log", required=True)
    i.add_argument("--tag", default="ci-llvmpipe")
    i.add_argument("--dest")
    i.add_argument("--expect-sha256")
    i.add_argument("--force", action="store_true")
    i.set_defaults(func=cmd_import)
    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
