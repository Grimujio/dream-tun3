"""Compare reference JSON with current resources without implicit exemptions.

Reference data is auxiliary evidence, not the game's correctness oracle. Structural
migrations are reported for review; a path's name never approves a difference.
"""
import argparse
import hashlib
import json
from pathlib import Path


def digest(data):
    return hashlib.sha256(data).hexdigest()


def source_fingerprint(root):
    paths = [root / "CMakeLists.txt"]
    for base in ("include", "src", "tools", "tests"):
        paths.extend(p for p in (root / base).rglob("*")
                     if p.is_file() and "__pycache__" not in p.parts
                     and p.suffix in {".cpp", ".hpp", ".h", ".py", ".cmake"})
    rows = []
    for p in sorted(paths, key=lambda p: p.relative_to(root).as_posix()):
        data = p.read_bytes()
        rows.append(f"{p.relative_to(root).as_posix()}\0{len(data)}\0{digest(data)}\n")
    return len(paths), digest("".join(rows).encode("utf-8"))


def describe(value):
    raw = json.dumps(value, ensure_ascii=False, sort_keys=True,
                     separators=(",", ":"), allow_nan=False).encode("utf-8")
    return {"present": True, "type": type(value).__name__, "sha256": digest(raw)}


def differences(before, after, path=""):
    if type(before) is not type(after):
        yield {"path": path, "before": describe(before), "after": describe(after)}
    elif isinstance(before, dict):
        for key in sorted(before.keys() | after.keys()):
            child = path + "/" + key.replace("~", "~0").replace("/", "~1")
            if key not in before:
                yield {"path": child, "before": {"present": False}, "after": describe(after[key])}
            elif key not in after:
                yield {"path": child, "before": describe(before[key]), "after": {"present": False}}
            else:
                yield from differences(before[key], after[key], child)
    elif isinstance(before, list):
        for i in range(max(len(before), len(after))):
            child = path + "/" + str(i)
            if i >= len(before):
                yield {"path": child, "before": {"present": False}, "after": describe(after[i])}
            elif i >= len(after):
                yield {"path": child, "before": describe(before[i]), "after": {"present": False}}
            else:
                yield from differences(before[i], after[i], child)
    elif before != after:
        yield {"path": path, "before": describe(before), "after": describe(after)}


def compare(reference, current, reviewed_changes=()):
    """A reviewed change binds one file/pointer to exact before/after values.

    Reasons and evidence are required. No wildcard, metadata suppression, or
    filename regex can turn an unknown difference into a passing comparison.
    Unused entries fail too, preventing stale approvals from silently persisting.
    """
    approvals = {}
    for item in reviewed_changes:
        key = (item["file"], item["path"])
        if key in approvals or not item.get("reason") or not item.get("evidence"):
            raise ValueError("Duplicate or undocumented reviewed change")
        approvals[key] = item
    used = set()
    records, files = [], []
    names = {p.name for p in reference.glob("*.json")} | {p.name for p in current.glob("*.json")}
    for name in sorted(names):
        left, right = reference / name, current / name
        left_bytes = left.read_bytes() if left.exists() else None
        right_bytes = right.read_bytes() if right.exists() else None
        identity = {"file": name, "reference_sha256": digest(left_bytes) if left_bytes is not None else None,
                    "current_sha256": digest(right_bytes) if right_bytes is not None else None}
        files.append(identity)
        a = json.loads(left_bytes) if left_bytes is not None else None
        b = json.loads(right_bytes) if right_bytes is not None else None
        if left_bytes is not None and right_bytes is not None:
            changes = differences(a, b)
        else:
            changes = [{"path": "", "before": describe(a) if left_bytes is not None else {"present": False},
                        "after": describe(b) if right_bytes is not None else {"present": False}}]
        for change in changes:
            record = {"file": name, **change}
            key = (name, change["path"])
            approval = approvals.get(key)
            matched = approval is not None and all(approval.get(k) == record[k] for k in ("before", "after"))
            record["status"] = "reviewed" if matched else "pending"
            if matched:
                used.add(key)
                record.update({"reason": approval["reason"], "evidence": approval["evidence"]})
            records.append(record)
    unused = [{"file": f, "path": p} for f, p in sorted(approvals.keys() - used)]
    pending = sum(r["status"] == "pending" for r in records)
    return {"kind": "json-data-equivalence-v2", "scope": "top-level JSON union; all fields and types",
            "reference_role": "auxiliary; not proof of BIN equivalence", "files": files,
            "differences": records, "pending_count": pending, "unused_reviewed_changes": unused,
            "passed": bool(files) and pending == 0 and not unused}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", required=True, type=Path)
    parser.add_argument("--current", required=True, type=Path)
    parser.add_argument("--reviewed-changes", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    for directory in (args.reference, args.current):
        if not directory.is_dir():
            parser.error(f"Directory missing: {directory}")
    reviewed = json.loads(args.reviewed_changes.read_text(encoding="utf-8")) if args.reviewed_changes else []
    report = compare(args.reference, args.current, reviewed)
    count, fingerprint = source_fingerprint(Path(__file__).resolve().parent.parent)
    report.update({"source_fingerprint_files": count, "source_fingerprint": fingerprint,
                   "reference_dir": str(args.reference.resolve()), "current_dir": str(args.current.resolve())})
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"passed": report["passed"], "pending_count": report["pending_count"],
                      "files": len(report["files"]), "source_fingerprint": fingerprint}))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
