"""Run the deterministic renderer fixtures twice. Recording always creates a new file."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time
import zlib

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "tests/fixtures/render/baseline.json"
CACHE = ROOT / "build/tmp/render-equivalence"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def image(data, row):
    return Image.frombytes("RGB", tuple(row[1:3]), data, "raw", "BGRX")


def check(index, expected, actual, data):
    if expected == actual:
        return
    message = f"first mismatch at frame {index}, expected {expected}, got {actual}"
    image(data, actual).save(CACHE / "actual.png")
    path = CACHE / expected[-1]
    if path.exists():
        before = image(zlib.decompress(path.read_bytes()), expected)
        before.save(CACHE / "expected.png")
        after = image(data, actual)
        bounds = (ImageChops.difference(before, after).getbbox()
                  if before.size == after.size else "dimensions changed")
        message += f", RGB bounds {bounds}, see {CACHE}"
    else:
        message += ", supply --reference-exe from the baseline build for expected.png"
    raise ValueError(message)


def replay(exe, content, expected=None):
    rows = []
    start = time.perf_counter()
    with subprocess.Popen([exe, content], stdout=subprocess.PIPE) as process:
        try:
            while line := process.stdout.readline():
                name, state, width, height = json.loads(line)
                data = bytearray(process.stdout.read(width * height * 4))
                if len(data) != width * height * 4:
                    raise ValueError(f"truncated {name} at frame {len(rows)}")
                data[3::4] = bytes(width * height)
                row = [name, width, height, digest(state.encode()), digest(data)]
                if expected is not None:
                    if len(rows) >= len(expected):
                        raise ValueError(f"extra frame {len(rows)}: {name}")
                    check(len(rows), expected[len(rows)], row, data)
                path = CACHE / row[-1]
                if not path.exists():
                    path.write_bytes(zlib.compress(data, 1))
                rows.append(row)
        finally:
            if process.poll() is None and not process.stdout.closed:
                process.stdout.close()
        if process.wait():
            raise RuntimeError(f"{exe} exited with {process.returncode}")
    if not rows or (expected is not None and len(rows) != len(expected)):
        raise ValueError(f"missing frame at index {len(rows)}")
    elapsed = time.perf_counter() - start
    print(f"{len(rows)} frames, {elapsed * 1000 / len(rows):.2f} ms/frame including capture and I/O")
    return rows


def verify_detection(rows):
    first = rows[0]
    changed = bytearray(zlib.decompress((CACHE / first[-1]).read_bytes()))
    changed[0] ^= 1
    index = next(i for i, row in enumerate(rows[:-1])
                 if row[:3] == rows[i+1][:3] and row[-1] != rows[i+1][-1])
    later = rows[index+1]
    for pos, row, data in [(0, first[:-1] + [digest(changed)], changed),
                           (index, later, zlib.decompress((CACHE / later[-1]).read_bytes()))]:
        try:
            check(pos, rows[pos], row, data)
        except ValueError as error:
            print(error)
        else:
            raise AssertionError("perturbed frame passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("content", type=Path)
    parser.add_argument("--record", type=Path)
    parser.add_argument("--revision")
    parser.add_argument("--reference-exe", type=Path)
    parser.add_argument("--verify-detection", action="store_true")
    args = parser.parse_args()
    CACHE.mkdir(parents=True, exist_ok=True)
    content_id = json.loads((args.content / "build-manifest.json").read_bytes())["content_id"]
    if args.record:
        if not args.revision or ROOT / "build/tmp" not in args.record.resolve().parents:
            parser.error("recording requires --revision and a new file under build/tmp")
        rows = replay(args.exe.resolve(), args.content)
    else:
        baseline = json.loads(BASE.read_bytes())
        if baseline["content_id"] != content_id:
            raise ValueError("content fingerprint differs from baseline")
        rows = baseline["frames"]
        if args.reference_exe:
            replay(args.reference_exe.resolve(), args.content, rows)
        replay(args.exe.resolve(), args.content, rows)
    replay(args.exe.resolve(), args.content, rows)
    if args.verify_detection:
        verify_detection(rows)
    if args.record:
        with args.record.open("x", encoding="utf-8") as out:
            out.write('{"revision": ' + json.dumps(args.revision) + ', "content_id": '
                      + json.dumps(content_id) + ', "frames": [\n')
            out.write(",\n".join(json.dumps(row) for row in rows) + "\n]}\n")


if __name__ == "__main__":
    main()
