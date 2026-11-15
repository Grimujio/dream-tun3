"""Run selected T9 checks; long routes are opt-in and require explicit plans."""
import argparse
import datetime
import json
from pathlib import Path
import subprocess
import sys
import uuid

from audit_data_equivalence import compare, digest, source_fingerprint

ROOT = Path(__file__).resolve().parent.parent


def run(command, timeout):
    try:
        result = subprocess.run([str(v) for v in command], cwd=ROOT, capture_output=True,
                                text=True, encoding="utf-8", errors="replace", timeout=timeout)
        return {"returncode": result.returncode, "output_tail": (result.stdout + result.stderr)[-1500:]}
    except subprocess.TimeoutExpired:
        return {"returncode": None, "error": "timeout"}
    except OSError as error:
        return {"returncode": None, "error": str(error)}


def route_result_valid(result, report, content_id, plan_digest):
    return (result["returncode"] == 0 and report.get("passed") is True
            and report.get("content_id") == content_id
            and report.get("route_sha256") == plan_digest)


def verify_resource_files(content, manifest):
    failures = []
    for name, entry in manifest["files"].items():
        path = (content / name).resolve()
        if not path.is_relative_to(content) or not path.is_file():
            failures.append(name)
            continue
        data = path.read_bytes()
        if len(data) != entry["bytes"] or digest(data) != entry["sha256"]:
            failures.append(name)
    return {"files": len(manifest["files"]), "failures": failures,
            "passed": bool(manifest["files"]) and not failures}


def route_check(executable, content, plan, run_id, timeout, content_id):
    plan_bytes, exe_bytes = plan.read_bytes(), executable.read_bytes()
    plan_digest = digest(json.dumps(json.loads(plan_bytes), ensure_ascii=False,
                                    sort_keys=True, separators=(",", ":")).encode("utf-8"))
    # A unique, newly created directory cannot contain a report from an earlier run.
    output = ROOT / "build" / "test-output" / run_id / (plan.stem + "-" + uuid.uuid4().hex)
    output.mkdir(parents=True, exist_ok=False)
    result = run([executable, content, plan, output], timeout)
    path = output / "report.json"
    report = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}
    stable = plan.read_bytes() == plan_bytes and executable.read_bytes() == exe_bytes
    return {"plan": str(plan), "plan_file_sha256": digest(plan_bytes), "route_sha256": plan_digest,
            "executable_sha256": digest(exe_bytes), "report": str(path), "content_id": content_id,
            "inputs_unchanged": stable, **result, "error": report.get("error", result.get("error", "")),
            "frames": report.get("frames"), "battles": len(report.get("battles", [])),
            "passed": stable and route_result_valid(result, report, content_id, plan_digest)}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--content", type=Path, required=True)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--reviewed-changes", type=Path)
    parser.add_argument("--layer", choices=("L0", "L1", "L2"), action="append")
    parser.add_argument("--plan", type=Path, action="append", default=[])
    parser.add_argument("--executable", type=Path)
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args(argv)
    layers = set(args.layer or ["L0"])
    if "L0" in layers and (args.reference is None or not args.reference.is_dir()):
        parser.error("L0 requires an existing --reference directory")
    if "L2" in layers and (not args.plan or args.executable is None or not args.executable.is_file()):
        parser.error("L2 requires --executable and explicit --plan inputs")
    run_id = "t9-reviewed-" + uuid.uuid4().hex
    output = args.output or ROOT / "build" / (run_id + ".json")
    if output.exists():
        parser.error("Output already exists; preserve previous evidence")
    content = args.content.resolve()
    manifest_path = content / "build-manifest.json"
    manifest_bytes = manifest_path.read_bytes()
    manifest = json.loads(manifest_bytes)
    start_fingerprint = source_fingerprint(ROOT)
    resource_check = verify_resource_files(content, manifest)
    results = {}
    if "L0" in layers:
        reviewed = json.loads(args.reviewed_changes.read_text(encoding="utf-8")) if args.reviewed_changes else []
        results["L0"] = compare(args.reference.resolve(), content, reviewed)
    if "L1" in layers and resource_check["passed"]:
        audit_path = ROOT / "build" / (run_id + "-reachability.json")
        validate = run([sys.executable, ROOT / "tools/resource_build.py", "validate"], args.timeout)
        audit = run([sys.executable, ROOT / "tools/audit_event_reachability.py", "--content", content,
                     "--output", audit_path], args.timeout)
        detail = json.loads(audit_path.read_text(encoding="utf-8")) if audit_path.exists() else {}
        results["L1"] = {"validate": validate, "audit": audit, "report": str(audit_path),
                         "passed": validate["returncode"] == 0 and audit["returncode"] == 0
                         and detail.get("passed") is True}
    if "L2" in layers and resource_check["passed"]:
        routes = [route_check(args.executable.resolve(), content, p.resolve(), run_id,
                              args.timeout, manifest["content_id"]) for p in args.plan]
        results["L2"] = {"routes": routes, "passed": all(r["passed"] for r in routes)}
    stable = start_fingerprint == source_fingerprint(ROOT) and manifest_bytes == manifest_path.read_bytes()
    report = {"kind": "t9-selected-checks-v2", "generated_at": datetime.datetime.now().astimezone().isoformat(),
              "source_fingerprint_files": start_fingerprint[0], "source_fingerprint": start_fingerprint[1],
              "content_id": manifest["content_id"], "source_id": manifest["source_id"],
              "manifest_sha256": digest(manifest_bytes), "inputs_unchanged": stable,
              "resource_files": resource_check, "layers": results,
              "passed": stable and resource_check["passed"] and len(results) == len(layers)
              and all(r["passed"] for r in results.values()),
              "t9_complete": False, "scope": "Only requested layers; no L3/L4 or whole-game equivalence claim"}
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("x", encoding="utf-8") as stream:
        stream.write(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    print(json.dumps({"output": str(output), "passed": report["passed"],
                      "layers": {k: {"passed": v["passed"], "pending_count": v.get("pending_count")}
                                 for k, v in results.items()}}))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
