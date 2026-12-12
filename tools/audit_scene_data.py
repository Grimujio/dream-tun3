"""Compare versioned scene containers, with removal of fixed-slot initializers.

Compare reconstructed entries including shared bodies. The historical
party_init.bin artifact is replaced by named scene declarations, not imported.
This audit does not establish the correctness of those named declarations.
"""
import argparse
import datetime
import json
import hashlib
import re
from pathlib import Path

from audit_data_equivalence import digest, source_fingerprint
from resource_pipeline import decompress_resource

ARTIFACTS = {"scene.ttsc"}
REMOVED = "party_init.bin"


def scene_bytes(path):
    data = decompress_resource(path.read_bytes())
    if data[:6] != b'TTSC\x03\x00':
        return data
    if data[:8] != b'TTSC\x03\x00\x52\x00' or not re.fullmatch(b'[0-9a-f]{64}', data[18:]):
        raise ValueError(f'Invalid scene entry {path}')
    key = data[18:].decode('ascii')
    body = decompress_resource((path.parents[2] / 'scene_bodies' / (key + '.ttsc')).read_bytes())
    if hashlib.sha256(body).hexdigest() != key or body[12:22] != bytes(10):
        raise ValueError(f'Invalid scene body {key}')
    return body[:12] + data[8:18] + body[22:]


def compare_scenes(reference, current):
    scenes, failures = [], []
    names = {p.name for p in reference.iterdir()} | {p.name for p in current.iterdir()}
    for name in sorted(names):
        left, right = reference / name, current / name
        entry = {"scene": name, "files": []}
        if not left.is_dir() or not right.is_dir():
            failures.append({"scene": name, "error": "Scene directory missing or unexpected root file"})
            scenes.append(entry)
            continue
        left_names, right_names = {p.name for p in left.iterdir()}, {p.name for p in right.iterdir()}
        if left_names - {REMOVED} != ARTIFACTS or right_names != ARTIFACTS:
            failures.append({"scene": name, "error": "Unexpected scene artifact set",
                             "reference": sorted(left_names), "current": sorted(right_names)})
        for filename in sorted(ARTIFACTS | (left_names & {REMOVED})):
            a, b = left / filename, right / filename
            a_bytes = scene_bytes(a) if a.is_file() else None
            b_bytes = scene_bytes(b) if b.is_file() else None
            row = {"file": filename, "reference_sha256": digest(a_bytes) if a_bytes is not None else None,
                   "current_sha256": digest(b_bytes) if b_bytes is not None else None,
                   "reference_bytes": len(a_bytes) if a_bytes is not None else None,
                   "current_bytes": len(b_bytes) if b_bytes is not None else None}
            if filename == REMOVED:
                row.update(passed=a_bytes is not None and b_bytes is None,
                           scope="Removal only; named initialization is checked separately")
            else:
                row["passed"] = a_bytes is not None and b_bytes is not None and a_bytes == b_bytes
            if not row["passed"]:
                failures.append({"scene": name, "file": filename, "error": "Scene artifact mismatch"})
            entry["files"].append(row)
        scenes.append(entry)
    return {"kind": "complete-scene-asset-comparison", "scenes": scenes, "failures": failures,
            "passed": bool(scenes) and not failures, "whole_l0_complete": False,
            "scope": "Scene tree identities, complete TTSC bytes, removal of fixed-slot party_init.bin only"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--current", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Output already exists; preserve previous evidence")
    for path in (args.reference, args.current):
        if not path.is_dir():
            parser.error(f"Scene root missing: {path}")
    root = Path(__file__).resolve().parent.parent
    before = source_fingerprint(root)
    report = compare_scenes(args.reference.resolve(), args.current.resolve())
    report.update({"source_fingerprint_files": before[0], "source_fingerprint": before[1],
                   "source_unchanged": before == source_fingerprint(root),
                   "generated_at": datetime.datetime.now().astimezone().isoformat(),
                   "reference_dir": str(args.reference.resolve()), "current_dir": str(args.current.resolve())})
    report["passed"] = report["passed"] and report["source_unchanged"]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("x", encoding="utf-8") as stream:
        stream.write(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    print(json.dumps({"passed": report["passed"], "scenes": len(report["scenes"]),
                      "failures": len(report["failures"])}))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
